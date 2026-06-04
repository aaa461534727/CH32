#ifndef ORAYOS_TCPDUMP_SIMPLE_H
#define ORAYOS_TCPDUMP_SIMPLE_H

#include "lwip/opt.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"

#if defined(CONFIG_LWIP_TCPDUMP_SIMPLE)

enum tcpdump_simple_dir {
	TCPDUMP_DIR_BOTH = 0,
	TCPDUMP_DIR_RX,
	TCPDUMP_DIR_TX,
};

enum tcpdump_simple_proto {
	TCPDUMP_PROTO_ALL = 0,
	TCPDUMP_PROTO_ARP,
	TCPDUMP_PROTO_IP,
	TCPDUMP_PROTO_TCP,
	TCPDUMP_PROTO_UDP,
	TCPDUMP_PROTO_ICMP,
};

typedef struct tcpdump_simple_rule {
	u8_t enabled;
	u8_t dir;
	u8_t proto;
	u16_t port; /* 0 means any */
	u16_t snaplen;
	u32_t match_count;
} tcpdump_simple_rule_t;

void tcpdump_simple_capture(struct netif *netif, struct pbuf *p, u8_t is_tx);
void tcpdump_simple_set_rule(const tcpdump_simple_rule_t *rule);
void tcpdump_simple_get_rule(tcpdump_simple_rule_t *rule);
void tcpdump_simple_stop(void);

#else

static inline void tcpdump_simple_capture(struct netif *netif, struct pbuf *p,
					  u8_t is_tx)
{
	LWIP_UNUSED_ARG(netif);
	LWIP_UNUSED_ARG(p);
	LWIP_UNUSED_ARG(is_tx);
}

#endif /* CONFIG_LWIP_TCPDUMP_SIMPLE */

#endif /* ORAYOS_TCPDUMP_SIMPLE_H */
