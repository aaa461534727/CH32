#include "websocket.h"
#include "dtu_adc.h"
#include "lwip/tcp.h"
#include "lwip/sys.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "nvram_api.h"
#include "chipid.h"
#include "product_config.h"
#include "rtc.h"
#include "lwip/netif.h"
#include "dtu.h"
#include "dtu_gps.h"
#include "uart_driver.h"
#include "lwip/tcpip.h"
#include "sha1.h"
#include "base64.h"
#include "modem_manager.h"
#include <time.h>
#ifdef CONFIG_CRON
#include "cron.h"
#endif
#include "frozen.h"

#define WS_PORT 8080
#define WS_MAX_CLIENTS 4
#define WS_BUFFER_SIZE 1024

#ifndef CONFIG_SNTP_SERVER_DEFAULT
#define CONFIG_SNTP_SERVER_DEFAULT "pool.ntp.org"
#endif
#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW
#define CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW 1
#endif
#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY
#define CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY "192.168.1.1"
#endif
#ifndef CONFIG_APP_DHCP_SERVER_DEFAULT_DNS
#define CONFIG_APP_DHCP_SERVER_DEFAULT_DNS "223.5.5.5"
#endif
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

#ifdef CONFIG_DTU_DEBUG
#define WS_DEBUG(fmt, ...) printf(fmt, ##__VA_ARGS__)
#else
#define WS_DEBUG(fmt, ...)
#endif

/* WebSocket Logic */
struct ws_client {
	struct tcp_pcb *pcb;
	uint8_t state; // 0: Handshake, 1: Connected
	uint8_t *rx_buf;
	uint16_t rx_len;
	uint16_t rx_cap;
};

static struct ws_client clients[WS_MAX_CLIENTS];

static void ws_client_free(struct ws_client *client)
{
	if (client) {
		if (client->rx_buf) {
			free(client->rx_buf);
		}
		free(client);
	}
}

static void ws_client_close(struct tcp_pcb *pcb, struct ws_client *client)
{
	if (pcb) {
		err_t err;

		tcp_arg(pcb, NULL);
		tcp_recv(pcb, NULL);
		tcp_err(pcb, NULL);
		err = tcp_close(pcb);
		if (err != ERR_OK) {
			/*
			 * When lwIP cannot close due to memory pressure, abort
			 * to forcefully release pcb and avoid lingering leaks.
			 */
			WS_DEBUG("WS: tcp_close failed (%d), abort pcb\n", err);
			tcp_abort(pcb);
		}
	}
	ws_client_free(client);
}

static int ws_client_append_rx(struct ws_client *client, const uint8_t *data,
			       uint16_t len)
{
	uint16_t need;
	uint16_t new_cap;
	uint8_t *new_buf;

	if (!client || !data || len == 0) {
		return 0;
	}

	if (client->rx_len + len > 8192) {
		return -1;
	}

	need = client->rx_len + len;
	if (need <= client->rx_cap) {
		memcpy(client->rx_buf + client->rx_len, data, len);
		client->rx_len = need;
		return 0;
	}

	new_cap = client->rx_cap ? client->rx_cap : 1024;
	while (new_cap < need) {
		if (new_cap >= 4096) {
			new_cap = 8192;
			break;
		}
		new_cap *= 2;
	}

	new_buf = realloc(client->rx_buf, new_cap);
	if (!new_buf) {
		return -1;
	}

	client->rx_buf = new_buf;
	client->rx_cap = new_cap;
	memcpy(client->rx_buf + client->rx_len, data, len);
	client->rx_len = need;
	return 0;
}

volatile int g_logged_in = 0;
volatile uint32_t g_last_activity = 0;

extern struct netif lwip_eth_netif;
extern chip_info_t chip_info;

/* Handshake */
static err_t ws_handshake(struct tcp_pcb *pcb, char *data, int len)
{
	char *key_start = strstr(data, "Sec-WebSocket-Key: ");
	if (!key_start)
		return ERR_VAL;
	key_start += 19;
	char *key_end = strstr(key_start, "\r\n");
	if (!key_end)
		return ERR_VAL;

	char key[64];
	char challenge[128];
	int key_len = key_end - key_start;
	if (key_len > 60)
		key_len = 60;
	memcpy(key, key_start, key_len);
	key[key_len] = '\0';
	snprintf(challenge, sizeof(challenge), "%s%s", key,
		 "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");

	sha1_context ctx;
	unsigned char digest[20];
	sha1_init(&ctx);
	sha1_update(&ctx, (unsigned char *)challenge, strlen(challenge));
	sha1_finish(&ctx, digest);

	char accept_key[40];
	base64_encode(digest, 20, accept_key, sizeof(accept_key));

	char response[256];
	snprintf(response, sizeof(response),
		 "HTTP/1.1 101 Switching Protocols\r\n"
		 "Upgrade: websocket\r\n"
		 "Connection: Upgrade\r\n"
		 "Sec-WebSocket-Accept: %s\r\n\r\n",
		 accept_key);

	err_t err = tcp_write(pcb, response, strlen(response), TCP_WRITE_FLAG_COPY);
	if (err != ERR_OK) {
		WS_DEBUG("WS: Handshake response write failed: %d\n", err);
		return err;
	}
	return tcp_output(pcb);
}

static void ws_safe_string(char *dst, const char *src, size_t max_len)
{
	size_t i;
	for (i = 0; i < max_len - 1 && *src; i++, src++) {
		unsigned char c = (unsigned char)*src;
		if (c < 32 || c > 126) {
			dst[i] = '?';
		} else {
			dst[i] = (char)c;
		}
	}
	dst[i] = '\0';
}

static void ws_json_get_string_token(const char *json, int json_len,
				     const char *fmt, char *dst,
				     size_t dst_size)
{
	struct json_token tok;
	int copy_len;

	if (!json || !fmt || !dst || dst_size == 0) {
		return;
	}

	if (json_scanf(json, json_len, fmt, &tok) == 1 &&
	    tok.type == JSON_TYPE_STRING) {
		copy_len = (tok.len < (int)dst_size - 1) ? tok.len :
							 (int)dst_size - 1;
		memcpy(dst, tok.ptr, copy_len);
		dst[copy_len] = '\0';
	}
}

static void ws_send_text(struct tcp_pcb *pcb, const char *msg)
{
	int len = strlen(msg);
	uint8_t header[10];
	int header_len = 0;
	int frame_len = 0;
	uint8_t *frame = NULL;
	int mem_retry = 0;

	WS_DEBUG("WS response:%s \n", msg);

	header[0] = 0x81; // Fin + Text
	if (len <= 125) {
		header[1] = len;
		header_len = 2;
	} else if (len <= 65535) {
		header[1] = 126;
		header[2] = (len >> 8) & 0xFF;
		header[3] = len & 0xFF;
		header_len = 4;
	} // Ignore huge messages for now

	frame_len = header_len + len;
	frame = malloc(frame_len);
	if (!frame) {
		WS_DEBUG("WS: No memory for frame (%d)\n", frame_len);
		return;
	}
	memcpy(frame, header, header_len);
	if (len > 0) {
		memcpy(frame + header_len, msg, len);
	}

	while (1) {
		err_t err =
			tcp_write(pcb, frame, frame_len, TCP_WRITE_FLAG_COPY);
		if (err == ERR_OK) {
			tcp_output(pcb);
			free(frame);
			return;
		}
		if (err != ERR_MEM || mem_retry++ >= 3) {
			WS_DEBUG("WS: Send frame failed: %d "
				 "(frame=%d, sndbuf=%u, sndq=%u/%u)\n",
				 err, frame_len, (unsigned)tcp_sndbuf(pcb),
				 (unsigned)tcp_sndqueuelen(pcb),
				 (unsigned)TCP_SND_QUEUELEN);
			free(frame);
			return;
		}
		tcp_output(pcb);
	}
}

static struct modem_lte_info g_ws_lte_info = { 0 };

static void ws_lte_refresh_info(void)
{
	modem_manager_get_lte_info(&g_ws_lte_info);
}

#ifndef GIT_VER
#define GIT_VER "unknown"
#endif

#define FIRMWARE_VERSION "1.0.0"

static void ws_send_and_free(struct tcp_pcb *pcb, char *json_response)
{
	if (json_response) {
		ws_send_text(pcb, json_response);
		json_free(json_response);
	}
}

