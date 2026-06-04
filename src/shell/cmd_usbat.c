/* SPDX-License-Identifier: GPL-2.0 */
#include "shell.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "FreeRTOS.h"
#include "task.h"

#ifdef CONFIG_USB_HOST
#include "usb_config.h"
#include "usbh_core.h"
#include "usbh_serial.h"

int cmd_usbat(int argc, char **argv)
{
	struct usbh_serial *serial;
	struct usbh_serial_termios termios;
	char devname[24];
	char at_buf[192];
	char resp[768];
	uint8_t read_buf[128];
	const char *port_arg;
	size_t cmd_len;
	size_t off;
	size_t resp_off;
	int ret;
	int i;
	int set_ok;
	int retry;
	int port;

	if (argc < 3) {
		printf("Usage: usbat <port|/dev/ttyUSBx|auto> <AT_command>\r\n");
		printf("Example: usbat auto AT+CSQ\r\n");
		return -1;
	}

	port_arg = argv[1];
	memset(devname, 0, sizeof(devname));
	if (strcmp(port_arg, "auto") == 0) {
#ifdef CONFIG_MCM_AT_PORT
		snprintf(devname, sizeof(devname), "%s", CONFIG_MCM_AT_PORT);
#else
		snprintf(devname, sizeof(devname), "/dev/ttyUSB0");
#endif
	} else if (strncmp(port_arg, "/dev/ttyUSB", 11) == 0) {
		snprintf(devname, sizeof(devname), "%s", port_arg);
	} else {
		port = atoi(port_arg);
		if (port < 0 || port >= CONFIG_USBHOST_MAX_SERIAL_CLASS) {
			printf("Invalid port number: %d\r\n", port);
			return -1;
		}
		snprintf(devname, sizeof(devname), "/dev/ttyUSB%d", port);
	}

	serial = usbh_serial_open(devname, USBH_SERIAL_O_RDWR);
	if (!serial) {
		printf("Failed to open %s. Is the device connected and enumerated?\r\n",
		       devname);
		return -1;
	}

	memset(&termios, 0, sizeof(termios));
	termios.baudrate = 115200;
	termios.stopbits = 0;
	termios.parity = 0;
	termios.databits = 8;
	termios.rtscts = false;
	termios.rx_timeout = 200;
	set_ok = 0;
	for (i = 0; i < 3; i++) {
		ret = usbh_serial_control(serial, USBH_SERIAL_CMD_SET_ATTR, &termios);
		if (ret >= 0) {
			set_ok = 1;
			break;
		}
		vTaskDelay(pdMS_TO_TICKS(200));
	}
	if (!set_ok) {
		printf("SET_ATTR failed on %s\r\n", devname);
		usbh_serial_close(serial);
		return -1;
	}

	/* 组装 AT 命令，自动补 CRLF */
	memset(at_buf, 0, sizeof(at_buf));
	off = 0;
	for (i = 2; i < argc; i++) {
		size_t arg_len = strlen(argv[i]);
		if (off + arg_len + 3 >= sizeof(at_buf)) {
			printf("AT command too long\r\n");
			usbh_serial_close(serial);
			return -1;
		}
		memcpy(at_buf + off, argv[i], arg_len);
		off += arg_len;
		if (i < argc - 1) {
			at_buf[off++] = ' ';
		}
	}
	if (off >= 2 && at_buf[off - 2] == '\r' && at_buf[off - 1] == '\n') {
		/* 命令已自带行结束符 */
	} else {
		at_buf[off++] = '\r';
		at_buf[off++] = '\n';
	}
	at_buf[off] = '\0';
	cmd_len = off;

	/* 发送前清理一次旧数据，避免混入上次响应 */
	for (i = 0; i < 4; i++) {
		(void)usbh_serial_read(serial, read_buf, sizeof(read_buf) - 1);
		vTaskDelay(pdMS_TO_TICKS(10));
	}

	printf("Sending to %s: %s", devname, at_buf);
	ret = usbh_serial_write(serial, at_buf, cmd_len);
	if (ret < 0) {
		printf("Write failed: %d\r\n", ret);
		usbh_serial_close(serial);
		return -1;
	}
	printf("Write success: %d bytes\r\n", ret);

	memset(resp, 0, sizeof(resp));
	resp_off = 0;
	retry = 30;
	vTaskDelay(pdMS_TO_TICKS(30));
	printf("Response:\r\n");
	while (retry > 0) {
		ret = usbh_serial_read(serial, read_buf, sizeof(read_buf) - 1);
		if (ret > 0) {
			size_t copylen = (size_t)ret;
			if (resp_off + copylen >= sizeof(resp))
				copylen = sizeof(resp) - 1 - resp_off;
			memcpy(resp + resp_off, read_buf, copylen);
			resp_off += copylen;
			resp[resp_off] = '\0';

			read_buf[ret] = '\0';
			printf("%s", read_buf);

			/* 收到数据后快速收尾 */
			if (retry > 4)
				retry = 4;
			if (strstr(resp, "\r\nOK\r\n") || strstr(resp, "\nOK\n") ||
			    strstr(resp, "\r\nERROR\r\n") || strstr(resp, "\nERROR\n")) {
				break;
			}
		} else if (ret == -14 || ret == -10 || ret == 0) {
			retry--;
		} else {
			retry--;
			printf("\r\nRead error: %d\r\n", ret);
			vTaskDelay(pdMS_TO_TICKS(50));
		}
	}

	if (resp_off == 0) {
		printf("No response received.\r\n");
	}
	printf("\r\n");

	usbh_serial_close(serial);
	return 0;
}
#endif /* CONFIG_USB_HOST */
