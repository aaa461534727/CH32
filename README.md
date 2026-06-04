# OrayOS Tiny项目

## 一. 项目介绍
### 1.1 OrayOS Tiny介绍
OrayOS Tiny 是一款基于 FreeRTOS 内核深度定制的嵌入式实时操作系统（RTOS）。
它继承了 FreeRTOS 极简、稳定、可裁剪的基因，并针对 RISC-V 架构（特别是沁恒 CH32V和ESP32系列MCU）进行了硬件底层的专项优化，
旨在为Oray的物联网节点、工业控制及消费电子提供一个高度可定制化，高实时性、低功耗、极小资源占用的系统底层框架。

计划支持的RISC-V芯片系列:
* CH32V RISC-V系列MCU
* ESP32 RISC-V系列MCU
* GD32V RISC-V系列MCU

#### 1.1.2 核心优势
OrayOS Tiny 并非从零开始，而是基于业界最流行的 FreeRTOS 内核构建，这意味着它天然具备了工业级的可靠性：

* 强实时抢占式调度：支持基于优先级的抢占式调度算法，确保高优先级的关键任务（如电机控制、通信中断）能够毫秒级响应。
* 丰富的同步通信机制：完整保留了信号量（Semaphore）、互斥量（Mutex）、消息队列（Queue）和事件组（Event Group），轻松解决多任务间的资源竞争与数据传递。
* 灵活的内存管理：支持 heap_1 到 heap_5 多种内存分配策略，适应不同 RAM 大小的 CH32V 芯片（从几十 KB 到几百 KB 不等）。

#### 1.1.2 硬件适配：为RISC-V而生
OrayOS Tiny 针对 CH32V 系列芯片的硬件特性进行了“量体裁衣”：

* RISC-V上下文切换优化：针对 RISC-V 的寄存器组特性，支持硬件压栈等特性，精简了任务切换时的压栈/出栈流程，提升系统运行效率。
* 中断控制适配：完美适配沁恒的PFIC/ECLIC 中断控制器，支持中断嵌套与特权级管理，确保硬件中断与 OS 内核的和谐共存。
* Tickless 低功耗模式：利用 RISC-V 的 mtime/mtimecmp 计时器实现低功耗模式。在系统空闲时自动停止 Tick 中断并进入休眠，大幅延长电池供电设备的续航。

#### 1.1.3 "Tiny" 的含义：极致轻量

正如其名，OrayOS Tiny 追求极致的资源利用率，特别适合资源受限的 MCU：

* 极小的 Flash/RAM 占用：通过裁剪不必要的内核功能，最小内核仅需极少的Flash空间，为用户的应用程序留出更多宝贵资源。
* 模块化设计：支持Menuconfig参数和应用选择，软件定时器、协程等功能组件化，用户可根据项目需求通过菜单选项一键开启或关闭。

### 1.2 OrayOS Tiny的应用场景
由于 OrayOS Tiny 结合了 FreeRTOS 的生态与 CH32V 的性价比，它非常适合以下应用：
* 工业物联网网关（多任务处理：采集 + 协议转换 + 上云）
* 电机驱动控制（利用 CH32V307 等高性能芯片配合高实时调度）
* 便携式消费电子（利用 Tickless 模式实现超长待机）

未来可能涵盖的贝锐硬件产品系列:
* 智能插座系列
* 蒲公英DTU系列
* 蒲公英智能交换机
* 向日葵控控扩展产品
* 硬件产品SMU
* 其他小部件产品


## 二. 目标和里程碑（Roadmap）

[OrayOS-Tiny开发路线图](./Roadmap.md)

## 四. 开发入门

