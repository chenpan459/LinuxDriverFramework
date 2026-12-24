# LinuxDriverFramework

15 个子系统各占一个目录。打开 [i2c/](i2c/) 即可查看接口 `nv_i2c.h`、实现 `nv_i2c.c`、示例 `nv_i2c_demo.c` 和模块 Makefile。用户态程序和设备测试脚本集中在 [app/](app/)，公共构建规则在 [common/](common/)。

## 一键编译和测试

在已安装构建依赖和 iproute2 的 Linux 测试机上，以普通用户运行以下命令。

```sh
sh build.sh
```

脚本依次清理构建产物、按 nproc 并行编译、执行 make check 和 make test-sdk，最后通过 sudo 运行 tests/smoke.sh。冒烟测试会加载和卸载内核模块，写入新建的临时内存盘。任一步失败都会停止并返回该步的退出码。

## 故障注入和自动化并发测试

在专用 Linux 测试机或虚拟机上执行。默认的 `sh build.sh` 保留原有冒烟流程。以下模式都会先清理、编译、检查和运行 SDK 单测。

```sh
sh build.sh fault         # 仅做 FIFO 故障及恢复测试
sh build.sh stress 10     # 普通内核，先测故障恢复，再跑 10 轮并发测试
sh build.sh lockdep 10    # 在打开锁依赖验证的内核上运行
sh build.sh kasan 10      # 在 Generic KASAN 内核上运行
sh build.sh kcsan 30      # 在 KCSAN 内核上运行
```

最后三条命令分别在对应内核启动后执行。脚本不安装、切换或重启内核。需要匹配当前内核的构建树，模式检查失败时可查看下方配置方法。已完成构建可直接使用 `sudo make fault`、`sudo make stress-all ROUNDS=10`、`sudo make lockdep`、`sudo make kasan` 或 `sudo make kcsan`。原 `make stress` 仍只测试已经加载的 FIFO。

### 测试范围和报告

- `fault_once` 是 nv_char_fifo 的加载参数。0 关闭，1 在申请打开名额后返回 ENOMEM，2 在写入前返回 EIO，3 在读出前返回 EIO，4 在驱动注册后模拟初始化失败。每次加载只触发一次。tests/fault.py 校验初始化回滚、名额归还、字节流完整性和重新加载。无需修改系统的 failslab 或 fail_page_alloc。
- 压力模式每轮重新加载测试模块，执行 FIFO 四读四写、虚拟字符设备解绑重绑、并行内存盘读写、四路网络回环、UART 和 echo 测试，再逆序卸载。具体跳过项见各轮日志，不含真实硬件测试。
- 轮数默认为 10，可选 1 至 10000。故障阶段和每轮各有 180 秒超时，超时先发送 TERM，30 秒后再尝试 KILL。内核不可中断等待可能仍需人工恢复测试机。任何失败均停止后续轮次。
- 压力和调试模式需要 root 能读取 /dev/kmsg。只检查从测试开始后新增的内核消息，不清空日志。检测到内核异常、丢失日志或检测器停用会报错。期间其他驱动产生的告警也可能导致失败。每次在 build/reports/ 下建立独立目录，保存 result.json、kernel.log、fault.log 及 round-N.log。使用 sudo 查看，make clean 会保留报告。故障单测模式直接输出到终端。
- 通过仅表示本次运行未发现匹配的异常。KCSAN 使用采样，建议多轮运行。内核 panic 或断电可能阻止报告写入，建议同时保留虚拟机串口日志。

### 准备调试内核

提供 [Lockdep](tests/lockdep.config)、[KASAN](tests/kasan.config)、[KCSAN](tests/kcsan.config) 三份增量配置。每份单独合并到测试机可启动的基础配置。在项目根目录设置以下变量，使用完整的 Linux 内核源码树和独立的输出目录。

```sh
PROFILE=lockdep   # 也可以选 kasan 或 kcsan
SRC=/path/to/linux
OUT="$HOME/kernel-build-$PROFILE"
FRAGMENT="$PWD/tests/$PROFILE.config"
BASE="/boot/config-$(uname -r)"
mkdir -p "$OUT"
(cd "$SRC" && sh scripts/kconfig/merge_config.sh -m -O "$OUT" "$BASE" "$FRAGMENT")
make -C "$SRC" O="$OUT" olddefconfig
grep -E '^CONFIG_(PROVE_LOCKING|LOCKDEP|KASAN|KASAN_GENERIC|KCSAN)=' "$OUT/.config"
```

上述命令只生成配置。按测试机现有流程编译、安装并启动相应内核及其模块，确认 uname -r 和构建树一致，再回到项目目录运行对应测试。若 Kconfig 丢弃了所需选项，请检查体系结构及编译器支持。检测器模式读取 /proc/config.gz 或 /boot/config-当前版本，并额外检查以下信息。