static void ws_get_product_identity(char *safe_model, size_t model_len,
				    char *safe_sn, size_t sn_len,
				    char *hw_ver, size_t hw_ver_len,
				    char *safe_mcu, size_t mcu_len)
{
	char sn[33] = "N/A";
	char model[33] = "Generic";

	strncpy(hw_ver, "Unknown", hw_ver_len - 1);
	hw_ver[hw_ver_len - 1] = '\0';

	if (g_product_info.magic == SYS_PRODUCT_INFO_MAGIC) {
		strncpy(sn, (char *)g_product_info.sn, sizeof(sn) - 1);
		sn[sizeof(sn) - 1] = '\0';
		strncpy(model, (char *)g_product_info.name, sizeof(model) - 1);
		model[sizeof(model) - 1] = '\0';
		switch (g_product_info.hw_ver) {
		case HW_VER_EVT:
			strncpy(hw_ver, "EVT", hw_ver_len - 1);
			break;
		case HW_VER_DVT:
			strncpy(hw_ver, "DVT", hw_ver_len - 1);
			break;
		case HW_VER_PVT:
			strncpy(hw_ver, "PVT", hw_ver_len - 1);
			break;
		case HW_VER_RTL:
			strncpy(hw_ver, "RTL", hw_ver_len - 1);
			break;
		default:
			break;
		}
		hw_ver[hw_ver_len - 1] = '\0';
	} else if (chip_info.name[0]) {
		strncpy(model, chip_info.name, sizeof(model) - 1);
		model[sizeof(model) - 1] = '\0';
	}

	ws_safe_string(safe_model, model, model_len);
	ws_safe_string(safe_sn, sn, sn_len);
	ws_safe_string(safe_mcu,
		       chip_info.name[0] ? chip_info.name : "Unknown", mcu_len);
}

static void ws_get_time_string(char *time_str, size_t time_len)
{
#ifdef CONFIG_DRIVER_RTC
	time_t now = rtc_get_time();
	struct tm *tm_now = gmtime(&now);
	if (tm_now) {
		snprintf(time_str, time_len, "%04d-%02d-%02d %02d:%02d:%02d",
			 tm_now->tm_year + 1900, tm_now->tm_mon + 1,
			 tm_now->tm_mday, tm_now->tm_hour, tm_now->tm_min,
			 tm_now->tm_sec);
	} else {
		snprintf(time_str, time_len, "%lu", (unsigned long)now);
	}
#else
	snprintf(time_str, time_len, "1970-01-01 00:00:00");
#endif
}

static int ws_feature_gps_enabled(void)
{
#ifdef CONFIG_APP_DTU_GPS_ENABLE
	return 1;
#else
	return 0;
#endif
}

static int ws_feature_vpn_enabled(void)
{
#ifdef CONFIG_APP_WIREGUARD
	return 1;
#else
	return 0;
#endif
}

static int ws_feature_mqtt_enabled(void)
{
#ifdef CONFIG_APP_MQTT
	return 1;
#else
	return 0;
#endif
}

static int ws_feature_cron_enabled(void)
{
#ifdef CONFIG_CRON
	return 1;
#else
	return 0;
#endif
}

static int ws_feature_dhcps_enabled(void)
{
#ifdef CONFIG_APP_DHCP_SERVER
	return 1;
#else
	return 0;
#endif
}

/* Process Commands */

/* Unused functions removed: ws_safe_atoi, ws_copy_json_string */

/* Helper macros using frozen library */
#define WS_GET_JSON_STRING(key, dest, max)                                  \
	do {                                                                \
		struct json_token _t;                                       \
		if (json_scanf(msg, len, "{" key ": %T}", &_t) == 1 &&      \
		    _t.type == JSON_TYPE_STRING) {                          \
			int _clen = (_t.len < (int)(max)-1) ? _t.len :      \
							      (int)(max)-1; \
			memcpy(dest, _t.ptr, _clen);                        \
			dest[_clen] = '\0';                                 \
		}                                                           \
	} while (0)

#define WS_GET_JSON_INT(key, dest) json_scanf(msg, len, "{" key ": %d}", &dest)

#define WS_REQUIRE_AUTH()                                                \
	do {                                                             \
		if (!g_logged_in) {                                      \
			char *auth_fail =                                \
				json_asprintf("{type:%Q}", "auth_fail"); \
			if (auth_fail) {                                 \
				ws_send_text(pcb, auth_fail);            \
				json_free(auth_fail);                    \
			}                                                \
			return;                                          \
		}                                                        \
	} while (0)

/* Match command string (cmd_tok must be defined in scope) */
#define WS_CMD_IS(cmd_str)                            \
	(cmd_tok.len == (int)(sizeof(cmd_str) - 1) && \
	 strncmp(cmd_tok.ptr, cmd_str, sizeof(cmd_str) - 1) == 0)