### 4.1 代码目录说明
```
OrayOS-Tiny/
├── docs/                   # 文档目录 (芯片手册、原理图等)
├── scripts/                # 构建脚本 (Kconfig等)
├── src/                    # 源代码目录
│   ├── bsp/                # 板级支持包 (外设库、启动文件)
│   ├── core/               # 系统核心配置
│   ├── drivers/            # 设备驱动
│   │   └── net/            # 网络驱动 (以太网)
│   ├── FreeRTOS/           # FreeRTOS 内核
│   ├── include/            # 头文件 (含Kconfig生成的配置)
│   ├── main/               # 主程序入口
│   ├── net/                # 网络协议栈 (LwIP)
│   └── crypto/             # 加密算法库 (SMx, ChaCha20, Poly1305, etc.)
├── tools/                  # 辅助工具目录
│   ├── minichlink/         # C语言实现的烧录工具
│   ├── wlink/              # Rust实现的烧录工具 (推荐)
│   ├── toolchain/          # GCC工具链压缩包
│   └── 50-wch.rules        # udev规则文件
├── toolchain/              # 解压后的工具链目录
├── Kconfig                 # 配置菜单定义
├── Makefile                # 主构建文件
└── README.md               # 本文档
```

### 4.2 编译环境准备（以 Debian/Ubuntu 为例）

#### 4.2.1 安装基础依赖
```bash
sudo apt update
sudo apt install build-essential git python3 python3-pip \
                 libusb-1.0-0-dev libudev-dev pkg-config \
                 libncurses-dev flex bison
```

#### 4.2.2 安装 Kconfiglib (用于配置菜单)
```bash
pip3 install kconfiglib
```

#### 4.2.3 安装 Rust 环境 (用于编译 wlink 烧录工具)
```bash
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
source $HOME/.cargo/env
```

#### 4.2.4 准备工具链
```bash
make toolchain
```

#### 4.2.5 编译辅助工具
```bash
# 编译所有工具 (minichlink + wlink)
make tools

# 或单独编译
make tools-minichlink    # 仅编译 minichlink
make tools-wlink         # 仅编译 wlink (需要Rust)
```

#### 4.2.6 设置 USB 权限 (udev 规则)
```bash
sudo cp ./tools/50-wch.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
```

### 4.3 编译项目

#### 4.3.1 配置项目
```bash
# 图形化菜单配置
make menuconfig

# 或使用文本配置
make config
```

#### 4.3.2 编译固件
```bash
make            # 编译项目
make clean      # 清理编译产物
make distclean  # 完全清理 (包括配置文件)
```

### 4.4 烧录与调试

连接 WCH-Link 调试器后，使用以下命令：

#### 4.4.1 烧录固件 (使用 wlink，推荐)
```bash
make flash          # 烧录固件
```

#### 4.4.2 烧录固件 (使用 OpenOCD)
```bash
make openocd_flash  # 使用OpenOCD烧录
```

#### 4.4.3 调试命令
| 命令 | 说明 |
|------|------|
| `make flash` | 使用 wlink 烧录固件 |
| `make openocd_flash` | 使用 OpenOCD 烧录固件 |
| `make reset` | 复位 MCU |
| `make halt` | 暂停 MCU |
| `make erase` | 擦除 Flash |
| `make regs_dump` | 导出寄存器内容 |
| `make flash_info` | 显示 Flash 信息 |
| `make gdb` | 启动 OpenOCD GDB 服务器 |

#### 4.4.4 工具相关命令
| 命令 | 说明 |
|------|------|
| `make tools` | 编译所有工具 |
| `make tools-minichlink` | 编译 minichlink |
| `make tools-wlink` | 编译 wlink |
| `make tools-clean` | 清理工具编译产物 |
| `make tools-install` | 安装工具到 /usr/local/bin |

### 4.5 Shell 调试命令

OrayOS-Tiny 内置了交互式 Shell，通过串口 (115200 波特率) 连接后即可使用。

#### 4.5.1 连接 Shell

使用任意串口工具连接 MCU 的调试串口：
```bash
# Linux 下使用 picocom
picocom -b 115200 /dev/ttyUSB0

# 或使用 screen
screen /dev/ttyUSB0 115200

# 或使用 minicom
minicom -D /dev/ttyUSB0 -b 115200
```

连接成功后将看到 Shell 提示符：
```
========================================
  OrayOS-Tiny Shell
  Type 'help' for available commands
========================================
#
```

#### 4.5.2 命令列表

