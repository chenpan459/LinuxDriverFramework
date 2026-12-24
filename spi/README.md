# nv_spi — SPI 设备驱动框架

封装 `struct spi_driver` 注册、`spi_setup` 与同步传输辅助函数。

## 框架流程

```
nv_spi_driver_register()
  └─ spi_register_driver()
        └─ nv_spi_probe()
              ├─ spi_setup()
              └─ ops->probe()
```

## 编译与测试

在仓库根目录执行。手工加载时先加载 `nv_spi_core.ko`，卸载时先卸载设备模块。运行前确认片选和测试设备。脚本可能写入测试寄存器。参见 [SPI 模板](../dts/spi.dtso)。

```sh
make spi
sudo build/bin/nv_test_spi_sysfs
```

## API 摘要

| 接口 | 说明 |
|------|------|
| `nv_spi_driver_register` | 注册 SPI 驱动 |
| `nv_spi_setup` | `spi_setup` 封装 |
| `nv_spi_write` / `nv_spi_read` | 同步读写 |
| `nv_spi_write_then_read` | 写后读 |
| `nv_spi_xfer` | 单次全双工传输 |
| `nv_spi_set_speed` / `nv_spi_set_mode` / `nv_spi_set_bits_per_word` | 运行时参数 |

### nv_spi_ops

| 回调 | 说明 |
|------|------|
| `probe` | 必需 |
| `remove` / `shutdown` | 可选 |

## 编写新驱动

```c
static const struct spi_device_id my_ids[] = {
	{ "my_spi_chip", (kernel_ulong_t)&my_driver },
	{ }
};

static int my_probe(struct nv_spi_dev *dev, const struct spi_device_id *id)
{
	return nv_spi_write(dev, buf, len);
}
```
