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
#include "lwip/ip4_addr.h"
#include "lwip/timeouts.h"

#include "usbh_core.h"
#include "network.h"
#include "nvram_api.h"

#if IP_NAT
#include "ip_nat_api.h"
#endif

#include "FreeRTOS.h"
#include "task.h"

/* ------------------------------------------------------------------ */
/* CDC-ECM USB Ethernet                                               */
/* ------------------------------------------------------------------ */
#ifdef CONFIG_USB_HOST_CDC_ECM
#include "usbh_cdc_ecm.h"

static struct netif g_usb_ecm_netif;
static struct usbh_cdc_ecm *g_ecm_class;

// static uint8_t g_ecm_peer_mac[6];
// static bool g_ecm_peer_mac_valid;

#if IP_NAT
static u8_t g_nat_retry_left;

static int usbh_cdc_ecm_nat_allowed(void)
{
	char work_mode[16];
	nvram_get_string("modem_work_mode", work_mode, sizeof(work_mode), "nic");
	return (strcmp(work_mode, "router") == 0) ? 1 : 0;
}

static int usbh_cdc_ecm_setup_nat_rule(void)
{
	struct netif *lan_if;
	ip_nat_entry_t entry;
	ip4_addr_t lan_ip;
	ip4_addr_t lan_mask;
	ip4_addr_t lan_net;
	err_t err;

	if (!usbh_cdc_ecm_nat_allowed()) {
		ip_nat_remove(&g_usb_ecm_netif);
		return 0;
	}

	lan_if = current_main_netif;
	if ((lan_if == NULL) || (lan_if == &g_usb_ecm_netif)) {
		lan_if = &lwip_eth_netif;
	}
	if ((lan_if == NULL) || (lan_if == &g_usb_ecm_netif)) {
		return 0;
	}

	lan_ip = *netif_ip4_addr(lan_if);
	lan_mask = *netif_ip4_netmask(lan_if);
	if (ip4_addr_isany_val(lan_ip) || ip4_addr_isany_val(lan_mask)) {
		return 0;
	}

	lan_net.addr = lan_ip.addr & lan_mask.addr;
	memset(&entry, 0, sizeof(entry));
	entry.in_if = lan_if;
	entry.out_if = &g_usb_ecm_netif;
	entry.source_net = lan_net;
	entry.source_netmask = lan_mask;
	IP4_ADDR(&entry.dest_net, 0, 0, 0, 0);
	IP4_ADDR(&entry.dest_netmask, 0, 0, 0, 0);

	ip_nat_remove(&g_usb_ecm_netif);
	err = ip_nat_add(&entry);
	if (err == ERR_OK) {
		printf("[USB-ECM] NAT rule added: %c%c%d -> %c%c%d\r\n",
		       lan_if->name[0], lan_if->name[1], lan_if->num,
		       g_usb_ecm_netif.name[0], g_usb_ecm_netif.name[1],
		       g_usb_ecm_netif.num);
		return 1;
	}

	printf("[USB-ECM] NAT rule add failed: %d\r\n", (int)err);
	return 0;
}

static void usbh_cdc_ecm_nat_retry_cb(void *arg)
{
	(void)arg;
	if (!usbh_cdc_ecm_nat_allowed()) {
		g_nat_retry_left = 0;
		return;
	}
	if (usbh_cdc_ecm_setup_nat_rule()) {
		g_nat_retry_left = 0;
		return;
	}
	if (g_nat_retry_left > 0) {
		g_nat_retry_left--;
		if (g_nat_retry_left > 0) {
			sys_timeout(1000, usbh_cdc_ecm_nat_retry_cb, NULL);
		}
	}
}

static void usbh_cdc_ecm_nat_init(void)
{
	int ok;
	if (!usbh_cdc_ecm_nat_allowed()) {
		ip_nat_remove(&g_usb_ecm_netif);
		g_nat_retry_left = 0;
		printf("[USB-ECM] NAT disabled (modem_work_mode != router)\r\n");
		return;
	}
	ok = usbh_cdc_ecm_setup_nat_rule();
	if (!ok) {
		g_nat_retry_left = 8;
		sys_timeout(1000, usbh_cdc_ecm_nat_retry_cb, NULL);
	}
}

#endif

/* ---------- LwIP netif callbacks ---------- */

