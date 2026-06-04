/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __WDT_DRV_H
#define __WDT_DRV_H

#include <stdint.h>

void wdt_init(uint16_t timeout_ms);
void wdt_feed(void);

#endif /* __WDT_DRV_H */
