/* SPDX-License-Identifier: GPL-2.0 */
#include "rtc.h"
#include "ch32v30x.h"
#include "ch32v30x_pwr.h"
#include "ch32v30x_bkp.h"
#include "ch32v30x_rtc.h"
#include <stdio.h>

/* Helper to parse __DATE__ and __TIME__ */
static int simple_atoi(const char *s, int len)
{
	int val = 0;

	for (int i = 0; i < len; i++) {
		if (s[i] >= '0' && s[i] <= '9')
			val = val * 10 + (s[i] - '0');
	}
	return val;
}

static uint32_t custom_mktime(int year, int month, int day,
			      int hour, int min, int sec)
{
	const uint8_t days_in_month[] = {31, 28, 31, 30, 31, 30,
					 31, 31, 30, 31, 30, 31};
	uint32_t days = 0;

	for (int y = 1970; y < year; y++) {
		days += 365;
		if ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))
			days++;
	}

	for (int m = 0; m < month; m++) {
		days += days_in_month[m];
		if (m == 1) {
			if ((year % 4 == 0 && year % 100 != 0) ||
			    (year % 400 == 0))
				days++;
		}
	}

	days += day - 1;
	return days * 86400 + hour * 3600 + min * 60 + sec;
}

static uint32_t get_build_time(void)
{
	const char *date = __DATE__;
	const char *time = __TIME__;

	int hour = simple_atoi(time, 2);
	int min = simple_atoi(time + 3, 2);
	int sec = simple_atoi(time + 6, 2);

	char mon_str[4] = {date[0], date[1], date[2], 0};
	int day = (date[4] == ' ') ? simple_atoi(date + 5, 1) :
				     simple_atoi(date + 4, 2);
	int year = simple_atoi(date + 7, 4);

	const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
	int month = 0;

	for (int i = 0; i < 12; i++) {
		if (mon_str[0] == months[i * 3] &&
		    mon_str[1] == months[i * 3 + 1] &&
		    mon_str[2] == months[i * 3 + 2]) {
			month = i;
			break;
		}
	}

	return custom_mktime(year, month, day, hour, min, sec);
}

void rtc_init(void)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
	PWR_BackupAccessCmd(ENABLE);

	/* Check if RTC is already initialized (magic: 0xA5A6) */
	if (BKP_ReadBackupRegister(BKP_DR1) != 0xA5A6) {
		printf("[RTC] Not configured. Initializing...\r\n");

		BKP_DeInit();

		/* Enable LSI */
		RCC_LSICmd(ENABLE);
		while (RCC_GetFlagStatus(RCC_FLAG_LSIRDY) == RESET)
			;

		RCC_RTCCLKConfig(RCC_RTCCLKSource_LSI);
		RCC_RTCCLKCmd(ENABLE);

		RTC_WaitForSynchro();
		RTC_WaitForLastTask();

		/* Set Prescaler: 40kHz -> 1Hz */
		RTC_SetPrescaler(40000 - 1);
		RTC_WaitForLastTask();

		/* Set default time to build time */
		uint32_t build_ts = get_build_time();
		printf("[RTC] Setting default time: %lu\r\n", build_ts);
		RTC_SetCounter(build_ts);
		RTC_WaitForLastTask();

		BKP_WriteBackupRegister(BKP_DR1, 0xA5A6);
	} else {
		printf("[RTC] Already initialized\r\n");

		/* Ensure LSI is ON after reset */
		RCC_LSICmd(ENABLE);

		volatile uint32_t timeout = 0;
		while (RCC_GetFlagStatus(RCC_FLAG_LSIRDY) == RESET) {
			timeout++;
			if (timeout > 100000) {
				printf("[RTC] Error: LSI timeout!\r\n");
				break;
			}
		}

		RCC_RTCCLKCmd(ENABLE);
		RTC_WaitForSynchro();
		RTC_WaitForLastTask();
	}

	RCC_ClearFlag();
}

void rtc_set_time(uint32_t timestamp)
{
	PWR_BackupAccessCmd(ENABLE);
	RTC_WaitForLastTask();
	RTC_SetCounter(timestamp);
	RTC_WaitForLastTask();
}

uint32_t rtc_get_time(void)
{
	return RTC_GetCounter();
}
