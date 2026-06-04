#include "dhcp_server.h"

#include "FreeRTOS.h"
#include "task.h"
#include "network.h"

#include "lwip/udp.h"
#include "lwip/ip4_addr.h"
#include "lwip/prot/dhcp.h"
#include "lwip/inet_chksum.h"
#include "lwip/tcpip.h"

#include <stdio.h>
#include <string.h>
#ifdef CONFIG_NVRAM_USE_FLASHDB
#include "nvram_api.h"
#endif

/* DHCP 基础协议常量与本模块运行参数 */
#define DHCPS_MAGIC_COOKIE 0x63825363UL
#define DHCPS_SERVER_PORT 67
#define DHCPS_CLIENT_PORT 68
#define DHCPS_MAX_LEASES 8
#define DHCPS_LEASE_SECONDS_MIN 60
#define DHCPS_LEASE_SECONDS_MAX (7 * 24 * 3600)
#define DHCPS_OPTION_SUBNET_MASK 1
#define DHCPS_OPTION_ROUTER 3
#define DHCPS_OPTION_DNS 6
#define DHCPS_OPTION_REQ_IP 50
#define DHCPS_OPTION_LEASE_TIME 51
#define DHCPS_OPTION_MSG_TYPE 53
#define DHCPS_OPTION_SERVER_ID 54
#define DHCPS_OPTION_PARAM_REQ 55
#define DHCPS_OPTION_END 255

#define DHCPS_MSG_DISCOVER 1
#define DHCPS_MSG_OFFER 2
#define DHCPS_MSG_REQUEST 3
#define DHCPS_MSG_DECLINE 4
#define DHCPS_MSG_ACK 5
#define DHCPS_MSG_NAK 6
#define DHCPS_MSG_RELEASE 7
#define DHCPS_HWTYPE_ETHERNET 1

#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW
#define CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW 1
#endif
#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY
#define CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY "192.168.1.10"
#endif
#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_DNS
#define CONFIG_APP_DHCP_SERVER_DEFAULT_DNS "114.114.114.114"
#endif
#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_DNS2
#define CONFIG_APP_DHCP_SERVER_DEFAULT_DNS2 "223.5.5.5"
#endif

#ifdef CONFIG_APP_DHCP_SERVER_DEBUG
#define DHCPS_DEBUG(fmt, ...) printf("[DHCPS] " fmt, ##__VA_ARGS__)
#else
#define DHCPS_DEBUG(fmt, ...)
#endif

struct dhcps_config {
	int enable;               /* 功能总开关 */
	int use_local_gateway;    /* 1=下发本机 IP 为网关 */
	ip4_addr_t lease_start;   /* 租约池起始地址 */
	ip4_addr_t lease_end;     /* 租约池结束地址 */
	uint32_t lease_seconds;   /* 租约时长（秒） */
};

struct dhcps_lease {
	uint8_t used;
	uint8_t mac[6];
	ip4_addr_t ip;
	uint32_t expire_ms;       /* 到期 tick(ms) */
};

/* DHCP Server 运行上下文（单实例） */
struct dhcps_context {
	struct udp_pcb *pcb;
	struct netif *netif;
	ip4_addr_t server_ip;
	ip4_addr_t netmask;
	ip4_addr_t gateway;
	ip4_addr_t dns1;
	ip4_addr_t dns2;
	struct dhcps_config cfg;
	struct dhcps_lease leases[DHCPS_MAX_LEASES];
	uint32_t next_ip;
};

static struct dhcps_context g_dhcps = { 0 };

/* 将 DHCP 消息类型转换为可读字符串（仅用于日志） */
#ifdef CONFIG_APP_DHCP_SERVER_DEBUG
static const char *dhcps_msg_name(uint8_t msg_type)
{
	switch (msg_type) {
	case DHCPS_MSG_DISCOVER:
		return "DISCOVER";
	case DHCPS_MSG_OFFER:
		return "OFFER";
	case DHCPS_MSG_REQUEST:
		return "REQUEST";
	case DHCPS_MSG_DECLINE:
		return "DECLINE";
	case DHCPS_MSG_ACK:
		return "ACK";
	case DHCPS_MSG_NAK:
		return "NAK";
	case DHCPS_MSG_RELEASE:
		return "RELEASE";
	default:
		return "UNKNOWN";
	}
}
#endif

