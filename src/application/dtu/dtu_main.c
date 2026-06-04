#include "dtu.h"
#include "websocket.h"
#include "dtu_gps.h"
#include "dtu_adc.h"
#include "lwipopts.h"
#include <nvram_api.h>
#include "uart_driver.h"
#include "FreeRTOS.h"
#include "task.h"

#include "lwip/sockets.h"
#include "lwip/sys.h"
#include <string.h>
#include <stdio.h>

/* Global Config */
serial_server_config_t g_ser_config;

/* --- UART Mapping: Passthrough --- */
#if defined(CONFIG_APP_DTU_Passthrough_USE_UART3)
extern void uart3_init(uint32_t baudrate);
extern int uart3_getchar(void);
extern void uart3_putchar(uint8_t ch);
#define PASS_UART_INIT(b) uart3_init(b)
#define PASS_UART_GETCHAR() uart3_getchar()
#define PASS_UART_PUTCHAR(c) uart3_putchar(c)
#else
/* Default to UART2 */
#define PASS_UART_INIT(b) uart2_init(b)
#define PASS_UART_GETCHAR() uart2_getchar()
#define PASS_UART_PUTCHAR(c) uart2_putchar(c)
#endif

/* --- UART Mapping: GPS --- */
#if defined(CONFIG_APP_DTU_GPS_ENABLE)
#if defined(CONFIG_APP_DTU_GPS_USE_UART3)
extern void uart3_init(uint32_t baudrate);
extern int uart3_getchar(void);
#define GPS_UART_INIT(b) uart3_init(b)
#define GPS_UART_GETCHAR() uart3_getchar()
#else
/* Default to UART2 */
#define GPS_UART_INIT(b) uart2_init(b)
#define GPS_UART_GETCHAR() uart2_getchar()
#endif
#endif

/* --- Config Logic --- */
void serial_server_load_config(void)
{
	/* Set Defaults */
	memset(&g_ser_config, 0, sizeof(g_ser_config));
	g_ser_config.mode = 0; /* TCP */
	g_ser_config.local_port = 8888;
	strcpy(g_ser_config.mqtt_broker, "192.168.1.100");

	/* Load Baud Rate via KV (String mode) */
#ifdef CONFIG_APP_DTU_UART_BAUD
	g_ser_config.baud_rate =
		nvram_get_int("ser_baud", CONFIG_APP_DTU_UART_BAUD);
#else
	g_ser_config.baud_rate = nvram_get_int("ser_baud", 115200);
#endif
}

void serial_server_save_config(void)
{
	nvram_set_int("ser_baud", g_ser_config.baud_rate);
	printf("[DTU] Config saved (Baud: %d).\r\n", g_ser_config.baud_rate);
}

/* --- Modes --- */
static void ser_tcp_loop(void)
{
	int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (listen_fd < 0)
		return;

	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(g_ser_config.local_port);
	addr.sin_addr.s_addr = INADDR_ANY;

	if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		close(listen_fd);
		return;
	}
	listen(listen_fd, 1);

	while (1) {
		int client_fd = accept(listen_fd, NULL, NULL);
		if (client_fd >= 0) {
			printf("[Ser2Net] Connected\r\n");
			struct timeval tv;
			fd_set readfds;
			char buf[128];

			while (1) {
				/* Prepare select (Blocking 10ms) */
				FD_ZERO(&readfds);
				FD_SET(client_fd, &readfds);
				tv.tv_sec = 0;
				tv.tv_usec = 10000; /* 10ms timeout */

				/* Check Network */
				int ret = select(client_fd + 1, &readfds, NULL,
						 NULL, &tv);

				if (ret > 0) {
					if (FD_ISSET(client_fd, &readfds)) {
						/* Net -> UART */
						int len = recv(client_fd, buf,
							       sizeof(buf), 0);
						if (len > 0) {
							for (int i = 0; i < len;
							     i++)
								PASS_UART_PUTCHAR(
									buf[i]);
						} else if (len == 0) {
							/* Closed */
							break;
						}
					}
				} else if (ret < 0) {
					/* Error */
					printf("[Ser2Net] Select error\r\n");
					break;
				}

				/* UART -> Net (Poll) */
				int c;
				/* Process up to 128 chars to allow yielding */
				int uart_limit = 128;
				while (uart_limit-- > 0 &&
				       (c = PASS_UART_GETCHAR()) != -1) {
					char ch = (char)c;
					send(client_fd, &ch, 1, 0);
				}

				/* No explicit sleep needed with blocking select @ 1000Hz */
			}
			printf("[Ser2Net] Disconnected\r\n");
			close(client_fd);
		} else {
			/* Accept failed (or timeout) - wait before retrying to prevent spin */
			vTaskDelay(pdMS_TO_TICKS(100));
		}
	}
}

/* --- Task Wrapper --- */
static void serial_server_task(void *pvParameters)
{
	/* Wait for LwIP to be ready (Telnetd uses 2000ms, using 3000ms to be safe) */
	vTaskDelay(pdMS_TO_TICKS(3000));

	/* Init Web Server (Safe to call now) */
	extern void dtu_web_init(void);
	printf("[DTU] Starting Web Server...\r\n");
	dtu_web_init();

	if (g_ser_config.mode == 0) {
		printf("[SerialServer] Starting TCP Mode on port %d\r\n",
		       g_ser_config.local_port);
		ser_tcp_loop();
	} else {
		printf("[DTU] Mode %d active (Web Only)\r\n",
		       g_ser_config.mode);
		while (1) {
			/* Poll UART for Web Terminal */
			char buf[128];
			int len = 0;
			int c;
			while ((c = PASS_UART_GETCHAR()) != -1 &&
			       len < (int)sizeof(buf) - 1) {
				buf[len++] = (char)c;
			}
#include "dtu_modbus.h"

			/* ... */

			if (len > 0) {
				buf[len] = 0;

				/* Check Modbus First */
#ifdef CONFIG_APP_DTU_MODBUS_ENABLE
				if (dtu_modbus_poll((uint8_t *)buf, len)) {
					/* Handled as Modbus, do not broadcast to terminal? 
					 * Or maybe broadcast it anyway so user sees traffic?
					 * Let's broadcast it for debug/viz */
					ws_broadcast(buf, len);
					continue;
				}
#endif

#ifdef CONFIG_APP_DTU_GPS_ENABLE
				/* Parse GPS if Enabled */
				if (nvram_get_int("gps_enable", 0)) {
					dtu_gps_parse(buf, len);
				}
#endif
				/* Broadcast to Web Terminal */
				ws_broadcast(buf, len);
			}
			vTaskDelay(pdMS_TO_TICKS(10));
		}
	}
}

/* --- Init --- */
void dtu_init(void)
{
	serial_server_load_config();
	PASS_UART_INIT(g_ser_config.baud_rate);

#if defined(CONFIG_APP_DTU_GPS_ENABLE)
	/* Init GPS UART */
	int gps_baud = nvram_get_int("gps_baud", 9600);
#ifdef CONFIG_APP_DTU_GPS_BAUD
	if (gps_baud == 0)
		gps_baud = CONFIG_APP_DTU_GPS_BAUD;
#endif
	GPS_UART_INIT(gps_baud);
	dtu_gps_init();
#endif

	/* Create Main Task */
	xTaskCreate(serial_server_task, "serial_srv", 1024, NULL, 2, NULL);

	/* Initialize ADC for Temp/Vref */
	dtu_adc_init();
}
