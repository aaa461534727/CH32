#include "lfs.h"
#include "spi_flash.h"
#include "flash.h"
// Variables used by the filesystem
lfs_t lfs;
lfs_file_t file;

// Configuration of the filesystem is provided by this struct
// Read a region in a block. Negative error codes are propogated
// to the user.
int user_provided_block_device_read(const struct lfs_config *c,
				    lfs_block_t block, lfs_off_t off,
				    void *buffer, lfs_size_t size)
{
	// Call SPI Flash read
	// Address = block * c->block_size + off
	uint32_t addr = block * c->block_size + off;
	return spi_flash_read(addr, buffer, size);
}

// Program a region in a block. The block must have previously
// been erased. Negative error codes are propogated to the user.
// May return LFS_ERR_CORRUPT if the block should be considered bad.
int user_provided_block_device_prog(const struct lfs_config *c,
				    lfs_block_t block, lfs_off_t off,
				    const void *buffer, lfs_size_t size)
{
	uint32_t addr = block * c->block_size + off;
	return spi_flash_write(addr, (const uint8_t *)buffer, size);
}

// Erase a block. A block must be erased before being programmed.
// The state of an erased block is undefined. Negative error codes
// are propogated to the user.
// May return LFS_ERR_CORRUPT if the block should be considered bad.
int user_provided_block_device_erase(const struct lfs_config *c,
				     lfs_block_t block)
{
	uint32_t addr = block * c->block_size;
	return spi_flash_erase_sector(addr);
}

// Sync the state of the underlying block device. Negative error codes
// are propogated to the user.
int user_provided_block_device_sync(const struct lfs_config *c)
{
	return 0; // SPI Flash driver is blocking, so effectively synced
}

// Configuration of the filesystem is provided by this struct
const struct lfs_config cfg = {
	// block device operations
	.read = user_provided_block_device_read,
	.prog = user_provided_block_device_prog,
	.erase = user_provided_block_device_erase,
	.sync = user_provided_block_device_sync,

	// block device configuration
	.read_size = 16,
	.prog_size = 16,
	.block_size = 4096,
	.block_count = 128,
	.cache_size = 16,
	.lookahead_size = 16,
	.block_cycles = 500,
};

void fs_littlefs_init(void)
{
	// mount the filesystem
	int err = lfs_mount(&lfs, &cfg);

	// reformat if we can't mount the filesystem
	// this should only happen on the first boot
	if (err) {
		lfs_format(&lfs, &cfg);
		lfs_mount(&lfs, &cfg);
	}
}

// ==================== 内部 Flash 实现（新增） ====================
#define LITTLEFS_INTERNAL_BASE  0x08067400   // 必须与链接脚本中 LITTLEFS_STORAGE 的 ORIGIN 一致

lfs_t lfs_internal;
lfs_file_t file_internal;

// 直接使用 flash.c 中已有的函数
int internal_flash_read(const struct lfs_config *c,
                        lfs_block_t block, lfs_off_t off,
                        void *buffer, lfs_size_t size)
{
    uint32_t addr = LITTLEFS_INTERNAL_BASE + block * c->block_size + off;
    return flash_read(addr, (uint8_t *)buffer, size);
}

int internal_flash_prog(const struct lfs_config *c,
                        lfs_block_t block, lfs_off_t off,
                        const void *buffer, lfs_size_t size)
{
    uint32_t addr = LITTLEFS_INTERNAL_BASE + block * c->block_size + off;
    // 如果地址未对齐或 size 不是 4 倍数，使用临时缓冲区
    if ((addr & 3) || (size & 3)) {
        uint8_t tmp[4];
        uint32_t aligned_addr = addr & ~3;
        uint32_t offset = addr & 3;
        uint32_t end = offset + size;
        printf("internal_flash_prog: unaligned addr=%08lx size=%u\n", addr, size);
        return -1;
    }
    int ret = flash_write(addr, (const uint8_t*)buffer, size);
    return (ret >= 0) ? 0 : ret;
}

int internal_flash_erase(const struct lfs_config *c,
                         lfs_block_t block)
{
    uint32_t addr = LITTLEFS_INTERNAL_BASE + block * c->block_size;
    int ret = flash_erase(addr, c->block_size);
    // flash_erase 成功时返回擦除字节数（正数），失败返回 -1
    return (ret >= 0) ? 0 : ret;
}

int internal_flash_sync(const struct lfs_config *c)
{
    return 0;
}

const struct lfs_config cfg_internal = {
    .read          = internal_flash_read,
    .prog          = internal_flash_prog,
    .erase         = internal_flash_erase,
    .sync          = internal_flash_sync,
    .read_size     = 16,
    .prog_size     = 4,           // 内部 Flash 字编程最小 4 字节（flash_write 按字编程）
    .block_size    = 4096,
    .block_count   = 12,          // 48KB / 4KB = 12
    .cache_size    = 16,
    .lookahead_size = 16,
    .block_cycles  = 500,
};

void fs_littlefs_init_internal(void)
{
    int err = lfs_mount(&lfs_internal, &cfg_internal);
    if (err) {
        lfs_format(&lfs_internal, &cfg_internal);
        err = lfs_mount(&lfs_internal, &cfg_internal);
        if (err) {
            printf("LittleFS internal mount failed after format\n");
        } else {
            printf("LittleFS internal formatted and mounted\n");
        }
    } else {
        printf("LittleFS internal mounted\n");
    }
}