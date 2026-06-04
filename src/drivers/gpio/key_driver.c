#include "key_driver.h"
#include "ch32v30x.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include "nvram_api.h"

#ifdef CONFIG_DRIVER_GPIO_KEY

#ifndef CONFIG_DRIVER_KEY_GPIO_NUMBER
#define CONFIG_DRIVER_KEY_GPIO_NUMBER 0
#endif

#ifndef CONFIG_KEY_LONG_PRESS_MS
#define CONFIG_KEY_LONG_PRESS_MS 3000
#endif

#define KEY_PIN (1 << CONFIG_DRIVER_KEY_GPIO_NUMBER)

#if defined(CONFIG_DRIVER_KEY_PORT_A)
#define KEY_PORT GPIOA
#define KEY_PORT_NAME "GPIOA"
#define KEY_CLK RCC_APB2Periph_GPIOA
#elif defined(CONFIG_DRIVER_KEY_PORT_B)
#define KEY_PORT GPIOB
#define KEY_PORT_NAME "GPIOB"
#define KEY_CLK RCC_APB2Periph_GPIOB
#elif defined(CONFIG_DRIVER_KEY_PORT_C)
#define KEY_PORT GPIOC
#define KEY_PORT_NAME "GPIOC"
#define KEY_CLK RCC_APB2Periph_GPIOC
#elif defined(CONFIG_DRIVER_KEY_PORT_D)
#define KEY_PORT GPIOD
#define KEY_PORT_NAME "GPIOD"
#define KEY_CLK RCC_APB2Periph_GPIOD
#elif defined(CONFIG_DRIVER_KEY_PORT_E)
#define KEY_PORT GPIOE
#define KEY_PORT_NAME "GPIOE"
#define KEY_CLK RCC_APB2Periph_GPIOE
#else
#define KEY_PORT GPIOA
#define KEY_PORT_NAME "GPIOA"
#define KEY_CLK RCC_APB2Periph_GPIOA
#endif

#ifdef CONFIG_DRIVER_KEY_ACTIVE_LOW
#define KEY_PRESSED_STATE 0
#else
#define KEY_PRESSED_STATE 1
#endif

static void key_poll_task(void *pvParameters)
{
	(void)pvParameters;
	uint32_t press_start_time = 0;
	uint8_t last_state = !KEY_PRESSED_STATE;
	uint8_t current_state;

	while (1) {
		current_state = GPIO_ReadInputDataBit(KEY_PORT, KEY_PIN);

		if (current_state == KEY_PRESSED_STATE) {
			if (last_state != KEY_PRESSED_STATE) {
				/* Key Down */
				press_start_time = xTaskGetTickCount();
				/* printf("Key Down\r\n"); */
			}

			/* Check if held longer than threshold */
			if ((xTaskGetTickCount() - press_start_time) >
			    pdMS_TO_TICKS(CONFIG_KEY_LONG_PRESS_MS)) {
				printf("[Key] Long Press Detected (%d ms) > Reset NVRAM\r\n",
				       CONFIG_KEY_LONG_PRESS_MS);
				nvram_reset();
				printf("[Key] Rebooting...\r\n");
				vTaskDelay(pdMS_TO_TICKS(1000));
				NVIC_SystemReset();
			}

		} else {
			if (last_state == KEY_PRESSED_STATE) {
				/* Key Up */
				uint32_t duration =
					xTaskGetTickCount() - press_start_time;
				/* printf("Key Up, Duration: %ld ticks\r\n", duration); */

				if (duration <
					    pdMS_TO_TICKS(
						    CONFIG_KEY_LONG_PRESS_MS) &&
				    duration > pdMS_TO_TICKS(50)) {
					/* Short Press - Debounce 50ms */
					printf("[Key] Short Press Detected > Rebooting\r\n");
					vTaskDelay(pdMS_TO_TICKS(100));
					NVIC_SystemReset();
				}
			}
		}

		last_state = current_state;
		vTaskDelay(pdMS_TO_TICKS(50)); /* Poll every 50ms */
	}
}

int gpio_key_init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure = { 0 };

	/* Enable GPIO Clock */
	RCC_APB2PeriphClockCmd(KEY_CLK, ENABLE);

	/* Configure GPIO Pin */
	GPIO_InitStructure.GPIO_Pin = KEY_PIN;
#ifdef CONFIG_DRIVER_KEY_ACTIVE_LOW
	GPIO_InitStructure.GPIO_Mode =
		GPIO_Mode_IPU; /* Pull Up for Active Low */
#else
	GPIO_InitStructure.GPIO_Mode =
		GPIO_Mode_IPD; /* Pull Down for Active High */
#endif
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(KEY_PORT, &GPIO_InitStructure);

	printf("[Key] Init %s Pin %d as System Key\r\n", KEY_PORT_NAME,
	       CONFIG_DRIVER_KEY_GPIO_NUMBER);

	/* Create Poll Task */
	xTaskCreate(key_poll_task, "key_poll", 256, NULL, 2, NULL);

	return 0;
}

#endif /* CONFIG_DRIVER_KEY */
