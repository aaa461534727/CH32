#include "bootloader.h"

#define BOOTLOADER_MENU_TIMEOUT 1

/* FLASH Option Byte Control */
#define FLASH_OPTPG    (1 << 4)
#define FLASH_OPTER    (1 << 5)

#define OB_BASE        0x1FFFF800

#define OB_CFG        (*(volatile uint16_t *)(OB_BASE + 0x02))
#define OB_DATA0_DATA1 (*(volatile uint16_t *)(OB_BASE + 0x04))
#define OB_WRP0_WRP1   (*(volatile uint32_t *)(OB_BASE + 0x08))

/* 系统复位寄存器 */
#define PFIC_CFGR      (*(volatile uint32_t *)0xE000ED10)
#define PFIC_KEY3       0xBEEF0000
#define PFIC_RESETSYS   (1 << 7)
/* 等待 FLASH 空闲 */
void flash_wait_busy(void)
{
    while (FLASH_STATR & FLASH_BSY);
}

/* 解锁 Option Bytes */
void option_bytes_unlock(void)
{
    /* 先解锁 FLASH */
    if (FLASH_CTLR & FLASH_LOCK) {
        FLASH_KEYR = FLASH_KEY1;
        FLASH_KEYR = FLASH_KEY2;
    }

    /* 解锁 Option Bytes */
    FLASH_OBKEYR = FLASH_KEY1;
    FLASH_OBKEYR = FLASH_KEY2;
}

/* 锁定 FLASH */
void option_bytes_lock(void)
{
    FLASH_CTLR |= FLASH_LOCK;
}

/* 设置 110 模式：128KB FLASH + 192KB SRAM */
void ch32v317_set_mode_110(void)
{
    uart_puts("\r\n[OB] Unlocking Option Bytes...\r\n");

    option_bytes_unlock();

    flash_wait_busy();

    uart_puts("[OB] Erasing Option Bytes...\r\n");

    FLASH_CTLR |= FLASH_OPTER;
    FLASH_CTLR |= FLASH_STRT;

    flash_wait_busy();

    FLASH_CTLR &= ~FLASH_OPTER;

    uart_puts("[OB] Programming CFG...\r\n");

    FLASH_CTLR |= FLASH_OPTPG;

    /* 写入 0x20DF */
    OB_CFG = 0x20DF;

    flash_wait_busy();

	/* 清除写保护 */
	OB_WRP0_WRP1 = 0x00000000;
	flash_wait_busy();

    FLASH_CTLR &= ~FLASH_OPTPG;

    option_bytes_lock();

    uart_puts("[OB] Done! Resetting...\r\n");

    systick_wait_ms(100);

    PFIC_CFGR = PFIC_KEY3 | PFIC_RESETSYS;

    while (1);
}
int is_mode_110(void)
{
    uint16_t cfg = OB_CFG;

    uart_puts("[OB] CFG=");
    uart_print_hex(cfg);
    uart_puts("\r\n");

    /* 你的目标模式 */
    return (cfg == 0x20DF);
}
int main(void)
{
	hw_init();
	uart_init(115200);

	hw_key_led_init();
	hw_set_led(1); /* Booting - LED ON */
	uart_puts("\r\n===OrayOS-TinyBoot===\r\n");
	// 进入 Bootloader Menu 之前
	if (!is_mode_110()) {
		uart_puts("[OB] Option Bytes not 110, setting...\r\n");
		ch32v317_set_mode_110();
	}
	// uart_puts("\r\nSPL:Jump SRAM\r\n");
	// uart_puts("Ver: 1.0.1\r\n");
	// uart_puts("ChipID: 0x");
	// uart_print_hex(get_chip_id());
	// uart_puts("\r\nFlash: ");
	// uart_print_dec(get_flash_size() / 1024);
	// uart_puts("KB CodeFlash\r\nSRAM: ");
	// uart_print_dec(get_sram_size() / 1024);
	uart_puts("KB Detected\r\n");
	uart_puts("\r\n>>>>>>>>Boot-Menu<<<<<<<<\r\n");
	uart_puts("1. Boot OrayOS (default) \r\n");
	uart_puts("2. UART IAP Mode\r\n");
#ifdef ENABLE_USB
	uart_puts("3. USB IAP Mode\r\n");
#endif
	uart_puts("4. Erase User Flash\r\n");
	uart_puts("5. Update Bootloader (UART)\r\n");
	uart_puts("> ");

	int c = -1;
	for (int i = BOOTLOADER_MENU_TIMEOUT; i > 0; i--) {
		uart_puts("Booting in ");
		uart_putc(i + '0');
		uart_puts(" Sec \r");

		/* Wait 1 second, checking UART every 10ms */
		for (int j = 0; j < 100; j++) {
			systick_wait_ms(10);
			if (USART1_STATR & USART_RXNE) {
				c = USART1_DATAR;
				break;
			}
		}
		if (c != -1)
			break;
	}
	uart_puts("\r\n");

	if (c == '2') {
		uart_puts("\r\nUART Mode\r\n");
		uart_iap_loop();
	} else if (c == '3') {
#ifdef ENABLE_USB
		uart_puts("\r\nUSB Mode\r\n");
		usb_init();
		usb_reset();
		while (1) {
			usb_poll();
		}
#endif
	} else if (c == '4') {
		uart_puts("\r\nErasing Flash...");
		flash_unlock();
		for (uint32_t addr = APP_BASE; addr < FLASH_END; addr += 4096) {
			flash_erase_page(addr);
			if ((addr & 0xFFFF) == 0) {
				uart_putc('.');
			}
		}
		flash_lock();
		uart_puts(" Done!\r\n");
	} else if (c == '5') {
		uart_puts("\r\nBootloader Update Mode (UART)\r\n");
		program_addr = 0x08000000;
		verify_addr = 0x08000000;
		uart_iap_loop();
	} else {
		// Boot
	}

	uart_puts("\r\nBooting...\r\n");
	jump_to_app();
	return 0;
}
