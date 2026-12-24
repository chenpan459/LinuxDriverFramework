// SPDX-License-Identifier: GPL-2.0
/*
 * LinuxDriverFramework - character device helper (cdev)
 */

#include <linux/capability.h>
#include <linux/debugfs.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/uio.h>
#include <linux/xarray.h>

#include "nv_char.h"

#define CREATE_TRACE_POINTS
#include "nv_char_trace.h"


/* Keep the cdev lifetime independent of devm storage during unbind. */
static DEFINE_XARRAY(nv_char_devices);
static DEFINE_MUTEX(nv_char_open_lock);

struct nv_char_chrdev_dr {
	dev_t devt;
	unsigned int count;
	unsigned int major;
};

static struct dentry *nv_char_debugfs_root;
static DEFINE_MUTEX(nv_char_debugfs_lock);
static int nv_char_debugfs_refcnt;

static struct nv_char_dev *nv_char_dev_from_file(struct file *filp)
{
	return filp->private_data;
}

static bool nv_char_is_removing(struct nv_char_dev *dev)
{
	return dev && READ_ONCE(dev->removing);
}

static struct module *nv_char_dev_owner(struct nv_char_dev *dev)
{
	if (dev->owner)
		return dev->owner;
	if (dev->driver)
		return dev->driver->owner;
	return NULL;
}

static int nv_char_acquire_open(struct nv_char_dev *dev)
{
	struct module *owner;

	if (nv_char_is_removing(dev))
		return -ENODEV;

	owner = nv_char_dev_owner(dev);
	if (!owner || !try_module_get(owner))
		return -ENODEV;

	if (nv_char_is_removing(dev)) {
		module_put(owner);
		return -ENODEV;
	}

	refcount_inc(&dev->refs);
	atomic_inc(&dev->opens);
	return 0;
}

static void nv_char_release_open(struct nv_char_dev *dev)
{
	struct module *owner = nv_char_dev_owner(dev);

	atomic_dec(&dev->opens);
	if (refcount_dec_and_test(&dev->refs))
		complete(&dev->drained);
	/* The parent may release dev immediately after completion. */
	if (owner)
		module_put(owner);
}

static int nv_char_open(struct inode *inode, struct file *filp)
{
	struct nv_char_dev *dev;
	int ret;

	mutex_lock(&nv_char_open_lock);
	dev = xa_load(&nv_char_devices, inode->i_rdev);
	if (!dev || dev->cdev != inode->i_cdev)
		ret = -ENODEV;
	else
		ret = nv_char_acquire_open(dev);
	mutex_unlock(&nv_char_open_lock);
	if (ret)
		return ret;

	filp->private_data = dev;

	if (dev->ops && dev->ops->open) {
		ret = dev->ops->open(dev, inode, filp);
		if (ret) {
			filp->private_data = NULL;
			nv_char_release_open(dev);
			return ret;
		}
	}

	trace_nv_char_open(dev->devt, atomic_read(&dev->opens));
	return 0;
}

static int nv_char_fasync(int fd, struct file *filp, int on)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (!dev || !dev->ops || !dev->ops->fasync)
		return -EOPNOTSUPP;
	if (on && nv_char_is_removing(dev))
		return -ENODEV;
	return dev->ops->fasync(dev, fd, filp, on);
}

static int nv_char_release(struct inode *inode, struct file *filp)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);
	int ret = 0;

	if (!dev)
		return 0;

	if (dev->ops && dev->ops->release)
		ret = dev->ops->release(dev, inode, filp);

	filp->private_data = NULL;
	trace_nv_char_release(dev->devt, atomic_read(&dev->opens) - 1);
	nv_char_release_open(dev);
	return ret;
}

static ssize_t nv_char_read(struct file *filp, char __user *buf, size_t count,
			    loff_t *ppos)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->read)
		return dev->ops->read(dev, filp, buf, count, ppos);

	return -ENOSYS;
}

