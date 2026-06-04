#ifndef __IPSEC_H__
#define __IPSEC_H__

#include <stdint.h>
#include "ipsec_proc.h"

typedef enum
{
    IPSEC_SUB_PROTO_TCP = 6,
    IPSEC_SUB_PROTO_UDP = 17
} IPSEC_SUB_PROTO;

typedef enum
{
    IPSEC_ENCRYPTION_NULL,
    IPSEC_ENCRYPTION_AES_CTR_128,
    IPSEC_ENCRYPTION_AES_CBC_128,
    IPSEC_ENCRYPTION_AES_CBC_192,
    IPSEC_ENCRYPTION_AES_CBC_256,
    IPSEC_ENCRYPTION_3DES,
    IPSEC_ENCRYPTION_MAX
} IPSEC_ENCRYPTION_TYPE;

typedef enum
{
    IPSEC_INTEGRITY_HMAC_MD5_96,
    IPSEC_INTEGRITY_HMAC_SHA1_96,
    IPSEC_INTEGRITY_AES_XCBC_MAC_96,
    IPSEC_INTEGRITY_MAX
} IPSEC_INTEGRITY_TYPE;

/**
 * @brief 根据参数创建ipsec链接，配置ipsec sa，ipsec通信协议是esp，不支持ah
 *
 * @param is_ipv6 是否为ipv6连接
 * @param my_addr_str 本端ip地址
 * @param my_port 本端端口
 * @param peer_addr_str 对端ip地址
 * @param peer_port 对端端口
 * @param protocol 传输协议（TCP/UDP）
 * @param spi_c 本端SPI
 * @param spi_s 对端SPI
 * @param encryption 加密算法
 * @param integrity 完整性校验算法
 * @param ik 完整性校验密钥
 * @param ck 加解密密钥
 * @param use_transport_mode 是否使用ipsec传输模式
 * @return int 创建的ipsec链接的序号
 */
int create_ipsec_communication(int is_ipv6, char *my_addr_str, uint16_t my_port, char *peer_addr_str, uint16_t peer_port, IPSEC_SUB_PROTO protocol, uint32_t spi_c, uint32_t spi_s, IPSEC_ENCRYPTION_TYPE encryption, IPSEC_INTEGRITY_TYPE integrity, uint8_t *ik, uint8_t *ck, int use_transport_mode);
/**
 * @brief 删除ipsec链接和相关的ipsec sa
 *
 * @param index 已创建的ipsec链接的序号
 * @return int 小于0表示删除失败，等于0表示删除成功。
 */
int remove_ipsec_communication(int index);

void ipsec_init(void);

#endif /* __IPSEC_H__ */
/** @} */
