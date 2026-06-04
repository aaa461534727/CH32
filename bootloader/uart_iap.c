#include "bootloader.h"

/* Reference IAP Protocol Defines are in bootloader.h */

void uart_send_byte(uint8_t d)
{
	uart_putc((char)d);
}

void uart_iap_loop(void)
{
	uint8_t i, s;
	uint16_t checksum;

	/* Reference UART IAP: 
	   Header: aa 55
	   Body: [Cmd] [Len] [Data...]
	   Tail: [Checksum_Low] [Checksum_High] 55 aa
	*/

	while (1) {
		if (uart_get_byte() != UY_SYNC1)
			continue;
		if (uart_get_byte() != UY_SYNC2)
			continue;

		checksum = 0;
		checksum = 0;
		isp_cmd *isp_cmd_t = (isp_cmd *)ep2_rx_buffer;

		isp_cmd_t->uart.cmd = uart_get_byte();
		checksum += isp_cmd_t->uart.cmd;
		isp_cmd_t->uart.len = uart_get_byte();
		checksum += isp_cmd_t->uart.len;

		uint8_t cmd = isp_cmd_t->uart.cmd;
		uint8_t len = isp_cmd_t->uart.len;

		/* Reference: ERASE and VERIFY read 4 extra bytes for Addr? 
		   Actually, in reference it reads them into other.buf[2..5]
		*/
		if (cmd == CMD_IAP_ERASE || cmd == CMD_IAP_VERIFY) {
			for (i = 0; i < 4; i++) {
				isp_cmd_t->other.buf[2 + i] = uart_get_byte();
				checksum += isp_cmd_t->other.buf[2 + i];
			}
		}

		if (cmd == CMD_IAP_PROM || cmd == CMD_IAP_VERIFY) {
			for (i = 0; i < len; i++) {
				isp_cmd_t->uart.data[i] = uart_get_byte();
				checksum += isp_cmd_t->uart.data[i];
			}
		}

		uint8_t cs_l = uart_get_byte();
		uint8_t cs_h = uart_get_byte();
		if (uart_get_byte() != UY_SYNC2)
			continue;
		if (uart_get_byte() != UY_SYNC1)
			continue;

		if (((uint16_t)cs_l | ((uint16_t)cs_h << 8)) == checksum) {
			s = rec_data_deal();

			uart_send_byte(UY_SYNC1);
			uart_send_byte(UY_SYNC2);
			uart_send_byte(0x00);
			uart_send_byte(s == ERR_ERROR ? 0x01 : 0x00);
			uart_send_byte(0x00);
			uart_send_byte(UY_SYNC2);
			uart_send_byte(UY_SYNC1);

			if (jump_pending) {
				for (volatile int i = 0; i < 10000; i++)
					;
				if (jump_pending == 2) {
					software_reset();
				} else {
					jump_to_app();
				}
			}
		}
	}
}
