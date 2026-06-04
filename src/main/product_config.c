#include <stdio.h>
#include <string.h>

#include "product_config.h"
#include "chipid.h"
#include "ch32v30x.h"
#include "ch32v30x_crc.h"

/* Optional Crypto Support */
#ifdef CONFIG_CRYPTO_SHA256
#include "sha256.h"
#endif

/* Global Instances */
product_info_t g_product_info;

/* CRC Calculation Helper */
static uint32_t calculate_checksum(const void *data, uint32_t size)
{
	uint32_t *p32 = (uint32_t *)data;
	uint32_t len = size / 4;

	/* Enable CRC Clock */
	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_CRC, ENABLE);
	CRC_ResetDR();

	uint32_t hw_crc = CRC_CalcBlockCRC(p32, len);

	return hw_crc;
}

#include "flash.h"

static int product_flash_write(uint32_t dest_addr, const void *src_data,
			       uint32_t size)
{
	/* Use new driver API.
     * Note: Driver handles erase if we wanted, but here we explicitly erase page then write.
     * However, the old `flash_save_safe` did erase-then-write per page.
     * Our new `flash_write` assumes erased state (word program).
     * `flash_erase` does fast page erase.
     * So we should Erase then Write.
     */

	/* Erase aligned to 256 bytes (Fast Page Erase) */
	/* CH32V30x ROM Erase requires 256-byte alignment/granularity */
	uint32_t erase_size = (size + 255) & ~255;

	/* Verify bounds */
	if (erase_size > SYS_PRODUCT_INFO_SIZE) {
		erase_size = SYS_PRODUCT_INFO_SIZE;
	}

	if (flash_erase(dest_addr, erase_size) < 0) {
		return 4; /* Timeout/Error code compat */
	}

	if (flash_write(dest_addr, src_data, size) < 0) {
		return 2; /* Program Error code compat */
	}

	return 0;
}

/* ================= Product Info Section ================= */

static void product_info_set_defaults(void)
{
	printf("ProductInfo: Load defaults\r\n");
	memset(&g_product_info, 0, sizeof(product_info_t));
	g_product_info.magic = SYS_PRODUCT_INFO_MAGIC;
	strcpy((char *)g_product_info.name, "OrayOS-Tiny-DEV");
	strcpy((char *)g_product_info.sn, "2026011823001523");
	strcpy((char *)g_product_info.date, "2026-01-18");
	g_product_info.hw_ver = HW_VER_EVT;

	/* Default MAC: 00:0c:03:07:00:01 */
	g_product_info.macaddr[0] = 0x00;
	g_product_info.macaddr[1] = 0x0c;
	g_product_info.macaddr[2] = 0x03;
	g_product_info.macaddr[3] = 0x07;
	g_product_info.macaddr[4] = 0x00;
	g_product_info.macaddr[5] = 0x01;

	/* UUID Logic */
	uint8_t uuid[12];
	if (chipid_read_uuid(uuid)) {
		/* 1. Calculate UUID Hash (SHA256) */
#ifdef CONFIG_CRYPTO_SHA256
		struct sha256_ctx ctx;
		uint8_t hash[32];
		sha256_init(&ctx);
		sha256_update(&ctx, uuid, 12);
		sha256_final(&ctx, hash);

		/* Store as Hex String into uuid_hash (64 bytes) */
		for (int i = 0; i < 32; i++) {
			sprintf((char *)&g_product_info.uuid_hash[i * 2],
				"%02x", hash[i]);
		}
#endif

		/* 2. Calculate UUID CRC32 */
		g_product_info.uuid_crc32 = calculate_checksum(uuid, 12);
	} else {
		printf("ProductInfo: Failed to read UUID\r\n");
	}

	g_product_info.key_type = SYS_KEY_TYPE_SM2;
	product_info_save();
}

void product_info_load(void)
{
	product_info_t *flash_info = (product_info_t *)SYS_PRODUCT_INFO_ADDR;
	uint32_t cal_crc;

	if (flash_info->magic != SYS_PRODUCT_INFO_MAGIC) {
		product_info_set_defaults();
		return;
	}

	cal_crc = calculate_checksum(flash_info, sizeof(product_info_t) - 4);

	if (cal_crc == flash_info->checksum) {
		memcpy(&g_product_info, flash_info, sizeof(product_info_t));
	} else {
		printf("Product Info: CRC Error\r\n");
		product_info_set_defaults();
	}

	printf("Product Info: OK\r\n");
}

uint8_t product_info_save(void)
{
	g_product_info.magic = SYS_PRODUCT_INFO_MAGIC;
	g_product_info.checksum =
		calculate_checksum(&g_product_info, sizeof(product_info_t) - 4);

	return product_flash_write(SYS_PRODUCT_INFO_ADDR, &g_product_info,
				   sizeof(product_info_t));
}
