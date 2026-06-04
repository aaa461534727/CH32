/* SPDX-License-Identifier: Apache-2.0 */
/*
 * SPI NOR Flash Driver for CH32V307
 * Supports SFDP auto-detection, fallback to W25Q32 commands
 *
 * Hardware: SPI1
 *   - CS:  Configurable via Kconfig (default PA4)
 *   - PA5: SCK
 *   - PA6: MISO
 *   - PA7: MOSI
 *
 * Copyright (c) 2024 OrayOS
 */

#include "spi_flash.h"
#include "ch32v30x.h"
#include "ch32v30x_gpio.h"
#include "ch32v30x_spi.h"
#include "ch32v30x_rcc.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

/*
 * CS Pin Configuration from Kconfig
 */
#if defined(CONFIG_SPI_FLASH_CS_PORT_A)
#define SPI_FLASH_CS_PORT           GPIOA
#define SPI_FLASH_CS_RCC            RCC_APB2Periph_GPIOA
#elif defined(CONFIG_SPI_FLASH_CS_PORT_B)
#define SPI_FLASH_CS_PORT           GPIOB
#define SPI_FLASH_CS_RCC            RCC_APB2Periph_GPIOB
#elif defined(CONFIG_SPI_FLASH_CS_PORT_C)
#define SPI_FLASH_CS_PORT           GPIOC
#define SPI_FLASH_CS_RCC            RCC_APB2Periph_GPIOC
#elif defined(CONFIG_SPI_FLASH_CS_PORT_D)
#define SPI_FLASH_CS_PORT           GPIOD
#define SPI_FLASH_CS_RCC            RCC_APB2Periph_GPIOD
#elif defined(CONFIG_SPI_FLASH_CS_PORT_E)
#define SPI_FLASH_CS_PORT           GPIOE
#define SPI_FLASH_CS_RCC            RCC_APB2Periph_GPIOE
#else
/* Default to GPIOA */
#define SPI_FLASH_CS_PORT           GPIOA
#define SPI_FLASH_CS_RCC            RCC_APB2Periph_GPIOA
#endif

#ifdef CONFIG_SPI_FLASH_CS_PIN
#define SPI_FLASH_CS_PIN            (1 << CONFIG_SPI_FLASH_CS_PIN)
#else
#define SPI_FLASH_CS_PIN            GPIO_Pin_4
#endif

#ifdef CONFIG_SPI_FLASH_CS_ACTIVE_LOW
#define SPI_FLASH_CS_LOW()          GPIO_ResetBits(SPI_FLASH_CS_PORT, SPI_FLASH_CS_PIN)
#define SPI_FLASH_CS_HIGH()         GPIO_SetBits(SPI_FLASH_CS_PORT, SPI_FLASH_CS_PIN)
#else
#define SPI_FLASH_CS_LOW()          GPIO_SetBits(SPI_FLASH_CS_PORT, SPI_FLASH_CS_PIN)
#define SPI_FLASH_CS_HIGH()         GPIO_ResetBits(SPI_FLASH_CS_PORT, SPI_FLASH_CS_PIN)
#endif

/*
 * Default parameters for W25Q32 (when SFDP not supported)
 */
#define W25Q32_CAPACITY             (4 * 1024 * 1024)   /* 4MB = 32Mbit */
#define W25Q32_SECTOR_SIZE          (4 * 1024)          /* 4KB */
#define W25Q32_PAGE_SIZE            256

/*
 * SFDP Parameter Header offsets
 */
#define SFDP_HEADER_SIGNATURE       0x00
#define SFDP_HEADER_MINOR_REV       0x04
#define SFDP_HEADER_MAJOR_REV       0x05
#define SFDP_HEADER_NPH             0x06    /* Number of Parameter Headers - 1 */

/*
 * SFDP Basic Flash Parameter Table (BFPT) - JEDEC ID 0xFF00
 */
#define SFDP_BFPT_DWORD1            0x00
#define SFDP_BFPT_DWORD2            0x04
#define SFDP_BFPT_DWORD8            0x1C    /* Flash Memory Density */

/*
 * Global flash info
 */
static spi_flash_info_t g_flash_info;
static uint8_t g_flash_initialized = 0;

