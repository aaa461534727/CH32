#ifndef __IPSEC_IF_H__
#define __IPSEC_IF_H__

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/pbuf.h"
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(CONFIG_LWIP_IPSEC)

/* Keep values aligned with src/net/ipsec/ipsec.h */
#define IPSECIF_SUB_PROTO_TCP 6
#define IPSECIF_SUB_PROTO_UDP 17

#define IPSECIF_ENCRYPTION_NULL         0
#define IPSECIF_ENCRYPTION_AES_CTR_128  1
#define IPSECIF_ENCRYPTION_AES_CBC_128  2
#define IPSECIF_ENCRYPTION_AES_CBC_192  3
#define IPSECIF_ENCRYPTION_AES_CBC_256  4
#define IPSECIF_ENCRYPTION_3DES         5

#define IPSECIF_INTEGRITY_HMAC_MD5_96      0
#define IPSECIF_INTEGRITY_HMAC_SHA1_96     1
#define IPSECIF_INTEGRITY_AES_XCBC_MAC_96  2

/* Initialize IPsec core service once (idempotent). */
void ipsecif_service_init(void);

/*
 * Create an IPsec tunnel netif and bind it to an underlay netif.
 * The tunnel netif can then be used as an output interface in routing rules.
 */
err_t ipsecif_add(struct netif *ipsec_netif, struct netif *underlay_netif,
                  const ip4_addr_t *ipaddr, const ip4_addr_t *netmask,
                  const ip4_addr_t *gw);

/* Remove the IPsec tunnel netif and detach underlay binding. */
void ipsecif_remove(struct netif *ipsec_netif);

/* Inbound decapsulation helper for RX hook points. */
struct pbuf *ipsecif_input(struct pbuf *p);

/*
 * Create one static IPsec communication channel (ESP SA pair + SPD entry).
 * key material lengths are validated against selected algorithms.
 * Returns ERR_OK and writes channel index to out_index on success.
 */
err_t ipsecif_create_channel(int is_ipv6,
                             const char *my_addr_str, uint16_t my_port,
                             const char *peer_addr_str, uint16_t peer_port,
                             uint8_t protocol, uint32_t spi_c, uint32_t spi_s,
                             uint8_t encryption, uint8_t integrity,
                             const uint8_t *ik, size_t ik_len,
                             const uint8_t *ck, size_t ck_len,
                             int use_transport_mode, int *out_index);

/* Remove previously created channel by index. */
err_t ipsecif_remove_channel(int index);

#if defined(CONFIG_LWIP_IKE)
/*
 * Start IKEv2 negotiation to create an IPsec child-SA channel.
 * child_offer points to SPD proposal tuples (same format as spd_conf).
 */
err_t ipsecif_create_channel_ike(const char *ike_server_addr_str,
                                 int use_transport_mode, int is_child_ipv6,
                                 const char *my_addr_str,
                                 const char *peer_addr_str,
                                 uint8_t nextlayer_proto,
                                 uint16_t my_port_from,
                                 uint16_t my_port_to,
                                 uint16_t peer_port_from,
                                 uint16_t peer_port_to,
                                 const void *child_offer);

/* Request IKEv2 to delete an existing child-SA channel. */
err_t ipsecif_remove_channel_ike(const char *ike_server_addr_str,
                                 int use_transport_mode, int is_child_ipv6,
                                 const char *my_addr_str,
                                 const char *peer_addr_str,
                                 uint8_t nextlayer_proto,
                                 uint16_t my_port_from,
                                 uint16_t my_port_to,
                                 uint16_t peer_port_from,
                                 uint16_t peer_port_to);
#endif

#endif /* CONFIG_LWIP_IPSEC */

#ifdef __cplusplus
}
#endif

#endif /* __IPSEC_IF_H__ */
