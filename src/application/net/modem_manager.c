#include "modem_manager.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>
#include "lwip/sys.h"
#include "nvram_api.h"

#include "usb_config.h"
#include "usbh_core.h"
#include "usbh_serial.h"

#ifndef CONFIG_MCM_AT_PORT
#define CONFIG_MCM_AT_PORT "/dev/ttyUSB0"
#endif

#define MODEM_MGR_TASK_NAME "modem_mgr"
#define MODEM_MGR_STACK_WORDS (4096 / 4)
#define MODEM_MGR_PRIORITY 1

#define MODEM_MGR_POLL_MS 2000
#define MODEM_MGR_INFO_INTERVAL_MS 3000
#define MODEM_MGR_CID 1

#define MODEM_AT_BAUDRATE 115200
#define MODEM_AT_RETRY_MAX 5
#define MODEM_OPEN_FAIL_BACKOFF_MS 10000
#define MODEM_AT_READY_MAX_TRIES 3

/* ========== 动态 AT 端口扫描 ========== */
/* Modem 驱动表 */
typedef struct {
    const char *name;        // 模块型号
    const char *dev_node;    // 设备节点前缀，如 "ttyUSB"
    int at_port;             // AT 端口号（例如 2 表示 ttyUSB2）
    uint16_t vid;
    uint16_t pid;
} modem_driver_t;

static const modem_driver_t g_modem_drivers[] = {
    {
        .name     = "Quectel EC25-AU",
        .dev_node = "ttyUSB",
        .at_port  = 2,
        .vid      = 0x2C7C,
        .pid      = 0x0125,
    },
    {
        .name     = "SIMCOM SIM7600CE",
        .dev_node = "ttyUSB",
        .at_port  = 2,
        .vid      = 0x1e0e,
        .pid      = 0x9001,
    },
    // 可继续添加更多模块...
};

#define MODEM_DRIVER_COUNT (sizeof(g_modem_drivers) / sizeof(g_modem_drivers[0]))
/**
 * 扫描所有已连接的 USB 设备，匹配 Modem 驱动表，
 * 返回 AT 端口号（如 2），失败返回 -1。
 */
static int modem_scan_at_port(void)
{
    for (int bus = 0; bus < CONFIG_USBHOST_MAX_BUS; bus++) {
        struct usbh_bus *bus_ptr = &g_usbhost_bus[bus];
        struct usbh_hub *roothub = &bus_ptr->hcd.roothub;

        for (int port = 0; port < roothub->nports; port++) {
            struct usbh_hubport *hport = &roothub->child[port];
            if (!hport->connected) continue;

            uint16_t vid = hport->device_desc.idVendor;
            uint16_t pid = hport->device_desc.idProduct;

            for (int i = 0; i < MODEM_DRIVER_COUNT; i++) {
                if (vid == g_modem_drivers[i].vid && pid == g_modem_drivers[i].pid) {
                    printf("[MODEM-MGR] Detected %s (VID:PID=%04X:%04X), AT port ttyUSB%d\n",
                           g_modem_drivers[i].name, vid, pid, g_modem_drivers[i].at_port);
                    return g_modem_drivers[i].at_port;
                }
            }
        }
    }
    return -1; // 未识别到模块
}

/* 动态 AT 端口路径（/dev/ttyUSBx） */
static char g_dynamic_at_port[32] = CONFIG_MCM_AT_PORT; // 默认值
static bool g_at_port_found = false;   // 是否已成功识别过模块

/* 更新动态端口，成功返回 true */
static bool modem_update_at_port(void)
{
    int port = modem_scan_at_port();
    if (port >= 0) {
        snprintf(g_dynamic_at_port, sizeof(g_dynamic_at_port), "/dev/ttyUSB%d", port);
        g_at_port_found = true;
        return true;
    }
    // 保持原有默认值，但不清除 g_at_port_found 以免永远无法识别
    return false;
}

