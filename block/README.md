# nv_block — 块设备驱动框架

## 编译与测试

在仓库根目录执行。手工加载时先加载 `nv_block_core.ko`，卸载时先卸载设备模块。

```sh
make block
sudo insmod build/ko/nv_block_core.ko
sudo insmod build/ko/nv_block_ram.ko
sudo build/bin/nv_test_ram
sudo rmmod nv_block_ram
sudo rmmod nv_block_core
```

模块参数 `ram_size_mb`（默认 8），设备节点 `/dev/nv_ram`。

Linux 6.8 先分配磁盘再配置队列；从 6.9 起在分配时传入队列参数。仅验证块设备模块时可执行 `make driver-block`。

框架注销设备时会先阻止新的 open 和 bio，再等待已有文件及 I/O 完成，之后才释放设备私有数据。驱动的退出路径仍应先停止硬件请求源，再调用注销接口。
