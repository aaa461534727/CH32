// SPDX-License-Identifier: GPL-2.0
/*
 * CH32V30x Ethernet Driver
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include <stdint.h>
#include "eth_driver.h"
#include "FreeRTOS.h"
#include "debug.h"
#include "ethernetif.h"
#include "lwipopts.h"
#include "lwip/pbuf.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "string.h"
#include "task.h"
#include "semphr.h"
#include "product_config.h"

void *eth_rx_semaphore;

/*
 * PHY Interface Mode Selection from Kconfig:
 * - CONFIG_ETH_PHY_INTERNAL_10M  : Internal 10M PHY (USE10BASE_T)
 * - CONFIG_ETH_PHY_INTERNAL_100M : Internal 100M PHY (CH32V317)
 * - CONFIG_ETH_PHY_RMII          : External PHY via RMII
 * - CONFIG_ETH_PHY_MII           : External PHY via MII
 * - CONFIG_ETH_PHY_RGMII         : External PHY via RGMII
 */
#if defined(CONFIG_ETH_PHY_INTERNAL_10M)
#define USE10BASE_T
#elif defined(CONFIG_ETH_PHY_INTERNAL_100M)
#define USE_INTERNAL_100M
#define USE_RMII
#elif defined(CONFIG_ETH_PHY_RGMII)
#define USE_GIGA_MAC
#elif defined(CONFIG_ETH_PHY_RMII)
#define USE_FAST_MAC
#define USE_RMII
#elif defined(CONFIG_ETH_PHY_MII)
#define USE_FAST_MAC
#else
/* Default: Internal 10M PHY */
/* Default: Internal 10M PHY */
#define USE10BASE_T
#endif

/* Missing definitions in CH32V30x_ETH_LIB */
#ifndef ETH_MACMIIAR_CR_Div62
#define ETH_MACMIIAR_CR_Div62 ((uint32_t)0x00000004)
#endif
#ifndef ETH_MACMIIAR_CR_Div102
#define ETH_MACMIIAR_CR_Div102 ((uint32_t)0x00000010)
#endif

/* PHY Link detection macros */
#define ETH_TIMER_PERIOD 10 /* Timer period in ms */
#define PHY_LINK_TASK_PERIOD 50

/* PHY Page Select register */
#define PHY_PAG_SEL 0x1F

#define ETH_DMARXDESC_FRAME_LENGTH_SHIFT 16

/* GPIO configuration macros */

/*
 * Ethernet LED GPIO Configuration from Kconfig
 */
#ifdef CONFIG_ETH_LED_ENABLE

/* Link LED GPIO Port */
#if defined(CONFIG_ETH_LED_LINK_PORT_A)
#define ETH_LED_LINK_PORT GPIOA
#define ETH_LED_LINK_RCC RCC_APB2Periph_GPIOA
#elif defined(CONFIG_ETH_LED_LINK_PORT_B)
#define ETH_LED_LINK_PORT GPIOB
#define ETH_LED_LINK_RCC RCC_APB2Periph_GPIOB
#elif defined(CONFIG_ETH_LED_LINK_PORT_C)
#define ETH_LED_LINK_PORT GPIOC
#define ETH_LED_LINK_RCC RCC_APB2Periph_GPIOC
#elif defined(CONFIG_ETH_LED_LINK_PORT_D)
#define ETH_LED_LINK_PORT GPIOD
#define ETH_LED_LINK_RCC RCC_APB2Periph_GPIOD
#elif defined(CONFIG_ETH_LED_LINK_PORT_E)
#define ETH_LED_LINK_PORT GPIOE
#define ETH_LED_LINK_RCC RCC_APB2Periph_GPIOE
#else
#define ETH_LED_LINK_PORT GPIOB
#define ETH_LED_LINK_RCC RCC_APB2Periph_GPIOB
#endif

/* Link LED GPIO Pin */
#ifdef CONFIG_ETH_LED_LINK_PIN
#define ETH_LED_LINK_PIN (1 << CONFIG_ETH_LED_LINK_PIN)
#else
#define ETH_LED_LINK_PIN GPIO_Pin_8
#endif

/* Data LED GPIO Port */
#if defined(CONFIG_ETH_LED_DATA_PORT_A)
#define ETH_LED_DATA_PORT GPIOA
#define ETH_LED_DATA_RCC RCC_APB2Periph_GPIOA
#elif defined(CONFIG_ETH_LED_DATA_PORT_B)
#define ETH_LED_DATA_PORT GPIOB
#define ETH_LED_DATA_RCC RCC_APB2Periph_GPIOB
#elif defined(CONFIG_ETH_LED_DATA_PORT_C)
#define ETH_LED_DATA_PORT GPIOC
#define ETH_LED_DATA_RCC RCC_APB2Periph_GPIOC
#elif defined(CONFIG_ETH_LED_DATA_PORT_D)
#define ETH_LED_DATA_PORT GPIOD
#define ETH_LED_DATA_RCC RCC_APB2Periph_GPIOD
#elif defined(CONFIG_ETH_LED_DATA_PORT_E)
#define ETH_LED_DATA_PORT GPIOE
#define ETH_LED_DATA_RCC RCC_APB2Periph_GPIOE
#else
#define ETH_LED_DATA_PORT GPIOB
#define ETH_LED_DATA_RCC RCC_APB2Periph_GPIOB
#endif

/* Data LED GPIO Pin */
#ifdef CONFIG_ETH_LED_DATA_PIN
#define ETH_LED_DATA_PIN (1 << CONFIG_ETH_LED_DATA_PIN)
#else
#define ETH_LED_DATA_PIN GPIO_Pin_9
#endif

#endif /* CONFIG_ETH_LED_ENABLE */
#define gpio_output(port, pin)                           \
	do {                                             \
		gpio_init.GPIO_Pin = pin;                \
		gpio_init.GPIO_Speed = GPIO_Speed_50MHz; \
		gpio_init.GPIO_Mode = GPIO_Mode_AF_PP;   \
		GPIO_Init(port, &gpio_init);             \
	} while (0)

#define gpio_input(port, pin)                                \
	do {                                                 \
		gpio_init.GPIO_Pin = pin;                    \
		gpio_init.GPIO_Speed = GPIO_Speed_50MHz;     \
		gpio_init.GPIO_Mode = GPIO_Mode_IN_FLOATING; \
		GPIO_Init(port, &gpio_init);                 \
	} while (0)

/* DMA descriptors and buffers */
__attribute__((aligned(4))) ETH_DMADESCTypeDef dma_rx_desc_tab[ETH_RXBUFNB];
__attribute__((aligned(4))) ETH_DMADESCTypeDef dma_tx_desc_tab[ETH_TXBUFNB];
#ifdef CONFIG_ETH_ZERO_COPY
struct pbuf *rx_pbufs[ETH_RXBUFNB];
#else
__attribute__((aligned(4))) uint8_t rx_buff[ETH_RXBUFNB][ETH_MAX_PACKET_SIZE];
#endif
__attribute__((aligned(4))) uint8_t tx_buff[ETH_TXBUFNB][ETH_MAX_PACKET_SIZE];

/* Global variables for PHY link management */
uint32_t volatile local_time;
volatile uint8_t link_status;
volatile uint8_t link_speed; /* 0=10M, 1=100M */
volatile uint8_t link_duplex; /* 0=half, 1=full */
static uint32_t last_query_phy_time;

/* Data activity LED control */
static volatile uint8_t data_activity;
static uint8_t led_blink_counter;

