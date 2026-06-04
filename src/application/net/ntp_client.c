/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * NTP Client Implementation
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "rtc.h"
#include "nvram_api.h"
#include "lwip/apps/sntp.h"

#ifdef CONFIG_LWIP_SNTP

/* Last sync timestamp */
static uint32_t g_ntp_last_sync = 0;
static uint8_t g_ntp_synced = 0;
static char g_ntp_server1[64];
static char g_ntp_server2[64];

/**
 * sntp_set_system_time_impl - Called by SNTP when time is received
 * @sec: Unix timestamp in seconds
 */
/**
 * sntp_set_system_time_impl - Called by SNTP when time is received
 * @sec: Unix timestamp in seconds
 */
void sntp_set_system_time_impl(uint32_t sec)
{
	/* Apply Timezone Offset from NVRAM (default 8 for Asia/Shanghai) */
	int32_t tz_hour = nvram_get_int("ntp_tz", 8);
	int32_t offset = tz_hour * 3600;

	sec += offset;

	/* Convert Unix timestamp to RTC time and set */
#ifdef CONFIG_DRIVER_RTC
	rtc_set_time(sec);
#endif
	g_ntp_last_sync = sec;
	g_ntp_synced = 1;
	printf("[NTP] Time synchronized: %lu (TZ: %d, Offset: %ld)\r\n",
	       (unsigned long)sec, tz_hour, (long)offset);
}

/**
 * ntp_client_init - Initialize NTP client
 */
void ntp_client_init(void)
{
	/* Load NTP servers from NVRAM */
	nvram_get_string("ntp_server", g_ntp_server1, sizeof(g_ntp_server1),
			 CONFIG_SNTP_SERVER_DEFAULT);
	nvram_get_string("ntp_server2", g_ntp_server2, sizeof(g_ntp_server2),
			 CONFIG_SNTP_SERVER2_DEFAULT);

	/* Set NTP servers */
	sntp_setservername(0, g_ntp_server1);
	if (strlen(g_ntp_server2) > 0) {
		sntp_setservername(1, g_ntp_server2);
	}

	/* Initialize SNTP client */
	sntp_setoperatingmode(SNTP_OPMODE_POLL);
	sntp_init();

	printf("[NTP] Client started. Server1: %s, Server2: %s\r\n",
	       g_ntp_server1, g_ntp_server2);
}

/**
 * ntp_get_server - Get current NTP server
 * @buf: Buffer to store server name
 * @len: Buffer length
 */
void ntp_get_server(char *buf, size_t len)
{
	nvram_get_string("ntp_server", buf, len, CONFIG_SNTP_SERVER_DEFAULT);
}

/**
 * ntp_set_server - Set NTP server and restart sync
 * @server: NTP server hostname or IP
 */
void ntp_set_server(const char *server)
{
	/* Deprecated single setter, use direct NVRAM set + restart in caller preferably, 
       but keeping for compatibility if needed. */
	nvram_set_string("ntp_server", server);
	strncpy(g_ntp_server1, server, sizeof(g_ntp_server1) - 1);
	sntp_stop();
	sntp_setservername(0, g_ntp_server1);
	sntp_init();
	printf("[NTP] Server changed to: %s\r\n", g_ntp_server1);
}

/**
 * ntp_sync_now - Force immediate sync
 */
void ntp_sync_now(void)
{
	sntp_stop();
	sntp_init();
	printf("[NTP] Sync requested\r\n");
}

/**
 * ntp_is_synced - Check if time has been synced
 */
int ntp_is_synced(void)
{
	return g_ntp_synced;
}

/**
 * ntp_get_last_sync - Get last sync timestamp
 */
uint32_t ntp_get_last_sync(void)
{
	return g_ntp_last_sync;
}

#endif /* CONFIG_LWIP_SNTP */
