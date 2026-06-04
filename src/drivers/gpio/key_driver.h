#ifndef __KEY_DRIVER_H
#define __KEY_DRIVER_H

#include <stdint.h>

/**
 * @brief Initialize the Key driver
 * 
 * Configures the GPIO pin specified by Kconfig.
 * Starts a polling task to detect short/long presses.
 * 
 * @return 0 on success
 */
int gpio_key_init(void);

#endif /* __KEY_DRIVER_H */
