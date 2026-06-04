#include "nvram_api.h"
#include "defaults.h"
#include <string.h>

/* 默认值类型 */
typedef enum {
    NVRAM_DEFAULT_TYPE_INT,     /**< 整型默认值 */
    NVRAM_DEFAULT_TYPE_STRING   /**< 字符串默认值 */
} nvram_default_type_t;

/* 默认值条目结构 */
typedef struct {
    const char *key;            /**< 键名 */
    nvram_default_type_t type;  /**< 值类型 */
    union {
        int int_val;            /**< 整型值 */
        const char *str_val;    /**< 字符串值 */
    } value;
} nvram_default_item_t;

/* ========== 用户自定义默认值表 ========== */
/* 在此添加或修改您的默认配置项 */
static const nvram_default_item_t g_nvram_defaults[] = {
    //mqtt
	{"mqtt_enable", NVRAM_DEFAULT_TYPE_INT, .value.int_val = 1},
	{"mqtt_client_id", NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "test-client"},
	{"mqtt_broker",   NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "broker.emqx.io"},
	{"mqtt_port", NVRAM_DEFAULT_TYPE_INT, .value.int_val = 1883},
	{"mqtt_topic", NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "bob/status"},
	{"mqtt_interval", NVRAM_DEFAULT_TYPE_INT, .value.int_val = 60},

#ifdef CONFIG_USE_ROUTER
    /*路由模式的配置，模组上网，网口做lan*/
    //dhcp服务器
    {"dhcps_enable",NVRAM_DEFAULT_TYPE_INT, .value.int_val = 1},
    {"dhcps_use_local_gw",NVRAM_DEFAULT_TYPE_INT,.value.int_val = 1},//使用设备ip作为下行网关
    {"dhcps_start",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "192.168.1.100"},
    {"dhcps_end",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "192.168.1.150"},
    {"dhcps_gateway",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "192.168.1.1"},
    {"dhcps_dns",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "114.114.114.114"},
    {"dhcps_dns2",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "223.6.6.6"},
    {"dhcps_lease_min",NVRAM_DEFAULT_TYPE_INT, .value.int_val = 120},
    //wan router proio (need static ip)
    {"modem_work_mode",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "router"},
    {"net_priority",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "lte"},
    {"net_dhcp", NVRAM_DEFAULT_TYPE_INT, .value.int_val = 0},
    {"net_ip",   NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "192.168.1.10"},
#endif 
    
#ifdef CONFIG_USE_WAN
    /*网口上网，网口做wan*/
    {"modem_work_mode",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "phy"},
    {"net_priority",NVRAM_DEFAULT_TYPE_STRING, .value.str_val = "eth"},
    {"net_dhcp", NVRAM_DEFAULT_TYPE_INT, .value.int_val = 1},
#endif

};

/* 计算默认值表条目数 */
#define NVRAM_DEFAULTS_COUNT (sizeof(g_nvram_defaults) / sizeof(g_nvram_defaults[0]))

/* ========== 辅助函数：检查指定键是否已存在于 NVRAM ========== */
static int key_exists(const char *key)
{
    char dummy[1];          // 临时缓冲区，仅用于存在性检查
    size_t len = sizeof(dummy);
    // 尝试读取，成功则键存在
    return (nvram_get(key, dummy, &len) == 0) ? 1 : 0;
}

/* ========== 应用所有默认值 ========== */
void nvram_apply_defaults(void)
{
    for (unsigned int i = 0; i < NVRAM_DEFAULTS_COUNT; i++) {
        const nvram_default_item_t *item = &g_nvram_defaults[i];

        // 如果键已存在，跳过，避免覆盖用户配置
        if (key_exists(item->key)) {
            continue;
        }

        // 根据类型写入默认值
        if (item->type == NVRAM_DEFAULT_TYPE_INT) {
            nvram_set_int(item->key, item->value.int_val);
        } else {
            nvram_set_string(item->key, item->value.str_val);
        }
    }
}

/* ========== 打印所有默认配置项 ========== */
void nvram_print_defaults(void)
{
    printf("[NVRAM] Default configuration table:\r\n");
    for (unsigned int i = 0; i < NVRAM_DEFAULTS_COUNT; i++) {
        const nvram_default_item_t *item = &g_nvram_defaults[i];

        if (item->type == NVRAM_DEFAULT_TYPE_INT) {
            printf("  [%s] = %d (int)\r\n", item->key, item->value.int_val);
        } else {
            printf("  [%s] = %s (string)\r\n", item->key, item->value.str_val);
        }
    }
}