#define QUERY_STAT_FLAG ((last_query_phy_time == (local_time / 1000)) ? 0 : 1)

/*
 * eth_led_link_set - Control link status LED
 * @on: 0 = LED on, 1 = LED off
 */
void eth_led_link_set(uint8_t on)
{
#ifdef CONFIG_ETH_LED_ENABLE
#ifdef CONFIG_ETH_LED_LINK_ACTIVE_LOW
	/* Active low: LED ON when GPIO is LOW */
	if (on)
		GPIO_SetBits(ETH_LED_LINK_PORT, ETH_LED_LINK_PIN);
	else
		GPIO_ResetBits(ETH_LED_LINK_PORT, ETH_LED_LINK_PIN);
#else
	/* Active high: LED ON when GPIO is HIGH */
	if (on)
		GPIO_ResetBits(ETH_LED_LINK_PORT, ETH_LED_LINK_PIN);
	else
		GPIO_SetBits(ETH_LED_LINK_PORT, ETH_LED_LINK_PIN);
#endif
#endif /* CONFIG_ETH_LED_ENABLE */
}

/*
 * eth_led_data_set - Control data activity LED
 * @on: 0 = LED on, 1 = LED off
 */
void eth_led_data_set(uint8_t on)
{
#ifdef CONFIG_ETH_LED_ENABLE
#ifdef CONFIG_ETH_LED_DATA_ACTIVE_LOW
	/* Active low: LED ON when GPIO is LOW */
	if (on)
		GPIO_SetBits(ETH_LED_DATA_PORT, ETH_LED_DATA_PIN);
	else
		GPIO_ResetBits(ETH_LED_DATA_PORT, ETH_LED_DATA_PIN);
#else
	/* Active high: LED ON when GPIO is HIGH */
	if (on)
		GPIO_ResetBits(ETH_LED_DATA_PORT, ETH_LED_DATA_PIN);
	else
		GPIO_SetBits(ETH_LED_DATA_PORT, ETH_LED_DATA_PIN);
#endif
#endif /* CONFIG_ETH_LED_ENABLE */
}

/*
 * eth_led_gpio_init - Initialize LED GPIO pins
 */
void eth_led_gpio_init(void)
{
#ifdef CONFIG_ETH_LED_ENABLE
	GPIO_InitTypeDef gpio;

	/* Enable GPIO clocks */
	RCC_APB2PeriphClockCmd(ETH_LED_LINK_RCC | ETH_LED_DATA_RCC, ENABLE);

	/* Configure Link LED pin */
	gpio.GPIO_Pin = ETH_LED_LINK_PIN;
	gpio.GPIO_Mode = GPIO_Mode_Out_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(ETH_LED_LINK_PORT, &gpio);

	/* Configure Data LED pin */
	gpio.GPIO_Pin = ETH_LED_DATA_PIN;
	GPIO_Init(ETH_LED_DATA_PORT, &gpio);

	/* Turn off both LEDs initially */
	eth_led_link_set(1);
	eth_led_data_set(1);
#endif /* CONFIG_ETH_LED_ENABLE */
}

/*
 * eth_time_isr - Update local time counter
 * @period: time period in ms
 *
 * Should be called periodically from a timer or task
 */
void eth_time_isr(uint16_t period)
{
	local_time += period;
}

#ifdef USE_INTERNAL_100M
/* PHY 地址定义 (取决于 PCB 硬件连接) */
#define CH182_PHY_ADDR 0x01 // 或 0x00

/* 寄存器地址 */
#define PHY_ID1 0x02
#define PHY_ID2 0x03

/* BMCR 位掩码 */
#define BMCR_RESET 0x8000
#define BMCR_SPEED_100 0x2000
#define BMCR_AN_ENABLE 0x1000
#define BMCR_RESTART_AN 0x0200
#define BMCR_DUPLEX_FULL 0x0100

/* BMSR 位掩码 */
#define BMSR_AN_COMPLETE 0x0020
#define BMSR_LINK_STATUS 0x0004

/*
 * eth_set_clock_ch32v317 - Set Ethernet related clock for CH32V317
 *
 * Configures PLL3 to generate 100MHz clock for internal PHY.
 * Only supports HSE_VALUE: 8MHz.
 */
void eth_set_clock_ch32v317(void)
{
	uint32_t timeout = 0;

	if (RESET == RCC_GetFlagStatus(RCC_FLAG_HSERDY)) {
		printf("[ETH] Error: HSE not ready! Cannot configure PLL3.\r\n");
		// Try to recover or just return? Return for now.
		return;
	}

	RCC_PLL3Cmd(DISABLE);
	RCC_PREDIV2Config(RCC_PREDIV2_Div1); /* HSE = 8M */
	RCC_PLL3Config(RCC_PLL3Mul_12_5); /* 8M * 12.5 = 100MHz */
	RCC_PLL3Cmd(ENABLE);

	while (RESET == RCC_GetFlagStatus(RCC_FLAG_PLL3RDY)) {
		timeout++;
		if (timeout > 0x40000) {
			printf("[ETH] Error: PLL3 failed to lock! Check Crystal Frequency (Expected 8MHz).\r\n");
			return;
		}
	}
	/* Use vTaskDelay instead of Delay_Us to avoid disabling SysTick (which kills FreeRTOS) */
	vTaskDelay(20 / portTICK_PERIOD_MS);
	printf("[ETH] PLL3 configured for 100MHz PHY clock\r\n");
}

/*
 * eth_rmii_pin_init_ch32v317 - Initialize RMII GPIO for CH32V317
 */
void eth_rmii_pin_init_ch32v317(void)
{
	GPIO_InitTypeDef gpio_init;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE |
				       RCC_APB2Periph_AFIO,
			       ENABLE);
	GPIO_ETH_MediaInterfaceConfig(GPIO_ETH_MediaInterface_RMII);

	/* MDIO - PD8 */
	gpio_init.GPIO_Pin = GPIO_Pin_8;
	gpio_init.GPIO_Speed = GPIO_Speed_50MHz;
	gpio_init.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOD, &gpio_init);

	/* MDC - PE15 */
	gpio_init.GPIO_Pin = GPIO_Pin_15;
	GPIO_Init(GPIOE, &gpio_init);

	/* TXEN - PE8 */
	gpio_init.GPIO_Pin = GPIO_Pin_8;
	GPIO_Init(GPIOE, &gpio_init);

	/* TXD0 - PE11 */
	gpio_init.GPIO_Pin = GPIO_Pin_11;
	GPIO_Init(GPIOE, &gpio_init);

	/* TXD1 - PE10 */
	gpio_init.GPIO_Pin = GPIO_Pin_10;
	GPIO_Init(GPIOE, &gpio_init);

	/* REFCLK - PE12 */
	gpio_init.GPIO_Pin = GPIO_Pin_12;
	GPIO_Init(GPIOE, &gpio_init);

	/* CRSDV - PE9 */
	gpio_init.GPIO_Pin = GPIO_Pin_9;
	gpio_init.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOE, &gpio_init);

	/* RXD0 - PE14 */
	gpio_init.GPIO_Pin = GPIO_Pin_14;
	GPIO_Init(GPIOE, &gpio_init);

	/* RXD1 - PE13 */
	gpio_init.GPIO_Pin = GPIO_Pin_13;
	GPIO_Init(GPIOE, &gpio_init);

	vTaskDelay(10 / portTICK_PERIOD_MS);

	printf("[ETH] CH32V317 RMII initialized\r\n");
}

/*
 * phy_ch182_init - Initialize PHY registers for CH32V317 Internal-PHY(ch182)
 */
