# OrayOS-Tiny USB 架构分析与编译说明

> **Author**: lintel  
> **Date**: 2026-03-19  
> **Revision History**:  
> - 2026-03-19: Initial creation and architecture analysis.  

本文档详细介绍了 OrayOS-Tiny 项目中的 USB 协议栈架构。OrayOS-Tiny 的 USB 模块基于开源的高性能 USB 协议栈 **CherryUSB** 进行移植与适配，专为底层硬件（如 CH32V317）的高效利用进行了定制化修改。

## 文档版本历史

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v1.0 | 2026-03-18 | lintel | 初版开发手册。 |

## 1. 架构总览

在 OrayOS-Tiny 中，USB 驱动栈位于 `src/drivers/usb/` 目录下。该协议栈采用严格的分层架构设计，实现了高内聚与低耦合，支持 USB Host（主机）和 USB Device（设备）双模式。

核心目录层次如下：
* **`core/`**：包含 USB Host 和 USB Device 的核心状态机、枚举过程抽象以及端点（Endpoint）和管道（Pipe）管理机制。
* **`class/`**：极其丰富的标准及厂商 USB 类支持层。
  * Device 端包含：CDC_ACM (串口), HID, MSC (U盘), RNDIS/ECM (网络), MTP, DFU, Audio, Video 等。
  * Host 端包含：Hub, CDC, HID, MSC, 以及常见网卡适配（ASIX, RTL8152）等。
* **`port/ch32/`**：**芯片底层移植层 (Porting Layer)**。针对沁恒微 CH32 系列的寄存器及 IP 特性进行了对接适配。
* **`osal/`**：**OS 抽象层**。在本项目中通过 `FreeRTOS` 的 Task 和 Semaphore 机制对信号量、互斥锁及线程等进行了封装。
* **`usb_config.h` / `Kconfig`**：USB 参数与系统总配置中心。

## 2. 硬件层级描述：双控制器并行 (CH32V317 特性)

基于 `Kconfig` 的描述和设计，系统目标芯片 CH32V317 在内部配置了**两套独立运作的 USB 控制器**，这就允许系统以更高的自由度构建 USB 网络。

1. **USBFS 控制器 (Full Speed)**
   * 硬件引脚：通常为 PA11 (D-) / PA12 (D+)。
   * 支持角色：可被独立配置为 Host Mode (例如挂接低速/全速的鼠标键盘) 或 Device Mode (作为虚拟串口等)。

2. **USBHS 控制器 (High Speed)**
   * 硬件引脚：内部集成 PHY，通常为 PB6 / PB7。
   * 特性优势：不仅支持最高 480Mbps 速率，更为重要是可以完美承载 4G LTE 模组（如 ML307C）及高吞吐量的网卡需求。

在配置层面，两种模式互不干涉，OrayOS-Tiny 允许通过 `USB_CH32_FS` 与 `USB_CH32_HS` 两个宏同时启用它们。

## 3. 核心机制解析

### 3.1 内存与 DMA 对齐特征
在 `usb_config.h` 中可以看到对芯片特性极强的针对性调优。
* **对于 Cache 的处理**：由于 CH32V317 没有数据缓存，因此 `USB_NOCACHE_RAM_SECTION` 被配置为空，无需专门处理 D-Cache 刷新。
* **Data Align**：在未使用高速 DMA/D-Cache 时，`CONFIG_USB_ALIGN_SIZE` 设定为 4 字节即可满足通信边界要求。

### 3.2 中断与 FreeRTOS 融合
在底层的 OS 适配中注入了 `xPortIsInsideInterrupt()` 扩展判别宏，依赖于全局变量 `g_usb_irq_nesting` 记录中断嵌套深度，这允许 CherryUSB 的 OSAL 清楚当前处于线程上下文还是 ISR 上下文，从而决定调用 `xSemaphoreGive` 抑或是 `xSemaphoreGiveFromISR`。

### 3.3 网络类的原生对接 (LWIP Integration)
OrayOS-Tiny 是一个重网络的 IoT RTOS。因此，USB 模块中与网络紧密相关的宏（如 `CONFIG_USBDEV_RNDIS_USING_LWIP`, `CONFIG_USBDEV_CDC_ECM_USING_LWIP`）均被默认强制激活。
* 它们的作用是直接让 RNDIS 和 CDC_ECM 端生成后的虚拟网卡数据流无缝对接到 LWIP 核心协议栈的 `netif` 中，无需再次封包转发。
* 面向网络吞吐的优化方面，主机端的 RNDIS/NCM/ASIX/RTL8152 的最大 RX/TX 帧被放大至 2048 Bytes 级别：
  - `CONFIG_USBHOST_RNDIS_ETH_MAX_RX_SIZE 2048`

## 4. 沁恒 CH32 芯片特有的 Porting 层架构细节

OrayOS-Tiny 在 `src/drivers/usb/port/ch32` 下实现了 CherryUSB 底层操作的深层次定制，尤其是对 CH32V307/317 两大 USB 独立控制器在中断和 DMA 数据流上的巧妙处理。

