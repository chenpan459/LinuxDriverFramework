// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/i2c.h>
#include "../common/nv_adxl345.h"

static int demo_probe(struct i2c_client *bus)
{
	static const struct regmap_config cfg = {
		.reg_bits = 8, .val_bits = 8, .max_register = 0x39,
	};

	return nv_accel_probe(&bus->dev, devm_regmap_init_i2c(bus, &cfg), bus->irq);
}

static const struct of_device_id ids[] = {
	{ .compatible = "nv,adxl345-i2c" }, { }
};
MODULE_DEVICE_TABLE(of, ids);

static const struct i2c_device_id bus_ids[] = {
	{ "adxl345-i2c", 0 }, { }
};
MODULE_DEVICE_TABLE(i2c, bus_ids);

static struct i2c_driver demo = {
	.driver = {
		.name = "nv_i2c_adxl",
		.of_match_table = ids,
		.pm = pm_sleep_ptr(&nv_accel_pm),
	},
	.id_table = bus_ids,
	.probe = demo_probe,
};
module_i2c_driver(demo);
MODULE_LICENSE("GPL");