static void dhcps_format_mac(const uint8_t *mac, char *buf, size_t buf_len)
{
	snprintf(buf, buf_len, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1],
		 mac[2], mac[3], mac[4], mac[5]);
}

static void dhcps_format_ip(const ip4_addr_t *ip, char *buf, size_t buf_len)
{
	if (!ip4addr_ntoa_r(ip, buf, (int)buf_len)) {
		strncpy(buf, "0.0.0.0", buf_len - 1);
		buf[buf_len - 1] = '\0';
	}
}

static uint32_t dhcps_u32_from_ip4(const ip4_addr_t *addr)
{
	return lwip_ntohl(ip4_addr_get_u32(addr));
}

static void dhcps_ip4_from_u32(ip4_addr_t *addr, uint32_t host_u32)
{
	ip4_addr_set_u32(addr, lwip_htonl(host_u32));
}

static uint8_t *dhcps_add_option_u8(uint8_t *opt, uint8_t code, uint8_t value)
{
	opt[0] = code;
	opt[1] = 1;
	opt[2] = value;
	return opt + 3;
}

static uint8_t *dhcps_add_option_u32(uint8_t *opt, uint8_t code, uint32_t value)
{
	uint32_t be = lwip_htonl(value);
	opt[0] = code;
	opt[1] = 4;
	memcpy(opt + 2, &be, 4);
	return opt + 6;
}

static uint8_t *dhcps_add_option_ip4(uint8_t *opt, uint8_t code,
				      const ip4_addr_t *addr)
{
	opt[0] = code;
	opt[1] = 4;
	memcpy(opt + 2, &addr->addr, 4);
	return opt + 6;
}

static uint8_t *dhcps_add_option_dns2(uint8_t *opt, const ip4_addr_t *dns1,
				      const ip4_addr_t *dns2)
{
	opt[0] = DHCPS_OPTION_DNS;
	opt[1] = 8;
	memcpy(opt + 2, &dns1->addr, 4);
	memcpy(opt + 6, &dns2->addr, 4);
	return opt + 10;
}

/* 解析 u8 类型 DHCP option（当前用于提取消息类型） */
static int dhcps_parse_option_u8(const struct dhcp_msg *msg, uint8_t option_code,
				 uint8_t *out)
{
	const uint8_t *opt;
	int idx;
	uint8_t code;
	uint8_t len;

	opt = msg->options;
	if (lwip_ntohl(msg->cookie) != DHCPS_MAGIC_COOKIE) {
		return -1;
	}
	idx = 0;
	while (idx < (int)sizeof(msg->options)) {
		code = opt[idx++];
		if (code == DHCPS_OPTION_END) {
			break;
		}
		if (code == 0) {
			continue;
		}
		if (idx >= (int)sizeof(msg->options)) {
			break;
		}
		len = opt[idx++];
		if (idx + len > (int)sizeof(msg->options)) {
			break;
		}
		if (code == option_code && len >= 1) {
			*out = opt[idx];
			return 0;
		}
		idx += len;
	}
	return -1;
}

/* 解析 IPv4 类型 DHCP option（当前用于 Requested IP） */
static int dhcps_parse_option_ip4(const struct dhcp_msg *msg, uint8_t option_code,
				  ip4_addr_t *out_ip)
{
	const uint8_t *opt;
	int idx;
	uint8_t code;
	uint8_t len;

	opt = msg->options;
	if (lwip_ntohl(msg->cookie) != DHCPS_MAGIC_COOKIE) {
		return -1;
	}
	idx = 0;
	while (idx < (int)sizeof(msg->options)) {
		code = opt[idx++];
		if (code == DHCPS_OPTION_END) {
			break;
		}
		if (code == 0) {
			continue;
		}
		if (idx >= (int)sizeof(msg->options)) {
			break;
		}
		len = opt[idx++];
		if (idx + len > (int)sizeof(msg->options)) {
			break;
		}
		if (code == option_code && len == 4) {
			memcpy(&out_ip->addr, opt + idx, 4);
			return 0;
		}
		idx += len;
	}
	return -1;
}