### 4.1 中断处理与 FreeRTOS 的无缝对接
CH32V 内核独有硬件压栈扩展（HPE）的快速中断特性：
* 底层核心外设中断处理函数（如 `USBHS_IRQHandler` 和 `USBFS_IRQHandler`）使用了 `__attribute__((interrupt("WCH-Interrupt-fast")))` 声明。
* **中断嵌套追踪**：在此类快速中断中执行复杂的 OS API 可能会导致上下文切换异常。因此，在此前后加入了 `g_usb_irq_nesting` 的递增与递减。`xPortIsInsideInterrupt()` 宏通过判断该全局变量进而决定 CherryUSB 内部的 Semaphore / Mutex 的获取与释放操作应该走正常线程模式还是 ISR 模式。

### 4.2 USBHS (High Speed) 的高性能架构
USBHS 控制器采用更加先进的硬件引擎：
* **独立的 收/发 DMA 寄存器**：针对非零端点，直接支持 `UEP1_RX_DMA` 和 `UEP1_TX_DMA`，因此 `usb_dc_usbhs.c` 可以实现全零拷贝（Zero-Copy）架构，直接通过传输应用层传来的 Data Buffer 地址发包。
* **主机模式 (Host) 分层状态机防死锁设计**：
  在 `usb_hc_usbhs.c` 中，为了避免 WCH 快速中断对 FreeRTOS 调度的破坏，主机采用了一种分层 ISR 策略：
  1. **高频通讯事件 (TRANSFER)**：每一次 USB 发送应答后不直接在中断里调用 OS 唤醒信号，而是利用其特有的 `INT_BUSY` (SIE 主动暂存总线响应机制)，只需读取 `INT_ST` (寄存器快照)并修改 `g_xfer_done` 标志后立刻退出。而在主机调度任务一侧，采用 **短自旋 + taskYIELD** 组合方式极速轮询标志字，既保证了 HS 高频率数据包传输不带来可怕的中断切换耗时开销，又保护了数据读取的原子性。
  2. **低频通讯事件 (DETECT)**：设备的热插拔因为不频繁，则直接调用 `usbh_hub_thread_wakeup` 唤醒集线器任务。
  3. **基于 MQ 的异步 URB 处理**：为了在严格互斥下实现 CherryUSB 约定的非阻塞提交，模块建立了一个专有的 `usbhs_async` 线程与相应的 Message Queue，保障高并发下的网络请求不会被丢失。

### 4.3 USBFS (Full Speed) 的驱动补偿
相比高级的 USBHS，全速（USBFS）控制器 IP 略显紧凑（位于 `usb_dc_usbfs.c`）：
* **单向 DMA 与 Bounce Buffer 规避策略**：对于 USBFS 各端点，硬件只有一个公用的 `UEPx_DMA` 寄存器。因此在全速设备的非零端点中定义了一块中间缓冲阵列 `ep_databuf[USB_NUM_BIDIR_ENDPOINTS - 1][128]`。
这使得如果发生 IN / OUT 端点序号混用时也能双向安全缓冲，牺牲了少量的 RAM 以换取设备逻辑架构上的单调和纯粹。

## 5. 编译说明与配置方法

### 5.1 开启 USB 核心引擎
在项目的 `Kconfig` 菜单系统中（通过 `make menuconfig` 进入）：
路径：-> **Enable USB Stack (CherryUSB)** (`DRIVER_USB`)
勾选开启即可将整个 USB 代码数加入 Makefile 构建。

### 5.2 选择物理接口模式
在 `DRIVER_USB` 下级菜单：
* **USBFS Controller**：选择开启，并设定其作为 Host 还是 Device。
* **USBHS Controller**：此项在配置中通常被认定为默认启用（`default y`），主要因为 4G 模组极度依赖高速接口。也需要选取 Host 或 Device。

### 5.3 开启相关的 USB Class
设定为 Device 模式后，可以配置暴露什么端点：
* `USB_DEVICE_CDC_ACM`：作为控制台 / 串口透传。
* `USB_DEVICE_MSC`：提供一个本地存储作为 U 盘挂载到宿主机。
* `USB_DEVICE_RNDIS` / `USB_DEVICE_ECM`：当系统依赖这些协议被外网提供 IP 访问时打开。

设定为 Host 模式后，可以选择主机具备驱动哪些外设的能力：
* Hub 支持：默认建议开启 `USB_HOST_HUB` 级联支持。
* RNDIS/ECM网卡驱动、及 ASIX/Realtek 等专用外购 USB 网卡芯片级驱动支持。
* 串口转换芯片（如 CH34x, FTDI, CP210X 等）这在某些变种 DTU 版本通过 USB 挂接串口扩展芯片时极为重要。

### 5.4 Debugging
若处于前期裸板联调阶段：
* 在配置中开启 `CONFIG_USB_DEBUG_PRINT`。
* `usb_config.h` 中内置了 `usb_raw_printf`，底层将接管重载标准输出到 `uart1_putchar`，避免复杂的串口死锁，并在终端显示色彩以区分事件级别（Error / Warn / Info / Log）。
