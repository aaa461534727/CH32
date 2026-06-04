/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * Memory Statistics Shell Command
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include <stdio.h>
#include <string.h>
#include "shell.h"

#ifdef CONFIG_LWIP_CORE
#include "lwip/opt.h"
#include "lwip/stats.h"

int cmd_mem(int argc, char **argv)
{
#if LWIP_STATS
	stats_display();
#else
	printf("LwIP statistics disabled. Enable LWIP_STATS in lwipopts.h\r\n");
#endif
	return 0;
}
#endif