int phy_ch182_init(void)
{
	uint16_t regval;
	uint32_t timeout = 0;
	uint16_t id1, id2;

	id1 = ETH_ReadPHYRegister(CH182_PHY_ADDR, PHY_ID1);
	id2 = ETH_ReadPHYRegister(CH182_PHY_ADDR, PHY_ID2);
	printf("[ETH] Detected PHY: 0x%x 0x%x \n", id1, id2);

	/* 1. 软件复位 PHY */
	ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_BMCR, BMCR_RESET);

	/* 等待复位完成 */
	timeout = 0;
	do {
		vTaskDelay(10 / portTICK_PERIOD_MS);
		regval = ETH_ReadPHYRegister(CH182_PHY_ADDR, PHY_BMCR);
		timeout++;
		if (timeout > 50) {
			printf("[ETH] Error: CH182 PHY Reset Timeout!\n");
			return -1;
		}
	} while (regval & BMCR_RESET);

	/* 2. 配置工作模式 */
	/* 推荐使用自动协商，它能自动处理 10M/100M 和 全/半双工的切换 */
	/* 写入: 自动协商使能 | 重启自动协商 */
	ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_BMCR,
			     BMCR_AN_ENABLE | BMCR_RESTART_AN);

	ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_PAG_SEL, 0x00);
	/* Configure Repeater mode */
	regval = ETH_ReadPHYRegister(CH182_PHY_ADDR, 28);
	regval |= 1 << 13;
	ETH_WritePHYRegister(CH182_PHY_ADDR, 28, regval);

	/* RMII rx&tx clock change */
	ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_PAG_SEL, 0x07);
	regval = ETH_ReadPHYRegister(CH182_PHY_ADDR, 16);
	regval &= ~(0xff << 4);
	regval |= 0x23 << 4;
	regval |= 0x23 << 4;
	ETH_WritePHYRegister(CH182_PHY_ADDR, 16, regval);
#if 0
	/* LED Configuration: LED1(Link/Act), LED2(Link/Act) */
	regval = ETH_ReadPHYRegister(CH182_PHY_ADDR, 19);
	regval |= ~(0x7 << 3);
	regval |= (1 << 3);
	//regval |= (1 << 5) | (1 << 4) | (1 << 3);
	ETH_WritePHYRegister(CH182_PHY_ADDR, 19, regval);
#endif
	ETH_WritePHYRegister(CH182_PHY_ADDR, PHY_PAG_SEL, 0x00);

	printf("[ETH] CH182 PHY initialized \n");
	return 0;
}
#endif /* USE_INTERNAL_100M */

#ifdef CONFIG_ETH_ZERO_COPY
void eth_rx_zc_init(void);
#endif

/*
 * eth_phy_init - Initialize PHY and Ethernet MAC
 */
void eth_phy_init(void)
{
	printf("\r\n[ETH] ========== Ethernet Configuration ==========\r\n");

	/* PHY Interface Mode */
#if defined(CONFIG_ETH_PHY_INTERNAL_10M) || defined(USE10BASE_T)
	printf("[ETH] PHY Interface: Internal 10M PHY\r\n");
#elif defined(CONFIG_ETH_PHY_INTERNAL_100M) || defined(USE_INTERNAL_100M)
	printf("[ETH] PHY Interface: Internal 100M PHY (CH32V317)\r\n");
#elif defined(CONFIG_ETH_PHY_RGMII) || defined(USE_GIGA_MAC)
	printf("[ETH] PHY Interface: External RGMII (1000M)\r\n");
#elif defined(CONFIG_ETH_PHY_RMII)
	printf("[ETH] PHY Interface: External RMII\r\n");
#elif defined(CONFIG_ETH_PHY_MII) || defined(USE_FAST_MAC)
	printf("[ETH] PHY Interface: External MII\r\n");
#else
	printf("[ETH] PHY Interface: Unknown\r\n");
#endif

#ifdef CONFIG_ETH_CHECKSUM_BY_HARDWARE
	printf("[ETH] Checksum: Hardware Offload Enabled\r\n");
#else
	printf("[ETH] Checksum: Software Calculation\r\n");
#endif

#ifdef CONFIG_ETH_USE_DMA
	printf("[ETH] DMA: Enabled\r\n");
#else
	printf("[ETH] DMA: Disabled\r\n");
#endif

	printf("[ETH] RX Buffers: %d x %d bytes\r\n", ETH_RXBUFNB,
	       ETH_RX_BUF_SIZE);
	printf("[ETH] TX Buffers: %d x %d bytes\r\n", ETH_TXBUFNB,
	       ETH_TX_BUF_SIZE);

#ifdef CONFIG_ETH_MAC_USE_CHIP_ID
	printf("[ETH] MAC Address: Auto-generated from Chip ID\r\n");
#else
	printf("[ETH] MAC Address: Static configured\r\n");
#endif

	printf("[ETH] ==============================================\r\n\r\n");

	uint8_t mac[6];
	eth_get_mac_addr(mac);

	/* Original initialization code for other PHY modes */
	GPIO_InitTypeDef gpio = { 0 };

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

	gpio.GPIO_Pin = GPIO_Pin_8;
	gpio.GPIO_Mode = GPIO_Mode_AF_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &gpio);

#if !defined(CONFIG_ETH_PHY_INTERNAL_100M) && !defined(USE_INTERNAL_100M)
	RCC_PLL3Cmd(DISABLE);
	RCC_PREDIV2Config(RCC_PREDIV2_Div2);
	RCC_PLL3Config(RCC_PLL3Mul_15);
	RCC_MCOConfig(RCC_MCO_PLL3CLK);
	RCC_PLL3Cmd(ENABLE);

	vTaskDelay(100 / portTICK_PERIOD_MS);

	while (RESET == RCC_GetFlagStatus(RCC_FLAG_PLL3RDY)) {
		printf("[ETH] Wait for PLL3 ready...\r\n");
		vTaskDelay(10 / portTICK_PERIOD_MS);
	}
#endif

	//printf("[ETH] PLL3 is ready\r\n");

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);

	eth_led_gpio_init();

	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_ETH_MAC | RCC_AHBPeriph_ETH_MAC_Tx |
				      RCC_AHBPeriph_ETH_MAC_Rx,
			      ENABLE);

#ifdef USE10BASE_T
	EXTEN->EXTEN_CTR |= EXTEN_ETH_10M_EN;
#endif

#ifdef USE_GIGA_MAC
	EXTEN->EXTEN_CTR |= EXTEN_ETH_RGMII_SEL;
	RCC_ETH1GCLKConfig(RCC_ETH1GCLKSource_PB1_IN);
	RCC_ETH1G_125Mcmd(ENABLE);
	rgmii_pin_init();
#endif

#ifdef USE_FAST_MAC
#ifdef USE_RMII
	rmii_pin_init();
#else
	mii_pin_init();
#endif
#endif

#if defined(CONFIG_ETH_PHY_INTERNAL_100M) || defined(USE_INTERNAL_100M)
	/*
	 * CH32V317 Internal 100M PHY Initialization
	 */
	printf("[ETH] Initializing CH32V317 Internal-PHY(CH182)...\n");

	eth_set_clock_ch32v317();
	eth_rmii_pin_init_ch32v317();
	phy_ch182_init();
