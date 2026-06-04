# TinyBoot v3.0 (SRAM Edition)

适用于 **CH32V307/V317** RISC-V 微控制器的模块化、轻量级 C/Assembly 引导加载程序 (Bootloader)。  
该版本采用了独特的 **SRAM 全量执行架构**，支持 **UART** 和 **USB HID** 两种高速 IAP 模式，且严格控制在 **4KB** 的存储空间内。

## 主要特性

- **SRAM 架构**: 启动后将 Bootloader 代码全量搬运至 SRAM (0x20000000) 运行，支持安全的 **Bootloader 自更新**。
- **超小体积**: 编译后仅约 3.8KB (Flash 限制为 4KB)。
- **双模 IAP**:
  - **UART IAP**: 基于 Sync 帧头的私有协议，支持自动波特率 (默认 115200)，支持抗干扰传输。
  - **USB HID IAP**: 免驱 HID 设备 (Generic HID)，无需安装驱动，传输更加稳定高效。
- **GUI 刷机工具**: 提供跨平台 (Python/Tkinter) 图形化工具，支持中英文界面，一键完成烧录。
- **智能烧录**: 支持 Smart Erase (非空才擦除) 和 自动 Padding (对齐到 256 字节)。
- **高度可配置**: 支持 Kconfig (`make menuconfig`) 图形化配置，可裁剪 USB/Key/LED 功能。
- **SRAM 容量检测**: 自动识别并打印 SRAM 大小 (32KB/64KB/96KB 等)。
- **系统健壮性**:
  - 启动失败自动回退机制 (Stack Pointer 检查)。
  - IWDG 看门狗复位保护。

## 目录结构

```text
bootloader/
├── bootloader.h       # 核心头文件 (寄存器、协议宏定义)
├── Kconfig            # Kconfig 配置文件 (USB, Key, LED)
├── main.c             # 主逻辑：菜单、超时跳转、异常处理
├── iap.c              # Flash 原语与缓冲区管理 (Smart Erase, Flush)
├── uart_iap.c         # UART IAP 协议实现
├── usb.c              # USBFS 驱动核心 (中断处理，端点管理)
├── usb_hid_flash.py   # USB HID 协议处理脚本
├── startup.S          # 启动汇编 (SRAM 代码搬运，向量表)
├── bootloader.ld      # 链接脚本 (LMA=Flash, VMA=SRAM)
└── tools/
    └── gui_flash_tool.py # [推荐] 跨平台 GUI 刷机工具
```

## 编译指南

确保已安装 `riscv-none-elf-gcc` 工具链。

```bash
cd bootloader
# 1. 配置 (可选)
make menuconfig

# 2. 编译
make clean
make
```

编译完成后，将在当前目录下生成 `bootloader.bin`。

## 安装说明

将 Bootloader 烧录至 Flash 起始地址 (`0x08000000`)。

```bash
make flash_bootloader
# 或者手动烧录:
wlink flash --address 0x08000000 bootloader.bin
```


## 配置指南 (Kconfig)

通过 `make menuconfig` 可配置以下选项：

- **Enable USB IAP**: 启用 USB HID 刷机功能 (占用约 1.2KB Flash)。
- **Bootloader Entry Key**: 配置进入 IAP 模式的按键 (Port/Pin/Active Level)。
- **Status LED**: 配置状态指示灯 (Port/Pin/Active Level)。

## 使用说明

### 1. 启动菜单
将 USB 转 TTL 模块连接至 **UART1** (PA9/TX, PA10/RX)。  
打开串口终端，设置为 **115200 8N1**。  
复位开发板，即可看到如下菜单：

```text
=== TinyBoot v3.0 ===
1. Boot App (Default)
2. UART IAP
3. USB IAP
5. Update Bootloader (UART)
Select [1-5]:
```

*   **选项 1 (或超时)**: 跳转至 `0x08001000` 处运行主应用程序。
*   **选项 2**: 进入 UART IAP 刷机模式（配合 GUI 工具）。
*   **选项 3**: 进入 USB HID 刷机模式（PC 将识别为 HID 设备）。
*   **选项 5**: 更新 Bootloader 自身 (仅 UART)。

### 2. 使用 GUI 工具刷机 (推荐)
无需记住复杂的命令行，直接运行图形化工具：

```bash
python3 tools/gui_flash_tool.py
```

*   **界面语言**: 支持中文/英文 (默认中文)。
*   **UART 模式**: 选择串口号，点击 "进入 IAP" (Enter IAP)，然后选择固件下载。
*   **USB 模式**: Bootloader 选择菜单 3 进入 USB 模式，工具选择 USB 接口，直接点击 "开始下载"。
*   **自动填充**: 工具会自动检测固件大小，不足 256 字节倍数时自动填充 0xFF，防止数据丢失。
