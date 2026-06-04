/* SPDX-License-Identifier: GPL-2.0 */
#include "shell.h"
#include "console.h"
#include "FreeRTOS.h"
#include "ch32v30x.h"
#include "debug.h"
#include "queue.h"
#include "task.h"
#include "uart_driver.h"

#ifdef CONFIG_DRIVER_CHIPID
#include "chipid.h"
#endif
#ifdef CONFIG_DRIVER_RTC
#include "rtc.h"
#endif
#ifdef CONFIG_DRIVER_WDT
#include "wdt.h"
#endif

#if defined(CONFIG_PRODUCT_CONFIG) || defined(CONFIG_SHELL_CMD_PRODUCT)
#include "product_config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdbool.h>
#include <stdarg.h>
#include <ctype.h>

#define CONFIG_LUA_SHELL 1

#define SHELL_CMD_MAX_LEN 64
#define SHELL_MAX_ARGS 8

#ifdef CONFIG_SHELL_HISTORY
#define SHELL_HISTORY_MAX 3
static char g_shell_history[SHELL_HISTORY_MAX][SHELL_CMD_MAX_LEN];
static uint8_t g_history_count = 0;
#endif

#ifdef CONFIG_SHELL_HISTORY
static void shell_add_history(const char *cmd)
{
	if (strlen(cmd) == 0)
		return;

	if (g_history_count > 0) {
		if (strcmp(g_shell_history[g_history_count - 1], cmd) == 0)
			return;
	}

	if (g_history_count < SHELL_HISTORY_MAX) {
		strcpy(g_shell_history[g_history_count], cmd);
		g_history_count++;
	} else {
		for (int i = 1; i < SHELL_HISTORY_MAX; i++)
			strcpy(g_shell_history[i - 1], g_shell_history[i]);
		strcpy(g_shell_history[SHELL_HISTORY_MAX - 1], cmd);
	}
}
#endif

/* Forward declarations */
static int cmd_help(int argc, char **argv);
#ifdef CONFIG_DRIVER_ETH
extern int cmd_phy(int argc, char **argv);
#endif
#ifdef CONFIG_CRON
extern int cmd_cron(int argc, char **argv);
#endif
#ifdef CONFIG_SHELL_CMD_NTP
extern int cmd_ntp(int argc, char **argv);
#endif
#ifdef CONFIG_LWIP_DNS
extern int cmd_dns(int argc, char **argv);
extern int cmd_mem(int argc, char **argv);
#endif

#ifdef CONFIG_SHELL_CMD_WGET
extern int cmd_wget(int argc, char **argv);
#endif

#ifdef CONFIG_LWIP_IPERF
extern int cmd_iperf(int argc, char **argv);
#endif

#ifdef CONFIG_SHELL_CMD_FLASH
extern int cmd_flash(int argc, char **argv);
#endif

#if defined(CONFIG_SHELL_CMD_SM3) && defined(CONFIG_CRYPTO_SM3)
extern int cmd_sm3(int argc, char **argv);
#endif
#ifdef CONFIG_CRYPTO_MD5
extern int cmd_md5sum(int argc, char **argv);
#endif
#ifdef CONFIG_CRYPTO_SHA256
extern int cmd_sha256sum(int argc, char **argv);
#endif
#ifdef CONFIG_CRYPTO_SM2
extern int cmd_sm2(int argc, char **argv);
#endif

#ifdef CONFIG_SHELL_CMD_GPIO
extern int cmd_gpio(int argc, char **argv);
#endif

#ifdef CONFIG_DRIVER_SPI_FLASH
extern int cmd_spiflash(int argc, char **argv);
#endif

#ifdef CONFIG_USB_HOST
extern int cmd_usb_host(int argc, char **argv);
extern int cmd_usbat(int argc, char **argv);
#endif

/* Command handlers */
#ifdef CONFIG_TELNET_SERVER
#include "telnetd.h"
#endif

static int cmd_exit(int argc, char **argv)
{
	printf("Good bye!\r\n");
#ifdef CONFIG_TELNET_SERVER
	telnet_close_client();
#endif
	return 0;
}

static int cmd_reboot(int argc, char **argv)
{
	printf("Rebooting...\r\n");
	vTaskDelay(pdMS_TO_TICKS(100));
	NVIC_SystemReset();
	return 0;
}

#ifdef CONFIG_SHELL_CMD_TOP
static int cmd_top(int argc, char **argv)
{
#if (configUSE_TRACE_FACILITY == 1) && \
	(configUSE_STATS_FORMATTING_FUNCTIONS == 1)
	char *stats = pvPortMalloc(1024);

	if (stats) {
		vTaskList(stats);
		printf("Name\t\tState\tPrio\tStack\tNum\r\n");
		printf("%s\r\n", stats);
		vPortFree(stats);
	} else {
		printf("Error: Not enough memory\r\n");
	}
#else
	printf("Error: configUSE_TRACE_FACILITY not enabled\r\n");
#endif
	return 0;
}
#endif

#if (configUSE_TRACE_FACILITY == 1) && \
	(configUSE_STATS_FORMATTING_FUNCTIONS == 1)

