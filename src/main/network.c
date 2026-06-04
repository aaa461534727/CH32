#include "network.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include <nvram_api.h>

#ifdef CONFIG_DRIVER_USB
#include "usbd_core.h"
#endif

#ifdef CONFIG_LWIP_CORE

#include "application.h"

#ifndef CONFIG_LWIP_DEFAULT_DHCP_ENABLE
#define CONFIG_LWIP_DEFAULT_DHCP_ENABLE 1
#endif
#ifndef CONFIG_LWIP_DEFAULT_IP
#define CONFIG_LWIP_DEFAULT_IP "192.168.1.10"
#endif
#ifndef CONFIG_LWIP_DEFAULT_NETMASK
#define CONFIG_LWIP_DEFAULT_NETMASK "255.255.255.0"
#endif
#ifndef CONFIG_LWIP_DEFAULT_GATEWAY
#define CONFIG_LWIP_DEFAULT_GATEWAY "192.168.1.1"
#endif
#ifndef CONFIG_LWIP_DEFAULT_DNS1
#define CONFIG_LWIP_DEFAULT_DNS1 "223.5.5.5"
#endif
#ifndef CONFIG_LWIP_DEFAULT_DNS2
#define CONFIG_LWIP_DEFAULT_DNS2 "114.114.114.114"
#endif
#ifndef CONFIG_LWIP_DEFAULT_HOSTNAME
#define CONFIG_LWIP_DEFAULT_HOSTNAME "OrayOS-Tiny"
#endif

struct netif lwip_eth_netif;
struct netif *current_main_netif;

#ifdef CONFIG_LWIP_BRIDGE_IF
#include "netif/bridgeif.h"
int add_rndis_to_bridgeif(struct netif *lwip_bridge_netif);
struct netif lwip_bridge_netif;

#endif

TaskHandle_t LwipTaskHandler;
char g_lwip_hostname[64] = CONFIG_LWIP_DEFAULT_HOSTNAME;

#ifdef CONFIG_DRIVER_ETH
static void eth_link_task_wrapper(void *arg)
{
	struct {
		struct netif *netif;
		struct netif *main_netif;
		int use_dhcp;
	} *p = arg;

	eth_link_status_thread(p->netif, p->main_netif, p->use_dhcp);
}
#endif

void lwip_init_task(void *pvParameters)
{
	ip4_addr_t ipaddr;
	ip4_addr_t netmask;
	ip4_addr_t gw;

	/* Enable RNG for random number generation */
	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_RNG, ENABLE);
	RNG_Cmd(ENABLE);
	printf("[LwIP] RNG enabled\r\n");

	/* Configure IP address from NVRAM */
	/* Force IP for testing bridge connectivity */
	int net_dhcp = CONFIG_LWIP_DEFAULT_DHCP_ENABLE;
	char ip_str[16];
	char mask_str[16];
	char gw_str[16];

	net_dhcp = nvram_get_int("net_dhcp", CONFIG_LWIP_DEFAULT_DHCP_ENABLE);
	nvram_get_string("net_ip", ip_str, 16, CONFIG_LWIP_DEFAULT_IP);
	nvram_get_string("net_mask", mask_str, 16, CONFIG_LWIP_DEFAULT_NETMASK);
	nvram_get_string("net_gw", gw_str, 16, CONFIG_LWIP_DEFAULT_GATEWAY);
#ifdef CONFIG_LWIP_BRIDGE_IF
	int net_bridge;
	net_bridge = nvram_get_int("net_bridge", 0);
#endif

#ifdef CONFIG_LWIP_DNS
	char dns1_str[16], dns2_str[16];
	nvram_get_string("net_dns", dns1_str, 16, CONFIG_LWIP_DEFAULT_DNS1);
	nvram_get_string("net_dns2", dns2_str, 16, CONFIG_LWIP_DEFAULT_DNS2);
#endif

	if (net_dhcp) {
		IP4_ADDR(&ipaddr, 0, 0, 0, 0);
		IP4_ADDR(&netmask, 0, 0, 0, 0);
		IP4_ADDR(&gw, 0, 0, 0, 0);
	} else {
		if (!ipaddr_aton(ip_str, &ipaddr) &&
		    !ipaddr_aton(CONFIG_LWIP_DEFAULT_IP, &ipaddr)) {
			IP4_ADDR(&ipaddr, 192, 168, 1, 10);
		}
		if (!ipaddr_aton(mask_str, &netmask) &&
		    !ipaddr_aton(CONFIG_LWIP_DEFAULT_NETMASK, &netmask)) {
			IP4_ADDR(&netmask, 255, 255, 255, 0);
		}
		if (!ipaddr_aton(gw_str, &gw) &&
		    !ipaddr_aton(CONFIG_LWIP_DEFAULT_GATEWAY, &gw)) {
			IP4_ADDR(&gw, 192, 168, 1, 1);
		}
#ifdef CONFIG_LWIP_DNS
		ip4_addr_t dns_addr;

		/* Primary DNS */
		if (ipaddr_aton(dns1_str, &dns_addr)) {
			dns_setserver(0, &dns_addr);
			printf("[Network] DNS1: %s\r\n", dns1_str);
		} else {
			if (!ipaddr_aton(CONFIG_LWIP_DEFAULT_DNS1, &dns_addr)) {
				IP4_ADDR(&dns_addr, 223, 5, 5, 5);
			}
			dns_setserver(0, &dns_addr);
		}

		/* Secondary DNS */
		if (ipaddr_aton(dns2_str, &dns_addr)) {
			dns_setserver(1, &dns_addr);
			printf("[Network] DNS2: %s\r\n", dns2_str);
		} else {
			if (!ipaddr_aton(CONFIG_LWIP_DEFAULT_DNS2, &dns_addr)) {
				IP4_ADDR(&dns_addr, 114, 114, 114, 114);
			}
			dns_setserver(1, &dns_addr);
		}
#endif
	}

	printf("[Network] Config: %s, IP: %s\r\n", net_dhcp ? "DHCP" : "Static",
	       net_dhcp ? "Auto" : ip_str);

	/* Initialize LwIP stack */
	tcpip_init(NULL, NULL);
	printf("[LwIP] Init done\r\n");

