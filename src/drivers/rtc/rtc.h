/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __RTC_DRV_H
#define __RTC_DRV_H

#include <stdint.h>

void rtc_init(void);
void rtc_set_time(uint32_t timestamp);
uint32_t rtc_get_time(void);

#endif /* __RTC_DRV_H */