static char ps_state_char(eTaskState s)
{
	switch (s) {
	case eRunning:
		return 'R';
	case eReady:
		return 'r';
	case eBlocked:
		return 'B';
	case eSuspended:
		return 'S';
	case eDeleted:
		return 'D';
	default:
		return '?';
	}
}

static int cmd_ps(int argc, char **argv)
{
	UBaseType_t max_tasks = uxTaskGetNumberOfTasks();
	size_t alloc_sz = max_tasks * sizeof(TaskStatus_t);

	TaskStatus_t *snap1 = pvPortMalloc(alloc_sz);
	TaskStatus_t *snap2 = pvPortMalloc(alloc_sz);

	if (!snap1 || !snap2) {
		printf("Error: Not enough memory\r\n");
		vPortFree(snap1);
		vPortFree(snap2);
		return 0;
	}

	unsigned long total1, total2;
	UBaseType_t n1 = uxTaskGetSystemState(snap1, max_tasks, &total1);

	printf("Sampling 1s ...\r\n");
	vTaskDelay(pdMS_TO_TICKS(1000));

	UBaseType_t n2 = uxTaskGetSystemState(snap2, max_tasks, &total2);

	unsigned long delta_total = total2 - total1;

	printf("%-12s %-6s %-4s %-6s %-4s %s\r\n", "Name", "State", "Prio",
	       "Stack", "Num", "%CPU");

	for (UBaseType_t i = 0; i < n2; i++) {
		unsigned long prev_rt = 0;

		for (UBaseType_t j = 0; j < n1; j++) {
			if (snap1[j].xTaskNumber == snap2[i].xTaskNumber) {
				prev_rt = snap1[j].ulRunTimeCounter;
				break;
			}
		}

		unsigned long delta_task = snap2[i].ulRunTimeCounter - prev_rt;
		unsigned long pct =
			delta_total > 0 ? (delta_task * 100) / delta_total : 0;

		printf("%-12s %-6c %-4lu %-6u %-4lu %lu%%\r\n",
		       snap2[i].pcTaskName, ps_state_char(snap2[i].eCurrentState),
		       (unsigned long)snap2[i].uxCurrentPriority,
		       snap2[i].usStackHighWaterMark,
		       (unsigned long)snap2[i].xTaskNumber, pct);
	}

	vPortFree(snap1);
	vPortFree(snap2);
	return 0;
}
#endif

#ifdef CONFIG_SHELL_CMD_FREE
static int cmd_free(int argc, char **argv)
{
	size_t free_heap = xPortGetFreeHeapSize();
	size_t min_free = xPortGetMinimumEverFreeHeapSize();
	size_t total_heap = configTOTAL_HEAP_SIZE;
	size_t used_now = total_heap - free_heap;
	size_t used_peak = total_heap - min_free;

	printf("Heap Info:\r\n");
	printf("  Total:            %u bytes\r\n", (unsigned)total_heap);
	printf("  Free:             %u bytes\r\n", (unsigned)free_heap);
	printf("  MinEverFree:      %u bytes (history watermark)\r\n",
	       (unsigned)min_free);
	printf("  Used(now):        %u bytes (%u%%)\r\n", (unsigned)used_now,
	       (unsigned)(used_now * 100 / total_heap));
	printf("  Used(peak):       %u bytes (%u%%)\r\n", (unsigned)used_peak,
	       (unsigned)(used_peak * 100 / total_heap));
	return 0;
}
#endif

#ifdef CONFIG_SHELL_CMD_UPTIME
static int cmd_uptime(int argc, char **argv)
{
	TickType_t ticks = xTaskGetTickCount();
	uint32_t seconds = ticks / configTICK_RATE_HZ;

	uint32_t days = seconds / 86400;
	uint32_t hours = (seconds % 86400) / 3600;
	uint32_t mins = (seconds % 3600) / 60;
	uint32_t secs = seconds % 60;

	printf("Uptime: %ld days, %02ld:%02ld:%02ld\r\n", days, hours, mins,
	       secs);
	return 0;
}
#endif

#if defined(CONFIG_SHELL_CMD_RTC) && defined(CONFIG_DRIVER_RTC)
static int cmd_rtc(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: rtc <get|set> [timestamp]\r\n");
		return 0;
	}

	if (strcmp(argv[1], "get") == 0) {
		uint32_t ts = rtc_get_time();
		struct tm *t;
		time_t time_val = (time_t)ts;

		t = gmtime(&time_val);
		if (t) {
			printf("RTC Time: %04d-%02d-%02d %02d:%02d:%02d (%ld)\r\n",
			       t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
			       t->tm_hour, t->tm_min, t->tm_sec, ts);
		} else {
			printf("RTC Time: %ld\r\n", ts);
		}
	} else if (strcmp(argv[1], "set") == 0) {
		if (argc >= 3) {
			uint32_t ts = atoi(argv[2]);
			rtc_set_time(ts);
			printf("RTC set to %ld\r\n", ts);
		} else {
			printf("Usage: rtc set <timestamp>\r\n");
		}
	} else {
		printf("Unknown sub-command: %s\r\n", argv[1]);
	}
	return 0;
}
#endif

