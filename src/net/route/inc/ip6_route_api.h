#ifndef APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP6_ROUTE_API_H_
#define APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP6_ROUTE_API_H_

#include "lwip/opt.h"

#if IP6_ROUTE

#include "ip6_route_table.h"
#include "lwip/netif.h"
#include "lwip/ip6_addr.h"

err_t ip6_route_add(struct ip6_prefix *ip6_prefix, struct netif *netif, ip6_addr_t *gateway);
err_t ip6_route_remove(struct ip6_prefix *ip6_prefix);

#endif

#endif /* APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP6_ROUTE_API_H_ */