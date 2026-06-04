# OrayOS-Tiny开发手册

本文档基于当前仓库代码重写，面向新成员与维护者，目标是让你能快速完成：

- 理解工程结构与启动流程
- 配置并构建主固件与 Bootloader
- 完成烧录、调试、IAP 升级与常见问题排查

## 文档版本历史

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v2.0 | 2026-03-09 | lintel | 基于当前仓库代码重写整份开发手册，重构目录、构建、Bootloader/IAP、网络与排障章节。 |
| v1.2 | 2026-03-18 | lintel | 合并根目录 README 的开发入门内容。 |
| v1.1 | 2026-03-18 | lintel | 增加 Bootloader 构建/烧录及 IAP 更新流程。 |
| v1.0 | 2026-03-18 | lintel | 初版开发手册。 |


---

## 1. 项目概览

`OrayOS-Tiny` 是一个面向 CH32V 系列 MCU 的嵌入式系统工程，核心由以下部分组成：

- RTOS：`FreeRTOS`
- 网络栈：`lwIP`（含路由、NAT、Web 服务等扩展）
- 驱动层：串口、网卡、USB、Flash、GPIO、RTC 等
- 应用层：WebSocket 配置、DHCP Server、DNS Proxy、MQTT、Modem 管理、WAN 策略管理等
- 运维接口：`Tiny-Shell`
- 引导程序：独立 `Bootloader`（支持 UART/USB IAP）

---

## 2. 目录结构与职责

### 2.1 根目录关键路径

- `Kconfig`：全局配置入口
- `Makefile`：主构建入口（编译、烧录、调试、工具链、Bootloader）
- `defconfig/`：板级默认配置文件（`*_config`）
- `scripts/`：Kconfig 与构建辅助脚本
- `tools/`：`wlink`、`minichlink`、`makefsdata` 等工具
- `docs/`：项目文档

### 2.2 `src/` 主要子目录

- `src/bsp/`：启动文件、链接脚本、芯片底层支持
- `src/core/`：系统核心公共代码
- `src/drivers/`：驱动总目录（含 `usb/`、`net/`、`serial/` 等）
- `src/FreeRTOS/`：FreeRTOS 内核
- `src/net/`：lwIP 与网络扩展（路由、NAT、网卡适配）
- `src/main/`：系统启动编排（驱动/服务/网络/应用）
- `src/application/`：应用任务集合（Web、DHCPS、DNSProxy、MQTT、MCM、策略管理等）
- `src/shell/`：Tiny-Shell 核心与命令实现
- `bootloader/`：独立 Bootloader 工程（单独构建与烧录）

---

## 3. 启动流程（系统视角）

系统启动主链路如下：

1. 复位进入启动汇编（`src/bsp/Startup/*.S`）
2. 跳转 `main()`（`src/main/main.c`）
3. `drivers_init()`：初始化底层驱动
4. `services_init()`：初始化 console/shell、NVRAM 等服务
5. `network_init()`（若启用 `CONFIG_LWIP_CORE`）：创建网络初始化任务
6. `vTaskStartScheduler()`：启动 FreeRTOS 调度

网络初始化任务（`src/main/network.c`）会继续完成：

- `tcpip_init()` 初始化 lwIP
- 网卡添加与默认接口选择
- DHCP/静态 IP、DNS、主机名配置
- 调用 `application_init()` 启动应用层任务

应用统一入口为 `src/main/application.c`，按 Kconfig 开关启动 HTTPD/WebSocket、DHCP Server、DNSProxy、MQTT、MCM、WAN 策略等模块。

---

## 4. Kconfig 配置体系

### 4.1 入口与生成物

- 入口：`Kconfig`
- 生成配置：`.config`
- 自动头文件：`src/include/generated/autoconf.h`
- 自动配置文件：`tmp/include/config/auto.conf`

### 4.2 常用配置命令

```bash
make menuconfig
make oldconfig
make defconfig
make savedefconfig
make syncconfig
```

### 4.3 板级默认配置（当前仓库实际做法）

当前仓库使用 `defconfig/*_config` 文件，不是标准 `make <board>_defconfig` 流程。推荐这样加载：

