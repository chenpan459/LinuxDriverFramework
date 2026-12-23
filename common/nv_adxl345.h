/* SPDX-License-Identifier: GPL-2.0 */
#ifndef NV_ADXL345_H
#define NV_ADXL345_H
#include <linux/iio/iio.h>
#include <linux/iio/buffer.h>
#include <linux/iio/kfifo_buf.h>
#include <linux/interrupt.h>
#include <linux/regmap.h>
#include <linux/pm.h>

struct nv_accel {
	struct regmap *map;
	int irq;
};

#define NV_AXIS(axis, idx) { .type = IIO_ACCEL, .modified = 1, \
	.channel2 = IIO_MOD_##axis, .scan_index = idx, \
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW), \
	.info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE), \
	.scan_type = { .sign = 's', .realbits = 16, .storagebits = 16, \
		       .endianness = IIO_LE } }

static const struct iio_chan_spec nv_axes[] = {
	NV_AXIS(X, 0), NV_AXIS(Y, 1), NV_AXIS(Z, 2),
	IIO_CHAN_SOFT_TIMESTAMP(3),
};
static const unsigned long nv_masks[] = { 7, 0 };

static int nv_accel_read(struct iio_dev *io, const struct iio_chan_spec *ch,
			 int *val, int *val2, long mask)
{
	struct nv_accel *a = iio_priv(io);
	__le16 raw;
	int ret;

	if (mask == IIO_CHAN_INFO_SCALE) {
		*val = 0;
		*val2 = 38245;
		return IIO_VAL_INT_PLUS_MICRO;
	}
	if (mask != IIO_CHAN_INFO_RAW)
		return -EINVAL;
	ret = iio_device_claim_direct_mode(io);
	if (ret)
		return ret;
	ret = regmap_bulk_read(a->map, 0x32 + 2 * ch->scan_index, &raw, 2);
	iio_device_release_direct_mode(io);
	if (ret)
		return ret;
	*val = (s16)le16_to_cpu(raw);
	return IIO_VAL_INT;
}

static const struct iio_info nv_info = { .read_raw = nv_accel_read };

static irqreturn_t nv_accel_irq(int irq, void *data)
{
	struct iio_dev *io = data;
	struct nv_accel *a = iio_priv(io);
	struct {
		__le16 xyz[3];
		u16 pad;
		s64 time __aligned(8);
	} scan = {};

	if (!regmap_bulk_read(a->map, 0x32, scan.xyz, 6))
		iio_push_to_buffers_with_timestamp(io, &scan, iio_get_time_ns(io));
	return IRQ_HANDLED;
}

static int nv_accel_start(struct iio_dev *io)
{
	struct nv_accel *a = iio_priv(io);

	return regmap_write(a->map, 0x2e, BIT(7));
}

static int nv_accel_stop(struct iio_dev *io)
{
	struct nv_accel *a = iio_priv(io);
	int ret = regmap_write(a->map, 0x2e, 0);

	synchronize_irq(a->irq);
	return ret;
}

static const struct iio_buffer_setup_ops nv_buffer_ops = {
	.postenable = nv_accel_start,
	.predisable = nv_accel_stop,
};

static void nv_accel_off(void *map)
{
	regmap_write(map, 0x2e, 0);
	regmap_write(map, 0x2d, 0);
}

static int nv_accel_resume(struct device *dev)
{
	struct iio_dev *io = dev_get_drvdata(dev);
	struct nv_accel *a = iio_priv(io);
	const struct reg_sequence init[] = {
		{ 0x2e, 0 }, { 0x2d, 0 }, { 0x31, 8 }, { 0x2c, 10 },
		{ 0x2f, 0 }, { 0x38, 0 }, { 0x2d, 8 },
	};
	int ret = regmap_multi_reg_write(a->map, init, ARRAY_SIZE(init));

	if (!ret && a->irq > 0 && iio_buffer_enabled(io))
		ret = nv_accel_start(io);
	return ret;
}

static int __maybe_unused nv_accel_suspend(struct device *dev)
{
	struct iio_dev *io = dev_get_drvdata(dev);
	struct nv_accel *a = iio_priv(io);
	int ret;

	if (a->irq > 0 && iio_buffer_enabled(io)) {
		ret = nv_accel_stop(io);
		if (ret)
			return ret;
	}
	ret = regmap_write(a->map, 0x2d, 0);
	if (ret)
		nv_accel_resume(dev);
	return ret;
}

static DEFINE_SIMPLE_DEV_PM_OPS(nv_accel_pm, nv_accel_suspend, nv_accel_resume);

static int nv_accel_probe(struct device *dev, struct regmap *map, int irq)
{
	struct iio_dev *io;
	struct nv_accel *a;
	unsigned int id;
	int ret;

	if (IS_ERR(map))
		return PTR_ERR(map);
	ret = regmap_read(map, 0, &id);
	if (ret || id != 0xe5)
		return ret ?: -ENODEV;
	io = devm_iio_device_alloc(dev, sizeof(*a));
	if (!io)
		return -ENOMEM;
	dev_set_drvdata(dev, io);
	a = iio_priv(io);
	a->map = map;
	a->irq = irq;
	io->name = "nv_adxl345";
	io->info = &nv_info;
	io->channels = nv_axes;
	io->num_channels = ARRAY_SIZE(nv_axes);
	io->modes = INDIO_DIRECT_MODE;
	ret = devm_add_action_or_reset(dev, nv_accel_off, map);
	if (ret)
		return ret;
	ret = nv_accel_resume(dev);
	if (ret)
		return ret;
	if (irq > 0) {
		io->available_scan_masks = nv_masks;
		ret = devm_iio_kfifo_buffer_setup(dev, io, &nv_buffer_ops);
		if (ret)
			return ret;
		ret = devm_request_threaded_irq(dev, irq, NULL, nv_accel_irq,
						IRQF_ONESHOT, dev_name(dev), io);
		if (ret)
			return ret;
	}
	return devm_iio_device_register(dev, io);
}
#endif
