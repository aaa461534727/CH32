#include "dtu.h"
#include "lwip/apps/httpd.h"
#include "lwip/apps/fs.h"
#include "lwip/def.h"
#include "lwip/mem.h"
#include "lwip/sys.h"
#include "lwip/opt.h"
#include "ch32v30x.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <nvram_api.h>
#include <lwip/netif.h>
#include <lwip/ip_addr.h>
#include <chipid.h>
#include <product_config.h>
#include "rtc.h"

extern struct netif lwip_netif;
extern chip_info_t chip_info;

/* Session Management */
// int g_logged_in = 0;
// uint32_t g_last_activity = 0;
extern volatile int g_logged_in;
extern volatile uint32_t g_last_activity;
#define SESSION_TIMEOUT_MS (5 * 60 * 1000)

static const char *HTML_REDIRECT_LOGIN =
	"<html><head><meta http-equiv='refresh' content='0;url=/login.html'></head><body>Redirecting to login...</body></html>";

/* File Handling */
int fs_open_custom(struct fs_file *file, const char *name)
{
	/* Check Session Timeout */
	if (g_logged_in && (sys_now() - g_last_activity > SESSION_TIMEOUT_MS)) {
		g_logged_in = 0;
	}

	/* Protected Pages Check */
	if (!g_logged_in &&
	    (strcmp(name, "/index.html") == 0 ||
	     strcmp(name, "/config.html") == 0 ||
	     strcmp(name, "/network.html") == 0 ||
	     strcmp(name, "/system.html") == 0 || strcmp(name, "/") == 0)) {
		file->data = HTML_REDIRECT_LOGIN;
		file->len = strlen(HTML_REDIRECT_LOGIN);
		file->index = 0;
		file->flags = 0;
		return 1;
	}

	/* Update Activity on valid access to protected or public pages */
	if (g_logged_in) {
		g_last_activity = sys_now();
	}

	/* Allow standard FS to handle the file */
	return 0;
}

void fs_close_custom(struct fs_file *file)
{
	(void)file;
}

int fs_read_custom(struct fs_file *file, char *buffer, int count)
{
	int read;

	if (file->index >= file->len) {
		return FS_READ_EOF;
	}

	read = file->len - file->index;
	if (read > count) {
		read = count;
	}
	if (read > 512) {
		read = 512;
	}
	memcpy(buffer, (file->data + file->index), read);
	file->index += read;
	return read;
}

/* CGI Handlers */
static const char *cgi_logout_handler(int iIndex, int iNumParams,
				      char *pcParam[], char *pcValue[])
{
	g_logged_in = 0;
	return "/login.html";
}

static const tCGI g_pCGIs[] = { { "/api/logout", cgi_logout_handler } };

void dtu_web_init(void)
{
	http_set_cgi_handlers(g_pCGIs, 1);
}
