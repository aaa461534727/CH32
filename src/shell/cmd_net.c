#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

#ifdef CONFIG_LWIP_CORE
#include "lwip/dns.h"
#include "lwip/inet_chksum.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/prot/icmp.h"
#include "lwip/prot/ip.h"
#include "lwip/raw.h"
#include "lwip/stats.h"
#include "lwip/timeouts.h"
#ifdef CONFIG_LWIP_DHCP
#include "lwip/dhcp.h"
#ifdef CONFIG_LWIP_IPV6_DHCP6
#include "lwip/dhcp6.h"
#endif
#endif
#ifdef CONFIG_LWIP_IP_ROUTE
#include "ip4_route_api.h"
#endif
#ifdef CONFIG_LWIP_IP6_ROUTE
#include "ip6_route_api.h"
#include "ip6_route_table.h"
#endif
#ifdef CONFIG_LWIP_TCPDUMP_SIMPLE
#include "tcpdump_simple.h"
#endif

extern struct netif lwip_eth_netif;

int cmd_ifconfig(int argc, char **argv)
{
	struct netif *netif;

	if (argc >= 4) {
		/* ifconfig <name> <ip> <netmask> [gateway] */
		ip4_addr_t ip, mask, gw;

		netif = netif_find(argv[1]);
		if (netif == NULL) {
			printf("Interface %s not found\r\n", argv[1]);
			return 0;
		}

		if (!ip4addr_aton(argv[2], &ip)) {
			printf("Invalid IP address: %s\r\n", argv[2]);
			return 0;
		}
		if (!ip4addr_aton(argv[3], &mask)) {
			printf("Invalid netmask: %s\r\n", argv[3]);
			return 0;
		}
		if (argc >= 5) {
			if (!ip4addr_aton(argv[4], &gw)) {
				printf("Invalid gateway: %s\r\n", argv[4]);
				return 0;
			}
		} else {
			IP4_ADDR(&gw, 0, 0, 0, 0);
		}

		netif_set_addr(netif, &ip, &mask, &gw);
		printf("Interface %s IP address set to %s\r\n", argv[1],
		       ip4addr_ntoa(&ip));
		return 0;
	}

	if (argc == 3) {
		/* ifconfig <name> up/down */
		netif = netif_find(argv[1]);
		if (netif == NULL) {
			printf("Interface %s not found\r\n", argv[1]);
			return 0;
		}

		if (strcmp(argv[2], "up") == 0) {
			netif_set_up(netif);
			printf("Interface %s is up\r\n", argv[1]);
			return 0;
		} else if (strcmp(argv[2], "down") == 0) {
			netif_set_down(netif);
			printf("Interface %s is down\r\n", argv[1]);
			return 0;
		} else {
			printf("Unknown command: %s. Use 'up' or 'down'.\r\n",
			       argv[2]);
			return 0;
		}
	}

	/* Show information for all interfaces */
	NETIF_FOREACH(netif)
	{
		printf("%c%c%d:\r\n", netif->name[0], netif->name[1],
		       netif->num);
		if (netif->hwaddr_len > 0) {
			printf("  HWaddr: ");
			for (int i = 0; i < netif->hwaddr_len; i++) {
				printf("%02X%s", netif->hwaddr[i],
				       (i == netif->hwaddr_len - 1) ? "" : ":");
			}
			printf("\r\n");
		}
		printf("  IPv4:   %s\r\n", ip4addr_ntoa(netif_ip4_addr(netif)));
		printf("  Mask:   %s\r\n",
		       ip4addr_ntoa(netif_ip4_netmask(netif)));
		printf("  GW:     %s\r\n", ip4addr_ntoa(netif_ip4_gw(netif)));

#ifdef CONFIG_LWIP_IPV6
		for (int i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
			if (!ip6_addr_isinvalid(
				    netif_ip6_addr_state(netif, i))) {
				const char *state_str = "UNKNOWN";
				int state = netif_ip6_addr_state(netif, i);
				if (ip6_addr_istentative(state)) {
					state_str = "TENTATIVE";
				} else if (ip6_addr_ispreferred(state)) {
					state_str = "PREFERRED";
				} else if (ip6_addr_isdeprecated(state)) {
					state_str = "DEPRECATED";
				} else if (ip6_addr_isvalid(state)) {
					state_str = "VALID";
				}
				printf("  IPv6:   %s (%s)\r\n",
				       ip6addr_ntoa(netif_ip6_addr(netif, i)),
				       state_str);
			}
		}
#endif
		printf("  MTU:    %d\r\n", netif->mtu);
		printf("  Flags:  %s%s%s%s%s%s%s\r\n",
		       (netif == netif_default) ? "DEFAULT " : "",
		       (netif->flags & NETIF_FLAG_UP) ? "UP " : "",
		       (netif->flags & NETIF_FLAG_LINK_UP) ? "LINK_UP " : "",
		       (netif->flags & NETIF_FLAG_BROADCAST) ? "BROADCAST " :
							       "",
		       (netif->flags & NETIF_FLAG_ETHARP) ? "ETHARP " : "",
		       (netif->flags & NETIF_FLAG_ETHERNET) ? "ETHERNET " : "",
		       (netif->flags & NETIF_FLAG_IGMP) ? "IGMP" : "");
		printf("\r\n");
	}

	return 0;
}

