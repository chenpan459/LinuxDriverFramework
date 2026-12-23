// SPDX-License-Identifier: GPL-2.0
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/module.h>
#include <linux/completion.h>
#include <linux/sizes.h>

static void copy_done(void *data)
{
	complete(data);
}

static bool can_stop(struct dma_chan *chan, void *unused)
{
	return chan->device->device_terminate_all && chan->device->device_synchronize;
}

/* One transfer on an exclusive memcpy channel. */
static int __init copy_init(void)
{
	DECLARE_COMPLETION_ONSTACK(done);
	dma_cap_mask_t mask;
	struct dma_chan *chan;
	struct dma_async_tx_descriptor *tx;
	struct device *dev;
	dma_addr_t src_dma, dst_dma;
	u8 *src, *dst;
	dma_cookie_t cookie;
	int ret = -ENOMEM;
	unsigned int i;

	dma_cap_zero(mask);
	dma_cap_set(DMA_MEMCPY, mask);
	chan = dma_request_channel(mask, can_stop, NULL);
	if (!chan)
		return -ENODEV;
	dev = dmaengine_get_dma_device(chan);
	src = dma_alloc_coherent(dev, SZ_4K, &src_dma, GFP_KERNEL);
	if (!src)
		goto release;
	dst = dma_alloc_coherent(dev, SZ_4K, &dst_dma, GFP_KERNEL);
	if (!dst)
		goto free_src;
	for (i = 0; i < SZ_4K; i++)
		src[i] = i ^ (i >> 8);
	memset(dst, 0, SZ_4K);
	ret = -EIO;
	tx = dmaengine_prep_dma_memcpy(chan, dst_dma, src_dma, SZ_4K,
				       DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
	if (!tx)
		goto free_dst;
	tx->callback = copy_done;
	tx->callback_param = &done;
	cookie = dmaengine_submit(tx);
	if (dma_submit_error(cookie))
		goto free_dst;
	dma_async_issue_pending(chan);
	if (!wait_for_completion_timeout(&done, msecs_to_jiffies(3000))) {
		ret = -ETIMEDOUT;
		if (dmaengine_terminate_sync(chan))
			wait_for_completion(&done);
	} else if (dma_async_is_tx_complete(chan, cookie, NULL, NULL) == DMA_COMPLETE &&
		   !memcmp(src, dst, SZ_4K)) {
		pr_info("nv_dma_copy: 4096 bytes verified\n");
		ret = 0;
	}
	dmaengine_synchronize(chan);
free_dst:
	dma_free_coherent(dev, SZ_4K, dst, dst_dma);
free_src:
	dma_free_coherent(dev, SZ_4K, src, src_dma);
release:
	dma_release_channel(chan);
	return ret;
}

static void __exit copy_exit(void) {}
module_init(copy_init);
module_exit(copy_exit);
MODULE_LICENSE("GPL");