/* 从 NVRAM 读取的蜂窝配置 */
struct modem_mgr_cfg {
	int auto_dial;
	char apn[32];
	char sim_pin[32];
	char dial_mode[16];
	char work_mode[16];
};

static TaskHandle_t g_modem_mgr_task;
/* 对外发布的 LTE 信息快照 */
static struct modem_lte_info g_modem_lte_info = { 0 };
/* 下次允许探测 Modem 的时间点（失败后回退） */
static uint32_t g_modem_next_probe_ms;
static int g_modem_last_open_err;

enum modem_open_err {
	MODEM_OPEN_ERR_NONE = 0,
	MODEM_OPEN_ERR_OPEN = 1,
	MODEM_OPEN_ERR_AT = 2,
};

/* 安全拷贝字符串，确保目标缓冲区始终以 '\0' 结束 */
static void modem_safe_string(char *dst, const char *src, size_t dst_len)
{
	size_t i = 0;
	if (!dst || dst_len == 0)
		return;
	if (!src) {
		dst[0] = '\0';
		return;
	}
	while (src[i] && i < dst_len - 1) {
		dst[i] = src[i];
		i++;
	}
	dst[i] = '\0';
}

/* 从 AT 响应里提取指定前缀的一整行 */
static int modem_read_at_line(const char *resp, const char *prefix, char *dst,
			      size_t dst_len)
{
	const char *p = strstr(resp, prefix);
	const char *e1, *e2, *e;
	size_t n;
	if (!p || dst_len == 0)
		return 0;
	e1 = strchr(p, '\r');
	e2 = strchr(p, '\n');
	if (e1 && e2)
		e = e1 < e2 ? e1 : e2;
	else
		e = e1 ? e1 : (e2 ? e2 : (p + strlen(p)));
	n = (size_t)(e - p);
	if (n >= dst_len)
		n = dst_len - 1;
	memcpy(dst, p, n);
	dst[n] = '\0';
	return (int)n;
}

/* 过滤无业务意义行（AT 回显、OK、ERROR、Revision） */
static int modem_is_ignorable_line(const char *s, size_t len)
{
	if (!s || len == 0)
		return 1;
	if ((len >= 2 && strncmp(s, "AT", 2) == 0) ||
	    (len >= 2 && strncmp(s, "OK", 2) == 0) ||
	    (len >= 5 && strncmp(s, "ERROR", 5) == 0) ||
	    (len >= 8 && strncmp(s, "Revision", 8) == 0)) {
		return 1;
	}
	return 0;
}

/* 逐行遍历 AT 响应文本 */
static const char *modem_next_line(const char *p, const char **line, size_t *len)
{
	const char *e1;
	const char *e2;
	const char *e;

	if (!p || !*p || !line || !len)
		return NULL;

	e1 = strchr(p, '\r');
	e2 = strchr(p, '\n');
	if (e1 && e2)
		e = e1 < e2 ? e1 : e2;
	else
		e = e1 ? e1 : e2;

	*line = p;
	*len = e ? (size_t)(e - p) : strlen(p);
	if (!e)
		return NULL;

	p = e + 1;
	if (*p == '\n' || *p == '\r')
		p++;
	return p;
}

/* 复制第一条有效业务行（忽略 AT/OK/ERROR 等） */
static int modem_copy_first_payload_line(const char *resp, char *dst, size_t dst_len)
{
	const char *p = resp;
	const char *line;
	size_t len;

	if (!resp || !dst || dst_len == 0)
		return 0;
	dst[0] = '\0';

	while (p && *p) {
		const char *next = modem_next_line(p, &line, &len);
		if (!modem_is_ignorable_line(line, len)) {
			size_t n = len < (dst_len - 1) ? len : (dst_len - 1);
			memcpy(dst, line, n);
			dst[n] = '\0';
			return 1;
		}
		if (!next)
			break;
		p = next;
	}
	return 0;
}