/*
 * Low-level SPI operations
 */
static uint8_t spi_transfer_byte(uint8_t data)
{
	uint16_t timeout = 1000;

	while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) == RESET) {
		if (--timeout == 0)
			return 0xFF;
	}

	SPI_I2S_SendData(SPI1, data);
	timeout = 1000;

	while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_RXNE) == RESET) {
		if (--timeout == 0)
			return 0xFF;
	}

	return SPI_I2S_ReceiveData(SPI1);
}

static void spi_write_byte(uint8_t data)
{
	spi_transfer_byte(data);
}

static uint8_t spi_read_byte(void)
{
	return spi_transfer_byte(0xFF);
}

/*
 * Send address (3 or 4 bytes depending on flash capacity)
 */
static void spi_send_address(uint32_t addr)
{
	if (g_flash_info.addr_width == 4) {
		spi_write_byte((addr >> 24) & 0xFF);
	}
	spi_write_byte((addr >> 16) & 0xFF);
	spi_write_byte((addr >> 8) & 0xFF);
	spi_write_byte(addr & 0xFF);
}

/*
 * Hardware initialization
 */
static void spi_flash_hw_init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	SPI_InitTypeDef SPI_InitStructure;

	/* Enable clocks for SPI1 and GPIOA (SCK/MISO/MOSI) */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_SPI1, ENABLE);

	/* Enable clock for CS GPIO port (may be different from GPIOA) */
	RCC_APB2PeriphClockCmd(SPI_FLASH_CS_RCC, ENABLE);

	/* CS pin as GPIO output */
	GPIO_InitStructure.GPIO_Pin = SPI_FLASH_CS_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(SPI_FLASH_CS_PORT, &GPIO_InitStructure);
	SPI_FLASH_CS_HIGH();  /* Deselect flash */

	/* SCK - PA5 */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_5;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* MISO - PA6 */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* MOSI - PA7 */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* SPI1 configuration */
	SPI_InitStructure.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
	SPI_InitStructure.SPI_Mode = SPI_Mode_Master;
	SPI_InitStructure.SPI_DataSize = SPI_DataSize_8b;
	SPI_InitStructure.SPI_CPOL = SPI_CPOL_High;
	SPI_InitStructure.SPI_CPHA = SPI_CPHA_2Edge;
	SPI_InitStructure.SPI_NSS = SPI_NSS_Soft;
	SPI_InitStructure.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_8;
	SPI_InitStructure.SPI_FirstBit = SPI_FirstBit_MSB;
	SPI_InitStructure.SPI_CRCPolynomial = 7;

	SPI_Init(SPI1, &SPI_InitStructure);
	SPI_Cmd(SPI1, ENABLE);
}

/*
 * Read JEDEC ID
 */
uint32_t spi_flash_read_id(void)
{
	uint32_t id = 0;

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_JEDEC_ID);
	id = (uint32_t)spi_read_byte() << 16;
	id |= (uint32_t)spi_read_byte() << 8;
	id |= spi_read_byte();
	SPI_FLASH_CS_HIGH();

	return id;
}

/*
 * Read status register
 */
uint8_t spi_flash_read_status(void)
{
	uint8_t status;

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_RDSR);
	status = spi_read_byte();
	SPI_FLASH_CS_HIGH();

	return status;
}

/*
 * Wait for flash ready
 */
int spi_flash_wait_ready(uint32_t timeout_ms)
{
	uint32_t start = xTaskGetTickCount();

	while ((spi_flash_read_status() & SPIFLASH_SR_WIP) != 0) {
		if ((xTaskGetTickCount() - start) > pdMS_TO_TICKS(timeout_ms)) {
			return -1;
		}
		vTaskDelay(1);
	}
	return 0;
}

/*
 * Write enable
 */
static void spi_flash_write_enable(void)
{
	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_WREN);
	SPI_FLASH_CS_HIGH();
}

/*
 * Read SFDP data
 */
