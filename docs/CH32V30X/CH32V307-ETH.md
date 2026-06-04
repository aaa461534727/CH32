# CH32V307 以太网 (ETH) 编程手册

**版本**: V1.0
**适用芯片**: CH32V307 (及 CH32F207)
**参考文档**: CH32F/V20x_V30x_V31x 系列应用手册 (第27章)

---

## 1. 简介
CH32V307 内部集成了符合 IEEE 802.3 标准的以太网 MAC (媒体访问控制) 控制器。它支持通过外部 PHY 或内部 PHY 进行网络通信，速率涵盖 10/100/1000 Mbps (千兆需 RGMII 接口)。

### 1.1 主要特性
* **三种接口支持**: MII, RMII, RGMII。
* **内建 PHY**: CH32V307 内置 10Mbps PHY (使用 PLL3 60MHz 时钟)。
* **DMA 控制器**: 专用的以太网 DMA，支持分散/聚集 (Scatter-Gather) 操作，减轻 CPU 负荷。
* **PTP 支持**: 硬件支持 IEEE 1588 精确时间协议。
* **硬件校验和**: 支持 IPv4, ICMP, TCP, UDP 校验和的硬件生成与校验。
* **过滤功能**: 支持完善的目标地址过滤 (单播/多播/Hash 表) 和 VLAN 过滤。

---

## 2. 接口与时钟配置

### 2.1 物理层接口 (PHY Interface)
CH32V307 支持三种 PHY 接口模式，通过 `AFIO` 寄存器进行配置。

| 接口模式 | 描述 | 时钟要求 | 适用速率 |
| :--- | :--- | :--- | :--- |
| **MII** | 媒体独立接口 (Media Independent Interface) | TX_CLK/RX_CLK (2.5/25MHz) 由 PHY 提供 | 10/100 Mbps |
| **RMII** | 简化 MII 接口 (Reduced MII) | REF_CLK (50MHz) 需外部输入或内部输出 | 10/100 Mbps |
| **RGMII** | 简化千兆 MII 接口 (Reduced Gigabit MII) | RX_CLK (125MHz) 由 PHY 提供; TX_CLK 由 MAC 提供 | 10/100/1000 Mbps |

### 2.2 时钟源配置 (Clock Configuration)
* **AHB 总线时钟**: 以太网模块工作时，AHB 时钟至少应为 50MHz。
* **内部 10M PHY**: 必须开启 PLL3 并配置为输出 60MHz。
* **RGMII 125MHz 时钟**: 可由内部 PLL2/PLL3 的 VCO 产生，或通过 EXT_125M 引脚输入。
    * 配置 `RCC_CFGR2` 寄存器选择 125M 时钟源。

### 2.3 GPIO 引脚复用
使用前需使能 GPIO 和 AFIO 时钟，并根据所选接口模式配置引脚（通常为复用推挽输出）。
* **SMI 接口**: MDC (输出), MDIO (双向)。
* **RMII**: REF_CLK, CRS_DV, RXD[0:1], TX_EN, TXD[0:1]。
* **RGMII**: 需额外配置 GTXC, RX_CTL, RXD[2:3], TXD[2:3]。

---

## 3. DMA 描述符 (Descriptors)

以太网数据传输通过 **描述符链表 (Descriptor List)** 或 **环形结构 (Ring)** 进行管理。描述符位于内存中，MAC DMA 会自动读取和回写状态。

### 3.1 接收描述符 (Rx Descriptor - RDes)
每个描述符占用 4 个 32位字 (Word)。

#### **RDes0 (状态字 - Status)**
| 位 (Bit) | 名称 | 描述 |
| :--- | :--- | :--- |
| 31 | **OWN** | **归属位**。0: CPU 所有 (CPU 可读取数据); 1: DMA 所有 (DMA 正在接收)。DMA 完成接收后会自动清零。 |
| 30 | AFM | 目标地址过滤失败 (Destination Address Filter Fail)。 |
| 29:16 | **FL** | **帧长度 (Frame Length)**。接收到的帧字节长度 (包含 CRC)。 |
| 15 | ES | 错误汇总 (Error Summary)。若置位，表示发生了一种或多种错误。 |
| 14 | DE | 描述符错误 (Descriptor Error)。 |
| 11 | OE | 溢出错误 (Overflow Error)。FIFO 溢出导致帧被丢弃。 |
| 9 | FS | **首描述符 (First Descriptor)**。该缓冲区包含帧的头部。 |
| 8 | LS | **尾描述符 (Last Descriptor)**。该缓冲区包含帧的尾部。 |
| 7 | IPHCE | IP 头校验和错误 (IP Header Checksum Error)。 |
| 6 | LCO | 迟到冲突 (Late Collision)。 |
| 1 | CE | CRC 错误。 |
| 0 | PCE | 负载校验和错误 (Payload Checksum Error)。 |

