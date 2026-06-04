 
# CH182 以太网 PHY 编程指南 (RMII 模式)

**版本**: V1.0
**适用芯片**: CH182 (10/100M Ethernet PHY)
**参考文档**: CH182DS1.PDF

---

## 1. 核心寄存器说明

CH182 符合 IEEE 802.3 标准，其寄存器分为**标准控制/状态寄存器** (Address 0x00-0x0F) 和 **厂商特定寄存器** (Address 0x10-0x1F)。

在日常驱动开发中，主要关注以下标准寄存器：

### 1.1 BMCR (Basic Mode Control Register) - 基本模式控制寄存器
**地址**: `0x00`
**描述**: 控制 PHY 的基本工作模式（复位、速度、双工、自动协商等）。

| 位 (Bit) | 名称 | 读写 | 描述 |
| :--- | :--- | :--- | :--- |
| **15** | **Reset** | RW/SC | **软件复位**。置 `1` 复位 PHY，复位完成后硬件自动清零。初始化时的首要操作。 |
| 14 | Loopback | RW | 环回模式。`1`: 开启 (TX 数据直接回环到 RX)；`0`: 关闭。 |
| 13 | Speed Select | RW | 速度选择 (仅当 ANE=0 时有效)。`1`: 100Mbps；`0`: 10Mbps。 |
| **12** | **ANE** | RW | **自动协商使能** (Auto-Negotiation Enable)。`1`: 开启 (推荐)；`0`: 关闭。 |
| 11 | Power Down | RW | 掉电模式。`1`: 进入低功耗模式。 |
| 10 | Isolate | RW | 隔离模式。`1`: 电气隔离 MII 接口。 |
| 9 | Restart AN | RW/SC | **重启自动协商**。置 `1` 重新开始协商，完成后自动清零。 |
| 8 | Duplex Mode | RW | 双工模式 (仅当 ANE=0 时有效)。`1`: 全双工；`0`: 半双工。 |

### 1.2 BMSR (Basic Mode Status Register) - 基本模式状态寄存器
**地址**: `0x01`
**描述**: 反映 PHY 的当前状态（链路连接、协商状态等）。

| 位 (Bit) | 名称 | 读写 | 描述 |
| :--- | :--- | :--- | :--- |
| **5** | **AN Complete** | RO | **自动协商完成**。`1`: 协商完成；`0`: 进行中或未开始。 |
| 4 | Remote Fault | RO | 远端错误检测。 |
| **2** | **Link Status** | RO/LL | **链路状态**。`1`: 连接建立 (Link Up)；`0`: 连接断开 (Link Down)。<br>*(注意：此位具有“读后锁存”特性，Link Down 事件发生后，第一次读取可能仍显示旧状态，通常建议读取两次。)* |

### 1.3 其他常用寄存器
* **PHYID1 (0x02) / PHYID2 (0x03)**: 存放芯片 ID，用于识别 PHY 型号。
* **ANAR (0x04)**: 自动协商广播寄存器。用于配置己方支持的能力（如支持 100M 全双工、10M 半双工等）。
* **ANLPAR (0x05)**: 自动协商对端能力寄存器。协商完成后，查看此寄存器可得知对方设备的能力。

---

## 2. RMII 初始化参考代码

对于 CH182，**RMII 模式通常由硬件引脚配置 (Strapping Pins) 决定**，软件初始化主要负责复位芯片并开启自动协商。

### 2.1 初始化流程
1.  **MAC层配置**: 确保 MCU (如 CH32V307) 的 MAC 接口已配置为 RMII 模式，并且时钟 (50MHz) 已就绪。
2.  **PHY 软件复位**: 写入 `BMCR` 的 Reset 位，确保 PHY 重新锁存硬件引脚状态。
3.  **配置自动协商**: 写入 `BMCR` 开启 ANE 和重启协商。
4.  **等待链路**: 轮询 `BMSR` 的 Link Status 位。

### 2.2 C 语言参考代码

