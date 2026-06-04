/*
 * SD Card Shell Commands
 */
#include "shell.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "sd_card.h"

int cmd_sd(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: sd <init|info|read|write>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "init") == 0) {
		printf("Initializing SD card...\r\n");
		SD_Error err = SD_Init();
		if (err == SD_OK) {
			printf("SD Card init success.\r\n");
		} else {
			printf("SD Card init failed: %d\r\n", err);
		}
	} else if (strcmp(argv[1], "info") == 0) {
		printf("SD Card Info:\r\n");
		printf("  Card Type: %d\r\n", SDCardInfo.CardType);
		printf("  Capacity:  %d MB\r\n",
		       (uint32_t)(SDCardInfo.CardCapacity / 1024 / 1024));
		printf("  Block Size: %d\r\n", SDCardInfo.CardBlockSize);
		printf("  RCA:       %d\r\n", SDCardInfo.RCA);
		printf("  Manufacturer ID: %d\r\n",
		       SDCardInfo.SD_cid.ManufacturerID);
		printf("  OEM ID: %c%c\r\n",
		       (char)(SDCardInfo.SD_cid.OEM_AppliID >> 8),
		       (char)(SDCardInfo.SD_cid.OEM_AppliID & 0xFF));
		printf("  Product Name: %c%c%c%c%c\r\n",
		       (char)(SDCardInfo.SD_cid.ProdName1 >> 24),
		       (char)((SDCardInfo.SD_cid.ProdName1 >> 16) & 0xFF),
		       (char)((SDCardInfo.SD_cid.ProdName1 >> 8) & 0xFF),
		       (char)(SDCardInfo.SD_cid.ProdName1 & 0xFF),
		       (char)SDCardInfo.SD_cid.ProdName2);
		printf("  Product Revision: %d.%d\r\n",
		       SDCardInfo.SD_cid.ProdRev >> 4,
		       SDCardInfo.SD_cid.ProdRev & 0x0F);
		printf("  Serial Number: %08X\r\n", SDCardInfo.SD_cid.ProdSN);
		printf("  Manufacturing Date: %04X\r\n",
		       SDCardInfo.SD_cid.ManufactDate);
	} else if (strcmp(argv[1], "read") == 0) {
		if (argc < 3) {
			printf("Usage: sd read <sector> [count]\r\n");
			return 0;
		}
		uint32_t sector = strtoul(argv[2], NULL, 0);
		uint32_t count = (argc >= 4) ? strtoul(argv[3], NULL, 0) : 1;
		uint8_t *buf = malloc(512 * count);
		if (!buf) {
			printf("Memory allocation failed\r\n");
			return 0;
		}

		printf("Reading sector %lu (count %lu)...\r\n", sector, count);
		// Assuming 512 byte sectors for standard read command
		SD_Error err = SD_ReadDisk(buf, sector, count);
		if (err == SD_OK) {
			printf("Read success.\r\n");
			// Hexdump first 512 bytes
			for (int i = 0; i < 512 && i < count * 512; i++) {
				printf("%02X ", buf[i]);
				if ((i + 1) % 16 == 0)
					printf("\r\n");
			}
			if ((count * 512) % 16 != 0)
				printf("\r\n");
		} else {
			printf("Read failed: %d\r\n", err);
		}
		free(buf);
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}
	return 0;
}
