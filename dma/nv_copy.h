/* SPDX-License-Identifier: GPL-2.0 */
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
static struct dma_chan *nv_copy_channel(void)
{
	dma_cap_mask_t mask;

	dma_cap_zero(mask);
	dma_cap_set(DMA_MEMCPY, mask);
	return dma_request_channel(mask, can_stop, NULL);
}

static int nv_copy_run(struct dma_chan *chan, const atomic_t *stop)
{
	DECLARE_COMPLETION_ONSTACK(done);
	unsigned long deadline;
	struct dma_async_tx_descriptor *tx;
	struct device *dev;
	dma_addr_t src_dma, dst_dma;
	u8 *src, *dst;
	dma_cookie_t cookie;
	int ret = -ENOMEM;
	unsigned int i;

	dev = dmaengine_get_dma_device(chan);
	src = dma_alloc_coherent(dev, SZ_4K, &src_dma, GFP_KERNEL);
	if (!src)
		return -ENOMEM;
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
	deadline = jiffies + msecs_to_jiffies(3000);
	while (!wait_for_completion_timeout(&done, msecs_to_jiffies(20))) {
		if (stop && atomic_read(stop))
			ret = -ECANCELED;
		else if (time_after_eq(jiffies, deadline))
			ret = -ETIMEDOUT;
		else
			continue;
		if (dmaengine_terminate_sync(chan)) {
			/* Never free a buffer or callback context still owned by DMA. */
			dev_err(dev, "DMA termination failed, waiting for completion\n");
			wait_for_completion(&done);
		}
		goto sync;
	}
	if (dma_async_is_tx_complete(chan, cookie, NULL, NULL) == DMA_COMPLETE &&
		   !memcmp(src, dst, SZ_4K)) {
		pr_info("nv_dma_copy: 4096 bytes verified\n");
		ret = 0;
	}
sync:
	dmaengine_synchronize(chan);
free_dst:
	dma_free_coherent(dev, SZ_4K, dst, dst_dma);
free_src:
	dma_free_coherent(dev, SZ_4K, src, src_dma);
	return ret;
}

