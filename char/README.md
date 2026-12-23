# nv_char — 字符设备驱动框架

| 应用 | 模块 | 设备 |
|------|------|------|
| nv_test_echo | nv_char_echo.ko | /dev/nv_echo |
| nv_test_demo | nv_char_demo.ko | /dev/nv_demo |
| nv_test_misc | nv_char_misc_echo.ko | /dev/nv_misc |
| nv_test_plat | nv_char_plat.ko | /dev/nv_plat |

`nv_char_selftest.ko` 加载时内核自检，无用户态程序。

## 示例模块

| 模块 | 能力 |
|------|------|
| `nv_char_echo.ko` | 标准 cdev |
| `nv_char_demo.ko` | poll + ioctl 表 |
| `nv_char_plat.ko` | platform + **devm** + OF `nv,char-plat` |
| `nv_char_misc_echo.ko` | miscdevice |
| `nv_char_selftest.ko` | 注册/设备号自检 |

## 编译与测试

```bash
make char

sudo insmod build/ko/nv_char_core.ko
sudo insmod build/ko/nv_char_selftest.ko
sudo rmmod nv_char_selftest

sudo insmod build/ko/nv_char_echo.ko
build/bin/nv_test_echo "hello"
sudo rmmod nv_char_echo
sudo rmmod nv_char_core
```

## devm（platform 推荐）

```c
/* probe */
nv_char_driver_register_devm(&pdev->dev, &drv);
nv_char_device_register_parent(&drv, &dev, 0, "nv_plat", &ops, priv,
                               &pdev->dev);

/* remove */
nv_char_device_unregister(&dev);
nv_char_driver_unregister_devm(&drv);
/* chrdev 区与 class 在 device 解绑时由 devm 自动释放 */
```

## Tracepoint

需内核 `CONFIG_TRACING=y`：

```bash
sudo insmod build/ko/nv_char_core.ko
sudo insmod build/ko/nv_char_echo.ko
echo 1 | sudo tee /sys/kernel/tracing/events/nv_char/enable
echo hello > /dev/nv_echo
cat /sys/kernel/tracing/trace | grep nv_char
```

事件：`nv_char_register`、`nv_char_unregister`、`nv_char_open`、`nv_char_release`。

## debugfs

`/sys/kernel/debug/nv_char/<device>/` → `opens`、`removing`、`devt`

## API 摘要

| API | 说明 |
|-----|------|
| `nv_char_driver_register` / `_unregister` | 手动管理 |
| `nv_char_driver_register_devm` / `_unregister_devm` | 绑定 `struct device` |
| `nv_char_device_register_parent` | 指定 parent（platform） |
| `nv_char_misc_register` | miscdevice |
| `nv_char_ioctl_dispatch` | ioctl 表 |
| `nv_char_wake` | 唤醒 poll |

## 许可证

GPL-2.0

## 热解绑和向量读写

注册时框架动态分配 cdev。注销会先撤销发布并唤醒 poll，再等待所有打开文件关闭。用户进程若一直持有描述符，解绑会一直等待。不要在同一线程持有设备文件时同步执行解绑。

普通 read/write 回调只接收用户指针。可选 read_iter/write_iter 直接操作 iov_iter，未提供时由 VFS 使用普通回调。nv_test_echo 同时验证普通和向量读写。

在独立测试机上，确认没有其他进程打开 nv_plat。以下测试只对示例自动创建的平台设备执行。它会解绑、持有文件超过原来的 10 秒超时、关闭并重新绑定。

```sh
make char
sudo insmod build/ko/nv_char_core.ko
sudo insmod build/ko/nv_char_plat.ko
sudo python3 tests/unbind.py
sudo rmmod nv_char_plat nv_char_core
```

## FIFO 并发约定

每个独立 open 占一个名额，dup 和 fork 共享同一打开文件，最后一个引用释放后才归还。模块参数 max_opens 默认 0 表示不限，正数启用计数信号量，名额耗尽时立即返回 EBUSY。分开打开读端和写端至少需要两个名额。

FIFO 是共享字节流。互斥锁保护队列和状态快照，原子计数用于等待条件和统计。队列为空或已满时先释放锁再等待。读写允许短传输，多次系统调用之间没有事务保证。设备注销时唤醒阻塞任务，并等待文件及映射释放。

tests/smoke.sh 以 max_opens=8 加载模块，再执行 tests/concurrency.py，检查第九次打开、dup 引用、名额回收和四读四写。该测试使用能整除队列容量的 64 字节记录并独占设备。
