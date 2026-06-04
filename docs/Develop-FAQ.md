## 调用延迟导致任务栈挂死
根本原因： 系统卡死是因为在 FreeRTOS 运行期间调用了非 OS 安全的延时函数 Delay_Us。

Delay_Us（位于 src/bsp/Debug/debug.c）直接操作 SysTick 硬件进行忙等待，并在结束后关闭了 SysTick。
当程序返回 eth_phy_init 并执行后续的 vTaskDelay(100) 时，任务进入挂起状态等待系统滴答中断（SysTick）唤醒。
但由于 SysTick 已被关闭，中断永远不会产生，导致任务永久挂起（死锁），最终触发看门狗复位或一直卡住。

修复措施：
将 Delay_Us(300) 替换为 vTaskDelay(1)。在任务上下文中，必须使用 OS 提供的延时函数以保持调度器正常工作。


## 双重页面

“双重页面”问题已彻底修复。

根本原因： LwIP HTTPD 的 SSI 处理逻辑在启用 DYNAMIC_FILE_READ 后，一次性读取整个文件（约 2.7KB）会导致内部状态异常（可能是缓冲区处理或 SSI 解析循环），从而导致数据被重复发送。

解决方案： 修改了 src/application/dtu/dtu_web.c 中的 fs_read_custom 函数，强制将单次读取大小限制在 512 字节以内。通过分块读取，确保 LwIP 能够正确处理 SSI 标签替换和文件流状态。

验证结果： 通过 curl 验证，页面内容完整且无重复，日志显示分块读取正常 (512+512+...)。Web 界面加载正常。

请再次刷新浏览器验证。


## DNS不通

UDP PCB 不足：DHCP 和 SNTP 耗尽了默认的 2 个 UDP 连接控制块，导致 DNS 无法发起查询。
LwIP 系统资源不足：除了 UDP PCB，我们还发现系统超时（Timeouts）和内存池（PBufs）也不足，导致了 ERR_MEM (-1) 错误。
最终配置变更 (src/net/lwipopts.h)：

MEMP_NUM_UDP_PCB: 2 -> 6
MEMP_NUM_SYS_TIMEOUT: 12 -> 16
MEMP_NUM_PBUF: 16 -> 24
MEM_SIZE: 8KB -> 10KB

## 以太网问题
禁用硬件校验和卸载 (Hardware Checksum Offload)： 即使硬件支持，但如果在某些特定的包结构下计算出错，或者驱动配置的描述符标志位不匹配，会导致接收端（PC）丢弃这些包，从而引发 TCP 重传。 我在 src/drivers/net/eth_driver.c 中强制定义了 #undef CONFIG_ETH_CHECKSUM_BY_HARDWARE，将校验和计算交给 LwIP 的软件协议栈处理。虽然这会稍微增加 CPU 负载，但能保证数据的正确性。这是解决 "Bad Checksum" 最有效的手段。
修复 PHY 状态轮询中的死锁风险： 发现在 eth_query_phy_status（用于检测网线热插拔）中也使用了不安全的 Delay_Ms。 这会导致每次插拔网线或链路状态变化时，系统滴答时钟被关闭，可能引发调度器暂停，导致 TCP 协议栈超时重传。我已经将其替换为安全的 vTaskDelay。
禁用混杂模式 (Promiscuous Mode)： 之前驱动默认开启了接收所有包 (ETH_ReceiveAll) 和混杂模式。在广播流量较大的网络环境中，这会导致 MCU 处理大量无关数据包，造成缓冲区溢出及丢包。我已经将其关闭，只接收本机MAC和广播广播包。

针对您提供的抓包截图中的 TCP 重传和 Dup ACK 问题，我进行了深入排查，发现了一个严重的驱动层 Race Condition（竞态条件）Bug，并进行了修复。

问题根本原因：