请参考: [OrayOS Tiny Shell手册]( ./docs/Tiny-Shell命令手册.md)

#### 4.5.3 命令详解与示例

##### 系统信息命令

```bash
# 显示芯片信息
# chip
Chip: CH32V307VCT6
Flash: 288 KB
SRAM: 64 KB
CPU: 72 MHz
UUID: 35-47-89-26-3B-38-F9-A5-39-E3-39-E3
Chip ID: 0x30700518

# 显示内存使用情况
# free
Heap Info:
  Total:    32768 bytes
  Free:     18208 bytes
  MinFree:  18208 bytes (Watermark)
  Used:     14560 bytes (44%)

# 显示运行时间
# uptime
Uptime: 0 days, 00:05:32
```

##### RTC 时钟命令

```bash
# 获取当前 RTC 时间
# rtc get
RTC Time: 2026-01-13 14:26:41 (1768314401)

# 设置 RTC 时间 (Unix 时间戳)
# rtc set 1704067200
RTC set to 1704067200
```

##### GPIO 控制命令

```bash
# 读取 GPIO 状态
# gpio get PA0
PA0: 1

# 设置 GPIO 高电平
# gpio set PA0
Set PA0 HIGH

# 设置 GPIO 低电平
# gpio reset PA0
Set PA0 LOW

# 切换 GPIO 状态
# gpio toggle PA0
Toggled PA0
```

##### Flash 操作命令

```bash
# 显示 Flash 信息
# flash info
FLASH_OBR: 0x0000007C
  RDPRT:      Inactive
  IWDG_SW:    Software
  STDBY_RST:  No Reset
  RAM_CODE:   0x0 (192KB Code + 128KB RAM)

# 查看读保护状态
# flash protect
Read Protection: Disabled
```

##### 内存 Dump 命令

```bash
# 从地址 0x08000000 读取 64 字节
# md 08000000 64
Dump 0x08000000 (64 bytes):
  08000000: 6f 00 60 7c 13 00 00 00 13 00 00 00 13 00 00 00  o.`|............
  08000010: 13 00 00 00 13 00 00 00 13 00 00 00 13 00 00 00  ................
  08000020: 13 00 00 00 13 00 00 00 13 00 00 00 13 00 00 00  ................
  08000030: 13 00 00 00 73 00 10 00 00 00 00 00 00 00 00 00  ....s...........
```

##### IRQ 中断状态命令

```bash
# 显示当前中断状态
# irq
IRQ Status (PFIC):
  Group 0: ISR=00040000 IPR=00000000 IACTR=00000000
  Group 1: ISR=00000000 IPR=00000000 IACTR=00000000
  Group 2: ISR=00102000 IPR=00000000 IACTR=00000000
  Group 3: ISR=00000000 IPR=00000000 IACTR=00000000

Active/Enabled IRQs:
  IRQ  18: [USART1         ] [X] En  [ ] Pend  [ ] Act
  IRQ  77: [ETH            ] [X] En  [ ] Pend  [ ] Act
  IRQ  84: [USBHS          ] [X] En  [ ] Pend  [ ] Act
```

##### 系统信息命令 (uname)

```bash
# 显示系统信息
# uname
System:  OrayOS-Tiny
Version: v0.1.0
Kernel:  FreeRTOS V11.0.1
Model:   CH32V307VCT6
Flash:   288 KB
SRAM:    64 KB
Clock:   72 MHz
UUID:    35-47-89-26-3B-38-F9-A5-39-E3-39-E3
```

##### 哈希计算命令

```bash
# SM3 国密哈希 (256-bit)
# sm3 hello
SM3: becbbfaae6548b8bf0cfcad5a27183cd1be6093b1cceccc303d9c61d0a645268

# MD5 哈希 (128-bit)
# md5sum hello
MD5: 5d41402abc4b2a76b9719d911017c592

# SHA256 哈希 (256-bit)
# sha256sum hello
SHA256: 2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824
```

##### SM2 国密加密命令

```bash
# 显示 SM2 命令帮助
# sm2
Usage: sm2 <keygen|test|encrypt|sign>
  sm2 keygen         - Generate SM2 key pair
  sm2 test           - Run SM2 self-test
  sm2 encrypt <msg>  - Encrypt message
  sm2 sign <msg>     - Sign message

