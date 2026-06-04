/* SPDX-License-Identifier: Apache-2.0 */
/*
 * ser2net - Serial to Network Proxy
 * 
 * Copyright (c) 2024 OrayOS
 */

#include "ser2net.h"
#include "uart_driver.h"
#include "FreeRTOS.h"
#include "task.h"
#include "lwip/sockets.h"
#include <stdio.h>
#include <string.h>

#ifdef CONFIG_APP_SER2NET

#define SER2NET_STACK_SIZE 1024
#define SER2NET_PRIORITY 2

void ser2net_task(void *pvParameters)
{
	int server_sock, client_sock;
	struct sockaddr_in server_addr, client_addr;
	socklen_t addr_len;
	int ret;
	fd_set readfds;
	struct timeval tv;
	char rx_buffer[128];
	int c;

	(void)pvParameters;

	printf("[Ser2Net] Starting server on port %d\r\n",
	       CONFIG_APP_SER2NET_PORT);

	server_sock = socket(AF_INET, SOCK_STREAM, 0);
	if (server_sock < 0) {
		printf("[Ser2Net] Failed to create socket\r\n");
		vTaskDelete(NULL);
		return;
	}

	int opt = 1;
	setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

	memset(&server_addr, 0, sizeof(server_addr));
	server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = INADDR_ANY;
	server_addr.sin_port = htons(CONFIG_APP_SER2NET_PORT);

	if (bind(server_sock, (struct sockaddr *)&server_addr,
		 sizeof(server_addr)) < 0) {
		printf("[Ser2Net] Failed to bind port %d\r\n",
		       CONFIG_APP_SER2NET_PORT);
		close(server_sock);
		vTaskDelete(NULL);
		return;
	}

	if (listen(server_sock, 1) < 0) {
		printf("[Ser2Net] Failed to listen\r\n");
		close(server_sock);
		vTaskDelete(NULL);
		return;
	}

	while (1) {
		addr_len = sizeof(client_addr);
		client_sock = accept(server_sock,
				     (struct sockaddr *)&client_addr,
				     &addr_len);
		if (client_sock < 0) {
			printf("[Ser2Net] Accept failed\r\n");
			vTaskDelay(pdMS_TO_TICKS(1000));
			continue;
		}

		printf("[Ser2Net] Client connected\r\n");

		/* Set non-blocking for socket to allow polling UART */
		int flags = fcntl(client_sock, F_GETFL, 0);
		fcntl(client_sock, F_SETFL, flags | O_NONBLOCK);

		while (1) {
			FD_ZERO(&readfds);
			FD_SET(client_sock, &readfds);

			tv.tv_sec = 0;
			tv.tv_usec = 10000; /* 10ms timeout */

			ret = select(client_sock + 1, &readfds, NULL, NULL,
				     &tv);

			if (ret > 0) {
				if (FD_ISSET(client_sock, &readfds)) {
					ret = recv(client_sock, rx_buffer,
						   sizeof(rx_buffer), 0);
					if (ret > 0) {
						/* Send to UART */
						for (int i = 0; i < ret; i++) {
							uart2_putchar(
								rx_buffer[i]);
						}
					} else if (ret == 0) {
						/* Closed */
						break;
					} else {
						/* Error (or EWOULDBLOCK) */
						if (errno != EWOULDBLOCK &&
						    errno != EAGAIN) {
							break;
						}
					}
				}
			}

			/* Poll UART for data */
			while ((c = uart2_getchar()) != -1) {
				char ch = (char)c;
				send(client_sock, &ch, 1, 0);
			}

			/* Give some time back if no data flow to avoid starving other tasks */
			/* But we rely on select timeout for that mostly. */
			/* If we just processed data, we might want to loop again quickly, but taskYIELD is good practice. */
			// taskYIELD();
		}

		printf("[Ser2Net] Client disconnected\r\n");
		close(client_sock);
	}
}

void ser2net_init(void)
{
	/* Initialize UART2 for ser2net */
	uart2_init(115200);
	xTaskCreate(ser2net_task, "ser2net", SER2NET_STACK_SIZE, NULL,
		    SER2NET_PRIORITY, NULL);
}

#endif /* CONFIG_APP_SER2NET */