static int dhcps_ip_in_pool(const struct dhcps_context *ctx, const ip4_addr_t *ip)
{
	uint32_t v;
	uint32_t start;
	uint32_t end;

	v = dhcps_u32_from_ip4(ip);
	start = dhcps_u32_from_ip4(&ctx->cfg.lease_start);
	end = dhcps_u32_from_ip4(&ctx->cfg.lease_end);
	return (v >= start && v <= end) ? 1 : 0;
}

static int dhcps_mac_equal(const uint8_t *a, const uint8_t *b)
{
	return memcmp(a, b, 6) == 0;
}

/* 轮询清理过期租约，避免地址池被过期条目占满 */
static void dhcps_release_expired(struct dhcps_context *ctx, uint32_t now_ms)
{
	int i;
	char mac_buf[18];
	char ip_buf[20];

	for (i = 0; i < DHCPS_MAX_LEASES; i++) {
		if (ctx->leases[i].used && (int32_t)(ctx->leases[i].expire_ms - now_ms) <= 0) {
			dhcps_format_mac(ctx->leases[i].mac, mac_buf, sizeof(mac_buf));
			dhcps_format_ip(&ctx->leases[i].ip, ip_buf, sizeof(ip_buf));
			DHCPS_DEBUG("lease expired: mac=%s ip=%s\n", mac_buf, ip_buf);
			ctx->leases[i].used = 0;
		}
	}
}

static struct dhcps_lease *dhcps_find_lease_by_mac(struct dhcps_context *ctx,
						    const uint8_t *mac)
{
	int i;
	for (i = 0; i < DHCPS_MAX_LEASES; i++) {
		if (ctx->leases[i].used && dhcps_mac_equal(ctx->leases[i].mac, mac)) {
			return &ctx->leases[i];
		}
	}
	return NULL;
}

static int dhcps_ip_is_leased(struct dhcps_context *ctx, const ip4_addr_t *ip,
			      const uint8_t *ignore_mac)
{
	int i;
	for (i = 0; i < DHCPS_MAX_LEASES; i++) {
		if (!ctx->leases[i].used) {
			continue;
		}
		if (ignore_mac && dhcps_mac_equal(ctx->leases[i].mac, ignore_mac)) {
			continue;
		}
		if (ip4_addr_cmp(&ctx->leases[i].ip, ip)) {
			return 1;
		}
	}
	return 0;
}

/* 为指定 MAC 分配地址：优先沿用旧租约，再尝试 requested_ip，最后轮询地址池 */
static int dhcps_alloc_ip_for_mac(struct dhcps_context *ctx, const uint8_t *mac,
				  const ip4_addr_t *requested, ip4_addr_t *out_ip)
{
	struct dhcps_lease *lease;
	uint32_t start;
	uint32_t end;
	uint32_t cur;
	uint32_t count;
	uint32_t i;
	ip4_addr_t cand;

	lease = dhcps_find_lease_by_mac(ctx, mac);
	if (lease) {
		*out_ip = lease->ip;
		return 0;
	}

	if (requested && dhcps_ip_in_pool(ctx, requested) &&
	    !dhcps_ip_is_leased(ctx, requested, NULL)) {
		*out_ip = *requested;
		return 0;
	}

	start = dhcps_u32_from_ip4(&ctx->cfg.lease_start);
	end = dhcps_u32_from_ip4(&ctx->cfg.lease_end);
	if (ctx->next_ip < start || ctx->next_ip > end) {
		ctx->next_ip = start;
	}

	count = (end - start) + 1;
	cur = ctx->next_ip;
	for (i = 0; i < count; i++) {
		dhcps_ip4_from_u32(&cand, cur);
		if (!dhcps_ip_is_leased(ctx, &cand, NULL) && !ip4_addr_cmp(&cand, &ctx->server_ip)) {
			*out_ip = cand;
			ctx->next_ip = (cur >= end) ? start : (cur + 1);
			return 0;
		}
		cur = (cur >= end) ? start : (cur + 1);
	}

	return -1;
}

