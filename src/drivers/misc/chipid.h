/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __CHIPID_H
#define __CHIPID_H

#include <stdint.h>

/* Chip info structure */
typedef struct {
	char *name;
	uint8_t cpu_clock;
	uint8_t bus_clock;
	uint16_t flash_size;
	uint16_t sram_size;
} chip_info_t;

extern chip_info_t chip_info;

/* Chip type enumeration */
typedef enum {
	CHIP_UNKNOWN = 0,
	CHIP_CH32V203C8U6 = 0x20300500,
	CHIP_CH32V203C8T6 = 0x20310500,
	CHIP_CH32V203K8T6 = 0x20320500,
	CHIP_CH32V203RBT6 = 0x2034050C,
	CHIP_CH32V208WBU6 = 0x2080050C,
	CHIP_CH32V208RBT6 = 0x2081050C,
	CHIP_CH32V303CBT6 = 0x30330504,
	CHIP_CH32V303RCT6 = 0x30320504,
	CHIP_CH32V307VCT6 = 0x30700508,
	CHIP_CH32V307RCT6 = 0x30720508,
	CHIP_CH32V307WCU6 = 0x30740508,
	CHIP_CH32V317VCT6 = 0x3173b508,
	CHIP_CH32V317WCU6 = 0x3174b508,
} chip_type_t;

/* API functions */
uint32_t chipid_get_id(void);
chip_type_t chipid_detect_type(void);
const char *chipid_get_type_string(void);
uint8_t chipid_read_uuid(uint8_t *uuid);
uint8_t chipid_get_uuid_string(char *str);
uint16_t chipid_get_flash_size(void);
uint16_t chipid_get_sram_size(void);
void chipid_get_info(void);
void chipid_print_info(void);

#endif /* __CHIPID_H */
