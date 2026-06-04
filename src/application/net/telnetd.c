/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Telnet Server for OrayOS-Tiny
 * Simple telnet daemon providing shell access over network
 */

#include "telnetd.h"
#include "shell.h"
#include "console.h"

#ifdef CONFIG_LWIP_TELNETD

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "lwip/api.h"
#include "lwip/opt.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Telnet protocol constants */
#define TELNET_IAC 255 /* Interpret As Command */
#define TELNET_DONT 254
#define TELNET_DO 253
#define TELNET_WONT 252
#define TELNET_WILL 251
#define TELNET_SB 250 /* Subnegotiation Begin */
#define TELNET_GA 249 /* Go Ahead */
#define TELNET_EL 248 /* Erase Line */
#define TELNET_EC 247 /* Erase Character */
#define TELNET_AYT 246 /* Are You There */
#define TELNET_AO 245 /* Abort Output */
#define TELNET_IP 244 /* Interrupt Process */
#define TELNET_BRK 243 /* Break */
#define TELNET_SE 240 /* Subnegotiation End */

/* Telnet options */
#define TELOPT_ECHO 1
#define TELOPT_SGA 3 /* Suppress Go Ahead */
#define TELOPT_LINEMODE 34

/* Current client socket (for output redirection) */
int g_telnet_socket = -1;
static SemaphoreHandle_t g_telnet_mutex = NULL;

/* Output buffer for telnet */
static char g_out_buffer[TELNETD_OUT_BUF_SIZE];
static int g_out_pos = 0;

/* Global telnet output function for printf redirection */
int g_telnet_active_socket = -1;

void telnet_close_client(void)
{
	if (g_telnet_socket >= 0) {
		printf("[Telnetd] Forcing close of socket %d\r\n",
		       g_telnet_socket);
		close(g_telnet_socket);
		g_telnet_socket = -1;
	}
}

/* Send data to telnet client */
static void telnet_send(int sock, const void *data, size_t len)
{
	if (sock >= 0 && len > 0) {
		send(sock, data, len, 0);
	}
}

/* Send string to telnet client (currently unused but kept for future use) */
static void __attribute__((unused)) telnet_puts(int sock, const char *str)
{
	telnet_send(sock, str, strlen(str));
}

/* Telnet console write backend */
static void telnet_console_write(const char *str, int len)
{
	if (g_telnet_socket >= 0) {
		/* Send directly, assuming console_write handles buffering if needed, 
       but here we just send. Note: str is not null terminated maybe? 
       len is provided. */
		/* Convert \n to \r\n? console logic passed buffers. 
       Usually console buffers are raw. 
       Let's iterate. */
		for (int i = 0; i < len; i++) {
			if (str[i] == '\n') {
				char cr = '\r';
				send(g_telnet_socket, &cr, 1, 0);
			}
			send(g_telnet_socket, &str[i], 1, 0);
		}
	}
}

/* Telnet putchar for printf redirection - DEPRECATED by console_write */
static void telnet_putchar(char c)
{
	if (g_telnet_socket >= 0) {
		if (c == '\n') {
			char crlf[2] = { '\r', '\n' };
			send(g_telnet_socket, crlf, 2, 0);
		} else {
			send(g_telnet_socket, &c, 1, 0);
		}
	}
}

/* Flush output buffer */
static void telnet_flush(int sock)
{
	if (g_out_pos > 0 && sock >= 0) {
		telnet_send(sock, g_out_buffer, g_out_pos);
		g_out_pos = 0;
	}
}

/* Buffer a character for output */
static void telnet_buf_char(char c)
{
	if (g_out_pos < TELNETD_OUT_BUF_SIZE - 2) {
		if (c == '\n') {
			g_out_buffer[g_out_pos++] = '\r';
		}
		g_out_buffer[g_out_pos++] = c;
	}
}

