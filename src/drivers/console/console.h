/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __CONSOLE_H
#define __CONSOLE_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "semphr.h"

/* Console output backend function type */
typedef void (*console_write_fn)(const char *str, int len);

/* Initialize console driver */
void console_init(void);

/* Register an output backend */
void console_register_backend(console_write_fn write_fn);

/* Write data to all registered backends */
void console_write(const char *buf, int len);

/* Write a single char to all registered backends */
void console_putc(char c);

/* Push data to console input queue (called by drivers from ISR) */
void console_handle_char_isr(uint8_t c);

/* Push data to console input queue (thread-safe, blocking) */
void console_handle_char(uint8_t c);

/* Read character from console input queue (blocking) */
int console_getc(void);

/* Check if input is available */
int console_available(void);

/* Set custom prefix/suffix for newlines (e.g. \r\n handling) - Optional */
void console_set_crlf_mode(int enable);

/* Check if any backends are registered */
int console_has_backends(void);

#endif /* __CONSOLE_H */