/* 复制第一条纯数字业务行（IMEI/序列号等） */
static int modem_copy_first_digits_line(const char *resp, char *dst, size_t dst_len,
					size_t min_len, size_t max_len)
{
	const char *p = resp;
	const char *line;
	size_t len;
	size_t k;

	if (!resp || !dst || dst_len == 0)
		return 0;
	dst[0] = '\0';

	while (p && *p) {
		int all_digit = 1;
		const char *next = modem_next_line(p, &line, &len);
		if (len >= min_len && len <= max_len && len < dst_len) {
			for (k = 0; k < len; k++) {
				if (line[k] < '0' || line[k] > '9') {
					all_digit = 0;
					break;
				}
			}
			if (all_digit) {
				memcpy(dst, line, len);
				dst[len] = '\0';
				return 1;
			}
		}
		if (!next)
			break;
		p = next;
	}
	return 0;
}

/* 解析 ATI 响应中的厂商/系列/型号三行信息 */
static int modem_parse_ati_lines(const char *resp, char *vendor, size_t vendor_len,
				 char *series, size_t series_len, char *model,
				 size_t model_len)
{
	const char *p = resp;
	const char *line;
	size_t len;
	int idx = 0;

	if (vendor && vendor_len)
		vendor[0] = '\0';
	if (series && series_len)
		series[0] = '\0';
	if (model && model_len)
		model[0] = '\0';

	while (p && *p) {
		const char *next = modem_next_line(p, &line, &len);
		if (!modem_is_ignorable_line(line, len)) {
			if (idx == 0 && vendor && vendor_len) {
				size_t n = len < (vendor_len - 1) ? len : (vendor_len - 1);
				memcpy(vendor, line, n);
				vendor[n] = '\0';
			} else if (idx == 1 && series && series_len) {
				size_t n = len < (series_len - 1) ? len : (series_len - 1);
				memcpy(series, line, n);
				series[n] = '\0';
			} else if (idx == 2 && model && model_len) {
				size_t n = len < (model_len - 1) ? len : (model_len - 1);
				memcpy(model, line, n);
				model[n] = '\0';
				return 3;
			}
			idx++;
		}
		if (!next)
			break;
		p = next;
	}
	return idx;
}

/* 重置 LTE 信息为默认值 */
static void modem_reset_info(struct modem_lte_info *info)
{
	snprintf(info->dev, sizeof(info->dev), "auto");
	snprintf(info->module, sizeof(info->module), "--");
	snprintf(info->sn, sizeof(info->sn), "--");
	snprintf(info->status, sizeof(info->status), "disconnected");
	snprintf(info->sim_status, sizeof(info->sim_status), "--");
	snprintf(info->iccid, sizeof(info->iccid), "--");
	snprintf(info->imei, sizeof(info->imei), "--");
	snprintf(info->attach, sizeof(info->attach), "reg_unknown");
	snprintf(info->operator_name, sizeof(info->operator_name), "--");
	snprintf(info->signal, sizeof(info->signal), "--");
	snprintf(info->network, sizeof(info->network), "--");
	snprintf(info->ip, sizeof(info->ip), "--");
	snprintf(info->error, sizeof(info->error), "init");
	info->updated_ms = sys_now();
}

/* 从 NVRAM 加载蜂窝配置 */
static void modem_mgr_load_cfg(struct modem_mgr_cfg *cfg)
{
	memset(cfg, 0, sizeof(*cfg));
	cfg->auto_dial = nvram_get_int("modem_auto_dial", 1);
	nvram_get_string("modem_apn", cfg->apn, sizeof(cfg->apn), "");
	nvram_get_string("modem_sim_pin", cfg->sim_pin, sizeof(cfg->sim_pin), "");
	nvram_get_string("modem_dial_mode", cfg->dial_mode, sizeof(cfg->dial_mode), "ecm");
	nvram_get_string("modem_work_mode", cfg->work_mode, sizeof(cfg->work_mode),
			 "router");
}

