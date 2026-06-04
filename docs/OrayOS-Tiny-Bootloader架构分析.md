# OrayOS-Tiny Bootloader & 固件升级架构分析

> **Author**: lintel  
> **Date**: 2026-03-19  
> **Revision History**:  
> - 2026-03-19: Initial creation and architecture analysis.  

OrayOS-Tiny 针对 IoT 边缘计算和网关设备的特性，原生支持完整的 IAP (In-Application Programming) Bootloader 及固件区段划分。

## 1. 固件内存映射 (Memory Layout)
由于加入了 Bootloader，APP 的起止地址发生了偏移：
* **Bootloader 区域**：占用 Flash 开头的 `4KB`，即 `0x08000000` 到 `0x08000FFF`。这部分通常使用高度精简的引导跳板，仅执行固件校验及分支跳转。
* **APP 应用程序区域**：由 `src/bsp/Ld/ch32-arch-v4f.lds` 链接脚本进行强制定向。固件编译时的基址被修改至 `0x08001000` (Length: `480K - 4K = 476K`)。这也是为什么如果绕过 Bootloader 直接使用 ISP 烧录 Application.bin 到 `0x08000000` 会导致 Boot Failure（启动失败）的根本原因。

## 2. 安全启动与跳转加载逻辑
在设备的每次上电复位或看门狗溢出保护时：
1. PC 指针从 `0x08000000` 启动引导扇区。
2. 校验 `0x08001000` 处的 Vector Table (中断向量表) 标志是否为一个合法的 RISC-V `JUMP` 或合法的应用程序幻数。
3. 若合法，Bootloader 将重新配置 `VTF` (向量表基址寄存器)，并直接跳转进 App 程序的 `SystemInit()` 或者 `Reset_Handler`。
4. 在跳转前，Bootloader 会严密清理所有的嵌套中断标志及残留的中断屏蔽掩码（如 `mstatus.MIE` 等），以防干扰用户的 FreeRTOS RTOS 调度器。
