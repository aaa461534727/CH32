/* SPDX-License-Identifier: GPL-2.0 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "lwip/apps/lwiperf.h"
#include "lwip/ip_addr.h"

#ifdef CONFIG_LWIP_IPERF

static void iperf_report(void *arg, enum lwiperf_report_type report_type,
			 const ip_addr_t *local_addr, u16_t local_port,
			 const ip_addr_t *remote_addr, u16_t remote_port,
			 u32_t bytes_transferred, u32_t ms_duration,
			 u32_t bandwidth_kbitpsec)
{
	(void)arg;
	(void)local_addr;
	(void)local_port;

	const char *report_str;
	switch (report_type) {
	case LWIPERF_TCP_DONE_SERVER:
		report_str = "TCP_DONE_SERVER";
		break;
	case LWIPERF_TCP_DONE_CLIENT:
		report_str = "TCP_DONE_CLIENT";
		break;
	case LWIPERF_TCP_ABORTED_LOCAL:
		report_str = "TCP_ABORTED_LOCAL";
		break;
	case LWIPERF_TCP_ABORTED_LOCAL_DATAERROR:
		report_str = "TCP_ABORTED_DATAERROR";
		break;
	case LWIPERF_TCP_ABORTED_LOCAL_TXERROR:
		report_str = "TCP_ABORTED_TXERROR";
		break;
	case LWIPERF_TCP_ABORTED_REMOTE:
		report_str = "TCP_ABORTED_REMOTE";
		break;
	default:
		report_str = "UNKNOWN";
		break;
	}

	printf("[iPerf] %s: %s:%d -> %lu bytes in %lu ms (%lu Kbps)\r\n",
	       report_str, ipaddr_ntoa(remote_addr), remote_port,
	       bytes_transferred, ms_duration, bandwidth_kbitpsec);
}

int cmd_iperf(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: iperf [-s|-c <ip>] [-R]\r\n");
		return -1;
	}

	if (strcmp(argv[1], "-s") == 0) {
		printf("Starting iPerf Server...\r\n");
		lwiperf_start_tcp_server_default(iperf_report, NULL);
		return 0;
	}

	if (strcmp(argv[1], "-c") == 0) {
		if (argc < 3) {
			printf("Usage: iperf -c <ip> [-R]\r\n");
			return -1;
		}

		ip_addr_t remote_addr;
		if (!ipaddr_aton(argv[2], &remote_addr)) {
			printf("Invalid IP address\r\n");
			return -1;
		}

		enum lwiperf_client_type type = LWIPERF_CLIENT;
		if (argc > 3 && strcmp(argv[3], "-R") == 0) {
			type = LWIPERF_REVERSE;
			printf("Starting iPerf Client (Reverse Mode) -> %s\r\n",
			       argv[2]);
		} else {
			printf("Starting iPerf Client -> %s\r\n", argv[2]);
		}

		/* Note: lwiperf_start_tcp_client_default forces LWIPERF_CLIENT. 
           We need to call lwiperf_start_tcp_client directly if we want types. */
		lwiperf_start_tcp_client(&remote_addr, 5001, type, iperf_report,
					 NULL);

		return 0;
	}

	printf("Unknown option: %s\r\n", argv[1]);
	return -1;
}

#endif /* CONFIG_LWIP_IPERF */