/* 绑定（创建/刷新）租约 */
static int dhcps_bind_lease(struct dhcps_context *ctx, const uint8_t *mac,
			    const ip4_addr_t *ip, uint32_t now_ms)
{
	struct dhcps_lease *lease;
	int i;
	char mac_buf[18];
	char ip_buf[20];

	lease = dhcps_find_lease_by_mac(ctx, mac);
	if (!lease) {
		for (i = 0; i < DHCPS_MAX_LEASES; i++) {
			if (!ctx->leases[i].used) {
				lease = &ctx->leases[i];
				break;
			}
		}
	}

	if (!lease) {
		return -1;
	}

	lease->used = 1;
	memcpy(lease->mac, mac, 6);
	lease->ip = *ip;
	lease->expire_ms = now_ms + (ctx->cfg.lease_seconds * 1000U);
	dhcps_format_mac(mac, mac_buf, sizeof(mac_buf));
	dhcps_format_ip(ip, ip_buf, sizeof(ip_buf));
	DHCPS_DEBUG("lease bind: mac=%s ip=%s expire_ms=%lu\n", mac_buf, ip_buf,
		    (unsigned long)lease->expire_ms);
	return 0;
}

static void dhcps_release_lease_by_mac(struct dhcps_context *ctx, const uint8_t *mac)
{
	struct dhcps_lease *lease;
	char mac_buf[18];
	char ip_buf[20];

	lease = dhcps_find_lease_by_mac(ctx, mac);
	if (lease) {
		dhcps_format_mac(mac, mac_buf, sizeof(mac_buf));
		dhcps_format_ip(&lease->ip, ip_buf, sizeof(ip_buf));
		DHCPS_DEBUG("lease release: mac=%s ip=%s\n", mac_buf, ip_buf);
		lease->used = 0;
	}
}

/* 组包并发送 DHCP 回复（OFFER/ACK/NAK） */
static void dhcps_send_reply(struct dhcps_context *ctx, const struct dhcp_msg *req,
			     const ip4_addr_t *yiaddr, uint8_t msg_type)
{
	struct dhcp_msg rep;
	struct pbuf *p;
	uint8_t *opt;
	ip4_addr_t dst_ip;
	err_t err;
	char mac_buf[18];
	char yiaddr_buf[20];

	memset(&rep, 0, sizeof(rep));
	rep.op = DHCP_BOOTREPLY;
	rep.htype = DHCPS_HWTYPE_ETHERNET;
	rep.hlen = 6;
	rep.hops = 0;
	rep.xid = req->xid;
	rep.secs = req->secs;
	rep.flags = req->flags;
	rep.ciaddr.addr = 0;
	rep.yiaddr.addr = yiaddr->addr;
	rep.siaddr.addr = ctx->server_ip.addr;
	rep.giaddr.addr = 0;
	memcpy(rep.chaddr, req->chaddr, 16);

	rep.cookie = lwip_htonl(DHCPS_MAGIC_COOKIE);
	opt = rep.options;
	opt = dhcps_add_option_u8(opt, DHCPS_OPTION_MSG_TYPE, msg_type);
	opt = dhcps_add_option_ip4(opt, DHCPS_OPTION_SERVER_ID, &ctx->server_ip);
	if (msg_type == DHCPS_MSG_OFFER || msg_type == DHCPS_MSG_ACK) {
		opt = dhcps_add_option_ip4(opt, DHCPS_OPTION_SUBNET_MASK, &ctx->netmask);
		opt = dhcps_add_option_ip4(opt, DHCPS_OPTION_ROUTER, &ctx->gateway);
		opt = dhcps_add_option_dns2(opt, &ctx->dns1, &ctx->dns2);
		opt = dhcps_add_option_u32(opt, DHCPS_OPTION_LEASE_TIME,
					   ctx->cfg.lease_seconds);
	}
	*opt = DHCPS_OPTION_END;

	p = pbuf_alloc(PBUF_TRANSPORT, sizeof(rep), PBUF_RAM);
	if (!p) {
		return;
	}
	memcpy(p->payload, &rep, sizeof(rep));

	IP4_ADDR(&dst_ip, 255, 255, 255, 255);
	err = udp_sendto_if(ctx->pcb, p, &dst_ip, DHCPS_CLIENT_PORT, ctx->netif);
	if (err != ERR_OK) {
		printf("[DHCPS] send reply failed: %d\n", (int)err);
	} else {
		dhcps_format_mac(req->chaddr, mac_buf, sizeof(mac_buf));
		dhcps_format_ip(yiaddr, yiaddr_buf, sizeof(yiaddr_buf));
		DHCPS_DEBUG("tx %s to mac=%s yiaddr=%s\n", dhcps_msg_name(msg_type),
			    mac_buf, yiaddr_buf);
	}
	pbuf_free(p);
}

