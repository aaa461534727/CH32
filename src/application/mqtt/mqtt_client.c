#include <stdint.h>
#include <stdlib.h>
#include "lwip/apps/mqtt.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/sys.h"
#include "lwip/timeouts.h"
#include "lwip/err.h"
#include "lwip/tcpip.h"
#if LWIP_DNS
#include "lwip/dns.h"
#endif
#if LWIP_ALTCP && LWIP_ALTCP_TLS
#include "lwip/altcp_tls.h"
#endif
#include "FreeRTOS.h"
#include "task.h"
#include "nvram_api.h"
#include "dtu.h"
#include <string.h>
#include <stdio.h>

#define MQTT_RECONNECT_INTERVAL_MS 5000
#define MQTT_TASK_STACK_WORDS (2048 / 4)
#define MQTT_TASK_PRIORITY 2
#define MQTT_TASK_POLL_MS 1000

static mqtt_client_t *mqtt_client;
static TaskHandle_t mqtt_task_handle;
static char mqtt_broker[64];
static char mqtt_client_id[32];
static char mqtt_user[32];
static char mqtt_pass[32];
static char mqtt_topic[64];
static uint16_t mqtt_port = 1883;
static uint32_t mqtt_interval = 60;
static uint8_t mqtt_enabled = 0;
static uint16_t mqtt_keepalive = 60;
static uint8_t mqtt_clean_session = 1;
static char mqtt_will_topic[64];
static char mqtt_will_msg[64];
static uint8_t mqtt_will_qos = 0;
static uint8_t mqtt_will_retain = 0;
static uint8_t mqtt_will_enable = 0;
static uint8_t mqtt_tls_enable = 0;
static uint8_t mqtt_tls_verify = 1;
static char mqtt_tls_ca[1024];
#if LWIP_ALTCP && LWIP_ALTCP_TLS
static struct altcp_tls_config *mqtt_tls_config;
#endif

static void mqtt_connection_cb(mqtt_client_t *client, void *arg,
			       mqtt_connection_status_t status);
static void mqtt_do_connect(void *arg);
static void mqtt_publish_status(void *arg);
static void mqtt_client_stop(void);
static void mqtt_client_init_core(void);
static void mqtt_client_init_tcpip_cb(void *arg);
static void mqtt_task_entry(void *arg);
#if LWIP_DNS
static void mqtt_dns_found(const char *name, const ip_addr_t *ipaddr, void *arg);
#endif

static void mqtt_schedule_reconnect(void)
{
	sys_timeout(MQTT_RECONNECT_INTERVAL_MS, mqtt_do_connect, NULL);
}

static void mqtt_pub_request_cb(void *arg, err_t result)
{
	if (result != ERR_OK) {
		printf("MQTT: Publish result: %d\n", result);
	}
}

static void mqtt_publish_status(void *arg)
{
	if (!mqtt_enabled || !mqtt_client_is_connected(mqtt_client)) {
		return;
	}

	char payload[256];
	struct netif *netif = netif_default;
	char ip[16] = { 0 };

	if (netif && netif_is_up(netif)) {
		ipaddr_ntoa_r(netif_ip4_addr(netif), ip, sizeof(ip));
	}

	int n = snprintf(payload, sizeof(payload),
			 "{\"device\":\"%s\",\"ip\":\"%s\",\"uptime\":%ld}",
			 mqtt_client_id, ip, sys_now() / 1000);

	if (n > 0) {
		mqtt_publish(mqtt_client, mqtt_topic, payload, n, 0, 0,
			     mqtt_pub_request_cb, NULL);
	}

	/* Schedule next publish */
	sys_timeout(mqtt_interval * 1000, mqtt_publish_status, NULL);
}

static void mqtt_connection_cb(mqtt_client_t *client, void *arg,
			       mqtt_connection_status_t status)
{
	if (status == MQTT_CONNECT_ACCEPTED) {
		printf("MQTT: Connected\n");
		/* Start publishing loop */
		mqtt_publish_status(NULL);
	} else {
		printf("MQTT: Connection failed: %d\n", status);
		mqtt_schedule_reconnect();
	}
}

