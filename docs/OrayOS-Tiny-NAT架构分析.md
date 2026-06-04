# OrayOS-Tiny NAT架构分析

> **Author**: lintel  
> **Date**: 2026-03-19  
> **Revision History**:  
> - 2026-03-19: Initial creation and architecture analysis.  

本文档主要分析 OrayOS-Tiny 项目中基于 lwIP 的 SNAT（Source Network Address Translation）模块架构及其核心实现机制。

## 文档版本历史

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v1.0 | 2026-03-18 | lintel | 初版开发手册。 |

## 1. 模块边界与功能概述

OrayOS-Tiny 的 NAT 模块作为一个附加模块（Add-on）集成在 lwIP 协议栈中，主要提供 **SNAT（源地址转换）** 支持。

目前支持的子协议栈包括：
* IPv4
* TCP
* UDP
* ICMPv4

核心代码路径位于 `src/net/nat/` 及其 include 目录下。

## 2. 核心架构与 Hook 机制

由于标准的 lwIP 缺乏专用的 Prerouting（预路由）Hook 点，OrayOS-Tiny 修改并拦截了原生的 IP 包输入流程。

### 2.1 拦截与预处理 (`ip4_input_nat.c`)
NAT 模块提供了 `ip4_input_nat` 函数来替代或者在 `ip4_input` 之前接管数据包处理：
1. **基础完整性校验**：复制了 lwIP 中原本针对 IP 头长度、IP 版本及 Checksum 的校验。
2. **碎片重组 (Reassembly)**：对于 SNAT，只有获取到完整的传输层报头（如 TCP/UDP 端口）才能进行端口转换（NAPT）。因此模块会在此阶段强制对分片包进行 IP 重组（调用 `ip4_reass`），然后再执行 NAT。
3. **路由决策模拟**：内部调用 `ip4_forward` 逻辑，在改变包内容前，判断该包原本会路由到哪个出接口（`forwardif`）。
4. **触发 Hook**：收集到输入接口（`inp`）和预期转发接口（`forwardif`）后，调用 `ip4_prerouting_hook` 进入核心 NAT 处理流程。

### 2.2 连接追踪 (Connection Tracking)
连接追踪（Conntrack）是 NAT 模块的核心。模块使用 `struct nat_pcb` 结构体来记录一条映射关系：
```c
struct nat_pcb {
    struct nat_pcb *next;
    ip_addr_t nat_local_ip;    // 经 NAT 转换后的外网 IP
    u8_t ext_netif_idx;        // 外部出接口索引
    u8_t int_netif_idx;        // 内部入接口索引
    u8_t timeout;              // 存活超时时间
    union {
        struct nat_tcp_pcb nat_tcp;
        struct nat_udp_pcb nat_udp;
        struct nat_icmp_pcb icmp;
        struct nat_ip_pcb  ip;
    };
};
```
在实现细节上有一个精妙设计：**TCP 和 UDP 的 NAT PCB 内存布局头部与 lwIP 核心的 `tcp_pcb` 和 `udp_pcb` 保持一致**。这样设计的好处是可以复用 lwIP 内核自身的端口管理逻辑，避免 lwIP 本地连接与 NAT 转发连接在分配端口时发生冲突。

### 2.3 协议处理抽象
对于每种受支持的协议，都会提供四个核心操作接口：
1. 为数据包查找/生成 SNAT 规则（连接记录）。
2. 基于 SNAT 规则修改数据包内容（如修改 IP 地址和端口，增量更新 Checksum）。
3. 如果数据包是内部嵌入的 ICMP 错误回显包，提取内部 Header。
4. 基于 SNAT 规则修改 ICMP 内嵌的 Header 并更新校验和。

## 3. 规则配置与线程安全

NAT 规则结构为 `struct nat_rule`，支持三种转换策略模式配置：
1. **固定源接口**：指定 `inp`，来自此接口的所有转发包强制转为出接口 IP。
2. **固定出接口**：指定 `outp`，通过此接口发出的所有转发包强制转为出接口 IP。
3. **精确接口对**：同时指定 `inp` 和 `outp`，仅当匹配这一输入输出路径时才进行转换。