static int spi_flash_read_sfdp(uint32_t addr, uint8_t *buf, uint32_t len)
{
	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_SFDP);
	spi_write_byte((addr >> 16) & 0xFF);
	spi_write_byte((addr >> 8) & 0xFF);
	spi_write_byte(addr & 0xFF);
	spi_write_byte(0xFF);  /* Dummy byte */

	while (len--) {
		*buf++ = spi_read_byte();
	}
	SPI_FLASH_CS_HIGH();

	return 0;
}

/*
 * Parse SFDP to get flash parameters
 */
static int spi_flash_parse_sfdp(void)
{
	uint8_t sfdp_header[16];
	uint8_t param_header[8];
	uint8_t bfpt[64];
	uint32_t signature;
	uint8_t nph;
	uint32_t ptp;  /* Parameter Table Pointer */
	uint32_t density;
	int i;

	/* Read SFDP header */
	spi_flash_read_sfdp(0, sfdp_header, 16);

	/* Check signature "SFDP" */
	signature = sfdp_header[0] | ((uint32_t)sfdp_header[1] << 8) |
		    ((uint32_t)sfdp_header[2] << 16) | ((uint32_t)sfdp_header[3] << 24);

	if (signature != SFDP_SIGNATURE) {
		return -1;  /* SFDP not supported */
	}

	g_flash_info.sfdp_support = 1;

	/* Number of Parameter Headers (NPH + 1) */
	nph = sfdp_header[6] + 1;

	/* Find JEDEC Basic Flash Parameter Table (ID = 0xFF00) */
	ptp = 0;
	for (i = 0; i < nph; i++) {
		spi_flash_read_sfdp(8 + i * 8, param_header, 8);

		/* Check for JEDEC BFPT (ID LSB = 0x00, MSB = 0xFF for JEDEC) */
		if (param_header[0] == 0x00) {
			/* Parameter Table Pointer (3 bytes, little endian) */
			ptp = param_header[4] | ((uint32_t)param_header[5] << 8) |
			      ((uint32_t)param_header[6] << 16);
			break;
		}
	}

	if (ptp == 0) {
		return -1;  /* BFPT not found */
	}

	/* Read Basic Flash Parameter Table */
	spi_flash_read_sfdp(ptp, bfpt, 64);

	/*
	 * Parse DWORD 2 (offset 0x04): Flash Memory Density
	 * If bit 31 = 0: density = (N+1) bits
	 * If bit 31 = 1: density = 2^N bits
	 */
	density = bfpt[4] | ((uint32_t)bfpt[5] << 8) |
		  ((uint32_t)bfpt[6] << 16) | ((uint32_t)bfpt[7] << 24);

	if (density & 0x80000000) {
		/* Density = 2^N bits */
		uint8_t n = density & 0x7F;
		g_flash_info.capacity = 1UL << (n - 3);  /* Convert bits to bytes */
	} else {
		/* Density = (N+1) bits */
		g_flash_info.capacity = (density + 1) / 8;
	}

	/*
	 * Parse DWORD 1 (offset 0x00): Erase sizes and other info
	 * For now, assume standard 4KB sector erase
	 */
	g_flash_info.sector_size = 4096;
	g_flash_info.page_size = 256;

	/* Determine address width based on capacity */
	if (g_flash_info.capacity > 16 * 1024 * 1024) {
		g_flash_info.addr_width = 4;
	} else {
		g_flash_info.addr_width = 3;
	}

	g_flash_info.sector_count = g_flash_info.capacity / g_flash_info.sector_size;

	return 0;
}

/*
 * Get manufacturer name from JEDEC ID
 */
static const char *spi_flash_get_mfr_name(uint8_t mfr_id)
{
	switch (mfr_id) {
	case SPIFLASH_MFR_WINBOND:
		return "Winbond";
	case SPIFLASH_MFR_GIGADEVICE:
		return "GigaDevice";
	case SPIFLASH_MFR_MACRONIX:
		return "Macronix";
	case SPIFLASH_MFR_MICRON:
		return "Micron";
	case SPIFLASH_MFR_SPANSION:
		return "Spansion";
	case SPIFLASH_MFR_SST:
		return "SST";
	case SPIFLASH_MFR_ISSI:
		return "ISSI";
	case SPIFLASH_MFR_XTX:
		return "XTX";
	default:
		return "Unknown";
	}
}

/*
 * Set flash name based on JEDEC ID
 */