static void mqtt_connect_ip(const ip_addr_t *broker_ip)
{
	struct mqtt_connect_client_info_t ci;

	if (!mqtt_enabled || !mqtt_client)
		return;

	memset(&ci, 0, sizeof(ci));
	ci.client_id = mqtt_client_id;
	ci.client_user = strlen(mqtt_user) > 0 ? mqtt_user : NULL;
	ci.client_pass = strlen(mqtt_pass) > 0 ? mqtt_pass : NULL;
	ci.keep_alive = mqtt_keepalive;
	ci.clean_session = mqtt_clean_session;
	if (mqtt_will_enable && strlen(mqtt_will_topic) > 0) {
		ci.will_topic = mqtt_will_topic;
		ci.will_msg = mqtt_will_msg;
		ci.will_qos = mqtt_will_qos;
		ci.will_retain = mqtt_will_retain;
	}
#if LWIP_ALTCP && LWIP_ALTCP_TLS
	if (mqtt_tls_enable) {
		const u8_t *ca = NULL;
		size_t ca_len = 0;

		if (mqtt_tls_verify && mqtt_tls_ca[0]) {
			ca = (const u8_t *)mqtt_tls_ca;
			ca_len = strlen(mqtt_tls_ca) + 1;
		}

		if (!mqtt_tls_config) {
			mqtt_tls_config = altcp_tls_create_config_client(ca, ca_len);
			if (!mqtt_tls_config) {
				printf("MQTT: TLS config create failed\n");
				mqtt_schedule_reconnect();
				return;
			}
		}
		ci.tls_config = mqtt_tls_config;
	}
#else
	if (mqtt_tls_enable) {
		printf("MQTT: TLS not enabled in lwIP build\n");
		mqtt_schedule_reconnect();
		return;
	}
#endif

	if (mqtt_client_connect(mqtt_client, broker_ip, mqtt_port,
				mqtt_connection_cb, NULL, &ci) != ERR_OK)
		mqtt_schedule_reconnect();
}

#if LWIP_DNS
static void mqtt_dns_found(const char *name, const ip_addr_t *ipaddr, void *arg)
{
	(void)name;
	(void)arg;

	if (!ipaddr) {
		printf("MQTT: DNS resolve failed\n");
		mqtt_schedule_reconnect();
		return;
	}

	printf("MQTT: Resolved %s -> %s\n", mqtt_broker, ipaddr_ntoa(ipaddr));
	mqtt_connect_ip(ipaddr);
}
#endif

static void mqtt_do_connect(void *arg)
{
	ip_addr_t broker_ip;

	(void)arg;
	if (!mqtt_enabled || !mqtt_client)
		return;

	if (ipaddr_aton(mqtt_broker, &broker_ip)) {
		mqtt_connect_ip(&broker_ip);
		return;
	}

#if LWIP_DNS
	{
		err_t err;

		err = dns_gethostbyname(mqtt_broker, &broker_ip, mqtt_dns_found, NULL);
		if (err == ERR_OK) {
			mqtt_connect_ip(&broker_ip);
		} else if (err == ERR_INPROGRESS) {
			printf("MQTT: Resolving %s...\n", mqtt_broker);
		} else {
			printf("MQTT: DNS request failed: %d\n", err);
			mqtt_schedule_reconnect();
		}
	}
#else
	printf("MQTT: Broker must be IP when DNS disabled\n");
	mqtt_schedule_reconnect();
#endif
}

static void mqtt_client_stop(void)
{
	sys_untimeout(mqtt_publish_status, NULL);
	sys_untimeout(mqtt_do_connect, NULL);

	if (mqtt_client) {
		mqtt_disconnect(mqtt_client);
		mqtt_client_free(mqtt_client);
		mqtt_client = NULL;
	}
#if LWIP_ALTCP && LWIP_ALTCP_TLS
	if (mqtt_tls_config) {
		altcp_tls_free_config(mqtt_tls_config);
		mqtt_tls_config = NULL;
	}
#endif
}

