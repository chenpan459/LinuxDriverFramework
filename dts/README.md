# 板级示例

模板仅供移植。先核对原理图和基础设备树中的控制器标签、引脚复用、GPIO 单元数、极性、地址和片选。确认没有已有驱动占用，再把所需节点的 status 改为 okay 并运行 `make overlays`。基础树需提供对应符号。编译成功只说明语法通过，加载方式取决于板卡和启动器。

## 面板

[panel.dtso](panel.dtso) 假定 gpio0 的第 5 线为低有效按键，第 6 线为高有效 LED。按键需支持双边沿中断。可选 debounce-us 需要控制器硬件消抖支持。启用 GPIOLIB、INPUT、INPUT_EVDEV 和 LEDS_CLASS。驱动注册 KEY_ENTER，挂起时屏蔽 IRQ，恢复时重新采样。测试脚本只读亮度并检查输入设备。用 evtest 选择 NV panel key，按下和释放应各出现一次事件。

```sh
sudo insmod build/ko/nv_panel.ko
build/bin/nv_test_platform /sys/class/leds/*:green:status
```

## RTC 与寄存器访问

[rtc.dtso](rtc.dtso) 用独立的实验 compatible 绑定 DS1307，地址为 0x68。需启用 RTC_CLASS、I2C、REGMAP_I2C。驱动使用 regmap 连续读写 7 个寄存器，支持 2000 至 2099 年，写入采用 24 小时制。振荡器停止时读取会失败。已有系统 RTC 不要重复绑定。示例中的 rtc1 要换成本机对应编号。

```sh
sudo insmod build/ko/nv_ds1307.ko
build/bin/nv_test_rtc /sys/class/rtc/rtc1
```

[i2c.dtso](i2c.dtso) 仅用于有可读写 0 号字节寄存器的实验设备。0x50 可能已有板载 EEPROM，自动测试仅使用 i2c-stub。[spi.dtso](spi.dtso) 示例使用 CS0，先检查 spidev 等已有节点。

## 外部看门狗

[watchdog.dtso](watchdog.dtso) 只适合独立使能线、双边沿翻转喂狗、固定超时的硬件。需启用 GPIOLIB 和 WATCHDOG。timeout-sec 必须与外部电路一致，驱动无法改变硬件超时。绑定时将使能线置为逻辑低。不要接管运行中的看门狗。打开 /dev/watchdogN 会启动计时，停止喂狗或长时间休眠可能造成硬件复位。下面的检查仅读取 sysfs。

```sh
sudo insmod build/ko/nv_gpio_wdt.ko
build/bin/nv_test_watchdog /sys/class/watchdog/watchdog0
```

## DMA

无需设备树。启用 DMA_ENGINE 和支持 DMA_MEMCPY 的控制器。测试申请一个空闲且支持终止及同步的通道，复制并比对 4096 字节，释放资源后卸载。无合适通道时返回 ENODEV。等待 3 秒超时后请求同步终止。若控制器拒绝终止，驱动会等待传输完成以避免提前释放内存，此时加载可能阻塞。

```sh
sudo build/bin/nv_test_dma
```