#### **RDes1 (控制字 - Control)**
| 位 (Bit) | 名称 | 描述 |
| :--- | :--- | :--- |
| 31 | DIC | 禁止完成中断 (Disable Interrupt on Completion)。 |
| 28:16 | RBS2 | 缓冲区 2 大小 (Receive Buffer 2 Size)。(仅在链式结构或双缓冲区模式有效) |
| 15 | RER | 接收结束环 (Receive End of Ring)。置 1 表示这是环形列表的最后一个描述符。 |
| 14 | **RCH** | **链式连接 (Chained)**。1: RDes3 指向下一个描述符; 0: RDes3 指向缓冲区 2。 |
| 12:0 | RBS1 | **缓冲区 1 大小**。必须是 4 的倍数。 |

#### **RDes2 & RDes3**
* **RDes2**: 缓冲区 1 的物理地址 (Buffer 1 Address)。
* **RDes3**: 缓冲区 2 的物理地址 或 下一个描述符的地址 (Next Descriptor Address)。

---

### 3.2 发送描述符 (Tx Descriptor - TDes)

#### **TDes0 (状态字 - Status)**
| 位 (Bit) | 名称 | 描述 |
| :--- | :--- | :--- |
| 31 | **OWN** | **归属位**。0: CPU 所有 (可以填充数据); 1: DMA 所有 (DMA 正在发送)。 |
| 21 | TER | 发送结束环 (Transmit End of Ring)。 |
| 20 | **TCH** | **链式连接**。1: TDes3 是下一个描述符地址。 |
| 15 | ES | 错误汇总。 |
| 11 | LOC | 失去载波 (Loss of Carrier)。 |
| 8 | EC | 过度冲突 (Excessive Collision)。 |

#### **TDes1 (控制字 - Control)**
| 位 (Bit) | 名称 | 描述 |
| :--- | :--- | :--- |
| 31 | **IC** | **完成中断 (Interrupt on Completion)**。发送完成后触发中断。 |
| 30 | **LS** | **尾段 (Last Segment)**。该缓冲区包含帧的结尾。 |
| 29 | **FS** | **首段 (First Segment)**。该缓冲区包含帧的开头。 |
| 27:26 | **CIC** | **校验和插入控制**。<br>00: 禁用;<br>01: 仅 IP 头;<br>10: IP 头和负载 (TCP/UDP);<br>11: 全部计算 (IP+Payload+Pseudo Header)。 |
| 12:0 | TBS1 | 缓冲区 1 大小 (Transmit Buffer 1 Size)。 |

#### **TDes2 & TDes3**
* **TDes2**: 缓冲区 1 的物理地址。
* **TDes3**: 缓冲区 2 的物理地址 或 下一个描述符的地址。

---

## 4. 核心寄存器描述 (Registers)
基地址: `0x40028000`

### 4.1 MAC 配置寄存器 (R32_ETH_MACCR)
**偏移**: `0x0000`

| 位 | 名称 | 描述 |
| :--- | :--- | :--- |
| 25 | CST | **CRC 剥离**。1: 接收帧时由硬件剥离 CRC。 |
| 16 | DCRS | 载波检测禁用 (Disable Carrier Sense)。 |
| 14 | FES | **快速以太网速度**。0: 10Mbps; 1: 100Mbps (RGMII/MII模式)。 |
| 13 | DO | **禁止接收自身 (Disable Receive Own)**。半双工模式下不接收自己发送的包。 |
| 11 | DM | **双工模式 (Duplex Mode)**。0: 半双工; 1: 全双工。 |
| 10 | IPC | **校验和卸载**。1: 硬件自动计算接收帧的 IP/Payload 校验和。 |
| 3 | **TE** | **发送使能 (Transmitter Enable)**。 |
| 2 | **RE** | **接收使能 (Receiver Enable)**。 |

### 4.2 MAC 帧过滤寄存器 (R32_ETH_MACFFR)
**偏移**: `0x0004`

| 位 | 名称 | 描述 |
| :--- | :--- | :--- |
| 31 | **RA** | **接收所有 (Receive All)**。1: 混杂模式，接收所有数据包。 |
| 4 | **PM** | **混杂模式 (Promiscuous Mode)**。1: 类似 RA，通过所有地址过滤。 |
| 10 | HPF | Hash 或完美过滤 (Hash or Perfect Filter)。 |

