# nv_i2c — I2C 设备驱动框架

封装 `struct i2c_driver` 注册与 SMBus/主模式读写辅助函数。

## 框架流程

```
nv_i2c_driver_register()
  └─ i2c_register_driver()
        └─ nv_i2c_probe()
              ├─ devm_kzalloc(nv_i2c_dev)
              └─ ops->probe()
```

## 编译与测试

在仓库根目录执行。手工加载时先加载 `nv_i2c_core.ko`，卸载时先卸载设备模块。只在 i2c-stub 模拟适配器上测试。地址 0x50 已占用时脚本退出。reg 会实际读写寄存器 0。

```sh
make i2c
sudo build/bin/nv_test_i2c_sysfs
```

## API 摘要

| 接口 | 说明 |
|------|------|
| `nv_i2c_driver_register` | 注册 I2C 驱动 |
| `nv_i2c_read` / `nv_i2c_write` / `nv_i2c_transfer` | 主模式收发 |
| `nv_i2c_smbus_*` | SMBus byte/word 读写 |

### nv_i2c_ops

| 回调 | 说明 |
|------|------|
| `probe` | 必需 |
| `remove` | 可选 |
| `shutdown` / `alert` | 可选 |

## 编写新驱动

```c
static const struct i2c_device_id my_ids[] = {
	{ "my_chip", 0 },
	{ }
};

static int my_probe(struct nv_i2c_dev *dev, const struct i2c_device_id *id)
{
	int ret = nv_i2c_smbus_read_byte_data(dev, 0x00);

	return ret < 0 ? ret : 0;
}
```

可设置 `id_table`、`of_match_table` 或同时设置两者。仅通过设备树匹配时，probe 的 id 可以为 NULL。示例见 [i2c.dtso](../dts/i2c.dtso)。
