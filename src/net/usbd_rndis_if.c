#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/def.h"
#include "lwip/mem.h"
#include "lwip/pbuf.h"
#include "lwip/stats.h"
#include "lwip/snmp.h"
#include "lwip/ethip6.h"
#include "lwip/netif.h"
#if LWIP_ARP || LWIP_ETHERNET
#include "lwip/etharp.h"
#endif
#include "lwip/debug.h"

#include "usbd_core.h"
#include "usbd_rndis.h"
#include "usb_errno.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

extern SemaphoreHandle_t rndis_tx_sem;
extern volatile bool rndis_tx_done;

/* Define those to better describe your network interface. */
#define IFNAME0 'u'
#define IFNAME1 's'

/**
 * In this function, the hardware should be initialized.
 * Called from rndisif_init().
 *
 * @param netif the already initialized lwip network interface structure
 *        for this rndisif
 */
static void low_level_init(struct netif *netif)
{
	/* set MAC hardware address length */
	netif->hwaddr_len = ETHARP_HWADDR_LEN;

	extern uint8_t g_rndis_mac[6];
	/* set MAC hardware address */
	memcpy(netif->hwaddr, g_rndis_mac, 6);
	netif->hwaddr[5] ^=
		0x01; /* Restore original MAC for device side to avoid collision with Host */

	/* maximum transfer unit */
	netif->mtu = 1500;

	/* device capabilities */
	/* don't set NETIF_FLAG_ETHARP if this device is not an ethernet one */
	netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
		       NETIF_FLAG_LINK_UP | NETIF_FLAG_ETHERNET;
}

/**
 * This function should do the actual transmission of the packet. The packet is
 * contained in the pbuf that is passed to the function. This pbuf
 * might be chained.
 *
 * @param netif the lwip network interface structure for this rndisif
 * @param p the MAC packet to send (e.g. IP packet including MAC addresses and type)
 * @return ERR_OK if the packet could be sent
 *         an err_t value if the packet couldn't be sent
 *
 * @note Returning ERR_MEM here if a out-of-memory condition occurs is expected
 *       by the upper layers as a significance that the upper layer should
 *       retry again later.
 */
static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
	int ret;

	if (rndis_tx_sem != NULL) {
		xSemaphoreTake(rndis_tx_sem, 0);
	}

	ret = usbd_rndis_eth_tx(p);
	if (ret == 0) {
		if (rndis_tx_sem != NULL) {
			if (xSemaphoreTake(rndis_tx_sem, pdMS_TO_TICKS(100)) !=
			    pdTRUE) {
				printf("[RNDIS] TX Timeout!\n");
				return ERR_TIMEOUT;
			}
		}
		return ERR_OK;
	} else {
		return ERR_BUF;
	}
}

/**
 * Should allocate a pbuf and transfer the bytes of the incoming
 * packet from the interface into the pbuf.
 *
 * @param netif the lwip network interface structure for this rndisif
 * @return a pbuf filled with the received packet (including MAC header)
 *         NULL on memory error
 */
static struct pbuf *low_level_input(struct netif *netif)
{
	return usbd_rndis_eth_rx();
}

/**
 * This function should be called when a packet is ready to be read
 * from the interface. It uses the function low_level_input() that
 * should handle the actual reception of bytes from the network
 * interface. Then the type of the received packet is determined and
 * the appropriate input function is called.
 *
 * @param netif the lwip network interface structure for this rndisif
 */
void rndisif_input(struct netif *netif)
{
	struct pbuf *p;

	/* move received packet into a new pbuf */
	while ((p = low_level_input(netif)) != NULL) {
		/* Trace incoming packet */
		// u8_t *payload = (u8_t *)p->payload;
		// u16_t etype = (payload[12] << 8) | payload[13];
		// printf("usb: in len %d, etype 0x%04x\n", (int)p->tot_len,
		//        (int)etype);

		/* full packet send to tcpip_thread to process */
		if (netif->input(p, netif) != ERR_OK) {
			static uint32_t err_cnt = 0;
			if (err_cnt++ % 1000 == 0) {
				printf("usb: input error! (cnt=%lu)\n",
				       err_cnt);
			}
			pbuf_free(p);
		}
	}
}

/**
 * Should be called at the beginning of the program to set up the
 * network interface. It calls the function low_level_init() to do the
 * actual setup of the hardware.
 *
 * This function should be passed as a parameter to netif_add().
 *
 * @param netif the lwip network interface structure for this rndisif
 * @return ERR_OK if the loopif is initialized
 *         ERR_MEM if private data couldn't be allocated
 *         any other err_t on error
 */
err_t rndisif_init(struct netif *netif)
{
	LWIP_ASSERT("netif != NULL", (netif != NULL));

	/*
     * Initialize the snmp variables and counters inside the struct netif.
     * The last argument should be replaced with your link speed, in units
     * of bits per second.
     */
	MIB2_INIT_NETIF(netif, snmp_ifType_ethernet_csmacd, 480000000);

	netif->name[0] = IFNAME0;
	netif->name[1] = IFNAME1;
	/* We directly use etharp_output() here to save a function call.
     * You can instead declare your own function an call etharp_output()
     * from it if you have to do some checks before sending (e.g. if link
     * is available...) */
	netif->output = etharp_output;
	netif->linkoutput = low_level_output;

	/* initialize the hardware */
	low_level_init(netif);

	NETIF_SET_CHECKSUM_CTRL(netif, NETIF_CHECKSUM_ENABLE_ALL);

	return ERR_OK;
}