/* Printf to telnet client */
static int telnet_printf(int sock, const char *fmt, ...)
{
	char buf[256];
	va_list args;
	int len;

	va_start(args, fmt);
	len = vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	/* Convert \n to \r\n */
	for (int i = 0; i < len && buf[i]; i++) {
		if (buf[i] == '\n') {
			telnet_buf_char('\r');
		}
		telnet_buf_char(buf[i]);
	}
	telnet_flush(sock);

	return len;
}

/* Send telnet option negotiation */
static void telnet_send_opt(int sock, uint8_t cmd, uint8_t opt)
{
	uint8_t buf[3] = { TELNET_IAC, cmd, opt };
	telnet_send(sock, buf, 3);
}

/* Handle telnet option negotiation */
static int telnet_handle_iac(int sock, uint8_t *buf, int len)
{
	int i = 0;

	while (i < len - 1) {
		if (buf[i] == TELNET_IAC) {
			if (i + 1 >= len)
				break;

			uint8_t cmd = buf[i + 1];

			if (cmd == TELNET_IAC) {
				/* Escaped IAC (255 255 -> 255) */
				i += 2;
				continue;
			}

			if (cmd == TELNET_WILL || cmd == TELNET_WONT ||
			    cmd == TELNET_DO || cmd == TELNET_DONT) {
				if (i + 2 >= len)
					break;

				uint8_t opt = buf[i + 2];

				/* Respond to option requests */
				if (cmd == TELNET_WILL) {
					/* Client offers option - we don't want anything */
					telnet_send_opt(sock, TELNET_DONT, opt);
				} else if (cmd == TELNET_DO) {
					/* Client requests we enable option */
					if (opt == TELOPT_ECHO ||
					    opt == TELOPT_SGA) {
						telnet_send_opt(
							sock, TELNET_WILL, opt);
					} else {
						telnet_send_opt(
							sock, TELNET_WONT, opt);
					}
				}
				i += 3;
				continue;
			}

			if (cmd == TELNET_SB) {
				/* Skip subnegotiation */
				int j = i + 2;
				while (j < len - 1) {
					if (buf[j] == TELNET_IAC &&
					    buf[j + 1] == TELNET_SE) {
						i = j + 2;
						break;
					}
					j++;
				}
				continue;
			}

			i += 2;
		} else {
			i++;
		}
	}

	return 0;
}

/* Strip telnet commands from input buffer */
static int telnet_strip_iac(uint8_t *buf, int len)
{
	int r = 0, w = 0;

	while (r < len) {
		if (buf[r] == TELNET_IAC) {
			if (r + 1 >= len)
				break;

			uint8_t cmd = buf[r + 1];

			if (cmd == TELNET_IAC) {
				/* Escaped IAC */
				buf[w++] = TELNET_IAC;
				r += 2;
			} else if (cmd == TELNET_WILL || cmd == TELNET_WONT ||
				   cmd == TELNET_DO || cmd == TELNET_DONT) {
				r += 3; /* Skip 3-byte command */
			} else if (cmd == TELNET_SB) {
				/* Skip subnegotiation until SE */
				r += 2;
				while (r < len - 1) {
					if (buf[r] == TELNET_IAC &&
					    buf[r + 1] == TELNET_SE) {
						r += 2;
						break;
					}
					r++;
				}
			} else {
				r += 2; /* Skip 2-byte command */
			}
		} else {
			buf[w++] = buf[r++];
		}
	}

	return w;
}