/* Ping implementation */
static volatile int ping_recv_flag;
static volatile uint32_t ping_recv_ms;
static uint16_t ping_seq_num;
#ifdef CONFIG_LWIP_DNS
static volatile int ping_dns_found;
static ip_addr_t ping_dns_addr;
#endif

static uint8_t ping_recv_callback(void *arg, struct raw_pcb *pcb,
				  struct pbuf *p, const ip_addr_t *addr)
{
	struct icmp_echo_hdr *iecho;
	struct ip_hdr *iphdr;
	int iphdr_len;

	(void)arg;
	(void)pcb;
	(void)addr;

	if (p->tot_len >= (PBUF_IP_HLEN + sizeof(struct icmp_echo_hdr))) {
		iphdr = (struct ip_hdr *)p->payload;
		iphdr_len = IPH_HL(iphdr) * 4;

		iecho = (struct icmp_echo_hdr *)((uint8_t *)p->payload +
						 iphdr_len);

		if ((iecho->type == ICMP_ER) && (iecho->id == 0x1234) &&
		    (iecho->seqno == lwip_htons(ping_seq_num))) {
			ping_recv_flag = 1;
			ping_recv_ms = sys_now();
			pbuf_free(p);
			return 1;
		}
	}
	return 0;
}

#ifdef CONFIG_LWIP_DNS
static void ping_dns_found_cb(const char *name, const ip_addr_t *ipaddr,
			      void *callback_arg)
{
	(void)name;
	(void)callback_arg;
	if (ipaddr) {
		ping_dns_addr = *ipaddr;
		ping_dns_found = 1;
	} else {
		ping_dns_found = -1;
	}
}
#endif

