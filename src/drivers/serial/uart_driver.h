/* SPDX-License-Identifier: Apache-2.0 */
/*
 * UART Driver for CH32V307
 *
 * Copyright (c) 2024 OrayOS
 */

#ifndef __UART_DRIVER_H__
#define __UART_DRIVER_H__

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"

/**
 * @brief  Initialize UART1 for shell communication
 *         Configures TX (PA9) and RX (PA10), enables RX interrupt
 * @param  baudrate: UART baud rate (e.g., 115200)
 * @retval None
 */
void uart1_init(uint32_t baudrate);

/**
 * @brief  Send a single character via UART1
 * @param  ch: Character to send
 * @retval None
 */
void uart1_putchar(uint8_t ch);

/**
 * @brief  Send a string via UART1
 * @param  str: Null-terminated string to send
 * @retval None
 */
void uart1_puts(const char *str);

/**
 * @brief  Check if UART1 has received data
 * @retval 1 if data available, 0 otherwise
 */
int uart1_available(void);

/**
 * @brief  Get received character from UART1 (non-blocking)
 * @retval Received character, or -1 if no data
 */
int uart1_getchar(void);

/* UART2 RX queue for ser2net */
extern QueueHandle_t g_uart2_rx_queue;

/**
 * @brief  Initialize UART2 for ser2net
 *         Configures TX (PA2) and RX (PA3), enables RX interrupt
 * @param  baudrate: UART baud rate (e.g., 115200)
 * @retval None
 */
void uart2_init(uint32_t baudrate);

/**
 * @brief  Send a single character via UART2
 * @param  ch: Character to send
 * @retval None
 */
void uart2_putchar(uint8_t ch);

/**
 * @brief  Send a string via UART2
 * @param  str: Null-terminated string to send
 * @retval None
 */
void uart2_puts(const char *str);

/**
 * @brief  Check if UART2 has received data
 * @retval 1 if data available, 0 otherwise
 */
int uart2_available(void);

/**
 * @brief  Get received character from UART2 (non-blocking)
 * @retval Received character, or -1 if no data
 */
int uart2_getchar(void);

/* UART3 RX queue for DTU (Optional) */
extern QueueHandle_t g_uart3_rx_queue;

/**
 * @brief  Initialize UART3 for DTU
 *         Configures TX (PB10) and RX (PB11), enables RX interrupt
 * @param  baudrate: UART baud rate (e.g., 9600 for GPS)
 * @retval None
 */
void uart3_init(uint32_t baudrate);

/**
 * @brief  Send a single character via UART3
 * @param  ch: Character to send
 * @retval None
 */
void uart3_putchar(uint8_t ch);

/**
 * @brief  Get received character from UART3 (non-blocking)
 * @retval Received character, or -1 if no data
 */
int uart3_getchar(void);

#endif /* __UART_DRIVER_H__ */
