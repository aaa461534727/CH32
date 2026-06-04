#ifndef __LED_DRIVER_H
#define __LED_DRIVER_H

#include <stdint.h>

/**
 * @brief Initialize the LED driver
 * 
 * Configures the GPIO pin specified by CONFIG_DRIVER_LED_GPIO_NUMBER (on GPIOA)
 * and starts a FreeRTOS task to blink the LED every 500ms.
 * 
 * @return 0 on success
 */
int gpio_led_init(void);

#endif /* __LED_DRIVER_H */