int cmd_ping(int argc, char **argv)
{
	ip_addr_t target_addr;
	struct raw_pcb *ping_pcb;
	struct pbuf *p;
	struct icmp_echo_hdr *iecho;
	int count = 4;
	int i;
	int recv_count = 0;
	uint32_t send_ms;
	uint32_t min_ms = 0xFFFFFFFF, max_ms = 0, total_ms = 0;

	if (argc < 2) {
		printf("Usage: ping <ip_address> [count]\r\n");
		return 0;
	}

	if (!ipaddr_aton(argv[1], &target_addr)) {
#ifdef CONFIG_LWIP_DNS
		printf("Resolving %s...\r\n", argv[1]);
		ping_dns_found = 0;
		err_t err = dns_gethostbyname(argv[1], &target_addr,
					      ping_dns_found_cb, NULL);
		if (err == ERR_OK) {
			/* Cached */
		} else if (err == ERR_INPROGRESS) {
			/* Wait for callback (timeout 4s) */
			uint32_t timeout = 4000;
			while (ping_dns_found == 0 && timeout > 0) {
				vTaskDelay(pdMS_TO_TICKS(10));
				timeout -= 10;
			}
			if (ping_dns_found == 1) {
				target_addr = ping_dns_addr;
			} else {
				printf("DNS resolution failed for %s\r\n",
				       argv[1]);
				return 0;
			}
		} else {
			printf("DNS resolution error: %d\r\n", err);
			return 0;
		}
#else
		printf("Invalid IP address: %s\r\n", argv[1]);
		return 0;
#endif
	}

	if (argc >= 3) {
		count = atoi(argv[2]);
		if (count <= 0 || count > 100)
			count = 4;
	}

	printf("PING %s: %d data bytes\r\n", ipaddr_ntoa(&target_addr), 32);

	/* Create RAW PCB for ICMP */
	ping_pcb = raw_new(IP_PROTO_ICMP);
	if (ping_pcb == NULL) {
		printf("Failed to create ICMP PCB\r\n");
		return 0;
	}
	raw_recv(ping_pcb, ping_recv_callback, NULL);
	raw_bind(ping_pcb, IP_ADDR_ANY);

	for (i = 0; i < count; i++) {
		ping_seq_num = i + 1;
		ping_recv_flag = 0;

		/* Allocate packet */
		p = pbuf_alloc(PBUF_IP, sizeof(struct icmp_echo_hdr) + 32,
			       PBUF_RAM);
		if (p == NULL) {
			printf("Failed to allocate pbuf\r\n");
			break;
		}

		/* Build ICMP echo request */
		iecho = (struct icmp_echo_hdr *)p->payload;
		iecho->type = ICMP_ECHO;
		iecho->code = 0;
		iecho->chksum = 0;
		iecho->id = 0x1234;
		iecho->seqno = lwip_htons(ping_seq_num);

		/* Fill payload with pattern */
		memset((uint8_t *)p->payload + sizeof(struct icmp_echo_hdr),
		       0xAB, 32);

		/* Calculate checksum */
		iecho->chksum = inet_chksum(iecho, p->tot_len);

		/* Send packet */
		send_ms = sys_now();
		if (raw_sendto(ping_pcb, p, &target_addr) != ERR_OK) {
			printf("Send failed\r\n");
			pbuf_free(p);
			continue;
		}
		pbuf_free(p);

		/* Wait for reply (timeout 2 seconds) */
		uint32_t timeout = 2000;
		while (!ping_recv_flag && timeout > 0) {
			vTaskDelay(pdMS_TO_TICKS(10));
			timeout -= 10;
		}

		if (ping_recv_flag) {
			uint32_t rtt_ms = ping_recv_ms - send_ms;
			printf("%d bytes from %s: icmp_seq=%d time=%lu ms\r\n",
			       32, ipaddr_ntoa(&target_addr), ping_seq_num,
			       (unsigned long)rtt_ms);
			recv_count++;
			total_ms += rtt_ms;
			if (rtt_ms < min_ms)
				min_ms = rtt_ms;
			if (rtt_ms > max_ms)
				max_ms = rtt_ms;
		} else {
			printf("Request timeout for icmp_seq %d\r\n",
			       ping_seq_num);
		}

		/* Wait between pings */
		if (i < count - 1)
			vTaskDelay(pdMS_TO_TICKS(1000));
	}

	raw_remove(ping_pcb);

	/* Statistics */
	printf("\r\n--- %s ping statistics ---\r\n", ipaddr_ntoa(&target_addr));
	printf("%d packets transmitted, %d received, %d%% packet loss\r\n",
	       count, recv_count, ((count - recv_count) * 100) / count);
	if (recv_count > 0) {
		uint32_t avg_ms = total_ms / recv_count;
		printf("rtt min/avg/max = %lu/%lu/%lu ms\r\n",
		       (unsigned long)min_ms, (unsigned long)avg_ms,
		       (unsigned long)max_ms);
	}

	return 0;
}

#ifdef CONFIG_LWIP_DNS
int cmd_nslookup(int argc, char **argv)
{
	ip_addr_t addr;

	if (argc < 2) {
		printf("Usage: nslookup <hostname>\r\n");
		printf("DNS Server: %s\r\n", ipaddr_ntoa(dns_getserver(0)));
		return 0;
	}

	/* Try to resolve hostname */
	err_t err = dns_gethostbyname(argv[1], &addr, NULL, NULL);
	if (err == ERR_OK) {
		printf("%s: %s\r\n", argv[1], ipaddr_ntoa(&addr));
	} else if (err == ERR_INPROGRESS) {
		printf("DNS lookup in progress... (use callback in real app)\r\n");
	} else {
		printf("DNS lookup failed for %s\r\n", argv[1]);
	}

	return 0;
}
#endif

