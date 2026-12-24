// SPDX-License-Identifier: GPL-2.0
#include <linux/bcd.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/rtc.h>

static int nv_read_time(struct device *dev, struct rtc_time *tm)
{
	struct regmap *map = dev_get_drvdata(dev);
	u8 b[7];
	int ret;

	ret = regmap_bulk_read(map, 0, b, sizeof(b));
	if (ret)
		return ret;
	if (b[0] & BIT(7))
		return -EINVAL; /* oscillator stopped */
	tm->tm_sec = bcd2bin(b[0]);
	tm->tm_min = bcd2bin(b[1] & 0x7f);
	if (b[2] & BIT(6)) {
		int hour = bcd2bin(b[2] & 0x1f);

		if (!hour || hour > 12)
			return -EINVAL;
		tm->tm_hour = hour % 12 + ((b[2] & BIT(5)) ? 12 : 0);
	} else {
		tm->tm_hour = bcd2bin(b[2] & 0x3f);
	}
	tm->tm_wday = (b[3] & 7) - 1;
	tm->tm_mday = bcd2bin(b[4] & 0x3f);
	tm->tm_mon = bcd2bin(b[5] & 0x1f) - 1;
	tm->tm_year = 100 + bcd2bin(b[6]);
	return rtc_valid_tm(tm);
}

static int nv_set_time(struct device *dev, struct rtc_time *tm)
{
	struct regmap *map = dev_get_drvdata(dev);
	struct rtc_time normalized;
	u8 b[7];
	int ret;

	if (tm->tm_year < 100 || tm->tm_year > 199)
		return -ERANGE;
	ret = rtc_valid_tm(tm);
	if (ret)
		return ret;
	rtc_time64_to_tm(rtc_tm_to_time64(tm), &normalized);
	b[0] = bin2bcd(normalized.tm_sec);
	b[1] = bin2bcd(normalized.tm_min);
	b[2] = bin2bcd(normalized.tm_hour);
	b[3] = normalized.tm_wday + 1;
	b[4] = bin2bcd(normalized.tm_mday);
	b[5] = bin2bcd(normalized.tm_mon + 1);
	b[6] = bin2bcd(normalized.tm_year - 100);
	return regmap_bulk_write(map, 0, b, sizeof(b));
}

static const struct rtc_class_ops nv_ops = {
	.read_time = nv_read_time,
	.set_time = nv_set_time,
};

static const struct regmap_config nv_map = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = 6,
};

static int nv_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct rtc_device *rtc;
	struct regmap *map;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
		return -EOPNOTSUPP;
	map = devm_regmap_init_i2c(client, &nv_map);
	if (IS_ERR(map))
		return PTR_ERR(map);
	i2c_set_clientdata(client, map);
	rtc = devm_rtc_allocate_device(dev);
	if (IS_ERR(rtc))
		return PTR_ERR(rtc);
	rtc->ops = &nv_ops;
	rtc->range_min = RTC_TIMESTAMP_BEGIN_2000;
	rtc->range_max = RTC_TIMESTAMP_END_2099;
	clear_bit(RTC_FEATURE_ALARM, rtc->features);
	return devm_rtc_register_device(rtc);
}

static const struct of_device_id nv_ids[] = {
	{ .compatible = "nv,ds1307-lab" }, {}
};
MODULE_DEVICE_TABLE(of, nv_ids);
static struct i2c_driver nv_rtc = {
	.driver = { .name = "nv-ds1307", .of_match_table = nv_ids },
	.probe = nv_probe,
};
module_i2c_driver(nv_rtc);
MODULE_LICENSE("GPL");
