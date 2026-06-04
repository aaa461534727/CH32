#include "dtu_modbus.h"
#include "dtu_adc.h"
#ifdef CONFIG_APP_DTU_GPS_ENABLE
#include "dtu_gps.h"
#endif
#include "uart_driver.h"
#include "product_config.h"
#include <string.h>

#ifdef CONFIG_APP_DTU_MODBUS_ENABLE

/* Macros */
#define MODBUS_READ_HOLDING_REGISTERS 0x03
#define MODBUS_READ_INPUT_REGISTERS 0x04

/* UART Macros (Reuse Passthrough UART for now, or make configurable?) 
 * The task loop in dtu_main.c will call us with buffer, but we need to send reply.
 * We'll use PASS_UART_PUTCHAR.
 */
#if defined(CONFIG_APP_DTU_Passthrough_USE_UART3)
extern void uart3_putchar(uint8_t ch);
#define MODBUS_PUTCHAR(c) uart3_putchar(c)
#else
extern void uart2_putchar(uint8_t ch);
#define MODBUS_PUTCHAR(c) uart2_putchar(c)
#endif

// We need the Kconfig address, but it might not be in header if not generated yet.
// We'll use a default or nvram if available.
static uint8_t g_modbus_addr = 1;

static uint16_t crc16(uint8_t *buffer, uint16_t buffer_length)
{
	uint16_t crc = 0xFFFF;
	for (int pos = 0; pos < buffer_length; pos++) {
		crc ^= (uint16_t)buffer[pos];
		for (int i = 8; i != 0; i--) {
			if ((crc & 0x0001) != 0) {
				crc >>= 1;
				crc ^= 0xA001;
			} else {
				crc >>= 1;
			}
		}
	}
	return crc;
}

void dtu_modbus_init(void)
{
#ifdef CONFIG_APP_DTU_MODBUS_ADDR
	g_modbus_addr = CONFIG_APP_DTU_MODBUS_ADDR;
#endif
	// Also check NVRAM?
	// g_modbus_addr = nvram_get_int("mb_addr", g_modbus_addr);
}

static void send_reply(uint8_t *buf, int len)
{
	uint16_t crc = crc16(buf, len);
	buf[len++] = crc & 0xFF;
	buf[len++] = (crc >> 8) & 0xFF;

	for (int i = 0; i < len; i++) {
		MODBUS_PUTCHAR(buf[i]);
	}
}

int dtu_modbus_poll(uint8_t *data, int len)
{
	if (len < 4)
		return 0; // Too short

	uint8_t addr = data[0];
	uint8_t func = data[1];

	if (addr != g_modbus_addr)
		return 0;

	// Verify CRC of request
	uint16_t rx_crc = data[len - 2] | (data[len - 1] << 8);
	uint16_t calc_crc = crc16(data, len - 2);
	if (rx_crc != calc_crc)
		return 0; // Bad CRC

	// Prepare Response Buffer
	uint8_t rep[256];
	int rep_len = 0;
	rep[0] = addr;
	rep[1] = func;

	if (func == MODBUS_READ_HOLDING_REGISTERS ||
	    func == MODBUS_READ_INPUT_REGISTERS) {
		uint16_t start_reg = (data[2] << 8) | data[3];
		uint16_t count = (data[4] << 8) | data[5];

		if (count > 64)
			return 0; // Too many

		rep[2] = count * 2; // Byte count
		rep_len = 3;

		for (int i = 0; i < count; i++) {
			uint16_t reg_idx = start_reg + i;
			uint16_t val = 0;

			/* Register Map:
             * 0: Internal Temp (x100)
             * 1: Internal Vref (x100)
             * 2: GPS Lat High
             * 3: GPS Lat Low (x10000)
             * 4: GPS Lon High
             * 5: GPS Lon Low (x10000)
             * 6: Satellites
             */
			switch (reg_idx) {
			case 0:
				val = (int16_t)(dtu_adc_get_temp() * 100);
				break;
			case 1:
				val = (uint16_t)(dtu_adc_get_vref() * 100);
				break;
			case 2:
#ifdef CONFIG_APP_DTU_GPS_ENABLE
				val = (int16_t)g_gps_data.latitude;
#endif
				break;
			case 3:
#ifdef CONFIG_APP_DTU_GPS_ENABLE
				val = (int16_t)((g_gps_data.latitude -
						 (int)g_gps_data.latitude) *
						10000);
#endif
				break;
			case 4:
#ifdef CONFIG_APP_DTU_GPS_ENABLE
				val = (int16_t)g_gps_data.longitude;
#endif
				break;
			case 5:
#ifdef CONFIG_APP_DTU_GPS_ENABLE
				val = (int16_t)((g_gps_data.longitude -
						 (int)g_gps_data.longitude) *
						10000);
#endif
				break;
			case 6:
#ifdef CONFIG_APP_DTU_GPS_ENABLE
				val = g_gps_data.satellites;
#endif
				break;
			default:
				val = 0;
				break;
			}

			rep[rep_len++] = (val >> 8) & 0xFF;
			rep[rep_len++] = val & 0xFF;
		}

		send_reply(rep, rep_len);
		return 1;
	}

	return 0; // Not handled
}

#else

void dtu_modbus_init(void)
{
}
int dtu_modbus_poll(uint8_t *data, int len)
{
	return 0;
}

#endif