#if defined(CONFIG_SHELL_CMD_WDT) && defined(CONFIG_DRIVER_WDT)
static int cmd_wdt(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: wdt <init|feed> [timeout_ms]\r\n");
		return 0;
	}

	if (strcmp(argv[1], "init") == 0) {
		uint32_t timeout = 5000;
		if (argc >= 3)
			timeout = atoi(argv[2]);
		wdt_init(timeout);
	} else if (strcmp(argv[1], "feed") == 0) {
		wdt_feed();
		printf("WDT: Feed!\r\n");
	} else {
		printf("Unknown sub-command: %s\r\n", argv[1]);
	}
	return 0;
}
#endif

#if defined(CONFIG_SHELL_CMD_CHIP) && defined(CONFIG_DRIVER_CHIPID)
static int cmd_chip(int argc, char **argv)
{
	chipid_print_info();
	return 0;
}
#endif

#ifdef CONFIG_SHELL_CMD_PRODUCT
static int cmd_product(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: product <info|save|set>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "info") == 0) {
		printf("Product Info:\r\n");
		printf("  Name:   %s\r\n", g_product_info.name);
		printf("  SN:     %s\r\n", g_product_info.sn);
		printf("  Date:   %s\r\n", g_product_info.date);
		printf("  HW Ver: %d\r\n", g_product_info.hw_ver);
		printf("  MAC:    %02x:%02x:%02x:%02x:%02x:%02x\r\n",
		       g_product_info.macaddr[0], g_product_info.macaddr[1],
		       g_product_info.macaddr[2], g_product_info.macaddr[3],
		       g_product_info.macaddr[4], g_product_info.macaddr[5]);
	} else if (strcmp(argv[1], "save") == 0) {
		if (product_info_save() == 0)
			printf("Product info saved.\r\n");
		else
			printf("Save failed!\r\n");
	} else if (strcmp(argv[1], "set") == 0) {
		if (argc < 4) {
			printf("Usage: product set <name|sn|date|hw_ver|mac> <value>\r\n");
			return 0;
		}
		if (strcmp(argv[2], "name") == 0) {
			strncpy((char *)g_product_info.name, argv[3], 31);
			printf("Name set to %s\r\n", g_product_info.name);
		} else if (strcmp(argv[2], "sn") == 0) {
			strncpy((char *)g_product_info.sn, argv[3], 31);
			printf("SN set to %s\r\n", g_product_info.sn);
		} else if (strcmp(argv[2], "date") == 0) {
			strncpy((char *)g_product_info.date, argv[3], 31);
			printf("Date set to %s\r\n", g_product_info.date);
		} else if (strcmp(argv[2], "hw_ver") == 0) {
			g_product_info.hw_ver = atoi(argv[3]);
			printf("HW Ver set to %d\r\n", g_product_info.hw_ver);
		} else if (strcmp(argv[2], "mac") == 0) {
			unsigned int m[6];
			if (sscanf(argv[3], "%x:%x:%x:%x:%x:%x", &m[0], &m[1],
				   &m[2], &m[3], &m[4], &m[5]) == 6) {
				for (int i = 0; i < 6; i++)
					g_product_info.macaddr[i] =
						(uint8_t)m[i];
				printf("MAC set to %02x:%02x:%02x:%02x:%02x:%02x\r\n",
				       g_product_info.macaddr[0],
				       g_product_info.macaddr[1],
				       g_product_info.macaddr[2],
				       g_product_info.macaddr[3],
				       g_product_info.macaddr[4],
				       g_product_info.macaddr[5]);
			} else {
				printf("Invalid MAC format. Use XX:XX:XX:XX:XX:XX\r\n");
			}
		} else {
			printf("Unknown parameter: %s\r\n", argv[2]);
		}
	} else {
		printf("Unknown sub-command: %s\r\n", argv[1]);
	}
	return 0;
}
#endif

#ifdef CONFIG_SHELL_CMD_NVRAM

extern int cmd_nvram(int argc, char **argv);
#endif

extern void print_uname(void);
static int cmd_uname(int argc, char **argv)
{
	print_uname();
	return 0;
}

#ifdef CONFIG_FILESYSTEM_FATFS
extern int cmd_mount(int argc, char *argv[]);
extern int cmd_ls(int argc, char *argv[]);
extern int cmd_mkdir(int argc, char *argv[]);
extern int cmd_cat(int argc, char *argv[]);
extern int cmd_rm(int argc, char *argv[]);
extern int cmd_mkfile(int argc, char *argv[]);
#endif

#ifdef CONFIG_FILESYSTEM_LITTLEFS
extern int cmd_lmount(int argc, char *argv[]);
extern int cmd_lls(int argc, char *argv[]);
extern int cmd_lmkdir(int argc, char *argv[]);
extern int cmd_lcat(int argc, char *argv[]);
extern int cmd_lrm(int argc, char *argv[]);
extern int cmd_lmkfile(int argc, char *argv[]);

