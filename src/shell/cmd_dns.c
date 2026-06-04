/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * DNS Shell Command
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include <stdio.h>
#include <string.h>
#include "shell.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"

#ifdef CONFIG_LWIP_DNS

static void dns_found_cb(const char *name, const ip_addr_t *ipaddr,
			 void *callback_arg)
{
	if (ipaddr) {
		printf("[DNS] Resolved '%s' to %s\r\n", name,
		       ipaddr_ntoa(ipaddr));
	} else {
		printf("[DNS] Failed to resolve '%s'\r\n", name);
	}
}

int cmd_dns(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: dns <status|set <idx> <ip>|resolve <host>>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "status") == 0) {
		for (int i = 0; i < DNS_MAX_SERVERS; i++) {
			const ip_addr_t *dns_ip = dns_getserver(i);
			if (!ip_addr_isany(dns_ip)) {
				printf("DNS Server %d: %s\r\n", i,
				       ipaddr_ntoa(dns_ip));
			}
		}
	} else if (strcmp(argv[1], "set") == 0) {
		if (argc < 4) {
			printf("Usage: dns set <idx> <ip>\r\n");
			return 0;
		}
		int idx = atoi(argv[2]);
		if (idx < 0 || idx >= DNS_MAX_SERVERS) {
			printf("Invalid index (0-%d)\r\n", DNS_MAX_SERVERS - 1);
			return 0;
		}
		ip_addr_t ip;
		if (ipaddr_aton(argv[3], &ip)) {
			dns_setserver(idx, &ip);
			printf("Set DNS Server %d to %s\r\n", idx, argv[3]);
		} else {
			printf("Invalid IP address\r\n");
		}
	} else if (strcmp(argv[1], "resolve") == 0) {
		if (argc < 3) {
			printf("Usage: dns resolve <host>\r\n");
			return 0;
		}
		ip_addr_t ip;
		err_t err = dns_gethostbyname(argv[2], &ip, dns_found_cb, NULL);
		if (err == ERR_OK) {
			printf("[DNS] Cache found: %s\r\n", ipaddr_ntoa(&ip));
		} else if (err == ERR_INPROGRESS) {
			printf("[DNS] Resolving '%s'...\r\n", argv[2]);
		} else {
			printf("[DNS] Error starting resolution: %d\r\n", err);
		}
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}

	return 0;
}
#endif /* CONFIG_LWIP_DNS */
