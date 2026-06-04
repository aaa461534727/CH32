#ifndef __DTU_MODBUS_H__
#define __DTU_MODBUS_H__

#include <stdint.h>

void dtu_modbus_init(void);
/* Returns 1 if handled (reply sent), 0 if not targeted at us */
int dtu_modbus_poll(uint8_t *data, int len);

#endif
