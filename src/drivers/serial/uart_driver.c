/* SPDX-License-Identifier: Apache-2.0 */
/*
 * UART Driver for CH32V307
 *
 * Copyright (c) 2024 OrayOS
 */

#include "uart_driver.h"
#include "console.h"
#include "ch32v30x.h"
#include "ch32v30x_gpio.h"
#include "ch32v30x_usart.h"
#include "ch32v30x_rcc.h"
#include "ch32v30x_misc.h"

#include "FreeRTOS.h"
#include "queue.h"

/* UART RX queues */

QueueHandle_t g_uart2_rx_queue = NULL;
QueueHandle_t g_uart3_rx_queue = NULL;

/**
 * @brief  USART1 interrupt handler
 */
void USART1_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
void USART1_IRQHandler(void)
{
	/* DEBUG: Toggle PA0 on Interrupt */
	if (GPIOA->OUTDR & GPIO_Pin_0)
		GPIOA->BCR = GPIO_Pin_0;
	else
		GPIOA->BSHR = GPIO_Pin_0;

	if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET) {
		uint8_t ch = USART_ReceiveData(USART1);
		console_handle_char_isr(ch);
	}
}

/**
 * @brief  USART2 interrupt handler
 */
void USART2_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
void USART2_IRQHandler(void)
{
	if (USART_GetITStatus(USART2, USART_IT_RXNE) != RESET) {
		uint8_t ch = USART_ReceiveData(USART2);
		BaseType_t xHigherPriorityTaskWoken = pdFALSE;

		if (g_uart2_rx_queue != NULL) {
			xQueueSendFromISR(g_uart2_rx_queue, &ch,
					  &xHigherPriorityTaskWoken);
			portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
		}
	}
}

static void uart1_console_write(const char *buf, int len);

/**
 * @brief  Initialize UART1 for shell communication
 */
void uart1_init(uint32_t baudrate)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	/* Join console */
	console_register_backend(uart1_console_write);

	/* Enable clocks */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1,
			       ENABLE);

	/* Configure PA9 as USART1 TX (alternate function push-pull) */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* Configure PA10 as USART1 RX (input pull-up) */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* Disable USART1 to reconfigure */
	USART_Cmd(USART1, DISABLE);

	/* Configure USART1 */
	USART_InitStructure.USART_BaudRate = baudrate;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl =
		USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_Init(USART1, &USART_InitStructure);

	/* Enable USART1 */
	USART_Cmd(USART1, ENABLE);

	/* Enable USART1 RX interrupt */
	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

	/* Configure NVIC for USART1 */
	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
}

/**
 * @brief  Initialize UART2 for ser2net
 */
void uart2_init(uint32_t baudrate)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	/* Create RX queue */
	if (g_uart2_rx_queue == NULL) {
		g_uart2_rx_queue = xQueueCreate(64, sizeof(uint8_t));
	}

	/* Enable clocks */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);

	/* Configure PA2 as USART2 TX (alternate function push-pull) */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* Configure PA3 as USART2 RX (input floating) */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* Disable USART2 to reconfigure */
	USART_Cmd(USART2, DISABLE);

	/* Configure USART2 */
	USART_InitStructure.USART_BaudRate = baudrate;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl =
		USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_Init(USART2, &USART_InitStructure);

	/* Enable USART2 */
	USART_Cmd(USART2, ENABLE);

	/* Enable USART2 RX interrupt */
	USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);

	/* Configure NVIC for USART2 */
	NVIC_InitStructure.NVIC_IRQChannel = USART2_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
}

/**
 * @brief  Send a single character via UART1
 */
/**
 * @brief  Send a single character via UART1
 */
void uart1_putchar(uint8_t ch)
{
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
		;
	USART_SendData(USART1, ch);
}

static void uart1_console_write(const char *buf, int len)
{
	for (int i = 0; i < len; i++) {
		if (buf[i] == '\n') {
			uart1_putchar('\r');
		}
		uart1_putchar(buf[i]);
	}
}

/**
 * @brief  Send a single character via UART2
 */
void uart2_putchar(uint8_t ch)
{
	while (USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET)
		;
	USART_SendData(USART2, ch);
}

/**
 * @brief  Send a string via UART1
 */
void uart1_puts(const char *str)
{
	while (*str) {
		uart1_putchar(*str++);
	}
}

/**
 * @brief  Send a string via UART2
 */
void uart2_puts(const char *str)
{
	while (*str) {
		uart2_putchar(*str++);
	}
}

/**
 * @brief  Check if UART1 has received data
 */
int uart1_available(void)
{
	/* UART1 uses console queue, so this is unused */
	return 0;
}

/**
 * @brief  Check if UART2 has received data
 */
int uart2_available(void)
{
	if (g_uart2_rx_queue == NULL)
		return 0;
	return uxQueueMessagesWaiting(g_uart2_rx_queue) > 0;
}

/**
 * @brief  Get received character from UART1 (non-blocking)
 */
int uart1_getchar(void)
{
	/* UART1 uses console queue, direct access is not supported */
	return -1;
	return -1;
}

/**
 * @brief  Get received character from UART2 (non-blocking)
 */
int uart2_getchar(void)
{
	uint8_t ch;
	if (g_uart2_rx_queue == NULL)
		return -1;
	if (xQueueReceive(g_uart2_rx_queue, &ch, 0) == pdTRUE) {
		return ch;
	}
	return -1;
}

/* --- UART3 Support --- */

/**
 * @brief  USART3 interrupt handler
 */
void USART3_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
void USART3_IRQHandler(void)
{
	if (USART_GetITStatus(USART3, USART_IT_RXNE) != RESET) {
		uint8_t ch = USART_ReceiveData(USART3);
		BaseType_t xHigherPriorityTaskWoken = pdFALSE;

		if (g_uart3_rx_queue != NULL) {
			xQueueSendFromISR(g_uart3_rx_queue, &ch,
					  &xHigherPriorityTaskWoken);
			portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
		}
	}
}

/**
 * @brief  Initialize UART3 for DTU
 *         TX: PB10, RX: PB11
 */
void uart3_init(uint32_t baudrate)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	/* Create RX queue */
	if (g_uart3_rx_queue == NULL) {
		g_uart3_rx_queue = xQueueCreate(64, sizeof(uint8_t));
	}

	/* Enable clocks */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

	/* Configure PB10 as USART3 TX (alternate function push-pull) */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* Configure PB11 as USART3 RX (input floating) */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* Disable USART3 to reconfigure */
	USART_Cmd(USART3, DISABLE);

	/* Configure USART3 */
	USART_InitStructure.USART_BaudRate = baudrate;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl =
		USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_Init(USART3, &USART_InitStructure);

	/* Enable USART3 */
	USART_Cmd(USART3, ENABLE);

	/* Enable USART3 RX interrupt */
	USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);

	/* Configure NVIC for USART3 */
	NVIC_InitStructure.NVIC_IRQChannel = USART3_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
}

void uart3_putchar(uint8_t ch)
{
	while (USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET)
		;
	USART_SendData(USART3, ch);
}

int uart3_getchar(void)
{
	uint8_t ch;
	if (g_uart3_rx_queue == NULL)
		return -1;
	if (xQueueReceive(g_uart3_rx_queue, &ch, 0) == pdTRUE) {
		return ch;
	}
	return -1;
}