/* DHCP 报文接收入口：处理 DISCOVER/REQUEST/RELEASE/DECLINE */
static void dhcps_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p,
		       const ip_addr_t *addr, u16_t port)
{
	struct dhcps_context *ctx;
	struct dhcp_msg req;
	ip4_addr_t req_ip;
	ip4_addr_t offer_ip;
	uint8_t msg_type;
	uint32_t now_ms;
	int has_req_ip;
	int ok;
	u16_t copy_len;
	char mac_buf[18];
	char req_ip_buf[20];

	(void)pcb;
	(void)addr;
	(void)port;

	ctx = (struct dhcps_context *)arg;
	if (!ctx || !p) {
		if (p) {
			pbuf_free(p);
		}
		return;
	}

	if (p->tot_len < DHCP_OPTIONS_OFS) {
		pbuf_free(p);
		return;
	}
	memset(&req, 0, sizeof(req));
	copy_len = p->tot_len;
	if (copy_len > sizeof(req)) {
		copy_len = sizeof(req);
	}
	pbuf_copy_partial(p, &req, copy_len, 0);
	pbuf_free(p);

	if (req.op != DHCP_BOOTREQUEST || req.hlen != 6) {
		return;
	}

	if (dhcps_parse_option_u8(&req, DHCPS_OPTION_MSG_TYPE, &msg_type) != 0) {
		return;
	}

	now_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
	dhcps_release_expired(ctx, now_ms);

	req_ip.addr = 0;
	has_req_ip = (dhcps_parse_option_ip4(&req, DHCPS_OPTION_REQ_IP, &req_ip) == 0);
	dhcps_format_mac(req.chaddr, mac_buf, sizeof(mac_buf));
	if (has_req_ip) {
		dhcps_format_ip(&req_ip, req_ip_buf, sizeof(req_ip_buf));
		DHCPS_DEBUG("rx %s from mac=%s req_ip=%s\n", dhcps_msg_name(msg_type),
			    mac_buf, req_ip_buf);
	} else {
		DHCPS_DEBUG("rx %s from mac=%s\n", dhcps_msg_name(msg_type), mac_buf);
	}

	if (msg_type == DHCPS_MSG_DISCOVER) {
		ok = dhcps_alloc_ip_for_mac(ctx, req.chaddr,
					    has_req_ip ? &req_ip : NULL, &offer_ip);
		if (ok == 0) {
			dhcps_send_reply(ctx, &req, &offer_ip, DHCPS_MSG_OFFER);
		} else {
			DHCPS_DEBUG("no free lease for DISCOVER mac=%s\n", mac_buf);
		}
		return;
	}

	if (msg_type == DHCPS_MSG_REQUEST) {
		ok = dhcps_alloc_ip_for_mac(ctx, req.chaddr,
					    has_req_ip ? &req_ip : NULL, &offer_ip);
		if (ok != 0 || !dhcps_ip_in_pool(ctx, &offer_ip)) {
			offer_ip.addr = 0;
			dhcps_send_reply(ctx, &req, &offer_ip, DHCPS_MSG_NAK);
			DHCPS_DEBUG("NAK REQUEST mac=%s (alloc_fail_or_out_of_pool)\n",
				    mac_buf);
			return;
		}
		if (dhcps_bind_lease(ctx, req.chaddr, &offer_ip, now_ms) == 0) {
			dhcps_send_reply(ctx, &req, &offer_ip, DHCPS_MSG_ACK);
		} else {
			offer_ip.addr = 0;
			dhcps_send_reply(ctx, &req, &offer_ip, DHCPS_MSG_NAK);
			DHCPS_DEBUG("NAK REQUEST mac=%s (lease_table_full)\n", mac_buf);
		}
		return;
	}

	if (msg_type == DHCPS_MSG_RELEASE || msg_type == DHCPS_MSG_DECLINE) {
		dhcps_release_lease_by_mac(ctx, req.chaddr);
		return;
	}

	DHCPS_DEBUG("ignore unsupported msg=%u from mac=%s\n", msg_type, mac_buf);
}