```bash
cp defconfig/CH32V317W-EVB-R0_config .config
make oldconfig
```

现有示例文件：

- `defconfig/CH32V317W-EVB-R0_config`
- `defconfig/YD-CH32V307VCT6_config`
- `defconfig/YD-CH32V307VCT6-DTU_config`

### 4.4 关键配置项（建议优先掌握）

#### 系统与构建

- `CONFIG_PROJECT_NAME`：决定输出文件名
- `CONFIG_RELEASE_VERSION`：版本字符串
- `CONFIG_TOOLCHAIN_ROOT` / `CONFIG_TOOLCHAIN_PREFIX`：交叉工具链路径与前缀
- `CONFIG_ENABLE_LTO`：是否启用 LTO

#### 网络基础

- `CONFIG_LWIP_CORE`：lwIP 总开关
- `CONFIG_LWIP_DHCP` / `CONFIG_LWIP_DNS`：DHCP Client / DNS
- `CONFIG_LWIP_IP_FORWARD`：IP 转发
- `CONFIG_LWIP_IP_ROUTE` / `CONFIG_LWIP_IP6_ROUTE`：静态路由
- `CONFIG_LWIP_NAT`：NAT 功能

NAT 容量与超时位于 `src/net/lwipopts.h`，例如：

- `LWIP_NAT_TCP_MAX` / `LWIP_NAT_UDP_MAX` / `LWIP_NAT_ICMP4_MAX`
- `LWIP_NAT_TCP_TICKS` / `LWIP_NAT_UDP_TICKS` / `LWIP_NAT_ICMP_TICKS`

#### 应用层

- `CONFIG_APP_HTTPD_WEBSOCKET`：WebSocket 配置接口
- `CONFIG_APP_DHCP_SERVER`：DHCP Server
- `CONFIG_APP_DNSPROXY`：DNS 转发代理
- `CONFIG_APP_MCM`：Modem 管理
- `CONFIG_APP_NET_POLICY`：有线/LTE 优选策略
- `CONFIG_APP_MQTT` / `CONFIG_APP_MQTT_TLS`：MQTT 及 TLS

#### Bootloader

- `CONFIG_BOOTLOADER_USB_ENABLE`：USB IAP 开关
- `CONFIG_BOOTLOADER_KEY_ENABLE`：按键进入 IAP
- `CONFIG_BOOTLOADER_LED_ENABLE`：状态灯

---

## 5. 构建与产物

### 5.1 环境准备（Debian/Ubuntu 示例）

```bash
sudo apt update
sudo apt install build-essential git python3 python3-pip \
                 libusb-1.0-0-dev libudev-dev pkg-config \
                 libncurses-dev flex bison
```

Kconfig 依赖：

```bash
pip3 install kconfiglib
```

若需本地编译 `wlink`：

```bash
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
source "$HOME/.cargo/env"
```

### 5.2 工具链与辅助工具

```bash
make toolchain
make tools
```

按需构建：

```bash
make tools-minichlink
make tools-wlink
make tools-makefsdata
```

可选安装到系统路径：

```bash
make tools-install
```

### 5.3 配置与编译主固件

```bash
# 1) 载入板级配置（示例）
cp defconfig/CH32V317W-EVB-R0_config .config
make oldconfig

# 2) 如需交互调整
make menuconfig

# 3) 编译
make -j"$(nproc)"
```

清理：

```bash
make clean
make distclean
```

### 5.4 主固件产物

默认在 `build/` 目录生成（文件名前缀取决于 `CONFIG_PROJECT_NAME`）：

- `<PROJECT>.elf`
- `<PROJECT>.hex`
- `<PROJECT>.bin`
- `<PROJECT>.map`

---

## 6. 烧录与调试

### 6.1 应用固件烧录

```bash
make flash
```

OpenOCD 方式：

```bash
make openocd_flash
```

### 6.2 常用调试命令

```bash
make reset
make halt
make erase
make regs_dump
make flash_info
make gdb
```

---

## 7. Bootloader 开发与 IAP

### 7.1 Bootloader 关键事实

