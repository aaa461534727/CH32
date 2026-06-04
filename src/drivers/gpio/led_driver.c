#include "led_driver.h"
#include "ch32v30x.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

#ifdef CONFIG_DRIVER_GPIO_LED

/* Default to Pin 0 if not defined, though Kconfig should handle this */
#ifndef CONFIG_DRIVER_LED_GPIO_NUMBER
#define CONFIG_DRIVER_LED_GPIO_NUMBER 0
#endif

#define LED_PIN (1 << CONFIG_DRIVER_LED_GPIO_NUMBER)

#if defined(CONFIG_DRIVER_LED_PORT_A)
#define LED_PORT GPIOA
#define LED_PORT_NAME "GPIOA"
#define LED_CLK RCC_APB2Periph_GPIOA
#elif defined(CONFIG_DRIVER_LED_PORT_B)
#define LED_PORT GPIOB
#define LED_PORT_NAME "GPIOB"
#define LED_CLK RCC_APB2Periph_GPIOB
#elif defined(CONFIG_DRIVER_LED_PORT_C)
#define LED_PORT GPIOC
#define LED_PORT_NAME "GPIOC"
#define LED_CLK RCC_APB2Periph_GPIOC
#elif defined(CONFIG_DRIVER_LED_PORT_D)
#define LED_PORT GPIOD
#define LED_PORT_NAME "GPIOD"
#define LED_CLK RCC_APB2Periph_GPIOD
#elif defined(CONFIG_DRIVER_LED_PORT_E)
#define LED_PORT GPIOE
#define LED_PORT_NAME "GPIOE"
#define LED_CLK RCC_APB2Periph_GPIOE
#else
/* Default fallback */
#define LED_PORT GPIOA
#define LED_PORT_NAME "GPIOA"
#define LED_CLK RCC_APB2Periph_GPIOA
#endif

/**
 * @brief LED Blinking Task
 * 
 * Toggles the LED pin every 1s.
 */
static void led_blink_task(void *pvParameters)
{
	(void)pvParameters;

	while (1) {
		GPIO_WriteBit(LED_PORT, LED_PIN,
			      (BitAction)(1 - GPIO_ReadOutputDataBit(LED_PORT,
								     LED_PIN)));
		vTaskDelay(pdMS_TO_TICKS(1000));
	}
}

int gpio_led_init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure = { 0 };

	/* Enable GPIO Clock */
	RCC_APB2PeriphClockCmd(LED_CLK, ENABLE);

	/* Configure GPIO Pin */
	GPIO_InitStructure.GPIO_Pin = LED_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(LED_PORT, &GPIO_InitStructure);

	printf("[LED] Init %s Pin %d as Status LED\r\n", LED_PORT_NAME,
	       CONFIG_DRIVER_LED_GPIO_NUMBER);

	/* Create Blink Task */
	/* Stack size: Minimal, Priority: Low (1) */
	xTaskCreate(led_blink_task, "led_blink", 256, NULL, 1, NULL);

	return 0;
}

#endif /* CONFIG_DRIVER_GPIO_LED */
