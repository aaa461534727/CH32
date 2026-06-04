/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Telnet Server for OrayOS-Tiny
 * Simple telnet daemon providing shell access over network
 */
#ifndef __TELNETD_H
#define __TELNETD_H

#include <stdint.h>

/* Telnet port (default 23) */
#ifndef TELNETD_PORT
#define TELNETD_PORT 23
#endif

/* Maximum concurrent connections */
#ifndef TELNETD_MAX_CLIENTS
#define TELNETD_MAX_CLIENTS 2
#endif

/* Command buffer size */
#ifndef TELNETD_CMD_BUF_SIZE
#define TELNETD_CMD_BUF_SIZE 128
#endif

/* Output buffer size */
#ifndef TELNETD_OUT_BUF_SIZE
#define TELNETD_OUT_BUF_SIZE 1024
#endif

/* Telnetd API */
void telnetd_init(void);
void telnetd_task(void *pvParameters);
void telnet_close_client(void);

/* Get telnetd output function (for printf redirection) */
typedef void (*telnetd_putchar_fn)(char c);
telnetd_putchar_fn telnetd_get_output(void);

#endif /* __TELNETD_H */