| 模式 | 检查条件 |
|---|---|
| Lockdep | CONFIG_PROVE_LOCKING、CONFIG_LOCKDEP 以及 /proc/lockdep_stats 中的 debug_locks |
| KASAN | CONFIG_KASAN、CONFIG_KASAN_GENERIC 和 FIFO 模块中的 __asan_ 符号 |
| KCSAN | CONFIG_KCSAN、FIFO 模块中的 __tsan_ 符号和 /sys/kernel/debug/kcsan 中的 enabled。需要已挂载 debugfs |

KASAN 和 KCSAN 模式使用 binutils 的 nm。更多配置说明见 Linux 的 [Lockdep](https://docs.kernel.org/locking/lockdep-design.html)、[KASAN](https://docs.kernel.org/6.8/dev-tools/kasan.html) 和 [KCSAN](https://docs.kernel.org/6.8/dev-tools/kcsan.html) 文档。

## Ubuntu 本机一键安装和编译

```sh
make setup-preview    # 仅预览，不更新软件源或安装
make setup-build      # 补齐依赖，重新检测编译器并编译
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

顶层 Makefile 将选定的源码和头文件复制到 `build/obj/`，再通过 [Kbuild](Kbuild) 统一构建。只修改子系统目录内的源文件。部署包解压后保留以下目录的相对位置，测试脚本依赖同目录下的 `nv_modules.sh`。

| 输出 | 内容 |
|---|---|
| build/ko/ | 11 个共享核心和 25 个设备或自测模块 |
| build/bin/ | 25 个用户程序或测试脚本及共享脚本 |
| build/dtbo/ | 7 个默认禁用的设备树模板 |
| build/lib/、build/include/ | libnvdriver.so、libnvdriver.a 和公开头文件 |

## 加载和测试

字符设备、块设备、网络、PCI、USB、I²C、SPI、UART、CAN、ADC 和 PWM 的基础示例通常依赖同目录下的 `nv_<子系统>_core.ko`。手动 insmod 时先加载核心，卸载时顺序相反。新增的 NAPI、blk-mq、ADXL345、DMA 示例可独立于项目核心加载。可用 `modinfo -F depends` 查看内核模块依赖。

```sh
make check
make char
sudo insmod build/ko/nv_char_core.ko
sudo insmod build/ko/nv_char_echo.ko
build/bin/nv_test_echo hello
sudo rmmod nv_char_echo
sudo rmmod nv_char_core
```

在测试机上运行以下命令。冒烟测试需要 iproute2、Python 3、timeout 和模块加载权限。请确保 char 核心、自测、echo、demo、FIFO、nv_char_plat、nv_net_napi、nv_block_mq、nv_uart_core 和 nv_uart_demo 均未加载。测试会写满刚创建的 16 MiB 临时内存盘，结束时卸载本次加载的模块。I²C 脚本只在 i2c-stub 上创建临时客户端。自动脚本从 build/bin 运行。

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

SDIO 位于可选扩展目录 [bus/sdio](bus/sdio/)，使用 `make sdio`、`make driver-sdio` 和 `make test-sdio` 构建或测试。它不进入默认 15 子系统构建，以便未启用 MMC/SDIO 的目标内核仍可构建主工程。

## 增加设备

例如将 `i2c/nv_i2c_sensor.c` 加入项目，在 [i2c/Makefile](i2c/Makefile) 的 `modules_i2c` 追加 `nv_i2c_sensor`。测试程序放在 app 下，在 `apps_i2c` 追加不带后缀的名称。运行 `make check` 和 `make i2c`。新增子系统还需在顶层 SUBDIRS 中登记。

## 进阶示例

优先在 Linux 6.8 测试机上验证。以下示例保留在原有子系统目录中。需要外设的测试应在专用设备上运行。

| 示例 | 操作和观察点 |
|---|---|
| [字符 FIFO](char/nv_char_fifo.c) | 先加载 nv_char_core，再加载 nv_char_fifo。独占 /dev/nv_fifo，执行 build/bin/nv_test_fifo 和 make stress。前者检查非阻塞、环回、epoll、SIGIO、ioctl 和映射权限，后者校验阻塞传输并报告 MiB/s。可在 debugfs 的 nv_fifo 目录查看 stats。 |
| [ADXL345](common/nv_adxl345.h) | 选择 nv_i2c_adxl 或 nv_spi_adxl。按板卡修改 dts/nv_*_adxl.dtso 并启用，需 Regmap、IIO 和 IIO kfifo 支持。通过 IIO 的 in_accel_x_raw 等属性读取，接入 INT1 并配置上升沿中断后可选择 XYZ 三轴缓冲采集和时间戳。系统挂起时停止测量，恢复后重设寄存器。 |
| [DMA](dma/nv_dma_pipeline.c) | 加载 nv_dma_pipeline.ko rounds=4。内核线程每个通道提交一项工作，每轮拷贝并校验 4 KiB，所有轮次完成后归还通道。没有支持同步终止的通道会返回 ENODEV。 |
| [PCI](pci/nv_pci_demo.c) | 仅在 QEMU -device edu 虚拟机中加载 nv_pci_core，再加载 nv_pci_demo.ko selftest=1。以 dmesg 中 EDU DMA round trip verified 为成功标志。核心 nv_pci_request_vectors 返回实际分配的向量数，支持 MSI-X、MSI 和 INTx 回退。EDU 使用一个向量。 |
| [USB](usb/nv_usb_demo.c) | 先加载 nv_usb_core。nv_usb_demo.ko async_rx=2 会持续消费测试设备的 Bulk IN 数据并在断开时打印字节数。默认 0，最大 8。遇到 STALL 时在工作队列清除 halt，最多重试三次，挂起和断开时同步停止。 |
| [网络](net/nv_net_napi.c) | nvloop_test 提供四对收发队列，每队独立 NAPI，上限 256 帧。tests/io.py 用四路流量验证 256 帧回环及汇总计数。 |
| [块设备](block/nv_block_mq.c) | /dev/nv_mq 提供最多 4 个硬件队列，每队深度 64。支持读写和 flush，卸载后数据消失。tests/io.py 仅由 smoke.sh 在新建测试设备上执行。 |

## SDK 和专项检查

`make sdk` 构建用户态库。编译应用时使用 `-Ibuild/include`，链接时在目标文件后加 `-Lbuild/lib -lnvdriver`。用 nv_fifo_open 打开后通过 read/write 传输数据。nv_fifo_wait 返回 1 表示可读，0 表示超时，负数表示失败。nv_fifo_status_get 获取状态，nv_fifo_map 仅映射只读状态页，返回 NULL 表示失败。通过 nv_fifo_snapshot 获取一致快照，EAGAIN 时可重试或使用 ioctl。结束时调用 nv_fifo_unmap 和 close。

```sh
make test-sdk          # 本机测试，无需设备
make coverage          # 使用 GCC 和 gcov 查看 SDK 单测覆盖率
make sparse            # 需要 sparse
make checkpatch        # 需要内核源码树中的 scripts/checkpatch.pl
make kunit             # CONFIG_KUNIT 内核，生成 build/kunit/nv_fifo_kunit.ko
make matrix KERNEL_TREES="/path/to/kernel1/build /path/to/kernel2/build"
```

构建矩阵按构建树隔离输出到 build/matrix，遇到失败停止。KUnit 测试模块加载后从内核日志查看 nv_fifo 和 nv_ram 测试结果。不同内核版本和发行版的接口差异仍需逐一编译验证。

## 并发与卸载

框架层统一遵循以下生命周期：先注册并发布资源，运行期间由设备 owner 保持模块引用；注销时先禁止新请求，再停止硬件请求源，最后排空 open 文件、bio、URB、IRQ 或工作项，完成后才释放私有数据。`remove`/`shutdown` 回调负责停止硬件，框架负责公共子系统对象和已登记资源的撤销。

- 字符设备撤销发布后，已打开文件的 poll 会收到挂断，后续读写返回 ENODEV。最后一个文件或映射释放前，解绑会等待。tests/hotplug.py 只对示例创建的虚拟 nv-char-plat 进行解绑和重绑，发现固件设备则跳过。
- USB 挂起和拔出先停止接收、禁止 URB 再提交，再同步撤销工作项。恢复时重新允许提交。PCI EDU 自测仅在实际传输阶段启用总线主控，超时后停止接受完成事件，关闭总线主控并同步释放中断。
- DMA 管线可传 channels=2 rounds=64 background=1。启动时申请 1 到 8 个独占通道，数量不足则全部归还。后台模式的加载成功只代表任务已启动，结果见 dmesg。卸载请求取消，等待各工作项退出。如果控制器拒绝终止，驱动会保留缓冲区并等待完成回调，故障设备可能使卸载持续等待。
- I²C 和 SPI 的互斥锁只覆盖同一设备的框架调用。寄存器读改写使用 nv_i2c_update_bits，多段 SPI 操作使用 nv_spi_message。分开的两次调用仍可能穿插其他事务。sudo build/bin/nv_test_i2c_sysfs 在 i2c-stub 上并发设置八个位，预期最终读到 0xff。
- 两种内存盘按后端页选择 64 把自旋锁之一。跨页分段加锁，不保证整个跨页请求原子完成。
- UART 已持有 port.lock 的回调使用 nv_uart_push_rx_locked 和 nv_uart_write_wakeup_locked。其他调用方使用无后缀版本。硬件驱动的 shutdown 仍需禁用并同步自己的中断及后台任务，之后才能释放端口内存。
