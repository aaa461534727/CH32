
## 二.开发路线图(Roadmap)

### 2.1 项目目标
* [x] 支持常见国产RISC-V MCU (CH32V/ESP32等)
  * [x] 适配 CH32V307系列MCU
  * [ ] 适配 CH32V203系列MCU
  * [ ] 适配 CH32V407系列MCU
  * [ ] 适配 CH32V417系列MCU
  * [ ] 适配ESP32-C3系列MCU

* [x] 支持常见UART/SPI/RTC/Flash/WDT等外设接口
* [x] 支持网络协议栈 (LwIP v2.2.1, 支持IPv4/DHCP/DNS)
* [ ] 支持常见网络通信协议 (HTTP/TLS/MQTT等)
* [x] 支持  VPN 协议进行安全组网 (支持 ChaCha20-Poly1305/X25519)
  * [x] 支持WireGuard VPN


### 2.2 项目路线图(Roadmap)

#### 2.2.1 第一阶段：内核稳固与基础设施 (v0.1 - v0.9)
目标：打造一个“跑得稳、睡得着、易调试”的最小系统。
* [x] 完成基于CH32V MCU的基础系统和编译框架。
* [x] 支持自动构建并为未来自动测试打下基础 (Makefile/Kconfig Refactor)。
* [x] Shell (CLI) 工具：移植轻量级 Shell，支持 ps, free, top, uname 等命令。

#### 2.2.2 第二阶段：外设生态与 USB (v1.0 - v1.4)
目标：让系统“有手有脚”，能连接万物。
* [x] 统一驱动模型：Shell/UART/ETH/Flash/RTC 等驱动已初步统一。
* [ ] USB 协议栈 (关键)：集成 CherryUSB。
* [ ] 存储支持：LittleFS/FATFS。
* [ ] 增加backtrace机制
  * [ ] 给FreeRTOS增加backtrace，由Kconfig控制开关

#### 2.2.3 第三阶段：连接、安全与 OTA (v2.0 - v2.4)
目标：呼应 "Oray" 之名，实现网络化与远程管理。
* [x] 网络协议栈：适配 LwIP。
* [x] 驱动适配：CH32V307 内置以太网 MAC + 10M PHY。
* [x] 安全层 (Security)：集成加密算法库 (SM2/3/4, ChaCha20, Poly1305等)。
* [x] VPN 支持：集成 WireGuard 协议。
* [ ] OTA (Over-The-Air)：设计 Bootloader。
  * [x] 开发Bootloader，
  * [x] 让Bootloader支持IAP
    * [x] 支持USB IAP
    * [x] 支持UART IAP
    * [ ] 支持从SPI Flash加载固件并进行OTA


### 3.2 已完成功能和未完成功能

#### 已完成功能 (Features)
1.  **内核与基础系统**:
    *   基于 FreeRTOS v11.1.0 内核，针对 RISC-V 优化。
    *   完整的 Kconfig 配置系统，支持通过 `make menuconfig` 裁剪系统功能。
    *   现代化的 Kbuild 风格构建系统 (Makefile)，模块化管理源码。

2.  **网络协议栈 (Network)**:
    *   集成 LwIP v2.1.3 协议栈。
    *   支持以太网驱动 (CH32V307 内置 MAC/PHY)，支持中断驱动的高效收发。
    *   支持 IPv4, UDP, TCP, ICMP, DHCP (自动获取IP), DNS (域名解析)。

3.  **安全与加密 (Security & Crypto)**:
    *   **WireGuard VPN**: 支持标准的 WireGuard 协议，实现端到端的安全三层组网。
    *   **加密算法库**: 模块化集成了 SM2, SM3, MD5, SHA256, BLAKE2s, ChaCha20, Poly1305, X25519 等算法。
    *   算法可裁剪：通过 Kconfig 按需选择，最大化节省 Flash 空间。

4.  **外设驱动 (Drivers)**:
    *   UART (串口), RTC (实时时钟), Flash (片内/片外), Watchdog (看门狗), ChipID (唯一ID)。

5.  **交互工具 (Shell)**:
    *   功能强大的命令行接口，支持命令自动补全、历史记录。
    *   提供 `ps` (任务状态), `free` (内存), `top` (CPU), `ping` (网络测试), `wireguard` (VPN状态) 等实用命令。

#### 待开发功能 (Todo)
*   [ ] USB 协议栈 (CherryUSB) 集成
*   [ ] LittleFS 文件系统
*   [ ] OTA 固件升级机制
*   [ ] 更多网络协议 (MQTT, HTTP Client
*   [ ] 低功耗 Tickless 模式优化


### 4. 产品Demo
目标：落地形成产品。

#### 4.1 4G DTU产品Demo
  计划: 基于CH32V317，开发4G DTU产品。
*   [ ] 支持ML307C 4G模块
*   [ ] 支持串口服务器功能
*   [ ] 支持SPI Flash扩展
*   [ ] 支持OTA升级
*   [ ] 支持DTU Web功能

#### 4.2 智能网关交换机
