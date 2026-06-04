#include "dtu_adc.h"
#include "ch32v30x.h"
#include "ch32v30x_rcc.h"
#include "ch32v30x_adc.h"
#include <stdio.h>

#if defined(CONFIG_APP_DTU_ADC_ENABLE)

/* Global Variable for Calibration */
static int16_t Calibration_Val = 0;

void dtu_adc_init(void)
{
	ADC_InitTypeDef ADC_InitStructure = { 0 };

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);
	RCC_ADCCLKConfig(RCC_PCLK2_Div8);

	ADC_DeInit(ADC1);
	ADC_InitStructure.ADC_Mode = ADC_Mode_Independent;
	ADC_InitStructure.ADC_ScanConvMode = DISABLE;
	ADC_InitStructure.ADC_ContinuousConvMode = DISABLE;
	ADC_InitStructure.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
	ADC_InitStructure.ADC_DataAlign = ADC_DataAlign_Right;
	ADC_InitStructure.ADC_NbrOfChannel = 1;
	ADC_Init(ADC1, &ADC_InitStructure);

	ADC_Cmd(ADC1, ENABLE);

	ADC_BufferCmd(ADC1, DISABLE); //disable buffer
	ADC_ResetCalibration(ADC1);
	while (ADC_GetResetCalibrationStatus(ADC1))
		;
	ADC_StartCalibration(ADC1);
	while (ADC_GetCalibrationStatus(ADC1))
		;
	Calibration_Val = Get_CalibrationValue(ADC1);

	ADC_BufferCmd(ADC1, ENABLE); //enable buffer

	ADC_TempSensorVrefintCmd(ENABLE);
}

static uint16_t Get_ConversionVal(int16_t val)
{
	if ((val + Calibration_Val) < 0 || val == 0)
		return 0;
	if ((Calibration_Val + val) > 4095 || val == 4095)
		return 4095;
	return (val + Calibration_Val);
}

static uint16_t Get_ADC_Val(uint8_t ch)
{
	uint16_t val;

	ADC_RegularChannelConfig(ADC1, ch, 1, ADC_SampleTime_239Cycles5);
	ADC_SoftwareStartConvCmd(ADC1, ENABLE);

	while (!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC))
		;

	val = ADC_GetConversionValue(ADC1);

	return val;
}

static uint16_t Get_ADC_Average(uint8_t ch, uint8_t times)
{
	uint32_t temp_val = 0;
	uint8_t t;
	uint16_t val;

	for (t = 0; t < times; t++) {
		temp_val += Get_ADC_Val(ch);
		/* Delay_Ms(5); // Delay is problematic in non-blocking context, maybe reduce or remove? 
           Using a small busy wait loop or just running fast might be okay for average. 
           For now, let's skip explicit delay to avoid blocking FreeRTOS task too long 
           or use very short delay. */
		for (volatile int i = 0; i < 1000; i++)
			;
	}

	val = temp_val / times;

	return val;
}

float dtu_adc_get_temp(void)
{
	uint16_t adc_val = Get_ADC_Average(ADC_Channel_TempSensor, 10);
	adc_val = Get_ConversionVal(adc_val);

	// Calculate Voltage (mV)
	// val_mv = (ADC_val * 3300 / 4096)
	int32_t val_mv = (adc_val * 3300 / 4096);

	// Calculate Temperature using BSP helper
	int32_t temp_c = TempSensor_Volt_To_Temper(val_mv);

	return (float)temp_c;
}

float dtu_adc_get_vref(void)
{
	// Reading Internal Vref (1.2V typ)
	uint16_t adc_val = Get_ADC_Average(ADC_Channel_Vrefint, 10);
	adc_val = Get_ConversionVal(adc_val);

	// If we want to calculate VDDA (System Voltage), we use the known Vrefint (1.2V)
	// VDDA = 1.2V * 4096 / ADC_Vrefint
	// But here we might just want to return the system voltage?
	// The previous implementation dtu_adc_get_vref returned "volts" based on ADC reading.
	// Usually "System Voltage" implies VDDA.
	// If Vrefint channel reads X, then: X / 4096 = 1.2V / VDDA
	// => VDDA = 1.2 * 4096 / X

	if (adc_val == 0)
		return 0.0f;

	float vdda = (1.2f * 4096.0f) / (float)adc_val;
	return vdda;
}

#else

void dtu_adc_init(void)
{
}
float dtu_adc_get_temp(void)
{
	return 0.0f;
}
float dtu_adc_get_vref(void)
{
	return 0.0f;
}

#endif
