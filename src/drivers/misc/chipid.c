/* SPDX-License-Identifier: GPL-2.0 */
#include "chipid.h"
#include "ch32v30x.h"
#include <stdio.h>
#include <string.h>

chip_info_t chip_info = {0};

#define ROM_CFG_USERADR_ID	0x1FFFF7E8
#define ESIG_FLASH_SIZE_ADDR	0x1FFFF7E0
#define ESIG_DEVICE_ID_ADDR	0x1FFFF704

uint32_t chipid_get_id(void)
{
	return (*(uint32_t *)ESIG_DEVICE_ID_ADDR);
}

chip_type_t chipid_detect_type(void)
{
	uint32_t chip_id = chipid_get_id();

	switch (chip_id & 0xFFFFFF0F) {
	case CHIP_CH32V203C8U6:
	case CHIP_CH32V203C8T6:
	case CHIP_CH32V203K8T6:
	case CHIP_CH32V203RBT6:
	case CHIP_CH32V208WBU6:
	case CHIP_CH32V208RBT6:
	case CHIP_CH32V303CBT6:
	case CHIP_CH32V303RCT6:
	case CHIP_CH32V307VCT6:
	case CHIP_CH32V307RCT6:
	case CHIP_CH32V307WCU6:
	case CHIP_CH32V317VCT6:
	case CHIP_CH32V317WCU6:
		return (chip_type_t)(chip_id & 0xFFFFFF0F);
	default:
		return CHIP_UNKNOWN;
	}
}

const char *chipid_get_type_string(void)
{
	chip_type_t chip_type = chipid_detect_type();

	switch (chip_type) {
	case CHIP_CH32V203C8U6:
		return "CH32V203C8U6";
	case CHIP_CH32V203C8T6:
		return "CH32V203C8T6";
	case CHIP_CH32V203K8T6:
		return "CH32V203K8T6";
	case CHIP_CH32V203RBT6:
		return "CH32V203RBT6";
	case CHIP_CH32V208WBU6:
		return "CH32V208WBU6";
	case CHIP_CH32V208RBT6:
		return "CH32V208RBT6";
	case CHIP_CH32V303CBT6:
		return "CH32V303CBT6";
	case CHIP_CH32V303RCT6:
		return "CH32V303RCT6";
	case CHIP_CH32V307VCT6:
		return "CH32V307VCT6";
	case CHIP_CH32V307RCT6:
		return "CH32V307RCT6";
	case CHIP_CH32V307WCU6:
		return "CH32V307WCU6";
	case CHIP_CH32V317VCT6:
		return "CH32V317VCT6";
	case CHIP_CH32V317WCU6:
		return "CH32V317WCU6";
	default:
		return "Unknown";
	}
}

uint8_t chipid_read_uuid(uint8_t *uuid)
{
	uint8_t *id_addr = (uint8_t *)ROM_CFG_USERADR_ID;

	if (!uuid)
		return 0;

	for (int i = 0; i < 12; i++)
		uuid[i] = id_addr[i];

	return 12;
}

uint8_t chipid_get_uuid_string(char *str)
{
	uint8_t uuid[12];

	if (!str)
		return 0;

	chipid_read_uuid(uuid);
	sprintf(str, "%02X-%02X-%02X-%02X-%02X-%02X-%02X-%02X-%02X-%02X-%02X-%02X",
		uuid[0], uuid[1], uuid[2], uuid[3], uuid[4], uuid[5],
		uuid[6], uuid[7], uuid[8], uuid[9], uuid[10], uuid[11]);

	return 35;
}

uint16_t chipid_get_flash_size(void)
{
	uint32_t flash_size_data = *(uint32_t *)ESIG_FLASH_SIZE_ADDR;
	return (uint16_t)(flash_size_data & 0xFFFF);
}

uint16_t chipid_get_sram_size(void)
{
	chip_type_t chip_type = chipid_detect_type();

	switch (chip_type) {
	case CHIP_CH32V203C8U6:
	case CHIP_CH32V203C8T6:
	case CHIP_CH32V203K8T6:
		return 20;
	case CHIP_CH32V203RBT6:
		return 32;
	case CHIP_CH32V208WBU6:
	case CHIP_CH32V208RBT6:
		return 64;
	case CHIP_CH32V303CBT6:
		return 32;
	case CHIP_CH32V303RCT6:
	case CHIP_CH32V307VCT6:
	case CHIP_CH32V307RCT6:
	case CHIP_CH32V307WCU6:
	case CHIP_CH32V317VCT6:
	case CHIP_CH32V317WCU6:
		return 64;
	default:
		return 20;
	}
}

void chipid_get_info(void)
{
	extern uint32_t SystemCoreClock;

	chip_info.name = (char *)chipid_get_type_string();
	chip_info.sram_size = chipid_get_sram_size();
	chip_info.flash_size = chipid_get_flash_size();
	chip_info.cpu_clock = (uint8_t)(SystemCoreClock / 1000000);
	chip_info.bus_clock = chip_info.cpu_clock;
}

void chipid_print_info(void)
{
	char uuid[40];

	printf("Chip: %s\r\n", chip_info.name);
	printf("Flash: %d KB\r\n", chip_info.flash_size);
	printf("SRAM: %d KB\r\n", chip_info.sram_size);
	printf("CPU: %d MHz\r\n", chip_info.cpu_clock);

	chipid_get_uuid_string(uuid);
	printf("UUID: %s\r\n", uuid);

	printf("Chip ID: 0x%08lX\r\n", chipid_get_id());
}
