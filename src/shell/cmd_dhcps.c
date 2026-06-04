#include <stdio.h>
#include <string.h>

#include "dhcp_server.h"

static void dhcps_print_usage(void)
{
	printf("Usage: dhcps <status|leases|dump|clear>\r\n");
}

int cmd_dhcps(int argc, char **argv)
{
	struct app_dhcps_status st;
	struct app_dhcps_lease_info leases[APP_DHCPS_MAX_LEASES];
	char ip_buf[20];
	char start_buf[20];
	char end_buf[20];
	char gw_buf[20];
	char dns1_buf[20];
	char dns2_buf[20];
	char mac_buf[18];
	int i;
	int cnt;

	if (argc < 2) {
		dhcps_print_usage();
		return 0;
	}

	if (strcmp(argv[1], "status") == 0) {
		if (app_dhcp_server_get_status(&st) != 0) {
			printf("dhcps: query status failed\r\n");
			return 0;
		}

		ip4addr_ntoa_r(&st.server_ip, ip_buf, sizeof(ip_buf));
		ip4addr_ntoa_r(&st.pool_start, start_buf, sizeof(start_buf));
		ip4addr_ntoa_r(&st.pool_end, end_buf, sizeof(end_buf));
		ip4addr_ntoa_r(&st.gateway, gw_buf, sizeof(gw_buf));
		ip4addr_ntoa_r(&st.dns1, dns1_buf, sizeof(dns1_buf));
		ip4addr_ntoa_r(&st.dns2, dns2_buf, sizeof(dns2_buf));

		printf("DHCP Server: %s\r\n", st.running ? "running" : "stopped");
		printf("Enabled    : %s\r\n", st.enabled ? "yes" : "no");
		printf("Server IP  : %s\r\n", ip_buf);
		printf("Pool       : %s - %s\r\n", start_buf, end_buf);
		printf("Gateway    : %s%s\r\n", gw_buf,
		       st.use_local_gateway ? " (local-ip)" : "");
		printf("DNS1       : %s\r\n", dns1_buf);
		printf("DNS2       : %s\r\n", dns2_buf);
		printf("Lease Time : %lu sec\r\n", (unsigned long)st.lease_seconds);
		printf("Leases     : %u\r\n", (unsigned int)st.lease_count);
		return 0;
	}

	if (strcmp(argv[1], "leases") == 0) {
		cnt = app_dhcp_server_get_leases(leases, APP_DHCPS_MAX_LEASES);
		if (cnt < 0) {
			printf("dhcps: query leases failed\r\n");
			return 0;
		}
		if (cnt == 0) {
			printf("No active leases\r\n");
			return 0;
		}

		printf("Idx  IP              MAC                 Expires\r\n");
		for (i = 0; i < cnt; i++) {
			ip4addr_ntoa_r(&leases[i].ip, ip_buf, sizeof(ip_buf));
			snprintf(mac_buf, sizeof(mac_buf),
				 "%02X:%02X:%02X:%02X:%02X:%02X",
				 leases[i].mac[0], leases[i].mac[1], leases[i].mac[2],
				 leases[i].mac[3], leases[i].mac[4], leases[i].mac[5]);
			printf("%-4d %-15s %-17s %lus\r\n", i, ip_buf, mac_buf,
			       (unsigned long)(leases[i].expire_ms_left / 1000U));
		}
		return 0;
	}

	if (strcmp(argv[1], "dump") == 0) {
		cnt = app_dhcp_server_get_leases(leases, APP_DHCPS_MAX_LEASES);
		if (cnt < 0) {
			printf("dhcps: query leases failed\r\n");
			return 0;
		}
		if (cnt == 0) {
			printf("No active leases\r\n");
			return 0;
		}

		printf("Idx  IP              MAC                 Expires(s) Expires(ms)\r\n");
		for (i = 0; i < cnt; i++) {
			ip4addr_ntoa_r(&leases[i].ip, ip_buf, sizeof(ip_buf));
			snprintf(mac_buf, sizeof(mac_buf),
				 "%02X:%02X:%02X:%02X:%02X:%02X",
				 leases[i].mac[0], leases[i].mac[1], leases[i].mac[2],
				 leases[i].mac[3], leases[i].mac[4], leases[i].mac[5]);
			printf("%-4d %-15s %-17s %-10lu %lu\r\n", i, ip_buf, mac_buf,
			       (unsigned long)(leases[i].expire_ms_left / 1000U),
			       (unsigned long)leases[i].expire_ms_left);
		}
		return 0;
	}

	if (strcmp(argv[1], "clear") == 0) {
		if (app_dhcp_server_clear_leases() != 0) {
			printf("dhcps: clear leases failed\r\n");
			return 0;
		}
		printf("DHCP leases cleared\r\n");
		return 0;
	}

	dhcps_print_usage();
	return 0;
}
