// SPDX-License-Identifier: GPL-2.0
/*
 * LinuxDriverFramework - block device helper implementation
 */

#include <linux/blkdev.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/slab.h>
#include "../common/nv_compat.h"

#include "nv_block.h"

#ifndef BLK_DEF_MAX_SECTORS_CAP
#define BLK_DEF_MAX_SECTORS_CAP BLK_SAFE_MAX_SECTORS
#endif

static struct nv_block_dev *nv_block_dev_from_disk(struct gendisk *disk)
{
	return disk ? disk->private_data : NULL;
}

static int nv_block_get_ref(struct nv_block_dev *dev, bool need_module)
{
	struct module *owner;

	if (!dev)
		return -ENODEV;

	mutex_lock(&dev->state_lock);
	if (dev->removing) {
		mutex_unlock(&dev->state_lock);
		return -ENODEV;
	}
	owner = dev->driver ? dev->driver->owner : NULL;
	if (need_module && (!owner || !try_module_get(owner))) {
		mutex_unlock(&dev->state_lock);
		return -ENODEV;
	}
	refcount_inc(&dev->refs);
	mutex_unlock(&dev->state_lock);
	return 0;
}

static void nv_block_put_ref(struct nv_block_dev *dev, bool module_ref)
{
	struct module *owner = dev->driver ? dev->driver->owner : NULL;

	if (refcount_dec_and_test(&dev->refs))
		complete(&dev->drained);
	if (module_ref && owner)
		module_put(owner);
}

static void nv_block_submit_bio(struct bio *bio)
{
	struct nv_block_dev *dev;
	blk_status_t st = BLK_STS_IOERR;

	if (!bio || !bio->bi_bdev || !bio->bi_bdev->bd_disk)
		return;

	dev = nv_block_dev_from_disk(bio->bi_bdev->bd_disk);
	if (nv_block_get_ref(dev, true))
		goto out;
	if (dev->ops && dev->ops->submit_bio)
		st = dev->ops->submit_bio(dev, bio);
	nv_block_put_ref(dev, true);
out:
	bio->bi_status = st;
	bio_endio(bio);
}

static int nv_block_open(struct gendisk *disk, blk_mode_t mode)
{
	struct nv_block_dev *dev = nv_block_dev_from_disk(disk);
	int ret;

	ret = nv_block_get_ref(dev, true);
	if (ret)
		return ret;

	if (dev->ops && dev->ops->open) {
		ret = dev->ops->open(dev, disk, mode);
		if (ret)
			nv_block_put_ref(dev, true);
		return ret;
	}

	return 0;
}

static void nv_block_release(struct gendisk *disk)
{
	struct nv_block_dev *dev = nv_block_dev_from_disk(disk);

	if (dev->ops && dev->ops->release)
		dev->ops->release(dev, disk);
	nv_block_put_ref(dev, true);
}

static int nv_block_ioctl(struct block_device *bdev, blk_mode_t mode,
			   unsigned int cmd, unsigned long arg)
{
	struct nv_block_dev *dev = nv_block_dev_from_disk(bdev->bd_disk);

	if (dev->ops && dev->ops->ioctl)
		return dev->ops->ioctl(dev, bdev, mode, cmd, arg);

	return -ENOTTY;
}

static const struct block_device_operations nv_block_bdops = {
	.owner		= THIS_MODULE,
	.submit_bio	= nv_block_submit_bio,
	.open		= nv_block_open,
	.release	= nv_block_release,
	.ioctl		= nv_block_ioctl,
};

int nv_block_driver_register(struct nv_block_driver *drv)
{
	if (!drv || !drv->name || !drv->count || !drv->owner)
		return -EINVAL;

	drv->devices = kcalloc(drv->count, sizeof(*drv->devices), GFP_KERNEL);
	if (!drv->devices)
		return -ENOMEM;

	return 0;
}
EXPORT_SYMBOL_GPL(nv_block_driver_register);

