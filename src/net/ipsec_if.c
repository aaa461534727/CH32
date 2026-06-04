#include "ipsec_if.h"

#if defined(CONFIG_LWIP_IPSEC)

#include <string.h>

#include "lwip/tcpip.h"
#include "lwip/ip.h"
#include "lwip/ip_addr.h"
#include "lwip/prot/ip4.h"

#include "ipsec.h"
#if defined(CONFIG_LWIP_IKE)
#if defined(CONFIG_LWIP_IKE_CORE) && defined(CONFIG_MBEDTLS_DHM_C)
#include "ike.h"
#else
int send_msg_2_ike(int ike_operation, int use_transport_mode, int is_child_ipv6,
                   ip_addr_t *ike_server_addr, ip_addr_t *my_addr,
                   ip_addr_t *peer_addr, uint8_t nextlayer_proto,
                   uint16_t my_port_from, uint16_t my_port_to,
                   uint16_t peer_port_from, uint16_t peer_port_to,
                   uint8_t *child_offer)
{
    LWIP_UNUSED_ARG(ike_operation);
    LWIP_UNUSED_ARG(use_transport_mode);
    LWIP_UNUSED_ARG(is_child_ipv6);
    LWIP_UNUSED_ARG(ike_server_addr);
    LWIP_UNUSED_ARG(my_addr);
    LWIP_UNUSED_ARG(peer_addr);
    LWIP_UNUSED_ARG(nextlayer_proto);
    LWIP_UNUSED_ARG(my_port_from);
    LWIP_UNUSED_ARG(my_port_to);
    LWIP_UNUSED_ARG(peer_port_from);
    LWIP_UNUSED_ARG(peer_port_to);
    LWIP_UNUSED_ARG(child_offer);
    return -1;
}
#endif
/* Keep values aligned with IKE_OPERATION_TYPE in ike.h */
#define IPSECIF_IKE_OP_CREATE 0
#define IPSECIF_IKE_OP_DELETE 1
#endif

/* Bound underlay interface used for sending encapsulated packets. */
static struct netif *g_ipsec_underlay_netif;
static u8_t g_ipsec_service_inited;

static size_t ipsecif_expected_ck_len(uint8_t encryption)
{
    switch (encryption) {
    case IPSECIF_ENCRYPTION_NULL:
        return 0;
    case IPSECIF_ENCRYPTION_AES_CTR_128:
    case IPSECIF_ENCRYPTION_AES_CBC_128:
        return 16;
    case IPSECIF_ENCRYPTION_AES_CBC_192:
        return 24;
    case IPSECIF_ENCRYPTION_AES_CBC_256:
        return 32;
    case IPSECIF_ENCRYPTION_3DES:
        return 24;
    default:
        return 0;
    }
}

static size_t ipsecif_expected_ik_len(uint8_t integrity)
{
    switch (integrity) {
    case IPSECIF_INTEGRITY_HMAC_MD5_96:
        return 16;
    case IPSECIF_INTEGRITY_HMAC_SHA1_96:
        return 20;
    case IPSECIF_INTEGRITY_AES_XCBC_MAC_96:
        return 16;
    default:
        return 0;
    }
}

static err_t ipsecif_output_ip4(struct netif *netif, struct pbuf *p,
                                const ip4_addr_t *ipaddr)
{
    struct pbuf *enc_p;
    const struct ip_hdr *iphdr;
    ip4_addr_t dst;
    err_t ret;

    LWIP_UNUSED_ARG(netif);
    LWIP_UNUSED_ARG(ipaddr);

    if ((g_ipsec_underlay_netif == NULL) || (g_ipsec_underlay_netif->output == NULL)) {
        return ERR_IF;
    }

    enc_p = ipsec_output(p);
    if (enc_p == NULL) {
        return ERR_IF;
    }

    if (enc_p->len < sizeof(struct ip_hdr)) {
        if (enc_p != p) {
            pbuf_free(enc_p);
        }
        return ERR_IF;
    }

    iphdr = (const struct ip_hdr *)enc_p->payload;
    SMEMCPY(&dst, &iphdr->dest, sizeof(dst));
    ret = g_ipsec_underlay_netif->output(g_ipsec_underlay_netif, enc_p, &dst);

    /*
     * ipsec_output() may allocate a new pbuf for encapsulation.
     * Free only the temporary pbuf we created here.
     */
    if (enc_p != p) {
        pbuf_free(enc_p);
    }

    return ret;
}

