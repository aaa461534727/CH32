/* SPDX-License-Identifier: GPL-2.0 */
/*
 * CH32V30x Ethernet Driver
 *
 * Copyright (c) 2024 OrayOS Project
 */

#ifndef _ETH_DRIVER_H
#define _ETH_DRIVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "ch32v30x_eth.h"
#include "ch32v30x_exti.h"
#include "ch32v30x_rng.h"

extern void *eth_rx_semaphore;

/*
 * Ethernet buffer configuration from Kconfig
 * Fallback to defaults if Kconfig not available
 */
#ifdef CONFIG_ETH_RX_BUF_NUM
#define ETH_RXBUFNB CONFIG_ETH_RX_BUF_NUM
#else
#define ETH_RXBUFNB 4
#endif

#ifdef CONFIG_ETH_TX_BUF_NUM
#define ETH_TXBUFNB CONFIG_ETH_TX_BUF_NUM
#else
#define ETH_TXBUFNB 2
#endif

#ifdef CONFIG_ETH_RX_BUF_SIZE
#define ETH_RX_BUF_SIZE CONFIG_ETH_RX_BUF_SIZE
#else
#define ETH_RX_BUF_SIZE 1524
#endif

#ifdef CONFIG_ETH_TX_BUF_SIZE
#define ETH_TX_BUF_SIZE CONFIG_ETH_TX_BUF_SIZE
#else
#define ETH_TX_BUF_SIZE 1524
#endif

/* DMA descriptor chain mode */
#define USE_CHAIN_STRUCT 1

/* PHY Address */
#define PHY_ADDRESS 0x01

/* ROM Chip ID location */
#define ROM_CFG_USERADR_ID 0x1FFFF7E8

/* PHY Link status */
#define PHY_LINK_TASK_PERIOD 50

/* ETH Error/Success codes */
#ifndef ETH_ERROR
#define ETH_ERROR ((uint32_t)0)
#endif

#ifndef ETH_SUCCESS
#define ETH_SUCCESS ((uint32_t)1)
#endif

/* Frame structure for RX/TX */
struct eth_frame {
	void *next;
	u32 length;
	u32 buffer;
	ETH_DMADESCTypeDef *descriptor;
};

/* DMA descriptors */
extern ETH_DMADESCTypeDef *DMATxDescToSet;
extern ETH_DMADESCTypeDef *DMARxDescToGet;

extern ETH_DMADESCTypeDef dma_rx_desc_tab[ETH_RXBUFNB];
extern ETH_DMADESCTypeDef dma_tx_desc_tab[ETH_TXBUFNB];

/* Global PHY link status */
extern volatile uint8_t link_status;
extern volatile uint8_t link_speed; /* 0=10M, 1=100M */
extern volatile uint8_t link_duplex; /* 0=half, 1=full */
extern uint32_t volatile local_time;

/* Core functions */
void eth_phy_init(void);
void eth_get_mac_addr(uint8_t *p);

/* TX/RX functions */
uint32_t eth_tx_pkt_chain_mode(u16 frame_len);
struct eth_frame eth_rx_pkt_chain_mode(void);
void mac_send(uint8_t *content_ptr, uint16_t content_len);

/* GPIO initialization functions */
void phy_ctrl_pin_init(void);
void geth_pin_init(void);
void feth_pin_init(void);

/* LED control */
void eth_led_gpio_init(void);
void eth_led_link_set(uint8_t on);
void eth_led_data_set(uint8_t on);

/* Time and task functions for link management */
void eth_time_isr(uint16_t period);
void eth_main_task(void);
void eth_query_phy_status(void);

struct pbuf; /* Forward declaration */
struct netif; /* Forward declaration */

#ifdef CONFIG_ETH_ZERO_COPY
struct pbuf *eth_rx_pkt_zc(void);
#endif

/* RX processing thread — never returns */
void eth_rx_thread(struct netif *netif);

/* Link status polling thread — never returns */
void eth_link_status_thread(struct netif *netif, struct netif *main_netif,
			    int use_dhcp);

/* PHY access functions */
uint16_t ETH_ReadPHYRegister(uint16_t PHYAddress, uint16_t PHYReg);
uint32_t ETH_WritePHYRegister(uint16_t PHYAddress, uint16_t PHYReg,
			      uint16_t PHYValue);

/* CH32V317 Internal 100M PHY specific functions */
#if defined(CONFIG_ETH_PHY_INTERNAL_100M)
void eth_set_clock_ch32v317(void);
void eth_rmii_pin_init_ch32v317(void);
void phy_func_init_ch32v317(void);
void eth_config_ch32v317(uint8_t *mac_addr);
void eth_init_ch32v317(uint8_t *mac_addr);
void eth_phy_link(void);
void eth_link_up_cfg(void);
void eth_link_down_cfg(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* _ETH_DRIVER_H */
