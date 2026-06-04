/* SPDX-License-Identifier: Apache-2.0 */
/*
 * ser2net - Serial to Network Proxy
 * 
 * Copyright (c) 2024 OrayOS
 */

#ifndef __SER2NET_H__
#define __SER2NET_H__

#include <stdint.h>

#ifdef CONFIG_APP_SER2NET

/* Initialize ser2net application */
void ser2net_init(void);

/* Main task for ser2net */
void ser2net_task(void *pvParameters);

#endif /* CONFIG_APP_SER2NET */

#endif /* __SER2NET_H__ */
