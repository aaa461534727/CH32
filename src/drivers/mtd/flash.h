#ifndef __MTD_FLASH_H
#define __MTD_FLASH_H

#include <stdint.h>
#include <stddef.h>

/**
 * @brief Initialize the flash driver (optional, currently empty)
 * @return 0 on success
 */
int flash_init(void);

/**
 * @brief Read data from internal flash
 * @param addr Absolute address (e.g., 0x080xxxxx)
 * @param buf Buffer to store data
 * @param size Number of bytes to read
 * @return 0 on success, negative on error
 */
int flash_read(uint32_t addr, uint8_t *buf, size_t size);

/**
 * @brief Write data to internal flash (Word Program)
 *        NOTE: Destination must be erased first.
 * @param addr Absolute address (must be word aligned)
 * @param buf Data buffer
 * @param size Number of bytes (will be rounded up to words)
 * @return Bytes written or negative on error
 */
int flash_write(uint32_t addr, const uint8_t *buf, size_t size);

/**
 * @brief Erase flash region
 *        Uses Fast Page Erase (256B) for granularity.
 * @param addr Absolute address (must be 256B aligned)
 * @param size Size in bytes (must be multiple of 256B)
 * @return Bytes erased or negative on error
 */
int flash_erase(uint32_t addr, size_t size);

/* Fast operations */
int fast_flash_erase(uint32_t addr, size_t size);
int fast_flash_write(uint32_t addr, const uint8_t *buf, size_t size);

/* Info and Option Bytes */
void flash_show_info(void);
void flash_set_ram_split(uint8_t mode);
uint8_t flash_get_protection_status(void);
void flash_read_protect(int enable);

#endif /* __MTD_FLASH_H */