/* 判断配置是否变化，避免重复下发 AT 配置 */
static int modem_mgr_is_same_cfg(const struct modem_mgr_cfg *a,
				 const struct modem_mgr_cfg *b)
{
	return a->auto_dial == b->auto_dial && strcmp(a->apn, b->apn) == 0 &&
	       strcmp(a->sim_pin, b->sim_pin) == 0 &&
	       strcmp(a->dial_mode, b->dial_mode) == 0 &&
	       strcmp(a->work_mode, b->work_mode) == 0;
}

/* 发送单条 AT 指令并收集响应，内部含短重试 */
static int modem_mgr_send_at(struct usbh_serial *serial, const char *cmd, char *resp,
			     size_t resp_len)
{
	char cmd_buf[96];
	size_t off = 0;
	int retry = MODEM_AT_RETRY_MAX;
	uint8_t read_buf[128];

	if (!serial || !cmd || !resp || resp_len < 4)
		return -1;

	resp[0] = '\0';
	snprintf(cmd_buf, sizeof(cmd_buf), "%s\r\n", cmd);
	if (usbh_serial_write(serial, cmd_buf, strlen(cmd_buf)) < 0)
		return -1;

	vTaskDelay(pdMS_TO_TICKS(20));

	while (retry > 0 && off < resp_len - 1) {
		int ret = usbh_serial_read(serial, read_buf, sizeof(read_buf) - 1);
		if (ret > 0) {
			int copylen = ret;
			read_buf[ret] = '\0';
			if ((size_t)copylen > (resp_len - 1 - off))
				copylen = (int)(resp_len - 1 - off);
			memcpy(resp + off, read_buf, (size_t)copylen);
			off += (size_t)copylen;
			resp[off] = '\0';
			retry = 2;
			if (strstr(resp, "\nOK\n") || strstr(resp, "\r\nOK\r\n") ||
			    strstr(resp, "\r\nOK\n") || strstr(resp, "\nERROR\n") ||
			    strstr(resp, "\r\nERROR\r\n") || strstr(resp, "\r\nERROR\n")) {
				break;
			}
		} else if (ret == 0 || ret == -14 || ret == -10) {
			retry--;
			vTaskDelay(pdMS_TO_TICKS(10));
		} else {
			retry--;
			vTaskDelay(pdMS_TO_TICKS(10));
		}
	}

	resp[off] = '\0';
	return (int)off;
}

/* 仅关注成功/失败的 AT 发送包装 */
static int modem_mgr_send_ok(struct usbh_serial *serial, const char *cmd)
{
	char resp[256];
	int ret = modem_mgr_send_at(serial, cmd, resp, sizeof(resp));
	if (ret < 0 || strstr(resp, "ERROR"))
		return -1;
	return 0;
}

/* 打开 AT 端口并完成串口参数与就绪探测 */
static struct usbh_serial *modem_mgr_open_at_port(void)
{
	struct usbh_serial *serial;
	struct usbh_serial_termios termios = {0};
	char resp[96];
	int set_ret = -1;

	// 每次打开前尝试更新端口（如果之前没成功，或者可以总是尝试）
	if (!g_at_port_found) {
		modem_update_at_port();
	}
	// 使用动态端口打开
    	serial = usbh_serial_open(g_dynamic_at_port, USBH_SERIAL_O_RDWR);
	g_modem_last_open_err = MODEM_OPEN_ERR_NONE;
	if (!serial) {
		// 如果打开失败，可能端口不对或设备还没准备好，可以再扫描一次
		if (!g_at_port_found) {
		modem_update_at_port();
		serial = usbh_serial_open(g_dynamic_at_port, USBH_SERIAL_O_RDWR);
		}
		if (!serial) {
		g_modem_last_open_err = MODEM_OPEN_ERR_OPEN;
		return NULL;
		}
	}