#endif

	ETH_DeInit();
	ETH_SoftwareReset();

	static ETH_InitTypeDef eth_init = { 0 };
	static uint32_t timeout;

	timeout = 10;
	if (ETH->DMABMR & ETH_DMABMR_SR) {
		timeout--;
		if (timeout == 0)
			printf("Error: Eth soft-reset timeout!\r\n");
		vTaskDelay(100 / portTICK_PERIOD_MS);
	}

	ETH_StructInit(&eth_init);
	eth_init.ETH_Mode = ETH_Mode_FullDuplex;
	eth_init.ETH_Speed = ETH_Speed_1000M;
	eth_init.ETH_AutoNegotiation = ETH_AutoNegotiation_Enable;
	eth_init.ETH_LoopbackMode = ETH_LoopbackMode_Disable;
	eth_init.ETH_RetryTransmission = ETH_RetryTransmission_Disable;
	/* Restore broad RX acceptance for stability on current MAC/PHY setup. */
	eth_init.ETH_ReceiveAll = ETH_ReceiveAll_Enable;
#ifdef CONFIG_ETH_PROMISCUOUS_MODE
	eth_init.ETH_PromiscuousMode = ETH_PromiscuousMode_Enable;
#else
	eth_init.ETH_PromiscuousMode = ETH_PromiscuousMode_Disable;
#endif
	eth_init.ETH_BroadcastFramesReception =
		ETH_BroadcastFramesReception_Enable;
	eth_init.ETH_MulticastFramesFilter = ETH_MulticastFramesFilter_Perfect;
	eth_init.ETH_UnicastFramesFilter = ETH_UnicastFramesFilter_Perfect;
#ifdef CONFIG_ETH_CHECKSUM_BY_HARDWARE
	eth_init.ETH_ChecksumOffload = ETH_ChecksumOffload_Enable;
#endif
	eth_init.ETH_DropTCPIPChecksumErrorFrame =
		ETH_DropTCPIPChecksumErrorFrame_Enable;
	eth_init.ETH_ReceiveStoreForward = ETH_ReceiveStoreForward_Enable;
	eth_init.ETH_TransmitStoreForward = ETH_TransmitStoreForward_Enable;
	eth_init.ETH_ForwardErrorFrames = ETH_ForwardErrorFrames_Enable;
	eth_init.ETH_ForwardUndersizedGoodFrames =
		ETH_ForwardUndersizedGoodFrames_Enable;
	eth_init.ETH_SecondFrameOperate = ETH_SecondFrameOperate_Enable;
	eth_init.ETH_AddressAlignedBeats = ETH_AddressAlignedBeats_Enable;
	eth_init.ETH_FixedBurst = ETH_FixedBurst_Enable;
	eth_init.ETH_RxDMABurstLength = ETH_RxDMABurstLength_32Beat;
	eth_init.ETH_TxDMABurstLength = ETH_TxDMABurstLength_32Beat;
	eth_init.ETH_DMAArbitration = ETH_DMAArbitration_RoundRobin_RxTx_2_1;

	uint32_t tmpreg = 0;
	static uint16_t reg_val = 0;

	tmpreg = ETH->MACMIIAR;
	tmpreg &= MACMIIAR_CR_MASK;

	/* Selection logic based on SystemCoreClock (HCLK) */
	if (SystemCoreClock >= 150000000) {
		tmpreg |=
			ETH_MACMIIAR_CR_Div102; /* HCLK > 150 MHz (Overclock) */
	} else if (SystemCoreClock >= 100000000) {
		tmpreg |= ETH_MACMIIAR_CR_Div62; /* 100 MHz < HCLK <= 150 MHz */
	} else if (SystemCoreClock >= 60000000) {
		tmpreg |= ETH_MACMIIAR_CR_Div42; /* 60 MHz < HCLK <= 100 MHz */
	} else if (SystemCoreClock >= 35000000) {
		tmpreg |= ETH_MACMIIAR_CR_Div26; /* 35 MHz < HCLK <= 60 MHz */
	} else {
		tmpreg |= ETH_MACMIIAR_CR_Div16; /* HCLK <= 35 MHz */
	}

	ETH->MACMIIAR = (uint32_t)tmpreg;

	ETH_WritePHYRegister(PHY_ADDRESS, PHY_BCR, PHY_Reset);
	vTaskDelay(100 / portTICK_PERIOD_MS);

	/* Wait for PHY reset complete */
	timeout = 100;
	while (timeout > 0) {
		reg_val = ETH_ReadPHYRegister(PHY_ADDRESS, PHY_BCR);
		if ((reg_val & PHY_Reset) == 0)
			break;
		timeout--;
		vTaskDelay(10 / portTICK_PERIOD_MS);
	}
	if (timeout == 0)
		printf("[ETH] Warning: PHY reset timeout\r\n");

	/* Enable Auto-Negotiation */
	ETH_WritePHYRegister(PHY_ADDRESS, PHY_BCR, PHY_AutoNegotiation);

	/* Wait a bit for PHY to stabilize */
	vTaskDelay(100 / portTICK_PERIOD_MS);

	/* Check current link status (non-blocking) */
	reg_val = ETH_ReadPHYRegister(PHY_ADDRESS, PHY_BSR);
	//printf("[ETH] PHY BSR: 0x%04x\r\n", reg_val);

	if (reg_val & PHY_Linked_Status) {
		/* Link is up - wait for auto-negotiation if enabled */
		timeout = 50;
		while (timeout > 0) {
			reg_val = ETH_ReadPHYRegister(PHY_ADDRESS, PHY_BSR);
			if (reg_val & PHY_AutoNego_Complete)
				break;
			timeout--;
			vTaskDelay(100 / portTICK_PERIOD_MS);
		}
		if (timeout == 0)
			printf("[ETH] Warning: Auto-negotiation timeout\r\n");

		reg_val = ETH_ReadPHYRegister(PHY_ADDRESS, 0x10);
		printf("[ETH] PHY Status Register: 0x%04x\r\n", reg_val);

		if (reg_val & (1 << 2)) {
			eth_init.ETH_Mode = ETH_Mode_FullDuplex;
			printf("[ETH] Duplex Mode: Full Duplex\r\n");
		} else {
			eth_init.ETH_Mode = ETH_Mode_HalfDuplex;
			printf("[ETH] Duplex Mode: Half Duplex\r\n");
		}
		eth_init.ETH_Speed = ETH_Speed_10M;
		printf("[ETH] Link Speed: 10 Mbps\r\n");

		if (reg_val & (1 << 3))
			printf("[ETH] Loopback: Enabled\r\n");

		eth_led_link_set(0);
		link_status = 1;
		printf("[ETH] Link Status: UP\r\n");
	} else {
		/* Link is down */
		eth_init.ETH_Mode = ETH_Mode_FullDuplex;
		eth_init.ETH_Speed = ETH_Speed_10M;
		eth_led_link_set(1);
		link_status = 0;
		printf("[ETH] Link Status: DOWN (no cable?)\r\n");
	}

	tmpreg = ETH->MACCR;
	tmpreg &= MACCR_CLEAR_MASK;
	tmpreg |=
		(uint32_t)(eth_init.ETH_Watchdog | eth_init.ETH_Jabber |
			   eth_init.ETH_InterFrameGap |
			   eth_init.ETH_CarrierSense | eth_init.ETH_Speed |
			   eth_init.ETH_ReceiveOwn | eth_init.ETH_LoopbackMode |
			   eth_init.ETH_Mode | eth_init.ETH_ChecksumOffload |
			   eth_init.ETH_RetryTransmission |
			   eth_init.ETH_AutomaticPadCRCStrip |
			   eth_init.ETH_BackOffLimit |
			   eth_init.ETH_DeferralCheck);
	ETH->MACCR = (uint32_t)tmpreg;
