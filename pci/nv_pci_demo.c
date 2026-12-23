// SPDX-License-Identifier: GPL-2.0
/*
 * Example: PCI driver using nv_pci framework
 *
 * Matches QEMU "edu" device (vendor 0x1234 device 0x11e9) or load without
 * hardware (driver registers, probe runs when device is present).
 *
 * QEMU:
 *   -device edu
 *
 * Load:  sudo insmod build/ko/nv_pci_core.ko && sudo insmod build/ko/nv_pci_demo.ko
 * Unload: sudo rmmod nv_pci_demo
 */

#include <linux/dma-mapping.h>
#include <linux/completion.h>
#include <linux/iopoll.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/pci.h>

#include "nv_pci.h"

#define DRV_NAME	"nv_pci_demo"

/* QEMU edu device (see qemu/hw/misc/edu.c) */
#define NV_PCI_DEMO_VENDOR	0x1234
#define NV_PCI_DEMO_DEVICE	0x11e9

struct demo_priv {
	void __iomem *mmio;
	resource_size_t mmio_len;
	struct completion done;
	spinlock_t irq_lock;
	bool armed;
};

static bool selftest;
module_param(selftest, bool, 0444);

static irqreturn_t edu_irq(int irq, void *data)
{
	struct demo_priv *p = data;
	u32 status;
	irqreturn_t handled = IRQ_NONE;

	spin_lock(&p->irq_lock);
	status = readl(p->mmio + 0x24);
	if (status && status != U32_MAX) {
		writel(status, p->mmio + 0x64);
		handled = IRQ_HANDLED;
		if ((status & BIT(8)) && p->armed && !(readl(p->mmio + 0x98) & 1)) {
			p->armed = false;
			complete(&p->done);
		}
	}
	spin_unlock(&p->irq_lock);
	return handled;
}

static int edu_test(struct nv_pci_dev *dev, struct demo_priv *p)
{
	struct device *parent = &dev->pdev->dev;
	void __iomem *bar = p->mmio;
	dma_addr_t addr;
	u32 cmd;
	u8 *buf;
	int ret, dir, i;

	if (p->mmio_len < 0x100 || (readl(bar + 0x98) & 1))
		return -EBUSY;
	ret = dma_set_mask_and_coherent(parent, DMA_BIT_MASK(28));
	if (ret)
		return ret;
	buf = dmam_alloc_coherent(parent, 4096, &addr, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	spin_lock_init(&p->irq_lock);
	init_completion(&p->done);
	writel(0x100, bar + 0x64);
	ret = nv_pci_request_irq(dev, edu_irq, DRV_NAME, IRQF_SHARED, p);
	if (ret)
		return ret;
	pci_set_master(dev->pdev);
	for (i = 0; i < 2048; i++)
		buf[i] = i ^ (i >> 8);
	memset(buf + 2048, 0, 2048);
	for (dir = 0; dir < 2; dir++) {
		spin_lock_irq(&p->irq_lock);
		reinit_completion(&p->done);
		writel(BIT(8), bar + 0x64);
		p->armed = true;
		writel(dir ? 0x40000 : addr, bar + 0x80);
		writel(0, bar + 0x84);
		writel(dir ? addr + 2048 : 0x40000, bar + 0x88);
		writel(0, bar + 0x8c);
		writel(2048, bar + 0x90);
		writel(5 | (dir << 1), bar + 0x98);
		spin_unlock_irq(&p->irq_lock);
		if (!wait_for_completion_timeout(&p->done, msecs_to_jiffies(2000))) {
			spin_lock_irq(&p->irq_lock);
			p->armed = false;
			spin_unlock_irq(&p->irq_lock);
			pci_clear_master(dev->pdev);
			ret = readl_poll_timeout(bar + 0x98, cmd, !(cmd & 1),
						 1000, 1000000);
			if (ret)
				dev_err(parent, "EDU busy after timeout, bus mastering disabled\n");
			writel(BIT(8), bar + 0x64);
			nv_pci_free_irq(dev);
			return -ETIMEDOUT;
		}
	}
	pci_clear_master(dev->pdev);
	nv_pci_free_irq(dev);
	if (memcmp(buf, buf + 2048, 2048))
		return -EIO;
	dev_info(parent, "EDU DMA round trip verified\n");
	return 0;
}

static int demo_probe(struct nv_pci_dev *dev, const struct pci_device_id *id)
{
	struct demo_priv *priv;
	int ret;

	priv = devm_kzalloc(nv_pci_dev_device(dev), sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	if (!devm_request_mem_region(&dev->pdev->dev, nv_pci_bar_start(dev, 0),
				     nv_pci_bar_len(dev, 0), DRV_NAME))
		return -EBUSY;
	ret = nv_pci_iomap_bar(dev, 0, 0);
	if (ret)
		return ret;

	priv->mmio = dev->bar[0];
	priv->mmio_len = nv_pci_bar_len(dev, 0);
	dev->priv = priv;

	{
		resource_size_t bar0 = nv_pci_bar_start(dev, 0);

		pci_info(dev->pdev,
			 "nv_pci_demo: BAR0 %pa len %pa (edu or compatible)\n",
			 &bar0, &priv->mmio_len);
	}
	return selftest ? edu_test(dev, priv) : 0;
}

static void demo_remove(struct nv_pci_dev *dev)
{
	struct demo_priv *priv = dev->priv;

	if (priv)
		nv_pci_iounmap_bar(dev, 0);
	dev->priv = NULL;
}

static const struct nv_pci_ops demo_ops = {
	.probe	= demo_probe,
	.remove	= demo_remove,
};

static struct nv_pci_driver demo_driver;

static const struct pci_device_id demo_ids[] = {
	{
		PCI_DEVICE(NV_PCI_DEMO_VENDOR, NV_PCI_DEMO_DEVICE),
		.driver_data = (kernel_ulong_t)&demo_driver,
	},
	{ }
};
MODULE_DEVICE_TABLE(pci, demo_ids);

static int __init demo_init(void)
{
	demo_driver.flags = NV_PCI_FLAG_SKIP_MWI | NV_PCI_FLAG_SKIP_SET_MASTER;
	demo_driver.name = DRV_NAME;
	demo_driver.owner = THIS_MODULE;
	demo_driver.id_table = demo_ids;
	demo_driver.ops = &demo_ops;

	return nv_pci_driver_register(&demo_driver);
}

static void __exit demo_exit(void)
{
	nv_pci_driver_unregister(&demo_driver);
}

module_init(demo_init);
module_exit(demo_exit);

MODULE_AUTHOR("LinuxDriverFramework");
MODULE_DESCRIPTION("PCI demo driver (QEMU edu)");
MODULE_LICENSE("GPL");