extern int cmd_ilmount(int argc, char *argv[]);
extern int cmd_ills(int argc, char *argv[]);
extern int cmd_ilmkdir(int argc, char *argv[]);
extern int cmd_ilcat(int argc, char *argv[]);
extern int cmd_ilrm(int argc, char *argv[]);
extern int cmd_ilmkfile(int argc, char *argv[]);
#endif

#ifdef CONFIG_DRIVER_SD_CARD
extern int cmd_sd(int argc, char *argv[]);
#endif

/*
 * Network Commands (LwIP)
 */
#ifdef CONFIG_LWIP_CORE
extern int cmd_ifconfig(int argc, char **argv);
extern int cmd_ping(int argc, char **argv);
extern int cmd_netstat(int argc, char **argv);
#ifdef CONFIG_LWIP_IP_ROUTE
extern int cmd_route(int argc, char **argv);
#endif
#ifdef CONFIG_LWIP_IP6_ROUTE
extern int cmd_route6(int argc, char **argv);
#endif
#ifdef CONFIG_LWIP_NAT
extern int cmd_nat(int argc, char **argv);
#endif
#ifdef CONFIG_LWIP_TCPDUMP_SIMPLE
extern int cmd_tcpdump(int argc, char **argv);
#endif
#ifdef CONFIG_SHELL_CMD_IPSEC
extern int cmd_ipsec(int argc, char **argv);
#endif
#ifdef CONFIG_LWIP_DNS
extern int cmd_nslookup(int argc, char **argv);
#endif
#ifdef CONFIG_LWIP_DHCP
extern int cmd_dhcp(int argc, char **argv);
#endif
#ifdef CONFIG_APP_DHCP_SERVER
extern int cmd_dhcps(int argc, char **argv);
#endif
#endif /* CONFIG_LWIP_CORE */

static int cmd_clear(int argc, char **argv)
{
	printf("\033[2J\033[H");
	return 0;
}

#ifdef CONFIG_SHELL_HISTORY
static int cmd_history(int argc, char **argv)
{
	for (int i = 0; i < g_history_count; i++)
		printf("%d: %s\r\n", i + 1, g_shell_history[i]);
	return 0;
}
#endif