static void spi_flash_set_name(void)
{
	uint8_t mfr = (g_flash_info.jedec_id >> 16) & 0xFF;
	uint8_t type = (g_flash_info.jedec_id >> 8) & 0xFF;
	/* Calculate capacity in Mbit from actual detected capacity */
	uint32_t mbit = (g_flash_info.capacity / (1024 * 1024)) * 8;

	/* Format name based on manufacturer */
	if (mfr == SPIFLASH_MFR_WINBOND) {
		if (type == 0x40 || type == 0x60) {
			snprintf(g_flash_info.name, sizeof(g_flash_info.name),
				 "W25Q%lu", mbit);
		} else {
			snprintf(g_flash_info.name, sizeof(g_flash_info.name),
				 "W25X%lu", mbit);
		}
	} else if (mfr == SPIFLASH_MFR_GIGADEVICE) {
		snprintf(g_flash_info.name, sizeof(g_flash_info.name),
			 "GD25Q%lu", mbit);
	} else if (mfr == SPIFLASH_MFR_MACRONIX) {
		snprintf(g_flash_info.name, sizeof(g_flash_info.name),
			 "MX25L%lu", mbit);
	} else {
		snprintf(g_flash_info.name, sizeof(g_flash_info.name),
			 "SPI-%luMbit", mbit);
	}
}

/*
 * Initialize SPI Flash driver
 */
int spi_flash_init(void)
{
	/* Initialize hardware */
	spi_flash_hw_init();

	/* Small delay after power-up */
	vTaskDelay(pdMS_TO_TICKS(10));

	/* Read JEDEC ID */
	g_flash_info.jedec_id = spi_flash_read_id();

	if (g_flash_info.jedec_id == 0x000000 ||
	    g_flash_info.jedec_id == 0xFFFFFF) {
		printf("[SPI Flash] No flash detected!\r\n");
		return -1;
	}

	/* Try to parse SFDP */
	if (spi_flash_parse_sfdp() != 0) {
		/* SFDP not supported, use W25Q32 defaults */
		g_flash_info.sfdp_support = 0;
		g_flash_info.capacity = W25Q32_CAPACITY;
		g_flash_info.sector_size = W25Q32_SECTOR_SIZE;
		g_flash_info.page_size = W25Q32_PAGE_SIZE;
		g_flash_info.addr_width = 3;
		g_flash_info.sector_count = g_flash_info.capacity / g_flash_info.sector_size;
	}

	/* Set flash name */
	spi_flash_set_name();

	g_flash_initialized = 1;

	return 0;
}

/*
 * Get flash info
 */
const spi_flash_info_t *spi_flash_get_info(void)
{
	return &g_flash_info;
}

/*
 * Print flash information
 */
/*
 * Get CS port name string
 */
static const char *spi_flash_get_cs_port_name(void)
{
#if defined(CONFIG_SPI_FLASH_CS_PORT_A)
	return "PA";
#elif defined(CONFIG_SPI_FLASH_CS_PORT_B)
	return "PB";
#elif defined(CONFIG_SPI_FLASH_CS_PORT_C)
	return "PC";
#elif defined(CONFIG_SPI_FLASH_CS_PORT_D)
	return "PD";
#elif defined(CONFIG_SPI_FLASH_CS_PORT_E)
	return "PE";
#else
	return "PA";
#endif
}

void spi_flash_print_info(void)
{
	uint8_t mfr = (g_flash_info.jedec_id >> 16) & 0xFF;

	printf("[SPI Flash] Detected: %s\r\n", g_flash_info.name);
	printf("  JEDEC ID    : 0x%06lX\r\n", g_flash_info.jedec_id);
	printf("  Manufacturer: %s (0x%02X)\r\n", spi_flash_get_mfr_name(mfr), mfr);
	printf("  Capacity    : %lu KB (%lu MB)\r\n",
	       g_flash_info.capacity / 1024,
	       g_flash_info.capacity / (1024 * 1024));
	printf("  Sector Size : %lu KB\r\n", g_flash_info.sector_size / 1024);
	printf("  Page Size   : %lu bytes\r\n", g_flash_info.page_size);
	printf("  Sectors     : %lu\r\n", g_flash_info.sector_count);
	printf("  Addr Width  : %d bytes\r\n", g_flash_info.addr_width);
	printf("  SFDP Support: %s\r\n", g_flash_info.sfdp_support ? "Yes" : "No");
#ifdef CONFIG_SPI_FLASH_CS_PIN
	printf("  CS Pin      : %s%d (%s)\r\n", spi_flash_get_cs_port_name(),
	       CONFIG_SPI_FLASH_CS_PIN,
#ifdef CONFIG_SPI_FLASH_CS_ACTIVE_LOW
	       "Active Low"
#else
	       "Active High"
#endif
	);
#endif
}

