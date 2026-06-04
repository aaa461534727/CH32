/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * NTP Shell Command
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include <stdio.h>
#include <string.h>
#include "shell.h"

#ifdef CONFIG_SHELL_CMD_NTP

/* External NTP functions */
extern void ntp_get_server(char *buf, size_t len);
extern void ntp_set_server(const char *server);
extern void ntp_sync_now(void);
extern int ntp_is_synced(void);
extern uint32_t ntp_get_last_sync(void);

int cmd_ntp(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: ntp <status|sync|server [addr]>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "status") == 0) {
		char server[64];
		ntp_get_server(server, sizeof(server));
		printf("NTP Server : %s\r\n", server);
		printf("Synced     : %s\r\n", ntp_is_synced() ? "Yes" : "No");
		if (ntp_is_synced()) {
			printf("Last Sync  : %lu\r\n",
			       (unsigned long)ntp_get_last_sync());
		}
	} else if (strcmp(argv[1], "sync") == 0) {
		ntp_sync_now();
		printf("NTP sync requested\r\n");
	} else if (strcmp(argv[1], "server") == 0) {
		if (argc >= 3) {
			ntp_set_server(argv[2]);
			printf("NTP server set to: %s\r\n", argv[2]);
		} else {
			char server[64];
			ntp_get_server(server, sizeof(server));
			printf("NTP server: %s\r\n", server);
		}
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}

	return 0;
}

#endif /* CONFIG_SHELL_CMD_NTP */