	memset(&termios, 0, sizeof(termios));
	termios.baudrate = MODEM_AT_BAUDRATE;
	termios.stopbits = USBH_SERIAL_STOPBITS_1;
	termios.parity = USBH_SERIAL_PARITY_NONE;
	termios.databits = USBH_SERIAL_DATABITS_8;
	termios.rtscts = false;
	termios.rx_timeout = 500;
	for (int i = 0; i < MODEM_AT_READY_MAX_TRIES; i++) {
		set_ret = usbh_serial_control(serial, USBH_SERIAL_CMD_SET_ATTR, &termios);
		if (set_ret >= 0) {
			break;
		}
		printf("[MODEM-MGR] set termios retry %d/%d ret=%d\n", i + 1,
		       MODEM_AT_READY_MAX_TRIES, set_ret);
		if (i + 1 >= MODEM_AT_READY_MAX_TRIES)
			break;
		vTaskDelay(pdMS_TO_TICKS(1000));
	}
	if (set_ret < 0) {
		printf("[MODEM-MGR] set termios failed ret=%d\n", set_ret);
		g_modem_last_open_err = MODEM_OPEN_ERR_AT;
		usbh_serial_close(serial);
		return NULL;
	}

	/*
	 * USB 枚举成功不代表 AT 栈已就绪。
	 * 按 1 秒间隔探测 AT，最多等待约 1~3 秒。
	 */
	for (int i = 0; i < MODEM_AT_READY_MAX_TRIES; i++) {
		if (modem_mgr_send_at(serial, "AT", resp, sizeof(resp)) > 0 &&
		    strstr(resp, "OK")) {
			return serial;
		}
		vTaskDelay(pdMS_TO_TICKS(1000));
	}

	g_modem_last_open_err = MODEM_OPEN_ERR_AT;
	usbh_serial_close(serial);
	return NULL;
}

/* 按当前配置下发拨号相关 AT 参数 */
static void modem_mgr_apply_cfg(struct usbh_serial *serial, const struct modem_mgr_cfg *cfg)
{
	char cmd[128];
	int mode = (strcmp(cfg->dial_mode, "rndis") == 0) ? 0 : 1;

	/* 检查AT状态 */
	(void)modem_mgr_send_ok(serial, "AT");
	(void)modem_mgr_send_ok(serial, "ATE0");

	/* 如果有PIN锁定，先解锁 */
	if (cfg->sim_pin[0]) {
		snprintf(cmd, sizeof(cmd), "AT+CPIN=\"%s\"", cfg->sim_pin);
		(void)modem_mgr_send_ok(serial, cmd);
	}

	/* 设置APN */
	if (cfg->apn[0]) {
		snprintf(cmd, sizeof(cmd), "AT+CGDCONT=%d,\"IPV4V6\",\"%s\"", MODEM_MGR_CID,
			 cfg->apn);
		(void)modem_mgr_send_ok(serial, cmd);
	}

	/* 设置当前网卡拨号模式，ECM/RNDIS */
	snprintf(cmd, sizeof(cmd), "AT+MDIALUPCFG=\"mode\",%d", mode);
	(void)modem_mgr_send_ok(serial, cmd);

	/* 关闭模块通电自动拨号 */
	(void)modem_mgr_send_ok(serial, "AT+MUECONFIG=\"autoconn\",0");

	/* 激活数据链路，连接网络 */
	if (cfg->auto_dial) {
		snprintf(cmd, sizeof(cmd), "AT+MDIALUP=%d,1", MODEM_MGR_CID);
		(void)modem_mgr_send_ok(serial, cmd);
	} else if (!cfg->auto_dial) {
		snprintf(cmd, sizeof(cmd), "AT+MDIALUP=%d,0", MODEM_MGR_CID);
		(void)modem_mgr_send_ok(serial, cmd);
	}
}