#ifdef USE10BASE_T
	ETH->MACCR |= ETH_Internal_Pull_Up_Res_Enable;
#endif
	ETH->MACFFR = (uint32_t)(eth_init.ETH_ReceiveAll |
				 eth_init.ETH_SourceAddrFilter |
				 eth_init.ETH_PassControlFrames |
				 eth_init.ETH_BroadcastFramesReception |
				 eth_init.ETH_DestinationAddrFilter |
				 eth_init.ETH_PromiscuousMode |
				 eth_init.ETH_MulticastFramesFilter |
				 eth_init.ETH_UnicastFramesFilter);

	ETH->MACHTHR = (uint32_t)eth_init.ETH_HashTableHigh;
	ETH->MACHTLR = (uint32_t)eth_init.ETH_HashTableLow;

	tmpreg = ETH->MACFCR;
	tmpreg &= MACFCR_CLEAR_MASK;
	tmpreg |= (uint32_t)((eth_init.ETH_PauseTime << 16) |
			     eth_init.ETH_ZeroQuantaPause |
			     eth_init.ETH_PauseLowThreshold |
			     eth_init.ETH_UnicastPauseFrameDetect |
			     eth_init.ETH_ReceiveFlowControl |
			     eth_init.ETH_TransmitFlowControl);
	ETH->MACFCR = (uint32_t)tmpreg;

	ETH->MACVLANTR = (uint32_t)(eth_init.ETH_VLANTagComparison |
				    eth_init.ETH_VLANTagIdentifier);

	tmpreg = ETH->DMAOMR;
	tmpreg &= DMAOMR_CLEAR_MASK;
	tmpreg |= (uint32_t)(eth_init.ETH_DropTCPIPChecksumErrorFrame |
			     eth_init.ETH_ReceiveStoreForward |
			     eth_init.ETH_FlushReceivedFrame |
			     eth_init.ETH_TransmitStoreForward |
			     eth_init.ETH_TransmitThresholdControl |
			     eth_init.ETH_ForwardErrorFrames |
			     eth_init.ETH_ForwardUndersizedGoodFrames |
			     eth_init.ETH_ReceiveThresholdControl |
			     eth_init.ETH_SecondFrameOperate);
	ETH->DMAOMR = (uint32_t)tmpreg;

	ETH->DMABMR = (uint32_t)(eth_init.ETH_AddressAlignedBeats |
				 eth_init.ETH_FixedBurst |
				 eth_init.ETH_RxDMABurstLength |
				 eth_init.ETH_TxDMABurstLength |
				 (eth_init.ETH_DescriptorSkipLength << 2) |
				 eth_init.ETH_DMAArbitration | ETH_DMABMR_USP);

	ETH_DMAITConfig(ETH_DMA_IT_NIS | ETH_DMA_IT_R | ETH_DMA_IT_T, ENABLE);

	NVIC_EnableIRQ(ETH_IRQn);
	ETH_DMATxDescChainInit(dma_tx_desc_tab, &tx_buff[0][0], ETH_TXBUFNB);
#ifdef CONFIG_ETH_ZERO_COPY
	eth_rx_zc_init();
	/* Need to set DMARxDescToGet for ZC */
	DMARxDescToGet = dma_rx_desc_tab;
#else
	ETH_DMARxDescChainInit(dma_rx_desc_tab, &rx_buff[0][0], ETH_RXBUFNB);
#endif
	ETH_Start();

	printf("[ETH] MAC Address: %02X:%02X:%02X:%02X:%02X:%02X\r\n", mac[0],
	       mac[1], mac[2], mac[3], mac[4], mac[5]);
	printf("[ETH] Ethernet driver initialized successfully\r\n");
	printf("[ETH] ==============================================\r\n");
}

#ifdef CONFIG_ETH_ZERO_COPY
void eth_rx_zc_init(void)
{
	int i;
	struct pbuf *p;

	for (i = 0; i < ETH_RXBUFNB; i++) {
		p = pbuf_alloc(PBUF_RAW, PBUF_POOL_BUFSIZE, PBUF_POOL);
		if (p == NULL) {
			printf("[ETH] ZC Init: OOM!\r\n");
			/* Handle error: Break or continue? */
			/* Loop to allocate? */
			return;
		}
		/* Check alignment */
		if (((uint32_t)p->payload) & 3) {
			printf("[ETH] ZC Error: PBUF payload not aligned: 0x%08x\r\n",
			       (uint32_t)p->payload);
		}

		rx_pbufs[i] = p;
		dma_rx_desc_tab[i].Buffer1Addr = (uint32_t)p->payload;
		dma_rx_desc_tab[i].Status = ETH_DMARxDesc_OWN; /* Own by DMA */
		dma_rx_desc_tab[i].ControlBufferSize =
			ETH_DMARxDesc_RCH | (uint32_t)ETH_MAX_PACKET_SIZE;
		dma_rx_desc_tab[i].Buffer2NextDescAddr =
			(uint32_t)&dma_rx_desc_tab[i + 1];
		if (i == ETH_RXBUFNB - 1) {
			dma_rx_desc_tab[i].Buffer2NextDescAddr =
				(uint32_t)&dma_rx_desc_tab[0];
		}
	}
	/* Set Receive Descriptor List Address Register */
	ETH->DMARDLAR = (uint32_t)dma_rx_desc_tab;

	printf("[ETH] ZeroCopy: Initialized %d descriptors. DMARDLAR=0x%08x\r\n",
	       ETH_RXBUFNB, ETH->DMARDLAR);
}
#endif

void ETH_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));

/*
 * ETH_IRQHandler - Ethernet interrupt handler
 *
 * Only signals the RX semaphore; actual packet processing is deferred
 * to the network task to avoid heavy work in interrupt context.
 */