数据覆盖（Critical Race Condition）：在原代码 src/net/ethernetif.c 的 low_level_output 函数中，数据被拷贝到 DMA 缓冲区 (memcpy) 之前，没有检查该缓冲区的描述符是否被 DMA 占用（OWN 位）。
现象：当 LwIP 发送速度较快（如 WebSocket 突发数据）时，驱动还在传输上一个包，应用程序就强行覆盖了缓冲区内容。这会导致发出的包数据损坏（部分是旧包，部分是新包），接收端（PC）校验失败丢弃，从而触发 TCP 重传。
静默丢包：当发送环形缓冲区满时，驱动返回错误，但 LwIP 接口层忽略了该返回值，导致 LwIP 误以为发送成功，释放了内存，TCP 等待 ACK 超时后重传。这也是图中大量 "Spurious Retransmission" 的来源。
发送队列过深：默认的发送缓冲区数量（2个或6个）对于 TCP 窗口来说过小，容易在突发流量时溢出。
已修复内容：

修复 Race Condition：在写入 DMA 缓冲区前，强制检查描述符状态。如果繁忙，立即返回 ERR_MEM 给 LwIP，让协议栈进行退避或重试，而不是破坏正在发送的数据。
增加发送缓冲区：将 src/drivers/Kconfig 中 ETH_TX_BUF_NUM 的默认值从 2 增加到 16。这将大大减少因缓冲区不足导致的性能瓶颈。
错误反传：现在如果驱动发送失败，会正确返回错误码给 LwIP。
操作建议： 固件已重新编译生成：build/OrayOS-Tiny.bin。 请烧录测试。现在的版本应该彻底消除了因驱动逻辑错误导致的 TCP 重传问题。 注意：您的 .config 中可能仍保留旧的 ETH_TX_BUF_NUM=6，建议您在 make menuconfig 中将其修改为 16 以获得最佳性能，或者直接测试当前版本（即使是 6，有了 Race Condition 修复，也不会传错数据了，只是吞吐量可能稍低）。

## 以太网DMA死循环

无限空转：在新的 do-while 循环接收逻辑中，当硬件 DMA 环为空（没有数据）时，eth_rx_pkt_chain_mode 返回长度为 0。
错误分配：low_level_input 在拿到 0 长度后，因为 ETH_PAD_SIZE（以太网需对齐）的存在，仍然申请了一个非 0 大小的 pbuf。
死循环：ethernetif_input 看到 pbuf 不为 NULL，误以为读到了数据，于是继续循环调用 low_level_input。这就导致了死循环，系统任务卡死（Watchdog 可能也会触发）。
修复内容： 在 low_level_input 中增加了严格检查：如果驱动返回的数据长度为 0，直接返回 NULL，强制退出接收循环。

## 以太网性能问题
之前 90Mbps+ 是单连接测试结果，不是 P4
当前最佳 P4 配置：CORE_LOCKING_INPUT=1 + TCP_WND=4*MSS + PBUF_POOL=38 + HEAP=20KB + MEM_SIZE=4096 + TCP_SND_BUF=4*MSS
当前 P4 吞吐稳定在 53-66 Mbps，前 2 秒可达 80-95 Mbps
128KB RAM 的硬限制使得 pbuf pool 无法进一步增大
P4 无法持续 80Mbps 的根本原因：
100Mbps 以太网 + 4 并发 TCP 连接 + 128KB RAM 的组合下，PBUF_POOL 是瓶颈
TCP 慢启动后 4 个连接的窗口同时打开，需要的 pbuf 总量超过了 pool 容量
当 pbuf 耗尽时，TCP 被迫缩小窗口，导致吞吐下降
已尝试的所有优化方向：
CORE_LOCKING_INPUT vs mbox 模式 → CORE_LOCKING_INPUT 明显更好
TCP_WND: 3MSS / 4MSS / 6MSS / 8MSS / 10MSS → 4MSS 对 P4 最优
PBUF_POOL: 24 / 32 / 38 / 39 / 40 / 42 → 38-40 最优（受 RAM 限制）
HEAP: 16K / 20K / 28K / 36K → 20K 是 P4 最优平衡点
TCP_QUEUE_OOSEQ: 0 vs 1 → 必须启用
TCP_SND_BUF: 4MSS vs 8MSS → 4MSS 节省内存
硬件校验和 → 已启用
TX retries: 200 vs 2000 → 无明显差异
批处理 ethernetif_input → 无改善

