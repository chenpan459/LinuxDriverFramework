// SPDX-License-Identifier: GPL-2.0
/*
 * Example: USB interface driver using nv_usb framework
 *
 * Matches the classic usb-skeleton test IDs (NetChip 0525:a4a7) when present.
 * Without a matching device the module loads but probe is not called.
 *
 * Test with dummy HCD + gadget (see usb/README.md).
 *
 * Load:   sudo insmod build/ko/nv_usb_core.ko && sudo insmod build/ko/nv_usb_demo.ko
 * Unload: sudo rmmod nv_usb_demo
 */

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/usb.h>

#include "nv_usb.h"

#define DRV_NAME	"nv_usb_demo"

/* Same placeholder as kernel usb-skeleton sample */
#define NV_USB_DEMO_VENDOR	0x0525
#define NV_USB_DEMO_PRODUCT	0xa4a7

static unsigned int async_rx;
module_param(async_rx, uint, 0444);

struct rx_slot {
	struct urb *urb;
	struct delayed_work retry;
	unsigned int errors;
	int status;
	bool running;
	atomic64_t bytes;
};

struct demo_priv {
	/* USB core serializes probe, PM and disconnect for this interface. */
	bool paused;
	unsigned int count;
	struct rx_slot slots[8];
};

static void rx_done(struct urb *urb)
{
	struct rx_slot *slot = urb->context;

	if (!READ_ONCE(slot->running))
		return;
	slot->status = urb->status;
	if (!slot->status) {
		slot->errors = 0;
		atomic64_add(urb->actual_length, &slot->bytes);
	}
	schedule_delayed_work(&slot->retry, slot->status ? msecs_to_jiffies(100) : 0);
}

static void rx_submit(struct work_struct *work)
{
	struct rx_slot *slot = container_of(to_delayed_work(work), struct rx_slot, retry);
	struct urb *urb = slot->urb;
	int ret = 0;

	if (!READ_ONCE(slot->running))
		return;
	if (slot->status) {
		if (++slot->errors > 3 || slot->status == -ESHUTDOWN ||
		    slot->status == -ENODEV) {
			dev_warn(&urb->dev->dev, "RX stopped (%d)\n", slot->status);
			return;
		}
		if (slot->status == -EPIPE)
			ret = usb_clear_halt(urb->dev, urb->pipe);
	}
	if (!ret && READ_ONCE(slot->running))
		ret = usb_submit_urb(urb, GFP_KERNEL);
	if (ret && READ_ONCE(slot->running)) {
		slot->status = ret;
		schedule_delayed_work(&slot->retry, msecs_to_jiffies(100));
	}
}

static void rx_stop(struct nv_usb_dev *dev)
{
	struct demo_priv *p = dev->priv;
	unsigned int i;

	if (p->paused)
		return;
	p->paused = true;
	for (i = 0; i < p->count; i++)
		WRITE_ONCE(p->slots[i].running, false);
	for (i = 0; i < p->count; i++) {
		struct rx_slot *slot = &p->slots[i];

		/* Reject racing submissions until resume, then drain queued retries. */
		usb_poison_urb(slot->urb);
		cancel_delayed_work_sync(&slot->retry);
	}
}

static int rx_suspend(struct nv_usb_dev *dev, pm_message_t state)
{
	rx_stop(dev);
	return 0;
}

static int rx_resume(struct nv_usb_dev *dev)
{
	struct demo_priv *p = dev->priv;
	unsigned int i;

	for (i = 0; i < p->count; i++) {
		struct rx_slot *slot = &p->slots[i];

		if (p->paused)
			usb_unpoison_urb(slot->urb);
		slot->errors = 0;
		slot->status = 0;
		WRITE_ONCE(slot->running, true);
		schedule_delayed_work(&slot->retry, 0);
	}
	p->paused = false;
	return 0;
}

static void demo_disconnect(struct nv_usb_dev *dev)
{
	struct demo_priv *p = dev->priv;

	rx_stop(dev);
	while (p->count) {
		struct rx_slot *slot = &p->slots[--p->count];

		dev_info(nv_usb_dev_device(dev), "RX bytes %lld\n",
			 atomic64_read(&slot->bytes));
		usb_free_urb(slot->urb);
	}
	dev->priv = NULL;
}

static int demo_probe(struct nv_usb_dev *dev, const struct usb_device_id *id)
{
	struct device *parent = nv_usb_dev_device(dev);
	struct demo_priv *p;
	int ret = nv_usb_find_endpoints(dev);

	if (ret)
		return ret;
	if (async_rx > 8 || (async_rx && !dev->eps.bulk_in_addr))
		return -EINVAL;
	p = devm_kzalloc(parent, sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;
	dev->priv = p;
	while (p->count < async_rx) {
		struct rx_slot *slot = &p->slots[p->count];
		void *buf = devm_kmalloc(parent, 4096, GFP_KERNEL);

		slot->urb = usb_alloc_urb(0, GFP_KERNEL);
		if (!buf || !slot->urb) {
			usb_free_urb(slot->urb);
			demo_disconnect(dev);
			return -ENOMEM;
		}
		INIT_DELAYED_WORK(&slot->retry, rx_submit);
		usb_fill_bulk_urb(slot->urb, dev->udev,
				  usb_rcvbulkpipe(dev->udev, dev->eps.bulk_in_addr),
				  buf, 4096, rx_done, slot);
		p->count++;
	}
	return rx_resume(dev);
}

static const struct nv_usb_ops demo_ops = {
	.probe = demo_probe,
	.disconnect = demo_disconnect,
	.suspend = rx_suspend,
	.resume = rx_resume,
	.reset_resume = rx_resume,
	.shutdown = rx_stop,
};

static struct nv_usb_driver demo_driver;

static const struct usb_device_id demo_ids[] = {
	{
		USB_DEVICE(NV_USB_DEMO_VENDOR, NV_USB_DEMO_PRODUCT),
		.driver_info = (kernel_ulong_t)&demo_driver,
	},
	{ }
};
MODULE_DEVICE_TABLE(usb, demo_ids);

static int __init demo_init(void)
{
	demo_driver.name = DRV_NAME;
	demo_driver.owner = THIS_MODULE;
	demo_driver.id_table = demo_ids;
	demo_driver.ops = &demo_ops;

	return nv_usb_driver_register(&demo_driver);
}

static void __exit demo_exit(void)
{
	nv_usb_driver_unregister(&demo_driver);
}

module_init(demo_init);
module_exit(demo_exit);

MODULE_AUTHOR("LinuxDriverFramework");
MODULE_DESCRIPTION("USB demo driver (usb-skeleton IDs)");
MODULE_LICENSE("GPL");
