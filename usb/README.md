# nv_usb — USB 驱动框架

封装 `struct usb_driver` 注册、altsetting 选择、端点发现与同步 bulk/control 传输，驱动只需实现 `nv_usb_ops`。

## 框架流程

```
nv_usb_driver_register()
  └─ usb_register_driver()
        └─ nv_usb_probe()
              ├─ devm_kzalloc(nv_usb_dev)
              ├─ nv_usb_select_altsetting(0)   # 可选跳过
              └─ ops->probe()

nv_usb_disconnect()
  ├─ ops->disconnect()
  └─ usb_set_intfdata(NULL)
```

## 编译与测试

在仓库根目录执行。手工加载时先加载 `nv_usb_core.ko`，卸载时先卸载设备模块。无匹配 USB 设备时只能验证模块加载。

```sh
make usb
sudo build/bin/nv_test_usb
```

## API 摘要

| 接口 | 说明 |
|------|------|
| `nv_usb_driver_register` | 注册 USB 接口驱动 |
| `nv_usb_driver_unregister` | 注销 |
| `nv_usb_find_endpoints` | 解析 bulk in/out、interrupt in |
| `nv_usb_bulk_in` / `nv_usb_bulk_out` | 同步 bulk 传输 |
| `nv_usb_control` | 控制传输 |
| `nv_usb_select_altsetting` | `usb_set_interface` 封装 |

### nv_usb_ops

| 回调 | 说明 |
|------|------|
| `probe` | 必需 |
| `disconnect` | 可选 |
| `suspend` / `resume` / `reset_resume` | USB 接口电源管理 |
| `shutdown` | 可选，通过内嵌的 device_driver 在系统关机时调用，设备拔出仍由 disconnect 处理 |

### 标志位

```c
drv->flags = NV_USB_FLAG_ENABLE_AUTOSUSPEND;
drv->flags = NV_USB_FLAG_SKIP_ALTSETTING;  /* 不强制 alt 0 */
```

## 编写新驱动

```c
static int my_probe(struct nv_usb_dev *dev, const struct usb_device_id *id)
{
    nv_usb_find_endpoints(dev);
    /* 使用 dev->eps.bulk_in_addr 等 */
    return 0;
}

static const struct nv_usb_ops my_ops = {
    .probe = my_probe,
    .disconnect = my_remove,
};

static struct nv_usb_driver my_driver;

static const struct usb_device_id my_ids[] = {
    { USB_DEVICE(VENDOR, PRODUCT), .driver_info = (kernel_ulong_t)&my_driver },
    { }
};

static int __init my_init(void)
{
    my_driver.name = "my_usb";
    my_driver.owner = THIS_MODULE;
    my_driver.id_table = my_ids;
    my_driver.ops = &my_ops;
    return nv_usb_driver_register(&my_driver);
}
```