- 代码目录：`bootloader/`
- 独立子工程：由 `bootloader/Makefile` 单独构建
- 体积限制：`bootloader.bin` 不得超过 `4KB`（Makefile 内置检查）
- 默认地址关系：`BOOTLOADER_SIZE = 4KB`，`APP_BASE = 0x08001000`

### 7.2 构建与烧录 Bootloader

在仓库根目录：

```bash
make bootloader
make flash_bootloader
```

主要产物：

- `build/bootloader/bootloader.elf`
- `build/bootloader/bootloader.bin`

### 7.3 Bootloader 菜单模式

串口菜单（`bootloader/main.c`）包含：

- `1. Boot OrayOS (default)`
- `2. UART IAP Mode`
- `3. USB IAP Mode`（取决于 USB 开关）
- `4. Erase User Flash`
- `5. Update Bootloader (UART)`

### 7.4 IAP 升级流程

#### UART IAP（应用升级）

1. 串口进入 `UART IAP Mode`
2. 使用 UART IAP 工具发送应用固件
3. 发送结束命令，设备跳转 APP

核心实现：`bootloader/uart_iap.c`、`bootloader/iap.c`

#### USB IAP（应用升级）

1. 菜单进入 `USB IAP Mode`
2. 在主机执行：

```bash
python3 bootloader/usb_iap_flash.py <firmware.bin>
```

或：

```bash
python3 bootloader/usb_hid_flash.py <firmware.bin>
```

Linux 权限准备：

```bash
sudo cp bootloader/99-ch32-bootloader.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
```

#### Bootloader 下更新 Bootloader

选择 `5. Update Bootloader (UART)`，通过 UART IAP 下载 Bootloader 镜像。  
`iap.c` 会根据写入地址触发复位/跳转路径。

---

## 8. 网络与应用模块说明

### 8.1 网络栈与路由/NAT

- 代码主目录：`src/net/`
- NAT 核心：`src/net/nat/`
- 路由扩展：`src/net/route/src/`
- 全局网络选项：`src/net/lwipopts.h`

可观测命令（启用对应配置后）：

- `ifconfig`、`ping`、`netstat`
- `route`、`route6`
- `nat show`、`nat table`
- `dns`、`nslookup`
- `dhcp`、`dhcps`

### 8.2 应用层任务

应用入口：`src/main/application.c`

典型模块位置：

- WebSocket：`src/application/net/websocket.c`
- DHCP Server：`src/application/net/dhcp_server.c`
- DNS Proxy：`src/application/net/dnsproxy.c`
- WAN 策略：`src/application/net/net_policy_manager.c`
- DTU Web 前端：`src/application/dtu/web/`

---

## 9. Tiny-Shell 使用建议

串口接入（115200）：

```bash
picocom -b 115200 /dev/ttyUSB0
# 或
screen /dev/ttyUSB0 115200
```

建议最小自检命令：

```bash
help
uname
free
ifconfig
ping 223.5.5.5 3
```

完整命令说明请参考：`docs/Tiny-Shell命令手册.md`

---

## 10. 常见问题排查

### 10.1 `make flash` 失败

- 检查 `tools/wlink/target/release/wlink` 是否已构建
- 检查 USB 权限与连接状态
- 必要时先执行 `make tools-wlink`

### 10.2 某 Shell 命令不存在

- 命令受 Kconfig 控制，先确认功能开关
- 修改后需重新编译烧录

### 10.3 NAT 不生效

优先检查：

1. `CONFIG_LWIP_NAT`、`CONFIG_LWIP_IP_FORWARD` 是否启用
2. `nat show` 是否存在正确规则
3. `nat table` 是否出现会话
4. ECM 场景下 `modem_work_mode` 是否允许 NAT

### 10.4 Web 页面修改后设备不更新

- Web 资源会打包到固件（`makefsdata` 流程）
- 需重新编译并烧录固件

---

## 11. 开发规范与建议

### 11.1 代码风格

- 遵循 Linux 内核风格
- 使用 TAB（8 宽）缩进
- 命名采用 `snake_case`
- 禁止新增驼峰与匈牙利命名法

### 11.2 提交前检查清单

- 通过编译：`make -j"$(nproc)"`
- 关键命令可用（网络、shell、应用相关）
- 回归关键路径（如 NAT、DHCP、Web 配置）

---