#ifdef CONFIG_SHELL_CMD_IRQ
/* IRQ name mapping */
static const char *get_irq_name(int irq)
{
	switch (irq) {
	case NonMaskableInt_IRQn:
		return "NMI";
	case EXC_IRQn:
		return "Exception";
	case SysTicK_IRQn:
		return "SysTick";
	case Software_IRQn:
		return "Software";
	case WWDG_IRQn:
		return "WWDG";
	case PVD_IRQn:
		return "PVD";
	case TAMPER_IRQn:
		return "Tamper";
	case RTC_IRQn:
		return "RTC";
	case FLASH_IRQn:
		return "Flash";
	case RCC_IRQn:
		return "RCC";
	case EXTI0_IRQn:
		return "EXTI0";
	case EXTI1_IRQn:
		return "EXTI1";
	case EXTI2_IRQn:
		return "EXTI2";
	case EXTI3_IRQn:
		return "EXTI3";
	case EXTI4_IRQn:
		return "EXTI4";
	case DMA1_Channel1_IRQn:
		return "DMA1_Ch1";
	case DMA1_Channel2_IRQn:
		return "DMA1_Ch2";
	case DMA1_Channel3_IRQn:
		return "DMA1_Ch3";
	case DMA1_Channel4_IRQn:
		return "DMA1_Ch4";
	case DMA1_Channel5_IRQn:
		return "DMA1_Ch5";
	case DMA1_Channel6_IRQn:
		return "DMA1_Ch6";
	case DMA1_Channel7_IRQn:
		return "DMA1_Ch7";
	case ADC_IRQn:
		return "ADC";
	case USB_HP_CAN1_TX_IRQn:
		return "USB_HP/CAN1_TX";
	case USB_LP_CAN1_RX0_IRQn:
		return "USB_LP/CAN1_RX0";
	case CAN1_RX1_IRQn:
		return "CAN1_RX1";
	case CAN1_SCE_IRQn:
		return "CAN1_SCE";
	case EXTI9_5_IRQn:
		return "EXTI9_5";
	case TIM1_BRK_IRQn:
		return "TIM1_BRK";
	case TIM1_UP_IRQn:
		return "TIM1_UP";
	case TIM1_TRG_COM_IRQn:
		return "TIM1_TRG_COM";
	case TIM1_CC_IRQn:
		return "TIM1_CC";
	case TIM2_IRQn:
		return "TIM2";
	case TIM3_IRQn:
		return "TIM3";
	case TIM4_IRQn:
		return "TIM4";
	case I2C1_EV_IRQn:
		return "I2C1_EV";
	case I2C1_ER_IRQn:
		return "I2C1_ER";
	case I2C2_EV_IRQn:
		return "I2C2_EV";
	case I2C2_ER_IRQn:
		return "I2C2_ER";
	case SPI1_IRQn:
		return "SPI1";
	case SPI2_IRQn:
		return "SPI2";
	case USART1_IRQn:
		return "USART1";
	case USART2_IRQn:
		return "USART2";
	case USART3_IRQn:
		return "USART3";
	case EXTI15_10_IRQn:
		return "EXTI15_10";
	case RTCAlarm_IRQn:
		return "RTCAlarm";
	case TIM8_BRK_IRQn:
		return "TIM8_BRK";
	case TIM8_UP_IRQn:
		return "TIM8_UP";
	case TIM8_TRG_COM_IRQn:
		return "TIM8_TRG_COM";
	case TIM8_CC_IRQn:
		return "TIM8_CC";
	case RNG_IRQn:
		return "RNG";
	case FSMC_IRQn:
		return "FSMC";
	case SDIO_IRQn:
		return "SDIO";
	case TIM5_IRQn:
		return "TIM5";
	case SPI3_IRQn:
		return "SPI3";
	case UART4_IRQn:
		return "UART4";
	case UART5_IRQn:
		return "UART5";
	case TIM6_IRQn:
		return "TIM6";
	case TIM7_IRQn:
		return "TIM7";
	case DMA2_Channel1_IRQn:
		return "DMA2_Ch1";
	case DMA2_Channel2_IRQn:
		return "DMA2_Ch2";
	case DMA2_Channel3_IRQn:
		return "DMA2_Ch3";
	case DMA2_Channel4_IRQn:
		return "DMA2_Ch4";
	case DMA2_Channel5_IRQn:
		return "DMA2_Ch5";
	case ETH_IRQn:
		return "ETH";
	case ETH_WKUP_IRQn:
		return "ETH_WKUP";
	case CAN2_TX_IRQn:
		return "CAN2_TX";
	case CAN2_RX0_IRQn:
		return "CAN2_RX0";
	case CAN2_RX1_IRQn:
		return "CAN2_RX1";
	case CAN2_SCE_IRQn:
		return "CAN2_SCE";
	case OTG_FS_IRQn:
		return "OTG_FS";
	case USBHSWakeup_IRQn:
		return "USBHSWakeup";
	case USBHS_IRQn:
		return "USBHS";
	case DVP_IRQn:
		return "DVP";
	case UART6_IRQn:
		return "UART6";
	case UART7_IRQn:
		return "UART7";
	case UART8_IRQn:
		return "UART8";
	case TIM9_BRK_IRQn:
		return "TIM9_BRK";
	case TIM9_UP_IRQn:
		return "TIM9_UP";
	case TIM9_TRG_COM_IRQn:
		return "TIM9_TRG_COM";
	case TIM9_CC_IRQn:
		return "TIM9_CC";
	case TIM10_BRK_IRQn:
		return "TIM10_BRK";
	case TIM10_UP_IRQn:
		return "TIM10_UP";
	case TIM10_TRG_COM_IRQn:
		return "TIM10_TRG_COM";
	case TIM10_CC_IRQn:
		return "TIM10_CC";
	case DMA2_Channel6_IRQn:
		return "DMA2_Ch6";
	case DMA2_Channel7_IRQn:
		return "DMA2_Ch7";
	case DMA2_Channel8_IRQn:
		return "DMA2_Ch8";
	case DMA2_Channel9_IRQn:
		return "DMA2_Ch9";
	case DMA2_Channel10_IRQn:
		return "DMA2_Ch10";
	case DMA2_Channel11_IRQn:
		return "DMA2_Ch11";
	default:
		return "Unknown";
	}
}

static int cmd_irq(int argc, char **argv)
{
	printf("IRQ Status (PFIC):\r\n");

	/* Raw register dump */
	for (int i = 0; i < 4; i++) {
		printf("  Group %d: ISR=%08lx IPR=%08lx IACTR=%08lx\r\n", i,
		       NVIC->ISR[i], NVIC->IPR[i], NVIC->IACTR[i]);
	}

	/* Print active/enabled IRQs */
	printf("\r\nActive/Enabled IRQs:\r\n");
	int found = 0;

	for (int i = 0; i < 128; i++) {
		uint8_t group = i / 32;
		uint8_t bit = i % 32;
		uint32_t mask = (1 << bit);

		uint8_t en = (NVIC->ISR[group] & mask) ? 1 : 0;
		uint8_t pend = (NVIC->IPR[group] & mask) ? 1 : 0;
		uint8_t act = (NVIC->IACTR[group] & mask) ? 1 : 0;

		if (en || pend || act) {
			printf("  IRQ %3d: [%-15s] [%c] En  [%c] Pend  [%c] Act\r\n",
			       i, get_irq_name(i), en ? 'X' : ' ',
			       pend ? 'X' : ' ', act ? 'X' : ' ');
			found++;
		}
	}

	if (found == 0)
		printf("  (none)\r\n");

	return 0;
}
#endif /* CONFIG_SHELL_CMD_IRQ */

