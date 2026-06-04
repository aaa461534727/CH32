#ifndef MODEM_MANAGER_H
#define MODEM_MANAGER_H

#include <stdint.h>

/* 4G 模组状态快照（用于 WebSocket/状态页读取） */
struct modem_lte_info {
	char dev[16];		 /* AT 端口名 */
	char module[48];	 /* 模组型号 */
	char sn[32];		 /* 模组序列号 */
	char status[20];	 /* 链路状态（connected/disconnected） */
	char sim_status[20];	 /* SIM 状态 */
	char iccid[28];	 /* ICCID */
	char imei[20];	 /* IMEI */
	char attach[20];	 /* 驻网状态 */
	char operator_name[32]; /* 运营商 */
	char signal[24];	 /* 信号强度描述 */
	char network[24];	 /* 网络制式 */
	char ip[24];		 /* 蜂窝侧 IP */
	char error[32];	 /* 最近错误码文本 */
	uint32_t updated_ms;	 /* 最近更新时间（ms） */
};

/* 启动 modem_manager 后台任务（重复调用安全） */
void modem_manager_start_task(void);
/* 获取最新 LTE 信息快照（内部已做临界区保护） */
void modem_manager_get_lte_info(struct modem_lte_info *info);

#endif
