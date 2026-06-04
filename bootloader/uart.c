#include "bootloader.h"

/* UART Functions */
void uart_init(uint32_t baud_rate)
{
	/* Enable GPIOA and USART1 Clock (Done in hw_init, but safe to redo) */
	RCC_APB2PCENR |= RCC_IOPAEN | RCC_USART1EN;

	/* PA9 (TX) = AF_PP (0xB), PA10 (RX) = IN_FLOAT (0x4) */
	/* CNF=10, MODE=11 => 1011 = B */
	/* CNF=01, MODE=00 => 0100 = 4 */
	GPIOA_CFGHR = (GPIOA_CFGHR & ~0xFF0) | 0x4B0;

	/* Baud Rate Calculation: CPU_FREQ / baud_rate */
	/* Note: CH32V30x BRR = f_PCLK2 / baud */
	/* Since our PCLK2 is CPU_FREQ: */
	USART1_BRR = CPU_FREQ / baud_rate;

	/* Enable UE, TE, RE */
	USART1_CTLR1 = USART_UE | USART_TE | USART_RE;
}

void uart_putc(char c)
{
	while (!(USART1_STATR & USART_TXE))
		; /* TXE */
	USART1_DATAR = c;
}

void uart_puts(const char *s)
{
	while (*s)
		uart_putc(*s++);
}

int uart_getc_timeout(uint32_t timeout)
{
	while (timeout--) {
		if (USART1_STATR & USART_RXNE)
			return USART1_DATAR & 0xFF;
		/* Simple delay */
		__asm__ volatile("nop");
	}
	return -1;
}

uint8_t uart_get_byte(void)
{
	while (!(USART1_STATR & USART_RXNE))
		;
	return (uint8_t)(USART1_DATAR & 0xFF);
}

void uart_print_hex(uint32_t v)
{
	const char *hex = "0123456789ABCDEF";
	for (int i = 28; i >= 0; i -= 4) {
		uart_putc(hex[(v >> i) & 0xF]);
	}
}

void uart_print_dec(uint32_t v)
{
	char buf[12];
	int i = 0;
	if (v == 0) {
		uart_putc('0');
		return;
	}
	while (v > 0) {
		buf[i++] = (v % 10) + '0';
		v /= 10;
	}
	while (i > 0) {
		uart_putc(buf[--i]);
	}
}