# 生成 SM2 密钥对
# sm2 keygen
Generating SM2 keypair...
Private Key: d9090d732249b661b7fe28d86d251c93b6928c49fd6d5b784dbf5c499b6d75d7
Public Key X: cb95eb6b7fae110d1fcac21c2b6cb42f081676d82ef5e73efaeac86d301b6c55
Public Key Y: 955631349a7f2b1e568c9a8f883fd4a99c841327cc2ec2a823dea88b8215024d
Time: 3372 ms

# 签名消息
# sm2 sign hello
Generating keypair...
Signing "hello"...
Signature R: 9f3d193f20b3c6850b0a3670ff680b95ddf9f869ff0e94e0697bd012fd9f62b7
Signature S: 96710ac8aec7da172a50a0f36ed1a0e1899ba094a37c549ed5ff6968bfdd8507
Verifying... OK

# 运行 SM2 完整自测
# sm2 test
Running SM2 self-test...
[1/4] Generating keypair... OK (3293 ms)
[2/4] Encrypting... OK (6210 ms, 113 bytes)
[3/4] Decrypting... OK (3296 ms)
[4/4] Sign & Verify... OK (sign 6951 ms, verify 6562 ms)

SM2 Self-Test: PASSED
```

##### 看门狗命令

```bash
# 初始化看门狗 (5000ms 超时)
# wdt init 5000
[WDT] Initialized (timeout = 5000 ms)

# 喂狗
# wdt feed
WDT: Feed!
```

#### 4.5.4 Shell 快捷键

| 快捷键 | 功能 |
|--------|------|
| `↑` / `↓` | 浏览命令历史 |
| `Backspace` | 删除字符 |
| `Enter` | 执行命令 |

### 4.6 快速开始示例

```bash
# 1. 克隆项目
git clone <repository_url>
cd OrayOS-Tiny

# 2. 准备环境
make toolchain
make tools

# 3. 配置项目 (选择目标芯片等)
make menuconfig

# 4. 编译
make

# 5. 烧录 (连接WCH-Link后)
make flash

# 6. 查看串口输出 (波特率115200)
# 使用任意串口工具连接
picocom -b 115200 /dev/ttyUSB0

# 7. 在 Shell 中测试
# help
# chip
# free
# sm2 test
```

### 4.7 代码规范

本项目严格遵循 Linux 内核编码风格。在提交代码前，请务必详细阅读以下文档并进行自查：

*   [OrayOS-Tiny Linux 内核编码规范](./docs/code-style.md)

**核心要求**：

*   **缩进**：使用 8 字符宽度的 TAB，严禁使用空格进行缩进。
*   **行长**：尽量控制在 80 字符以内。
*   **函数命名**：使用下划线分隔的小写字母 (snake_case)。
*   **大括号**：K&R 风格 (左括号在行尾，函数定义除外)。
*   **变量定义**：变量定义在函数开头，使用snake_case风格。
*   **禁忌**：本项目拒绝接纳 `CamelCase`（驼峰式）或 `HungarianNotation`（匈牙利命名法）的新代码！！！

## 五. 系统测试
### 5.1 系统压力测试

## 六. 版权声明
OrayOS-Tiny项目**为上海贝锐信息科技股份有限公司**商业化项目

* OrayOS
* 项目构建脚本参考自:
* https://github.com/gregdavill/CH32V307-makefile-example
* https://github.com/Community-PIO-CH32V/platform-ch32v
* https://github.com/Community-PIO-CH32V/ch32-pio-projects
* https://github.com/cnlohr/ch32fun
* https://github.com/aystarik/ch347-i2c-spi-gpio

### 4.1 贡献者
* 上海贝锐信息科技股份有限公司深圳分公司
* 蒲公英路由器OrayBox项目组
* 项目发起人: lintel<lintel@oray.com/lintel.huang@gmail.com>