static err_t usbh_cdc_ecm_linkoutput(struct netif *netif, struct pbuf *p)
{
	uint8_t *txbuf;
	uint16_t total_len;
	uint16_t send_len;
	static const uint16_t eth_min_frame_len = 60;
	int ret;
	static uint32_t tx_log_budget = 40;

	(void)netif;

	if (!g_ecm_class)
		return ERR_IF;

	txbuf = usbh_cdc_ecm_get_eth_txbuf();
	if (!txbuf)
		return ERR_MEM;

	total_len = pbuf_copy_partial(p, txbuf, p->tot_len, 0);
	if (total_len == 0)
		return ERR_BUF;
	send_len = total_len;
	if (send_len < eth_min_frame_len) {
		memset(txbuf + send_len, 0, eth_min_frame_len - send_len);
		send_len = eth_min_frame_len;
	}

	ret = usbh_cdc_ecm_eth_output(send_len);
	if ((ret < 0) && (tx_log_budget > 0)) {
		printf("[USB-ECM] tx failed ret=%d len=%u raw=%u\r\n",
		       ret, (unsigned)send_len, (unsigned)total_len);
		tx_log_budget--;
	}
	return (ret < 0) ? ERR_IF : ERR_OK;
}

static err_t usbh_cdc_ecm_netif_init(struct netif *netif)
{
	netif->name[0] = 'e';
	netif->name[1] = 'c';
	netif->output = etharp_output;
	netif->linkoutput = usbh_cdc_ecm_linkoutput;
	netif->hwaddr_len = 6;
	netif->mtu = 1500;
	netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
		       NETIF_FLAG_ETHERNET | NETIF_FLAG_IGMP;

	NETIF_SET_CHECKSUM_CTRL(netif, NETIF_CHECKSUM_ENABLE_ALL);

	return ERR_OK;
}

/* ---------- RX callback (called from usbh_cdc_ecm_rx_thread) ---------- */

void usbh_cdc_ecm_eth_input(uint8_t *buf, uint32_t buflen)
{
	struct pbuf *p;

	if (buflen == 0 || !g_usb_ecm_netif.input)
		return;

	p = pbuf_alloc(PBUF_RAW, (u16_t)buflen, PBUF_POOL);
	if (p == NULL)
		return;

	pbuf_take(p, buf, (u16_t)buflen);

	if (g_usb_ecm_netif.input(p, &g_usb_ecm_netif) != ERR_OK)
		pbuf_free(p);
}

/* ---------- Run / Stop (called by CherryUSB driver) ---------- */
static void usbh_cdc_ecm_run_tcpip_cb(void *ctx)
{
	struct usbh_cdc_ecm *ecm_class = (struct usbh_cdc_ecm *)ctx;
	ip4_addr_t ip = { 0 }, mask = { 0 }, gw = { 0 };

	netif_add(&g_usb_ecm_netif, &ip, &mask, &gw, NULL,
		  usbh_cdc_ecm_netif_init, &tcpip_input);

	memcpy(g_usb_ecm_netif.hwaddr, ecm_class->mac, 6);

	netif_set_up(&g_usb_ecm_netif);
	netif_set_link_up(&g_usb_ecm_netif);

#if LWIP_DHCP
	printf("[USB-ECM] Starting DHCP on %c%c%d...\r\n",
	       g_usb_ecm_netif.name[0], g_usb_ecm_netif.name[1],
	       g_usb_ecm_netif.num);
	dhcp_start(&g_usb_ecm_netif);
#endif

	netif_set_default(&g_usb_ecm_netif);

#if IP_NAT
	usbh_cdc_ecm_nat_init();
#endif
}

void usbh_cdc_ecm_run(struct usbh_cdc_ecm *ecm_class)
{
	g_ecm_class = ecm_class;

	printf("[USB-ECM] CDC-ECM connected, MAC: "
	       "%02x:%02x:%02x:%02x:%02x:%02x\r\n",
	       ecm_class->mac[0], ecm_class->mac[1], ecm_class->mac[2],
	       ecm_class->mac[3], ecm_class->mac[4], ecm_class->mac[5]);

	tcpip_callback(usbh_cdc_ecm_run_tcpip_cb, ecm_class);

	usb_osal_thread_create("usbh_ecm_rx", 2048, CONFIG_USBHOST_PSC_PRIO,
			       usbh_cdc_ecm_rx_thread, NULL);

	printf("[USB-ECM] CDC-ECM interface up\r\n");
}

static void usbh_cdc_ecm_stop_tcpip_cb(void *ctx)
{
	(void)ctx;
#if IP_NAT
	ip_nat_remove(&g_usb_ecm_netif);
#endif
#if LWIP_DHCP
	dhcp_stop(&g_usb_ecm_netif);
#endif
	netif_set_link_down(&g_usb_ecm_netif);
	netif_set_down(&g_usb_ecm_netif);
	netif_remove(&g_usb_ecm_netif);
}

void usbh_cdc_ecm_stop(struct usbh_cdc_ecm *ecm_class)
{
	(void)ecm_class;

	printf("[USB-ECM] CDC-ECM disconnected\r\n");

	tcpip_callback(usbh_cdc_ecm_stop_tcpip_cb, NULL);

	g_ecm_class = NULL;
}

#endif /* CONFIG_USB_HOST_CDC_ECM */
