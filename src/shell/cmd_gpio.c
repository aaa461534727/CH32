#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ch32v30x.h"

#ifdef CONFIG_SHELL_CMD_GPIO
int cmd_gpio(int argc, char **argv)
{
	if (argc < 3) {
		printf("Usage: gpio <set|reset|get|toggle> <PXn>\r\n");
		printf("Example: gpio set PA0\r\n");
		return 0;
	}

	char *action = argv[1];
	char *pin_str = argv[2];

	GPIO_TypeDef *port = NULL;
	uint16_t pin = 0;
	int pin_num = -1;

	if (pin_str[0] == 'P' && pin_str[1] == 'A')
		port = GPIOA;
	else if (pin_str[0] == 'P' && pin_str[1] == 'B')
		port = GPIOB;
	else if (pin_str[0] == 'P' && pin_str[1] == 'C')
		port = GPIOC;
	else if (pin_str[0] == 'P' && pin_str[1] == 'D')
		port = GPIOD;
	else if (pin_str[0] == 'P' && pin_str[1] == 'E')
		port = GPIOE;

	if (port) {
		pin_num = atoi(&pin_str[2]);
		if (pin_num >= 0 && pin_num <= 15)
			pin = (1 << pin_num);
	}

	if (port && pin > 0) {
		if (strcmp(action, "set") == 0) {
			GPIO_SetBits(port, pin);
			printf("Set %s HIGH\r\n", pin_str);
		} else if (strcmp(action, "reset") == 0) {
			GPIO_ResetBits(port, pin);
			printf("Set %s LOW\r\n", pin_str);
		} else if (strcmp(action, "get") == 0) {
			uint8_t val = GPIO_ReadInputDataBit(port, pin);
			printf("%s: %d\r\n", pin_str, val);
		} else if (strcmp(action, "toggle") == 0) {
			if (GPIO_ReadOutputDataBit(port, pin))
				GPIO_ResetBits(port, pin);
			else
				GPIO_SetBits(port, pin);
			printf("Toggled %s\r\n", pin_str);
		} else {
			printf("Unknown action: %s\r\n", action);
		}
	} else {
		printf("Invalid pin: %s\r\n", pin_str);
	}
	return 0;
}
#endif
