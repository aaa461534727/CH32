/* SPDX-License-Identifier: Apache-2.0 */
/*
 * SPI NOR Flash Driver for CH32V307
 * Supports SFDP auto-detection, fallback to W25Q32 commands
 *
 * Copyright (c) 2024 OrayOS
 */

#ifndef __SPI_FLASH_H__
#define __SPI_FLASH_H__

#include <stdint.h>

/*
 * SPI Flash Information Structure
 */
typedef struct {
	uint32_t jedec_id;           /* JEDEC ID (Manufacturer + Type + Capacity) */
	uint32_t capacity;           /* Flash capacity in bytes */
	uint32_t sector_size;        /* Sector size in bytes (typically 4KB) */
	uint32_t page_size;          /* Page size in bytes (typically 256) */
	uint32_t sector_count;       /* Total number of sectors */
	uint8_t  addr_width;         /* Address width: 3 or 4 bytes */
	uint8_t  sfdp_support;       /* 1 if SFDP supported, 0 otherwise */
	char     name[16];           /* Flash chip name */
} spi_flash_info_t;

/*
 * SPI Flash Commands (Standard)
 */
#define SPIFLASH_CMD_WREN           0x06    /* Write Enable */
#define SPIFLASH_CMD_WRDI           0x04    /* Write Disable */
#define SPIFLASH_CMD_RDSR           0x05    /* Read Status Register 1 */
#define SPIFLASH_CMD_WRSR           0x01    /* Write Status Register */
#define SPIFLASH_CMD_RDSR2          0x35    /* Read Status Register 2 */
#define SPIFLASH_CMD_READ           0x03    /* Read Data */
#define SPIFLASH_CMD_FAST_READ      0x0B    /* Fast Read */
#define SPIFLASH_CMD_PP             0x02    /* Page Program */
#define SPIFLASH_CMD_SE             0x20    /* Sector Erase (4KB) */
#define SPIFLASH_CMD_BE32           0x52    /* Block Erase (32KB) */
#define SPIFLASH_CMD_BE64           0xD8    /* Block Erase (64KB) */
#define SPIFLASH_CMD_CE             0xC7    /* Chip Erase */
#define SPIFLASH_CMD_JEDEC_ID       0x9F    /* Read JEDEC ID */
#define SPIFLASH_CMD_SFDP           0x5A    /* Read SFDP */
#define SPIFLASH_CMD_RSTEN          0x66    /* Reset Enable */
#define SPIFLASH_CMD_RST            0x99    /* Reset */
#define SPIFLASH_CMD_DP             0xB9    /* Deep Power Down */
#define SPIFLASH_CMD_RDP            0xAB    /* Release Deep Power Down */

/*
 * Status Register Bits
 */
#define SPIFLASH_SR_WIP             0x01    /* Write In Progress */
#define SPIFLASH_SR_WEL             0x02    /* Write Enable Latch */

/*
 * SFDP Signature
 */
#define SFDP_SIGNATURE              0x50444653  /* "SFDP" in little endian */

/*
 * Common JEDEC Manufacturer IDs
 */
#define SPIFLASH_MFR_WINBOND        0xEF
#define SPIFLASH_MFR_GIGADEVICE     0xC8
#define SPIFLASH_MFR_MACRONIX       0xC2
#define SPIFLASH_MFR_MICRON         0x20
#define SPIFLASH_MFR_SPANSION       0x01
#define SPIFLASH_MFR_SST            0xBF
#define SPIFLASH_MFR_ISSI           0x9D
#define SPIFLASH_MFR_XTX            0x0B

/*
 * API Functions
 */

/**
 * @brief  Initialize SPI Flash driver
 *         Auto-detects flash using SFDP, falls back to W25Q32 defaults
 * @retval 0 on success, -1 on failure
 */
int spi_flash_init(void);

/**
 * @brief  Get flash information structure
 * @retval Pointer to flash info structure
 */
const spi_flash_info_t *spi_flash_get_info(void);

/**
 * @brief  Read JEDEC ID
 * @retval 24-bit JEDEC ID
 */
uint32_t spi_flash_read_id(void);

/**
 * @brief  Read data from flash
 * @param  addr: Start address
 * @param  buf: Buffer to store read data
 * @param  len: Number of bytes to read
 * @retval 0 on success, -1 on failure
 */
int spi_flash_read(uint32_t addr, uint8_t *buf, uint32_t len);

/**
 * @brief  Write data to flash (handles page boundaries)
 * @param  addr: Start address
 * @param  buf: Data to write
 * @param  len: Number of bytes to write
 * @retval 0 on success, -1 on failure
 */
int spi_flash_write(uint32_t addr, const uint8_t *buf, uint32_t len);

/**
 * @brief  Erase a 4KB sector
 * @param  addr: Address within the sector to erase
 * @retval 0 on success, -1 on failure
 */
int spi_flash_erase_sector(uint32_t addr);

/**
 * @brief  Erase a 64KB block
 * @param  addr: Address within the block to erase
 * @retval 0 on success, -1 on failure
 */
int spi_flash_erase_block(uint32_t addr);

/**
 * @brief  Erase entire chip
 * @retval 0 on success, -1 on failure
 */
int spi_flash_erase_chip(void);

/**
 * @brief  Read status register
 * @retval Status register value
 */
uint8_t spi_flash_read_status(void);

/**
 * @brief  Wait for flash to be ready (WIP bit cleared)
 * @param  timeout_ms: Timeout in milliseconds
 * @retval 0 on success, -1 on timeout
 */
int spi_flash_wait_ready(uint32_t timeout_ms);

/**
 * @brief  Print flash information to console
 */
void spi_flash_print_info(void);

/**
 * @brief  Software reset the flash chip
 */
void spi_flash_reset(void);

/**
 * @brief  Enter deep power down mode
 */
void spi_flash_power_down(void);

/**
 * @brief  Wake up from deep power down
 */
void spi_flash_wake_up(void);

#endif /* __SPI_FLASH_H__ */