static ssize_t nv_char_write(struct file *filp, const char __user *buf,
			     size_t count, loff_t *ppos)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->write)
		return dev->ops->write(dev, filp, buf, count, ppos);

	return -ENOSYS;
}

static ssize_t nv_char_read_iter(struct kiocb *iocb, struct iov_iter *iter)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(iocb->ki_filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;
	return dev->ops->read_iter(dev, iocb, iter);
}

static ssize_t nv_char_write_iter(struct kiocb *iocb, struct iov_iter *iter)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(iocb->ki_filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;
	return dev->ops->write_iter(dev, iocb, iter);
}

static long nv_char_unlocked_ioctl(struct file *filp, unsigned int cmd,
				   unsigned long arg)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->unlocked_ioctl)
		return dev->ops->unlocked_ioctl(dev, filp, cmd, arg);

	return -ENOTTY;
}

static long nv_char_compat_ioctl(struct file *filp, unsigned int cmd,
				 unsigned long arg)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->compat_ioctl)
		return dev->ops->compat_ioctl(dev, filp, cmd, arg);

#ifdef CONFIG_COMPAT
	if (dev->ops && dev->ops->unlocked_ioctl)
		return dev->ops->unlocked_ioctl(dev, filp, cmd, arg);
#endif

	return -ENOTTY;
}

static __poll_t nv_char_poll(struct file *filp, poll_table *wait)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	poll_wait(filp, &dev->wq, wait);
	if (nv_char_is_removing(dev))
		return EPOLLERR | EPOLLHUP;

	if (dev->ops && dev->ops->poll)
		return dev->ops->poll(dev, filp, wait);

	return 0;
}

static loff_t nv_char_llseek(struct file *filp, loff_t offset, int whence)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->llseek)
		return dev->ops->llseek(dev, filp, offset, whence);

	return default_llseek(filp, offset, whence);
}

static int nv_char_mmap(struct file *filp, struct vm_area_struct *vma)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->mmap)
		return dev->ops->mmap(dev, filp, vma);

	return -ENODEV;
}

static int nv_char_fsync(struct file *filp, loff_t start, loff_t end,
			 int datasync)
{
	struct nv_char_dev *dev = nv_char_dev_from_file(filp);

	if (nv_char_is_removing(dev))
		return -ENODEV;

	if (dev->ops && dev->ops->fsync)
		return dev->ops->fsync(dev, filp, start, end, datasync);

	return 0;
}

static char *nv_char_devnode(const struct device *d, umode_t *mode)
{
	struct nv_char_dev *dev = dev_get_drvdata(d);

	if (!mode)
		return NULL;
	if (dev && dev->dev_mode)
		*mode = dev->dev_mode;
	else if (dev && dev->driver && dev->driver->dev_mode)
		*mode = dev->driver->dev_mode;

	return NULL;
}

static ssize_t opens_show(struct device *d, struct device_attribute *attr,
			  char *buf)
{
	struct nv_char_dev *dev = dev_get_drvdata(d);

	return sysfs_emit(buf, "%d\n", atomic_read(&dev->opens));
}
static DEVICE_ATTR_RO(opens);

long nv_char_ioctl_dispatch(struct nv_char_dev *dev, struct file *filp,
			    unsigned int cmd, unsigned long arg,
			    const struct nv_char_ioctl_entry *table,
			    unsigned int nent)
{
	unsigned int i;
	size_t size;

	if (!table)
		return -ENOTTY;

	for (i = 0; i < nent; i++) {
		if (table[i].cmd != cmd)
			continue;
		if (table[i].capable && !capable(table[i].capable))
			return -EPERM;
		/* Handlers still own copy_{to,from}_user, but reject an invalid
		 * user address before dispatching an ABI command. */
		size = _IOC_SIZE(cmd);
		if (size && !access_ok((void __user *)arg, size))
			return -EFAULT;
		if (table[i].handler)
			return table[i].handler(dev, filp, arg);
		return -ENOTTY;
	}

	return -ENOTTY;
}
EXPORT_SYMBOL_GPL(nv_char_ioctl_dispatch);

