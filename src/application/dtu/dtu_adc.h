#ifndef __DTU_ADC_H__
#define __DTU_ADC_H__

#include <stdint.h>

#ifdef CONFIG_APP_DTU_ADC_ENABLE
void dtu_adc_init(void);
float dtu_adc_get_temp(void);
float dtu_adc_get_vref(void);
#else
static inline void dtu_adc_init(void)
{
}
static inline float dtu_adc_get_temp(void)
{
	return 0.0f;
}
static inline float dtu_adc_get_vref(void)
{
	return 0.0f;
}
#endif

#endif