void nv_block_driver_unregister(struct nv_block_driver *drv)
{
	unsigned int i;

	if (!drv)
		return;

	if (drv->devices) {
		for (i = 0; i < drv->count; i++) {
			if (drv->devices[i])
				nv_block_device_unregister(drv->devices[i]);
		}
		kfree(drv->devices);
		drv->devices = NULL;
	}
}
EXPORT_SYMBOL_GPL(nv_block_driver_unregister);

/* Present a single ERR_PTR contract to the registration path. */
static struct gendisk *nv_block_alloc_disk(unsigned int block_size)
{
#if !NV_BIO_LIMITS
	struct gendisk *disk = blk_alloc_disk(NUMA_NO_NODE);

	if (!disk)
		return ERR_PTR(-ENOMEM);
	blk_queue_logical_block_size(disk->queue, block_size);
	blk_queue_physical_block_size(disk->queue, block_size);
	blk_queue_max_hw_sectors(disk->queue, BLK_DEF_MAX_SECTORS_CAP);
	return disk;
#else
	struct queue_limits lim = {
		.logical_block_size = block_size,
		.physical_block_size = block_size,
		.max_hw_sectors = BLK_DEF_MAX_SECTORS_CAP,
		.max_sectors = BLK_DEF_MAX_SECTORS_CAP,
	};

	return blk_alloc_disk(&lim, NUMA_NO_NODE);
#endif
}

int nv_block_device_register(struct nv_block_driver *drv,
			      struct nv_block_dev *dev, unsigned int index,
			      const char *name, const struct nv_block_ops *ops,
			      void *priv, sector_t capacity_sectors,
			      unsigned int logical_block_size)
{
	int ret;

	if (!drv || !dev || !name || !ops || !ops->submit_bio ||
	    index >= drv->count || !capacity_sectors)
		return -EINVAL;

	if (dev->registered)
		return -EBUSY;

	if (!logical_block_size)
		logical_block_size = 512;

	dev->driver = drv;
	dev->index = index;
	dev->name = name;
	dev->ops = ops;
	dev->priv = priv;
	dev->capacity = capacity_sectors;
	dev->logical_block_size = logical_block_size;
	mutex_init(&dev->state_lock);
	refcount_set(&dev->refs, 1);
	init_completion(&dev->drained);
	dev->removing = false;

	dev->disk = nv_block_alloc_disk(logical_block_size);
	if (IS_ERR(dev->disk)) {
		ret = PTR_ERR(dev->disk);
		dev->disk = NULL;
		return ret;
	}

	dev->disk->fops = &nv_block_bdops;
	dev->disk->private_data = dev;
	strscpy(dev->disk->disk_name, name, DISK_NAME_LEN);
	set_capacity(dev->disk, capacity_sectors);
	dev->registered = true;

	ret = add_disk(dev->disk);
	if (ret) {
		dev->registered = false;
		put_disk(dev->disk);
		dev->disk = NULL;
		return ret;
	}

	drv->devices[index] = dev;
	return 0;
}
EXPORT_SYMBOL_GPL(nv_block_device_register);

void nv_block_device_unregister(struct nv_block_dev *dev)
{
	if (!dev || !dev->registered)
		return;

	mutex_lock(&dev->state_lock);
	dev->removing = true;
	mutex_unlock(&dev->state_lock);

	if (dev->driver && dev->driver->devices)
		dev->driver->devices[dev->index] = NULL;

	if (dev->disk) {
		del_gendisk(dev->disk);
		put_disk(dev->disk);
		dev->disk = NULL;
	}
	if (!refcount_dec_and_test(&dev->refs))
		wait_for_completion(&dev->drained);

	dev->registered = false;
}
EXPORT_SYMBOL_GPL(nv_block_device_unregister);

MODULE_AUTHOR("LinuxDriverFramework");
MODULE_DESCRIPTION("Block device framework for LinuxDriverFramework");
MODULE_LICENSE("GPL");