/* 周期刷新 LTE 状态快照 */
static void modem_mgr_refresh_info(void)
{
	struct modem_lte_info next_info;
	struct usbh_serial *serial;
	char resp[256];
	char line[128];
	int n, rssi = -1;
	uint32_t now = sys_now();

	/* 采样节流，避免高频轮询占用串口 */
	if ((now - g_modem_lte_info.updated_ms) < MODEM_MGR_INFO_INTERVAL_MS &&
	    g_modem_lte_info.updated_ms) {
		return;
	}

	modem_reset_info(&next_info);
	modem_safe_string(next_info.dev, CONFIG_MCM_AT_PORT, sizeof(next_info.dev));
	/* 失败回退窗口内不发起探测 */
	if (sys_now() < g_modem_next_probe_ms) {
		snprintf(next_info.error, sizeof(next_info.error), "probe_backoff");
		taskENTER_CRITICAL();
		g_modem_lte_info = next_info;
		taskEXIT_CRITICAL();
		return;
	}
	serial = modem_mgr_open_at_port();
	if (!serial) {
		snprintf(next_info.status, sizeof(next_info.status), "device_not_found");
		snprintf(next_info.error, sizeof(next_info.error), "at_no_response");
		g_modem_next_probe_ms = sys_now() + MODEM_OPEN_FAIL_BACKOFF_MS;
		taskENTER_CRITICAL();
		g_modem_lte_info = next_info;
		taskEXIT_CRITICAL();
		return;
	}
	g_modem_next_probe_ms = 0;
	snprintf(next_info.error, sizeof(next_info.error), "ok");

	/* 1) 读取模块身份信息 */
	if (modem_mgr_send_at(serial, "ATI", resp, sizeof(resp)) > 0) {
		char ati_vendor[48] = { 0 };
		char ati_series[48] = { 0 };
		char ati_model[48] = { 0 };
		int ati_lines = modem_parse_ati_lines(resp, ati_vendor, sizeof(ati_vendor),
						      ati_series, sizeof(ati_series), ati_model,
						      sizeof(ati_model));
		if (ati_lines >= 3 && ati_model[0]) {
			modem_safe_string(next_info.module, ati_model, sizeof(next_info.module));
		} else if (ati_lines >= 2 && ati_series[0]) {
			modem_safe_string(next_info.module, ati_series, sizeof(next_info.module));
		} else if (ati_lines >= 1 && ati_vendor[0]) {
			modem_safe_string(next_info.module, ati_vendor, sizeof(next_info.module));
		}
	}

	if (modem_mgr_send_at(serial, "AT+GSN=0", resp, sizeof(resp)) > 0) {
		(void)modem_copy_first_payload_line(resp, next_info.sn, sizeof(next_info.sn));
	}

	/* 2) 读取 SIM 状态与卡信息 */
	if (modem_mgr_send_at(serial, "AT+CPIN?", resp, sizeof(resp)) > 0) {
		if (modem_read_at_line(resp, "+CPIN:", line, sizeof(line)) > 0) {
			if (strstr(line, "READY"))
				snprintf(next_info.sim_status, sizeof(next_info.sim_status), "ready");
			else if (strstr(line, "SIM PIN"))
				snprintf(next_info.sim_status, sizeof(next_info.sim_status),
					 "pin_required");
			else if (strstr(line, "SIM PUK"))
				snprintf(next_info.sim_status, sizeof(next_info.sim_status),
					 "puk_required");
			else if (strstr(line, "NOT INSERTED"))
				snprintf(next_info.sim_status, sizeof(next_info.sim_status),
					 "not_inserted");
			else
				modem_safe_string(next_info.sim_status, line,
						  sizeof(next_info.sim_status));
		}
	}

	/* ICCID 优先 +ICCID，失败回退 +CCID */
	if (modem_mgr_send_at(serial, "AT+ICCID", resp, sizeof(resp)) <= 0 ||
	    strstr(resp, "ERROR")) {
		(void)modem_mgr_send_at(serial, "AT+CCID", resp, sizeof(resp));
	}
	line[0] = '\0';
	if (modem_read_at_line(resp, "+ICCID:", line, sizeof(line)) == 0)
		(void)modem_read_at_line(resp, "+CCID:", line, sizeof(line));
	if (line[0]) {
		const char *p = strchr(line, ':');
		int i = 0;
		if (p)
			p++;
		else
			p = line;
		while (*p == ' ' || *p == '"')
			p++;
		while (*p && *p != '"' && *p != '\r' && *p != '\n' &&
		       i < (int)sizeof(next_info.iccid) - 1) {
			next_info.iccid[i++] = *p++;
		}
		next_info.iccid[i] = '\0';
	}

	/* IMEI 优先 +GSN，失败回退 +CGSN */
	if (modem_mgr_send_at(serial, "AT+GSN=1", resp, sizeof(resp)) > 0) {
		line[0] = '\0';
		if (modem_read_at_line(resp, "+GSN:", line, sizeof(line)) > 0) {
			const char *p = strchr(line, ':');
			int i = 0;
			if (p)
				p++;
			else
				p = line;
			while (*p == ' ')
				p++;
			while (*p >= '0' && *p <= '9' && i < (int)sizeof(next_info.imei) - 1) {
				next_info.imei[i++] = *p++;
			}
			next_info.imei[i] = '\0';
		}
	}
	if (strcmp(next_info.imei, "--") == 0 &&
	    modem_mgr_send_at(serial, "AT+CGSN", resp, sizeof(resp)) > 0) {
		(void)modem_copy_first_digits_line(resp, next_info.imei,
						   sizeof(next_info.imei), 14, 19);
	}

	/* 3) 读取运营商、驻网、信号和 PDP 地址 */
	if (modem_mgr_send_at(serial, "AT+COPS?", resp, sizeof(resp)) > 0) {
		if (modem_read_at_line(resp, "+COPS:", line, sizeof(line)) > 0) {
			int fmt = 0, act = -1;
			const char *q1 = strchr(line, '"');
			if (q1) {
				const char *q2 = strchr(q1 + 1, '"');
				if (q2) {
					size_t qn = (size_t)(q2 - (q1 + 1));
					if (qn >= sizeof(next_info.operator_name))
						qn = sizeof(next_info.operator_name) - 1;
					memcpy(next_info.operator_name, q1 + 1, qn);
					next_info.operator_name[qn] = '\0';
				}
			}
			if (sscanf(line, "+COPS: %*d,%d,%*[^,],%d", &fmt, &act) == 2) {
				if (act == 7 || act == 9)
					snprintf(next_info.network, sizeof(next_info.network), "LTE");
				else if (act == 2)
					snprintf(next_info.network, sizeof(next_info.network), "UTRAN");
				else if (act == 0)
					snprintf(next_info.network, sizeof(next_info.network), "GSM");
			}
		}
	}

	if (modem_mgr_send_at(serial, "AT+CEREG?", resp, sizeof(resp)) > 0) {
		if (modem_read_at_line(resp, "+CEREG:", line, sizeof(line)) > 0) {
			int nval = 0, stat = 0;
			if (sscanf(line, "+CEREG: %d,%d", &nval, &stat) == 2) {
				if (stat == 1 || stat == 5) {
					snprintf(next_info.status, sizeof(next_info.status), "connected");
					snprintf(next_info.attach, sizeof(next_info.attach), "reg_ok");
				} else if (stat == 0 || stat == 2 || stat == 3 || stat == 4) {
					snprintf(next_info.attach, sizeof(next_info.attach), "reg_failed");
				}
			}
		}
	}

	if (modem_mgr_send_at(serial, "AT+CSQ", resp, sizeof(resp)) > 0) {
		if (modem_read_at_line(resp, "+CSQ:", line, sizeof(line)) > 0) {
			if (sscanf(line, "+CSQ: %d", &rssi) == 1 && rssi >= 0 && rssi <= 31) {
				snprintf(next_info.signal, sizeof(next_info.signal), "%d (%d dBm)",
					 rssi, -113 + 2 * rssi);
			}
		}
	}

	if (modem_mgr_send_at(serial, "AT+CGPADDR=1", resp, sizeof(resp)) > 0) {
		if (modem_read_at_line(resp, "+CGPADDR:", line, sizeof(line)) > 0) {
			const char *comma = strchr(line, ',');
			if (comma) {
				comma++;
				while (*comma == ' ' || *comma == '"')
					comma++;
				n = 0;
				while (comma[n] && comma[n] != '"' && comma[n] != '\r' &&
				       comma[n] != '\n' && n < (int)sizeof(next_info.ip) - 1) {
					next_info.ip[n] = comma[n];
					n++;
				}
				next_info.ip[n] = '\0';
				if (n > 0)
					snprintf(next_info.status, sizeof(next_info.status), "connected");
			}
		}
	}

	next_info.updated_ms = sys_now();
	usbh_serial_close(serial);
	taskENTER_CRITICAL();
	g_modem_lte_info = next_info;
	taskEXIT_CRITICAL();
}

