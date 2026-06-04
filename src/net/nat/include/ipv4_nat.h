#ifndef __LWIP_NAT_COMPAT_H__
#define __LWIP_NAT_COMPAT_H__

#include "lwip/opt.h"

#if IP_NAT

#include "lwip/err.h"
#include "lwip/ip_addr.h"

struct netif;
struct pbuf;

typedef struct ip_nat_entry {
	ip4_addr_t source_net;
	ip4_addr_t source_netmask;
	ip4_addr_t dest_net;
	ip4_addr_t dest_netmask;
	struct netif *out_if;
	struct netif *in_if;
} ip_nat_entry_t;

#define IP_NAT_CONN_PROTO_ICMP 1
#define IP_NAT_CONN_PROTO_TCP  6
#define IP_NAT_CONN_PROTO_UDP  17

typedef struct ip_nat_conn_entry {
	u8_t proto;
	s32_t ttl;
	ip4_addr_t source;
	ip4_addr_t dest;
	u16_t sport;
	u16_t dport;
	u16_t nport;
	struct netif *out_if;
	struct netif *in_if;
} ip_nat_conn_entry_t;

#endif /* IP_NAT */

#endif /* __LWIP_NAT_COMPAT_H__ */
#ifndef __LWIP_NAT_COMPAT_H__
#define __LWIP_NAT_COMPAT_H__

#include "lwip/opt.h"

#if IP_NAT

#include "lwip/err.h"
#include "lwip/ip_addr.h"

struct netif;
struct pbuf;

typedef struct ip_nat_entry {
	ip4_addr_t source_net;
	ip4_addr_t source_netmask;
	ip4_addr_t dest_net;
	ip4_addr_t dest_netmask;
	struct netif *out_if;
	struct netif *in_if;
} ip_nat_entry_t;

#define IP_NAT_CONN_PROTO_ICMP 1
#define IP_NAT_CONN_PROTO_TCP  6
#define IP_NAT_CONN_PROTO_UDP  17

typedef struct ip_nat_conn_entry {
	u8_t proto;
	s32_t ttl;
	ip4_addr_t source;
	ip4_addr_t dest;
	u16_t sport;
	u16_t dport;
	u16_t nport;
	struct netif *out_if;
	struct netif *in_if;
} ip_nat_conn_entry_t;

#endif /* IP_NAT */

#endif /* __LWIP_NAT_COMPAT_H__ */
