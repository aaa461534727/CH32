#ifndef __SYS_CONFIG_H
#define __SYS_CONFIG_H

#include <stdint.h>

#define SYS_PRODUCT_INFO_MAGIC 0xAA55AA55

enum {
	SYS_KEY_TYPE_RSA512 = 0,
	SYS_KEY_TYPE_SM2,
	SYS_KEY_TYPE_SM4,
};

enum {
	HW_VER_EVT = 0,
	HW_VER_DVT = 1,
	HW_VER_PVT = 2,
	HW_VER_RTL = 3,
};

typedef struct product_info {
	uint32_t magic; /* Magic Number */
	uint8_t name[32]; /* Product Name */
	uint8_t sn[32]; /* Product SN */
	uint8_t macaddr[6]; /* Product MAC Address */
	uint8_t date[32]; /* Manufacture Date */
	uint8_t hw_ver; /* Hardware Version */
	uint8_t uuid_hash[64]; /* UUID SHA256 Hash */
	uint32_t uuid_crc32; /* UUID CRC32 */
	uint8_t key[512]; /* Product Public Key */
	uint16_t key_len; /* Product Public Key Length */
	uint8_t key_type; /* Product Public Key Type */
	uint32_t checksum; /* CRC32 Checksum */
} product_info_t;

/* Flash Config Storage (Last 2KB of Flash: Product 1KB) */
/* Note: MCU_FLASH_SIZE must be defined in Kconfig or Makefile */

/* Default to 256KB if not defined (CH32V307 typical) - will be adjusted by code */
#include <generated/autoconf.h>

#ifndef MCU_FLASH_SIZE
#ifdef CONFIG_MCU_FLASH_SIZE
#define MCU_FLASH_SIZE CONFIG_MCU_FLASH_SIZE
#else
#define MCU_FLASH_SIZE (256 * 1024)
#endif
#endif

#define SYS_PRODUCT_INFO_ADDR \
	(FLASH_BASE + MCU_FLASH_SIZE - 1024) /* Product Info Area (1KB) */
#define SYS_PRODUCT_INFO_SIZE 1024

/* Function Prototypes */
void product_info_load(void);
uint8_t product_info_save(void);

extern product_info_t g_product_info;

#endif /* __PRODUCT_CONFIG_H */
