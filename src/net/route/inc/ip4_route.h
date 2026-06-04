#ifndef APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP4_ROUTE_H_
#define APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP4_ROUTE_H_

#include "lwip/opt.h"

#if IP_ROUTE

#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct ip4_route_entry {
	struct ip4_route_entry* next;
	ip4_addr_t ip;
	ip4_addr_t mask;
	ip4_addr_t gw;
	u32_t metric;
	char out_if_name[NETIF_NAMESIZE];
} ip4_route_entry_t;

/* Add a static route, true on success */
err_t ip4_route_do_add(ip4_addr_t *ip, ip4_addr_t *mask, ip4_addr_t *gw,
		       u32_t metric, char *out_if_name);

/* Remove a static route, true on success */
err_t ip4_route_do_remove(ip4_addr_t *ip, ip4_addr_t *mask);

err_t ip4_route_do_remove_by_if_name(char* if_name);

/* Finds a route entry for an address, NULL if none */
struct netif* ip4_find_route_if(ip4_addr_t *ip);

/* Delete all static routes */
void ip4_route_do_clear(void);

/* Returns the n_th entry of the routing table, true on success */
bool ip4_get_route(uint32_t no, ip_addr_t *ip, ip_addr_t *mask, ip_addr_t *gw,
		   u32_t *metric, char *ifname, u32_t ifname_len);

#ifdef __cplusplus
}
#endif

#endif

#endif /* APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP4_ROUTE_H_ */