#ifdef CONFIG_LWIP_DHCP
int cmd_dhcp(int argc, char **argv)
{
	struct netif *netif = &lwip_eth_netif;

	if (argc >= 2) {
		if (strcmp(argv[1], "v6") == 0) {
#ifdef CONFIG_LWIP_IPV6_DHCP6
			if (argc < 3) {
				printf("Usage: dhcp v6 <start|stop|state>\r\n");
				return 0;
			}
			if (strcmp(argv[2], "start") == 0) {
				dhcp6_enable_stateful(netif);
				printf("DHCPv6 stateful client started\r\n");
			} else if (strcmp(argv[2], "stop") == 0) {
				dhcp6_disable(netif);
				printf("DHCPv6 client stopped\r\n");
			} else if (strcmp(argv[2], "state") == 0) {
				/* Check whether dhcp6 state data is attached. */
				if (netif_dhcp6_data(netif)) {
					printf("DHCPv6 is active\r\n");
				} else {
					printf("DHCPv6 is not active\r\n");
				}
			}
#else
			printf("DHCPv6 not enabled in Kconfig\r\n");
#endif
			return 0;
		}

		if (strcmp(argv[1], "start") == 0) {
			if (!netif_is_up(netif)) {
				printf("Error: Interface is down\r\n");
				return 0;
			}
			if (!netif_is_link_up(netif)) {
				printf("Warning: Link is down\r\n");
			}
			err_t err = dhcp_start(netif);
			if (err == ERR_OK)
				printf("DHCP client started\r\n");
			else
				printf("DHCP start failed: %d\r\n", err);
		} else if (strcmp(argv[1], "stop") == 0) {
			dhcp_stop(netif);
			printf("DHCP client stopped\r\n");
		} else if (strcmp(argv[1], "renew") == 0) {
			err_t err = dhcp_renew(netif);
			if (err == ERR_OK)
				printf("DHCP renew requested\r\n");
			else
				printf("DHCP renew failed: %d\r\n", err);
		} else {
			printf("Usage: dhcp <start|stop|renew> OR dhcp v6 <start|stop|state>\r\n");
		}
	} else {
		struct dhcp *dhcp = netif_dhcp_data(netif);
		if (dhcp) {
			const char *state_str[] = { "OFF",	  "REQUESTING",
						    "INIT",	  "REBOOTING",
						    "REBINDING",  "RENEWING",
						    "SELECTING",  "INFORMING",
						    "CHECKING",	  "PERMANENT",
						    "BOUND",	  "RELEASING",
						    "BACKING_OFF" };
			printf("DHCP State: %d (%s)\r\n", dhcp->state,
			       dhcp->state < sizeof(state_str) /
						       sizeof(char *) ?
				       state_str[dhcp->state] :
				       "UNKNOWN");
			printf("  IP:   %s\r\n",
			       ip4addr_ntoa(&dhcp->offered_ip_addr));
			printf("  Mask: %s\r\n",
			       ip4addr_ntoa(&dhcp->offered_sn_mask));
			printf("  GW:   %s\r\n",
			       ip4addr_ntoa(&dhcp->offered_gw_addr));
		} else {
			printf("DHCP not active\r\n");
		}
		printf("Usage: dhcp <start|stop|renew> OR dhcp v6 <start|stop|state>\r\n");
	}
	return 0;
}
#endif /* CONFIG_LWIP_DHCP */

int cmd_netstat(int argc, char **argv)
{
	(void)argc;
	(void)argv;

#if LWIP_STATS
	printf("LwIP Statistics:\r\n");
	printf("  MEM avail: %d, used: %d, max: %d, err: %d\r\n",
	       lwip_stats.mem.avail, lwip_stats.mem.used, lwip_stats.mem.max,
	       lwip_stats.mem.err);
	printf("  ICMP xmit: %d, recv: %d\r\n", lwip_stats.icmp.xmit,
	       lwip_stats.icmp.recv);
	printf("  IP recv:   %d, drop: %d, err: %d\r\n", lwip_stats.ip.recv,
	       lwip_stats.ip.drop, lwip_stats.ip.err);
#else
	printf("LwIP stats not enabled (CONFIG_LWIP_STATS=n)\r\n");
#endif
	return 0;
}

