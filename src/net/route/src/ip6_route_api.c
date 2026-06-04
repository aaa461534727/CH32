#include "lwip/opt.h"

#if IP6_ROUTE
#include <string.h>
#include "ip6_route_api.h"
#include "lwip/ip6.h"
#include "lwip/netif.h"
#include "lwip/ip6_addr.h"
#include "lwip/priv/tcpip_priv.h"

struct ip6routeapi_msg {
	struct tcpip_api_call_data call;
	struct netif *netif;
#if LWIP_MPU_COMPATIBLE
	struct ip6_prefix ip6_prefix;
	ip6_addr_t gateway;
#else
	struct ip6_prefix *ip6_prefix;
	ip6_addr_t *gateway;
#endif
};

static err_t ip6_route_add_apicall(struct tcpip_api_call_data *m)
{
	struct ip6routeapi_msg *msg = (struct ip6routeapi_msg*)(void*)m;
	err_t err;
#if LWIP_MPU_COMPATIBLE
	err = ip6_add_route_entry(&msg->ip6_prefix, msg->netif, &msg->gateway, NULL);
#else
	err = ip6_add_route_entry(msg->ip6_prefix, msg->netif, msg->gateway, NULL);
#endif
	return err;
}

err_t ip6_route_add(struct ip6_prefix *ip6_prefix, struct netif *netif, ip6_addr_t *gateway) {
	err_t err;

	// we handle LWIP_MPU_COMPATIBLE manually here instead of creating a pool for ip6routeapi_msg
#if LWIP_MPU_COMPATIBLE
	struct ip6routeapi_msg *msg;
	msg = mem_malloc(sizeof(struct ip6routeapi_msg));
	msg->netif = netif;
	memcpy(&msg->ip6_prefix, ip6_prefix, sizeof(struct ip6_prefix));
	memcpy(&msg->gateway, gateway, sizeof(ip6_addr_t));
	err = tcpip_api_call(ip6_route_add_apicall, &msg->call);
	mem_free(msg);
#else
	struct ip6routeapi_msg msg;
	msg.netif = netif;
	msg.ip6_prefix = ip6_prefix;
	msg.gateway = gateway;
	err = tcpip_api_call(ip6_route_add_apicall, &msg.call);
#endif

	return err;
}

static err_t ip6_route_remove_apicall(struct tcpip_api_call_data *m)
{
	struct ip6routeapi_msg *msg = (struct ip6routeapi_msg*)(void*)m;
#if LWIP_MPU_COMPATIBLE
	ip6_remove_route_entry(&msg->ip6_prefix);
#else
	ip6_remove_route_entry(msg->ip6_prefix);
#endif
	return ERR_OK;
}

err_t ip6_route_remove(struct ip6_prefix *ip6_prefix) {
	err_t err;

	// we handle LWIP_MPU_COMPATIBLE manually here instead of creating a pool for ip6routeapi_msg
#if LWIP_MPU_COMPATIBLE
	struct ip6routeapi_msg *msg;
	msg = mem_malloc(sizeof(struct ip6routeapi_msg));
	memcpy(&msg->ip6_prefix, ip6_prefix, sizeof(struct ip6_prefix));
	err = tcpip_api_call(ip6_route_remove_apicall, &msg->call);
	mem_free(msg);
#else
	struct ip6routeapi_msg msg;
	msg.ip6_prefix = ip6_prefix;
	err = tcpip_api_call(ip6_route_remove_apicall, &msg.call);
#endif

	return err;
}

#endif