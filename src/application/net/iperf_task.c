/* SPDX-License-Identifier: GPL-2.0 */
#include "iperf_task.h"
#include "lwip/apps/lwiperf.h"
#include <stdio.h>

#ifdef CONFIG_LWIP_IPERF

/**
 * @brief  iPerf report callback
 */
static void iperf_report(void *arg, enum lwiperf_report_type report_type,
                         const ip_addr_t *local_addr, u16_t local_port,
                         const ip_addr_t *remote_addr, u16_t remote_port,
                         u32_t bytes_transferred, u32_t ms_duration,
                         u32_t bandwidth_kbitpsec) {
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

  printf("[iPerf] %s: %s:%d -> %lu bytes in %lu ms (%lu Kbps)\r\n", report_str,
         ipaddr_ntoa(remote_addr), remote_port, bytes_transferred, ms_duration,
         bandwidth_kbitpsec);
}

void iperf_server_init(void) {
  /* Initialize iPerf server on port 5001 */
  lwiperf_start_tcp_server_default(iperf_report, NULL);
  printf("[iPerf] Server started on port 5001\r\n");
}

#endif /* CONFIG_LWIP_IPERF */
