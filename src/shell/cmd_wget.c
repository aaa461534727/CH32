#include "shell.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "lwip/apps/http_client.h"
#include "lwip/ip_addr.h"
#include "lwip/err.h"
#include "lwip/altcp.h"
#include "lwip/dns.h"
#include "lwip/netdb.h"
#include "lwip/sys.h"
#include "lwip/tcpip.h"

#ifdef CONFIG_SHELL_CMD_WGET_SSL
#include "lwip/altcp_tls.h"
#endif

// Global state for sync
static volatile int g_wget_done = 0;
static volatile int g_wget_error = 0;
static size_t g_wget_bytes = 0;

#ifdef CONFIG_SHELL_CMD_WGET_SSL
static struct altcp_tls_config *g_tls_config = NULL;
static altcp_allocator_t g_tls_allocator;
#endif

struct wget_tcpip_call_ctx {
	sys_sem_t done;
	err_t err;
	const char *server_name;
	u16_t port;
	const char *uri_path;
	httpc_connection_t *settings;
	altcp_recv_fn recv_fn;
};

#ifdef CONFIG_SHELL_CMD_WGET_SSL
static void wget_tcpip_create_tls_config(void *arg)
{
	struct wget_tcpip_call_ctx *ctx = (struct wget_tcpip_call_ctx *)arg;

	if (!g_tls_config) {
		g_tls_config = altcp_tls_create_config_client(NULL, 0);
		if (!g_tls_config) {
			ctx->err = ERR_MEM;
			sys_sem_signal(&ctx->done);
			return;
		}
	}

	g_tls_allocator.alloc = altcp_tls_alloc;
	g_tls_allocator.arg = g_tls_config;
	ctx->settings->altcp_allocator = &g_tls_allocator;
	ctx->err = ERR_OK;
	sys_sem_signal(&ctx->done);
}
#endif

static void wget_tcpip_start_httpc(void *arg)
{
	struct wget_tcpip_call_ctx *ctx = (struct wget_tcpip_call_ctx *)arg;

	ctx->err = httpc_get_file_dns(ctx->server_name, ctx->port, ctx->uri_path,
				      ctx->settings, ctx->recv_fn, NULL, NULL);
	sys_sem_signal(&ctx->done);
}

static void wget_result_fn(void *arg, httpc_result_t httpc_result,
			   u32_t rx_content_len, u32_t srv_res, err_t err)
{
	if (httpc_result == HTTPC_RESULT_OK) {
		printf("\nDownload completed. %u bytes received.\n",
		       (unsigned int)g_wget_bytes);
		g_wget_error = 0;
	} else {
		printf("\nDownload failed. Result: %d, Status: %d, Err: %d\n",
		       httpc_result, srv_res, err);
		g_wget_error = 1;
	}
	g_wget_done = 1;
}

static err_t wget_headers_done_fn(httpc_state_t *connection, void *arg,
				  struct pbuf *hdr, u16_t hdr_len,
				  u32_t content_len)
{
	printf("HTTP Headers Received. Content-Length: %u\n",
	       (unsigned int)content_len);
	return ERR_OK;
}

static void hex_dump(const uint8_t *data, size_t len, size_t base_offset)
{
	size_t i;
	for (i = 0; i < len; i += 16) {
		size_t j;
		// Offset
		printf("%08X  ", (unsigned int)(base_offset + i));

		// Hex
		for (j = 0; j < 16; j++) {
			if (i + j < len) {
				printf("%02X ", data[i + j]);
			} else {
				printf("   ");
			}
			if (j == 7)
				printf(" "); // Extra space after 8th byte
		}

		// ASCII
		printf(" |");
		for (j = 0; j < 16; j++) {
			if (i + j < len) {
				uint8_t c = data[i + j];
				if (c >= 32 && c <= 126) {
					printf("%c", c);
				} else {
					printf(".");
				}
			} else {
				// printf(" ");
			}
		}
		printf("|\n");
	}
}

static err_t wget_recv_fn(void *arg, struct altcp_pcb *pcb, struct pbuf *p,
			  err_t err)
{
	if (p != NULL) {
		size_t current_offset = g_wget_bytes;
		g_wget_bytes += p->tot_len;

		// Print hex dump of received data
		struct pbuf *q;
		for (q = p; q != NULL; q = q->next) {
			hex_dump((const uint8_t *)q->payload, q->len,
				 current_offset);
			current_offset += q->len;
		}

		altcp_recved(pcb, p->tot_len);
		pbuf_free(p);
	}
	return ERR_OK;
}