/* Handle a single telnet client */
static void telnet_client_handler(int sock)
{
	uint8_t rx_buf[64];
	int n;

	/* Set global socket for console output redirection */
	/* Note: This simplistic approach only supports one active Telnet client for output */
	g_telnet_socket = sock;

	printf("[Telnetd] Client connected\r\n");

	/* Send initial telnet options */
	telnet_send_opt(sock, TELNET_WILL, TELOPT_ECHO);
	telnet_send_opt(sock, TELNET_WILL, TELOPT_SGA);
	telnet_send_opt(sock, TELNET_DONT, TELOPT_LINEMODE);

	/* Send welcome banner */
	telnet_printf(sock, "\r\n");
	telnet_printf(sock, "========================================\r\n");
	telnet_printf(sock, "  OrayOS-Tiny Telnet Server\r\n");
	telnet_printf(sock, "  Type 'help' for commands, 'exit' to quit\r\n");
	telnet_printf(sock, "========================================\r\n");

	/* Force a prompt by simulating an empty enter (CR) */
	console_handle_char('\r');

	/* Set socket timeout */
	struct timeval tv;
	tv.tv_sec = 300; /* 5 minute idle timeout */
	tv.tv_usec = 0;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

	uint8_t last_c = 0;

	while (1) {
		n = recv(sock, rx_buf, sizeof(rx_buf), 0);
		if (n <= 0) {
			/* Connection closed or error */
			break;
		}

		/* Handle telnet protocol */
		telnet_handle_iac(sock, rx_buf, n);
		n = telnet_strip_iac(rx_buf, n);

		/* Process input characters */
		for (int i = 0; i < n; i++) {
			uint8_t c = rx_buf[i];

			/* Handle CR/LF mapping */
			if (c == '\r' || c == '\n') {
				/* Ignore \n if it immediately follows \r */
				if (c == '\n' && last_c == '\r') {
					last_c = c;
					continue;
				}
				/* Convert CR to \n or just send \r?
                   Shell expects \r or \n. Let's send \r */
				console_handle_char('\r');
			} else {
				/* Forward char to console driver */
				console_handle_char(c);
			}
			last_c = c;
		}
	}

	/* Clear global socket */
	if (g_telnet_socket == sock) {
		g_telnet_socket = -1;
	}
	g_telnet_active_socket = -1;
	printf("[Telnetd] Client disconnected\r\n");
	close(sock);
}

/* Main telnet server task */
void telnetd_task(void *pvParameters)
{
	int server_sock, client_sock;
	struct sockaddr_in server_addr, client_addr;
	socklen_t addr_len;

	(void)pvParameters;

	/* Wait for network to be ready */
	vTaskDelay(pdMS_TO_TICKS(2000));

	/* Create server socket */
	server_sock = socket(AF_INET, SOCK_STREAM, 0);
	if (server_sock < 0) {
		printf("[Telnetd] Failed to create socket\r\n");
		vTaskDelete(NULL);
		return;
	}

	/* Allow address reuse */
	int opt = 1;
	setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

	/* Bind to telnet port */
	memset(&server_addr, 0, sizeof(server_addr));
	server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = INADDR_ANY;
	server_addr.sin_port = htons(TELNETD_PORT);

	if (bind(server_sock, (struct sockaddr *)&server_addr,
		 sizeof(server_addr)) < 0) {
		printf("[Telnetd] Failed to bind port %d\r\n", TELNETD_PORT);
		close(server_sock);
		vTaskDelete(NULL);
		return;
	}

	/* Start listening */
	if (listen(server_sock, TELNETD_MAX_CLIENTS) < 0) {
		printf("[Telnetd] Failed to listen\r\n");
		close(server_sock);
		vTaskDelete(NULL);
		return;
	}

	printf("[Telnetd] Listening on port %d\r\n", TELNETD_PORT);

	while (1) {
		addr_len = sizeof(client_addr);
		client_sock = accept(server_sock,
				     (struct sockaddr *)&client_addr,
				     &addr_len);
		if (client_sock < 0) {
			printf("[Telnetd] Accept failed\r\n");
			vTaskDelay(pdMS_TO_TICKS(1000));
			continue;
		}

		printf("[Telnetd] Connection from %s:%d\r\n",
		       inet_ntoa(client_addr.sin_addr),
		       ntohs(client_addr.sin_port));

		/* Handle client (blocking - single client at a time) */
		telnet_client_handler(client_sock);
	}
}

/* Initialize telnetd */
void telnetd_init(void)
{
	g_telnet_mutex = xSemaphoreCreateMutex();
	console_register_backend(telnet_console_write);
	printf("[Telnetd] Initialized\r\n");
}

/* Get output function for printf redirection */
telnetd_putchar_fn telnetd_get_output(void)
{
	return telnet_putchar;
}

#endif /* CONFIG_LWIP_TELNETD */
