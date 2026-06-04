#include "drivers.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"

#ifdef CONFIG_DRIVER_WDT
#include "wdt.h"
#endif

#ifdef CONFIG_DRIVER_CHIPID
#include "chipid.h"
#endif

#ifdef CONFIG_DRIVER_GPIO_LED
void gpio_led_init(void); // Prototype as header might not be standard
#endif

#ifdef CONFIG_DRIVER_GPIO_KEY
void gpio_key_init(void); // Prototype
#endif

#ifdef CONFIG_DRIVER_FLASH
void flash_init(void); // Prototype
#endif

#ifdef CONFIG_DRIVER_SD_CARD
int SD_Init(void); // Prototype
#endif

char *get_reset_source(void)
{
	/* 打印复位源 */
	if (RCC_GetFlagStatus(RCC_FLAG_PORRST) != RESET)
		return "Power-On";
	else if (RCC_GetFlagStatus(RCC_FLAG_SFTRST) != RESET)
		return "Software";
	else if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET)
		return "IWDG";
	else if (RCC_GetFlagStatus(RCC_FLAG_PINRST) != RESET)
		return "Pin";
	else
		return "unknow";

	RCC_ClearFlag();
}

#ifdef CONFIG_DRIVER_WDT_ENABLE
/**
 * @brief  Watchdog feeding task
 * @param  pvParameters: Task parameters (not used)
 * @retval None
 */
void wdt_task(void *pvParameters)
{
	(void)pvParameters;

	/* Feed dog immediately on start */
	wdt_feed();

	while (1) {
		/* Feed dog every 1s (timeout is 5s) */
		vTaskDelay(pdMS_TO_TICKS(1000));
		wdt_feed();
	}
}
#endif

void drivers_init(void)
{
	printf("Reset Source: %s \n", get_reset_source());
	printf("Drivers Initializing\r\n");
#ifdef CONFIG_USB_HOST
	printf("CONFIG_USB_HOST is defined\r\n");
	printf("USB Host Init...\r\n");
	extern int usbh_initialize(uint8_t busid, uintptr_t reg_base,
				   void *event_handler);
	usbh_initialize(0, 0x40023400, NULL);
#else
	printf("CONFIG_USB_HOST is NOT defined\r\n");
#endif

#ifdef CONFIG_DRIVER_SD_CARD
	printf("[SDIO] Initializing SD Card...\r\n");
	if (SD_Init() == 0) { // SD_OK is typically 0
		printf("[SDIO] Init Success\r\n");
	} else {
		printf("[SDIO] Init Failed\r\n");
	}
#endif

#ifdef CONFIG_DRIVER_FLASH
	flash_init(); /* Ensure Flash Latency is set */
#endif

#ifdef CONFIG_DRIVER_GPIO_LED
	gpio_led_init();
#endif

#ifdef CONFIG_DRIVER_GPIO_KEY
	gpio_key_init();
#endif

#ifdef CONFIG_DRIVER_WDT_ENABLE
	/* Create Watchdog feeding task (High Priority) */
	xTaskCreate((TaskFunction_t)wdt_task, "wdt", (uint16_t)(256), NULL,
		    (UBaseType_t)configMAX_PRIORITIES - 1, NULL);
#endif
}
