# OrayOS-Tiny RTOS 调度与异常架构分析

> **Author**: lintel  
> **Date**: 2026-03-19  
> **Revision History**:  
> - 2026-03-19: Initial creation and architecture analysis.  

OrayOS-Tiny 系统在处理核心 OS 层面，高度适配了基于 RISC-V 架构（尤其是带有青稞内核拓展的 CH32V 系列芯片）的 FreeRTOS 移植。

## 1. 快速中断与栈策略 (WCH-Interrupt-fast)
沁恒（WCH）芯片拥有独特的 HPE（Hardware Prologue/Epilogue，硬件压栈 / 出栈）特性。
* 系统大量摒弃了一般 RISC-V 中断中的冗长汇编上下文保护机制，而是使用 GCC 扩展 `__attribute__((interrupt("WCH-Interrupt-fast")))` 修饰所有的外设 ISR。
* 为了弥补 HPE 硬件中断不切栈至 FreeRTOS 任务栈的 OS 盲区，整个系统极度谨慎地在所有底层高速中断（例如 `USBHS_IRQHandler` 和网卡以太网中断）内通过维护独立的追踪变量（如 `g_usb_irq_nesting`）告知外部的 `Semaphore / Mutex` 操作宏选择 `FromISR` 安全分支，以避免因调度器嵌套从而污染用户任务栈。

## 2. Core 异常分析溯源支持探针
在 `src/core/ch32v30x_it.c` 中，定义了非常强悍且利于排障的系统级 Fault Handler 钩子函数。
* **HardFault_Handler (硬件错误)**：通过直读机器模式核心态 CSR 寄存器 (`mepc`, `mcause`, `mtval`) 提取案发第一现场地址。
* 结合 RTOS 原生的 `xTaskGetCurrentTaskHandle` 获取发生奔溃的线程名字，甚至贴心地使用 `riscv-none-embed-addr2line` 格式将发生越界的机器地址连同可执行调试指令直接打印至串口，帮助开发者极大节省在 GDB 和反汇编间的排错时间。
* **Stack Overflow 拦截**：复写了 FreeRTOS 专用的 `vApplicationStackOverflowHook`，不仅预警越界的任务名，更直接打印了系统全局 Free Heap 剩余内存进行系统性探伤。