void ETH_IRQHandler(void)
{
	BaseType_t xHigherPriorityTaskWoken = pdFALSE;

	if (ETH->DMASR & ETH_DMA_IT_R) {
		ETH_DMAClearITPendingBit(ETH_DMA_IT_R);
		if (eth_rx_semaphore)
			xSemaphoreGiveFromISR(eth_rx_semaphore,
					      &xHigherPriorityTaskWoken);
	}
	if (ETH->DMASR & ETH_DMA_IT_T)
		ETH_DMAClearITPendingBit(ETH_DMA_IT_T);

	ETH_DMAClearITPendingBit(ETH_DMA_IT_NIS);
	portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

/*
 * ch30x_rng_generate - Generate random number using hardware RNG
 *
 * Return: 32-bit random number
 */
uint32_t ch30x_rng_generate(void)
{
	while (1) {
		if (RNG_GetFlagStatus(RNG_FLAG_DRDY) == SET)
			break;
		if (RNG_GetFlagStatus(RNG_FLAG_CECS) == SET) {
			RNG_ClearFlag(RNG_FLAG_CECS);
			vTaskDelay(1 / portTICK_PERIOD_MS);
		}
		if (RNG_GetFlagStatus(RNG_FLAG_SECS) == SET) {
			RNG_ClearFlag(RNG_FLAG_SECS);
			RNG_Cmd(DISABLE);
			vTaskDelay(1 / portTICK_PERIOD_MS);
			RNG_Cmd(ENABLE);
			vTaskDelay(1 / portTICK_PERIOD_MS);
		}
	}
	return RNG_GetRandomNumber();
}

/*
 * eth_rx_pkt_chain_mode - Receive packet in chain mode
 *
 * Return: frame structure with received data
 */
struct eth_frame eth_rx_pkt_chain_mode(void)
{
	u32 frame_len = 0;
	struct eth_frame frame = { 0, 0 };

	if ((DMARxDescToGet->Status & ETH_DMARxDesc_OWN) != (u32)RESET) {
		frame.length = ETH_ERROR;
		if ((ETH->DMASR & ETH_DMASR_RBUS) != (u32)RESET) {
			ETH->DMASR = ETH_DMASR_RBUS;
			ETH->DMARPDR = 0;
		}
		//printf("[ETH] Error: ETH_DMARxDesc_OWN.\r\n");
		return frame;
	}

	if (((DMARxDescToGet->Status & ETH_DMARxDesc_ES) == (u32)RESET) &&
	    ((DMARxDescToGet->Status & ETH_DMARxDesc_LS) != (u32)RESET) &&
	    ((DMARxDescToGet->Status & ETH_DMARxDesc_FS) != (u32)RESET)) {
		frame_len = ((DMARxDescToGet->Status & ETH_DMARxDesc_FL) >>
			     ETH_DMARXDESC_FRAME_LENGTH_SHIFT) -
			    4;
		frame.buffer = DMARxDescToGet->Buffer1Addr;
	} else {
		frame_len = ETH_ERROR;
		printf("[ETH] Error: recv error frame, status: 0x%08x.\r\n",
		       DMARxDescToGet->Status);
	}
	DMARxDescToGet->Status |= ETH_DMARxDesc_OWN;
	frame.length = frame_len;
	frame.descriptor = DMARxDescToGet;

	DMARxDescToGet =
		(ETH_DMADESCTypeDef *)(DMARxDescToGet->Buffer2NextDescAddr);
	return frame;
}

#ifdef CONFIG_ETH_ZERO_COPY
struct pbuf *eth_rx_pkt_zc(void)
{
	struct pbuf *p = NULL;
	struct pbuf *new_p = NULL;
	uint32_t index = DMARxDescToGet - dma_rx_desc_tab;

	if (index >= ETH_RXBUFNB) {
		/* Should not happen */
		return NULL;
	}

	if ((DMARxDescToGet->Status & ETH_DMARxDesc_OWN) != (u32)RESET) {
		if ((ETH->DMASR & ETH_DMASR_RBUS) != (u32)RESET) {
			/* Receive Buffer Unavailable, resume DMA */
			ETH->DMASR = ETH_DMASR_RBUS;
			ETH->DMARPDR = 0;
		}
		return NULL;
	}

	if (!(((DMARxDescToGet->Status & ETH_DMARxDesc_ES) == (u32)RESET) &&
	      ((DMARxDescToGet->Status & ETH_DMARxDesc_LS) != (u32)RESET) &&
	      ((DMARxDescToGet->Status & ETH_DMARxDesc_FS) != (u32)RESET))) {
		/* Error Frame */
		// printf("Error: recv error frame, status: 0x%08x.\r\n", DMARxDescToGet->Status);
		/* Drop and reuse current pbuf */
		DMARxDescToGet->Status |= ETH_DMARxDesc_OWN;
		DMARxDescToGet =
			(ETH_DMADESCTypeDef *)(DMARxDescToGet
						       ->Buffer2NextDescAddr);
		return NULL;
	}

	/* Get packet length (minus CRC) */
	u32 frame_len = ((DMARxDescToGet->Status & ETH_DMARxDesc_FL) >>
			 ETH_DMARXDESC_FRAME_LENGTH_SHIFT) -
			4;

	/* Allocate new pbuf for the descriptor */
	new_p = pbuf_alloc(PBUF_RAW, PBUF_POOL_BUFSIZE, PBUF_POOL);
	if (new_p == NULL) {
		/*
		 * No free pbuf — leave the descriptor owned by DMA so the
		 * frame stays in the ring.  Do NOT advance DMARxDescToGet;
		 * the caller will retry after TCP frees some pbufs.
		 */
		DMARxDescToGet->Status = ETH_DMARxDesc_OWN;
		return NULL;
	}

	/* Get the old pbuf */
	p = rx_pbufs[index];
	//printf("[ETH] ZC: Recv p=0x%p ref=%d index=%d\r\n", p, p->ref, index);

	/* Update descriptor with new pbuf payload */
	rx_pbufs[index] = new_p;
	DMARxDescToGet->Buffer1Addr = (uint32_t)new_p->payload;
	DMARxDescToGet->Status = ETH_DMARxDesc_OWN;

	/* Prepare the old pbuf to return */
	p->len = frame_len;
	p->tot_len = frame_len;
	/* Ensure next is NULL */
	p->next = NULL;
	/* Invalidate cache if needed (M7), but not for CH32V307 (no D-Cache usually enabled/coherent) */

	DMARxDescToGet =
		(ETH_DMADESCTypeDef *)(DMARxDescToGet->Buffer2NextDescAddr);

	return p;
}
#endif

/*
 * eth_tx_pkt_chain_mode - Send packet in chain mode
 * @frame_len: frame length
 *
 * Return: ETH_SUCCESS or ETH_ERROR
 */
uint32_t eth_tx_pkt_chain_mode(u16 frame_len)
{
	if ((DMATxDescToSet->Status & ETH_DMATxDesc_OWN) != (u32)RESET)
		return ETH_ERROR;

	DMATxDescToSet->ControlBufferSize = (frame_len & ETH_DMATxDesc_TBS1);
#ifdef CONFIG_ETH_CHECKSUM_BY_HARDWARE
	DMATxDescToSet->Status |= ETH_DMATxDesc_LS | ETH_DMATxDesc_FS |
				  ETH_DMATxDesc_CIC_TCPUDPICMP_Full;
#else
	DMATxDescToSet->Status |= ETH_DMATxDesc_LS | ETH_DMATxDesc_FS;
#endif
	DMATxDescToSet->Status |= ETH_DMATxDesc_OWN;

	if ((ETH->DMASR & ETH_DMASR_TBUS) != (u32)RESET) {
		ETH->DMASR = ETH_DMASR_TBUS;
		ETH->DMATPDR = 0;
	}

	/* Mark data activity for LED */
	data_activity = 1;

	DMATxDescToSet =
		(ETH_DMADESCTypeDef *)(DMATxDescToSet->Buffer2NextDescAddr);
	return ETH_SUCCESS;
}

/*
 * phy_ctrl_pin_init - Initialize PHY interrupt GPIO
 */
void phy_ctrl_pin_init(void)
{
	GPIO_InitTypeDef gpio_init;
	EXTI_InitTypeDef exti_init;
	NVIC_InitTypeDef nvic_init;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO | RCC_APB2Periph_GPIOB,
			       ENABLE);

	gpio_init.GPIO_Pin = GPIO_Pin_15;
	gpio_init.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOB, &gpio_init);

	GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource15);
	exti_init.EXTI_Line = EXTI_Line15;
	exti_init.EXTI_Mode = EXTI_Mode_Interrupt;
	exti_init.EXTI_Trigger = EXTI_Trigger_Falling;
	exti_init.EXTI_LineCmd = ENABLE;
	EXTI_Init(&exti_init);

	nvic_init.NVIC_IRQChannel = EXTI15_10_IRQn;
	nvic_init.NVIC_IRQChannelPreemptionPriority = 1;
	nvic_init.NVIC_IRQChannelSubPriority = 2;
	nvic_init.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&nvic_init);
	NVIC_EnableIRQ(EXTI15_10_IRQn);
}

/*
 * rgmii_pin_init - Initialize RGMII GPIO
 */
