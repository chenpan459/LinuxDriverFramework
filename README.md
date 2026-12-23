# LinuxDriverFramework

15 个子系统各占一个目录。打开 [i2c/](i2c/) 即可查看接口 `nv_i2c.h`、实现 `nv_i2c.c`、示例 `nv_i2c_demo.c` 和模块 Makefile。用户态程序和设备测试脚本集中在 [app/](app/)，公共构建规则在 [common/](common/)。

## Ubuntu 本机一键安装和编译

<<<<<<< HEAD
```
LinuxDriverFramework/
├── char/
│   ├── driver/      # 内核框架 + 示例 .ko
│   ├── app/         # 用户态测试程序
│   └── Makefile
├── block/
├── net/
├── pci/
├── usb/
├── i2c/
├── spi/
├── uart/
├── pwm/
├── can/
├── adc/
├── bus/
│   ├── pci/ usb/ i2c/ spi/ uart/ can/
│   └── sdio/          # SDIO 功能驱动框架
└── Makefile
=======
```sh
make setup-preview    # 仅预览，不更新软件源或安装
make setup-build      # 补齐依赖，重新检测编译器并编译
>>>>>>> 47104a9 (core)
```

只安装依赖可执行 `make setup`。没有 make 时直接执行 `sh scripts/setup.sh`。脚本检查 build-essential、Python 3、设备树编译器、当前内核头文件及对应主版本的 GCC。若缺少 Python 或内核头文件，预览会提示安装后再确定 GCC 版本。自定义 KERNEL_SRC 需要已有构建树。

安装仅在缺包时调用 apt-get update 和 apt-get install -y，普通用户会收到 sudo 提示。使用已配置的软件源，不改默认 GCC，不支持自动安装交叉工具链或 LLVM。普通 make 不会安装软件。安装和编译请用 setup-build，避免同一次 make 解析时提前检测编译器。

## 构建

在 Linux 上准备 GNU Make、编译器和与目标内核匹配的已配置构建树。自动选择 GCC 和静态检查使用 Python 3，设备树和打包需要 dtc。以下命令从项目根目录执行。

```sh
make help
make compiler           # 查看内核编译器选择
make -j4                 # 全部模块和应用
make driver              # 仅内核模块
make app                 # 仅用户态程序及脚本
make i2c                 # 等价于 make -C i2c
make driver-i2c          # 也可 make -C i2c driver
make app-i2c
make clean-i2c
make overlays
make package             # build/LinuxDriverFramework.tar.gz
make clean
```

默认执行 `make` 时，从目标内核构建树的 `include/config/auto.conf` 或 `.config` 读取 GCC 主版本。优先选择已安装的相同主版本，必要时尝试其他可用 GCC，并显示警告。检测会检查内核要求的栈初始化选项，无法保证其他版本支持全部内核参数。若没有可用版本，按提示安装对应 GCC。不会修改系统默认编译器。单独执行 `make app` 不依赖内核配置。

手动指定 `make CC=gcc-12` 会跳过自动选择。使用 `LLVM=1` 或检测到 Clang 内核时，内核编译器由 Kbuild 决定。交叉编译时只查找 `CROSS_COMPILE` 指定的 GCC 前缀。

交叉编译时指定目标内核构建树和工具链。用户态程序会跟踪编译器和参数变化。切换内核构建树或目标平台前运行 `make clean`。

```sh
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KERNEL_SRC=/path/to/kernel/build
```

顶层 Makefile 将选定的源码和头文件复制到 `build/obj/`，再通过 [Kbuild](Kbuild) 统一构建。只修改子系统目录内的源文件。部署包解压后保留以下三个目录的相对位置，测试脚本依赖同目录下的 `nv_modules.sh`。

<<<<<<< HEAD
| 目录 | 驱动模块 | 应用测试 |
|------|----------|----------|
| char | `driver/nv_char_*.ko` | `app/bin/nv_test_*` |
| block | `driver/nv_block_ram.ko` | `app/bin/nv_test_ram` |
| net | `driver/nv_net_dummy.ko` | `app/bin/nv_test_net` |
| pci | `driver/nv_pci_demo.ko` | `app/bin/nv_test_pci` |
| usb | `driver/nv_usb_demo.ko` | `app/bin/nv_test_usb` |
| i2c | `driver/nv_i2c_demo.ko` | `app/bin/nv_test_i2c` |
| spi | `driver/nv_spi_demo.ko` | `app/bin/nv_test_spi` |
| uart | `driver/nv_uart_demo.ko` | `app/bin/nv_test_uart` → `/dev/ttyNV0` |
| pwm | `driver/nv_pwm_demo.ko` | `app/bin/nv_test_pwm` → sysfs |
| can | `driver/nv_can_demo.ko` | `app/bin/nv_test_can` → `nvcan0` |
| adc | `driver/nv_adc_demo.ko` | `app/bin/nv_test_adc` → IIO sysfs |
| bus/sdio | `driver/nv_sdio_demo.ko` | `app/bin/nv_test_sdio` → SDIO sysfs |
=======
| 输出 | 内容 |
|---|---|
| build/ko/ | 11 个共享核心和 19 个设备或自测模块 |
| build/bin/ | 24 个用户程序或测试脚本及共享脚本 |
| build/dtbo/ | 5 个默认禁用的设备树模板 |
>>>>>>> 47104a9 (core)

## 加载和测试

字符设备、块设备、网络、PCI、USB、I²C、SPI、UART、CAN、ADC 和 PWM 的设备模块依赖同目录下的 `nv_<子系统>_core.ko`。手动 insmod 时先加载核心，卸载时顺序相反。其余四个板级示例独立构建。

```sh
make check
make char
sudo insmod build/ko/nv_char_core.ko
sudo insmod build/ko/nv_char_echo.ko
build/bin/nv_test_echo hello
sudo rmmod nv_char_echo
sudo rmmod nv_char_core
```

在测试机上运行以下命令。冒烟测试要求 char 核心、自测、echo 和 demo 均未加载。I²C 脚本只在 i2c-stub 上创建临时客户端。自动脚本从 build/bin 运行。

```sh
make
sudo sh tests/smoke.sh
sudo sh tests/stress.sh 10
sudo build/bin/nv_test_i2c_sysfs
```

在原生 Linux 环境运行 `make test-sysfs` 可使用临时文件验证 ADC 连续两次读写和 PWM 异常清理，无需 root 或真实外设。热解绑测试见 [char/README.md](char/README.md)。

`make test` 会执行静态检查、构建、用户态测试和冒烟测试，加载内核模块需要 root。真实硬件的引脚、地址、供电和看门狗配置见[板级示例](dts/README.md)。

## 模块索引

| 类型 | 目录 |
|---|---|
| 基础设备 | [char](char/)、[block](block/)、[net](net/) |
| 总线和通信 | [pci](pci/)、[usb](usb/)、[i2c](i2c/)、[spi](spi/)、[uart](uart/)、[can](can/) |
| 采样和控制 | [adc](adc/)、[pwm](pwm/)、[platform](platform/)（GPIO、中断、按键和 LED） |
| 其他 | [dma](dma/)、[rtc](rtc/)（DS1307 和 Regmap）、[watchdog](watchdog/) |

## 增加设备

例如将 `i2c/nv_i2c_sensor.c` 加入项目，在 [i2c/Makefile](i2c/Makefile) 的 `modules_i2c` 追加 `nv_i2c_sensor`。测试程序放在 app 下，在 `apps_i2c` 追加不带后缀的名称。运行 `make check` 和 `make i2c`。新增子系统还需在顶层 SUBDIRS 中登记。
