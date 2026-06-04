#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"

#ifdef CONFIG_DRIVER_CHIPID
#include "chipid.h"
#endif

#include "network.h"
#include "services.h"
#include "drivers.h"

// 定义颜色代码
#define COLOR_RED "\033[1;31m"
#define COLOR_WHITE "\033[1;37m"
#define COLOR_CYAN "\033[1;36m" // 亮青色
#define COLOR_GREEN "\033[1;32m" // 亮绿色
#define COLOR_RESET "\033[0m" // 重置颜色

/* Print system info */
__attribute__((used)) void print_uname(void)
{
#ifdef ORAYOS_TINY_VERSION
	printf("Version: %s\r\n", ORAYOS_TINY_VERSION);
#else
	printf("Version: v0.1.0\r\n");
#endif
	printf("Kernel:  FreeRTOS %s\r\n", tskKERNEL_VERSION_NUMBER);
#ifdef CONFIG_DRIVER_CHIPID
	printf("Model:   %s\r\n", chip_info.name);
	printf("Flash:   %d KB\r\n", chip_info.flash_size);
	printf("SRAM:    %d KB\r\n", chip_info.sram_size);
#endif
	printf("Clock:   %ld MHz\r\n", SystemCoreClock / 1000000);

#ifdef CONFIG_DRIVER_CHIPID
	char uuid[37];
	if (chipid_get_uuid_string(uuid))
		printf("UUID:    %s\r\n", uuid);
#endif
}

void show_logo(void)
{
	// 打印彩色 Logo
	printf("\r\n");
	printf(COLOR_RED);
	printf("   ___                    ___  ____  \r\n");
	printf("  / _ \\ _ __ __ _ _   _  / _ \\/ ___| \r\n");
	printf(" | | | | '__/ _` | | | || | | \\___ \\ \r\n");
	printf(" | |_| | | | (_| | |_| || |_| |___) |\r\n");
	printf("  \\___/|_|  \\__,_|\\__, (_)___/|____/ \r\n");
	printf("                  |___/              \r\n");
	printf(COLOR_RESET);
	printf("\r\n");
	// 打印系统信息
	printf("================ OrayOS-Tiny =================\r\n");
	print_uname();
#ifdef CONFIG_LWIP_CORE
	printf("LwIP:    %s\r\n", LWIP_VERSION_STRING);
#endif
	printf("Copyright (C) 2026 OraySZ. All rights reserved.\r\n");
	printf("==============================================\r\n");
}

int main(void)
{
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

	Delay_Init();
	/* UART Early Print*/
	USART_Printf_Init(115200);

	printf("\r\nOrayOS-Tiny Starting...\r\n");
	printf("\r\n");

#ifdef CONFIG_DRIVER_CHIPID
	/* Initialize Chipinfo first */
	chipid_get_info();
#endif

	show_logo();

	/* Initialize Hardware Drivers */
	drivers_init();

	/* Initialize Services (Shell, NVRAM) */
	services_init();

#ifdef CONFIG_LWIP_CORE
	/* Initialize Network (LwIP, ETH, Bridge) */
	/* Application init is called within network init task */
	network_init();
#endif

	/* Start FreeRTOS scheduler */
	vTaskStartScheduler();

	/* Should never reach here */
	while (1) {
	}
}