### 线程安全 API (`ip_nat_api.c`)
为了保证与 lwIP 内核的交互安全（特别是在多线程 RTOS 例如 OrayOS-Tiny 环境下），NAT 规则的管理封装在 `ip_nat_api.h` 中。
所有的管控动作：
* `ip_nat_add`
* `ip_nat_remove`
* `ip_nat_clear`
* `ip_nat_get` / `ip_nat_get_conn`

均通过构建 `struct ipnatapi_msg` 消息上下文，并调用 `tcpip_api_call` 将操作丢入 lwIP 的核心 `tcpip_thread` 线程去同步执行。这样彻底避免了由于并发读写 NAT 规则链表带来的竞争崩溃。

## 4. 编译配置参数 (Compilation Configuration)

OrayOS-Tiny 的 NAT 模块高度可定制，其编译期宏定义分布在 `src/net/lwipopts.h` 和 `src/net/nat/include/nat/natopts.h` 中，并受控于 `Kconfig` 构建系统。

### 4.1 全局开关与协议支持
* **`CONFIG_LWIP_NAT`**：在 `Kconfig` 中定义（Menuconfig -> LwIP Routing and NAT Options），开启后对应为 `LWIP_NAT = 1`。
* **`LWIP_NAT_ICMP`** / **`LWIP_NAT_ICMP_IP`**：默认开启，支持对 ICMP 报文及其内嵌的 IP 错误包进行重新校验和转换。

### 4.2 连接表容量限制 (Connection Limits)
用于控制 NAT 转发表（PCB）最大数量，主要考虑到不同 MCU 的内存（RAM）承受能力：
* **`LWIP_NAT_TCP_MAX`**：TCP 映射表最大条目，代码覆盖配置为 256（覆盖了原生的 1024）。
* **`LWIP_NAT_UDP_MAX`**：UDP 映射表最大条目，覆盖配置为 256。
* **`LWIP_NAT_ICMP4_MAX`**：ICMP 映射表最大条目，配置为 16。

### 4.3 存活超时 (Timeout & Ticks)
NAT 机制内部有一个依据 `LWIP_NAT_TICK_PERIOD_MS`（默认 15000 毫秒即 15 秒）频率跳动的 Tick 定时器管理超时。
* **TCP 超时** (`LWIP_NAT_TCP_TICKS`)：默认限制为大约 5 分钟闲置超时。
* **UDP 超时** (`LWIP_NAT_UDP_TICKS`)：默认限制为 30 秒即可释放资源。
* **ICMP 超时** (`LWIP_NAT_ICMP_TICKS`)：默认限制为 15 秒。

### 4.4 转换端口段分布
TCP 和 UDP 的转换后源端口范围通过以下宏定义：
* **本地分配范围**：起始 `0x8000` (32768) 至结束 `0xbfff` (49151)。

### 4.5 连接淘汰覆盖 (Aging & Eviction)
当连接数达到 MAX 限额时的防打压机制：
* **`LWIP_NAT_USE_OLDEST`**：启用最老淘汰制（置 1 开启）。
* **淘汰安全阈值** (`LWIP_NAT_*_USE_OLDEST_LIMIT`)：如 TCP 和 UDP 限制为 3 （仅当该条目经历超过 3 个 Tick 没被接触时才允许被新的包顶替丢弃，防止高并发下正常的通信被误杀）。

## 5. 总结与改进空间

OrayOS-Tiny 基于此实现，以极低的代码量为网关设备（如蒲公英路由器/DTU）提供了稳定的 IPv4 共享上网功能。未来潜在的优化方向（借鉴其 README 中的建议）：
1. 可以进一步向 lwIP 的核心流程深度侵入，提供更原生的 prerouting hook 从而消减在 `ip4_input_nat.c` 中的冗余度。
2. UDP/TCP 端口复用结构的进一步清晰化。
