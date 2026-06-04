#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "spi_flash.h"

#ifdef CONFIG_DRIVER_SPI_FLASH
int cmd_spiflash(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: spiflash <info|read|write|erase|test>\r\n");
		printf("  spiflash init              - Initialize SPI Flash\r\n");
		printf("  spiflash info              - Show flash info\r\n");
		printf("  spiflash read <addr> [len] - Read data (default 256 bytes)\r\n");
		printf("  spiflash erase <addr>      - Erase 4KB sector\r\n");
		printf("  spiflash test              - Run read/write test\r\n");
		return 0;
	}

	if (strcmp(argv[1], "init") == 0) {
		if (spi_flash_init() == 0) {
			spi_flash_print_info();
		}
	} else if (strcmp(argv[1], "info") == 0) {
		spi_flash_print_info();
	} else if (strcmp(argv[1], "read") == 0) {
		if (argc < 3) {
			printf("Usage: spiflash read <addr> [len]\r\n");
			return 0;
		}
		uint32_t addr = strtoul(argv[2], NULL, 0);
		uint32_t len = (argc >= 4) ? strtoul(argv[3], NULL, 0) : 256;
		uint8_t buf[16];
		uint32_t offset = 0;

		if (len > 4096)
			len = 4096;

		printf("Reading %lu bytes from 0x%08lX:\r\n", len, addr);
		while (offset < len) {
			uint32_t chunk = (len - offset > 16) ? 16 :
							       (len - offset);
			if (spi_flash_read(addr + offset, buf, chunk) != 0) {
				printf("Read error!\r\n");
				return 0;
			}
			printf("%08lX: ", addr + offset);
			for (uint32_t i = 0; i < chunk; i++)
				printf("%02X ", buf[i]);
			printf(" ");
			for (uint32_t i = 0; i < chunk; i++) {
				char c = buf[i];
				printf("%c", (c >= 0x20 && c < 0x7F) ? c : '.');
			}
			printf("\r\n");
			offset += chunk;
		}
	} else if (strcmp(argv[1], "erase") == 0) {
		if (argc < 3) {
			printf("Usage: spiflash erase <addr>\r\n");
			return 0;
		}
		uint32_t addr = strtoul(argv[2], NULL, 0);
		printf("Erasing sector at 0x%08lX... ", addr);
		if (spi_flash_erase_sector(addr) == 0) {
			printf("OK\r\n");
		} else {
			printf("FAILED\r\n");
		}
	} else if (strcmp(argv[1], "test") == 0) {
		const spi_flash_info_t *info = spi_flash_get_info();
		uint32_t test_addr = 0;
		uint8_t write_buf[256];
		uint8_t read_buf[256];
		int i;

		printf("SPI Flash Test\r\n");
		printf("==============\r\n");

		/* Prepare test data */
		for (i = 0; i < 256; i++)
			write_buf[i] = (uint8_t)i;

		/* Erase sector */
		printf("[1/3] Erasing sector 0... ");
		if (spi_flash_erase_sector(test_addr) != 0) {
			printf("FAILED\r\n");
			return 0;
		}
		printf("OK\r\n");

		/* Verify erased (should be 0xFF) */
		spi_flash_read(test_addr, read_buf, 256);
		for (i = 0; i < 256; i++) {
			if (read_buf[i] != 0xFF) {
				printf("Erase verify failed at offset %d\r\n",
				       i);
				return 0;
			}
		}

		/* Write test data */
		printf("[2/3] Writing test pattern... ");
		if (spi_flash_write(test_addr, write_buf, 256) != 0) {
			printf("FAILED\r\n");
			return 0;
		}
		printf("OK\r\n");

		/* Read back and verify */
		printf("[3/3] Verifying... ");
		spi_flash_read(test_addr, read_buf, 256);
		for (i = 0; i < 256; i++) {
			if (read_buf[i] != write_buf[i]) {
				printf("FAILED at offset %d (wrote 0x%02X, read 0x%02X)\r\n",
				       i, write_buf[i], read_buf[i]);
				return 0;
			}
		}
		printf("OK\r\n");

		printf("\r\nSPI Flash Test: PASSED\r\n");
		printf("Capacity: %lu KB\r\n", info->capacity / 1024);
	} else {
		printf("Unknown sub-command: %s\r\n", argv[1]);
	}
	return 0;
}
#endif
