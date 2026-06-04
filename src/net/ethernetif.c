#include <stdio.h>
#include <string.h>

#include "lwip/opt.h"

#include "lwip/def.h"
#include "lwip/mem.h"
#include "lwip/pbuf.h"
#include "lwip/stats.h"
#include "lwip/snmp.h"
#include "lwip/ethip6.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"
#include "netif/ppp/pppoe.h"

#include "eth_driver.h"
#include "ch32v30x.h"
#include "lwip/tcpip.h"
#include "FreeRTOS.h"
#include "task.h"
#if defined(CONFIG_LWIP_TCPDUMP_SIMPLE)
#include "tcpdump_simple.h"
#endif

/**
 * @brief  Random number generator for LwIP using hardware RNG
 * @retval Random 32-bit value
 */
uint32_t lwip_rand(void)
{
	while ((RNG->SR & RNG_FLAG_DRDY) == 0) {
	}
	return RNG->DR;
}

/* Define those to better describe your network interface. */
#define IFNAME0 'e'
#define IFNAME1 'n'

/**
 * Helper struct to hold private data used to operate your ethernet interface.
 * Keeping the ethernet address of the MAC in this struct is not necessary
 * as it is already kept in the struct netif.
 * But this is only an example, anyway...
 */
struct ethernetif {
	struct eth_addr *ethaddr;
	/* Add whatever per-interface state that is needed here. */
};

/* Forward declarations. */
void ethernetif_input(struct netif *netif);

/**
 * In this function, the hardware should be initialized.
 * Called from ethernetif_init().
 *
 * @param netif the already initialized lwip network interface structure
 *        for this ethernetif
 */
static void low_level_init(struct netif *netif)
{
	/* set MAC hardware address length */
	netif->hwaddr_len = ETHARP_HWADDR_LEN;

	uint8_t mac_addr[6];
	eth_get_mac_addr(mac_addr);

	/* set MAC hardware address */
	netif->hwaddr[0] = mac_addr[0];
	netif->hwaddr[1] = mac_addr[1];
	netif->hwaddr[2] = mac_addr[2];
	netif->hwaddr[3] = mac_addr[3];
	netif->hwaddr[4] = mac_addr[4];
	netif->hwaddr[5] = mac_addr[5];

	/* maximum transfer unit */
	netif->mtu = 1500;

	/* device capabilities */
	/* don't set NETIF_FLAG_ETHARP if this device is not an ethernet one */
	netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
		       NETIF_FLAG_ETHERNET;

#if LWIP_IPV6 && LWIP_IPV6_MLD
	/*
   * For hardware/netifs that implement MAC filtering.
   * All-nodes link-local is handled by default, so we must let the hardware know
   * to allow multicast packets in.
   * Should set mld_mac_filter previously. */
	if (netif->mld_mac_filter != NULL) {
		ip6_addr_t ip6_allnodes_ll;
		ip6_addr_set_allnodes_linklocal(&ip6_allnodes_ll);
		netif->mld_mac_filter(netif, &ip6_allnodes_ll,
				      NETIF_ADD_MAC_FILTER);
	}
#endif /* LWIP_IPV6 && LWIP_IPV6_MLD */

	/* Do whatever else is needed to initialize interface. */
	eth_phy_init();
}

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
	struct pbuf *q;
#if defined(CONFIG_LWIP_TCPDUMP_SIMPLE)
	tcpdump_simple_capture(netif, p, 1);
#endif
	if (p->tot_len > ETH_MAX_PACKET_SIZE) {
		LINK_STATS_INC(link.lenerr);
		LINK_STATS_INC(link.drop);
		return ERR_IF;
	}

	volatile int retries = 256;
	while ((DMATxDescToSet->Status & ETH_DMATxDesc_OWN) != (u32)RESET) {
		/* Avoid CPU-burning tight loops under TX backpressure. */
		if ((retries & 0x1F) == 0)
			taskYIELD();
		if (--retries <= 0) {
			LINK_STATS_INC(link.memerr);
			LINK_STATS_INC(link.drop);
			return ERR_MEM;
		}
	}

	uint8_t *buffer = (uint8_t *)ETH_GetCurrentTxBufferAddress();

#if ETH_PAD_SIZE
	pbuf_remove_header(p, ETH_PAD_SIZE); /* drop the padding word */
#endif

	for (q = p; q != NULL; q = q->next) {
		/* Send the data from the pbuf to the interface, one pbuf at a
       time. The size of the data in each pbuf is kept in the ->len
       variable. */
		//send data from(q->payload, q->len);

		memcpy(buffer, q->payload, q->len);
		buffer += q->len;
	}

	/* signal that packet should be sent */
	if (eth_tx_pkt_chain_mode(p->tot_len) == ETH_ERROR) {
		/* This should typically not happen if we checked OWN bit above,
         unless frame_len is invalid or other driver error. */
		LINK_STATS_INC(link.err);
		return ERR_IF;
	}

	MIB2_STATS_NETIF_ADD(netif, ifoutoctets, p->tot_len);
	if (((u8_t *)p->payload)[0] & 1) {
		/* broadcast or multicast packet*/
		MIB2_STATS_NETIF_INC(netif, ifoutnucastpkts);
	} else {
		/* unicast packet */
		MIB2_STATS_NETIF_INC(netif, ifoutucastpkts);
	}
	/* increase ifoutdiscards or ifouterrors on error */

#if ETH_PAD_SIZE
	pbuf_add_header(p, ETH_PAD_SIZE); /* reclaim the padding word */
#endif

	LINK_STATS_INC(link.xmit);

	return ERR_OK;
}

