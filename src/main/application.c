#include "application.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"

#ifdef CONFIG_LWIP_HTTPD
#include "lwip/apps/httpd.h"
#endif

#ifdef CONFIG_APP_DTU
#include "dtu.h"
#endif

#ifdef CONFIG_APP_WIREGUARD
#include "wireguard.h"
#include "wireguardif.h"
#include "wireguard_cli.h"
#endif

#ifdef CONFIG_TELNET_SERVER
#include "telnetd.h"
#endif

#ifdef CONFIG_LWIP_IPERF
#include "iperf_task.h"
#endif

#ifdef CONFIG_APP_SER2NET
#include "ser2net.h"
#endif

#ifdef CONFIG_APP_DHCP_SERVER
#include "dhcp_server.h"
#endif

#ifdef CONFIG_TELNET_SERVER
TaskHandle_t TelnetdTaskHandler;
#endif

void application_init(void)
{
#ifdef CONFIG_LWIP_HTTPD
	/* Initialize Web Server */
	httpd_init();

#ifdef CONFIG_APP_DTU
	dtu_web_init();
#endif

#ifdef CONFIG_APP_HTTPD_WEBSOCKET
	/* Initialize WebSocket Server */
	extern void websocket_init(void);
	websocket_init();
#endif

	printf("[System] Applications started\r\n");
#endif

#ifdef CONFIG_LWIP_SNTP
	/* Initialize NTP Client */
	extern void ntp_client_init(void);
	ntp_client_init();
#endif

#ifdef CONFIG_CRON
	/* Initialize Scheduled Tasks */
	extern void cron_init(void);
	cron_init();
#endif

#ifdef CONFIG_LWIP_IPERF
	iperf_server_init();
#endif

#ifdef CONFIG_APP_SER2NET
	ser2net_init();
#endif

#ifdef CONFIG_APP_MQTT
	extern void mqtt_client_start_task(void);
	mqtt_client_start_task();
#endif

#ifdef CONFIG_APP_NET_POLICY
	extern void net_policy_manager_start_task(void);
	net_policy_manager_start_task();
#endif

#ifdef CONFIG_APP_DHCP_SERVER
	app_dhcp_server_start();
#endif

#ifdef CONFIG_APP_DNSPROXY
	extern void dnsproxy_start_task(void);
	dnsproxy_start_task();
#endif

#ifdef CONFIG_APP_WIREGUARD
	wireguard_cli_init();
#endif

#ifdef CONFIG_TELNET_SERVER
	/* Create Telnet server task */
	telnetd_init();
	xTaskCreate((TaskFunction_t)telnetd_task, "telnetd",
		    (uint16_t)(1024 * 1) / 4, NULL, (UBaseType_t)3,
		    &TelnetdTaskHandler);
#endif

#ifdef CONFIG_APP_MCM
	extern void modem_manager_start_task(void);
	modem_manager_start_task();
#endif

#ifdef CONFIG_APP_DTU
	dtu_init();
#endif
}
