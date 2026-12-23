// SPDX-License-Identifier: GPL-2.0
#include <linux/compat.h>
#include <linux/uaccess.h>
#include <linux/sched/signal.h>
#include "nv_fifo_ready.h"
#include <linux/kfifo.h>
#include <linux/semaphore.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include "nv_char.h"
#include "nv_fifo_uapi.h"
#include "../common/nv_stats.h"

#define FIFO_SIZE 16384
static int max_opens;
module_param(max_opens, int, 0444);
MODULE_PARM_DESC(max_opens, "Maximum open files (0 = unlimited)");

/* Test-only, scoped to this module instance. Never alter global fault knobs. */
static unsigned int fault_once;
module_param(fault_once, uint, 0400);
MODULE_PARM_DESC(fault_once, "Inject once: 0=off 1=open 2=write 3=read 4=init");
enum fifo_fault { FAIL_OPEN = 1, FAIL_WRITE, FAIL_READ, FAIL_INIT };
static atomic_t fault_pending;

static bool fifo_fail(enum fifo_fault point)
{
	return fault_once == point && atomic_xchg(&fault_pending, 0);
}

struct fifo_ctx {
	struct semaphore slots;
	struct nv_char_dev dev;
	struct mutex lock;
	struct fasync_struct *async;
	struct nv_fifo_status *status;
	struct nv_stats stats;
	atomic_t used;
	DECLARE_KFIFO(data, u8, FIFO_SIZE);
};
static struct fifo_ctx fifo;
static struct nv_char_driver driver = {
	.name = "nv_fifo", .owner = THIS_MODULE, .count = 1, .dev_mode = 0660,
};

/* Single writer under lock. Readers retry if sequence is odd or changed. */
static void publish(struct fifo_ctx *f)
{
	struct nv_fifo_status *s = f->status;
	u32 seq = s->sequence;

	lockdep_assert_held(&f->lock);
	WRITE_ONCE(s->sequence, seq + 1);
	smp_wmb();
	s->used = kfifo_len(&f->data);
	s->written = atomic64_read(&f->stats.tx_bytes);
	s->read = atomic64_read(&f->stats.rx_bytes);
	smp_store_release(&s->sequence, seq + 2);
	atomic_set(&f->used, s->used);
}

static int fifo_open(struct nv_char_dev *dev, struct inode *inode, struct file *file)
{
	struct fifo_ctx *f = dev->priv;
	int ret;

	/* Never wait for a slot while holding an open reference. */
	if (max_opens && down_trylock(&f->slots))
		return -EBUSY;
	ret = fifo_fail(FAIL_OPEN) ? -ENOMEM : stream_open(inode, file);
	if (ret && max_opens)
		up(&f->slots);
	return ret;
}

static int fifo_release(struct nv_char_dev *dev, struct inode *inode, struct file *file)
{
	struct fifo_ctx *f = dev->priv;

	if (max_opens)
		up(&f->slots);
	return 0;
}

static bool ready(struct fifo_ctx *f, bool write)
{
	int used = atomic_read(&f->used);

	return nv_fifo_ready(used, FIFO_SIZE, write);
}

static ssize_t transfer(struct nv_char_dev *dev, struct file *file,
			char __user *buf, size_t count, bool write)
{
	struct fifo_ctx *f = dev->priv;
	unsigned int copied = 0;
	int ret;

	if (!count)
		return 0;
	for (;;) {
		if (mutex_lock_interruptible(&f->lock))
			return -ERESTARTSYS;
		if (READ_ONCE(dev->removing)) {
			mutex_unlock(&f->lock);
			return -ENODEV;
		}
		if (ready(f, write))
			break;
		mutex_unlock(&f->lock);
		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(dev->wq, READ_ONCE(dev->removing) ||
					       ready(f, write));
		if (ret)
			return ret;
	}

	if (fifo_fail(write ? FAIL_WRITE : FAIL_READ)) {
		atomic64_inc(&f->stats.errors);
		mutex_unlock(&f->lock);
		return -EIO;
	}
	count = min_t(size_t, count, FIFO_SIZE);
	if (write)
		ret = kfifo_from_user(&f->data, buf, count, &copied);
	else
		ret = kfifo_to_user(&f->data, buf, count, &copied);
	if (ret)
		atomic64_inc(&f->stats.errors);
	if (copied) {
		atomic64_add(copied, write ? &f->stats.tx_bytes : &f->stats.rx_bytes);
		publish(f);
	}
	mutex_unlock(&f->lock);
	if (!copied)
		return ret;
	nv_char_wake(dev);
	kill_fasync(&f->async, SIGIO, write ? POLL_IN : POLL_OUT);
	return copied;
}