/* 字符串转 IPv4，失败则回退到 fallback */
static int dhcps_str_to_ip4(const char *s, ip4_addr_t *out, const ip4_addr_t *fallback)
{
	if (s && ip4addr_aton(s, out)) {
		return 0;
	}
	*out = *fallback;
	return -1;
}

/* 对租约时间做上下限保护 */
static uint32_t dhcps_sanitize_lease_seconds(int seconds)
{
	if (seconds < DHCPS_LEASE_SECONDS_MIN) {
		return DHCPS_LEASE_SECONDS_MIN;
	}
	if (seconds > DHCPS_LEASE_SECONDS_MAX) {
		return DHCPS_LEASE_SECONDS_MAX;
	}
	return (uint32_t)seconds;
}

/*
 * 从 NVRAM/Kconfig 加载 DHCP Server 配置：
 * 1) 地址池范围与租约时长
 * 2) 网关策略（本机网关/自定义网关）
 * 3) DNS 下发地址
 */
static void dhcps_load_config(struct dhcps_context *ctx)
{
	char lease_start[20];
	char lease_end[20];
	char gateway[20];
	char dns1[20];
	char dns2[20];
	int lease_min;
	uint32_t gw_host;
	uint32_t ip_host;
	uint32_t mask_host;

	ctx->cfg.enable = CONFIG_APP_DHCP_SERVER_DEFAULT_ENABLE;
	ctx->cfg.use_local_gateway = CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW;
	lease_start[0] = '\0';
	lease_end[0] = '\0';
	gateway[0] = '\0';
	dns1[0] = '\0';
	dns2[0] = '\0';
	lease_min = CONFIG_APP_DHCP_SERVER_DEFAULT_LEASE_MINUTES;

#ifdef CONFIG_NVRAM_USE_FLASHDB
	ctx->cfg.enable = nvram_get_int("dhcps_enable", ctx->cfg.enable);
	ctx->cfg.use_local_gateway = nvram_get_int("dhcps_use_local_gw",
						   ctx->cfg.use_local_gateway);
	nvram_get_string("dhcps_start", lease_start, sizeof(lease_start),
			 CONFIG_APP_DHCP_SERVER_DEFAULT_START_IP);
	nvram_get_string("dhcps_end", lease_end, sizeof(lease_end),
			 CONFIG_APP_DHCP_SERVER_DEFAULT_END_IP);
	nvram_get_string("dhcps_gateway", gateway, sizeof(gateway),
			 CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY);
	nvram_get_string("dhcps_dns", dns1, sizeof(dns1),
			 CONFIG_APP_DHCP_SERVER_DEFAULT_DNS);
	nvram_get_string("dhcps_dns2", dns2, sizeof(dns2),
			 CONFIG_APP_DHCP_SERVER_DEFAULT_DNS2);
	lease_min = nvram_get_int("dhcps_lease_min", lease_min);
#else
	strncpy(lease_start, CONFIG_APP_DHCP_SERVER_DEFAULT_START_IP,
		sizeof(lease_start) - 1);
	lease_start[sizeof(lease_start) - 1] = '\0';
	strncpy(lease_end, CONFIG_APP_DHCP_SERVER_DEFAULT_END_IP,
		sizeof(lease_end) - 1);
	lease_end[sizeof(lease_end) - 1] = '\0';
	strncpy(gateway, CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY,
		sizeof(gateway) - 1);
	gateway[sizeof(gateway) - 1] = '\0';
	strncpy(dns1, CONFIG_APP_DHCP_SERVER_DEFAULT_DNS, sizeof(dns1) - 1);
	dns1[sizeof(dns1) - 1] = '\0';
	strncpy(dns2, CONFIG_APP_DHCP_SERVER_DEFAULT_DNS2, sizeof(dns2) - 1);
	dns2[sizeof(dns2) - 1] = '\0';
#endif

	dhcps_str_to_ip4(lease_start, &ctx->cfg.lease_start, &ctx->server_ip);
	dhcps_str_to_ip4(lease_end, &ctx->cfg.lease_end, &ctx->server_ip);
	ctx->cfg.lease_seconds = dhcps_sanitize_lease_seconds(lease_min * 60);

	if (ctx->cfg.use_local_gateway) {
		ctx->gateway = ctx->server_ip;
	} else {
		dhcps_str_to_ip4(gateway, &ctx->gateway, &ctx->server_ip);
		ip_host = dhcps_u32_from_ip4(&ctx->server_ip);
		mask_host = dhcps_u32_from_ip4(&ctx->netmask);
		gw_host = dhcps_u32_from_ip4(&ctx->gateway);
		if ((gw_host & mask_host) != (ip_host & mask_host)) {
			ctx->gateway = ctx->server_ip;
		}
	}
	dhcps_str_to_ip4(dns1, &ctx->dns1, &ctx->server_ip);
	dhcps_str_to_ip4(dns2, &ctx->dns2, &ctx->dns1);
}

