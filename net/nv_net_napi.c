// SPDX-License-Identifier: GPL-2.0
#include <linux/etherdevice.h>
#include <linux/module.h>

#define LOOP_QUEUES 4

struct loop_ctx {
	struct napi_struct napi;
	struct sk_buff_head pending;
	atomic64_t dropped;
	u16 index;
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
		dev_sw_netstats_rx_add(dev, skb->len);
		skb_record_rx_queue(skb, ctx->index);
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

	ctx += skb_get_queue_mapping(skb) % LOOP_QUEUES;
	if (skb_queue_len_lockless(&ctx->pending) >= 256 || !pskb_may_pull(skb, ETH_HLEN)) {
		atomic64_inc(&ctx->dropped);
		dev_kfree_skb_any(skb);
		return NETDEV_TX_OK;
	}
	dev_sw_netstats_tx_add(dev, 1, skb->len);
	skb_scrub_packet(skb, true);
	skb_queue_tail(&ctx->pending, skb);
	napi_schedule(&ctx->napi);
	return NETDEV_TX_OK;
}

static int loop_open(struct net_device *dev)
{
	struct loop_ctx *ctx = netdev_priv(dev);
	int i;

	for (i = 0; i < LOOP_QUEUES; i++)
		napi_enable(&ctx[i].napi);
	netif_tx_start_all_queues(dev);
	return 0;
}

static int loop_stop(struct net_device *dev)
{
	struct loop_ctx *ctx = netdev_priv(dev);
	int i;

	netif_tx_disable(dev);
	for (i = 0; i < LOOP_QUEUES; i++) {
		napi_disable(&ctx[i].napi);
		skb_queue_purge(&ctx[i].pending);
	}
	return 0;
}

static void loop_stats(struct net_device *dev, struct rtnl_link_stats64 *stats)
{
	struct loop_ctx *ctx = netdev_priv(dev);
	int i;

	dev_get_tstats64(dev, stats);
	for (i = 0; i < LOOP_QUEUES; i++)
		stats->tx_dropped += atomic64_read(&ctx[i].dropped);
}

static const struct net_device_ops loop_ops = {
	.ndo_get_stats64 = loop_stats,
	.ndo_open = loop_open,
	.ndo_stop = loop_stop,
	.ndo_start_xmit = loop_tx,
};

static int __init loop_init(void)
{
	struct loop_ctx *ctx;
	int i, ret;

	loopdev = alloc_etherdev_mqs(sizeof(*ctx) * LOOP_QUEUES, LOOP_QUEUES, LOOP_QUEUES);
	if (!loopdev)
		return -ENOMEM;
	ctx = netdev_priv(loopdev);
	loopdev->pcpu_stat_type = NETDEV_PCPU_STAT_TSTATS;
	strscpy(loopdev->name, "nvloop_test", IFNAMSIZ);
	eth_hw_addr_random(loopdev);
	loopdev->netdev_ops = &loop_ops;
	for (i = 0; i < LOOP_QUEUES; i++) {
		ctx[i].index = i;
		skb_queue_head_init(&ctx[i].pending);
		netif_napi_add(loopdev, &ctx[i].napi, loop_poll);
	}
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