static ssize_t fifo_read(struct nv_char_dev *d, struct file *fp,
			 char __user *buf, size_t len, loff_t *pos)
{
	return transfer(d, fp, buf, len, false);
}

static ssize_t fifo_write(struct nv_char_dev *d, struct file *fp,
			  const char __user *buf, size_t len, loff_t *pos)
{
	return transfer(d, fp, (char __user *)buf, len, true);
}

static __poll_t fifo_poll(struct nv_char_dev *d, struct file *fp, poll_table *pt)
{
	struct fifo_ctx *f = d->priv;
	int n = atomic_read(&f->used);

	return (n ? EPOLLIN | EPOLLRDNORM : 0) |
	       (n < FIFO_SIZE ? EPOLLOUT | EPOLLWRNORM : 0);
}

static int fifo_async(struct nv_char_dev *d, int fd, struct file *fp, int on)
{
	struct fifo_ctx *f = d->priv;

	return fasync_helper(fd, fp, on, &f->async);
}

static long fifo_ioctl(struct nv_char_dev *d, struct file *fp,
		       unsigned int cmd, unsigned long arg)
{
	struct fifo_ctx *f = d->priv;
	struct nv_fifo_status status;

	if (cmd != NV_FIFO_STATUS)
		return -ENOTTY;
	mutex_lock(&f->lock);
	status = *f->status;
	mutex_unlock(&f->lock);
	return copy_to_user((void __user *)arg, &status, sizeof(status)) ? -EFAULT : 0;
}

#ifdef CONFIG_COMPAT
static long fifo_compat(struct nv_char_dev *d, struct file *fp,
			unsigned int cmd, unsigned long arg)
{
	return fifo_ioctl(d, fp, cmd, (unsigned long)compat_ptr(arg));
}
#endif

static int fifo_map(struct nv_char_dev *d, struct file *fp, struct vm_area_struct *vma)
{
	struct fifo_ctx *f = d->priv;

	if (vma->vm_pgoff || vma->vm_end - vma->vm_start != PAGE_SIZE)
		return -EINVAL;
	if (!(vma->vm_flags & VM_SHARED) || vma->vm_flags & (VM_WRITE | VM_EXEC))
		return -EACCES;
	vm_flags_clear(vma, VM_MAYWRITE | VM_MAYEXEC);
	vm_flags_set(vma, VM_DONTEXPAND | VM_DONTDUMP);
	return remap_vmalloc_range(vma, f->status, 0);
}

static const struct nv_char_ops ops = {
	.open = fifo_open, .release = fifo_release,
	.read = fifo_read, .write = fifo_write,
	.poll = fifo_poll, .fasync = fifo_async, .mmap = fifo_map,
	.unlocked_ioctl = fifo_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = fifo_compat,
#endif
};

static int __init fifo_init(void)
{
	int ret;

	if (max_opens < 0 || fault_once > FAIL_INIT)
		return -EINVAL;
	atomic_set(&fault_pending, !!fault_once);
	sema_init(&fifo.slots, max_opens);
	mutex_init(&fifo.lock);
	INIT_KFIFO(fifo.data);
	fifo.status = vmalloc_user(PAGE_SIZE);
	if (!fifo.status)
		return -ENOMEM;
	fifo.status->version = NV_FIFO_ABI;
	fifo.status->capacity = FIFO_SIZE;
	ret = nv_char_driver_register(&driver);
	if (ret)
		goto free_page_out;
	if (fifo_fail(FAIL_INIT))
		ret = -ENOMEM;
	else
		ret = nv_char_device_register(&driver, &fifo.dev, 0, "nv_fifo",
					      &ops, &fifo);
	if (ret) {
		nv_char_driver_unregister(&driver);
		goto free_page_out;
	}
	nv_stats_add(fifo.dev.debugfs_dir, &fifo.stats);
	return 0;
free_page_out:
	vfree(fifo.status);
	return ret;
}

static void __exit fifo_exit(void)
{
	nv_char_driver_unregister(&driver);
	vfree(fifo.status);
}
module_init(fifo_init);
module_exit(fifo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Bounded concurrent FIFO with read-only status mapping");
