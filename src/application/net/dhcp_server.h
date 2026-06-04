#ifndef __APP_DHCP_SERVER_H__
#define __APP_DHCP_SERVER_H__

#include <stdint.h>
#include "lwip/ip4_addr.h"

/* 当前 DHCP Server 最多维护的租约数量 */
#define APP_DHCPS_MAX_LEASES 8

/* DHCP Server 运行状态快照（供 shell/web 查询） */
struct app_dhcps_status {
	int running;               /* UDP 67 端口是否已监听 */
	int enabled;               /* 配置层是否启用 */
	int use_local_gateway;     /* 是否下发“本机IP作为网关” */
	ip4_addr_t server_ip;      /* DHCP Server 本机地址 */
	ip4_addr_t pool_start;     /* 地址池起始地址 */
	ip4_addr_t pool_end;       /* 地址池结束地址 */
	ip4_addr_t gateway;        /* 下发给客户端的网关 */
	ip4_addr_t dns1;           /* 下发给客户端的 DNS */
	ip4_addr_t dns2;           /* 下发给客户端的备用 DNS */
	uint32_t lease_seconds;    /* 租约时长（秒） */
	uint8_t lease_count;       /* 当前已占用租约数量 */
};

/* 单条租约信息（供 shell/web 展示） */
struct app_dhcps_lease_info {
	uint8_t used;
	uint8_t mac[6];
	ip4_addr_t ip;
	uint32_t expire_ms_left;   /* 剩余过期时间（毫秒） */
};

/* 启动 DHCP Server（在 tcpip 线程中完成初始化） */
void app_dhcp_server_start(void);
/* 获取服务状态，成功返回 0 */
int app_dhcp_server_get_status(struct app_dhcps_status *out);
/* 获取租约列表，返回条目数，失败返回负数 */
int app_dhcp_server_get_leases(struct app_dhcps_lease_info *out, int max_cnt);
/* 清空租约表，成功返回 0 */
int app_dhcp_server_clear_leases(void);

#endif /* __APP_DHCP_SERVER_H__ */