## LwIP + 以太网驱动内存消耗分解
1. PBUF_POOL（最大头）
每个 pbuf 占用：sizeof(struct pbuf)(~20B) + PBUF_POOL_BUFSIZE + memp 对齐开销 ≈ 1556 bytes/个
Zero-Copy 模式下 DMA ring 占用 ETH_RX_BUF_NUM 个 pbuf（常驻）
TCP 接收窗口需要 ceil(TCP_WND / TCP_MSS) 个 pbuf
10Mbps 单连接，TCP_WND = 2*MSS = 2984 就足够（RTT < 1ms 局域网）
参数	最低值	占用
ETH_RX_BUF_NUM	4（ZC 模式 DMA ring 最小可用）	4 个 pbuf 常驻
TCP_WND 需要	ceil(2984/1492) = 2 个	2 个 pbuf
ARP/DHCP/杂项余量	~2 个	2 个 pbuf
PBUF_POOL_SIZE 最低	8	8 × 1556 = 12.4 KB
2. TX Buffer（静态 BSS）
参数	最低值	占用
ETH_TX_BUF_NUM	2	2 × 1536 = 3.0 KB
3. MEM_SIZE（LwIP 堆）
用于 tcp_write 发送缓冲、PCB 分配等。10Mbps 单连接：
参数	最低值	占用
MEM_SIZE	2048	2.0 KB
4. MEMP pools（各种 PCB/SEG/TIMEOUT 等）
参数	最低值	单个大小	占用
MEMP_NUM_PBUF	8	~16B	0.1 KB
MEMP_NUM_TCP_PCB	4	~160B	0.6 KB
MEMP_NUM_TCP_PCB_LISTEN	2	~40B	0.1 KB
MEMP_NUM_TCP_SEG	4 (=TCP_SND_QUEUELEN)	~20B	0.1 KB
MEMP_NUM_SYS_TIMEOUT	8	~16B	0.1 KB
MEMP_NUM_UDP_PCB	2	~48B	0.1 KB
小计			~1.1 KB
5. TCP_SND_BUF
参数	最低值	说明
TCP_SND_BUF	2MSS = 2984 | 从 MEM_SIZE 分配，已计入 |
### 6. TCPIP 线程栈
| 参数 | 最低值 | 占用 | |------|--------|------| | TCPIP_THREAD_STACKSIZE | 1024 | 1.0 KB |
### 7. FreeRTOS Heap
用于任务创建、信号量、mbox 等运行时分配：
| 参数 | 最低值 | 占用 | |------|--------|------| | FREERTOS_TOTAL_HEAP_SIZE | 12 KB（最低可运行） | 12.0 KB |
### 8. Mbox 大小
| 参数 | 最低值 | |------|--------| | DEFAULT_TCP_RECVMBOX_SIZE | 4 | | DEFAULT_UDP_RECVMBOX_SIZE | 4 | | DEFAULT_ACCEPTMBOX_SIZE | 4 | | TCPIP_MBOX_SIZE | 8 |
---
## 汇总：10Mbps 单连接最低 LwIP + ETH 内存
| 模块 | 占用 | |------|------| | PBUF_POOL (8个) | 12.4 KB | | TX Buffer (2个) | 3.0 KB | | MEM_SIZE | 2.0 KB | | MEMP pools | 1.1 KB | | TCPIP 线程栈 | 1.0 KB | | FreeRTOS Heap | 12.0 KB | | LwIP + ETH 总计 | ~31.5 KB |
对比当前配置：
| | 当前配置 | 10Mbps 最低 | 节省 | |---|---------|------------|------| | PBUF_POOL | 38 × 1556 = 59 KB | 8 × 1556 = 12.4 KB | 46.6 KB | | MEM_SIZE | 4096 | 2048 | 2 KB | | FreeRTOS Heap | 20 KB | 12 KB | 8 KB | | MEMP_NUM_TCP_PCB | 12 | 4 | ~1.3 KB | | MEMP_NUM_PBUF | 24 | 8 | ~0.3 KB | | 总 LwIP+ETH | ~85 KB | ~31.5 KB | ~53.5 KB |
---
## 最低配置参数清单
# .configCONFIG_FREERTOS_TOTAL_HEAP_SIZE=12CONFIG_ETH_ZERO_COPY=yCONFIG_ETH_RX_BUF_NUM=4CONFIG_ETH_TX_BUF_NUM=2CONFIG_LWIP_MEM_SIZE=2048CONFIG_LWIP_MEMP_NUM_PBUF=8CONFIG_LWIP_MEMP_NUM_TCP_PCB=4CONFIG_LWIP_PBUF_POOL_SIZE=8CONFIG_LWIP_TCP_MSS=1492CONFIG_LWIP_TCP_WND=2984
// lwipopts.h#define TCP_SND_BUF          (2 * TCP_MSS)#define TCP_SND_QUEUELEN     4#define MEMP_NUM_TCP_SEG     4#define MEMP_NUM_TCP_PCB_LISTEN 2#define MEMP_NUM_SYS_TIMEOUT 8#define TCPIP_THREAD_STACKSIZE 1024#define TCPIP_MBOX_SIZE      8#define DEFAULT_TCP_RECVMBOX_SIZE 4#define DEFAULT_UDP_RECVMBOX_SIZE 4#define DEFAULT_ACCEPTMBOX_SIZE   4#define TCP_QUEUE_OOSEQ      0   /* 省内存，10Mbps 局域网丢包极少 */