static err_t ipsecif_netif_init(struct netif *netif)
{
    netif->name[0] = 'i';
    netif->name[1] = 'p';
    netif->mtu = 1400;

    /* Point-to-point style virtual tunnel interface. */
    netif->flags = NETIF_FLAG_LINK_UP;

#if LWIP_IPV4
    netif->output = ipsecif_output_ip4;
#endif

    return ERR_OK;
}

void ipsecif_service_init(void)
{
    if (g_ipsec_service_inited) {
        return;
    }

    ipsec_init();
    g_ipsec_service_inited = 1;
}

err_t ipsecif_add(struct netif *ipsec_netif, struct netif *underlay_netif,
                  const ip4_addr_t *ipaddr, const ip4_addr_t *netmask,
                  const ip4_addr_t *gw)
{
    if ((ipsec_netif == NULL) || (underlay_netif == NULL)) {
        return ERR_ARG;
    }

    ipsecif_service_init();
    g_ipsec_underlay_netif = underlay_netif;

    if (netif_add(ipsec_netif, (ip4_addr_t *)ipaddr, (ip4_addr_t *)netmask,
                  (ip4_addr_t *)gw, NULL, ipsecif_netif_init,
                  &tcpip_input) == NULL) {
        g_ipsec_underlay_netif = NULL;
        return ERR_IF;
    }

    netif_set_up(ipsec_netif);
    netif_set_link_up(ipsec_netif);
    return ERR_OK;
}

void ipsecif_remove(struct netif *ipsec_netif)
{
    if (ipsec_netif == NULL) {
        return;
    }

    netif_set_link_down(ipsec_netif);
    netif_set_down(ipsec_netif);
    netif_remove(ipsec_netif);

    g_ipsec_underlay_netif = NULL;
}

struct pbuf *ipsecif_input(struct pbuf *p)
{
    if (p == NULL) {
        return NULL;
    }
    return ipsec_input(p);
}

err_t ipsecif_create_channel(int is_ipv6,
                             const char *my_addr_str, uint16_t my_port,
                             const char *peer_addr_str, uint16_t peer_port,
                             uint8_t protocol, uint32_t spi_c, uint32_t spi_s,
                             uint8_t encryption, uint8_t integrity,
                             const uint8_t *ik, size_t ik_len,
                             const uint8_t *ck, size_t ck_len,
                             int use_transport_mode, int *out_index)
{
    int idx;
    size_t exp_ik, exp_ck;

    if ((my_addr_str == NULL) || (peer_addr_str == NULL) ||
        (ik == NULL) || (ck == NULL) || (out_index == NULL)) {
        return ERR_ARG;
    }

    if ((protocol != IPSECIF_SUB_PROTO_TCP) &&
        (protocol != IPSECIF_SUB_PROTO_UDP)) {
        return ERR_ARG;
    }

    exp_ik = ipsecif_expected_ik_len(integrity);
    exp_ck = ipsecif_expected_ck_len(encryption);
    if ((exp_ik == 0) && (integrity != IPSECIF_INTEGRITY_HMAC_MD5_96)) {
        return ERR_ARG;
    }
    if ((exp_ck == 0) && (encryption != IPSECIF_ENCRYPTION_NULL)) {
        return ERR_ARG;
    }
    if ((ik_len < exp_ik) || (ck_len < exp_ck)) {
        return ERR_ARG;
    }

    ipsecif_service_init();

    idx = create_ipsec_communication(is_ipv6,
                                     (char *)my_addr_str, my_port,
                                     (char *)peer_addr_str, peer_port,
                                     (int)protocol, spi_c, spi_s,
                                     (int)encryption, (int)integrity,
                                     (uint8_t *)ik, (uint8_t *)ck,
                                     use_transport_mode);
    if (idx < 0) {
        return ERR_IF;
    }

    *out_index = idx;
    return ERR_OK;
}