void nv_char_wake(struct nv_char_dev *dev)
{
	if (dev)
		wake_up_interruptible(&dev->wq);
}
EXPORT_SYMBOL_GPL(nv_char_wake);

#define NV_CHAR_FOPS_COMMON						\
	.fasync		= nv_char_fasync,		\
	.release	= nv_char_release,				\
	.read		= nv_char_read,					\
	.write		= nv_char_write,				\
	.unlocked_ioctl	= nv_char_unlocked_ioctl,			\
	.compat_ioctl	= nv_char_compat_ioctl,				\
	.poll		= nv_char_poll,					\
	.llseek		= nv_char_llseek,				\
	.mmap		= nv_char_mmap,					\
	.fsync		= nv_char_fsync

static int nv_char_misc_open(struct inode *inode, struct file *filp)
{
	struct miscdevice *misc = filp->private_data;
	struct nv_char_misc_dev *m;
	struct nv_char_dev *dev;
	int ret;

	m = container_of(misc, struct nv_char_misc_dev, misc);
	dev = &m->dev;

	ret = nv_char_acquire_open(dev);
	if (ret)
		return ret;

	filp->private_data = dev;

	if (dev->ops && dev->ops->open) {
		ret = dev->ops->open(dev, inode, filp);
		if (ret) {
			filp->private_data = NULL;
			nv_char_release_open(dev);
			return ret;
		}
	}

	trace_nv_char_open(dev->devt, atomic_read(&dev->opens));
	return 0;
}

/* Absent iterators let VFS use the ordinary user-buffer callbacks. */
#define NV_FOPS(open_fn, rd, wr) { \
	.owner = THIS_MODULE, .open = open_fn, \
	.read_iter = rd, .write_iter = wr, NV_CHAR_FOPS_COMMON, \
}
#define NV_FOPS_SET(fn) { \
	NV_FOPS(fn, NULL, NULL), \
	NV_FOPS(fn, nv_char_read_iter, NULL), \
	NV_FOPS(fn, NULL, nv_char_write_iter), \
	NV_FOPS(fn, nv_char_read_iter, nv_char_write_iter), \
}

static const struct file_operations nv_char_fops[] = NV_FOPS_SET(nv_char_open);
static const struct file_operations nv_misc_fops[] = NV_FOPS_SET(nv_char_misc_open);

static unsigned int nv_fops_index(const struct nv_char_ops *ops)
{
	if (!ops)
		return 0;
	return (ops->read_iter ? 1U : 0U) | (ops->write_iter ? 2U : 0U);
}

static void nv_char_unpublish(struct nv_char_dev *dev)
{
	mutex_lock(&nv_char_open_lock);
	WRITE_ONCE(dev->removing, true);
	xa_erase(&nv_char_devices, dev->devt);
	mutex_unlock(&nv_char_open_lock);
	wake_up_all(&dev->wq);
	cdev_del(dev->cdev);
	dev->cdev = NULL;
}

static void nv_char_drain(struct nv_char_dev *dev)
{
	wake_up_all(&dev->wq);
	/* No new opens after cdev_del/misc_deregister. */
	if (!refcount_dec_and_test(&dev->refs))
		wait_for_completion(&dev->drained);
}

static void nv_char_debugfs_add_device(struct nv_char_dev *dev)
{
	if (!nv_char_debugfs_root || !dev || !dev->name)
		return;

	dev->debugfs_dir = debugfs_create_dir(dev->name, nv_char_debugfs_root);
	if (IS_ERR(dev->debugfs_dir))
		dev->debugfs_dir = NULL;

	if (dev->debugfs_dir) {
		debugfs_create_atomic_t("opens", 0444, dev->debugfs_dir,
					&dev->opens);
		debugfs_create_bool("removing", 0444, dev->debugfs_dir,
				    &dev->removing);
		debugfs_create_u32("devt", 0444, dev->debugfs_dir,
				   (u32 *)&dev->devt);
	}
}

