# OrayOS Tiny 更新日志

本文档主要描述历史更新日志。

|    时间    | 作者  | 修改内容 |
| :--------: | ----- | -------- |
| 2026.01.12 | lintel | 初稿     |
| 2026.01.18 | lintel | SDIO/FS  |

## 2026.01.18
1. **SDIO 驱动与文件系统**
    - 集成 SDIO 驱动，支持宽总线检测与 1-bit 模式自动回退容错。
    - 启用 **FatFs** 和 **LittleFS** 文件系统支持 (Kconfig 可配置)。
    - 新增 `sd` Shell 命令：支持 `init`, `info` (详细CID/CSD信息), `read` (扇区读取)。
    - 新增文件系统 Shell 命令：
        - FAT32: `rm`, `mkfile`
        - LittleFS: `lmount`, `lls`, `lcat`, `lmkdir`, `lrm`, `lmkfile`
    - 修复 SD 卡初始化超时 (`SDIO_DATATIMEOUT`) 导致的假死问题。
    - 修复 SD 卡容量显示格式。

2. **驱动重构与配置**
    - 重构 Kconfig 菜单结构：分离 SDIO, Filesystem, LED, KEY 子菜单。
    - 重命名驱动：`led_driver` -> `gpio_led`, `key_driver` -> `gpio_key`，统一命名规范。
    - 完善 `Makefile` 依赖关系，确保 `cmd_sd.o` 和文件系统源文件正确编译。

## 2026.01.17
1. **NVRAM 功能增强**
    - 集成 FlashDB KVDB 到 `src/drivers/nvram`。
    - 实现 `nvram` Shell 命令：`get`, `set`, `del`, `reset`, `show`。
    - `main.c` 增加开机自动初始化 NVRAM。
    - 只读 `fdb_cfg.h` 配置支持 `printf` 输出调试信息。
    - 支持 Kconfig 配置 NVRAM 偏移 (`NVRAM_OFFSET`) 和大小 (`NVRAM_SIZE`)。

2. **系统/调试修复**
    - 修复串口 `printf` 换行问题 (`debug.c`): 自动在 `\n` 前插入 `\r`。
    - 修复编译错误: 修正 `fdb_cfg.h` 头文件包含及 `FLASH_BASE` 宏定义。
    - 优化 `fdb_port.c` FAL 适配层，支持动态地址配置。

3. **Flash 驱动优化**
    - 重构 `flash.c`，支持快速擦写 (`fast_flash_erase`, `fast_flash_write`)。
    - 修复 Flash 擦除失败问题 (Double Unlock)。

## 2026.01.16
1. **BSP & 内核更新**
    - 同步 WCH EVT 代码，合并启动文件 (Startup)。
    - 更新 `system_ch32v30x` 核心文件。
    - FreeRTOS 端口版本升级。

2. **Flash 驱动改进**
    - 实现基于 ROM API 的快速擦写 (`fast_flash_erase`, `fast_flash_write`)。
    - 修复擦除失败问题：更新厂商库至 V1.0.1 并使用 ROM_ERASE。

3. **文档**
    - 新增 Flash 操作文档。

## 2026.01.15
1. **配置重构**
    - 将 `sys_config` 重命名为 `product_config`，移除通用配置结构。
    - 清理生成文件：不再跟踪 `autoconf.h`。

## 2026.01.14
1. **网络功能**
    - 新增 **WireGuard** 支持及演示 (`src/application/wireguard`)。
    - 将 WireGuard 加密库拆分至 `src/crypto`。
    - LwIP 升级至 2.2.1。
    - 新增 IPv6 支持及 Ping 修复。

2. **应用程序**
    - 新增 **ser2net** 透传应用 (UART2)。
    - 新增 `product` 命令及系统配置功能。
    - 优化 Shell 启动交互与版本配置。

3. **构建系统 & RTOS**
    - Makefile 迁移至 **Kbuild** 风格语法。
    - FreeRTOS 升级至 **LTS 2024.06.04 v11.1.0**。
    - 切换至 WCH 优化的 RISC-V FreeRTOS 端口。
    - 新增 YD-CH32V307VCT6 开发板默认配置。

4. **驱动 & 工具**
    - 重构 Flash 驱动并集成自动看门狗。
    - 引入代码格式化工具 (Code Style Tools)。

5. **文档**
    - 更新 README，新增 roadmap 状态。
    - 新增 Qingke RISC-V 差异文档。

## 2026.01.13
1. **网络与协议栈**
    - 新增 iPerf 服务器用于带宽测试。
    - 新增 Telnet 服务器用于远程 Shell 访问。
    - LwIP 集成硬件 RNG 支持。

2. **Shell 增强**
    - 新增交互式命令 Shell。
    - 修复 Ping RTT 测量 (使用 CPU 周期计数器)。
    - 新增 LwIP 网络调试命令。

3. **驱动开发**
    - **SPI Flash**: 新增 SFDP 支持的 SPI NOR Flash 驱动，支持 Kconfig 配置 CS 引脚。
    - **UART**: 提取独立 UART 驱动模块。
    - **Misc**: 新增 ChipID, RTC, Watchdog 驱动。
    - **Ethernet**: 增强驱动配置，支持 LED 指示，自动应用 Kconfig。

4. **加密库**
    - 新增 SM2/SM3/MD5/SHA256 加密模块。

5. **构建系统**
    - 实现基于 Kconfig 的条件编译。
    - 重构项目目录结构 (src/drivers, src/net)。
    - 添加 Firmware 大小分析脚本。
    - 添加 wlink 烧录工具支持。

## 2026.01.12
1. **项目启动**
    - 初始化项目结构。
    - 引入 Kconfig 构建系统。
    - 启用 FPU 支持。
    - 添加参考项目与基础文档。
