#include <stdio.h>
#include <string.h>
#include "usbh_core.h"

#ifdef CONFIG_USB_HOST

int cmd_usb_host(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: usb <info|reset|list>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "info") == 0) {
		printf("USB Host Driver Status:\r\n");
		printf("  - Controller: CH32V30x USBHS\r\n");
		extern volatile uint32_t g_usbhs_irq_cnt;
		extern volatile uint32_t g_usbhs_detect_cnt;
		extern volatile uint8_t g_port_change;
		extern volatile uint32_t g_usbhs_init_step;
		printf("  - IRQ Count: %u\r\n", g_usbhs_irq_cnt);
		printf("  - Detect Count: %u\r\n", g_usbhs_detect_cnt);
		printf("  - Port Change: %u\r\n", g_port_change);
		printf("  - Init Step: %u\r\n", g_usbhs_init_step);
	} else if (strcmp(argv[1], "reset") == 0) {
		printf("Resetting USB Host...\r\n");
	} else if (strcmp(argv[1], "list") == 0) {
		printf("Scanning for devices...\r\n");
		char *lsusb_argv[] = { "lsusb", "-t", NULL };
		lsusb(2, lsusb_argv);
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}

	return 0;
}

#endif
