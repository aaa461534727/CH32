#include "lwip/opt.h"

#if IP_ROUTE

#include "ip4_route_api.h"
#include "lwip/ip.h"
#include "lwip/netif.h"
#include "lwip/ip_addr.h"
#include "lwip/priv/tcpip_priv.h"
#include "lwip/sockets.h"

struct ip4routeapi_msg {
	struct tcpip_api_call_data call;
#if LWIP_MPU_COMPATIBLE
	ip4_addr_t ip4_addr;
	ip4_addr_t mask;
	ip4_addr_t gw;
	u32_t metric;
	char out_if_name[IFNAMSIZ];
#else
	ip4_addr_t *ip4_addr;
	ip4_addr_t *mask;
	ip4_addr_t *gw;
	u32_t metric;
	char *out_if_name;
#endif
};

static err_t ip4_route_add_apicall(struct tcpip_api_call_data *m)
{
	struct ip4routeapi_msg *msg = (struct ip4routeapi_msg*)(void*)m;
	err_t err;
#if LWIP_MPU_COMPATIBLE
	err = ip4_route_do_add(&msg->ip4_addr, &msg->mask, &msg->gw,
			       msg->metric, msg->out_if_name);
#else
	err = ip4_route_do_add(msg->ip4_addr, msg->mask, msg->gw, msg->metric,
			       msg->out_if_name);
#endif
	return err;
}

err_t ip4_route_add(ip4_addr_t *ip, ip4_addr_t *mask, ip4_addr_t *gw,
		    u32_t metric, char *out_if_name) {
	err_t err;

	// we handle LWIP_MPU_COMPATIBLE manually here instead of creating a pool for ip4routeapi_msg
#if LWIP_MPU_COMPATIBLE
	struct ip4routeapi_msg *msg;
	msg = mem_malloc(sizeof(struct ip4routeapi_msg));
	memcpy(&msg->ip4_addr, ip, sizeof(ip4_addr_t));
	memcpy(&msg->mask, mask, sizeof(ip4_addr_t));
	memcpy(&msg->gw, gw, sizeof(ip4_addr_t));
	msg->metric = metric;
	strcpy(msg->out_if_name, out_if_name);
	err = tcpip_api_call(ip4_route_add_apicall, &msg->call);
	mem_free(msg);
#else
	struct ip4routeapi_msg msg;
	msg.ip4_addr = ip;
	msg.mask = mask;
	msg.gw = gw;
	msg.metric = metric;
	msg.out_if_name = out_if_name;
	err = tcpip_api_call(ip4_route_add_apicall, &msg.call);
#endif

	return err;
}

static err_t ip4_route_remove_apicall(struct tcpip_api_call_data *m)
{
	struct ip4routeapi_msg *msg = (struct ip4routeapi_msg*)(void*)m;
	err_t err;
#if LWIP_MPU_COMPATIBLE
	err = ip4_route_do_remove(&msg->ip4_addr, &msg->mask);
#else
	err = ip4_route_do_remove(msg->ip4_addr, msg->mask);
#endif
	return err;
}

err_t ip4_route_remove(ip4_addr_t *ip, ip4_addr_t *mask) {
	err_t err;

	// we handle LWIP_MPU_COMPATIBLE manually here instead of creating a pool for ip4routeapi_msg
#if LWIP_MPU_COMPATIBLE
	struct ip4routeapi_msg *msg;
	msg = mem_malloc(sizeof(struct ip4routeapi_msg));
	memcpy(&msg->ip4_addr, ip, sizeof(ip4_addr_t));
	memcpy(&msg->mask, mask, sizeof(ip4_addr_t));
	err = tcpip_api_call(ip4_route_remove_apicall, &msg->call);
	mem_free(msg);
#else
	struct ip4routeapi_msg msg;
	msg.ip4_addr = ip;
	msg.mask = mask;
	err = tcpip_api_call(ip4_route_remove_apicall, &msg.call);
#endif

	return err;
}

static err_t ip4_route_remove_by_if_name_apicall(struct tcpip_api_call_data *m)
{
	struct ip4routeapi_msg *msg = (struct ip4routeapi_msg*)(void*)m;
	err_t err;
	err = ip4_route_do_remove_by_if_name(msg->out_if_name);
	return err;
}

err_t ip4_route_remove_by_if_name(char* if_name) {
	err_t err;

	// we handle LWIP_MPU_COMPATIBLE manually here instead of creating a pool for ip4routeapi_msg
#if LWIP_MPU_COMPATIBLE
	struct ip4routeapi_msg *msg;
	msg = mem_malloc(sizeof(struct ip4routeapi_msg));
	strcpy(msg->out_if_name, if_name);
	err = tcpip_api_call(ip4_route_remove_by_if_name_apicall, &msg->call);
	mem_free(msg);
#else
	struct ip4routeapi_msg msg;
	msg.out_if_name = if_name;
	err = tcpip_api_call(ip4_route_remove_by_if_name_apicall, &msg.call);
#endif

	return err;
}

static err_t ip4_route_clear_apicall(struct tcpip_api_call_data *m)
{
	LWIP_UNUSED_ARG(m);
	ip4_route_do_clear();
	return ERR_OK;
}

err_t ip4_route_clear(void) {
	err_t err;

	// we handle LWIP_MPU_COMPATIBLE manually here instead of creating a pool for ip4routeapi_msg
#if LWIP_MPU_COMPATIBLE
	struct ip4routeapi_msg *msg;
	msg = mem_malloc(sizeof(struct ip4routeapi_msg));
	err = tcpip_api_call(ip4_route_clear_apicall, &msg->call);
	mem_free(msg);
#else
	struct ip4routeapi_msg msg;
	err = tcpip_api_call(ip4_route_clear_apicall, &msg.call);
#endif

	return err;
}

#endif