#if 1
/* Hexdump helper */
static void hexdump(const uint8_t *data, int len, uint32_t base_addr)
{
	printf("Dump 0x%08lx (%d bytes):\r\n", base_addr, len);
	for (int i = 0; i < len; i++) {
		if (i % 16 == 0)
			printf("  %08lx: ", base_addr + i);
		printf("%02x ", data[i]);
		if ((i + 1) % 16 == 0) {
			printf(" ");
			for (int j = i - 15; j <= i; j++) {
				uint8_t c = data[j];
				if (c >= 32 && c <= 126)
					printf("%c", c);
				else
					printf(".");
			}
			printf("\r\n");
		}
	}
	if (len % 16 != 0) {
		int rem = len % 16;
		for (int k = 0; k < 16 - rem; k++)
			printf("   ");
		printf(" ");
		for (int j = len - rem; j < len; j++) {
			uint8_t c = data[j];
			if (c >= 32 && c <= 126)
				printf("%c", c);
			else
				printf(".");
		}
		printf("\r\n");
	}
}

static int cmd_md(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: md <addr> [len]\r\n");
		return 0;
	}

	uint32_t addr = strtoul(argv[1], NULL, 16);
	int len = 64;
	if (argc >= 3)
		len = strtoul(argv[2], NULL, 0);

	if (len <= 0)
		len = 64;
	if (len > 1024)
		len = 1024;

	uint8_t *p = (uint8_t *)addr;
	hexdump(p, len, addr);

	return 0;
}
#endif /* CONFIG_SHELL_CMD_MD */

/* Command table */
extern int cmd_lua(int argc, char **argv);

static const shell_cmd_t g_shell_cmds[] = {
	{ "help", "Show help", cmd_help },
	{ "?", "Show help", cmd_help },
	{ "reboot", "Reboot system", cmd_reboot },
	{ "reset", "Reboot system", cmd_reboot },
	{ "exit", "Exit shell", cmd_exit },

#ifdef CONFIG_SHELL_CMD_FREE
	{ "free", "Show heap info", cmd_free },
#endif
#ifdef CONFIG_SHELL_CMD_TOP
	{ "top", "Show task info", cmd_top },
#endif
#if (configUSE_TRACE_FACILITY == 1) && \
	(configUSE_STATS_FORMATTING_FUNCTIONS == 1)
	{ "ps", "Show task status", cmd_ps },
#endif

#ifdef CONFIG_SHELL_CMD_PRODUCT
	{ "product", "Product information", cmd_product },
#endif
#ifdef CONFIG_SHELL_CMD_NVRAM
	{ "nvram", "NVRAM Config (FlashDB)", cmd_nvram },
#endif
#ifdef CONFIG_CRON
	{ "cron", "Cron job management", cmd_cron },
#endif
#ifdef CONFIG_SHELL_CMD_WGET
	{ "wget", "Download file", cmd_wget },
#endif
#ifdef CONFIG_SHELL_CMD_NTP
	{ "ntp", "NTP client", cmd_ntp },
#endif
#ifdef CONFIG_LWIP_DNS
	{ "dns", "DNS debug tools", cmd_dns },
#endif
#ifdef CONFIG_FILESYSTEM_FATFS
#ifdef CONFIG_LWIP_DNS
	{ "dns", "DNS resolve", cmd_dns },
#endif
#ifdef CONFIG_LWIP_CORE
	{ "mem", "Show LwIP stats", cmd_mem },
#endif
	{ "mount", "Mount filesystem", cmd_mount },
	{ "ls", "List directory", cmd_ls },
	{ "mkdir", "Make directory", cmd_mkdir },
	{ "cat", "Read file", cmd_cat },
	{ "rm", "Remove file", cmd_rm },
	{ "mkfile", "Make file", cmd_mkfile },
#endif
#ifdef CONFIG_USB_SERIAL_GSM
	{ "usbat", "Send AT command to USB modem", cmd_usbat },
#endif
#ifdef CONFIG_FILESYSTEM_LITTLEFS
	{ "lmount", "Mount LittleFS", cmd_lmount },
	{ "lls", "List LittleFS", cmd_lls },
	{ "lmkdir", "Make LittleFS dir", cmd_lmkdir },
	{ "lcat", "Read LittleFS", cmd_lcat },
	{ "lrm", "Remove LittleFS file", cmd_lrm },
	{ "lmkfile", "Make LittleFS file", cmd_lmkfile },
	 // 新增内部 Flash 命令
	{ "ilmount", "Mount LittleFS (internal flash)", cmd_ilmount },
	{ "ills",    "List LittleFS (internal flash)", cmd_ills },
	{ "ilmkdir", "Make LittleFS dir (internal flash)", cmd_ilmkdir },
	{ "ilcat",   "Read LittleFS file (internal flash)", cmd_ilcat },
	{ "ilrm",    "Remove LittleFS file (internal flash)", cmd_ilrm },
	{ "ilmkfile","Make LittleFS file (internal flash)", cmd_ilmkfile },
#endif
#ifdef CONFIG_DRIVER_SD_CARD
	{ "sd", "SD Card debug", cmd_sd },
#endif
#ifdef CONFIG_SHELL_CMD_UPTIME
	{ "uptime", "Show uptime", cmd_uptime },
#endif
#if defined(CONFIG_SHELL_CMD_RTC) && defined(CONFIG_DRIVER_RTC)
	{ "rtc", "RTC control", cmd_rtc },
#endif
#ifdef CONFIG_SHELL_CMD_GPIO
	{ "gpio", "GPIO control", cmd_gpio },
#endif
#if defined(CONFIG_SHELL_CMD_WDT) && defined(CONFIG_DRIVER_WDT)
	{ "wdt", "Watchdog control", cmd_wdt },
#endif
#ifdef CONFIG_SHELL_CMD_FLASH
	{ "flash", "Flash operations", cmd_flash },
#endif
#ifdef CONFIG_DRIVER_SPI_FLASH
	{ "spiflash", "SPI Flash control", cmd_spiflash },
#endif
#if defined(CONFIG_SHELL_CMD_CHIP) && defined(CONFIG_DRIVER_CHIPID)
	{ "chip", "Show chip info", cmd_chip },
#endif
#if defined(CONFIG_SHELL_CMD_SM3) && defined(CONFIG_CRYPTO_SM3)
	{ "sm3", "SM3 hash", cmd_sm3 },
#endif
#ifdef CONFIG_CRYPTO_SM2
	{ "sm2", "SM2 crypto", cmd_sm2 },
#endif
#ifdef CONFIG_CRYPTO_MD5
	{ "md5sum", "MD5 hash", cmd_md5sum },
#endif
#ifdef CONFIG_CRYPTO_SHA256
	{ "sha256sum", "SHA256 hash", cmd_sha256sum },
#endif
#ifdef CONFIG_SHELL_CMD_UNAME
	{ "uname", "Show system info", cmd_uname },
#endif
#if 1
	{ "md", "Memory dump", cmd_md },
#endif
#ifdef CONFIG_SHELL_CMD_IRQ
	{ "irq", "Show IRQ status", cmd_irq },
#endif
#ifdef CONFIG_LWIP_CORE
	{ "ifconfig", "Network interface", cmd_ifconfig },
	{ "ping", "Ping host", cmd_ping },
	{ "netstat", "Network statistics", cmd_netstat },
#ifdef CONFIG_LWIP_IP_ROUTE
	{ "route", "IPv4 static routing", cmd_route },
#endif
#ifdef CONFIG_LWIP_IP6_ROUTE
	{ "route6", "IPv6 static routing", cmd_route6 },
#endif
#ifdef CONFIG_LWIP_NAT
	{ "nat", "IPv4 NAT control", cmd_nat },
#endif
#ifdef CONFIG_LWIP_TCPDUMP_SIMPLE
	{ "tcpdump", "Simple packet dump", cmd_tcpdump },
#endif
#ifdef CONFIG_SHELL_CMD_IPSEC
	{ "ipsec", "IPsec control", cmd_ipsec },
#endif
#ifdef CONFIG_LWIP_DNS
	{ "nslookup", "DNS lookup", cmd_nslookup },
	{ "dns", "Set DNS server", cmd_dns },
#endif
#ifdef CONFIG_LWIP_DHCP
	{ "dhcp", "DHCP control", cmd_dhcp },
#endif
#ifdef CONFIG_APP_DHCP_SERVER
	{ "dhcps", "DHCP server status", cmd_dhcps },
#endif
#endif /* CONFIG_LWIP_CORE */
	{ "clear", "Clear screen", cmd_clear },
#ifdef CONFIG_SHELL_HISTORY
	{ "history", "Show history", cmd_history },
#endif
#ifdef CONFIG_DRIVER_ETH
	{ "phy", "Ethernet PHY control", cmd_phy },
#endif
#ifdef CONFIG_LWIP_IPERF
	{ "iperf", "iPerf benchmark", cmd_iperf },
#endif
#ifdef CONFIG_USB_HOST
	{ "usb", "USB Host Control", cmd_usb_host },
#endif

#ifdef CONFIG_CRON
	{ "cron", "Scheduled Tasks", cmd_cron },
#endif
#ifdef CONFIG_LIB_LUA
	{ "lua", "Lua Interpreter", cmd_lua },
#endif
	{ NULL, NULL, NULL }
};

