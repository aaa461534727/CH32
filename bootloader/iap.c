#include "bootloader.h"

/* IAP State - From Reference */
/* IAP State - From Reference */
/* IAP State - From Reference */
uint32_t program_addr = APP_BASE;
uint32_t verify_addr = APP_BASE;
uint8_t verify_star_flag = 0;
uint8_t fast_program_buf[FLASH_PAGE_SIZE + 134] __attribute__((aligned(4)));
uint16_t code_len = 0;
uint8_t jump_pending = 0;

uint8_t ep2_rx_buffer[64 + 4] __attribute__((aligned(4)));

uint8_t rec_data_deal(void)
{
	uint8_t i, s, len;
	isp_cmd *isp_cmd_t = (isp_cmd *)ep2_rx_buffer;

	len = isp_cmd_t->other.buf[1];

	switch (isp_cmd_t->other.buf[0]) {
	case CMD_IAP_ERASE:
		flash_unlock_fast();
		s = ERR_SUCCESS;
		break;

	case CMD_IAP_PROM:
		for (i = 0; i < len; i++) {
			fast_program_buf[code_len + i] =
				isp_cmd_t->program.data[i];
		}
		code_len += len;
		if (code_len >= FLASH_PAGE_SIZE) {
			flash_unlock_fast();
			flash_erase_page_fast(program_addr);
			flash_program_page_fast(program_addr,
						(uint32_t *)fast_program_buf);
			code_len -= FLASH_PAGE_SIZE;
			for (i = 0; i < code_len; i++) {
				fast_program_buf[i] =
					fast_program_buf[FLASH_PAGE_SIZE + i];
			}
			program_addr += FLASH_PAGE_SIZE;
		}
		s = ERR_SUCCESS;
		break;

	case CMD_IAP_VERIFY:
		if (verify_star_flag == 0) {
			verify_star_flag = 1;
			if (code_len != 0) {
				for (i = 0; i < (FLASH_PAGE_SIZE - code_len);
				     i++) {
					fast_program_buf[code_len + i] = 0xff;
				}
				flash_unlock_fast();
				flash_erase_page_fast(program_addr);
				flash_program_page_fast(
					program_addr,
					(uint32_t *)fast_program_buf);
				code_len = 0;
			}
		}
		s = ERR_SUCCESS;
		for (i = 0; i < len; i++) {
			if (isp_cmd_t->verify.data[i] !=
			    *(uint8_t *)(uintptr_t)(verify_addr + i)) {
				s = ERR_ERROR;
				break;
			}
		}
		verify_addr += len;
		break;

	case CMD_IAP_END:
		verify_star_flag = 0;
		if (program_addr <= APP_BASE) {
			/* If we were writing below or at APP_BASE, it's a Bootloader update */
			jump_pending = 2; /* System Reset */
		} else {
			jump_pending = 1; /* Jump to App */
		}
		program_addr = APP_BASE;
		verify_addr = APP_BASE;
		s = ERR_End;
		flash_lock();
		break;

	case CMD_JUMP_IAP:
		s = ERR_SUCCESS;
		break;

	default:
		s = ERR_ERROR;
		break;
	}

	return s;
}