/*
 * Read data from flash
 */
int spi_flash_read(uint32_t addr, uint8_t *buf, uint32_t len)
{
	if (!g_flash_initialized)
		return -1;

	if (addr + len > g_flash_info.capacity)
		return -1;

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_READ);
	spi_send_address(addr);

	while (len--) {
		*buf++ = spi_read_byte();
	}
	SPI_FLASH_CS_HIGH();

	return 0;
}

/*
 * Write a single page (up to 256 bytes)
 */
static int spi_flash_write_page(uint32_t addr, const uint8_t *buf, uint32_t len)
{
	if (len > g_flash_info.page_size)
		len = g_flash_info.page_size;

	spi_flash_write_enable();

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_PP);
	spi_send_address(addr);

	while (len--) {
		spi_write_byte(*buf++);
	}
	SPI_FLASH_CS_HIGH();

	/* Wait for write to complete */
	return spi_flash_wait_ready(100);
}

/*
 * Write data to flash (handles page boundaries)
 */
int spi_flash_write(uint32_t addr, const uint8_t *buf, uint32_t len)
{
	uint32_t page_offset;
	uint32_t page_remain;
	uint32_t write_len;

	if (!g_flash_initialized)
		return -1;

	if (addr + len > g_flash_info.capacity)
		return -1;

	while (len > 0) {
		page_offset = addr % g_flash_info.page_size;
		page_remain = g_flash_info.page_size - page_offset;

		write_len = (len < page_remain) ? len : page_remain;

		if (spi_flash_write_page(addr, buf, write_len) != 0)
			return -1;

		addr += write_len;
		buf += write_len;
		len -= write_len;
	}

	return 0;
}

/*
 * Erase 4KB sector
 */
int spi_flash_erase_sector(uint32_t addr)
{
	if (!g_flash_initialized)
		return -1;

	spi_flash_write_enable();

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_SE);
	spi_send_address(addr);
	SPI_FLASH_CS_HIGH();

	/* Sector erase typically takes 50-400ms */
	return spi_flash_wait_ready(500);
}

/*
 * Erase 64KB block
 */
int spi_flash_erase_block(uint32_t addr)
{
	if (!g_flash_initialized)
		return -1;

	spi_flash_write_enable();

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_BE64);
	spi_send_address(addr);
	SPI_FLASH_CS_HIGH();

	/* Block erase typically takes 150-2000ms */
	return spi_flash_wait_ready(3000);
}

/*
 * Erase entire chip
 */
int spi_flash_erase_chip(void)
{
	if (!g_flash_initialized)
		return -1;

	spi_flash_write_enable();

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_CE);
	SPI_FLASH_CS_HIGH();

	/* Chip erase can take 20-200 seconds depending on capacity */
	return spi_flash_wait_ready(200000);
}

/*
 * Software reset
 */
void spi_flash_reset(void)
{
	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_RSTEN);
	SPI_FLASH_CS_HIGH();

	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_RST);
	SPI_FLASH_CS_HIGH();

	vTaskDelay(pdMS_TO_TICKS(1));
}

/*
 * Enter deep power down
 */
void spi_flash_power_down(void)
{
	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_DP);
	SPI_FLASH_CS_HIGH();
}

/*
 * Wake up from deep power down
 */
void spi_flash_wake_up(void)
{
	SPI_FLASH_CS_LOW();
	spi_write_byte(SPIFLASH_CMD_RDP);
	SPI_FLASH_CS_HIGH();

	vTaskDelay(pdMS_TO_TICKS(1));
}
