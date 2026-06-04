#include <stdio.h>
#include <string.h>

#ifdef CONFIG_LWIP_CORE

#ifdef CONFIG_LWIP_NAT
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "ip_nat_api.h"

static void nat_ifname(const struct netif *netif, char *buf, size_t buflen)
{
	if ((netif == NULL) || (buf == NULL) || (buflen == 0U)) {
		return;
	}
	snprintf(buf, buflen, "%c%c%d", netif->name[0], netif->name[1],
		 netif->num);
}

int cmd_nat(int argc, char **argv)
{
	static int nat_inited = 0;
	if (!nat_inited) {
		ip_nat_init();
		nat_inited = 1;
	}

	if (argc >= 2 && strcmp(argv[1], "show") == 0) {
		u32_t idx = 0;
		ip_nat_entry_t entry;
		u32_t conn_idx = 0;
		ip_nat_conn_entry_t conn;
		u32_t tcp_used = 0;
		u32_t udp_used = 0;
		u32_t icmp_used = 0;
		u32_t total_used = 0;
		char src_net[20];
		char src_mask[20];
		char dst_net[20];
		char dst_mask[20];
		char out_if_name[8];
		char in_if_name[8];
		int found = 0;

		printf("IPv4 NAT Rules:\r\n");
		printf("Idx  OutIf InIf SourceNet       SourceMask      DestNet         DestMask\r\n");
		while (ip_nat_get(idx, &entry)) {
			found = 1;
			snprintf(out_if_name, sizeof(out_if_name), "?");
			snprintf(in_if_name, sizeof(in_if_name), "?");
			nat_ifname(entry.out_if, out_if_name, sizeof(out_if_name));
			nat_ifname(entry.in_if, in_if_name, sizeof(in_if_name));
			ip4addr_ntoa_r(&entry.source_net, src_net, sizeof(src_net));
			ip4addr_ntoa_r(&entry.source_netmask, src_mask, sizeof(src_mask));
			ip4addr_ntoa_r(&entry.dest_net, dst_net, sizeof(dst_net));
			ip4addr_ntoa_r(&entry.dest_netmask, dst_mask, sizeof(dst_mask));
			printf("%-4lu %-5s %-5s %-15s %-15s %-15s %-15s\r\n",
			       (unsigned long)idx, out_if_name, in_if_name,
			       src_net, src_mask, dst_net, dst_mask);
			idx++;
		}
		if (!found) {
			printf("(empty)\r\n");
		}

		while (ip_nat_get_conn(conn_idx, &conn)) {
			total_used++;
			if (conn.proto == IP_NAT_CONN_PROTO_TCP) {
				tcp_used++;
			} else if (conn.proto == IP_NAT_CONN_PROTO_UDP) {
				udp_used++;
			} else if (conn.proto == IP_NAT_CONN_PROTO_ICMP) {
				icmp_used++;
			}
			conn_idx++;
		}

		printf("IPv4 NAT Conntrack Usage:\r\n");
		printf("  Total: %lu/%u\r\n",
		       (unsigned long)total_used,
		       (unsigned)(LWIP_NAT_TCP_MAX + LWIP_NAT_UDP_MAX +
				  LWIP_NAT_ICMP4_MAX));
		printf("  TCP  : %lu/%u\r\n", (unsigned long)tcp_used,
		       (unsigned)LWIP_NAT_TCP_MAX);
		printf("  UDP  : %lu/%u\r\n", (unsigned long)udp_used,
		       (unsigned)LWIP_NAT_UDP_MAX);
		printf("  ICMP : %lu/%u\r\n", (unsigned long)icmp_used,
		       (unsigned)LWIP_NAT_ICMP4_MAX);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "table") == 0) {
		u32_t idx = 0;
		ip_nat_conn_entry_t entry;
		char src_ip[20];
		char dst_ip[20];
		const char *proto_name;
		char in_if_name[8];
		char out_if_name[8];
		int found = 0;

		printf("IPv4 NAT Conntrack:\r\n");
		printf("Idx  Proto InIf OutIf SrcIP           SPort DstIP           DPort MPort TTL\r\n");
		while (ip_nat_get_conn(idx, &entry)) {
			found = 1;
			if (entry.proto == IP_NAT_CONN_PROTO_TCP) {
				proto_name = "TCP";
			} else if (entry.proto == IP_NAT_CONN_PROTO_UDP) {
				proto_name = "UDP";
			} else if (entry.proto == IP_NAT_CONN_PROTO_ICMP) {
				proto_name = "ICMP";
			} else {
				proto_name = "UNK";
			}
			snprintf(in_if_name, sizeof(in_if_name), "?");
			snprintf(out_if_name, sizeof(out_if_name), "?");
			nat_ifname(entry.in_if, in_if_name, sizeof(in_if_name));
			nat_ifname(entry.out_if, out_if_name, sizeof(out_if_name));
			ip4addr_ntoa_r(&entry.source, src_ip, sizeof(src_ip));
			ip4addr_ntoa_r(&entry.dest, dst_ip, sizeof(dst_ip));
			printf("%-4lu %-5s %-5s %-5s %-15s %-5u %-15s %-5u %-5u %ld\r\n",
			       (unsigned long)idx, proto_name, in_if_name, out_if_name,
			       src_ip, (unsigned)lwip_ntohs(entry.sport),
			       dst_ip, (unsigned)lwip_ntohs(entry.dport),
			       (unsigned)lwip_ntohs(entry.nport),
			       (long)entry.ttl);
			idx++;
		}
		if (!found) {
			printf("(empty)\r\n");
		}
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "add") == 0) {
		ip_nat_entry_t entry;
		struct netif *out_if;
		struct netif *in_if;
		if (argc != 8) {
			printf("Usage: nat add <out_if> <in_if> <src_net> <src_mask> <dst_net> <dst_mask>\r\n");
			return 0;
		}

		out_if = netif_find(argv[2]);
		in_if = netif_find(argv[3]);
		if (out_if == NULL || in_if == NULL) {
			printf("Invalid interface name\r\n");
			return 0;
		}
		if (out_if == in_if) {
			printf("NAT requires different out_if and in_if\r\n");
			return 0;
		}

		if (!ip4addr_aton(argv[4], &entry.source_net) ||
		    !ip4addr_aton(argv[5], &entry.source_netmask) ||
		    !ip4addr_aton(argv[6], &entry.dest_net) ||
		    !ip4addr_aton(argv[7], &entry.dest_netmask)) {
			printf("Invalid IPv4 address or netmask\r\n");
			return 0;
		}

		entry.out_if = out_if;
		entry.in_if = in_if;
		err_t err = ip_nat_add(&entry);
		printf(err == ERR_OK ? "NAT rule added\r\n" :
				       "NAT add failed: %d\r\n",
		       err);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "del") == 0) {
		struct netif *out_if;
		if (argc != 3) {
			printf("Usage: nat del <out_if>\r\n");
			return 0;
		}
		out_if = netif_find(argv[2]);
		if (out_if == NULL) {
			printf("Interface %s not found\r\n", argv[2]);
			return 0;
		}
		ip_nat_remove(out_if);
		printf("NAT rule(s) removed for %s\r\n", argv[2]);
		return 0;
	}

	if (argc >= 2 && strcmp(argv[1], "clear") == 0) {
		ip_nat_clear();
		printf("NAT rules cleared\r\n");
		return 0;
	}

	printf("Usage:\r\n");
	printf("  nat show\r\n");
	printf("  nat table\r\n");
	printf("  nat add <out_if> <in_if> <src_net> <src_mask> <dst_net> <dst_mask>\r\n");
	printf("  nat del <out_if>\r\n");
	printf("  nat clear\r\n");
	return 0;
}

#endif /* CONFIG_LWIP_NAT */

#endif /* CONFIG_LWIP_CORE */
