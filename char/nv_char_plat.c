// SPDX-License-Identifier: GPL-2.0
/*
 * Example: platform + devm (chrdev region/class auto-released on device unbind)
 */

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/idr.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "nv_char.h"

#define PLAT_DEV_NAME	"nv_plat"

struct plat_priv {
	char *buf;
	size_t len;
	struct mutex lock;
};

struct plat_ctx {
	int id;
	struct nv_char_driver drv;
	struct nv_char_dev dev;
	struct plat_priv priv;
};

static DEFINE_IDA(plat_ids);
static struct platform_device *demo_pdev;

static void release_id(void *data)
{
	struct plat_ctx *ctx = data;

	ida_free(&plat_ids, ctx->id);
}

static ssize_t plat_read(struct nv_char_dev *dev, struct file *filp,
			 char __user *buf, size_t count, loff_t *ppos)
{
	struct plat_priv *priv = dev->priv;
	size_t avail;
	ssize_t ret;

	if (!priv || *ppos < 0)
		return -EINVAL;

	mutex_lock(&priv->lock);
	avail = priv->len;
	if (*ppos >= avail) {
		ret = 0;
		goto out;
	}
	avail -= *ppos;
	if (count > avail)
		count = avail;

	if (copy_to_user(buf, priv->buf + *ppos, count)) {
		ret = -EFAULT;
		goto out;
	}

	*ppos += count;
	ret = count;
out:
	mutex_unlock(&priv->lock);
	return ret;
}

static ssize_t plat_write(struct nv_char_dev *dev, struct file *filp,
			  const char __user *buf, size_t count, loff_t *ppos)
{
	struct plat_priv *priv = dev->priv;
	ssize_t ret;

	if (!priv)
		return -EINVAL;

	if (count > PAGE_SIZE)
		count = PAGE_SIZE;

	mutex_lock(&priv->lock);
	if (copy_from_user(priv->buf, buf, count)) {
		ret = -EFAULT;
		goto out;
	}

	priv->len = count;
	*ppos = count;
	ret = count;
out:
	mutex_unlock(&priv->lock);
	return ret;
}

static const struct nv_char_ops plat_ops = {
	.read	= plat_read,
	.write	= plat_write,
};

static void nv_char_plat_unregister(void *data)
{
	nv_char_driver_unregister_devm(data);
}

static int nv_char_plat_probe(struct platform_device *pdev)
{
	struct device *parent = &pdev->dev;
	struct plat_ctx *ctx;
	const char *name;
	int ret;

	ctx = devm_kzalloc(parent, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;
	ctx->id = ida_alloc(&plat_ids, GFP_KERNEL);
	if (ctx->id < 0)
		return ctx->id;
	ret = devm_add_action_or_reset(parent, release_id, ctx);
	if (ret)
		return ret;

	name = ctx->id ? devm_kasprintf(parent, GFP_KERNEL, "nv_plat%d", ctx->id)
		       : PLAT_DEV_NAME;
	ctx->drv.name = devm_kasprintf(parent, GFP_KERNEL, "nv_char_plat%d", ctx->id);
	ctx->priv.buf = devm_kzalloc(parent, PAGE_SIZE, GFP_KERNEL);
	if (!name || !ctx->drv.name || !ctx->priv.buf)
		return -ENOMEM;
	mutex_init(&ctx->priv.lock);
	ctx->drv.owner = THIS_MODULE;
	ctx->drv.count = 1;
	ctx->drv.dev_mode = 0660;

	ret = nv_char_driver_register_devm(parent, &ctx->drv);
	if (ret)
		return ret;
	/* Run before devm releases the class, device numbers and context. */
	ret = devm_add_action_or_reset(parent, nv_char_plat_unregister, &ctx->drv);
	if (ret)
		return ret;

	ret = nv_char_device_register_parent(&ctx->drv, &ctx->dev, 0, name,
					     &plat_ops, &ctx->priv, parent);
	if (ret)
		return ret;
	dev_info(parent, "registered /dev/%s\n", name);
	return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id nv_char_plat_of_match[] = {
	{ .compatible = "nv,char-plat" },
	{ }
};
MODULE_DEVICE_TABLE(of, nv_char_plat_of_match);
#endif

static struct platform_driver nv_char_plat_driver = {
	.probe	= nv_char_plat_probe,
	.driver = {
		.name = "nv-char-plat",
		.of_match_table = of_match_ptr(nv_char_plat_of_match),
	},
};

static int __init plat_init(void)
{
	int ret;

	ret = platform_driver_register(&nv_char_plat_driver);
	if (ret)
		return ret;

	if (!ida_is_empty(&plat_ids))
		return 0;

	demo_pdev = platform_device_register_simple("nv-char-plat", -1, NULL, 0);
	if (IS_ERR(demo_pdev)) {
		ret = PTR_ERR(demo_pdev);
		platform_driver_unregister(&nv_char_plat_driver);
		return ret;
	}

	return 0;
}

static void __exit plat_exit(void)
{
	if (demo_pdev)
		platform_device_unregister(demo_pdev);
	platform_driver_unregister(&nv_char_plat_driver);
	ida_destroy(&plat_ids);
}

module_init(plat_init);
module_exit(plat_exit);

MODULE_AUTHOR("LinuxDriverFramework");
MODULE_DESCRIPTION("Platform + devm example for nv_char");
MODULE_LICENSE("GPL");
