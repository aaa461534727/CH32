#include <stdio.h>
#include <string.h>
#include "flash.h"
#include "ch32v30x_flash.h"

/* Flash Constants & Fast Mode Defines from smu_config.c */
#define FLASH_KEY1 ((uint32_t)0x45670123)
#define FLASH_KEY2 ((uint32_t)0xCDEF89AB)

/* Helper to manage Enhance Mode */
static void flash_enhance_mode_disable(void)
{
#ifdef CONFIG_FLASH_ENHANCE_MODE
	FLASH_Enhance_Mode(DISABLE);
#endif
}

static void flash_enhance_mode_enable(void)
{
#ifdef CONFIG_FLASH_ENHANCE_MODE
	FLASH_Enhance_Mode(ENABLE);
#endif
}

int flash_init(void)
{
#ifdef CONFIG_FLASH_ENHANCE_MODE
	printf("[Flash] Enhance mode enabled \n");
	flash_enhance_mode_enable();
#else
	flash_enhance_mode_disable();
#endif

	/* Force Flash Latency to 2 Wait States for high speed clock */
	FLASH_Unlock();
	FLASH->ACTLR = (FLASH->ACTLR & ((uint32_t)0xFFFFFFFC)) | (uint32_t)0x02;

	FLASH_Lock();

	/* No specialized init needed, unlocking happens per-op */
	return 0;
}

int flash_read(uint32_t addr, uint8_t *buf, size_t size)
{
	memcpy(buf, (void *)addr, size);
	return 0;
}


int flash_erase(uint32_t addr, size_t size)
{
	FLASH_Status status;
	int ret;

	flash_enhance_mode_disable();
	FLASH_Unlock();

	status = FLASH_ROM_ERASE(addr, size);

	if (status != FLASH_COMPLETE) {
		printf("Er%d ", status);
		ret = -1;
	} else {
		ret = size;
	}

	FLASH_Lock();
	flash_enhance_mode_enable();

	return ret;
}

int fast_flash_erase(uint32_t addr, size_t size)
{
	FLASH_Status status;
	int ret;

	flash_enhance_mode_disable();
	FLASH_Unlock();

	status = FLASH_ROM_ERASE(addr, size);

	if (status != FLASH_COMPLETE) {
		printf("FastErErr:%d ", status);
		ret = -1;
	} else {
		ret = size;
	}

	FLASH_Lock();
	flash_enhance_mode_enable();

	return ret;
}

int fast_flash_write(uint32_t addr, const uint8_t *buf, size_t size)
{
	FLASH_Status status;
	int ret;

	/* Alignment Check: Address and Size must be multiples of 256 bytes */
	if ((addr % 256 != 0) || (size % 256 != 0)) {
		printf("FastWrAlignErr ");
		return -1;
	}

	flash_enhance_mode_disable();
	FLASH_Unlock();

	/* FLASH_ROM_WRITE takes uint32_t* buffer */
	status = FLASH_ROM_WRITE(addr, (uint32_t *)buf, size);

	if (status != FLASH_COMPLETE) {
		printf("FastWrErr:%d ", status);
		ret = -1;
	} else {
		ret = size;
	}

	FLASH_Lock();
	flash_enhance_mode_enable();

	return ret;
}

int flash_write(uint32_t addr, const uint8_t *buf, size_t size)
{
    if (size == 0) return 0;
    // 检查地址对齐
    if (addr & 0x03) {
        printf("flash_write: unaligned addr 0x%08lx\n", addr);
        return -1;
    }

    uint32_t end_addr = addr + size;
    uint32_t val;
    int ret = size;
    int i = 0;

    flash_enhance_mode_disable();
    FLASH_Unlock();

    while (addr < end_addr) {
        // 构造一个字（不足4字节时填充0xFF）
        val = 0xFFFFFFFF;
        for (int j = 0; j < 4; j++) {
            if (addr + j < end_addr) {
                ((uint8_t*)&val)[j] = buf[i * 4 + j];
            }
        }
        if (FLASH_ProgramWord(addr, val) != FLASH_COMPLETE) {
            ret = -1;
            break;
        }
        // 验证
        if (*(volatile uint32_t*)addr != val) {
            ret = -1;
            break;
        }
        addr += 4;
        i++;
    }

    FLASH_Lock();
    flash_enhance_mode_enable();
    return ret;
}