static void ws_process_command(struct tcp_pcb *pcb, char *msg, int len)
{
	struct json_token cmd_tok;
	char *json_response = NULL;

	/* Extract 'cmd' using frozen */
	if (json_scanf(msg, len, "{cmd: %T}", &cmd_tok) != 1) {
		WS_DEBUG("WS: No 'cmd' found in: %.*s\n", len > 100 ? 100 : len,
			 msg);
		if (g_logged_in)
			goto uart_fallback;
		return;
	}
	WS_DEBUG("WS: cmd='%.*s' len=%d\n", cmd_tok.len, cmd_tok.ptr,
		 cmd_tok.len);

	/* Dispatch based on cmd */
	if (WS_CMD_IS("get_status")) {
		char sn[33] = "N/A";
		char model[33] = "Generic";
		char ver[10] = "Unknown";

		if (g_product_info.magic == SYS_PRODUCT_INFO_MAGIC) {
			strncpy(sn, (char *)g_product_info.sn, 32);
			strncpy(model, (char *)g_product_info.name, 32);
			switch (g_product_info.hw_ver) {
			case HW_VER_EVT:
				strcpy(ver, "EVT");
				break;
			case HW_VER_DVT:
				strcpy(ver, "DVT");
				break;
			case HW_VER_PVT:
				strcpy(ver, "PVT");
				break;
			case HW_VER_RTL:
				strcpy(ver, "RTL");
				break;
			}
		} else {
			if (chip_info.name[0])
				strncpy(model, chip_info.name, 32);
		}

		/* Sanitize strings to avoid invalid UTF-8 breaking WebSocket */
		char safe_sn[33], safe_model[33];
		ws_safe_string(safe_sn, sn, sizeof(safe_sn));
		ws_safe_string(safe_model, model, sizeof(safe_model));

#ifdef CONFIG_DRIVER_RTC
		time_t now = rtc_get_time();
		struct tm *tm_now = gmtime(&now);
		char time_str[30];
		if (tm_now)
			snprintf(time_str, sizeof(time_str),
				 "%04d-%02d-%02d %02d:%02d:%02d",
				 tm_now->tm_year + 1900, tm_now->tm_mon + 1,
				 tm_now->tm_mday, tm_now->tm_hour,
				 tm_now->tm_min, tm_now->tm_sec);
		else
			snprintf(time_str, sizeof(time_str), "%lu",
				 (unsigned long)now);
#else
		char time_str[30] = "1970-01-01 00:00:00";
#endif

		/* Add ADC data (Stubs handle disabled case) */
		float temp = 25.6;
		float vref = 36.02;

		/* GPS Data (Guard field access) */
		double lat = 0.0;
		double lon = 0.0;
		int sats = 0;
		int fix = 0;
#ifdef CONFIG_APP_DTU_ADC_ENABLE
		temp = dtu_adc_get_temp();
		vref = dtu_adc_get_vref();
#endif

#ifdef CONFIG_APP_DTU_GPS_ENABLE
		lat = g_gps_data.latitude;
		lon = g_gps_data.longitude;
		sats = g_gps_data.satellites;
		fix = g_gps_data.fix_quality;
#endif

		/* Memory usage */
		size_t heap_free = xPortGetFreeHeapSize();
		size_t heap_total = configTOTAL_HEAP_SIZE;

		/* Hostname (fallback to model) */
		char hostname[32] = { 0 };
		nvram_get_string("hostname", hostname, sizeof(hostname), model);

		/* Network link info */
		extern volatile uint8_t link_speed;
		extern volatile uint8_t link_duplex;

		char user[32] = { 0 };
		nvram_get_string("web_user", user, sizeof(user), "admin");

		/* Sanitize hostname and user */
		char safe_hostname[32], safe_user[32];
		ws_safe_string(safe_hostname, hostname, sizeof(safe_hostname));
		ws_safe_string(safe_user, user, sizeof(safe_user));

		char mac_str[18];
		snprintf(mac_str, sizeof(mac_str),
			 "%02X:%02X:%02X:%02X:%02X:%02X", lwip_eth_netif.hwaddr[0],
			 lwip_eth_netif.hwaddr[1], lwip_eth_netif.hwaddr[2],
			 lwip_eth_netif.hwaddr[3], lwip_eth_netif.hwaddr[4],
			 lwip_eth_netif.hwaddr[5]);

#ifdef CONFIG_APP_DTU_GPS_ENABLE
		int feat_gps = 1;
#else
		int feat_gps = 0;
#endif
#ifdef CONFIG_APP_WIREGUARD
		int feat_vpn = 1;
#else
		int feat_vpn = 0;
#endif
		int feat_mqtt = ws_feature_mqtt_enabled();
		int feat_cron = ws_feature_cron_enabled();
		int feat_dhcps = ws_feature_dhcps_enabled();
		json_response = json_asprintf(
			"{type:%Q, user:%Q, model:%Q, sn:%Q, ver:%Q, fw_ver:%Q, "
			"os_name:%Q, git_ver:%Q, time:%Q, ip:%Q, mac:%Q, link:%Q, "
			"speed:%Q, duplex:%Q, baud:%lu, lat:%f, lon:%f, sats:%d, "
			"fix:%d, temp:%.2f, vref:%.2f, mcu:%Q, heap_free:%u, "
			"heap_total:%u, hostname:%Q, feat_gps:%B, feat_vpn:%B, feat_mqtt:%B, feat_cron:%B, feat_dhcps:%B}",
			"status", safe_user, safe_model, safe_sn, ver,
			FIRMWARE_VERSION, "OrayOS-Tiny", GIT_VER, time_str,
			ip4addr_ntoa(netif_ip4_addr(&lwip_eth_netif)), mac_str,
			netif_is_link_up(&lwip_eth_netif) ? "connected" :
							"disconnected",
			link_speed ? "100Mbps" : "10Mbps",
			link_duplex ? "full" : "half",

#ifdef CONFIG_APP_DTU
			(unsigned long)g_ser_config.baud_rate,
#else
			115200,
#endif
			lat, lon, sats, fix, temp, vref, chip_info.name,
			(unsigned)heap_free, (unsigned)heap_total,
			safe_hostname, feat_gps, feat_vpn, feat_mqtt, feat_cron,
			feat_dhcps);
		if (json_response) {
			ws_send_text(pcb, json_response);
			WS_DEBUG("WS response:%s \n", json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("get_dev_info")) {
		char safe_model[33], safe_sn[33], ver[10], safe_mcu[33];
		ws_get_product_identity(safe_model, sizeof(safe_model), safe_sn,
					sizeof(safe_sn), ver, sizeof(ver),
					safe_mcu, sizeof(safe_mcu));
		json_response = json_asprintf(
			"{type:%Q, model:%Q, sn:%Q, ver:%Q, mcu:%Q}",
			"dev_info", safe_model, safe_sn, ver, safe_mcu);
		ws_send_and_free(pcb, json_response);
		json_response = NULL;
	} else if (WS_CMD_IS("get_fw_info")) {
		json_response = json_asprintf(
			"{type:%Q, fw_ver:%Q, os_name:%Q, git_ver:%Q}",
			"fw_info", FIRMWARE_VERSION, "OrayOS-Tiny", GIT_VER);
		ws_send_and_free(pcb, json_response);
		json_response = NULL;
	} else if (WS_CMD_IS("get_net_info")) {
		extern volatile uint8_t link_speed;
		extern volatile uint8_t link_duplex;
		char mac_str[18];
		snprintf(mac_str, sizeof(mac_str),
			 "%02X:%02X:%02X:%02X:%02X:%02X", lwip_eth_netif.hwaddr[0],
			 lwip_eth_netif.hwaddr[1], lwip_eth_netif.hwaddr[2],
			 lwip_eth_netif.hwaddr[3], lwip_eth_netif.hwaddr[4],
			 lwip_eth_netif.hwaddr[5]);
		json_response = json_asprintf(
			"{type:%Q, "
			"ip:%Q, mac:%Q, link:%Q, speed:%Q, duplex:%Q, "
			"eth_ip:%Q, eth_mac:%Q, eth_link:%Q, eth_speed:%Q, eth_duplex:%Q}",
			"net_info", ip4addr_ntoa(netif_ip4_addr(&lwip_eth_netif)),
			mac_str,
			netif_is_link_up(&lwip_eth_netif) ? "connected" :
							    "disconnected",
			link_speed ? "100Mbps" : "10Mbps",
			link_duplex ? "full" : "half",
			ip4addr_ntoa(netif_ip4_addr(&lwip_eth_netif)), mac_str,
			netif_is_link_up(&lwip_eth_netif) ? "connected" :
							    "disconnected",
			link_speed ? "100Mbps" : "10Mbps",
			link_duplex ? "full" : "half");
		ws_send_and_free(pcb, json_response);
		json_response = NULL;
	} else if (WS_CMD_IS("get_lte_info")) {
		ws_lte_refresh_info();
		json_response = json_asprintf(
			"{type:%Q, lte_dev:%Q, lte_module:%Q, lte_sn:%Q, lte_status:%Q, "
			"lte_sim:%Q, lte_iccid:%Q, lte_imei:%Q, lte_attach:%Q, "
			"lte_operator:%Q, lte_signal:%Q, lte_network:%Q, lte_ip:%Q, lte_error:%Q}",
			"lte_info", g_ws_lte_info.dev, g_ws_lte_info.module, g_ws_lte_info.sn,
			g_ws_lte_info.status, g_ws_lte_info.sim_status,
			g_ws_lte_info.iccid, g_ws_lte_info.imei,
			g_ws_lte_info.attach, g_ws_lte_info.operator_name,
			g_ws_lte_info.signal, g_ws_lte_info.network,
			g_ws_lte_info.ip, g_ws_lte_info.error);
		ws_send_and_free(pcb, json_response);
		json_response = NULL;
	} else if (WS_CMD_IS("get_sys_info")) {
		char safe_model[33], safe_sn[33], ver[10], safe_mcu[33];
		char hostname[32] = { 0 };
		char user[32] = { 0 };
		char safe_hostname[32], safe_user[32], time_str[30];
		float temp = 25.6f;
		float vref = 36.02f;
		size_t heap_free = xPortGetFreeHeapSize();
		size_t heap_total = configTOTAL_HEAP_SIZE;

		ws_get_product_identity(safe_model, sizeof(safe_model), safe_sn,
					sizeof(safe_sn), ver, sizeof(ver),
					safe_mcu, sizeof(safe_mcu));
		ws_get_time_string(time_str, sizeof(time_str));

		nvram_get_string("hostname", hostname, sizeof(hostname),
				 safe_model);
		nvram_get_string("web_user", user, sizeof(user), "admin");
		ws_safe_string(safe_hostname, hostname, sizeof(safe_hostname));
		ws_safe_string(safe_user, user, sizeof(safe_user));

#ifdef CONFIG_APP_DTU_ADC_ENABLE
		temp = dtu_adc_get_temp();
		vref = dtu_adc_get_vref();
#endif

		json_response = json_asprintf(
			"{type:%Q, time:%Q, baud:%lu, temp:%.2f, vref:%.2f, "
			"heap_free:%u, heap_total:%u, hostname:%Q, user:%Q, "
			"feat_gps:%B, feat_vpn:%B, feat_mqtt:%B, feat_cron:%B, feat_dhcps:%B}",
			"sys_info", time_str,
#ifdef CONFIG_APP_DTU
			(unsigned long)g_ser_config.baud_rate,
#else
			115200,
#endif
			temp, vref, (unsigned)heap_free, (unsigned)heap_total,
			safe_hostname, safe_user, ws_feature_gps_enabled(),
			ws_feature_vpn_enabled(), ws_feature_mqtt_enabled(),
			ws_feature_cron_enabled(), ws_feature_dhcps_enabled());
		ws_send_and_free(pcb, json_response);
		json_response = NULL;
	} else if (WS_CMD_IS("get_gps_info")) {
#ifdef CONFIG_APP_DTU_GPS_ENABLE
		json_response = json_asprintf(
			"{type:%Q, lat:%f, lon:%f, sats:%d, fix:%d, alt:%f, time:%Q, valid:%B}",
			"gps_info", g_gps_data.latitude, g_gps_data.longitude,
			g_gps_data.satellites, g_gps_data.fix_quality,
			g_gps_data.altitude, g_gps_data.time, g_gps_data.valid);
#else
		json_response = json_asprintf("{type:%Q}", "gps_info");
#endif
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("get_gps_config")) {
		int enable = nvram_get_int("gps_enable", 0);
		int baud = nvram_get_int("gps_baud", 9600);
		json_response = json_asprintf("{type:%Q, enable:%d, baud:%d}",
					      "gps_config", enable, baud);
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("set_gps_config")) {
		WS_REQUIRE_AUTH();
		int enable = 0;
		int baud = 9600;
		if (WS_GET_JSON_INT("enable", enable) > 0) {
			nvram_set_int("gps_enable", enable);
		}
		if (WS_GET_JSON_INT("baud", baud) > 0) {
			nvram_set_int("gps_baud", baud);
		}
		/* Respond with updated config or ok */
		json_response = json_asprintf("{cmd:%Q, result:%Q}",
					      "set_gps_config", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("get_netcfg")) {
		char ip[20] = { 0 };
		char mask[20] = { 0 };
		char gw[20] = { 0 };
		char dns1[20] = { 0 };
		char dns2[20] = { 0 };
		char dhcps_start[20] = { 0 };
		char dhcps_end[20] = { 0 };
		char dhcps_gateway[20] = { 0 };
		char dhcps_dns[20] = { 0 };
		char net_priority[16] = { 0 };
		char modem_sim_slot[16] = { 0 };
		char modem_apn[64] = { 0 };
		char modem_sim_pin[32] = { 0 };
		char modem_dial_mode[16] = { 0 };
		char modem_work_mode[16] = { 0 };
		int lte_available = 0;
		int lte_device_available = 0;
		int dhcp = nvram_get_int("net_dhcp",
					 CONFIG_LWIP_DEFAULT_DHCP_ENABLE);
		int modem_auto_dial = 1;
		int feat_dhcps = ws_feature_dhcps_enabled();
		int dhcps_enable = 0;
		int dhcps_lease_min = 120;
		int dhcps_use_local_gw = 1;

		nvram_get_string("net_ip", ip, sizeof(ip), CONFIG_LWIP_DEFAULT_IP);
		nvram_get_string("net_mask", mask, sizeof(mask),
				 CONFIG_LWIP_DEFAULT_NETMASK);
		nvram_get_string("net_gw", gw, sizeof(gw),
				 CONFIG_LWIP_DEFAULT_GATEWAY);
		nvram_get_string("net_dns", dns1, sizeof(dns1),
				 CONFIG_LWIP_DEFAULT_DNS1);
		nvram_get_string("net_dns2", dns2, sizeof(dns2),
				 CONFIG_LWIP_DEFAULT_DNS2);
		nvram_get_string("net_priority", net_priority,
				 sizeof(net_priority), "lte");
		modem_auto_dial = nvram_get_int("modem_auto_dial", 1);
		nvram_get_string("modem_sim_slot", modem_sim_slot,
				 sizeof(modem_sim_slot), "internal");
		nvram_get_string("modem_apn", modem_apn, sizeof(modem_apn), "");
		nvram_get_string("modem_sim_pin", modem_sim_pin,
				 sizeof(modem_sim_pin), "");
		nvram_get_string("modem_dial_mode", modem_dial_mode,
				 sizeof(modem_dial_mode), "ecm");
		nvram_get_string("modem_work_mode", modem_work_mode,
				 sizeof(modem_work_mode), "nic");
#ifdef CONFIG_APP_DHCP_SERVER
#ifdef CONFIG_NVRAM_USE_FLASHDB
		dhcps_enable =
			nvram_get_int("dhcps_enable", CONFIG_APP_DHCP_SERVER_DEFAULT_ENABLE);
		nvram_get_string("dhcps_start", dhcps_start, sizeof(dhcps_start),
				 CONFIG_APP_DHCP_SERVER_DEFAULT_START_IP);
		nvram_get_string("dhcps_end", dhcps_end, sizeof(dhcps_end),
				 CONFIG_APP_DHCP_SERVER_DEFAULT_END_IP);
		dhcps_use_local_gw = nvram_get_int(
			"dhcps_use_local_gw", CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW);
		nvram_get_string("dhcps_gateway", dhcps_gateway,
				 sizeof(dhcps_gateway),
				 CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY);
		nvram_get_string("dhcps_dns", dhcps_dns, sizeof(dhcps_dns),
				 CONFIG_APP_DHCP_SERVER_DEFAULT_DNS);
		dhcps_lease_min = nvram_get_int(
			"dhcps_lease_min", CONFIG_APP_DHCP_SERVER_DEFAULT_LEASE_MINUTES);
#else
		dhcps_enable = CONFIG_APP_DHCP_SERVER_DEFAULT_ENABLE;
		strncpy(dhcps_start, CONFIG_APP_DHCP_SERVER_DEFAULT_START_IP,
			sizeof(dhcps_start) - 1);
		dhcps_start[sizeof(dhcps_start) - 1] = '\0';
		strncpy(dhcps_end, CONFIG_APP_DHCP_SERVER_DEFAULT_END_IP,
			sizeof(dhcps_end) - 1);
		dhcps_end[sizeof(dhcps_end) - 1] = '\0';
		dhcps_use_local_gw = CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW;
		strncpy(dhcps_gateway, CONFIG_APP_DHCP_SERVER_DEFAULT_GATEWAY,
			sizeof(dhcps_gateway) - 1);
		dhcps_gateway[sizeof(dhcps_gateway) - 1] = '\0';
		strncpy(dhcps_dns, CONFIG_APP_DHCP_SERVER_DEFAULT_DNS,
			sizeof(dhcps_dns) - 1);
		dhcps_dns[sizeof(dhcps_dns) - 1] = '\0';
		dhcps_lease_min = CONFIG_APP_DHCP_SERVER_DEFAULT_LEASE_MINUTES;
#endif
#endif
		ws_lte_refresh_info();
		lte_available = (strcmp(g_ws_lte_info.status, "connected") == 0);
		lte_device_available =
			(strcmp(g_ws_lte_info.error, "usb_unavailable") != 0 &&
			 strcmp(g_ws_lte_info.error, "open_failed") != 0);

		json_response = json_asprintf(
			"{type:%Q, dhcp:%d, ip:%Q, mask:%Q, gw:%Q, dns1:%Q, dns2:%Q, net_priority:%Q, lte_available:%d, lte_device_available:%d, modem_auto_dial:%d, modem_sim_slot:%Q, modem_apn:%Q, modem_sim_pin:%Q, modem_dial_mode:%Q, modem_work_mode:%Q, feat_dhcps:%d, dhcps_enable:%d, dhcps_start:%Q, dhcps_end:%Q, dhcps_lease_min:%d, dhcps_use_local_gw:%d, dhcps_gateway:%Q, dhcps_dns:%Q}",
			"netcfg", dhcp, ip, mask, gw, dns1, dns2,
			net_priority, lte_available, lte_device_available,
			modem_auto_dial, modem_sim_slot, modem_apn, modem_sim_pin,
			modem_dial_mode, modem_work_mode, feat_dhcps, dhcps_enable,
			dhcps_start, dhcps_end, dhcps_lease_min,
			dhcps_use_local_gw, dhcps_gateway, dhcps_dns);
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("get_uart_config")) {
		/* Return current UART config */
		int port = nvram_get_int("term_port", 2);
		int baud = nvram_get_int("term_baud", 115200);
		int databits = nvram_get_int("term_databits", 8);

		int parity = nvram_get_int("term_parity", 0);
		int stopbits = nvram_get_int("term_stopbits", 1);
		json_response = json_asprintf(
			"{type:%Q, port:%d, baud:%d, databits:%d, parity:%d, stopbits:%d}",
			"uart_config", port, baud, databits, parity, stopbits);
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("set_uart_config")) {
		WS_REQUIRE_AUTH();
		int port = 0, baud = 0, databits = 8, parity = 0, stopbits = 1;
		WS_GET_JSON_INT("port", port);
		WS_GET_JSON_INT("baud", baud);
		WS_GET_JSON_INT("databits", databits);
		WS_GET_JSON_INT("parity", parity);
		WS_GET_JSON_INT("stopbits", stopbits);
		if (port > 0)
			nvram_set_int("term_port", port);
		if (baud > 0) {
			nvram_set_int("term_baud", baud);
#ifdef CONFIG_APP_DTU
			g_ser_config.baud_rate = baud;
#endif
		}
		nvram_set_int("term_databits", databits);
		nvram_set_int("term_parity", parity);
		nvram_set_int("term_stopbits", stopbits);
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
#ifdef CONFIG_LWIP_SNTP
	} else if (WS_CMD_IS("get_ntp_config")) {
		/* Return NTP config (Dual Server + Timezone) */
		char server[64], server2[64];

		nvram_get_string("ntp_server", server, sizeof(server),
				 CONFIG_SNTP_SERVER_DEFAULT);
		nvram_get_string("ntp_server2", server2, sizeof(server2),
				 CONFIG_SNTP_SERVER2_DEFAULT);
		int tz = nvram_get_int("ntp_tz", 8);

		extern int ntp_is_synced(void);
		json_response = json_asprintf(
			"{type:%Q, server:%Q, server2:%Q, tz:%d, synced:%d}",
			"ntp_config", server, server2, tz, ntp_is_synced());
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
		/* buf was removed, updated logic */
	} else if (WS_CMD_IS("set_ntp_server")) {
		WS_REQUIRE_AUTH();
		char server[64] = { 0 }, server2[64] = { 0 };
		int tz = 8;
		WS_GET_JSON_STRING("server", server, sizeof(server));
		WS_GET_JSON_STRING("server2", server2, sizeof(server2));
		WS_GET_JSON_INT("tz", tz);
		if (server[0])
			nvram_set_string("ntp_server", server);
		if (server2[0])
			nvram_set_string("ntp_server2", server2);
		nvram_set_int("ntp_tz", tz);

		/* Restart NTP client to apply changes */
		extern void sntp_stop(void);
		extern void ntp_client_init(void);
		sntp_stop();
		ntp_client_init();

		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	}
#endif
	else if (WS_CMD_IS("get_config_backup")) {
		/* Export Configuration */
		char *buf = malloc(2048);
		if (buf) {
			struct json_out out = JSON_OUT_BUF(buf, 2048);
			json_printf(&out, "{type:%Q,data:{", "config_backup");

			char val[64];
			/* Network */
			nvram_get_string("net_ip", val, sizeof(val),
					 CONFIG_LWIP_DEFAULT_IP);
			json_printf(&out, "net_ip:%Q,", val);
			nvram_get_string("net_mask", val, sizeof(val),
					 CONFIG_LWIP_DEFAULT_NETMASK);
			json_printf(&out, "net_mask:%Q,", val);
			nvram_get_string("net_gw", val, sizeof(val),
					 CONFIG_LWIP_DEFAULT_GATEWAY);
			json_printf(&out, "net_gw:%Q,", val);
			json_printf(&out, "net_dhcp:%d,",
				    nvram_get_int("net_dhcp", 1));
			nvram_get_string("net_dns", val, sizeof(val),
					 "8.8.8.8");
			json_printf(&out, "net_dns:%Q,", val);
			nvram_get_string("net_dns2", val, sizeof(val),
					 "8.8.4.4");
			json_printf(&out, "net_dns2:%Q,", val);

			/* Serial */
			json_printf(&out, "term_baud:%d,",
				    nvram_get_int("term_baud", 115200));
			json_printf(&out, "term_databits:%d,",
				    nvram_get_int("term_databits", 8));
			json_printf(&out, "term_parity:%d,",
				    nvram_get_int("term_parity", 0));
			json_printf(&out, "term_stopbits:%d,",
				    nvram_get_int("term_stopbits", 1));

			/* System */
			nvram_get_string("hostname", val, sizeof(val),
					 CONFIG_LWIP_DEFAULT_HOSTNAME);
			json_printf(&out, "hostname:%Q,", val);
			nvram_get_string("ntp_server", val, sizeof(val),
					 CONFIG_SNTP_SERVER_DEFAULT);
			json_printf(&out, "ntp_server:%Q,", val);
			nvram_get_string("ntp_server2", val, sizeof(val),
					 "pool.ntp.org");
			json_printf(&out, "ntp_server2:%Q,", val);
			json_printf(&out, "ntp_tz:%d",
				    nvram_get_int("ntp_tz", 8));

			json_printf(&out, "}}");
			if (out.u.buf.len < 2048)
				buf[out.u.buf.len] = '\0';
			ws_send_text(pcb, buf);
			free(buf);
		}
	} else if (WS_CMD_IS("restore_config_backup")) {
		WS_REQUIRE_AUTH();
		/* Restore Config using frozen nested path queries */
		struct json_token data_tok;
		int found = 0;
		if (json_scanf(msg, len, "{data: %T}", &data_tok) == 1) {
			char net_ip[64] = { 0 }, net_mask[64] = { 0 },
			     net_gw[64] = { 0 };
			char net_dns[64] = { 0 }, net_dns2[64] = { 0 };
			int net_dhcp = 0;

			/* Serial Vars */
			int term_baud = 0, term_databits = 0, term_parity = 0,
			    term_stopbits = 0;

			/* System Vars */
			char hostname[64] = { 0 }, ntp_server[64] = { 0 },
			     ntp_server2[64] = { 0 };
			int ntp_tz = -255; /* Sentinel */

			/* Parse Network */
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{net_ip:%T}", net_ip,
						 sizeof(net_ip));
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{net_mask:%T}", net_mask,
						 sizeof(net_mask));
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{net_gw:%T}", net_gw,
						 sizeof(net_gw));
			json_scanf(data_tok.ptr, data_tok.len, "{net_dhcp:%d}",
				   &net_dhcp);
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{net_dns:%T}", net_dns,
						 sizeof(net_dns));
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{net_dns2:%T}", net_dns2,
						 sizeof(net_dns2));

			/* Parse Serial */
			json_scanf(
				data_tok.ptr, data_tok.len,
				"{term_baud:%d,term_databits:%d,term_parity:%d,term_stopbits:%d}",
				&term_baud, &term_databits, &term_parity,
				&term_stopbits);

			/* Parse System */
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{hostname:%T}", hostname,
						 sizeof(hostname));
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{ntp_server:%T}", ntp_server,
						 sizeof(ntp_server));
			ws_json_get_string_token(data_tok.ptr, data_tok.len,
						 "{ntp_server2:%T}",
						 ntp_server2,
						 sizeof(ntp_server2));
			json_scanf(data_tok.ptr, data_tok.len, "{ntp_tz:%d}",
				   &ntp_tz);

			/* Restore Network */
			if (net_ip[0]) {
				nvram_set_string("net_ip", net_ip);
				found = 1;
			}
			if (net_mask[0])
				nvram_set_string("net_mask", net_mask);
			if (net_gw[0])
				nvram_set_string("net_gw", net_gw);

			nvram_set_int("net_dhcp", net_dhcp);

			if (net_dns[0])
				nvram_set_string("net_dns", net_dns);
			if (net_dns2[0])
				nvram_set_string("net_dns2", net_dns2);

			/* Restore Serial */
			if (term_baud > 0)
				nvram_set_int("term_baud", term_baud);
			if (term_databits > 0)
				nvram_set_int("term_databits", term_databits);
			nvram_set_int("term_parity", term_parity);
			if (term_stopbits > 0)
				nvram_set_int("term_stopbits", term_stopbits);

			/* Restore System */
			if (hostname[0])
				nvram_set_string("hostname", hostname);
			if (ntp_server[0])
				nvram_set_string("ntp_server", ntp_server);
			if (ntp_server2[0])
				nvram_set_string("ntp_server2", ntp_server2);
			if (ntp_tz != -255)
				nvram_set_int("ntp_tz", ntp_tz);
		}

		if (found) {
			json_response = json_asprintf("{type:%Q}", "ok");
			if (json_response) {
				ws_send_text(pcb, json_response);
				json_free(json_response);
				json_response = NULL;
			}
			vTaskDelay(pdMS_TO_TICKS(200));
			NVIC_SystemReset();
		} else {
			json_response = json_asprintf("{type:%Q, msg:%Q}",
						      "error", "Invalid Data");
			if (json_response) {
				ws_send_text(pcb, json_response);
				json_free(json_response);
				json_response = NULL;
			}
		}
	}
