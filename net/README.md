# nv_net — 网络设备驱动框架

封装 `alloc_etherdev`、`register_netdev` 及 `net_device_ops` 分发，驱动只需实现 `nv_net_ops` 回调。

## 编译与测试

在仓库根目录执行。手工加载时先加载 `nv_net_core.ko`，卸载时先卸载设备模块。

```sh
make net
sudo insmod build/ko/nv_net_core.ko
sudo insmod build/ko/nv_net_dummy.ko
sudo build/bin/nv_test_net
sudo rmmod nv_net_dummy
sudo rmmod nv_net_core
```

## API 概览

| 函数 | 说明 |
|------|------|
| `nv_net_driver_register()` | 初始化驱动（设备表） |
| `nv_net_driver_unregister()` | 注销驱动及其下所有网卡 |
| `nv_net_device_register()` | 注册网卡 |
| `nv_net_device_unregister()` | 注销单张网卡 |

### 数据结构

- **`nv_net_driver`**：驱动级（`name`、`owner`、`count`）
- **`nv_net_dev`**：网卡实例（`netdev`、`priv`）
- **`nv_net_ops`**：回调；发送路径需实现 **`start_xmit`**，其余可选：`open`、`stop`、`set_mac_address`、`change_mtu`、`set_rx_mode`、`ioctl`、`get_stats64`

未提供 `open`/`stop` 时，框架默认启停 TX 队列。`start_xmit` 是必需回调，缺失时注册直接失败；设备 owner 在接口 up 期间保持模块引用。

### `nv_net_device_register` 参数

| 参数 | 说明 |
|------|------|
| `mac_addr` | MAC 地址，传 `NULL` 则随机分配 |
| `mtu` | MTU，传 `0` 或负数使用 `ETH_DATA_LEN` |
| `name` | 接口名模板，如 `"nv%d"`、`"myeth%d"` |

## 编写新驱动

```c
#include "nv_net.h"

static netdev_tx_t my_xmit(struct nv_net_dev *dev, struct sk_buff *skb,
                           struct net_device *netdev)
{
    dev_kfree_skb(skb);
    return NETDEV_TX_OK;
}

static const struct nv_net_ops my_ops = {
    .start_xmit = my_xmit,
};

static int __init my_init(void)
{
    my_drv.name = "my_net_drv";
    my_drv.owner = THIS_MODULE;
    my_drv.count = 1;

    nv_net_driver_register(&my_drv);
    return nv_net_device_register(&my_drv, &my_dev, 0, "nv%d",
                                  &my_ops, priv, NULL, ETH_DATA_LEN);
}
```

将 my_driver 加入本目录 Makefile 的 modules_net 列表，运行 `make net`。