### 4.3 DMA 总线模式寄存器 (R32_ETH_DMABMR)
**偏移**: `0x1000`

| 位 | 名称 | 描述 |
| :--- | :--- | :--- |
| 24 | PBL | **可编程突发长度**。建议设置为 32 (0x20)，提高 DMA 效率。 |
| 16 | FB | 固定突发 (Fixed Burst)。 |
| 7 | EDFE | **增强描述符格式使能**。**必须置 1** 以支持 IEEE 1588 时间戳功能。 |
| 0 | **SWR** | **软件复位**。置 1 复位 DMA，硬件复位完成后自动清零。 |

### 4.4 DMA 操作模式寄存器 (R32_ETH_DMAOMR)
**偏移**: `0x1018`

| 位 | 名称 | 描述 |
| :--- | :--- | :--- |
| 21 | TSF | **发送存储转发 (Transmit Store and Forward)**。1: 完整帧写入 FIFO 后再发送。 |
| 20 | FTF | 刷新发送 FIFO。 |
| 13 | **ST** | **启动发送 (Start/Stop Transmission)**。置 1 启动 DMA 发送进程。 |
| 1 | **SR** | **启动接收 (Start/Stop Receive)**。置 1 启动 DMA 接收进程。 |

### 4.5 DMA 中断使能寄存器 (R32_ETH_DMAIER)
**偏移**: `0x101C`
* **NISE (Bit 16)**: 正常中断汇总使能。
* **AISE (Bit 15)**: 异常中断汇总使能。
* **RIE (Bit 6)**: 接收完成中断使能。
* **TIE (Bit 0)**: 发送完成中断使能。

---

## 5. 编程初始化流程

### 5.1 系统级初始化
1.  **开启时钟**:
    * `RCC_AHBPeriphClockCmd(RCC_AHBPeriph_ETH_MAC | RCC_AHBPeriph_ETH_MAC_Tx | RCC_AHBPeriph_ETH_MAC_Rx, ENABLE);`
    * 配置 GPIO 时钟和 AFIO 时钟。
2.  **GPIO 配置**:
    * 将 MII/RMII/RGMII 引脚配置为复用推挽输出 (GPIO_Mode_AF_PP)。
3.  **接口选择**:
    * 配置 `AFIO` 选择 MII/RMII 模式。
    * 若是 RGMII，配置扩展寄存器开启 125M 时钟。

### 5.2 MAC/DMA 初始化
1.  **软件复位**:
    * 置位 `R32_ETH_DMABMR` 中的 `SWR` 位，轮询等待其清零。
2.  **PHY 配置 (通过 SMI)**:
    * 使用 SMI (MDC/MDIO) 读写 PHY 寄存器。
    * 复位 PHY，等待 Link Up。
    * 读取 PHY 的协商结果 (速度、双工状态)。
3.  **配置 MAC**:
    * 根据 PHY 协商结果更新 `R32_ETH_MACCR` (FES, DM 位)。
    * 配置 `R32_ETH_MACFFR` (过滤模式)。
    * 写入 MAC 地址到 `R32_ETH_MACA0HR` 和 `R32_ETH_MACA0LR`。
4.  **配置 DMA**:
    * 初始化 Tx 和 Rx 描述符链表 (在内存中分配并对齐)。
    * 将描述符首地址写入 `R32_ETH_DMARDLAR` 和 `R32_ETH_DMATDLAR`。
    * 配置 `R32_ETH_DMABMR` (PBL, EDFE 等)。
    * 配置 `R32_ETH_DMAIER` (使能中断)。
5.  **使能以太网**:
    * 置位 `R32_ETH_DMAOMR` 中的 `ST` 和 `SR` (启动 DMA)。
    * 置位 `R32_ETH_MACCR` 中的 `TE` 和 `RE` (启动 MAC)。

### 5.3 发送数据包
1.  获取当前发送描述符 (TDes)，检查 `OWN` 位是否为 0。
2.  将数据拷贝到缓冲区。
3.  设置 TDes1 的长度 (TBS1)。
4.  设置 TDes0 的 `LS` (尾段) 和 `FS` (首段)。
5.  设置 TDes0 的 `OWN` 位为 1。
6.  写入 `R32_ETH_DMATPDR` (发送轮询请求) 以唤醒 DMA。

### 5.4 接收数据包
1.  (在中断或轮询中) 检查当前接收描述符 (RDes) 的 `OWN` 位。
2.  若 `OWN` 为 0，表示数据已到达。
3.  处理数据 (检查 RDes0 的错误位，读取长度 FL)。
4.  处理完毕后，将 RDes0 的 `OWN` 位置 1，归还给 DMA。