static void mqtt_client_init_core(void)
{
	char val[64];
	size_t len;

	mqtt_client_stop();

	len = sizeof(val);
	if (nvram_get("mqtt_enable", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_enabled = atoi(val);
	}

	if (!mqtt_enabled)
		return;

	len = sizeof(mqtt_broker);
	if (nvram_get("mqtt_broker", mqtt_broker, &len) != 0)
		return;
	if (len >= sizeof(mqtt_broker))
		len = sizeof(mqtt_broker) - 1;
	mqtt_broker[len] = 0;

	len = sizeof(val);
	if (nvram_get("mqtt_port", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_port = atoi(val);
	}

	len = sizeof(mqtt_client_id);
	if (nvram_get("mqtt_client_id", mqtt_client_id, &len) != 0) {
		snprintf(mqtt_client_id, sizeof(mqtt_client_id), "orayos-%08lx",
			 sys_now());
	} else {
		if (len >= sizeof(mqtt_client_id))
			len = sizeof(mqtt_client_id) - 1;
		mqtt_client_id[len] = 0;
	}

	len = sizeof(mqtt_user);
	if (nvram_get("mqtt_user", mqtt_user, &len) == 0) {
		if (len >= sizeof(mqtt_user))
			len = sizeof(mqtt_user) - 1;
		mqtt_user[len] = 0;
	} else {
		mqtt_user[0] = 0;
	}

	len = sizeof(mqtt_pass);
	if (nvram_get("mqtt_pass", mqtt_pass, &len) == 0) {
		if (len >= sizeof(mqtt_pass))
			len = sizeof(mqtt_pass) - 1;
		mqtt_pass[len] = 0;
	} else {
		mqtt_pass[0] = 0;
	}

	len = sizeof(mqtt_topic);
	if (nvram_get("mqtt_topic", mqtt_topic, &len) != 0) {
		strcpy(mqtt_topic, "orayos/status");
	} else {
		if (len >= sizeof(mqtt_topic))
			len = sizeof(mqtt_topic) - 1;
		mqtt_topic[len] = 0;
	}

	len = sizeof(val);
	if (nvram_get("mqtt_interval", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_interval = atoi(val);
	}

	len = sizeof(val);
	if (nvram_get("mqtt_keepalive", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_keepalive = atoi(val);
	}

	len = sizeof(val);
	if (nvram_get("mqtt_clean_session", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_clean_session = atoi(val);
	}

	len = sizeof(val);
	if (nvram_get("mqtt_will_enable", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_will_enable = atoi(val);
	}

	len = sizeof(mqtt_will_topic);
	if (nvram_get("mqtt_will_topic", mqtt_will_topic, &len) == 0) {
		if (len >= sizeof(mqtt_will_topic))
			len = sizeof(mqtt_will_topic) - 1;
		mqtt_will_topic[len] = 0;
	} else {
		mqtt_will_topic[0] = 0;
	}

	len = sizeof(mqtt_will_msg);
	if (nvram_get("mqtt_will_msg", mqtt_will_msg, &len) == 0) {
		if (len >= sizeof(mqtt_will_msg))
			len = sizeof(mqtt_will_msg) - 1;
		mqtt_will_msg[len] = 0;
	} else {
		mqtt_will_msg[0] = 0;
	}

	len = sizeof(val);
	if (nvram_get("mqtt_will_qos", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_will_qos = atoi(val);
	}

	len = sizeof(val);
	if (nvram_get("mqtt_will_retain", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_will_retain = atoi(val);
	}

	len = sizeof(val);
	if (nvram_get("mqtt_tls_enable", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_tls_enable = atoi(val);
	} else {
		mqtt_tls_enable = 0;
	}

	len = sizeof(val);
	if (nvram_get("mqtt_tls_verify", val, &len) == 0) {
		if (len >= sizeof(val))
			len = sizeof(val) - 1;
		val[len] = 0;
		mqtt_tls_verify = atoi(val);
	} else {
		mqtt_tls_verify = 1;
	}

	len = sizeof(mqtt_tls_ca);
	if (nvram_get("mqtt_tls_ca", mqtt_tls_ca, &len) == 0) {
		if (len >= sizeof(mqtt_tls_ca))
			len = sizeof(mqtt_tls_ca) - 1;
		mqtt_tls_ca[len] = 0;
	} else {
		mqtt_tls_ca[0] = 0;
	}

	if (mqtt_tls_enable && mqtt_port == 1883)
		mqtt_port = MQTT_TLS_PORT;

	mqtt_client = mqtt_client_new();
	if (mqtt_client) {
		mqtt_do_connect(NULL);
	}
}

static void mqtt_client_init_tcpip_cb(void *arg)
{
	(void)arg;
	mqtt_client_init_core();
}

void mqtt_client_init(void)
{
	if (tcpip_callback(mqtt_client_init_tcpip_cb, NULL) != ERR_OK) {
		printf("MQTT: schedule init failed\n");
	}
}

static void mqtt_task_entry(void *arg)
{
	int last_enable = -1;

	(void)arg;
	printf("MQTT: task started\n");

	for (;;) {
		int enabled = nvram_get_int("mqtt_enable", 0);

		/* Reload MQTT core when enable state changes. */
		if (enabled != last_enable) {
			mqtt_client_init();
			last_enable = enabled;
		}

		vTaskDelay(pdMS_TO_TICKS(MQTT_TASK_POLL_MS));
	}
}

void mqtt_client_start_task(void)
{
	if (mqtt_task_handle)
		return;

	if (xTaskCreate(mqtt_task_entry, "mqtt", MQTT_TASK_STACK_WORDS, NULL,
			MQTT_TASK_PRIORITY, &mqtt_task_handle) != pdPASS) {
		printf("MQTT: task create failed\n");
	}
}