const char *flash_get_sram_desc(uint8_t mode)
{
	switch (mode) {
#ifdef CONFIG_CPU_ARCH_V4F
	case 0: /* 000 */
	case 1: /* 001 */
	case 2: /* 010 */
	case 3: /* 011 */
		return "192KB Code + 128KB RAM";
	case 4: /* 100 */
	case 5: /* 101 */
		return "256KB Code + 64KB RAM";
	case 6: /* 110 */
		return "128KB Code + 192KB RAM";
	case 7: /* 111 */
		return "288KB Code + 32KB RAM";
#else
	case 0: /* 000 */
	case 1: /* 001 */
		return "128KB Code + 64KB RAM";
	case 2: /* 010 */
	case 3: /* 011 */
		return "144KB Code + 48KB RAM";
	case 4: /* 100 */
	case 5: /* 101 */
	case 6: /* 110 */
	case 7: /* 111 */
		return "160KB Code + 32KB RAM";
#endif
	default:
		break;
	}
	return "Unknown";
}

void flash_show_info(void)
{
	uint32_t obr = FLASH->OBR;
	printf("FLASH_OBR: 0x%08lX\r\n", obr);
	printf("  RDPRT:      %s\r\n",
	       (obr & (1 << 1)) ? "Active" : "Inactive");
	printf("  IWDG_SW:    %s\r\n",
	       (obr & (1 << 2)) ? "Software" : "Hardware");
	printf("  STDBY_RST:  %s\r\n", (obr & (1 << 4)) ? "No Reset" : "Reset");

	// Use OB->USER directly
	uint8_t mode = (OB->USER >> 5) & 0x07;
	printf("  RAM_CODE:   0x%x (%s)\r\n", mode, flash_get_sram_desc(mode));
}

void flash_set_ram_split(uint8_t mode)
{
	/* Unlock Flash */
	FLASH_Unlock();

	/* Read Current Option Byte */
	(void)FLASH->OBR;

	/* Save Current Settings */
	uint16_t rdpr = OB->RDPR;
	uint16_t data0 = OB->Data0;
	uint16_t data1 = OB->Data1;
	uint16_t wrpr0 = OB->WRPR0;
	uint16_t wrpr1 = OB->WRPR1;
	uint16_t wrpr2 = OB->WRPR2;
	uint16_t wrpr3 = OB->WRPR3;

	/* Modify User Byte */
	uint16_t user = OB->USER;

	/* Clear Bits [7:5] */
	user &= 0x1F;
	/* Set New Mode */
	user |= (mode << 5);

	/* Erase Option Bytes */
	FLASH_EraseOptionBytes();

	/* Program Option Bytes */
	/* Restore RDPR immediately to prevent accidental unprotect if it was
     protected? Actually FLASH_EraseOptionBytes enables ReadOutProtection if it
     fails? Standard procedure is Erase -> Program.
  */

	/* We must reprogram ALL option bytes */
	/*
     Program Option Byte Data:
     This function programs the Option Byte Data.
  */
	FLASH_ProgramOptionByteData(0x1FFFF800, rdpr); /* RDPR */
	FLASH_ProgramOptionByteData(0x1FFFF802, user); /* USER */
	FLASH_ProgramOptionByteData(0x1FFFF804, data0); /* Data0 */
	FLASH_ProgramOptionByteData(0x1FFFF806, data1); /* Data1 */
	FLASH_ProgramOptionByteData(0x1FFFF808, wrpr0); /* WRPR0 */
	FLASH_ProgramOptionByteData(0x1FFFF80A, wrpr1); /* WRPR1 */
	FLASH_ProgramOptionByteData(0x1FFFF80C, wrpr2); /* WRPR2 */
	FLASH_ProgramOptionByteData(0x1FFFF80E, wrpr3); /* WRPR3 */

	/* Lock Flash */
	FLASH_Lock();

	printf("RAM Split Configured to Mode %d. Please Reset.\r\n", mode);
}

uint8_t flash_get_protection_status(void)
{
	/* Check if Readout Protection is already enabled */
	FlagStatus status = FLASH_GetReadOutProtectionStatus();

	if (status != SET) {
		printf("Flash Protection: Disabled\r\n");
	} else {
		printf("Flash Protection: Enabled\r\n");
		return 1;
	}

	return 0;
}

void flash_read_protect(int enable)
{
}
