/* SPDX-License-Identifier: GPL-2.0 */
#include "wdt.h"
#include "ch32v30x.h"
#include "ch32v30x_iwdg.h"
#include <stdio.h>

/*
 * IWDG Timeout Calculation:
 * LSI = 40kHz (approx)
 * Prescaler = 256 -> 40000 / 256 = 156.25 Hz (6.4ms period)
 * Reload Value (12-bit) max 4095.
 * Max Timeout = 4095 * 6.4ms = ~26.2 seconds.
 *
 * Default 5 seconds: 5000ms / 6.4ms = 781
 */

void wdt_init(uint16_t timeout_ms)
{
	IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
	IWDG_SetPrescaler(IWDG_Prescaler_256);

	/* Freq = 40kHz / 256 = 156.25Hz */
	/* Count = Time(ms) * 0.15625 */
	uint32_t reload = (uint32_t)((float)timeout_ms * 0.15625f);

	if (reload > 0xFFF)
		reload = 0xFFF;
	if (reload < 1)
		reload = 1;

	IWDG_SetReload((uint16_t)reload);
	IWDG_ReloadCounter();
	IWDG_Enable();

	printf("[WDT] Initialized (timeout = %d ms)\r\n", timeout_ms);
}

void wdt_feed(void)
{
	IWDG_ReloadCounter();
}