void rgmii_pin_init(void)
{
	GPIO_InitTypeDef gpio_init;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
				       RCC_APB2Periph_GPIOC,
			       ENABLE);
	GPIOB->CFGHR &= ~(0xff << 16);
	GPIOB->CFGHR |= (0xbb << 16);
	GPIOB->CFGLR &= ~(0xff << 4);

	gpio_output(GPIOA, GPIO_Pin_2);
	gpio_output(GPIOA, GPIO_Pin_3);
	gpio_output(GPIOA, GPIO_Pin_7);
	gpio_output(GPIOC, GPIO_Pin_4);
	gpio_output(GPIOC, GPIO_Pin_5);
	gpio_output(GPIOB, GPIO_Pin_0);

	gpio_input(GPIOC, GPIO_Pin_0);
	gpio_input(GPIOC, GPIO_Pin_1);
	gpio_input(GPIOC, GPIO_Pin_2);
	gpio_input(GPIOC, GPIO_Pin_3);
	gpio_input(GPIOA, GPIO_Pin_0);
	gpio_input(GPIOA, GPIO_Pin_1);

	gpio_input(GPIOB, GPIO_Pin_1); /* 125m in */
}

#ifdef USE_FAST_MAC
#ifdef USE_RMII
/*
 * rmii_pin_init - Initialize RMII GPIO
 */
void rmii_pin_init(void)
{
	GPIO_InitTypeDef gpio_init;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
				       RCC_APB2Periph_GPIOC,
			       ENABLE);

	gpio_output(GPIOA, GPIO_Pin_2); /* MDC */
	gpio_output(GPIOC, GPIO_Pin_1); /* MDIO */

	gpio_input(GPIOC, GPIO_Pin_3); /* txclk */
	gpio_output(GPIOB, GPIO_Pin_11); /* txen */
	gpio_output(GPIOB, GPIO_Pin_12); /* txd0 */
	gpio_output(GPIOB, GPIO_Pin_13); /* txd1 */
	gpio_output(GPIOC, GPIO_Pin_2); /* txd2 */
	gpio_output(GPIOB, GPIO_Pin_8); /* txd3 */

	gpio_input(GPIOA, GPIO_Pin_1); /* PA1 RXC */
	gpio_input(GPIOA, GPIO_Pin_7); /* PA7 RXDV */
	gpio_input(GPIOC, GPIO_Pin_4); /* RXD0 */
	gpio_input(GPIOC, GPIO_Pin_5); /* RXD1 */
	gpio_input(GPIOB, GPIO_Pin_0); /* RXD2 */
	gpio_input(GPIOB, GPIO_Pin_1); /* RXD3 */
	gpio_input(GPIOB, GPIO_Pin_10); /* RXER */

	gpio_output(GPIOA, GPIO_Pin_0);
	gpio_output(GPIOA, GPIO_Pin_3);
}

#else /* USE_RMII */

/*
 * feth_pin_init - Initialize MII GPIO
 */
void mii_pin_init(void)
{
	GPIO_InitTypeDef gpio_init;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
				       RCC_APB2Periph_GPIOC |
				       RCC_APB2Periph_AFIO,
			       ENABLE);
	GPIO_ETH_MediaInterfaceConfig(GPIO_ETH_MediaInterface_MII);
	gpio_output(GPIOA, GPIO_Pin_2); /* MDC */
	gpio_output(GPIOC, GPIO_Pin_1); /* MDIO */

	gpio_output(GPIOB, GPIO_Pin_11); /* txen */
	gpio_output(GPIOB, GPIO_Pin_12); /* txd0 */
	gpio_output(GPIOB, GPIO_Pin_13); /* txd1 */

	gpio_input(GPIOA, GPIO_Pin_1); /* PA1 REFCLK */
	gpio_input(GPIOA, GPIO_Pin_7); /* PA7 CRSDV */
	gpio_input(GPIOC, GPIO_Pin_4); /* RXD0 */
	gpio_input(GPIOC, GPIO_Pin_5); /* RXD1 */
}
#endif /* USE_RMII */
#endif /* USE_FAST_MAC */

/*
 * eth_get_mac_addr - Get MAC address from chip ID
 * @p: pointer to 6-byte MAC address buffer
 */
void eth_get_mac_addr(uint8_t *p)
{
	uint8_t i;
	uint8_t *macaddr = (uint8_t *)(ROM_CFG_USERADR_ID + 5);

#ifdef CONFIG_ETH_MAC_USE_PRODUCT_INFO
	/* Check Product Info first */
	if (g_product_info.magic == SYS_PRODUCT_INFO_MAGIC) {
		/* Check if MAC is not empty */
		int valid = 0;
		for (i = 0; i < 6; i++) {
			if (g_product_info.macaddr[i] != 0)
				valid = 1;
		}
		if (valid) {
			memcpy(p, g_product_info.macaddr, 6);
			return;
		}
	}
#endif

	for (i = 0; i < 6; i++) {
		*p = *macaddr;
		p++;
		macaddr--;
	}
}

/*
 * eth_query_phy_status - Query PHY status (generic version)
 */
void eth_query_phy_status(void)
{
	uint16_t phy_stat;
	static uint8_t last_link_sta;

	if (QUERY_STAT_FLAG) {
		last_query_phy_time = local_time / 1000;
		phy_stat = ETH_ReadPHYRegister(PHY_ADDRESS, PHY_BSR);
		if (phy_stat != 0xffff) {
			if (phy_stat & PHY_Linked_Status) {
				if (last_link_sta == 0) {
					uint16_t phy_bcr, phy_anlpar;

					link_status = 1;
					last_link_sta = 1;
					eth_led_link_set(0);

					/* Ensure Page 0 */
					ETH_WritePHYRegister(PHY_ADDRESS, 0x1F,
							     0);

					/* Read BCR to check if AN is enabled */
					phy_bcr = ETH_ReadPHYRegister(
						PHY_ADDRESS, PHY_BCR);

					if (phy_bcr & PHY_AutoNegotiation) {
						/* Wait for AN complete */
						int timeout = 100;
						while (!(ETH_ReadPHYRegister(
								 PHY_ADDRESS,
								 PHY_BSR) &
							 0x0020) &&
						       timeout--) {
							vTaskDelay(
								10 /
								portTICK_PERIOD_MS);
						}
					}

					phy_anlpar = ETH_ReadPHYRegister(
						PHY_ADDRESS, PHY_ANLPAR);

					if (phy_bcr & PHY_AutoNegotiation) {
						if ((phy_anlpar & (1 << 8)) ||
						    (phy_anlpar & (1 << 6))) {
							link_duplex = 1;
							ETH->MACCR |=
								ETH_Mode_FullDuplex;
						} else {
							link_duplex = 0;
							ETH->MACCR &=
								~ETH_Mode_FullDuplex;
						}

#ifdef USE10BASE_T
						/* Force 10M for Internal 10M PHY */
						link_speed = 0;
						ETH->MACCR &=
							~(ETH_Speed_100M |
							  ETH_Speed_1000M);
#else
						if ((phy_anlpar & (1 << 8)) ||
						    (phy_anlpar & (1 << 7))) {
							link_speed = 1;
							ETH->MACCR &= ~(
								ETH_Speed_100M |
								ETH_Speed_1000M);
							ETH->MACCR |=
								ETH_Speed_100M;
						} else {
							link_speed = 0;
							ETH->MACCR &= ~(
								ETH_Speed_100M |
								ETH_Speed_1000M);
						}
#endif
					} else {
						/* Manual */
						link_speed =
							(phy_bcr & (1 << 13)) ?
								1 :
								0;
						link_duplex =
							(phy_bcr & (1 << 8)) ?
								1 :
								0;

						if (link_speed) {
							ETH->MACCR |=
								ETH_Speed_100M;
						} else {
							ETH->MACCR &= ~(
								ETH_Speed_100M |
								ETH_Speed_1000M);
						}

						if (link_duplex) {
							ETH->MACCR |=
								ETH_Mode_FullDuplex;
						} else {
							ETH->MACCR &=
								~ETH_Mode_FullDuplex;
						}
					}

					printf("[ETH] Link up: %dMbps %s Duplex\r\n",
					       link_speed ? 100 : 10,
					       link_duplex ? "Full" : "Half");
				}
			} else {
				if (last_link_sta == 1) {
					link_status = 0;
					last_link_sta = 0;
					printf("[ETH] Link down\r\n");
					eth_led_link_set(1);
				}
			}
		}
	}
}

