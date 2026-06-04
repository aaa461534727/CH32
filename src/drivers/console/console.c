/* SPDX-License-Identifier: GPL-2.0 */
#include "console.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include <string.h>

#define CONSOLE_MAX_BACKENDS 4
#define CONSOLE_RX_BUF_SIZE 64

static console_write_fn g_console_backends[CONSOLE_MAX_BACKENDS];
static int g_backend_count = 0;
static QueueHandle_t g_console_rx_queue = NULL;
static SemaphoreHandle_t g_console_tx_mutex = NULL;

void console_init(void)
{
	g_console_rx_queue = xQueueCreate(CONSOLE_RX_BUF_SIZE, sizeof(uint8_t));
	g_console_tx_mutex = xSemaphoreCreateMutex();
	g_backend_count = 0;
}

void console_register_backend(console_write_fn write_fn)
{
	if (g_backend_count < CONSOLE_MAX_BACKENDS) {
		g_console_backends[g_backend_count++] = write_fn;
	}
}

void console_write(const char *buf, int len)
{
	int i;
	if (g_console_tx_mutex) {
		xSemaphoreTake(g_console_tx_mutex, portMAX_DELAY);
	}

	for (i = 0; i < g_backend_count; i++) {
		if (g_console_backends[i]) {
			g_console_backends[i](buf, len);
		}
	}

	if (g_console_tx_mutex) {
		xSemaphoreGive(g_console_tx_mutex);
	}
}

void console_putc(char c)
{
	console_write(&c, 1);
}

void console_handle_char_isr(uint8_t c)
{
	BaseType_t xHigherPriorityTaskWoken = pdFALSE;
	if (g_console_rx_queue) {
		xQueueSendFromISR(g_console_rx_queue, &c,
				  &xHigherPriorityTaskWoken);
		portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
	}
}

void console_handle_char(uint8_t c)
{
	if (g_console_rx_queue) {
		xQueueSend(g_console_rx_queue, &c, portMAX_DELAY);
	}
}

int console_getc(void)
{
	uint8_t c;
	if (g_console_rx_queue) {
		if (xQueueReceive(g_console_rx_queue, &c, portMAX_DELAY) ==
		    pdTRUE) {
			return c;
		}
	}
	return -1;
}

int console_available(void)
{
	if (g_console_rx_queue) {
		return uxQueueMessagesWaiting(g_console_rx_queue);
	}
	return 0;
}

int console_has_backends(void)
{
	return (g_backend_count > 0);
}
