// SPDX-License-Identifier: GPL-2.0
/*
 * LinuxDriverFramework - I2C device helper implementation
 */

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/i2c.h>

#include "nv_i2c.h"

static struct nv_i2c_driver *nv_i2c_drv_from_client(struct i2c_client *client)
{
	if (!client || !client->dev.driver)
		return NULL;

	return container_of(to_i2c_driver(client->dev.driver),
			    struct nv_i2c_driver, i2c_driver);
}

struct nv_i2c_dev *nv_i2c_dev_from_client(struct i2c_client *client)
{
	return client ? i2c_get_clientdata(client) : NULL;
}
EXPORT_SYMBOL_GPL(nv_i2c_dev_from_client);

int nv_i2c_read(struct nv_i2c_dev *dev, u8 *buf, int len)
{
	int ret;

	if (!dev || !dev->client || !buf || len <= 0)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_master_recv(dev->client, buf, len);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_read);

int nv_i2c_write(struct nv_i2c_dev *dev, const u8 *buf, int len)
{
	int ret;

	if (!dev || !dev->client || !buf || len <= 0)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_master_send(dev->client, buf, len);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_write);

int nv_i2c_smbus_read_byte(struct nv_i2c_dev *dev)
{
	int ret;

	if (!dev || !dev->client)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_read_byte(dev->client);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_smbus_read_byte);

int nv_i2c_smbus_write_byte(struct nv_i2c_dev *dev, u8 value)
{
	int ret;

	if (!dev || !dev->client)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_write_byte(dev->client, value);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_smbus_write_byte);

int nv_i2c_smbus_read_byte_data(struct nv_i2c_dev *dev, u8 command)
{
	int ret;

	if (!dev || !dev->client)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_read_byte_data(dev->client, command);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_smbus_read_byte_data);

int nv_i2c_smbus_write_byte_data(struct nv_i2c_dev *dev, u8 command, u8 value)
{
	int ret;

	if (!dev || !dev->client)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_write_byte_data(dev->client, command, value);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_smbus_write_byte_data);

int nv_i2c_smbus_read_word_data(struct nv_i2c_dev *dev, u8 command)
{
	int ret;

	if (!dev || !dev->client)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_read_word_data(dev->client, command);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_smbus_read_word_data);

int nv_i2c_smbus_write_word_data(struct nv_i2c_dev *dev, u8 command, u16 value)
{
	int ret;

	if (!dev || !dev->client)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_write_word_data(dev->client, command, value);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_smbus_write_word_data);

/* Serialize the register read/modify/write against other nv_i2c helpers. */
int nv_i2c_update_bits(struct nv_i2c_dev *dev, u8 reg, u8 mask, u8 value)
{
	int ret;
	u8 next;

	if (!dev || !dev->client)
		return -EINVAL;
	mutex_lock(&dev->io_lock);
	ret = i2c_smbus_read_byte_data(dev->client, reg);
	if (ret >= 0) {
		next = (ret & ~mask) | (value & mask);
		ret = next == ret ? 0 : i2c_smbus_write_byte_data(dev->client, reg, next);
	}
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_update_bits);

int nv_i2c_transfer(struct nv_i2c_dev *dev, struct i2c_msg *msgs, int num)
{
	int ret;

	if (!dev || !dev->client || !msgs || num <= 0)
		return -EINVAL;

	mutex_lock(&dev->io_lock);
	ret = i2c_transfer(dev->client->adapter, msgs, num);
	mutex_unlock(&dev->io_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(nv_i2c_transfer);

static int nv_i2c_probe(struct i2c_client *client)
{
	struct nv_i2c_driver *drv;
	struct nv_i2c_dev *dev;
	const struct i2c_device_id *id;
	int ret;

	if (!client)
		return -EINVAL;

	drv = nv_i2c_drv_from_client(client);
	if (!drv || !drv->ops || !drv->ops->probe)
		return -ENODEV;

	id = drv->id_table ? i2c_match_id(drv->id_table, client) : NULL;
	dev = devm_kzalloc(&client->dev, sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	mutex_init(&dev->io_lock);
	dev->client = client;
	dev->driver = drv;
	dev->id = id;
	dev->adapter_nr = client->adapter->nr;
	dev->addr = client->addr;
	if (drv->flags & NV_I2C_FLAG_USE_10BIT_ADDR)
		client->flags |= I2C_CLIENT_TEN;
	i2c_set_clientdata(client, dev);

	ret = drv->ops->probe(dev, id);
	if (ret) {
		i2c_set_clientdata(client, NULL);
		return ret;
	}

	dev_info(&client->dev, "nv_i2c: %s bound (adapter %u addr 0x%02x)\n",
		 drv->name, dev->adapter_nr, dev->addr);
	return 0;
}

static void nv_i2c_remove(struct i2c_client *client)
{
	struct nv_i2c_driver *drv = nv_i2c_drv_from_client(client);
	struct nv_i2c_dev *dev = nv_i2c_dev_from_client(client);

	if (!dev)
		return;

	if (drv && drv->ops && drv->ops->remove)
		drv->ops->remove(dev);

	i2c_set_clientdata(client, NULL);
}

static void nv_i2c_shutdown(struct i2c_client *client)
{
	struct nv_i2c_driver *drv = nv_i2c_drv_from_client(client);
	struct nv_i2c_dev *dev = nv_i2c_dev_from_client(client);

	if (drv && drv->ops && drv->ops->shutdown && dev)
		drv->ops->shutdown(dev);
}

static void nv_i2c_alert(struct i2c_client *client, enum i2c_alert_protocol protocol,
			   unsigned int data)
{
	struct nv_i2c_driver *drv = nv_i2c_drv_from_client(client);
	struct nv_i2c_dev *dev = nv_i2c_dev_from_client(client);

	if (drv && drv->ops && drv->ops->alert && dev)
		drv->ops->alert(dev, protocol, data);
}

int nv_i2c_driver_register(struct nv_i2c_driver *drv)
{
	int ret;

	if (!drv || !drv->name || !drv->owner || !drv->ops ||
	    !drv->ops->probe || (!drv->id_table && !drv->of_match_table))
		return -EINVAL;

	if (drv->registered)
		return -EBUSY;

	drv->i2c_driver.driver.name = drv->name;
	drv->i2c_driver.driver.owner = drv->owner;
	drv->i2c_driver.driver.of_match_table = drv->of_match_table;
	drv->i2c_driver.probe = nv_i2c_probe;
	drv->i2c_driver.remove = nv_i2c_remove;
	drv->i2c_driver.shutdown = nv_i2c_shutdown;
	drv->i2c_driver.alert = nv_i2c_alert;
	drv->i2c_driver.id_table = drv->id_table;

	ret = i2c_register_driver(drv->owner, &drv->i2c_driver);
	if (ret)
		return ret;

	drv->registered = true;
	return 0;
}
EXPORT_SYMBOL_GPL(nv_i2c_driver_register);

void nv_i2c_driver_unregister(struct nv_i2c_driver *drv)
{
	if (!drv || !drv->registered)
		return;

	i2c_del_driver(&drv->i2c_driver);
	drv->registered = false;
}
EXPORT_SYMBOL_GPL(nv_i2c_driver_unregister);

MODULE_AUTHOR("LinuxDriverFramework");
MODULE_DESCRIPTION("I2C device framework");
MODULE_LICENSE("GPL");
