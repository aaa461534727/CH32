/*
 * USB Host Network - LwIP Glue Layer
 *
 * Provides usbh_rtl8152_run/stop/eth_input that the CherryUSB driver
 * calls back into.  We create a LwIP netif, feed received frames to
 * LwIP, and forward outgoing frames to the USB driver.
 *
 * Copyright (c) 2026 OraySZ. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/mem.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/etharp.h"
#include "lwip/tcpip.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"

#include "usbh_core.h"

#include "FreeRTOS.h"
#include "task.h"

/* ------------------------------------------------------------------ */
/* RTL8152/8153 USB Ethernet                                          */
/* ------------------------------------------------------------------ */
#ifdef CONFIG_USB_HOST_RTL8152
#include "usbh_rtl8152.h"

static struct netif g_usb_eth_netif;
static struct usbh_rtl8152 *g_rtl8152_class;

/* ---------- LwIP netif callbacks ---------- */

static err_t usbh_rtl8152_linkoutput(struct netif *netif, struct pbuf *p)
{
	uint8_t *txbuf;
	uint16_t total_len;

	(void)netif;

	if (!g_rtl8152_class)
		return ERR_IF;

	txbuf = usbh_rtl8152_get_eth_txbuf();
	if (!txbuf)
		return ERR_MEM;

	total_len = pbuf_copy_partial(p, txbuf, p->tot_len, 0);
	if (total_len == 0)
		return ERR_BUF;

	int ret = usbh_rtl8152_eth_output(total_len);
	return (ret < 0) ? ERR_IF : ERR_OK;
}

static err_t usbh_rtl8152_netif_init(struct netif *netif)
{
	netif->name[0] = 'u';
	netif->name[1] = '0';
	netif->output = etharp_output;
	netif->linkoutput = usbh_rtl8152_linkoutput;
	netif->hwaddr_len = 6;
	netif->mtu = 1500;
	netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
		       NETIF_FLAG_ETHERNET | NETIF_FLAG_IGMP;
	return ERR_OK;
}

/* ---------- RX callback (called from usbh_rtl8152_rx_thread) ---------- */

void usbh_rtl8152_eth_input(uint8_t *buf, uint32_t buflen)
{
	struct pbuf *p;

	if (buflen == 0 || !g_usb_eth_netif.input)
		return;

	p = pbuf_alloc(PBUF_RAW, (u16_t)buflen, PBUF_POOL);
	if (p == NULL) {
		USB_LOG_ERR("USB-ETH: pbuf_alloc failed (%lu bytes)\r\n",
			    (unsigned long)buflen);
		return;
	}

	pbuf_take(p, buf, (u16_t)buflen);

	if (g_usb_eth_netif.input(p, &g_usb_eth_netif) != ERR_OK) {
		pbuf_free(p);
	}
}

/* ---------- Run / Stop (called by CherryUSB driver) ---------- */

static void usbh_rtl8152_run_tcpip_cb(void *ctx)
{
	struct usbh_rtl8152 *rtl8152_class = (struct usbh_rtl8152 *)ctx;
	ip4_addr_t ip = { 0 }, mask = { 0 }, gw = { 0 };

	/* Add LwIP netif for USB Ethernet */
	netif_add(&g_usb_eth_netif, &ip, &mask, &gw, NULL,
		  usbh_rtl8152_netif_init, &tcpip_input);

	/* Set MAC address */
	memcpy(g_usb_eth_netif.hwaddr, rtl8152_class->mac, 6);

	netif_set_up(&g_usb_eth_netif);
	netif_set_link_up(&g_usb_eth_netif);

#if LWIP_DHCP
	printf("[USB-ETH] Starting DHCP on u0...\r\n");
	dhcp_start(&g_usb_eth_netif);
#endif
}

void usbh_rtl8152_run(struct usbh_rtl8152 *rtl8152_class)
{
	g_rtl8152_class = rtl8152_class;

	printf("[USB-ETH] RTL8152/8153 connected, MAC: "
	       "%02x:%02x:%02x:%02x:%02x:%02x\r\n",
	       rtl8152_class->mac[0], rtl8152_class->mac[1],
	       rtl8152_class->mac[2], rtl8152_class->mac[3],
	       rtl8152_class->mac[4], rtl8152_class->mac[5]);

	/* Executing LwIP APIs in TCPIP thread context to avoid memory corruption! */
	tcpip_callback(usbh_rtl8152_run_tcpip_cb, rtl8152_class);

	/* Start RX thread */
	usb_osal_thread_create("usbh_rtl_rx", 2048, CONFIG_USBHOST_PSC_PRIO,
			       usbh_rtl8152_rx_thread, NULL);

	printf("[USB-ETH] RTL8152/8153 interface up\r\n");
}

static void usbh_rtl8152_stop_tcpip_cb(void *ctx)
{
	(void)ctx;
#if LWIP_DHCP
	dhcp_stop(&g_usb_eth_netif);
#endif
	netif_set_link_down(&g_usb_eth_netif);
	netif_set_down(&g_usb_eth_netif);
	netif_remove(&g_usb_eth_netif);
}

void usbh_rtl8152_stop(struct usbh_rtl8152 *rtl8152_class)
{
	(void)rtl8152_class;

	printf("[USB-ETH] RTL8152/8153 disconnected\r\n");

	/* Executing LwIP APIs in TCPIP thread context to avoid memory corruption! */
	tcpip_callback(usbh_rtl8152_stop_tcpip_cb, NULL);

	g_rtl8152_class = NULL;
}

#endif /* CONFIG_USB_HOST_RTL8152 */