#ifdef CONFIG_LWIP_IP_ROUTE
int cmd_route(int argc, char **argv)
{
	if (argc == 1 || (argc == 2 && strcmp(argv[1], "show") == 0)) {
		uint32_t i = 0;
		ip_addr_t ip, mask, gw;
		u32_t metric = 0;
		char ip_buf[IPADDR_STRLEN_MAX];
		char mask_buf[IPADDR_STRLEN_MAX];
		char gw_buf[IPADDR_STRLEN_MAX];
		char ifname[NETIF_NAMESIZE] = { 0 };
		printf("IPv4 Static Route Table:\r\n");
		printf("Idx  Destination      Netmask          Gateway          Metric Iface\r\n");
		while (ip4_get_route(i, &ip, &mask, &gw, &metric, ifname,
				     sizeof(ifname))) {
			ipaddr_ntoa_r(&ip, ip_buf, sizeof(ip_buf));
			ipaddr_ntoa_r(&mask, mask_buf, sizeof(mask_buf));
			ipaddr_ntoa_r(&gw, gw_buf, sizeof(gw_buf));
			printf("%-4lu %-16s %-16s %-16s %-6lu %s\r\n",
			       (unsigned long)i, ip_buf, mask_buf, gw_buf,
			       (unsigned long)metric, ifname);
			i++;
		}
		if (i == 0) {
			printf("(empty)\r\n");
		}
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "add") == 0) {
		ip4_addr_t ip, mask, gw;
		u32_t metric = 0;
		char *ifname = NULL;
		if (argc != 5 && argc != 7) {
			printf("Usage: route add <dest_ip> <netmask> <gateway> <metric> <ifname>\r\n");
			printf("   or: route add <dest_ip> <netmask> <ifname>\r\n");
			return 0;
		}
		if (!ip4addr_aton(argv[2], &ip) || !ip4addr_aton(argv[3], &mask)) {
			printf("Invalid IPv4 address or netmask\r\n");
			return 0;
		}

		if (argc == 7) {
			if (!ip4addr_aton(argv[4], &gw)) {
				printf("Invalid gateway: %s\r\n", argv[4]);
				return 0;
			}
			metric = (u32_t)atoi(argv[5]);
			ifname = argv[6];
		} else {
			/* Backward compatible format: route add <dest> <mask> <ifname> */
			IP4_ADDR(&gw, 0, 0, 0, 0);
			metric = 0;
			ifname = argv[4];
		}

		err_t err = ip4_route_add(&ip, &mask, &gw, metric, ifname);
		printf(err == ERR_OK ? "Route added\r\n" : "Route add failed: %d\r\n",
		       err);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "del") == 0) {
		ip4_addr_t ip, mask;
		if (argc != 4) {
			printf("Usage: route del <dest_ip> <netmask>\r\n");
			return 0;
		}
		if (!ip4addr_aton(argv[2], &ip) || !ip4addr_aton(argv[3], &mask)) {
			printf("Invalid IPv4 address or netmask\r\n");
			return 0;
		}
		err_t err = ip4_route_remove(&ip, &mask);
		printf(err == ERR_OK ? "Route removed\r\n" :
				       "Route remove failed: %d\r\n",
		       err);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "delif") == 0) {
		if (argc != 3) {
			printf("Usage: route delif <ifname>\r\n");
			return 0;
		}
		err_t err = ip4_route_remove_by_if_name(argv[2]);
		printf(err == ERR_OK ? "Routes removed by interface\r\n" :
				       "Route remove failed: %d\r\n",
		       err);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "clear") == 0) {
		err_t err = ip4_route_clear();
		printf(err == ERR_OK ? "Route table cleared\r\n" :
				       "Route clear failed: %d\r\n",
		       err);
		return 0;
	}

	printf("Usage:\r\n");
	printf("  route show\r\n");
	printf("  route add <dest_ip> <netmask> <gateway> <metric> <ifname>\r\n");
	printf("  route add <dest_ip> <netmask> <ifname>  (compat)\r\n");
	printf("  route del <dest_ip> <netmask>\r\n");
	printf("  route delif <ifname>\r\n");
	printf("  route clear\r\n");
	return 0;
}
#endif