/**
 * Should allocate a pbuf and transfer the bytes of the incoming
 * packet from the interface into the pbuf.
 *
 * @param netif the lwip network interface structure for this ethernetif
 * @return a pbuf filled with the received packet (including MAC header)
 *         NULL on memory error
 */
static struct pbuf *low_level_input(struct netif *netif)
{
	struct pbuf *p = NULL;

#ifdef CONFIG_ETH_ZERO_COPY
	p = eth_rx_pkt_zc();
	if (p == NULL) {
		return NULL;
	}
#if defined(CONFIG_LWIP_TCPDUMP_SIMPLE)
	tcpdump_simple_capture(netif, p, 0);
#endif
	LINK_STATS_INC(link.recv);
	MIB2_STATS_NETIF_ADD(netif, ifinoctets, p->tot_len);
	/* Broadcast/Multicast stats */
	if (((u8_t *)p->payload)[0] & 1) {
		MIB2_STATS_NETIF_INC(netif, ifinnucastpkts);
	} else {
		MIB2_STATS_NETIF_INC(netif, ifinucastpkts);
	}
	return p;
#else
	struct eth_frame frame;
	uint8_t *buffer;
	u16_t len;
	struct pbuf *q;

	frame = eth_rx_pkt_chain_mode();

	/* Obtain the size of the packet and put it into the "len"
     variable. */
	buffer = (uint8_t *)frame.buffer;
	len = frame.length;

	/* Check if any packet received */
	if (len == 0) {
		return NULL;
	}

	//printf("Received: %d \r\n", len);

#if ETH_PAD_SIZE
	len += ETH_PAD_SIZE; /* allow room for Ethernet padding */
#endif

	/* We allocate a pbuf chain of pbufs from the pool. */
	p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);

	if (p != NULL) {
#if ETH_PAD_SIZE
		pbuf_remove_header(p, ETH_PAD_SIZE); /* drop the padding word */
#endif

		/* We iterate over the pbuf chain until we have read the entire
     * packet into the pbuf. */
		for (q = p; q != NULL; q = q->next) {
			/* Read enough bytes to fill this pbuf in the chain. The
       * available data in the pbuf is given by the q->len
       * variable.
       * This does not necessarily have to be a memcpy, you can also preallocate
       * pbufs for a DMA-enabled MAC and after receiving truncate it to the
       * actually received size. In this case, ensure the tot_len member of the
       * pbuf is the sum of the chained pbuf len members.
       */
			//read data into(q->payload, q->len);
			memcpy(q->payload, buffer, q->len);
			buffer += q->len;
		}
		//acknowledge that packet has been read();

		MIB2_STATS_NETIF_ADD(netif, ifinoctets, p->tot_len);
		if (((u8_t *)p->payload)[0] & 1) {
			/* broadcast or multicast packet*/
			MIB2_STATS_NETIF_INC(netif, ifinnucastpkts);
		} else {
			/* unicast packet*/
			MIB2_STATS_NETIF_INC(netif, ifinucastpkts);
		}
#if ETH_PAD_SIZE
		pbuf_add_header(p, ETH_PAD_SIZE); /* reclaim the padding word */
#endif

		LINK_STATS_INC(link.recv);
#if defined(CONFIG_LWIP_TCPDUMP_SIMPLE)
		tcpdump_simple_capture(netif, p, 0);
#endif
	} else {
		// drop packet();
		LINK_STATS_INC(link.memerr);
		LINK_STATS_INC(link.drop);
		MIB2_STATS_NETIF_INC(netif, ifindiscards);
	}

	return p;
#endif
}

void ethernetif_input(struct netif *netif)
{
	struct pbuf *p;

	do {
		p = low_level_input(netif);
		if (p != NULL) {
			/* Pass to configured LwIP input path (tcpip_input in NO_SYS=0). */
			if (netif->input(p, netif) != ERR_OK)
				pbuf_free(p);
		}
	} while (p != NULL);
}

err_t ethernetif_init(struct netif *netif)
{
	struct ethernetif *ethernetif;

	LWIP_ASSERT("netif != NULL", (netif != NULL));

	ethernetif = mem_malloc(sizeof(struct ethernetif));
	if (ethernetif == NULL) {
		LWIP_DEBUGF(NETIF_DEBUG, ("ethernetif_init: out of memory\n"));
		return ERR_MEM;
	}

#if LWIP_NETIF_HOSTNAME
	/* Initialize interface hostname */
	netif->hostname = "lwip";
#endif /* LWIP_NETIF_HOSTNAME */

	/*
   * Initialize the snmp variables and counters inside the struct netif.
   * The last argument should be replaced with your link speed, in units
   * of bits per second.
   */
	//MIB2_INIT_NETIF(netif, snmp_ifType_ethernet_csmacd, LINK_SPEED_OF_YOUR_NETIF_IN_BPS);

	netif->state = ethernetif;
	netif->name[0] = IFNAME0;
	netif->name[1] = IFNAME1;
	/* We directly use etharp_output() here to save a function call.
   * You can instead declare your own function an call etharp_output()
   * from it if you have to do some checks before sending (e.g. if link
   * is available...) */
#if LWIP_IPV4
	netif->output = etharp_output;
#endif /* LWIP_IPV4 */
#if LWIP_IPV6
	netif->output_ip6 = ethip6_output;
#endif /* LWIP_IPV6 */
	netif->linkoutput = low_level_output;

	ethernetif->ethaddr = (struct eth_addr *)&(netif->hwaddr[0]);
#ifdef CONFIG_ETH_CHECKSUM_BY_HARDWARE
       NETIF_SET_CHECKSUM_CTRL(netif, NETIF_CHECKSUM_DISABLE_ALL);
#endif

	/* initialize the hardware */
	low_level_init(netif);

	return ERR_OK;
}
