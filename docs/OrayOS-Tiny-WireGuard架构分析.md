# OrayOS-Tiny WireGuard 架构分析

> **Author**: lintel  
> **Date**: 2026-03-19  
> **Revision History**:  
> - 2026-03-19: Initial creation and architecture analysis.  

OrayOS-Tiny 中的 WireGuard 模块集成了高性能的跨平台 WireGuard C 核心态实现，并针对极其紧凑的 RTOS 和 lwIP 网络栈环境进行了深度的移植架构适配。这部分核心逻辑主要位于 `src/application/wireguard/wireguardif.c` 接口层中。

## 1. 架构定位与网络栈对接 (lwIP Netif)

WireGuard 在 OrayOS-Tiny 中通常以一个虚拟的网络接口（Virtual Netif）存在。当系统配置加载它时，会注册一个 `wg0` 等类型的 lwIP `netif_add` 设备。
* `wireguardif.c` 是 `WireGuard Core` 与 `lwIP` 之间的关键桥梁。
* 它利用 lwIP 的原生内存管理机制与 Buffer 处理 (`pbuf_alloc`, `pbuf_copy_partial`, `pbuf_free`) 避免多余的内存拷贝和碎片化。

## 2. 数据发送流 (Egress / Tx)

当网络栈判定下一个网关路由需要走入 WireGuard 隧道时，会调用底层的输出接口 `wireguardif_output`:

1. **路由与 Endpoint 查找**：`peer_lookup_by_allowed_ip` 利用 Cryptokey Routing 机制，通过内网目的 IP 对比各 Peer 的 `AllowedIPs` 范围，找到匹配的加密通道终端点。
2. **Buffer 申请机制**：系统通过 `pbuf_alloc(PBUF_TRANSPORT, header_len + padded_len + WIREGUARD_AUTHTAG_LEN, PBUF_RAM)` 申请一片连续内存，预留了 LwIP 所需的前置 IP 头、16 字节 WG Header，并补齐了包长（向 16 字节对齐）。
3. **零拷贝在位加密**：提取 LwIP 传递的 `pbuf` payload，再利用密钥计算认证标签后直接 In-Place 加密负载区域 (`wireguard_encrypt_packet`)。
4. **底层 UDP 发发**：加密并装配好包头后，使用底层的 `udp_sendto` 将包裹后的暗文直接送到对方互联网可见的真实 `ip:port` 节点上。

## 3. 数据接收流 (Ingress / Rx)

当底层的外网 UDP 端口监听到入站流量后，会触发 `wireguardif_network_rx` 中断 / 回调流程：

1. **包头解析与握手拦截**：通过判断 WG message_type 头部分发，若是 `MESSAGE_HANDSHAKE_INITIATION`、`RESPONSE` 以及 `COOKIE_REPLY`，则送往内部密钥状态机重新拉取或者派生会话。
2. **解密验证与防重放 (Replay Check)**：如果是 `MESSAGE_TRANSPORT_DATA` 对象，通过包中的 `receiver` 标签定位到密钥对。并对比 nonce 后调用解密函数获取内网明文 IP 包。
3. **IP 源地址溯源防护 (Cryptokey Routing Strict Check)**：解密后不可以直接将裸包丢入主机协议栈。系统会解析明文的首部 IP 报文，核对其 `source IP` 是否合法地存在于对应 Peer 的 `AllowedIPs` (安全隔离池) 内。
4. **注入主机协议栈**：所有验证通过后，将 PBUF 转交至 `ip_input(pbuf, device->netif)`。此时底层的 lwIP 就等同于从一个以太网卡收到了一份物理隔离的内网数据请求。

## 4. 动态握手状态机管理
为了减轻 RTOS 运行负荷：
* 定时心跳、握手退避 (Rekey/Keep-alive Timeout) 等策略由软件时钟（`wireguard_sys_now()` 和过期阈值常量）完成。
* 在握手阶段应对 DDOS 攻击时，引入了 Mac1/Mac2 与 Cookie 机制，当系统检测到处于负载重压下 (`wireguard_is_under_load`)，对源 IP 施加强计算与二次握手拦截。