/* 规范化地址池：保证同网段、顺序正确、并避开服务器自身 IP */
static void dhcps_fixup_pool(struct dhcps_context *ctx)
{
	uint32_t ip;
	uint32_t mask;
	uint32_t net;
	uint32_t start;
	uint32_t end;
	ip4_addr_t fallback_start;
	ip4_addr_t fallback_end;

	ip = dhcps_u32_from_ip4(&ctx->server_ip);
	mask = dhcps_u32_from_ip4(&ctx->netmask);
	net = ip & mask;
	start = dhcps_u32_from_ip4(&ctx->cfg.lease_start);
	end = dhcps_u32_from_ip4(&ctx->cfg.lease_end);

	dhcps_ip4_from_u32(&fallback_start, net | 100U);
	dhcps_ip4_from_u32(&fallback_end, net | 150U);

	if (((start & mask) != net) || ((end & mask) != net) || start > end) {
		ctx->cfg.lease_start = fallback_start;
		ctx->cfg.lease_end = fallback_end;
		start = dhcps_u32_from_ip4(&ctx->cfg.lease_start);
		end = dhcps_u32_from_ip4(&ctx->cfg.lease_end);
	}

	if (ip >= start && ip <= end) {
		if (ip == end && start < end) {
			end--;
		} else if (ip == start && start < end) {
			start++;
		} else {
			end = (start < ip) ? (ip - 1) : end;
		}
		dhcps_ip4_from_u32(&ctx->cfg.lease_start, start);
		dhcps_ip4_from_u32(&ctx->cfg.lease_end, end);
	}

	ctx->next_ip = dhcps_u32_from_ip4(&ctx->cfg.lease_start);
}