#ifdef CONFIG_LWIP_IP6_ROUTE
static int parse_ip6_prefix(const char *str, struct ip6_prefix *prefix)
{
	char buf[80];
	char *slash;
	size_t len = strlen(str);
	if (len == 0 || len >= sizeof(buf)) {
		return -1;
	}
	memcpy(buf, str, len + 1);
	slash = strchr(buf, '/');
	if (slash == NULL) {
		return -1;
	}
	*slash = '\0';
	if (!ip6addr_aton(buf, &prefix->addr)) {
		return -1;
	}
	int plen = atoi(slash + 1);
	if (plen < 0 || plen > 128 || (plen % 8) != 0) {
		return -1;
	}
	prefix->prefix_len = (u8_t)plen;
	return 0;
}

int cmd_route6(int argc, char **argv)
{
	if (argc == 1 || (argc == 2 && strcmp(argv[1], "show") == 0)) {
		const struct ip6_route_entry *table = ip6_get_route_table();
		printf("IPv6 Static Route Table:\r\n");
		printf("Idx  Prefix                    Len  Iface  Gateway\r\n");
		for (int i = 0; i < LWIP_IPV6_NUM_ROUTE_ENTRIES; i++) {
			if (table[i].netif != NULL) {
				const char *gw = "--";
				char ifn[8];
				snprintf(ifn, sizeof(ifn), "%c%c%d",
					 table[i].netif->name[0],
					 table[i].netif->name[1],
					 table[i].netif->num);
				if (table[i].gateway != NULL) {
					gw = ip6addr_ntoa(table[i].gateway);
				}
				printf("%-4d %-25s %-4d %-6s %s\r\n", i,
				       ip6addr_ntoa(&table[i].prefix.addr),
				       table[i].prefix.prefix_len, ifn, gw);
			}
		}
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "add") == 0) {
		struct ip6_prefix pfx;
		struct netif *netif;
		if (argc != 4) {
			printf("Usage: route6 add <prefix/len> <ifname>\r\n");
			return 0;
		}
		if (parse_ip6_prefix(argv[2], &pfx) != 0) {
			printf("Invalid prefix format, expected xxxx::/len\r\n");
			return 0;
		}
		netif = netif_find(argv[3]);
		if (netif == NULL) {
			printf("Interface %s not found\r\n", argv[3]);
			return 0;
		}
		err_t err = ip6_route_add(&pfx, netif, NULL);
		printf(err == ERR_OK ? "IPv6 route added\r\n" :
				       "IPv6 route add failed: %d\r\n",
		       err);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "del") == 0) {
		struct ip6_prefix pfx;
		if (argc != 3) {
			printf("Usage: route6 del <prefix/len>\r\n");
			return 0;
		}
		if (parse_ip6_prefix(argv[2], &pfx) != 0) {
			printf("Invalid prefix format, expected xxxx::/len\r\n");
			return 0;
		}
		err_t err = ip6_route_remove(&pfx);
		printf(err == ERR_OK ? "IPv6 route removed\r\n" :
				       "IPv6 route remove failed: %d\r\n",
		       err);
		return 0;
	}

	printf("Usage:\r\n");
	printf("  route6 show\r\n");
	printf("  route6 add <prefix/len> <ifname>\r\n");
	printf("  route6 del <prefix/len>\r\n");
	return 0;
}
#endif

#ifdef CONFIG_LWIP_TCPDUMP_SIMPLE
static int tcpdump_parse_dir(const char *s, u8_t *dir)
{
	if (strcmp(s, "rx") == 0) {
		*dir = TCPDUMP_DIR_RX;
		return 0;
	}
	if (strcmp(s, "tx") == 0) {
		*dir = TCPDUMP_DIR_TX;
		return 0;
	}
	if (strcmp(s, "both") == 0) {
		*dir = TCPDUMP_DIR_BOTH;
		return 0;
	}
	return -1;
}

