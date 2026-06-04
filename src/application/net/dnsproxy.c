#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/inet.h"
#include "lwip/sockets.h"

#ifdef CONFIG_APP_DNSPROXY

#define DNSPROXY_TASK_NAME "dnsproxy"
#define DNSPROXY_STACK_WORDS (2048 / 4)
#define DNSPROXY_TASK_PRIO 2

static TaskHandle_t g_dnsproxy_task;

static int dnsproxy_create_listen_socket(void)
{
	int sock;
	int opt = 1;
	struct sockaddr_in addr;

	sock = socket(AF_INET, SOCK_DGRAM, 0);
	if (sock < 0) {
		printf("[DNSPROXY] socket(listen) failed\r\n");
		return -1;
	}

	setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = INADDR_ANY;
	addr.sin_port = htons(53);

	if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		printf("[DNSPROXY] bind :53 failed\r\n");
		close(sock);
		return -1;
	}

	return sock;
}

static int dnsproxy_create_upstream_socket(void)
{
	int sock;
	struct timeval tv;

	sock = socket(AF_INET, SOCK_DGRAM, 0);
	if (sock < 0) {
		printf("[DNSPROXY] socket(upstream) failed\r\n");
		return -1;
	}

	tv.tv_sec = CONFIG_APP_DNSPROXY_TIMEOUT_MS / 1000;
	tv.tv_usec = (CONFIG_APP_DNSPROXY_TIMEOUT_MS % 1000) * 1000;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

	return sock;
}

static void dnsproxy_task(void *arg)
{
	int listen_sock = -1;
	int upstream_sock = -1;
	char buf[CONFIG_APP_DNSPROXY_PACKET_SIZE];
	struct sockaddr_in upstream_addr;
	struct sockaddr_in cli_addr;
	struct sockaddr_in from_addr;
	socklen_t cli_len;
	socklen_t from_len;
	int n;
	int m;

	(void)arg;

	memset(&upstream_addr, 0, sizeof(upstream_addr));
	upstream_addr.sin_family = AF_INET;
	upstream_addr.sin_port = htons(53);
	if (inet_aton(CONFIG_APP_DNSPROXY_UPSTREAM, &upstream_addr.sin_addr) == 0) {
		printf("[DNSPROXY] invalid upstream DNS: %s\r\n",
		       CONFIG_APP_DNSPROXY_UPSTREAM);
		vTaskDelete(NULL);
		return;
	}

	listen_sock = dnsproxy_create_listen_socket();
	if (listen_sock < 0) {
		vTaskDelete(NULL);
		return;
	}

	upstream_sock = dnsproxy_create_upstream_socket();
	if (upstream_sock < 0) {
		close(listen_sock);
		vTaskDelete(NULL);
		return;
	}

	printf("[DNSPROXY] started: listen=0.0.0.0:53 upstream=%s:53 timeout=%dms\r\n",
	       CONFIG_APP_DNSPROXY_UPSTREAM, CONFIG_APP_DNSPROXY_TIMEOUT_MS);

	while (1) {
		cli_len = sizeof(cli_addr);
		n = recvfrom(listen_sock, buf, sizeof(buf), 0,
			     (struct sockaddr *)&cli_addr, &cli_len);
		if (n <= 0) {
			continue;
		}

		m = sendto(upstream_sock, buf, (size_t)n, 0,
			   (struct sockaddr *)&upstream_addr,
			   sizeof(upstream_addr));
		if (m != n) {
			continue;
		}

		from_len = sizeof(from_addr);
		m = recvfrom(upstream_sock, buf, sizeof(buf), 0,
			     (struct sockaddr *)&from_addr, &from_len);
		if (m <= 0) {
			continue;
		}

		sendto(listen_sock, buf, (size_t)m, 0,
		       (struct sockaddr *)&cli_addr, cli_len);
	}
}

void dnsproxy_start_task(void)
{
	if (g_dnsproxy_task != NULL) {
		return;
	}

	if (xTaskCreate(dnsproxy_task, DNSPROXY_TASK_NAME, DNSPROXY_STACK_WORDS,
			NULL, DNSPROXY_TASK_PRIO, &g_dnsproxy_task) != pdPASS) {
		printf("[DNSPROXY] task create failed\r\n");
		g_dnsproxy_task = NULL;
	}
}

#endif /* CONFIG_APP_DNSPROXY */