/* 在 tcpip 线程中执行真实初始化，避免跨线程操作 lwIP 内核对象 */
static void dhcps_init_cb(void *arg)
{
	struct dhcps_context *ctx;
	err_t err;
	int net_dhcp;
	char ip_buf[20];
	char start_buf[20];
	char end_buf[20];

	(void)arg;
	ctx = &g_dhcps;
	memset(ctx->leases, 0, sizeof(ctx->leases));

	ctx->netif = current_main_netif;
	if (!ctx->netif) {
		printf("[DHCPS] no netif, skip\n");
		return;
	}

#ifdef CONFIG_NVRAM_USE_FLASHDB
	net_dhcp = nvram_get_int("net_dhcp", 1);
	if (net_dhcp) {
		printf("[DHCPS] net_dhcp=1, skip DHCP server\n");
		return;
	}
#endif

	ctx->server_ip = *netif_ip4_addr(ctx->netif);
	ctx->netmask = *netif_ip4_netmask(ctx->netif);
	ctx->gateway = *netif_ip4_addr(ctx->netif);
	ctx->dns1 = *netif_ip4_addr(ctx->netif);
	ctx->dns2 = *netif_ip4_addr(ctx->netif);

	if (ip4_addr_isany_val(ctx->server_ip) || ip4_addr_isany_val(ctx->netmask)) {
		printf("[DHCPS] netif ip/mask invalid, skip\n");
		return;
	}

	dhcps_load_config(ctx);
	if (!ctx->cfg.enable) {
		printf("[DHCPS] disabled by config\n");
		return;
	}

	dhcps_fixup_pool(ctx);

	ctx->pcb = udp_new_ip_type(IPADDR_TYPE_V4);
	if (!ctx->pcb) {
		printf("[DHCPS] udp_new failed\n");
		return;
	}

	udp_bind_netif(ctx->pcb, ctx->netif);
	err = udp_bind(ctx->pcb, IP4_ADDR_ANY, DHCPS_SERVER_PORT);
	if (err != ERR_OK) {
		printf("[DHCPS] udp_bind failed: %d\n", (int)err);
		udp_remove(ctx->pcb);
		ctx->pcb = NULL;
		return;
	}

	udp_recv(ctx->pcb, dhcps_recv, ctx);
	ip4addr_ntoa_r(&ctx->server_ip, ip_buf, sizeof(ip_buf));
	ip4addr_ntoa_r(&ctx->cfg.lease_start, start_buf, sizeof(start_buf));
	ip4addr_ntoa_r(&ctx->cfg.lease_end, end_buf, sizeof(end_buf));
	printf("[DHCPS] started on %s, pool %s - %s, lease %lu sec\n",
	       ip_buf, start_buf, end_buf,
	       (unsigned long)ctx->cfg.lease_seconds);
}

/* 对外启动入口：通过 tcpip_callback 切换到 lwIP 线程 */
void app_dhcp_server_start(void)
{
	err_t err;

	err = tcpip_callback(dhcps_init_cb, NULL);
	if (err != ERR_OK) {
		printf("[DHCPS] tcpip_callback failed: %d\n", (int)err);
	}
}

/* 对外状态查询接口（无锁快照，供 shell/web 展示） */
int app_dhcp_server_get_status(struct app_dhcps_status *out)
{
	struct dhcps_context *ctx;
	int i;

	if (!out) {
		return -1;
	}

	memset(out, 0, sizeof(*out));
	ctx = &g_dhcps;

	out->running = (ctx->pcb != NULL) ? 1 : 0;
	out->enabled = ctx->cfg.enable ? 1 : 0;
	out->use_local_gateway = ctx->cfg.use_local_gateway ? 1 : 0;
	out->server_ip = ctx->server_ip;
	out->pool_start = ctx->cfg.lease_start;
	out->pool_end = ctx->cfg.lease_end;
	out->gateway = ctx->gateway;
	out->dns1 = ctx->dns1;
	out->dns2 = ctx->dns2;
	out->lease_seconds = ctx->cfg.lease_seconds;

	for (i = 0; i < DHCPS_MAX_LEASES; i++) {
		if (ctx->leases[i].used) {
			out->lease_count++;
		}
	}

	return 0;
}

/* 对外租约查询接口（返回有效租约条目数） */
int app_dhcp_server_get_leases(struct app_dhcps_lease_info *out, int max_cnt)
{
	struct dhcps_context *ctx;
	int i;
	int n;
	uint32_t now_ms;
	int32_t left;

	if (!out || max_cnt <= 0) {
		return -1;
	}

	ctx = &g_dhcps;
	now_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
	n = 0;

	for (i = 0; i < DHCPS_MAX_LEASES && n < max_cnt; i++) {
		if (!ctx->leases[i].used) {
			continue;
		}
		out[n].used = 1;
		memcpy(out[n].mac, ctx->leases[i].mac, sizeof(out[n].mac));
		out[n].ip = ctx->leases[i].ip;
		left = (int32_t)(ctx->leases[i].expire_ms - now_ms);
		out[n].expire_ms_left = (left > 0) ? (uint32_t)left : 0;
		n++;
	}

	return n;
}

/* 对外清空租约接口 */
int app_dhcp_server_clear_leases(void)
{
	struct dhcps_context *ctx;

	ctx = &g_dhcps;
	memset(ctx->leases, 0, sizeof(ctx->leases));
	ctx->next_ip = dhcps_u32_from_ip4(&ctx->cfg.lease_start);
	return 0;
}