```c
#include "stdint.h"
#include "stdio.h"

/* PHY 地址定义 (取决于 PCB 硬件连接) */
#define CH182_PHY_ADDR      0x01  // 或 0x00

/* 寄存器地址 */
#define PHY_BMCR            0x00
#define PHY_BMSR            0x01

/* BMCR 位掩码 */
#define BMCR_RESET          0x8000
#define BMCR_SPEED_100      0x2000
#define BMCR_AN_ENABLE      0x1000
#define BMCR_RESTART_AN     0x0200
#define BMCR_DUPLEX_FULL    0x0100

/* BMSR 位掩码 */
#define BMSR_AN_COMPLETE    0x0020
#define BMSR_LINK_STATUS    0x0004

/* 假定存在的底层 SMI 读写函数 */
extern uint16_t ETH_ReadPHYRegister(uint16_t PHYAddress, uint16_t PHYReg);
extern void ETH_WritePHYRegister(uint16_t PHYAddress, uint16_t PHYReg, uint16_t PHYValue);
extern void Delay_ms(uint32_t ms);

/**
 * @brief  初始化 CH182 PHY
 * @return 0: 成功 (Link Up), 1: 成功 (Link Down), -1: 失败 (复位超时)
 */
int CH182_Init(void)
{
    uint16_t regValue = 0;
    uint32_t timeout = 0;

    printf("CH182 Init Start...\n");

    /* 1. 软件复位 PHY */
    /* 写入复位位，PHY 将重新采样硬件引脚来确定是 RMII 还是 MII 模式 */
    ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_BMCR, BMCR_RESET);

    /* 等待复位完成 */
    timeout = 0;
    do {
        Delay_ms(10);
        regValue = ETH_ReadPHYRegister(CH182_PHY_ADDR, PHY_BMCR);
        timeout++;
        if (timeout > 50) {
            printf("Error: PHY Reset Timeout!\n");
            return -1;
        }
    } while (regValue & BMCR_RESET);

    /* 2. 配置工作模式 */
    /* 推荐使用自动协商，它能自动处理 10M/100M 和 全/半双工的切换 */
    /* 写入: 自动协商使能 | 重启自动协商 */
    ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_BMCR, BMCR_AN_ENABLE | BMCR_RESTART_AN);

    /* 如果需要强制 100M 全双工 (不推荐，除非对端不支持协商):
       ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_BMCR, BMCR_SPEED_100 | BMCR_DUPLEX_FULL);
    */

    /* 3. 检查链路状态 */
    /* 实际项目中，这步通常放在主循环或定时器中轮询 */
    timeout = 0;
    regValue = 0;
    while (!(regValue & BMSR_LINK_STATUS) && (timeout < 20)) // 等待约 2秒
    {
        Delay_ms(100);
        regValue = ETH_ReadPHYRegister(CH182_PHY_ADDR, PHY_BMSR);
        /* 注意：Link Status 读后清零特性，可能需要连续读 */
        if(!(regValue & BMSR_LINK_STATUS)) {
             regValue = ETH_ReadPHYRegister(CH182_PHY_ADDR, PHY_BMSR);
        }
        timeout++;
    }

    if (regValue & BMSR_LINK_STATUS) {
        printf("CH182 Link Up!\n");

        /* 可选：检查协商结果 */
        if (regValue & BMSR_AN_COMPLETE) {
            printf("Auto-Negotiation Complete.\n");
            // 此时可读取厂商特定状态寄存器查看具体协商速率，或通过 BMCR 反推
        }
        return 0;
    } else {
        printf("CH182 Link Down (Please check cable).\n");
        return 1;
    }
}
```

### 3. 硬件与时钟注意事项 (RMII)
在使用 RMII 接口时，时钟配置是最关键的环节。

50MHz 参考时钟:

RMII 接口必须由 REF_CLK 引脚提供精准的 50MHz 时钟。

模式 A (PHY 输出时钟): CH182 的 50M_OUT 引脚连接到 MAC 的 REF_CLK (PA1)。

模式 B (外部输入时钟): 外部晶振或 MCU (MCO) 输出 50MHz，同时连接到 CH182 的 XI/REF_CLK 和 MAC 的 REF_CLK。

请务必查看原理图确认时钟源方向，软件配置需与硬件一致。

引脚连接 (CH32V307 示例):

MDC/MDIO: 用于配置寄存器。

RMII_REF_CLK: 50MHz 时钟。

RMII_CRS_DV: 载波侦听/数据有效。

RMII_RXD0 / RXD1: 接收数据线。

RMII_TX_EN: 发送使能。

RMII_TXD0 / TXD1: 发送数据线。

其他:

确保网络变压器中心抽头连接正确 (CH182 是电压驱动型，中心抽头接电容接地，严禁接电源)。

外部阻抗匹配电阻：CH182 已内置 50Ω 匹配电阻，外部不需要再接 49.9Ω 电阻。
