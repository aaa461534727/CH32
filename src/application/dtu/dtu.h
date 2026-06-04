#ifndef __DTU_H__
#define __DTU_H__

void dtu_init(void);
void dtu_web_init(void);
#include <stdint.h>
#include <stdbool.h>

/* Configuration Structure (Saved in NVRAM) */
typedef struct {
	uint8_t mode; /* 0=TCP(Ser2Net), 1=MQTT, 2=WebTerm */
	uint32_t baud_rate; /* UART Baudrate */
	uint16_t local_port; /* TCP Port for Mode 0 */

	/* MQTT Config */
	char mqtt_broker[64];
	uint16_t mqtt_port;
	char mqtt_client_id[32];
	char mqtt_user[32];
	char mqtt_pass[32];
	char mqtt_topic_pub[64];
	char mqtt_topic_sub[64];

	/* Web Auth */
	char web_user[16];
	char web_pass[16];
} serial_server_config_t;

/* Global Config Instance */
extern serial_server_config_t g_ser_config;

/* API */
void serial_server_init(void);
void serial_server_load_config(void);
void serial_server_save_config(void);
void serial_server_apply_config(void);

/* Enumerations */
enum { SER_MODE_TCP = 0, SER_MODE_MQTT, SER_MODE_WEBTERM };

/* Session Management */
extern volatile int g_logged_in;
extern volatile uint32_t g_last_activity;
#define SESSION_TIMEOUT_MS (5 * 60 * 1000)

#endif
