#include "bootloader.h"

void flash_unlock(void)
{
	if (FLASH_CTLR & FLASH_LOCK) {
		FLASH_KEYR = FLASH_KEY1;
		FLASH_KEYR = FLASH_KEY2;
	}
}

void flash_lock(void)
{
	FLASH_CTLR |= FLASH_LOCK;
}

void flash_unlock_fast(void)
{
	flash_unlock();
	FLASH_MODEKEYR = FLASH_KEY1;
	FLASH_MODEKEYR = FLASH_KEY2;
}

void flash_lock_fast(void)
{
	FLASH_CTLR |= FLASH_FLOCK;
}

void flash_program_page_fast(uint32_t addr, uint32_t *buf)
{
	uint8_t size = 64; /* 256 bytes = 64 * 4 */

	addr &= 0xFFFFFF00;

	FLASH_CTLR |= FLASH_FTPG;
	while (FLASH_STATR & FLASH_BSY)
		;
	while (FLASH_STATR & FLASH_WR_BSY)
		;

	while (size) {
		*(volatile uint32_t *)(uintptr_t)addr = *buf;
		addr += 4;
		buf += 1;
		size -= 1;
		while (FLASH_STATR & FLASH_WR_BSY)
			;
	}

	FLASH_CTLR |= FLASH_PGSTRT;
	while (FLASH_STATR & FLASH_BSY)
		;
	FLASH_CTLR &= ~FLASH_FTPG;
}

void flash_erase_page(uint32_t addr)
{
	while (FLASH_STATR & FLASH_BSY)
		;
	FLASH_CTLR |= FLASH_PER;
	FLASH_ADDR = addr;
	FLASH_CTLR |= FLASH_STRT;
	while (FLASH_STATR & FLASH_BSY)
		;
	FLASH_CTLR &= ~FLASH_PER;
}

void flash_erase_page_fast(uint32_t addr)
{
	addr &= 0xFFFFFF00;
	while (FLASH_STATR & FLASH_BSY)
		;
	FLASH_CTLR |= FLASH_FTER;
	FLASH_ADDR = addr;
	FLASH_CTLR |= FLASH_STRT;
	while (FLASH_STATR & FLASH_BSY)
		;
	FLASH_CTLR &= ~FLASH_FTER;
}

void flash_write_word(uint32_t addr, uint32_t data)
{
	while (FLASH_STATR & FLASH_BSY)
		;
	FLASH_CTLR |= FLASH_PG;

	/* CH32V307 standard prog is indeed 16-bit at a time usually */
	volatile uint16_t *p = (volatile uint16_t *)(uintptr_t)addr;

	*p = (uint16_t)data;
	while (FLASH_STATR & FLASH_BSY)
		;

	*(p + 1) = (uint16_t)(data >> 16);
	while (FLASH_STATR & FLASH_BSY)
		;

	FLASH_CTLR &= ~FLASH_PG;
}