/* 后台任务：处理配置变化并刷新 LTE 信息 */
static void modem_manager_task(void *arg)
{
	struct modem_mgr_cfg cfg;
	struct modem_mgr_cfg last_cfg;
	int has_last_cfg = 0;
	uint32_t loop_count = 0;
	(void)arg;

	modem_reset_info(&g_modem_lte_info);
	memset(&last_cfg, 0, sizeof(last_cfg));

	for (;;) {
		struct usbh_serial *serial = NULL;
		int need_apply = 0;

		modem_mgr_load_cfg(&cfg);
		if (!has_last_cfg || !modem_mgr_is_same_cfg(&cfg, &last_cfg))
			need_apply = 1;
		if ((loop_count % 15) == 0)
			need_apply = 1;

		if (need_apply) {
			/* 回退期间跳过配置下发，防止失败重试过于频繁 */
			if (sys_now() < g_modem_next_probe_ms)
				goto next_round;
			serial = modem_mgr_open_at_port();
			if (serial) {
				modem_mgr_apply_cfg(serial, &cfg);
				usbh_serial_close(serial);
				last_cfg = cfg;
				has_last_cfg = 1;
				g_modem_next_probe_ms = 0;
			} else {
				g_modem_next_probe_ms =
					sys_now() + MODEM_OPEN_FAIL_BACKOFF_MS;
			}
		}

next_round:
		modem_mgr_refresh_info();
		loop_count++;
		vTaskDelay(pdMS_TO_TICKS(MODEM_MGR_POLL_MS));
	}
}

/* 线程安全读取当前 LTE 信息快照 */
void modem_manager_get_lte_info(struct modem_lte_info *info)
{
	if (!info)
		return;
	taskENTER_CRITICAL();
	*info = g_modem_lte_info;
	taskEXIT_CRITICAL();
}

/* 启动 modem_manager 后台任务（重复调用安全） */
void modem_manager_start_task(void)
{
	if (g_modem_mgr_task)
		return;
	if (xTaskCreate(modem_manager_task, MODEM_MGR_TASK_NAME, MODEM_MGR_STACK_WORDS,
			NULL, MODEM_MGR_PRIORITY, &g_modem_mgr_task) != pdPASS) {
		printf("[MODEM-MGR] task create failed\n");
		g_modem_mgr_task = NULL;
	} else {
		printf("[MODEM-MGR] task started, default AT port: %s\n", CONFIG_MCM_AT_PORT);
	}
}
