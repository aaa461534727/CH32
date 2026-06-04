# OrayOS-Tiny DTU 架构分析

> **Author**: lintel  
> **Date**: 2026-03-19  
> **Revision History**:  
> - 2026-03-19: Initial creation and architecture analysis.  

由于 OrayOS-Tiny 被广泛搭载于工业物联网边端节点，该系统拥有着独立的一套内建的 DTU (Data Transfer Unit) 应用架构。这套架构以低延时、高并发和易集成协议特点为导向，由 `src/application/dtu/` 内的模块执行。

## 1. 核心任务流与串口透传引擎 (Passthrough)

在 `dtu_main.c` 中，定义了整个 DTU 的应用入口与顶层控制：
1. **统一控制任务**：通过 `xTaskCreate` 创建 `serial_server_task` 轮询任务。如果当前启用了透传模式 (`mode == 0`)，则会建立原生的 TCP Server 透传。
2. **超低延时 Socket 调度机制**：
   透传服务使用了 lwIP 的 BSD-like `select` 轮询器：
   * TCP 侦听使用了非阻塞 / 微小超时的方式，通常设定为 `10ms` 的轮询阈值。
   * 同时它不断探测 TCP Socket Client 是否可读。并将抓取到的包无脑地倾囊压入串口宏 `PASS_UART_PUTCHAR` (支持 UART2 甚至动态映射到 UART3 )。
   * **反向调度**：它紧接着查询串行总线的可读寄存器。为了兼顾 RTOS 的实时性，单次允许最高抓取批量字节（如 128 Bytes），之后将这片 Buffer 使用 `send` 函数发送至网络，从而防止长指令阻塞 RTOS Task 调度器。

## 2. 软硬混编的 Modbus RTU Slave 核心

DTU 特性除了纯串口透传之外，还高度兼容了工业 `Modbus RTU` 协议 (`dtu_modbus.c`)，允许上位机通过标准工业协议拉取内部传感器数据。
1. **独立探针拦截**：若处于非透传或是特殊的交互模式，DTU Task 在收到串口字符后并非直接发出，而是先将其喂入给 `dtu_modbus_poll((uint8_t *)buf, len)` 处理函数。
2. **CRC16 双向验印**：拦截函数内部执行严查标准 `crc16` 多项式，剔除物理串扰造成的残帧。
3. **Register Map (数据寄存器模型映射)**：
   目前协议内建支持核心代码：
   * **寄存器 0-1**：对接内置的片内 ADC 支持度（映射为芯片的 Internal Temp 环境温度与 Vref 供电电压状态）。
   * **寄存器 2-6**：对接外置的定位模组（GPS）。经纬度的浮点数均做了 x10000 倍的格式转化，用于在无浮点表示能力的 Modbus Register Array (`uint16_t`) 中传输经纬度与有效卫星数。

## 3. NVRAM 静态配置字典

设备波特率、设备标识符和端口配置使用了全局持久化引擎：
* 字典使用 `nvram_get_int` 控制属性。涵盖如 `ser_baud` (外接波特率)、`gps_enable`、`mb_addr` (本机 Modbus 源地址) 等。
* 对于运行时热改配置后，可直接调用 `nvram_set_int` 将变更写入 Flash。

## 4. 附属特性：NMEA GPS 解析与 Web Terminal 集成

整个平台并不局限于黑盒，OrayOS-Tiny 在 DTU 后台开放了 `ws_broadcast` 内联调用。所有未被特殊协议（如 Modbus）拦截捕获的上下行调试内容以及从 `dtu_gps.c` 中拆出解帧的 NMEA 裸流，都会被即时转播至设备的 HTTP/Websocket Web 端台，极大增强了工程人员在现场部署的调试手感。
