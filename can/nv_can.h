/* SPDX-License-Identifier: GPL-2.0 */
/*
 * LinuxDriverFramework - CAN (SocketCAN) device helper layer
 */
#ifndef _NV_CAN_H_
#define _NV_CAN_H_

#include <linux/can/dev.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/skbuff.h>
#include <linux/types.h>

struct nv_can_dev;

/**
 * struct nv_can_ops - CAN controller callbacks
 */
struct nv_can_ops {
	int (*do_set_mode)(struct nv_can_dev *dev, enum can_mode mode);
	int (*do_set_bittiming)(struct nv_can_dev *dev);
	int (*do_get_state)(struct nv_can_dev *dev, enum can_state *state);
	netdev_tx_t (*start_xmit)(struct nv_can_dev *dev, struct sk_buff *skb);
};

/**
 * struct nv_can_netdev_priv - SocketCAN private data, can_priv must be first
 */
struct nv_can_netdev_priv {
	struct can_priv can;
	struct nv_can_dev *ncan;
};

/**
 * struct nv_can_dev - one CAN network interface
 */
struct nv_can_dev {
	struct net_device *netdev;
	struct module *owner;
	const struct nv_can_ops *ops;
	void *priv;

	const struct can_bittiming_const *bittiming_const;
	unsigned int echo_skb_max;
	u32 clock_hz; /* Required when using a bit timing table. */
	u32 ctrlmode_supported; /* Defaults to CAN_CTRLMODE_LOOPBACK. */
	bool registered;
	bool module_ref;
};

int nv_can_netdev_register(struct nv_can_dev *dev, const char *ifname,
			   const struct nv_can_ops *ops, void *priv,
			   const struct can_bittiming_const *btc,
			   unsigned int echo_skb_max);
void nv_can_netdev_unregister(struct nv_can_dev *dev);

struct nv_can_netdev_priv *nv_can_ndpriv(struct net_device *netdev);
struct nv_can_dev *nv_can_dev_from_netdev(struct net_device *netdev);
struct can_priv *nv_can_cpriv(struct net_device *netdev);

int nv_can_rx_frame(struct nv_can_dev *dev, struct can_frame *cf);
/* Consumes skb on every return path, including drops. */
int nv_can_rx_skb(struct nv_can_dev *dev, struct sk_buff *skb);

#endif /* _NV_CAN_H_ */