#ifdef CONFIG_USB_DEVICE
	printf("[USB] Initializing USB Device...\r\n");
	extern void usb_device_init(void);
	usb_device_init();
#endif

	/* Add Ethernet port (eth0) - No IP */
	netif_add(&lwip_eth_netif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4,
		  NULL, &ethernetif_init, &tcpip_input);

	netif_set_up(&lwip_eth_netif);

	/* set main interface is ethernet */
	current_main_netif = &lwip_eth_netif;

#ifdef CONFIG_LWIP_BRIDGE_IF
	/* Prepare Bridge (br0) */
	/* Reduced FDB size to save memory and avoid HardFaults from large allocations */
	static bridgeif_initdata_t bridge_init_data = BRIDGEIF_INITDATA2(
		2, 128, 8, 0x02, 0x00, 0x00, 0x00, 0x00, 0x10);

	/* Add Bridge interface with IP configuration */
	if (netif_add(&lwip_bridge_netif, IP4_ADDR_ANY4, IP4_ADDR_ANY4,
		      IP4_ADDR_ANY4, &bridge_init_data, &bridgeif_init,
		      &tcpip_input) == NULL) {
		printf("[LwIP] Error adding bridge interface!\r\n");
	}

	netif_set_up(&lwip_bridge_netif);
	netif_set_link_up(&lwip_bridge_netif);

	/* set main interface is bridge */
	current_main_netif = &lwip_bridge_netif;

	/* Add ports to bridge */
	if (bridgeif_add_port(&lwip_bridge_netif, &lwip_eth_netif) != ERR_OK) {
		printf("[LwIP] Error adding eth0 to bridge!\r\n");
	}

#ifdef CONFIG_USB_DEVICE_RNDIS
	add_rndis_to_bridgeif(&lwip_bridge_netif);
#endif

#endif /* CONFIG_LWIP_BRIDGE_IF */

#if LWIP_NETIF_HOSTNAME
#ifdef CONFIG_NVRAM_USE_FLASHDB
	nvram_get_string("hostname", g_lwip_hostname, sizeof(g_lwip_hostname),
			 CONFIG_LWIP_DEFAULT_HOSTNAME);
#endif

	current_main_netif->hostname = g_lwip_hostname;
	printf("[LwIP] Hostname: %s\r\n", g_lwip_hostname);
#endif

	if (net_dhcp) {
#ifdef CONFIG_LWIP_DHCP
		printf("[LwIP] Starting DHCP on %c%c%d...\n",
	       current_main_netif->name[0], current_main_netif->name[1],
	      current_main_netif->num);
		err_t err = dhcp_start(current_main_netif);
		if (err == ERR_OK) {
			printf("[LwIP] DHCP started successfully\n");
		} else {
			printf("[LwIP] DHCP start FAILED: %d\n", (int)err);
		}
#else
		printf("[LwIP] DHCP no support \n");
#endif /* CONFIG_LWIP_DHCP */
	} else {
		netif_set_ipaddr(current_main_netif, &ipaddr);
		netif_set_netmask(current_main_netif, &netmask);
		netif_set_gw(current_main_netif, &gw);
		printf("[LwIP] main interface %s%d Initialized - IP: %d.%d.%d.%d\r\n",
		       current_main_netif->name, current_main_netif->num,
		       ip4_addr1(netif_ip4_addr(current_main_netif)),
		       ip4_addr2(netif_ip4_addr(current_main_netif)),
		       ip4_addr3(netif_ip4_addr(current_main_netif)),
		       ip4_addr4(netif_ip4_addr(current_main_netif)));
	}

	netif_set_default(current_main_netif);

#ifdef CONFIG_LWIP_IPV6
	/* Create IPv6 link-local address */
	netif_create_ip6_linklocal_address(current_main_netif, 1);
	printf("[LwIP] IPv6 Link-Local address created\r\n");

	/* Enable IPv6 auto-configuration (SLAAC) */
	netif_set_ip6_autoconfig_enabled(current_main_netif, 1);
	printf("[LwIP] IPv6 SLAAC enabled\r\n");
#endif

	/* Initialize Application */
	application_init();

#ifdef CONFIG_DRIVER_ETH
	static struct {
		struct netif *netif;
		struct netif *main_netif;
		int use_dhcp;
	} link_args;

	link_args.netif = &lwip_eth_netif;
	link_args.main_netif = current_main_netif;
	link_args.use_dhcp = net_dhcp;

	xTaskCreate(eth_link_task_wrapper, "eth_link",
		    1024 / 4, &link_args, tskIDLE_PRIORITY + 2, NULL);

	/* Current task becomes the RX thread — never returns */
	eth_rx_thread(&lwip_eth_netif);
#else
	while (1)
		vTaskDelay(1000 / portTICK_PERIOD_MS);
#endif
}

void network_init(void)
{
	xTaskCreate((TaskFunction_t)lwip_init_task, "network",
		    (uint16_t)(1024 * 4) / 4, NULL, (UBaseType_t)15,
		    &LwipTaskHandler);
}

#endif /* CONFIG_LWIP_CORE */