static void nv_char_debugfs_remove_device(struct nv_char_dev *dev)
{
	if (dev && dev->debugfs_dir) {
		debugfs_remove_recursive(dev->debugfs_dir);
		dev->debugfs_dir = NULL;
	}
}

void nv_char_debugfs_init(void)
{
	mutex_lock(&nv_char_debugfs_lock);
	if (!nv_char_debugfs_refcnt++) {
		nv_char_debugfs_root = debugfs_create_dir("nv_char", NULL);
		if (IS_ERR(nv_char_debugfs_root))
			nv_char_debugfs_root = NULL;
	}
	mutex_unlock(&nv_char_debugfs_lock);
}
EXPORT_SYMBOL_GPL(nv_char_debugfs_init);

void nv_char_debugfs_exit(void)
{
	mutex_lock(&nv_char_debugfs_lock);
	if (nv_char_debugfs_refcnt && !--nv_char_debugfs_refcnt) {
		debugfs_remove_recursive(nv_char_debugfs_root);
		nv_char_debugfs_root = NULL;
	}
	mutex_unlock(&nv_char_debugfs_lock);
}
EXPORT_SYMBOL_GPL(nv_char_debugfs_exit);

int nv_char_driver_register(struct nv_char_driver *drv)
{
	int ret;

	if (!drv || !drv->name || !drv->count || !drv->owner)
		return -EINVAL;

	drv->devices = kcalloc(drv->count, sizeof(*drv->devices), GFP_KERNEL);
	if (!drv->devices)
		return -ENOMEM;

	if (drv->major)
		ret = register_chrdev_region(MKDEV(drv->major, 0), drv->count,
					     drv->name);
	else
		ret = alloc_chrdev_region(&drv->devt, 0, drv->count, drv->name);
	if (ret)
		goto err_devices;

	if (drv->major)
		drv->devt = MKDEV(drv->major, 0);

	drv->class = class_create(drv->name);
	if (IS_ERR(drv->class)) {
		ret = PTR_ERR(drv->class);
		goto err_region;
	}

	drv->class->devnode = nv_char_devnode;
	nv_char_debugfs_init();

	return 0;

err_region:
	if (drv->major)
		unregister_chrdev_region(MKDEV(drv->major, 0), drv->count);
	else
		unregister_chrdev_region(drv->devt, drv->count);
err_devices:
	kfree(drv->devices);
	drv->devices = NULL;
	return ret;
}
EXPORT_SYMBOL_GPL(nv_char_driver_register);

void nv_char_driver_unregister(struct nv_char_driver *drv)
{
	unsigned int i;

	if (!drv)
		return;

	if (drv->devices) {
		for (i = 0; i < drv->count; i++) {
			if (drv->devices[i])
				nv_char_device_unregister(drv->devices[i]);
		}
		if (!drv->devm_managed)
			kfree(drv->devices);
		drv->devices = NULL;
	}

	nv_char_debugfs_exit();

	if (!drv->devm_managed) {
		if (drv->class && !IS_ERR(drv->class))
			class_destroy(drv->class);
		if (drv->devt) {
			if (drv->major)
				unregister_chrdev_region(MKDEV(drv->major, 0),
							 drv->count);
			else
				unregister_chrdev_region(drv->devt, drv->count);
		}
	}
	drv->class = NULL;
	drv->devt = 0;
	drv->devm_managed = false;
	drv->devm_dev = NULL;
}
EXPORT_SYMBOL_GPL(nv_char_driver_unregister);

static void nv_char_devm_chrdev_release(void *data)
{
	struct nv_char_chrdev_dr *dr = data;

	if (!dr)
		return;

	if (dr->major)
		unregister_chrdev_region(MKDEV(dr->major, 0), dr->count);
	else if (dr->devt)
		unregister_chrdev_region(dr->devt, dr->count);
}

static void nv_char_devm_class_release(void *data)
{
	class_destroy(data);
}