结论：TCP 单连接 10Mbps 最低只需要约 31.5 KB 的 LwIP + 以太网内存，相比当前配置可以节省约

## WebSocket 高频轮询报错（WS: Send header failed: -1）

现象：
- 串口反复出现 `WS: Send header failed: -1`
- Web 页面在高频轮询下偶发响应缺失、连接被重置

初始误判与纠正：
- 第一层问题确实存在连接对象释放不完整（已修），但这不是全部根因
- 后续压测证明仍有异常，因此继续排查到协议处理路径

最终根因（多因素叠加）：
- 握手阶段存在栈溢出风险：`Sec-WebSocket-Key` 与 GUID 拼接方式不安全，可能破坏栈数据
- 发送路径缺少队列流控：仅按一次性写帧，突发请求下触发 lwIP `ERR_MEM(-1)`（本质是发送队列/窗口压力）
- 接收路径未处理“半包+粘包”残片：帧跨 TCP 段时会出现解析错位，导致连接异常关闭

修复内容（文件：`src/application/net/websocket.c`）：
- 握手修复
  - 使用独立 `challenge` 缓冲区并通过 `snprintf` 组装 key+GUID
  - 对 `tcp_write/tcp_output` 返回值做失败处理
- 发送流控修复
  - `ws_send_text` 改为分片发送（chunk）
  - 对 `ERR_MEM` 做有限重试并调用 `tcp_output` 刷新发送队列
  - 增加调试信息：`sndbuf`、`snd_queuelen/TCP_SND_QUEUELEN`
- 接收重组修复
  - `ws_client` 增加 `rx_buf/rx_len/rx_cap`
  - 新增接收缓存追加与完整帧循环解析逻辑
  - 解析后前移剩余残片，等待下个 TCP 段补齐
- 生命周期修复
  - 增加统一关闭函数 `ws_client_close`
  - 在 `!p`、握手失败、close 帧、错误回调路径统一解绑回调并释放资源

验证方式：
- 编译与烧录：`make -j4`、`make flash`
- 压测方式：
  - 对 `get_dev_info/get_fw_info/get_net_info/get_lte_info/get_sys_info` 连续轮询
  - 覆盖中等频率与突发频率两类测试
  - 联合串口观察 `WS:` 日志与连接状态

验证结论：
- 在页面实际轮询模型下，连接稳定，未再复现 `WS: Send header failed: -1`
- 中等压力长时间轮询可稳定收发
- 极端超高突发下仍可能触发对端主动断开（属于限流边界），后续可按需继续加“应用层发送节流/响应队列水位保护”
