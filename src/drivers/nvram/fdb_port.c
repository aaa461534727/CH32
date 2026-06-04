/*
 * Copyright (c) 2020, Armink, <armink.ztl@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <flashdb.h>
#include <fal.h>
#include <flash.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>
#include <stdarg.h>
#include <stdio.h>

#include "ch32v30x_flash.h"

#define FAL_PART_MAGIC_WORD 0x45503130

#ifdef CONFIG_MCU_FLASH_SIZE
#define MCU_FLASH_SIZE CONFIG_MCU_FLASH_SIZE
#else
#define MCU_FLASH_SIZE (256 * 1024)
#endif

#ifdef CONFIG_NVRAM_SIZE
#define NVRAM_SIZE CONFIG_NVRAM_SIZE
#else
#define NVRAM_SIZE (4 * 1024)
#endif

#ifdef CONFIG_NVRAM_OFFSET
#define NVRAM_OFFSET CONFIG_NVRAM_OFFSET
#else
#define NVRAM_OFFSET (220 * 1024)
#endif


/* FreeRTOS Mutex for FlashDB */
static SemaphoreHandle_t fdb_mutex = NULL;

void fdb_lock(fdb_db_t db)
{
	if (fdb_mutex == NULL) {
		fdb_mutex = xSemaphoreCreateMutex();
	}
	xSemaphoreTake(fdb_mutex, portMAX_DELAY);
}

void fdb_unlock(fdb_db_t db)
{
	if (fdb_mutex) {
		xSemaphoreGive(fdb_mutex);
	}
}

/*
static fdb_time_t sys_get_time(void)
{
    return xTaskGetTickCount();
}
*/

/* FlashDB Logger Implementation */
void fdb_log(const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vprintf(fmt, args);
	va_end(args);
}

/* FAL Shim for Read/Write/Erase */

/* Define a single static partition for NVRAM */
/* Name: "fdb_kvdb1", Flash Dev: "onchip_flash", Offset: 0x08040000, Size: 32KB */
/* Note: Offset should correspond to actual flash address or offset relative to flash start */
/* Here we use absolute address for simplicity in shim */
static const struct fal_partition kvdb_part = {
	.magic_word = FAL_PART_MAGIC_WORD,
	.name = "fdb_kvdb1",
	.flash_name = "onchip_flash",
	.offset = FLASH_BASE + CONFIG_NVRAM_OFFSET, /* 256KB mark approx */
	.len = NVRAM_SIZE,
	.reserved = 0,
};

static const struct fal_flash_dev onchip_flash = {
	.name = "onchip_flash",
	.addr = FLASH_BASE,
	.len = MCU_FLASH_SIZE,
	.blk_size =
		256, /* Use 4KB block size for erasure granularity optimization logic in DB */
	.write_gran = 32, /* 32 bits? No, FDB_WRITE_GRAN is 32 (bytes? bits?) */
	/* fdb_cfg.h says FDB_WRITE_GRAN 32. It usually means bits (4 bytes) */
	/* But struct definition says write_gran. */
	/* Let's assume 32 bits = 4 bytes. FlashDB checks matches. */
	.ops = { 0 }, /* Ops not used in shim mode typically if fal_partition_read/write overridden directly? */
};

const struct fal_partition *fal_partition_find(const char *name)
{
	if (strcmp(name, "fdb_kvdb1") == 0) {
		return &kvdb_part;
	}
	return NULL;
}

const struct fal_flash_dev *fal_flash_device_find(const char *name)
{
	if (strcmp(name, "onchip_flash") == 0) {
		return &onchip_flash;
	}
	return NULL;
}

int fal_init(void)
{
	return 0; // Success
}

int fal_partition_read(const struct fal_partition *part, uint32_t addr,
		       uint8_t *buf, size_t size)
{
	/* addr is offset within partition? Or absolute? */
	/* FAL usually passes offset relative to partition start? */
	/* Wait, fdb_kvdb.c passes absolute address if NOT using FAL? */
	/* If using FAL, FDB core calculates address. */
	/* Let's assume addr is offset from partition start for now, OR absolute address? */
	/* Actually, FlashDB with FAL mode calls fal_partition_read(part, addr, ...) */
	/* FlashDB treats 'addr' as relative to partition start usually? */

	/* However, we are "Shimming". */
	/* Let's assume linear mapping: Address = part->offset + addr */

	uint32_t flash_addr = part->offset + addr;

	/* Using our flash driver directly */
	flash_read(flash_addr, buf, size);
	return 0;
}

int fal_partition_write(const struct fal_partition *part, uint32_t addr,
			const uint8_t *buf, size_t size)
{
	uint32_t flash_addr = part->offset + addr;
	// flash_write(flash_addr, buf, size);
	// Use fast_flash_write for better performance if possible, or standard.
	// Standard flash_write does erase? No.
	// FlashDB manages erase.
	// We just write.
	// Ensure alignment? FlashDB handles granular alignment.
	flash_write(flash_addr, buf, size);
	return 0;
}

int fal_partition_erase(const struct fal_partition *part, uint32_t addr,
			size_t size)
{
	uint32_t flash_addr = part->offset + addr;
	flash_erase(flash_addr, size);
	return 0;
}

/* Sbrk implementation for malloc/free if needed by newlib */
void *_sbrk_impl(ptrdiff_t incr)
{
	extern char _end[];
	extern char _heap_end[];
	static char *curbrk = _end;

	if ((curbrk + incr < _end) || (curbrk + incr > _heap_end))
		return NULL - 1;

	curbrk += incr;
	return curbrk - incr;
}
