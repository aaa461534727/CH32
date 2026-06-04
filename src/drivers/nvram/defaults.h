#ifndef __DEFAULTS_H__
#define __DEFAULTS_H__

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 应用所有默认配置到 NVRAM（仅当对应键不存在时写入）
 */
void nvram_apply_defaults(void);

/**
 * @brief 打印当前默认配置表的内容（仅输出，不修改 NVRAM）
 * 
 * 该函数遍历默认值表，将所有键及其默认值（和类型）打印到控制台。
 * 可用于调试或信息展示。
 */
void nvram_print_defaults(void);

#ifdef __cplusplus
}
#endif

#endif /* __DEFAULTS_H__ */