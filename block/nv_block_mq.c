// SPDX-License-Identifier: GPL-2.0
#include <linux/blk-mq.h>
#include <linux/highmem.h>
#include <linux/module.h>
#include <linux/sizes.h>
#include <linux/vmalloc.h>
#include "../common/nv_compat.h"

#define RAM_SIZE SZ_16M
static u8 *ram;
static struct gendisk *disk;
static DEFINE_SPINLOCK(ram_lock);

static blk_status_t ram_queue(struct blk_mq_hw_ctx *hctx,
			     const struct blk_mq_queue_data *bd)
{
	struct request *rq = bd->rq;
	struct req_iterator iter;
	struct bio_vec bv;
	size_t off;
	unsigned int op = req_op(rq);

	if (op != REQ_OP_READ && op != REQ_OP_WRITE && op != REQ_OP_FLUSH)
		return BLK_STS_NOTSUPP;
	if (op != REQ_OP_FLUSH &&
	    (blk_rq_pos(rq) >= RAM_SIZE >> SECTOR_SHIFT ||
	     blk_rq_bytes(rq) > RAM_SIZE - (blk_rq_pos(rq) << SECTOR_SHIFT)))
		return BLK_STS_IOERR;
	blk_mq_start_request(rq);
	off = blk_rq_pos(rq) << SECTOR_SHIFT;
	rq_for_each_segment(bv, rq, iter) {
		void *base = kmap_local_page(bv.bv_page);

		spin_lock(&ram_lock);
		if (op == REQ_OP_WRITE)
			memcpy(ram + off, base + bv.bv_offset, bv.bv_len);
		else
			memcpy(base + bv.bv_offset, ram + off, bv.bv_len);
		spin_unlock(&ram_lock);
		kunmap_local(base);
		off += bv.bv_len;
	}
	blk_mq_end_request(rq, BLK_STS_OK);
	return BLK_STS_OK;
}

static const struct blk_mq_ops mq_ops = { .queue_rq = ram_queue };
static const struct block_device_operations ram_ops = { .owner = THIS_MODULE };
static struct blk_mq_tag_set tags = {
	.ops = &mq_ops,
	.queue_depth = 64,
	.numa_node = NUMA_NO_NODE,
	.flags = BLK_MQ_F_SHOULD_MERGE,
};

static int __init ram_init(void)
{
	int ret;

	ram = vzalloc(RAM_SIZE);
	if (!ram)
		return -ENOMEM;
	tags.nr_hw_queues = min_t(unsigned int, 4, num_online_cpus());
	ret = blk_mq_alloc_tag_set(&tags);
	if (ret)
		goto free_ram;
#if NV_MQ_LIMITS
	disk = blk_mq_alloc_disk(&tags, NULL, ram);
#else
	disk = blk_mq_alloc_disk(&tags, ram);
#endif
	if (IS_ERR(disk)) {
		ret = PTR_ERR(disk);
		goto free_tags;
	}
	disk->fops = &ram_ops;
	disk->flags |= GENHD_FL_NO_PART;
	strscpy(disk->disk_name, "nv_mq", DISK_NAME_LEN);
	set_capacity(disk, RAM_SIZE >> SECTOR_SHIFT);
	ret = add_disk(disk);
	if (!ret)
		return 0;
	put_disk(disk);
free_tags:
	blk_mq_free_tag_set(&tags);
free_ram:
	vfree(ram);
	return ret;
}

static void __exit ram_exit(void)
{
	del_gendisk(disk);
	put_disk(disk);
	blk_mq_free_tag_set(&tags);
	vfree(ram);
}
module_init(ram_init);
module_exit(ram_exit);
MODULE_LICENSE("GPL");