static int tcpdump_parse_proto(const char *s, u8_t *proto)
{
	if (strcmp(s, "all") == 0) {
		*proto = TCPDUMP_PROTO_ALL;
		return 0;
	}
	if (strcmp(s, "arp") == 0) {
		*proto = TCPDUMP_PROTO_ARP;
		return 0;
	}
	if (strcmp(s, "ip") == 0) {
		*proto = TCPDUMP_PROTO_IP;
		return 0;
	}
	if (strcmp(s, "tcp") == 0) {
		*proto = TCPDUMP_PROTO_TCP;
		return 0;
	}
	if (strcmp(s, "udp") == 0) {
		*proto = TCPDUMP_PROTO_UDP;
		return 0;
	}
	if (strcmp(s, "icmp") == 0) {
		*proto = TCPDUMP_PROTO_ICMP;
		return 0;
	}
	return -1;
}

int cmd_tcpdump(int argc, char **argv)
{
	tcpdump_simple_rule_t rule;
	tcpdump_simple_get_rule(&rule);

	if (argc < 2) {
		printf("Usage:\r\n");
		printf("  tcpdump start [rx|tx|both] [all|arp|ip|tcp|udp|icmp] [port] [snaplen]\r\n");
		printf("  tcpdump stop\r\n");
		printf("  tcpdump show\r\n");
		return 0;
	}

	if (strcmp(argv[1], "show") == 0) {
		const char *dir = (rule.dir == TCPDUMP_DIR_RX) ? "rx" :
				  (rule.dir == TCPDUMP_DIR_TX) ? "tx" : "both";
		const char *proto = "all";
		switch (rule.proto) {
		case TCPDUMP_PROTO_ARP: proto = "arp"; break;
		case TCPDUMP_PROTO_IP: proto = "ip"; break;
		case TCPDUMP_PROTO_TCP: proto = "tcp"; break;
		case TCPDUMP_PROTO_UDP: proto = "udp"; break;
		case TCPDUMP_PROTO_ICMP: proto = "icmp"; break;
		default: break;
		}
		printf("tcpdump: %s\r\n", rule.enabled ? "enabled" : "disabled");
		printf("  dir=%s proto=%s port=%u snaplen=%u matched=%lu\r\n",
		       dir, proto, (unsigned)rule.port, (unsigned)rule.snaplen,
		       (unsigned long)rule.match_count);
		return 0;
	}

	if (strcmp(argv[1], "stop") == 0) {
		tcpdump_simple_stop();
		printf("tcpdump stopped\r\n");
		return 0;
	}

	if (strcmp(argv[1], "start") == 0) {
		const char *proto_str = "all";
		rule.enabled = 1;
		rule.dir = TCPDUMP_DIR_BOTH;
		rule.proto = TCPDUMP_PROTO_ALL;
		rule.port = 0;
		rule.snaplen = CONFIG_LWIP_TCPDUMP_SNAPLEN_DEFAULT;
		rule.match_count = 0;

		if (argc >= 3 && tcpdump_parse_dir(argv[2], &rule.dir) != 0) {
			printf("Invalid dir: %s\r\n", argv[2]);
			return 0;
		}
		if (argc >= 4 && tcpdump_parse_proto(argv[3], &rule.proto) != 0) {
			printf("Invalid proto: %s\r\n", argv[3]);
			return 0;
		}
		if (argc >= 4) {
			proto_str = argv[3];
		}
		if (argc >= 5) {
			rule.port = (u16_t)atoi(argv[4]);
		}
		if (argc >= 6) {
			int snap = atoi(argv[5]);
			if (snap < 32 || snap > 512) {
				printf("snaplen range: 32..512\r\n");
				return 0;
			}
			rule.snaplen = (u16_t)snap;
		}

		tcpdump_simple_set_rule(&rule);
		printf("tcpdump started: dir=%s proto=%s port=%u snaplen=%u\r\n",
		       (rule.dir == TCPDUMP_DIR_RX) ? "rx" :
		       (rule.dir == TCPDUMP_DIR_TX) ? "tx" : "both",
		       proto_str,
		       (unsigned)rule.port, (unsigned)rule.snaplen);
		return 0;
	}

	printf("Unknown sub-command: %s\r\n", argv[1]);
	return 0;
}
#endif

#endif /* CONFIG_LWIP_CORE */
