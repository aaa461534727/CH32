#ifndef APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP4_ROUTE_API_H_
#define APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP4_ROUTE_API_H_

#include "lwip/opt.h"

#if IP_ROUTE

#include "ip4_route.h"
#include "lwip/ip_addr.h"
#include "lwip/err.h"

err_t ip4_route_add(ip4_addr_t *ip, ip4_addr_t *mask, ip4_addr_t *gw,
		    u32_t metric, char *out_if_name);
err_t ip4_route_remove(ip4_addr_t *ip, ip4_addr_t *mask);
err_t ip4_route_remove_by_if_name(char* if_name);
err_t ip4_route_clear(void);

#endif

#endif /* APPLIB_LWIP_LWIP_2_1_2_INCLUDE_LWIP_IP4_ROUTE_API_H_ */