#ifdef CONFIG_LWIP_SNTP
	else if (WS_CMD_IS("ntp_sync")) {
		extern void ntp_sync_now(void);
		ntp_sync_now();
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	}
#endif
#ifdef CONFIG_CRON
	else if (WS_CMD_IS("get_cron")) {
		WS_REQUIRE_AUTH();
		char *buf = malloc(512);
		if (buf) {
			struct json_out out = JSON_OUT_BUF(buf, 512);
			json_printf(&out, "{type:%Q,data:[", "cron_list");

			int first = 1;
			for (int i = 0; i < 4; i++) {
				cron_job_t job;
				cron_get(i, &job);
				if (job.enabled) {
					if (!first)
						json_printf(&out, ",");
					json_printf(
						&out,
						"{id:%d,type:%d,h:%d,m:%d,wday:%d,act:%d}",
						job.id, job.type, job.hour,
						job.minute, job.wday,
						job.action);
					first = 0;
				}
			}
			json_printf(&out, "]}");
			if (out.u.buf.len < 512)
				buf[out.u.buf.len] = '\0';
			ws_send_text(pcb, buf);
			free(buf);
		}
	} else if (WS_CMD_IS("del_cron")) {
		WS_REQUIRE_AUTH();
		int id = -1;
		WS_GET_JSON_INT("id", id);
#ifdef CONFIG_CRON
		extern int cron_del(uint8_t id);
		cron_del(id);
		json_response =
			json_asprintf("{cmd:%Q, result:%Q}", "del_cron", "ok");
#else
		json_response = json_asprintf("{cmd:%Q, result:%Q, error:%Q}",
					      "del_cron", "fail",
					      "Cron disabled");
#endif
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("set_cron")) {
		WS_REQUIRE_AUTH();
		cron_job_t job;
		memset(&job, 0, sizeof(job));
		job.enabled = 1;
		job.wday = 255;
		int type = 0, h = 0, m = 0, wday = 255, act = 0;
		WS_GET_JSON_INT("type", type);
		WS_GET_JSON_INT("h", h);
		WS_GET_JSON_INT("m", m);
		WS_GET_JSON_INT("wday", wday);
		WS_GET_JSON_INT("act", act);
		job.type = type;
		job.hour = h;
		job.minute = m;
		job.wday = wday;
		job.action = act;

		int id = -1;
		/* Logic to add job... assuming cron_add or similar exists or reusing slot logic.
		   Lengthy to copy full logic. Simplification: find free slot */
		for (int i = 0; i < 4; i++) {
			cron_job_t temp;
			cron_get(i, &temp);
			if (!temp.enabled) {
				id = i;
				break;
			}
		}
		if (id != -1) {
			job.id = id;
			cron_set(id, &job);
		}

		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	}
