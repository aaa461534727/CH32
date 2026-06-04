#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/opt.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/tcpip.h"

#include "network.h"
#include "nvram_api.h"
#include "modem_manager.h"

#if IP_NAT
#include "ip_nat_api.h"
#endif

#ifdef CONFIG_APP_NET_POLICY

#define NET_POLICY_TASK_NAME "net_policy"
#define NET_POLICY_STACK_WORDS (2048 / 4)
#define NET_POLICY_TASK_PRIO 2

enum net_policy_wan {
	NET_POLICY_WAN_NONE = 0,
	NET_POLICY_WAN_ETH = 1,
	NET_POLICY_WAN_LTE = 2,
};

static TaskHandle_t g_net_policy_task;
static volatile enum net_policy_wan g_net_policy_target_wan = NET_POLICY_WAN_NONE;
static volatile enum net_policy_wan g_net_policy_applied_wan = NET_POLICY_WAN_NONE;
static void net_policy_remove_nat_for_lte(struct netif *lte_if);

static int net_policy_nat_allowed(void)
{
	char work_mode[16];
	nvram_get_string("modem_work_mode", work_mode, sizeof(work_mode), "nic");
	return (strcmp(work_mode, "router") == 0) ? 1 : 0;
}

static struct netif *net_policy_find_lte_netif(void)
{
	struct netif *it;
	NETIF_FOREACH(it)
	{
		if ((it->name[0] == 'e') && (it->name[1] == 'c')) {
			return it;
		}
	}
	return NULL;
}

static int net_policy_netif_ready(const struct netif *netif)
{
	if (netif == NULL) {
		return 0;
	}
	if (!netif_is_up(netif) || !netif_is_link_up(netif)) {
		return 0;
	}
	if (ip4_addr_isany_val(*netif_ip4_addr(netif))) {
		return 0;
	}
	return 1;
}

static void net_policy_apply_nat_for_lte(struct netif *eth_if, struct netif *lte_if)
{
#if IP_NAT
	ip_nat_entry_t entry;
	ip4_addr_t lan_ip;
	ip4_addr_t lan_mask;
	ip4_addr_t lan_net;
	err_t err;

	if (!net_policy_nat_allowed()) {
		net_policy_remove_nat_for_lte(lte_if);
		return;
	}

	if ((eth_if == NULL) || (lte_if == NULL)) {
		return;
	}
	lan_ip = *netif_ip4_addr(eth_if);
	lan_mask = *netif_ip4_netmask(eth_if);
	if (ip4_addr_isany_val(lan_ip) || ip4_addr_isany_val(lan_mask)) {
		return;
	}

	memset(&entry, 0, sizeof(entry));
	lan_net.addr = lan_ip.addr & lan_mask.addr;
	entry.in_if = eth_if;
	entry.out_if = lte_if;
	entry.source_net = lan_net;
	entry.source_netmask = lan_mask;
	IP4_ADDR(&entry.dest_net, 0, 0, 0, 0);
	IP4_ADDR(&entry.dest_netmask, 0, 0, 0, 0);

	ip_nat_remove(lte_if);
	err = ip_nat_add(&entry);
	if (err != ERR_OK) {
		printf("[NETPOL] NAT add failed: %d\r\n", (int)err);
	}
#else
	(void)eth_if;
	(void)lte_if;
#endif
}

static void net_policy_remove_nat_for_lte(struct netif *lte_if)
{
#if IP_NAT
	if (lte_if != NULL) {
		ip_nat_remove(lte_if);
	}
#else
	(void)lte_if;
#endif
}

static void net_policy_apply_cb(void *ctx)
{
	enum net_policy_wan target = g_net_policy_target_wan;
	struct netif *eth_if = &lwip_eth_netif;
	struct netif *lte_if = net_policy_find_lte_netif();
	struct netif *wan_if = NULL;
	enum net_policy_wan applied = NET_POLICY_WAN_NONE;

	(void)ctx;

	if (target == NET_POLICY_WAN_LTE) {
		if (net_policy_netif_ready(lte_if)) {
			wan_if = lte_if;
			applied = NET_POLICY_WAN_LTE;
		} else if (net_policy_netif_ready(eth_if)) {
			wan_if = eth_if;
			applied = NET_POLICY_WAN_ETH;
		}
	} else {
		if (net_policy_netif_ready(eth_if)) {
			wan_if = eth_if;
			applied = NET_POLICY_WAN_ETH;
		} else if (net_policy_netif_ready(lte_if)) {
			wan_if = lte_if;
			applied = NET_POLICY_WAN_LTE;
		}
	}

	if (wan_if != NULL) {
		netif_set_default(wan_if);
	}

	if ((applied == NET_POLICY_WAN_LTE) && net_policy_netif_ready(eth_if)) {
		net_policy_apply_nat_for_lte(eth_if, lte_if);
	} else {
		net_policy_remove_nat_for_lte(lte_if);
	}

	if (applied != g_net_policy_applied_wan) {
		printf("[NETPOL] WAN switched: %s\r\n",
		       (applied == NET_POLICY_WAN_LTE) ? "LTE(ec*)" :
		       (applied == NET_POLICY_WAN_ETH) ? "ETH(en*)" : "NONE");
		g_net_policy_applied_wan = applied;
	}
}

static void net_policy_task(void *arg)
{
	enum net_policy_wan last_target = NET_POLICY_WAN_NONE;
	uint32_t force_reapply_tick = 0;

	(void)arg;

	while (1) {
		char priority[16];
		enum net_policy_wan target = NET_POLICY_WAN_ETH;
		struct modem_lte_info lte_info;
		int lte_connected = 0;

		nvram_get_string("net_priority", priority, sizeof(priority), "eth");
#ifdef CONFIG_APP_MCM
		memset(&lte_info, 0, sizeof(lte_info));
		modem_manager_get_lte_info(&lte_info);
		lte_connected = (strcmp(lte_info.status, "connected") == 0);
#endif

		if ((strcmp(priority, "lte") == 0) && lte_connected) {
			target = NET_POLICY_WAN_LTE;
		} else if (strcmp(priority, "lte") == 0) {
			target = NET_POLICY_WAN_LTE;
		} else {
			target = NET_POLICY_WAN_ETH;
		}

		g_net_policy_target_wan = target;
		if ((target != last_target) || (force_reapply_tick == 0U)) {
			tcpip_callback(net_policy_apply_cb, NULL);
			last_target = target;
			force_reapply_tick = 5U;
		} else {
			force_reapply_tick--;
			if (force_reapply_tick == 0U) {
				tcpip_callback(net_policy_apply_cb, NULL);
			}
		}

		vTaskDelay(pdMS_TO_TICKS(CONFIG_APP_NET_POLICY_POLL_MS));
	}
}

void net_policy_manager_start_task(void)
{
	if (g_net_policy_task != NULL) {
		return;
	}
	if (xTaskCreate(net_policy_task, NET_POLICY_TASK_NAME,
			NET_POLICY_STACK_WORDS, NULL, NET_POLICY_TASK_PRIO,
			&g_net_policy_task) != pdPASS) {
		printf("[NETPOL] task create failed\r\n");
		g_net_policy_task = NULL;
	}
}

#endif /* CONFIG_APP_NET_POLICY */