int nv_char_driver_register_devm(struct device *dev, struct nv_char_driver *drv)
{
	struct nv_char_chrdev_dr *dr;
	int ret;

	if (!dev || !drv || !drv->name || !drv->count || !drv->owner)
		return -EINVAL;

	drv->devm_dev = dev;
	drv->devm_managed = true;

	drv->devices = devm_kcalloc(dev, drv->count, sizeof(*drv->devices),
				    GFP_KERNEL);
	if (!drv->devices)
		return -ENOMEM;

	dr = devm_kzalloc(dev, sizeof(*dr), GFP_KERNEL);
	if (!dr)
		return -ENOMEM;

	dr->count = drv->count;
	dr->major = drv->major;

	if (drv->major) {
		ret = register_chrdev_region(MKDEV(drv->major, 0), drv->count,
					     drv->name);
		dr->devt = MKDEV(drv->major, 0);
		drv->devt = dr->devt;
	} else {
		ret = alloc_chrdev_region(&drv->devt, 0, drv->count, drv->name);
		dr->devt = drv->devt;
	}
	if (ret)
		return ret;

	ret = devm_add_action(dev, nv_char_devm_chrdev_release, dr);
	if (ret) {
		nv_char_devm_chrdev_release(dr);
		return ret;
	}

	drv->class = class_create(drv->name);
	if (IS_ERR(drv->class)) {
		ret = PTR_ERR(drv->class);
		devm_release_action(dev, nv_char_devm_chrdev_release, dr);
		return ret;
	}

	drv->class->devnode = nv_char_devnode;

	ret = devm_add_action(dev, nv_char_devm_class_release, drv->class);
	if (ret) {
		class_destroy(drv->class);
		drv->class = NULL;
		devm_release_action(dev, nv_char_devm_chrdev_release, dr);
		return ret;
	}

	nv_char_debugfs_init();
	return 0;
}
EXPORT_SYMBOL_GPL(nv_char_driver_register_devm);

void nv_char_driver_unregister_devm(struct nv_char_driver *drv)
{
	unsigned int i;

	if (!drv)
		return;

	if (drv->devices) {
		for (i = 0; i < drv->count; i++) {
			if (drv->devices[i])
				nv_char_device_unregister(drv->devices[i]);
		}
		drv->devices = NULL;
	}

	nv_char_debugfs_exit();
	drv->class = NULL;
	drv->devt = 0;
	drv->devm_managed = false;
	drv->devm_dev = NULL;
}
EXPORT_SYMBOL_GPL(nv_char_driver_unregister_devm);

int nv_char_device_register_parent(struct nv_char_driver *drv,
				   struct nv_char_dev *dev, unsigned int index,
				   const char *name,
				   const struct nv_char_ops *ops, void *priv,
				   struct device *parent)
{
	int ret;

	if (!drv || !drv->devices || !dev || !name || index >= drv->count)
		return -EINVAL;

	if (dev->registered || drv->devices[index])
		return -EBUSY;

	dev->driver = drv;
	dev->owner = drv->owner;
	dev->index = index;
	dev->name = name;
	dev->ops = ops;
	dev->priv = priv;
	dev->removing = false;
	dev->devt = MKDEV(MAJOR(drv->devt), MINOR(drv->devt) + index);

	if (!dev->dev_mode && drv->dev_mode)
		dev->dev_mode = drv->dev_mode;

	atomic_set(&dev->opens, 0);
	init_waitqueue_head(&dev->wq);
	refcount_set(&dev->refs, 1);
	init_completion(&dev->drained);

	dev->cdev = cdev_alloc();
	if (!dev->cdev)
		return -ENOMEM;
	dev->cdev->ops = &nv_char_fops[nv_fops_index(ops)];
	dev->cdev->owner = drv->owner;
	ret = cdev_add(dev->cdev, dev->devt, 1);
	if (ret) {
		kobject_put(&dev->cdev->kobj);
		dev->cdev = NULL;
		return ret;
	}