err_t ipsecif_remove_channel(int index)
{
    if (index < 0) {
        return ERR_ARG;
    }
    if (remove_ipsec_communication(index) < 0) {
        return ERR_IF;
    }
    return ERR_OK;
}

#if defined(CONFIG_LWIP_IKE)
static err_t ipsecif_parse_ip(const char *addr_str, ip_addr_t *out)
{
    if ((addr_str == NULL) || (out == NULL)) {
        return ERR_ARG;
    }
    if (!ipaddr_aton(addr_str, out)) {
        return ERR_ARG;
    }
    return ERR_OK;
}

static err_t ipsecif_ike_common(int ike_operation,
                                const char *ike_server_addr_str,
                                int use_transport_mode, int is_child_ipv6,
                                const char *my_addr_str,
                                const char *peer_addr_str,
                                uint8_t nextlayer_proto,
                                uint16_t my_port_from,
                                uint16_t my_port_to,
                                uint16_t peer_port_from,
                                uint16_t peer_port_to,
                                const void *child_offer)
{
    ip_addr_t ike_server_addr;
    ip_addr_t my_addr;
    ip_addr_t peer_addr;
    err_t err;
    int ret;

    err = ipsecif_parse_ip(ike_server_addr_str, &ike_server_addr);
    if (err != ERR_OK) {
        return err;
    }
    err = ipsecif_parse_ip(my_addr_str, &my_addr);
    if (err != ERR_OK) {
        return err;
    }
    err = ipsecif_parse_ip(peer_addr_str, &peer_addr);
    if (err != ERR_OK) {
        return err;
    }

    ipsecif_service_init();
    ret = send_msg_2_ike(ike_operation, use_transport_mode, is_child_ipv6,
                         &ike_server_addr, &my_addr, &peer_addr,
                         nextlayer_proto, my_port_from, my_port_to,
                         peer_port_from, peer_port_to,
                         (uint8_t *)(uintptr_t)child_offer);
    if (ret < 0) {
        return ERR_IF;
    }
    return ERR_OK;
}

err_t ipsecif_create_channel_ike(const char *ike_server_addr_str,
                                 int use_transport_mode, int is_child_ipv6,
                                 const char *my_addr_str,
                                 const char *peer_addr_str,
                                 uint8_t nextlayer_proto,
                                 uint16_t my_port_from,
                                 uint16_t my_port_to,
                                 uint16_t peer_port_from,
                                 uint16_t peer_port_to,
                                 const void *child_offer)
{
    return ipsecif_ike_common(IPSECIF_IKE_OP_CREATE,
                              ike_server_addr_str, use_transport_mode,
                              is_child_ipv6, my_addr_str, peer_addr_str,
                              nextlayer_proto, my_port_from, my_port_to,
                              peer_port_from, peer_port_to, child_offer);
}

err_t ipsecif_remove_channel_ike(const char *ike_server_addr_str,
                                 int use_transport_mode, int is_child_ipv6,
                                 const char *my_addr_str,
                                 const char *peer_addr_str,
                                 uint8_t nextlayer_proto,
                                 uint16_t my_port_from,
                                 uint16_t my_port_to,
                                 uint16_t peer_port_from,
                                 uint16_t peer_port_to)
{
    return ipsecif_ike_common(IPSECIF_IKE_OP_DELETE,
                              ike_server_addr_str, use_transport_mode,
                              is_child_ipv6, my_addr_str, peer_addr_str,
                              nextlayer_proto, my_port_from, my_port_to,
                              peer_port_from, peer_port_to, NULL);
}
#endif

#endif /* CONFIG_LWIP_IPSEC */