static int cmd_help(int argc, char **argv)
{
	printf("Available commands:\r\n");
	for (int i = 0; g_shell_cmds[i].cmd != NULL; i++)
		printf("  %-10s - %s\r\n", g_shell_cmds[i].cmd,
		       g_shell_cmds[i].desc);
	return 0;
}

void shell_init(void)
{
	/* Initialize drivers */
#ifdef CONFIG_DRIVER_CHIPID
	chipid_get_info();
#endif
#ifdef CONFIG_DRIVER_RTC
	rtc_init();
#endif
	/* Initialize console: Moved to main.c */
	// console_init();
	/* Note: SPI Flash init moved to shell_task() as it uses vTaskDelay() */
}

void shell_task(void *pvParameters)
{
	int rx_char;
	char cmd_buffer[SHELL_CMD_MAX_LEN];
	uint8_t cmd_pos = 0;
#ifdef CONFIG_SHELL_ANSI
	uint8_t esc_state = 0;
#endif
#ifdef CONFIG_SHELL_HISTORY
	int8_t history_view_idx = -1;
#endif

	printf("\r\nPress any key to enter shell...\r\n");
	// while ((rx_char = console_getc()) == -1) {
	// 	printf(".");
	// 	fflush(stdout);
	// 	/* Yield to other tasks */
	// 	vTaskDelay(1000 / portTICK_PERIOD_MS);
	// }

	printf("\r\n Welcome to OrayOS-Tiny Shell!\r\n");
	printf("  Type 'help' for available commands\r\n");
	printf("\r# ");
	fflush(stdout);

	while (1) {
		if ((rx_char = console_getc()) != -1) {
#ifdef CONFIG_SHELL_ANSI
			/* Handle ANSI escape sequences */
			if (esc_state == 0) {
				if (rx_char == 0x1B) {
					esc_state = 1;
					continue;
				}
			} else if (esc_state == 1) {
				if (rx_char == '[') {
					esc_state = 2;
					continue;
				} else {
					esc_state = 0;
				}
			} else if (esc_state == 2) {
				esc_state = 0;
#ifdef CONFIG_SHELL_HISTORY
				if (rx_char == 'A') { /* UP Arrow */
					if (g_history_count > 0) {
						if (history_view_idx == -1)
							history_view_idx =
								g_history_count -
								1;
						else if (history_view_idx > 0)
							history_view_idx--;

						strcpy(cmd_buffer,
						       g_shell_history
							       [history_view_idx]);
						cmd_pos = strlen(cmd_buffer);
						printf("\033[2K\r# %s",
						       cmd_buffer);
						fflush(stdout);
					}
				} else if (rx_char == 'B') { /* DOWN Arrow */
					if (history_view_idx != -1) {
						if (history_view_idx <
						    g_history_count - 1) {
							history_view_idx++;
							strcpy(cmd_buffer,
							       g_shell_history
								       [history_view_idx]);
							cmd_pos = strlen(
								cmd_buffer);
						} else {
							history_view_idx = -1;
							cmd_buffer[0] = 0;
							cmd_pos = 0;
						}
						printf("\033[2K\r# %s",
						       cmd_buffer);
						fflush(stdout);
					}
				}
#endif /* CONFIG_SHELL_HISTORY */
				continue;
			}
#endif /* CONFIG_SHELL_ANSI */

			/* Handle Backspace */
			if (rx_char == 0x08 || rx_char == 0x7F) {
				if (cmd_pos > 0) {
					cmd_pos--;
					cmd_buffer[cmd_pos] = 0;
					printf("\b \b");
					fflush(stdout);
				}
				continue;
			}

			/* Handle Enter */
			if (rx_char == '\r' || rx_char == '\n') {
				printf("\r\n");
				cmd_buffer[cmd_pos] = 0;
				cmd_pos = 0;

				if (strlen(cmd_buffer) > 0) {
#ifdef CONFIG_SHELL_HISTORY
					shell_add_history(cmd_buffer);
					history_view_idx = -1;
#endif

					/* Parse arguments */
					char *argv[SHELL_MAX_ARGS];
					int argc = 0;
					char *token = strtok(cmd_buffer, " ");

					while (token != NULL &&
					       argc < SHELL_MAX_ARGS) {
						argv[argc++] = token;
						token = strtok(NULL, " ");
					}

					/* Find and execute command */
					if (argc > 0) {
						int found = 0;
						for (int i = 0;
						     g_shell_cmds[i].cmd !=
						     NULL;
						     i++) {
							if (strcmp(argv[0],
								   g_shell_cmds[i]
									   .cmd) ==
							    0) {
								g_shell_cmds[i].handler(
									argc,
									argv);
								found = 1;
								break;
							}
						}
						if (!found)
							printf("Unknown command: %s\r\n",
							       argv[0]);
					}
				}

				printf("\r# ");
				fflush(stdout);
			} else if (rx_char >= ' ' && rx_char <= '~') {
				if (cmd_pos < SHELL_CMD_MAX_LEN - 1) {
					cmd_buffer[cmd_pos++] = rx_char;
					cmd_buffer[cmd_pos] = 0;
					printf("%c", rx_char);
					fflush(stdout);
				}
			}
		}
	}
}

/* Execute a shell command string (for telnetd integration) */
int shell_execute(const char *cmdline)
{
	char buffer[SHELL_CMD_MAX_LEN];
	char *argv[SHELL_MAX_ARGS];
	int argc = 0;
	char *token;

	if (cmdline == NULL || cmdline[0] == '\0')
		return -1;

	/* Copy command to buffer for strtok */
	strncpy(buffer, cmdline, SHELL_CMD_MAX_LEN - 1);
	buffer[SHELL_CMD_MAX_LEN - 1] = '\0';

	/* Parse arguments */
	token = strtok(buffer, " \t\r\n");
	while (token != NULL && argc < SHELL_MAX_ARGS) {
		argv[argc++] = token;
		token = strtok(NULL, " \t\r\n");
	}

	if (argc == 0)
		return -1;

	/* Find and execute command */
	for (int i = 0; g_shell_cmds[i].cmd != NULL; i++) {
		if (strcmp(argv[0], g_shell_cmds[i].cmd) == 0) {
			return g_shell_cmds[i].handler(argc, argv);
		}
	}

	return -2; /* Command not found */
}

/* Get command table for external use */
const shell_cmd_t *shell_get_commands(void)
{
	return g_shell_cmds;
}
