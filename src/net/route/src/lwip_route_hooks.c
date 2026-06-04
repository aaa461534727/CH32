#include "lwip/opt.h"

#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/ip6_addr.h"
#include "lwip/err.h"

#if IP_ROUTE
#include "ip4_route.h"
#endif

#if IP6_ROUTE
#include "ip6_route_table.h"
#endif

#if IP_NAT
err_t ip4_input_nat(struct pbuf *p, struct netif *inp);
#endif

int orayos_lwip_ip4_input_hook(struct pbuf *p, struct netif *input_netif)
{
#if IP_NAT
	if (ip4_input_nat(p, input_netif)) {
		return 1;
	}
#else
	LWIP_UNUSED_ARG(input_netif);
	LWIP_UNUSED_ARG(p);
#endif
	return 0;
}

struct netif *orayos_lwip_ip4_route_src_hook(const ip4_addr_t *src,
					      const ip4_addr_t *dest)
{
	LWIP_UNUSED_ARG(src);
#if IP_ROUTE
	return ip4_find_route_if((ip4_addr_t *)(void *)dest);
#else
	LWIP_UNUSED_ARG(dest);
	return NULL;
#endif
}

struct netif *orayos_lwip_ip6_route_hook(const struct ip6_addr *src,
					 const struct ip6_addr *dest)
{
#if IP6_ROUTE
	return ip6_static_route((const ip6_addr_t *)src, (const ip6_addr_t *)dest);
#else
	LWIP_UNUSED_ARG(src);
	LWIP_UNUSED_ARG(dest);
	return NULL;
#endif
}
