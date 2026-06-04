#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "flash.h"

#ifdef CONFIG_SHELL_CMD_FLASH
int cmd_flash(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: flash <info|split|protect|erase|write|read>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "info") == 0) {
		flash_show_info();
	} else if (strcmp(argv[1], "split") == 0) {
		if (argc < 3) {
			printf("Usage: flash split <0-7>\r\n");
#ifdef CONFIG_CPU_ARCH_V4F
			printf("<0/1/2/3> 192KB Code + 128KB RAM\r\n");
			printf("<4/5>     256KB Code + 64KB RAM\r\n");
			printf("<6>       128KB Code + 192KB RAM\r\n");
			printf("<7>       288KB Code + 32KB RAM\r\n");
#else
			printf("<0/1>     128KB Code + 64KB RAM\r\n");
			printf("<2/3>     144KB Code + 48KB RAM\r\n");
			printf("<4/5/6/7> 160KB Code + 32KB RAM\r\n");
#endif
			return 0;
		}
		int mode = atoi(argv[2]);
		if (mode < 0 || mode > 7) {
			printf("Invalid mode. Range 0-7.\r\n");
			return 0;
		}
		flash_set_ram_split((uint8_t)mode);
	} else if (strcmp(argv[1], "protect") == 0) {
		if (argc < 3) {
			printf("Read Protection: %s\r\n",
			       flash_get_protection_status() ? "Enabled" :
							       "Disabled");
			return 0;
		}
		if (strcmp(argv[2], "enable") == 0) {
			flash_read_protect(true);
			printf("Protection enabled. Reset to take effect.\r\n");
		} else if (strcmp(argv[2], "disable") == 0) {
			flash_read_protect(false);
			printf("Protection disabled. Reset to take effect.\r\n");
		}
	} else if (strcmp(argv[1], "erase") == 0) {
		if (argc < 3) {
			printf("Usage: flash erase <addr> [size]\r\n");
			return 0;
		}
		uint32_t addr = strtoul(argv[2], NULL, 16);
		size_t size = (argc >= 4) ? strtoul(argv[3], NULL, 0) : 4096;
		printf("Erasing 0x%08lx (%d bytes)...\r\n", addr, size);
		if (flash_erase(addr, size) == size) {
			printf("Erase OK\r\n");
		} else {
			printf("Erase Failed\r\n");
		}
	} else if (strcmp(argv[1], "write") == 0) {
		if (argc < 4) {
			printf("Usage: flash write <addr> <hex_val>\r\n");
			return 0;
		}
		uint32_t addr = strtoul(argv[2], NULL, 16);
		uint32_t val = strtoul(argv[3], NULL, 16);
		printf("Writing 0x%08lx to 0x%08lx...\r\n", val, addr);
		if (flash_write(addr, (uint8_t *)&val, 4) == 4) {
			printf("Write OK\r\n");
		} else {
			printf("Write Failed\r\n");
		}
	} else if (strcmp(argv[1], "read") == 0) {
		if (argc < 3) {
			printf("Usage: flash read <addr>\r\n");
			return 0;
		}
		uint32_t addr = strtoul(argv[2], NULL, 16);
		printf("Read 0x%08lx: 0x%08lx\r\n", addr,
		       *(volatile uint32_t *)addr);
	} else {
		printf("Unknown sub-command: %s\r\n", argv[1]);
	}
	return 0;
}
#endif
