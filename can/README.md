# nv_can — CAN 总线（SocketCAN）驱动框架

基于 Linux `can_dev` / SocketCAN，封装 `alloc_candev`、`register_candev` 与 `can_priv` 回调分发。

## 框架流程

```
nv_can_netdev_register()
  └─ alloc_candev() + register_candev()
        └─ can_priv.do_set_mode / do_set_bittiming
        └─ ndo_start_xmit → nv_can_ops.start_xmit
```

## 编译与测试

在仓库根目录执行。手工加载时先加载 `nv_can_core.ko`，卸载时先卸载设备模块。测试依赖 iproute2，使用 nvcan0。

```sh
make can
sudo build/bin/nv_test_can_sysfs
```

## API 摘要

| 接口 | 说明 |
|------|------|
| `nv_can_netdev_register` | 注册 CAN 网络设备 |
| `nv_can_netdev_unregister` | 注销 |
| `nv_can_rx_frame` / `nv_can_rx_skb` | 向协议栈注入接收帧 |
| `nv_can_cpriv` | 获取 `struct can_priv` |

### nv_can_ops

| 回调 | 说明 |
|------|------|
| `start_xmit` | 必需，发送处理 |
| `do_set_mode` | START/STOP/SLEEP |
| `do_set_bittiming` | 位时序配置 |
| `do_get_state` | 可选，总线状态 |

## 编写新驱动

```c
static netdev_tx_t my_xmit(struct nv_can_dev *dev, struct sk_buff *skb)
{
	/* 发送到 CAN 控制器 */
	return NETDEV_TX_OK;
}

static const struct nv_can_ops my_ops = {
	.do_set_mode = my_set_mode,
	.start_xmit = my_xmit,
};

my_dev.clock_hz = 16000000; /* 按硬件时钟填写 */
my_dev.owner = THIS_MODULE;
nv_can_netdev_register(&my_dev, "mycan0", &my_ops, priv, &my_btc, 0);
```

传入位时序表时必须先设置 clock_hz。私有数据的首成员为 can_priv。nv_can_rx_skb 在每条返回路径上都接管 skb，调用方即使收到丢包状态也不能再次释放。用户态回环接收超时为 3 秒。
