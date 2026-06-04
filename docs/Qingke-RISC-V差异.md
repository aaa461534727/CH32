# WCH QingKe V4 RISC-V 与标准 RISC-V 差异对比

本文档主要描述青稞CPU和普通RISC-V的差异。

|    时间    | 作者  | 修改内容 |
| :--------: | ----- | -------- |
| 2026.01.14 | lintel | 初稿     |

青稞 V4（QingKe V4）系列微处理器是基于标准 RISC-V 指令集架构研发的 32 位通用 MCU 微处理器。

为了适应嵌入式应用对实时性、代码密度和引脚资源的特殊需求，WCH 在标准架构之上进行了多项非标准化的增强设计。

WCH 为了兼容 Cortex-M 生态，对RISC-V核作了很多**魔改**，导致在开发的时候遇到很多的奇怪问题，本文档可以直接在开发的时候喂给AI，可以避免AI陷入调试死循环的弯路。

下面简述QingKe V4 与普通 RISC-V 核心的主要区别：

## 一. 中断响应机制的重大改进
这是 QingKe V4 最显著的特性，旨在解决标准 RISC-V 在中断延迟方面的痛点。

### 1.1 硬件自动压栈 (HPE - Hardware Stacking)
* **普通 RISC-V：** 进入中断和退出中断时，通常依赖软件指令进行上下文的保存和恢复，通过通用寄存器进行压栈操作，指令开销较大。
* **QingKe V4：** 引入了**硬件压栈 (HPE)** 机制，无需指令开销即可实现快速中断进出。
    * **单周期自动保存：** 硬件可以在单周期内自动保存 16 个整型 Caller Saved 寄存器至内部堆栈区域（用户不可见）。
    * **深度支持：** 最大支持 3 级硬件压栈深度，若嵌套深度超过此限制，则自动回退到软件压栈或通过配置关闭全局中断。

### 1.2 免表中断 (VTF - Vector Table Free)
* **普通 RISC-V：** 响应中断时通常需要查询中断向量表（Vector Table），跳转到统一入口或通过偏移量跳转，存在查表延迟。
* **QingKe V4：** 提供了 **4 路免表中断通道**。
    * 这 4 个通道可以不经过查表过程，直接跳转到中断服务函数入口地址，极大提高了关键外设（如 USB、以太网等）的响应速度。

### 1.3 可编程快速中断控制器 (PFIC)
* **QingKe V4：** 内置了 PFIC，支持包括异常在内的最多 256 个中断。
    * 支持最大 8 级中断嵌套（V4F 型号）。
    * 支持中断抢占优先级的配置。

## 二. 自定义指令集扩展 (XW 扩展)
* **普通 RISC-V：** 标准的压缩指令集（RVC/C 扩展）虽然能提高代码密度，但对字节（Byte）和半字（Half-word）的操作支持相对有限。
* **QingKe V4：** 在支持标准 RV32IMAC[F] 的基础上，增加了自定义的 **XW 扩展**。
    * **新增指令：** 包括 `c.lbu` (加载字节无符号)、`c.lhu` (加载半字无符号)、`c.sb` (存储字节)、`c.sh` (存储半字) 以及基于栈指针 SP 的相应操作指令。
    * **目的：** 进一步提高代码密度，减少 Flash 占用。
    * **注意：** 使用这些指令需要配合 WCH 提供的 MRS 编译器或工具链。

## 三. 调试接口 (Debug Interface)
* **普通 RISC-V：** 通常定义使用标准的 JTAG (4线) 接口，遵循 RISC-V Debug Specification。
* **QingKe V4：** 采用了**单线/双线调试接口**，区别于标准 JTAG。
    * V4A 采用两线接口，V4B/C/F/J 遵循 V1.1 协议，V4J 同时支持单线和双线。
    * 这种设计大幅减少了调试所需的引脚数量，非常适合引脚资源紧张的 MCU。

## 四. 低功耗模式增强 (WFE 支持)
* **普通 RISC-V：** 标准仅定义了 `WFI` (Wait For Interrupt) 指令，用于让处理器暂停等待中断。
* **QingKe V4：** 除了 `WFI`，还支持 **`WFE` (Wait For Event)** 机制。
    * 系统控制寄存器中包含 `WFITOWFE` 位，可以将标准的 `WFI` 指令当做 `WFE` 执行。
    * **事件唤醒：** 在 WFE 模式下，内部或外部事件、或者未使能但挂起的中断（需配置 `SEVONPEND`）均可唤醒处理器，唤醒后可继续执行程序流而无需进入中断服务程序。