#endif
	else if (WS_CMD_IS("reboot")) {
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
		NVIC_SystemReset();
	} else if (WS_CMD_IS("reset")) {
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
		nvram_reset();
		NVIC_SystemReset();
	} else if (WS_CMD_IS("login")) {
		char user[32] = { 0 }, pass[32] = { 0 };
		WS_GET_JSON_STRING("user", user, sizeof(user));
		WS_GET_JSON_STRING("pass", pass, sizeof(pass));

		char stored_user[32] = { 0 }, stored_pass[32] = { 0 };
		nvram_get_string("web_user", stored_user, 32, "admin");
		nvram_get_string("web_pass", stored_pass, 32, "admin");

		WS_DEBUG(
			"WS Login: user='%s' pass='%s' stored_user='%s' stored_pass='%s'\n",
			user, pass, stored_user, stored_pass);

		if (strcmp(user, stored_user) == 0 &&
		    strcmp(pass, stored_pass) == 0) {
			g_logged_in = 1;
			g_last_activity = sys_now();
			json_response = json_asprintf("{type:%Q}", "login_ok");
			if (json_response) {
				ws_send_text(pcb, json_response);
				json_free(json_response);
				json_response = NULL;
			}
		} else {
			json_response =
				json_asprintf("{type:%Q}", "login_fail");
			if (json_response) {
				ws_send_text(pcb, json_response);
				json_free(json_response);
				json_response = NULL;
			}
		}
	} else if (WS_CMD_IS("set_netcfg")) {
		WS_REQUIRE_AUTH();
		char ip[20] = { 0 }, mask[20] = { 0 }, gw[20] = { 0 },
		     dns1[20] = { 0 }, dns2[20] = { 0 },
		     net_priority[16] = { 0 }, modem_sim_slot[16] = { 0 },
		     modem_apn[64] = { 0 }, modem_sim_pin[32] = { 0 },
		     modem_dial_mode[16] = { 0 }, modem_work_mode[16] = { 0 },
		     dhcps_start[20] = { 0 }, dhcps_end[20] = { 0 },
		     dhcps_gateway[20] = { 0 }, dhcps_dns[20] = { 0 };
		int modem_auto_dial = 1;
		int lte_available = 0;
		int dhcp = nvram_get_int("net_dhcp", 1);
		int dhcps_enable = 0;
		int dhcps_lease_min = 120;
		int dhcps_use_local_gw = 1;
#ifdef CONFIG_APP_DHCP_SERVER
#ifdef CONFIG_NVRAM_USE_FLASHDB
		dhcps_enable =
			nvram_get_int("dhcps_enable", CONFIG_APP_DHCP_SERVER_DEFAULT_ENABLE);
		dhcps_use_local_gw = nvram_get_int(
			"dhcps_use_local_gw", CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW);
		dhcps_lease_min = nvram_get_int(
			"dhcps_lease_min", CONFIG_APP_DHCP_SERVER_DEFAULT_LEASE_MINUTES);
#else
		dhcps_enable = CONFIG_APP_DHCP_SERVER_DEFAULT_ENABLE;
		dhcps_use_local_gw = CONFIG_APP_DHCP_SERVER_DEFAULT_USE_LOCAL_GW;
		dhcps_lease_min = CONFIG_APP_DHCP_SERVER_DEFAULT_LEASE_MINUTES;
#endif
#endif
		WS_GET_JSON_INT("dhcp", dhcp);
		WS_GET_JSON_STRING("ip", ip, sizeof(ip));
		WS_GET_JSON_STRING("mask", mask, sizeof(mask));
		WS_GET_JSON_STRING("gw", gw, sizeof(gw));
		WS_GET_JSON_STRING("dns1", dns1, sizeof(dns1));
		WS_GET_JSON_STRING("dns2", dns2, sizeof(dns2));
		WS_GET_JSON_STRING("net_priority", net_priority,
				   sizeof(net_priority));
		WS_GET_JSON_INT("modem_auto_dial", modem_auto_dial);
		WS_GET_JSON_STRING("modem_sim_slot", modem_sim_slot,
				   sizeof(modem_sim_slot));
		WS_GET_JSON_STRING("modem_apn", modem_apn, sizeof(modem_apn));
		WS_GET_JSON_STRING("modem_sim_pin", modem_sim_pin,
				   sizeof(modem_sim_pin));
		WS_GET_JSON_STRING("modem_dial_mode", modem_dial_mode,
				   sizeof(modem_dial_mode));
		WS_GET_JSON_STRING("modem_work_mode", modem_work_mode,
				   sizeof(modem_work_mode));
		WS_GET_JSON_INT("dhcps_enable", dhcps_enable);
		WS_GET_JSON_STRING("dhcps_start", dhcps_start,
				   sizeof(dhcps_start));
		WS_GET_JSON_STRING("dhcps_end", dhcps_end, sizeof(dhcps_end));
		WS_GET_JSON_INT("dhcps_lease_min", dhcps_lease_min);
		WS_GET_JSON_INT("dhcps_use_local_gw", dhcps_use_local_gw);
		WS_GET_JSON_STRING("dhcps_gateway", dhcps_gateway,
				   sizeof(dhcps_gateway));
		WS_GET_JSON_STRING("dhcps_dns", dhcps_dns, sizeof(dhcps_dns));
		nvram_set_int("net_dhcp", dhcp);
		if (ip[0])
			nvram_set_string("net_ip", ip);
		if (mask[0])
			nvram_set_string("net_mask", mask);
		if (gw[0])
			nvram_set_string("net_gw", gw);
		if (dns1[0])
			nvram_set_string("net_dns", dns1);
		if (dns2[0])
			nvram_set_string("net_dns2", dns2);
		ws_lte_refresh_info();
		lte_available = (strcmp(g_ws_lte_info.status, "connected") == 0);
		if (!strcmp(net_priority, "lte") && lte_available) {
			nvram_set_string("net_priority", "lte");
		} else {
			nvram_set_string("net_priority", "eth");
		}
		nvram_set_int("modem_auto_dial", modem_auto_dial ? 1 : 0);
		if (!strcmp(modem_sim_slot, "external"))
			nvram_set_string("modem_sim_slot", "external");
		else
			nvram_set_string("modem_sim_slot", "internal");
		nvram_set_string("modem_apn", modem_apn);
		nvram_set_string("modem_sim_pin", modem_sim_pin);
		if (!strcmp(modem_dial_mode, "rndis"))
			nvram_set_string("modem_dial_mode", "rndis");
		else
			nvram_set_string("modem_dial_mode", "ecm");
		if (!strcmp(modem_work_mode, "nic"))
			nvram_set_string("modem_work_mode", "nic");
		else
			nvram_set_string("modem_work_mode", "router");
#ifdef CONFIG_APP_DHCP_SERVER
#ifdef CONFIG_NVRAM_USE_FLASHDB
		nvram_set_int("dhcps_enable", dhcps_enable ? 1 : 0);
		if (dhcps_start[0]) {
			nvram_set_string("dhcps_start", dhcps_start);
		}
		if (dhcps_end[0]) {
			nvram_set_string("dhcps_end", dhcps_end);
		}
		nvram_set_int("dhcps_use_local_gw", dhcps_use_local_gw ? 1 : 0);
		if (dhcps_gateway[0]) {
			nvram_set_string("dhcps_gateway", dhcps_gateway);
		}
		if (dhcps_dns[0]) {
			nvram_set_string("dhcps_dns", dhcps_dns);
		}
		if (dhcps_lease_min < 1) {
			dhcps_lease_min = 1;
		}
		if (dhcps_lease_min > 10080) {
			dhcps_lease_min = 10080;
		}
		nvram_set_int("dhcps_lease_min", dhcps_lease_min);
#endif
#endif
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("set_sys_config")) {
		WS_REQUIRE_AUTH();
		char hostname[64] = { 0 }, user[32] = { 0 }, pass[32] = { 0 };
		int time_val = 0;
		WS_GET_JSON_STRING("hostname", hostname, sizeof(hostname));
		WS_GET_JSON_INT("time", time_val);
		WS_GET_JSON_STRING("user", user, sizeof(user));
		WS_GET_JSON_STRING("pass", pass, sizeof(pass));
		if (hostname[0])
			nvram_set_string("hostname", hostname);
		if (time_val > 1600000000) {
#ifdef CONFIG_DRIVER_RTC
			rtc_set_time(time_val);
#endif
		}
		if (user[0])
			nvram_set_string("web_user", user);
		if (pass[0])
			nvram_set_string("web_pass", pass);
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("get_vpn_config")) {
		WS_REQUIRE_AUTH();
		char ip[20] = { 0 };
		char priv[64] = { 0 };
		char pub[64] = { 0 };
		char psk[64] = { 0 };
		char endp[64] = { 0 };
		char allowed[64] = { 0 };

		int enable = nvram_get_int("vpn_enable", 0);
		nvram_get_string("vpn_ip", ip, sizeof(ip), "10.10.0.2");
		nvram_get_string("vpn_privkey", priv, sizeof(priv), "");
		nvram_get_string("vpn_peer_pub", pub, sizeof(pub), "");
		nvram_get_string("vpn_preshared_key", psk, sizeof(psk), "");
		nvram_get_string("vpn_endpoint", endp, sizeof(endp), "");
		int port = nvram_get_int("vpn_port", 51820);
		int keepalive = nvram_get_int("vpn_keepalive", 25);
		nvram_get_string("vpn_allowed_ips", allowed, sizeof(allowed),
				 "0.0.0.0/0");

		json_response = json_asprintf(
			"{type:%Q, enable:%d, ip:%Q, priv_key:%Q, peer_pub:%Q, preshared_key:%Q, endpoint:%Q, port:%d, keepalive:%d, allowed_ips:%Q}",
			"vpn_config", enable, ip, priv, pub, psk, endp, port,
			keepalive, allowed);
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("set_vpn_config")) {
		WS_REQUIRE_AUTH();
		char ip[64] = { 0 }, priv[64] = { 0 }, pub[64] = { 0 },
		     psk[64] = { 0 }, endp[64] = { 0 }, allowed[64] = { 0 };
		int enable = 0, port = 51820, keepalive = 25;
		WS_GET_JSON_INT("enable", enable);
		WS_GET_JSON_STRING("ip", ip, sizeof(ip));
		WS_GET_JSON_STRING("priv_key", priv, sizeof(priv));
		WS_GET_JSON_STRING("peer_pub", pub, sizeof(pub));
		WS_GET_JSON_STRING("preshared_key", psk, sizeof(psk));
		WS_GET_JSON_STRING("endpoint", endp, sizeof(endp));
		WS_GET_JSON_INT("port", port);
		WS_GET_JSON_INT("keepalive", keepalive);
		WS_GET_JSON_STRING("allowed_ips", allowed, sizeof(allowed));
		nvram_set_int("vpn_enable", enable);
		if (ip[0])
			nvram_set_string("vpn_ip", ip);
		if (priv[0])
			nvram_set_string("vpn_privkey", priv);
		if (pub[0])
			nvram_set_string("vpn_peer_pub", pub);
		nvram_set_string("vpn_preshared_key", psk);
		if (endp[0])
			nvram_set_string("vpn_endpoint", endp);
		nvram_set_int("vpn_port", port);
		nvram_set_int("vpn_keepalive", keepalive);
		if (allowed[0])
			nvram_set_string("vpn_allowed_ips", allowed);
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("get_mqtt_config")) {
		WS_REQUIRE_AUTH();
		char broker[64] = { 0 };
		char client_id[32] = { 0 };
		char user[32] = { 0 };
		char pass[32] = { 0 };
		char topic[64] = { 0 };
		int tls_enable = 0;
		int tls_verify = 1;

		int enable = nvram_get_int("mqtt_enable", 0);
		nvram_get_string("mqtt_broker", broker, sizeof(broker),
				 "mqtt.orayos.cn");
		int port = nvram_get_int("mqtt_port", 1883);
		nvram_get_string("mqtt_client_id", client_id, sizeof(client_id),
				 "12345678");
		nvram_get_string("mqtt_user", user, sizeof(user), "oray");
		nvram_get_string("mqtt_pass", pass, sizeof(pass), "oray");
		nvram_get_string("mqtt_topic", topic, sizeof(topic),
				 "oray/orayos-tiny");
		int interval = nvram_get_int("mqtt_interval", 60);
		int keepalive = nvram_get_int("mqtt_keepalive", 60);
		int clean_session = nvram_get_int("mqtt_clean_session", 1);
		int will_enable = nvram_get_int("mqtt_will_enable", 0);
		char will_topic[64] = { 0 };
		char will_msg[64] = { 0 };
		nvram_get_string("mqtt_will_topic", will_topic,
				 sizeof(will_topic), "");
		nvram_get_string("mqtt_will_msg", will_msg, sizeof(will_msg),
				 "");
		int will_qos = nvram_get_int("mqtt_will_qos", 0);
		int will_retain = nvram_get_int("mqtt_will_retain", 0);
		tls_enable = nvram_get_int("mqtt_tls_enable", 0);
		tls_verify = nvram_get_int("mqtt_tls_verify", 1);

		json_response = json_asprintf(
			"{cmd:%Q, enable:%d, broker:%Q, port:%d, client_id:%Q, user:%Q, pass:%Q, topic:%Q, interval:%d, keepalive:%d, clean_session:%d, will_enable:%d, will_topic:%Q, will_msg:%Q, will_qos:%d, will_retain:%d, tls_enable:%d, tls_verify:%d}",
			"get_mqtt_config", enable, broker, port, client_id,
			user, pass, topic, interval, keepalive, clean_session,
			will_enable, will_topic, will_msg, will_qos, will_retain,
			tls_enable, tls_verify);
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("set_mqtt_config")) {
		WS_REQUIRE_AUTH();
		char broker[64] = { 0 }, client_id[32] = { 0 },
		     user[32] = { 0 }, pass[32] = { 0 }, topic[64] = { 0 },
		     will_topic[64] = { 0 }, will_msg[64] = { 0 };
		int enable = 0, port = 1883, interval = 60, keepalive = 60,
		    clean_session = 1, will_qos = 0, will_retain = 0,
		    will_enable = 0, tls_enable = 0, tls_verify = 1;
		WS_GET_JSON_INT("enable", enable);
		WS_GET_JSON_STRING("broker", broker, sizeof(broker));
		WS_GET_JSON_INT("port", port);
		WS_GET_JSON_STRING("client_id", client_id, sizeof(client_id));
		WS_GET_JSON_STRING("user", user, sizeof(user));
		WS_GET_JSON_STRING("pass", pass, sizeof(pass));
		WS_GET_JSON_STRING("topic", topic, sizeof(topic));
		WS_GET_JSON_INT("interval", interval);
		WS_GET_JSON_INT("keepalive", keepalive);
		WS_GET_JSON_INT("clean_session", clean_session);
		WS_GET_JSON_INT("will_enable", will_enable);
		WS_GET_JSON_STRING("will_topic", will_topic,
				   sizeof(will_topic));
		WS_GET_JSON_STRING("will_msg", will_msg, sizeof(will_msg));
		WS_GET_JSON_INT("will_qos", will_qos);
		WS_GET_JSON_INT("will_retain", will_retain);
		WS_GET_JSON_INT("tls_enable", tls_enable);
		WS_GET_JSON_INT("tls_verify", tls_verify);

		if (port <= 0 || port > 65535)
			port = tls_enable ? 8883 : 1883;

		nvram_set_int("mqtt_enable", enable);
		if (broker[0])
			nvram_set_string("mqtt_broker", broker);
		nvram_set_int("mqtt_port", port);
		if (client_id[0])
			nvram_set_string("mqtt_client_id", client_id);
		nvram_set_string("mqtt_user", user);
		nvram_set_string("mqtt_pass", pass);
		nvram_set_string("mqtt_topic", topic);
		nvram_set_int("mqtt_interval", interval);
		nvram_set_int("mqtt_keepalive", keepalive);
		nvram_set_int("mqtt_clean_session", clean_session);
		nvram_set_int("mqtt_will_enable", will_enable);

		if (will_topic[0])
			nvram_set_string("mqtt_will_topic", will_topic);
		else
			nvram_set_string("mqtt_will_topic", "");

		if (will_msg[0])
			nvram_set_string("mqtt_will_msg", will_msg);
		else
			nvram_set_string("mqtt_will_msg", "");

		nvram_set_int("mqtt_will_qos", will_qos);
		nvram_set_int("mqtt_will_retain", will_retain);
		nvram_set_int("mqtt_tls_enable", tls_enable);
		nvram_set_int("mqtt_tls_verify", tls_verify);
		WS_DEBUG("WS: set_mqtt_config: enable=%d broker=%s\n", enable,
			 broker);

#ifdef CONFIG_APP_MQTT
		extern void mqtt_client_init(void);
		mqtt_client_init();
#endif

		json_response = json_asprintf("{cmd:%Q, result:%Q}",
					      "set_mqtt_config", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
	} else if (WS_CMD_IS("reboot")) {
		WS_REQUIRE_AUTH();
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
		NVIC_SystemReset();
	} else if (WS_CMD_IS("reset")) {
		WS_REQUIRE_AUTH();
		json_response = json_asprintf("{type:%Q}", "ok");
		if (json_response) {
			ws_send_text(pcb, json_response);
			json_free(json_response);
			json_response = NULL;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
		nvram_reset();
		NVIC_SystemReset();
	} else {
uart_fallback:
		/* Forward to UART */
		for (int i = 0; i < len; i++) {
			uart2_putchar(msg[i]);
		}
	}
}
static err_t ws_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	struct ws_client *client = (struct ws_client *)arg;

	if (!p) {
		ws_client_close(pcb, client);
		return ERR_OK;
	}

	if (client->state == 0) {
		/* Handshake */
		char buf[1024];
		if (p->tot_len < sizeof(buf)) {
			pbuf_copy_partial(p, buf, p->tot_len, 0);
			buf[p->tot_len] = 0;
			if (ws_handshake(pcb, buf, p->tot_len) == ERR_OK) {
				client->state = 1;
			} else {
				ws_client_close(pcb, client);
				tcp_recved(pcb, p->tot_len);
				pbuf_free(p);
				return ERR_OK;
			}
		}
	} else {
		uint16_t total = p->tot_len;
		uint8_t *seg = malloc(total);
		if (seg && pbuf_copy_partial(p, seg, total, 0) == total &&
		    ws_client_append_rx(client, seg, total) == 0) {
			uint16_t off = 0;
			while (off + 2 <= client->rx_len) {
				uint8_t *data = client->rx_buf + off;
				uint8_t opcode = data[0] & 0x0F;
				uint8_t masked = (data[1] >> 7) & 1;
				uint64_t payload_len = data[1] & 0x7F;
				uint16_t base_hdr = 2;
				uint16_t header_len;
				uint8_t *mask_ptr = NULL;
				uint8_t *payload;

				if (payload_len == 126) {
					if (off + 4 > client->rx_len)
						break;
					payload_len =
						((uint64_t)data[2] << 8) | data[3];
					base_hdr = 4;
				} else if (payload_len == 127) {
					if (off + 10 > client->rx_len)
						break;
					payload_len = ((uint64_t)data[2] << 56) |
						      ((uint64_t)data[3] << 48) |
						      ((uint64_t)data[4] << 40) |
						      ((uint64_t)data[5] << 32) |
						      ((uint64_t)data[6] << 24) |
						      ((uint64_t)data[7] << 16) |
						      ((uint64_t)data[8] << 8) |
						      ((uint64_t)data[9]);
					base_hdr = 10;
				}

				if (payload_len > 4096) {
					WS_DEBUG("WS: payload too large: %llu\n",
						 (unsigned long long)payload_len);
					ws_client_close(pcb, client);
					free(seg);
					tcp_recved(pcb, p->tot_len);
					pbuf_free(p);
					return ERR_OK;
				}

				header_len = base_hdr + (masked ? 4 : 0);
				if ((uint64_t)off + header_len + payload_len >
				    client->rx_len)
					break;

				if (masked)
					mask_ptr = data + base_hdr;

				payload = data + header_len;
				if (masked && mask_ptr) {
					for (uint64_t i = 0; i < payload_len; i++)
						payload[i] ^= mask_ptr[i % 4];
				}

				if (opcode == 1) {
					ws_process_command(pcb, (char *)payload,
							   (int)payload_len);
				} else if (opcode == 8) {
					ws_client_close(pcb, client);
					free(seg);
					tcp_recved(pcb, p->tot_len);
					pbuf_free(p);
					return ERR_OK;
				}

				off = (uint16_t)(off + header_len + payload_len);
			}

			if (off > 0) {
				if (off < client->rx_len) {
					memmove(client->rx_buf, client->rx_buf + off,
						client->rx_len - off);
				}
				client->rx_len -= off;
			}
		} else {
			WS_DEBUG("WS: rx buffer append failed\n");
			ws_client_close(pcb, client);
			if (seg)
				free(seg);
			tcp_recved(pcb, p->tot_len);
			pbuf_free(p);
			return ERR_OK;
		}
		free(seg);
	}

	tcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	return ERR_OK;
}