int cmd_wget(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: wget <url>\n");
		return -1;
	}

	const char *url = argv[1];
	u16_t port = 80;
	const char *uri_path;
	char server_name[128];
	int is_https = 0;

	// Parse URL
	if (strncmp(url, "http://", 7) == 0) {
		url += 7;
		port = 80;
	} else if (strncmp(url, "https://", 8) == 0) {
		url += 8;
		port = 443;
		is_https = 1;
	} else {
		printf("Error: Only http:// and https:// supported\n");
		return -1;
	}

#ifndef CONFIG_SHELL_CMD_WGET_SSL
	if (is_https) {
		printf("Error: HTTPS support not enabled (SHELL_CMD_WGET_SSL)\n");
		return -1;
	}
#endif

	// Split host and path
	const char *slash = strchr(url, '/');
	if (slash) {
		size_t host_len = slash - url;
		if (host_len >= sizeof(server_name))
			host_len = sizeof(server_name) - 1;
		memcpy(server_name, url, host_len);
		server_name[host_len] = '\0';
		uri_path = slash;
	} else {
		strncpy(server_name, url, sizeof(server_name) - 1);
		server_name[sizeof(server_name) - 1] = '\0';
		uri_path = "/";
	}

	// Check for port in hostname
	char *colon = strchr(server_name, ':');
	if (colon) {
		*colon = '\0';
		port = atoi(colon + 1);
	}

	printf("Downloading %s://%s:%d%s\n", is_https ? "https" : "http",
	       server_name, port, uri_path);

	httpc_connection_t settings;
	memset(&settings, 0, sizeof(settings));
	settings.result_fn = wget_result_fn;
	settings.headers_done_fn = wget_headers_done_fn;
	settings.use_proxy = 0;

#ifdef CONFIG_SHELL_CMD_WGET_SSL
	if (is_https) {
		struct wget_tcpip_call_ctx tls_ctx;
		if (sys_sem_new(&tls_ctx.done, 0) != ERR_OK) {
			printf("Error: sys_sem_new failed\n");
			return -1;
		}

		tls_ctx.err = ERR_OK;
		tls_ctx.settings = &settings;
		if (tcpip_callback(wget_tcpip_create_tls_config, &tls_ctx) !=
		    ERR_OK) {
			sys_sem_free(&tls_ctx.done);
			printf("Error: tcpip_callback(create_tls) failed\n");
			return -1;
		}
		sys_arch_sem_wait(&tls_ctx.done, 0);
		sys_sem_free(&tls_ctx.done);
		if (tls_ctx.err != ERR_OK) {
			printf("Error: altcp_tls_create_config_client failed\n");
			return -1;
		}
	}
#endif

	g_wget_done = 0;
	g_wget_error = 0;
	g_wget_bytes = 0;

	struct wget_tcpip_call_ctx start_ctx;
	if (sys_sem_new(&start_ctx.done, 0) != ERR_OK) {
		printf("Error: sys_sem_new failed\n");
		return -1;
	}
	start_ctx.server_name = server_name;
	start_ctx.port = port;
	start_ctx.uri_path = uri_path;
	start_ctx.settings = &settings;
	start_ctx.recv_fn = wget_recv_fn;
	start_ctx.err = ERR_OK;

	if (tcpip_callback(wget_tcpip_start_httpc, &start_ctx) != ERR_OK) {
		sys_sem_free(&start_ctx.done);
		printf("Error: tcpip_callback(start_httpc) failed\n");
		return -1;
	}

	sys_arch_sem_wait(&start_ctx.done, 0);
	sys_sem_free(&start_ctx.done);
	err_t err = start_ctx.err;
	if (err != ERR_OK) {
		printf("Failed to start request: %d\n", err);
		return -1;
	}

	// Wait for completion (busy wait is bad but shell is simple)
	// In a real RTOS we should yield.
	while (!g_wget_done) {
		// vTaskDelay(10); // Freertos specific
		extern void vTaskDelay(const uint32_t xTicksToDelay);
		vTaskDelay(100);
	}

	return g_wget_error ? -1 : 0;
}