/*
 * eth_main_task - Main task for link management (generic version)
 */
void eth_main_task(void)
{
	eth_query_phy_status();

	/* Handle data activity LED blinking */
	if (data_activity) {
		data_activity = 0;
		eth_led_data_set(0); /* Turn on LED */
		led_blink_counter = 5; /* Keep on for ~50ms (5 x 10ms) */
	} else if (led_blink_counter > 0) {
		led_blink_counter--;
		if (led_blink_counter == 0)
			eth_led_data_set(1); /* Turn off LED */
	}
}

/*
 * eth_rx_thread - Ethernet RX packet processing loop
 * @netif: the LwIP netif bound to this Ethernet port
 *
 * Creates the RX semaphore, then loops forever waiting for the ETH RX
 * interrupt signal and feeding received frames into the LwIP stack.
 * This function never returns.
 */
void eth_rx_thread(struct netif *netif)
{
	eth_rx_semaphore = xSemaphoreCreateBinary();
	if (eth_rx_semaphore == NULL) {
		printf("[ETH] Error: RX semaphore create failed\r\n");
		for (;;)
			vTaskDelay(pdMS_TO_TICKS(1000));
	}

	while (1) {
		xSemaphoreTake(eth_rx_semaphore, portMAX_DELAY);
		ethernetif_input(netif);
		while (xSemaphoreTake(eth_rx_semaphore, 0) == pdTRUE)
			ethernetif_input(netif);
	}
}

struct eth_link_change_ctx {
	struct netif *netif;
	struct netif *main_netif;
	uint8_t link_up;
	uint8_t use_dhcp;
	SemaphoreHandle_t done;
};

static void eth_apply_link_change_tcpip(void *arg)
{
	struct eth_link_change_ctx *ctx = (struct eth_link_change_ctx *)arg;

	if (ctx->link_up) {
		netif_set_link_up(ctx->netif);
#ifdef CONFIG_LWIP_DHCP
		if (ctx->use_dhcp)
			dhcp_start(ctx->main_netif);
#endif
	} else {
		netif_set_link_down(ctx->netif);
#ifdef CONFIG_LWIP_DHCP
		if (ctx->use_dhcp)
			dhcp_stop(ctx->main_netif);
#endif
	}

	if (ctx->done)
		xSemaphoreGive(ctx->done);
}

/*
 * eth_link_status_thread - PHY link polling, DHCP and LED management
 * @netif:      the LwIP netif bound to this Ethernet port
 * @main_netif: the main netif used for DHCP (may differ when bridging)
 * @use_dhcp:   non-zero to run DHCP on link up/down transitions
 *
 * Periodically polls PHY link status and drives DHCP start/stop,
 * link LED, and IP-address printing.  This function never returns.
 */
void eth_link_status_thread(struct netif *netif, struct netif *main_netif,
			    int use_dhcp)
{
	SemaphoreHandle_t link_sem = xSemaphoreCreateBinary();
	struct {
		uint8_t last_link_state : 1;
		uint8_t dhcp_ip_printed : 1;
	} flags = { 0 };
	struct eth_link_change_ctx link_ctx = {
		.netif = netif,
		.main_netif = main_netif,
		.use_dhcp = use_dhcp ? 1 : 0,
		.done = link_sem,
	};

	if (link_sem == NULL) {
		printf("[ETH] Error: link semaphore create failed\r\n");
		for (;;)
			vTaskDelay(pdMS_TO_TICKS(1000));
	}

	while (1) {
		vTaskDelay(pdMS_TO_TICKS(500));

		eth_time_isr(500);
		eth_main_task();

		if (link_status != flags.last_link_state) {
			err_t cb_err;
			BaseType_t sem_ok;

			/* Clear stale completion token before submitting new callback. */
			(void)xSemaphoreTake(link_sem, 0);

			link_ctx.link_up = link_status ? 1 : 0;
			cb_err = tcpip_callback(eth_apply_link_change_tcpip,
						&link_ctx);
			if (cb_err != ERR_OK) {
				printf("[ETH] Warning: tcpip_callback failed: %d\r\n",
				       (int)cb_err);
				continue;
			}

			sem_ok = xSemaphoreTake(link_sem, pdMS_TO_TICKS(1000));
			if (sem_ok != pdTRUE) {
				printf("[ETH] Warning: link apply timeout\r\n");
				continue;
			}

			/* Update local state only after link change is applied. */
			flags.last_link_state = link_status;
			if (link_status) {
				printf("[ETH] Network link is UP\r\n");
				eth_led_link_set(0);
				flags.dhcp_ip_printed = 0;
			} else {
				printf("[ETH] Network link is DOWN\r\n");
				eth_led_link_set(1);
				flags.dhcp_ip_printed = 0;
			}
		}

		if (netif_is_link_up(main_netif) &&
		    !ip_addr_isany(netif_ip4_addr(main_netif))) {
			if (!flags.dhcp_ip_printed) {
				printf("[ETH] IP: %d.%d.%d.%d\r\n",
				       ip4_addr1(netif_ip4_addr(main_netif)),
				       ip4_addr2(netif_ip4_addr(main_netif)),
				       ip4_addr3(netif_ip4_addr(main_netif)),
				       ip4_addr4(netif_ip4_addr(main_netif)));
				printf("[ETH] Netmask: %d.%d.%d.%d\r\n",
				       ip4_addr1(netif_ip4_netmask(main_netif)),
				       ip4_addr2(netif_ip4_netmask(main_netif)),
				       ip4_addr3(netif_ip4_netmask(main_netif)),
				       ip4_addr4(netif_ip4_netmask(main_netif)));
				printf("[ETH] Gateway: %d.%d.%d.%d\r\n",
				       ip4_addr1(netif_ip4_gw(main_netif)),
				       ip4_addr2(netif_ip4_gw(main_netif)),
				       ip4_addr3(netif_ip4_gw(main_netif)),
				       ip4_addr4(netif_ip4_gw(main_netif)));
#ifdef CONFIG_LWIP_DNS
				for (int i = 0; i < DNS_MAX_SERVERS; i++) {
					const ip_addr_t *d = dns_getserver(i);
					if (!ip_addr_isany(d))
						printf("[ETH] DNS%d: %d.%d.%d.%d\r\n",
						       i + 1,
						       ip4_addr1(ip_2_ip4(d)),
						       ip4_addr2(ip_2_ip4(d)),
						       ip4_addr3(ip_2_ip4(d)),
						       ip4_addr4(ip_2_ip4(d)));
				}
#endif
				flags.dhcp_ip_printed = 1;
			}
		} else {
			flags.dhcp_ip_printed = 0;
		}
	}
}