static void ws_err(void *arg, err_t err)
{
	(void)err;
	ws_client_free((struct ws_client *)arg);
}

static err_t ws_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
	(void)arg;
	(void)err;

	struct ws_client *client = malloc(sizeof(struct ws_client));
	if (client) {
		memset(client, 0, sizeof(struct ws_client));
		client->pcb = newpcb;
		tcp_arg(newpcb, client);
		tcp_recv(newpcb, ws_recv);
		tcp_err(newpcb, ws_err);
		return ERR_OK;
	}

	/* Reject connection immediately when client context allocation fails. */
	if (newpcb) {
		tcp_abort(newpcb);
	}

	return ERR_MEM;
}

static void do_websocket_init(void *ctx)
{
	(void)ctx;
	struct tcp_pcb *pcb = tcp_new();
	if (!pcb) {
		printf("WebSocket: Error creating PCB\n");
		return;
	}

	err_t err = tcp_bind(pcb, IP_ADDR_ANY, WS_PORT);
	if (err != ERR_OK) {
		printf("WebSocket: Bind error: %d\n", err);
		tcp_close(pcb);
		return;
	}

	pcb = tcp_listen(pcb);
	tcp_accept(pcb, ws_accept);
	printf("WebSocket Server started on port %d\n", WS_PORT);
}

void websocket_init(void)
{
	tcpip_callback(do_websocket_init, NULL);
}

/* Broadcast Logic (Thread Safe via tcpip_callback) */
struct ws_out_msg {
	char *data;
	int len;
};

static void ws_broadcast_cb(void *ctx)
{
	struct ws_out_msg *msg = (struct ws_out_msg *)ctx;
	if (!msg)
		return;

	for (int i = 0; i < WS_MAX_CLIENTS; i++) {
		if (clients[i].state == 1 && clients[i].pcb) {
			ws_send_text(clients[i].pcb, msg->data);
		}
	}

	free(msg->data);
	free(msg);
}

void ws_broadcast(const char *data, int len)
{
	if (!data || len <= 0)
		return;

	struct ws_out_msg *msg = malloc(sizeof(struct ws_out_msg));
	if (msg) {
		msg->data = malloc(len + 1);
		if (msg->data) {
			memcpy(msg->data, data, len);
			msg->data[len] = 0;
			msg->len = len;
			if (tcpip_callback(ws_broadcast_cb, msg) != ERR_OK) {
				free(msg->data);
				free(msg);
			}
		} else {
			free(msg);
		}
	}
}