## 五. 总结对比表

| 特性 | 普通 RISC-V (Standard) | WCH QingKe V4 (QingKe V4) | 优势 |
| :--- | :--- | :--- | :--- |
| **中断上下文保存** | 软件指令压栈 (慢) | **硬件自动压栈 (HPE)** (快，单周期) | 极低的中断延迟 |
| **中断向量查找** | 查表跳转 | 支持 **4 路免表直达 (VTF)** | 关键外设响应更快 |
| **压缩指令集** | 仅标准 "C" 扩展 | "C" 扩展 + **自定义 "XW" 扩展** | 更高的代码密度 |
| **调试接口** | JTAG (4线) | **单线/双线接口** | 节省 GPIO 引脚资源 |
| **睡眠唤醒** | WFI (等待中断) | WFI + **WFE (等待事件)** | 更灵活的电源管理策略 |


## 六. 实战WCH移植FreeRTOS

## 6.1 中断控制与定时器 (Timer/SysTick)

* 标准 RISC-V:
  主要依赖 CLINT (Core Local Interruptor) 或标准的 mtime/mtimecmp 寄存器来产生 Tick。

  vPortSetupTimerInterrupt 通过计算 ullNextTime 并写入 mtimecmp 来设置下一个中断。

  中断启用操作使用标准的 csr 指令操作 mie 寄存器。

* WCH 定制版:
  针对 WCH 用于沁恒微电子 (WCH) RISC-V 核（如 QingKe V3/V4）的 PFIC (Programmable Fast Interrupt Controller) 进行了优化。

  代码风格非常像 Cortex-M：使用了 NVIC_EnableIRQ、NVIC_SetPriority 等 API（WCH 的库对 PFIC 做了类似 NVIC 的封装）。
  vPortSetupTimerInterrupt 直接操作 WCH 特有的 SysTick 寄存器 (SysTick->CTLR, CMP, CNT)，这些寄存器并非标准 RISC-V 定义，而是 WCH 为了兼容 Cortex-M 生态添加的。


## 6.2 中断处理机制 (Interrupt Handling)

* 标准 RISC-V:
使用统一的汇编入口 freertos_risc_v_trap_handler (在 portASM.S 中)。
通过读取 mcause 寄存器区分是异常 (Exception) 还是中断 (Interrupt)。
完全由软件负责保存和恢复上下文 (portcontextSAVE_CONTEXT_INTERNAL / portcontextRESTORE_CONTEXT)。

* WCH 定制版:
利用了 WCH 芯片的 硬件压栈 (Hardware Stacking) 特性（即 "WCH-Interrupt-fast" 属性）。
SysTick_Handler 是一个 C 函数，并没有写如果在汇编里的 Trap Handler。它利用 attribute((interrupt("WCH-Interrupt-fast"))) 让编译器生成利用硬件特性的代码，大大简化了中断入口开销。
任务切换 (vTaskSwitchContext) 通过触发软中断 Software_IRQn (SW_Handler) 实现，这与 Cortex-M 的 PendSV 机制非常相似。

## 6.3 上下文切换与栈初始化

* 标准 RISC-V:
pxPortInitialiseStack 初始化时仅设置 mstatus 的通用位。
上下文切换涉及通用的整数寄存器保存。

* WCH 定制版:
pxPortInitialiseStack 会设置 mstatus 中特定的位 (如 0x7880，包含 FS 位用于浮点支持，如果存在)，并针对 WCH 的硬件压栈机制调整栈结构。
portASM.S 中的 SW_Handler 负责任务切换，代码比标准版更精简，因为它假设硬件已经处理了一部分工作（或者配合 PFIC 的特性）。
总结: RISC-V-WCH 是沁恒为了发挥其自研 RISC-V 内核（青稞系列）的 硬件压栈 和 PFIC 特性而深度定制的 Port 文件。相比标准版，它的中断响应更快，且代码结构更接近 ARM Cortex-M 的 FreeRTOS 移植（使用 NVIC/SysTick/PendSV 概念），而标准版则是面向通用的、仅包含基础 CLINT/PLIC 的 RISC-V 核心。
