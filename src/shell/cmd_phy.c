/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * PHY Shell Command
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "shell.h"
#include "eth_driver.h"

int cmd_phy(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: phy <read [reg]>\r\n");
		printf("Registers: 0=BCR, 1=BSR, 2=ID1, 3=ID2, 4=ANAR, 5=ANLPAR, 6=ANER\r\n");
		return 0;
	}

	if (strcmp(argv[1], "read") == 0) {
		int reg = 0x00; // PHY_BCR
		if (argc >= 3) {
			reg = atoi(argv[2]);
		}

		printf("Reading PHY Register %d (0x%X)...\r\n", reg, reg);
		uint16_t val = ETH_ReadPHYRegister(PHY_ADDRESS, reg);
		printf("PHY[%d] = 0x%04X\r\n", reg, val);

		if (argc < 3) {
			/* Dump common registers */
			printf("--- PHY Dump ---\r\n");
			printf("BCR    (0): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x00)); // PHY_BCR
			printf("BSR    (1): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x01)); // PHY_BSR
			printf("ID1    (2): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x02)); // PHY_ID1
			printf("ID2    (3): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x03)); // PHY_ID2
			printf("ANAR   (4): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x04)); // PHY_ANAR
			printf("ANLPAR (5): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x05)); // PHY_ANLPAR
			printf("ANER   (6): 0x%04X\r\n",
			       ETH_ReadPHYRegister(PHY_ADDRESS,
						   0x06)); // PHY_ANER
		}
	} else if (strcmp(argv[1], "write") == 0) {
		if (argc < 4) {
			printf("Usage: phy write <reg> <val>\r\n");
			return 0;
		}
		int reg = atoi(argv[2]);
		int val = strtol(argv[3], NULL, 0);
		printf("Writing PHY[%d] = 0x%04X...\r\n", reg, val);
		ETH_WritePHYRegister(PHY_ADDRESS, reg, val);
		printf("Done.\r\n");
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}

	return 0;
}
