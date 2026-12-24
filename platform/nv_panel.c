// SPDX-License-Identifier: GPL-2.0
#include <linux/gpio/consumer.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/slab.h>

struct nv_panel {
	struct gpio_desc *key, *lamp;
	struct input_dev *input;
	struct led_classdev led;
	int irq;
	bool irq_wake;
};

static void panel_disable_wakeup(void *data)
{
	device_init_wakeup(data, false);
}

static int panel_set(struct led_classdev *led, enum led_brightness value)
{
	struct nv_panel *p = container_of(led, struct nv_panel, led);

	gpiod_set_value_cansleep(p->lamp, !!value);
	return 0;
}

static irqreturn_t panel_event(int irq, void *data)
{
	struct nv_panel *p = data;
	int down = gpiod_get_value_cansleep(p->key);

	if (down >= 0) {
		input_report_key(p->input, KEY_ENTER, down);
		input_sync(p->input);
	} else {
		dev_err_ratelimited(p->input->dev.parent, "key read failed: %d\n", down);
	}
	return IRQ_HANDLED;
}

static int panel_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct nv_panel *p;
	u32 debounce;
	int ret;

	p = devm_kzalloc(dev, sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;
	p->key = devm_gpiod_get(dev, "key", GPIOD_IN);
	if (IS_ERR(p->key))
		return dev_err_probe(dev, PTR_ERR(p->key), "key GPIO\n");
	p->lamp = devm_gpiod_get(dev, "led", GPIOD_OUT_LOW);
	if (IS_ERR(p->lamp))
		return dev_err_probe(dev, PTR_ERR(p->lamp), "LED GPIO\n");
	if (!device_property_read_u32(dev, "debounce-us", &debounce)) {
		ret = gpiod_set_debounce(p->key, debounce);
		if (ret)
			return dev_err_probe(dev, ret, "hardware debounce\n");
	}

	p->led.name = devm_kasprintf(dev, GFP_KERNEL, "%s:green:status", dev_name(dev));
	if (!p->led.name)
		return -ENOMEM;
	p->led.max_brightness = 1;
	p->led.flags = LED_CORE_SUSPENDRESUME;
	p->led.brightness_set_blocking = panel_set;
	ret = devm_led_classdev_register(dev, &p->led);
	if (ret)
		return ret;

	p->input = devm_input_allocate_device(dev);
	if (!p->input)
		return -ENOMEM;
	p->input->name = "NV panel key";
	p->input->id.bustype = BUS_HOST;
	input_set_capability(p->input, EV_KEY, KEY_ENTER);
	ret = input_register_device(p->input);
	if (ret)
		return ret;
	p->irq = gpiod_to_irq(p->key);
	if (p->irq < 0)
		return p->irq;
	platform_set_drvdata(pdev, p);
	ret = devm_request_threaded_irq(dev, p->irq, NULL, panel_event,
			IRQF_ONESHOT | IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
			dev_name(dev), p);
	if (ret)
		return dev_err_probe(dev, ret, "key IRQ\n");
	if (device_property_read_bool(dev, "wakeup-source")) {
		device_init_wakeup(dev, true);
		ret = devm_add_action_or_reset(dev, panel_disable_wakeup, dev);
		if (ret)
			return ret;
	}
	disable_irq(p->irq);
	panel_event(p->irq, p);
	enable_irq(p->irq);
	return 0;
}

static int panel_suspend(struct device *dev)
{
	struct nv_panel *p = dev_get_drvdata(dev);
	int ret;

	if (device_may_wakeup(dev)) {
		ret = enable_irq_wake(p->irq);
		if (ret)
			return ret;
		p->irq_wake = true;
		return 0;
	}
	disable_irq(p->irq);
	return 0;
}

static int panel_resume(struct device *dev)
{
	struct nv_panel *p = dev_get_drvdata(dev);

	if (p->irq_wake) {
		disable_irq_wake(p->irq);
		p->irq_wake = false;
		return 0;
	}
	panel_event(p->irq, p);
	enable_irq(p->irq);
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(panel_pm, panel_suspend, panel_resume);

static const struct of_device_id panel_ids[] = {
	{ .compatible = "nv,gpio-panel" }, {}
};
MODULE_DEVICE_TABLE(of, panel_ids);

static struct platform_driver panel_driver = {
	.probe = panel_probe,
	.driver = {
		.name = "nv-panel",
		.of_match_table = panel_ids,
		.pm = pm_sleep_ptr(&panel_pm),
	},
};
module_platform_driver(panel_driver);
MODULE_LICENSE("GPL");
