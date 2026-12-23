// SPDX-License-Identifier: GPL-2.0
#include <linux/etherdevice.h>
#include <linux/module.h>

struct loop_ctx {
	struct napi_struct napi;
	struct sk_buff_head pending;
};

static struct net_device *loopdev;

static int loop_poll(struct napi_struct *napi, int budget)
{
	struct loop_ctx *ctx = container_of(napi, struct loop_ctx, napi);
	struct net_device *dev = napi->dev;
	int done = 0;

	while (done < budget) {
		struct sk_buff *skb = skb_dequeue(&ctx->pending);

		if (!skb)
			break;
		dev->stats.rx_packets++;
		dev->stats.rx_bytes += skb->len;
		skb->protocol = eth_type_trans(skb, dev);
		napi_gro_receive(napi, skb);
		done++;
	}
	if (done < budget)
		napi_complete_done(napi, done);
	return done;
}

static netdev_tx_t loop_tx(struct sk_buff *skb, struct net_device *dev)
{
	struct loop_ctx *ctx = netdev_priv(dev);

	if (skb_queue_len(&ctx->pending) >= 256 || !pskb_may_pull(skb, ETH_HLEN)) {
		dev->stats.tx_dropped++;
		dev_kfree_skb_any(skb);
		return NETDEV_TX_OK;
	}
	dev->stats.tx_packets++;
	dev->stats.tx_bytes += skb->len;
	skb_scrub_packet(skb, true);
	skb_queue_tail(&ctx->pending, skb);
	napi_schedule(&ctx->napi);
	return NETDEV_TX_OK;
}

static int loop_open(struct net_device *dev)
{
	struct loop_ctx *ctx = netdev_priv(dev);

	napi_enable(&ctx->napi);
	netif_start_queue(dev);
	return 0;
}

static int loop_stop(struct net_device *dev)
{
	struct loop_ctx *ctx = netdev_priv(dev);

	netif_tx_disable(dev);
	napi_disable(&ctx->napi);
	skb_queue_purge(&ctx->pending);
	return 0;
}

static const struct net_device_ops loop_ops = {
	.ndo_open = loop_open,
	.ndo_stop = loop_stop,
	.ndo_start_xmit = loop_tx,
};

static int __init loop_init(void)
{
	struct loop_ctx *ctx;
	int ret;

	loopdev = alloc_etherdev(sizeof(*ctx));
	if (!loopdev)
		return -ENOMEM;
	ctx = netdev_priv(loopdev);
	skb_queue_head_init(&ctx->pending);
	strscpy(loopdev->name, "nvloop_test", IFNAMSIZ);
	eth_hw_addr_random(loopdev);
	loopdev->netdev_ops = &loop_ops;
	netif_napi_add(loopdev, &ctx->napi, loop_poll);
	ret = register_netdev(loopdev);
	if (ret)
		free_netdev(loopdev);
	return ret;
}

static void __exit loop_exit(void)
{
	unregister_netdev(loopdev);
	free_netdev(loopdev);
}
module_init(loop_init);
module_exit(loop_exit);
MODULE_LICENSE("GPL");
