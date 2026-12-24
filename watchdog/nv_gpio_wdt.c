// SPDX-License-Identifier: GPL-2.0
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/slab.h>
#include <linux/watchdog.h>

struct nv_wdt {
	struct watchdog_device wdd;
	struct gpio_desc *enable, *feed;
	bool level;
};

static bool nowayout;
module_param(nowayout, bool, 0644);
MODULE_PARM_DESC(nowayout, "Keep the external watchdog running after close");

static int nv_ping(struct watchdog_device *wdd)
{
	struct nv_wdt *wd = watchdog_get_drvdata(wdd);

	wd->level = !wd->level;
	gpiod_set_value_cansleep(wd->feed, wd->level);
	return 0;
}

static int nv_start(struct watchdog_device *wdd)
{
	struct nv_wdt *wd = watchdog_get_drvdata(wdd);

	gpiod_set_value_cansleep(wd->enable, 1);
	return nv_ping(wdd);
}

static int nv_stop(struct watchdog_device *wdd)
{
	struct nv_wdt *wd = watchdog_get_drvdata(wdd);

	gpiod_set_value_cansleep(wd->enable, 0);
	return 0;
}

static const struct watchdog_info nv_info = {
	.identity = "NV toggle watchdog",
	.options = WDIOF_KEEPALIVEPING | WDIOF_MAGICCLOSE,
};

static const struct watchdog_ops nv_ops = {
	.owner = THIS_MODULE,
	.start = nv_start,
	.stop = nv_stop,
	.ping = nv_ping,
};

static int nv_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct nv_wdt *wd;
	u32 seconds;
	int ret;

	ret = device_property_read_u32(dev, "timeout-sec", &seconds);
	if (ret || !seconds || seconds > 86400)
		return -EINVAL;
	wd = devm_kzalloc(dev, sizeof(*wd), GFP_KERNEL);
	if (!wd)
		return -ENOMEM;
	wd->enable = devm_gpiod_get(dev, "enable", GPIOD_OUT_LOW);
	if (IS_ERR(wd->enable))
		return dev_err_probe(dev, PTR_ERR(wd->enable), "enable GPIO\n");
	wd->feed = devm_gpiod_get(dev, "feed", GPIOD_OUT_LOW);
	if (IS_ERR(wd->feed))
		return dev_err_probe(dev, PTR_ERR(wd->feed), "feed GPIO\n");
	wd->wdd.info = &nv_info;
	wd->wdd.ops = &nv_ops;
	wd->wdd.parent = dev;
	wd->wdd.min_timeout = seconds;
	wd->wdd.max_timeout = seconds;
	wd->wdd.timeout = seconds;
	watchdog_set_nowayout(&wd->wdd, nowayout);
	watchdog_set_drvdata(&wd->wdd, wd);
	watchdog_stop_on_reboot(&wd->wdd);
	watchdog_stop_on_unregister(&wd->wdd);
	return devm_watchdog_register_device(dev, &wd->wdd);
}

static const struct of_device_id nv_ids[] = {
	{ .compatible = "nv,toggle-watchdog" }, {}
};
MODULE_DEVICE_TABLE(of, nv_ids);
static struct platform_driver nv_driver = {
	.driver = { .name = "nv-toggle-wdt", .of_match_table = nv_ids },
	.probe = nv_probe,
};
module_platform_driver(nv_driver);
MODULE_LICENSE("GPL");
