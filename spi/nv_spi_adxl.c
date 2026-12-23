// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/spi/spi.h>
#include "../common/nv_adxl345.h"

static int demo_probe(struct spi_device *bus)
{
	static const struct regmap_config cfg = {
		.reg_bits = 8, .val_bits = 8, .max_register = 0x39, .read_flag_mask = 0xc0,
	};

	if ((bus->mode & (SPI_CPOL | SPI_CPHA)) != SPI_MODE_3 || bus->max_speed_hz > 5000000)
		return -EINVAL;
	return nv_accel_probe(&bus->dev, devm_regmap_init_spi(bus, &cfg), bus->irq);
}

static const struct of_device_id ids[] = {
	{ .compatible = "nv,adxl345-spi" }, { }
};
MODULE_DEVICE_TABLE(of, ids);

static const struct spi_device_id bus_ids[] = {
	{ "adxl345-spi", 0 }, { }
};
MODULE_DEVICE_TABLE(spi, bus_ids);

static struct spi_driver demo = {
	.driver = {
		.name = "nv_spi_adxl",
		.of_match_table = ids,
		.pm = pm_sleep_ptr(&nv_accel_pm),
	},
	.id_table = bus_ids,
	.probe = demo_probe,
};
module_spi_driver(demo);
MODULE_LICENSE("GPL");
