#include "services.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#ifdef CONFIG_LWIP_CORE
#include "lwip/init.h"
#endif

#ifdef CONFIG_PRODUCT_CONFIG
#include "product_config.h"
#endif

#ifdef CONFIG_TINY_SHELL
#include "shell.h"
#include "uart_driver.h"
#include "console.h"
#endif

#ifdef CONFIG_TINY_SHELL
TaskHandle_t ShellTaskHandler;
#endif

void services_init(void)
{

#ifdef CONFIG_PRODUCT_CONFIG
	/* Load configuration from Flash */
	product_info_load();
#endif

#ifdef CONFIG_TINY_SHELL
	/* Initialize Console (Queues & Mutexes) */
	console_init();

	/* Initialize UART1 for shell */
	uart1_init(115200);

	/* Initialize shell */
	shell_init();
#endif

#ifdef CONFIG_NVRAM_USE_FLASHDB
	/* Initialize NVRAM (FlashDB) */
	printf("[NVRAM] Initializing...\r\r\n");
	extern int nvram_init(void);
	if (nvram_init() == 0) {
		printf("[NVRAM] Init Success\r\n");
		nvram_apply_defaults();        
		nvram_print_defaults();

	} else {
		printf("[NVRAM] Init Failed\r\n");
	}
#endif

#ifdef CONFIG_DRIVER_WDT_ENABLE
	/* Initialize Watchdog (5000ms timeout) */
	/* Note: WDT task creation remains in service.c as it's a runtime task */
	wdt_init(5000);
#endif

#ifdef CONFIG_TINY_SHELL
	/* Create Shell task */
	BaseType_t ret;
#if defined(CONFIG_CRYPTO_SM2)
	/* SM2 needs larger stack (8KB) -> Optimized to 4KB */
	ret = xTaskCreate((TaskFunction_t)shell_task, "shell",
			  (uint16_t)(1024 * 4) / 4, NULL, (UBaseType_t)3,
			  &ShellTaskHandler);
#elif defined(CONFIG_DRIVER_SPI_FLASH)
	/* SPI Flash commands need 4KB stack */
	ret = xTaskCreate((TaskFunction_t)shell_task, "shell",
			  (uint16_t)(1024 * 3) / 4, NULL, (UBaseType_t)3,
			  &ShellTaskHandler);
#else
	/* Default 3KB stack for basic commands -> 2KB */
	ret = xTaskCreate((TaskFunction_t)shell_task, "shell",
			  (uint16_t)(1024 * 2) / 4, NULL, (UBaseType_t)1,
			  &ShellTaskHandler);
#endif
	if (ret != pdPASS) {
		printf("[System] Shell Task Creation FAILED! (Ret: %ld)\r\n",
		       ret);
	} else {
		printf("[System] Shell Task Created\r\n");
	}
#endif
}