	/* Publish before the device_create uevent can trigger an open. */
	ret = xa_insert(&nv_char_devices, dev->devt, dev, GFP_KERNEL);
	if (ret) {
		cdev_del(dev->cdev);
		dev->cdev = NULL;
		return ret;
	}

	dev->device = device_create(drv->class, parent, dev->devt, dev, "%s", name);
	if (IS_ERR(dev->device)) {
		ret = PTR_ERR(dev->device);
		goto err_unpublish;
	}
	ret = device_create_file(dev->device, &dev_attr_opens);
	if (ret) {
		device_destroy(drv->class, dev->devt);
		goto err_unpublish;
	}

	nv_char_debugfs_add_device(dev);

	drv->devices[index] = dev;
	dev->registered = true;

	trace_nv_char_register(dev->devt);
	return 0;

err_unpublish:
	dev->device = NULL;
	nv_char_unpublish(dev);
	nv_char_drain(dev);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_char_device_register_parent);

int nv_char_device_register(struct nv_char_driver *drv,
			    struct nv_char_dev *dev, unsigned int index,
			    const char *name, const struct nv_char_ops *ops,
			    void *priv)
{
	return nv_char_device_register_parent(drv, dev, index, name, ops, priv,
					      NULL);
}
EXPORT_SYMBOL_GPL(nv_char_device_register);

void nv_char_device_unregister(struct nv_char_dev *dev)
{
	if (!dev || !dev->registered)
		return;

	trace_nv_char_unregister(dev->devt);

	nv_char_unpublish(dev);

	if (dev->driver && dev->driver->devices)
		dev->driver->devices[dev->index] = NULL;

	nv_char_debugfs_remove_device(dev);

	if (dev->device) {
		device_remove_file(dev->device, &dev_attr_opens);
		device_destroy(dev->driver->class, dev->devt);
		dev->device = NULL;
	}

	nv_char_drain(dev);
	dev->registered = false;
}
EXPORT_SYMBOL_GPL(nv_char_device_unregister);

int nv_char_misc_register(struct nv_char_misc_dev *misc, const char *name,
			  const struct nv_char_ops *ops, void *priv,
			  struct module *owner)
{
	struct nv_char_dev *dev;
	int ret;

	if (!misc || !name || !owner)
		return -EINVAL;

	if (misc->registered)
		return -EBUSY;

	dev = &misc->dev;
	dev->driver = NULL;
	dev->owner = owner;
	dev->name = name;
	dev->ops = ops;
	dev->priv = priv;
	dev->removing = false;
	dev->index = 0;

	atomic_set(&dev->opens, 0);
	init_waitqueue_head(&dev->wq);
	refcount_set(&dev->refs, 1);
	init_completion(&dev->drained);

	nv_char_debugfs_init();

	misc->misc.minor = MISC_DYNAMIC_MINOR;
	misc->misc.name = name;
	misc->misc.fops = &nv_misc_fops[nv_fops_index(ops)];
	misc->misc.parent = NULL;
	misc->misc.nodename = name;

	ret = misc_register(&misc->misc);
	if (ret)
		goto err_debugfs;

	nv_char_debugfs_add_device(dev);
	misc->registered = true;
	return 0;

err_debugfs:
	nv_char_debugfs_exit();
	return ret;
}
EXPORT_SYMBOL_GPL(nv_char_misc_register);

void nv_char_misc_unregister(struct nv_char_misc_dev *misc)
{
	struct nv_char_dev *dev;

	if (!misc || !misc->registered)
		return;

	dev = &misc->dev;
	WRITE_ONCE(dev->removing, true);
	wake_up_all(&dev->wq);

	misc_deregister(&misc->misc);
	nv_char_debugfs_remove_device(dev);

	nv_char_drain(dev);
	nv_char_debugfs_exit();
	misc->registered = false;
}
EXPORT_SYMBOL_GPL(nv_char_misc_unregister);

MODULE_DESCRIPTION("Shared nv_char core");
MODULE_LICENSE("GPL");
