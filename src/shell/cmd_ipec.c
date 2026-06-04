#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef CONFIG_SHELL_CMD_IPSEC
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "ipsec_if.h"
#ifdef CONFIG_LWIP_IKE
#include "spd_conf.h"
#endif

static struct netif g_ipsec_tun_netif;
static int g_ipsec_tun_created;

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

static int parse_hex_bytes(const char *hex, uint8_t *out, size_t out_max, size_t *out_len)
{
    size_t i;
    size_t len;
    if (hex == NULL || out == NULL || out_len == NULL) {
        return -1;
    }
    len = strlen(hex);
    if ((len == 0) || (len & 1U)) {
        return -1;
    }
    if ((len / 2U) > out_max) {
        return -1;
    }
    for (i = 0; i < len / 2U; i++) {
        int hi = hex_nibble(hex[i * 2U]);
        int lo = hex_nibble(hex[i * 2U + 1U]);
        if (hi < 0 || lo < 0) {
            return -1;
        }
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    *out_len = len / 2U;
    return 0;
}

static int parse_proto(const char *s, uint8_t *proto)
{
    if (strcmp(s, "tcp") == 0) {
        *proto = IPSECIF_SUB_PROTO_TCP;
        return 0;
    }
    if (strcmp(s, "udp") == 0) {
        *proto = IPSECIF_SUB_PROTO_UDP;
        return 0;
    }
    return -1;
}

static int parse_encryption(const char *s, uint8_t *v)
{
    if (strcmp(s, "null") == 0) {
        *v = IPSECIF_ENCRYPTION_NULL;
        return 0;
    }
    if (strcmp(s, "aes_ctr_128") == 0) {
        *v = IPSECIF_ENCRYPTION_AES_CTR_128;
        return 0;
    }
    if (strcmp(s, "aes_cbc_128") == 0) {
        *v = IPSECIF_ENCRYPTION_AES_CBC_128;
        return 0;
    }
    if (strcmp(s, "aes_cbc_192") == 0) {
        *v = IPSECIF_ENCRYPTION_AES_CBC_192;
        return 0;
    }
    if (strcmp(s, "aes_cbc_256") == 0) {
        *v = IPSECIF_ENCRYPTION_AES_CBC_256;
        return 0;
    }
    if (strcmp(s, "3des") == 0) {
        *v = IPSECIF_ENCRYPTION_3DES;
        return 0;
    }
    return -1;
}

static int parse_integrity(const char *s, uint8_t *v)
{
    if (strcmp(s, "hmac_md5_96") == 0) {
        *v = IPSECIF_INTEGRITY_HMAC_MD5_96;
        return 0;
    }
    if (strcmp(s, "hmac_sha1_96") == 0) {
        *v = IPSECIF_INTEGRITY_HMAC_SHA1_96;
        return 0;
    }
    if (strcmp(s, "aes_xcbc_96") == 0) {
        *v = IPSECIF_INTEGRITY_AES_XCBC_MAC_96;
        return 0;
    }
    return -1;
}

static int parse_mode(const char *s)
{
    if (s == NULL || strcmp(s, "transport") == 0) {
        return 1;
    }
    if (strcmp(s, "tunnel") == 0) {
        return 0;
    }
    return -1;
}

static void cmd_ipsec_usage(void)
{
    printf("Usage:\r\n");
    printf("  ipsec init\r\n");
    printf("  ipsec ifadd <underlay_if> [ip] [mask] [gw]\r\n");
    printf("  ipsec ifdel\r\n");
    printf("  ipsec create <is_ipv6:0|1> <my_ip> <my_port> <peer_ip> <peer_port> <tcp|udp> <spi_c> <spi_s> <enc> <integ> <ik_hex> <ck_hex> [transport|tunnel]\r\n");
    printf("  ipsec del <index>\r\n");
#ifdef CONFIG_LWIP_IKE
    printf("  ipsec ike_create <ike_server_ip> <is_child_ipv6:0|1> <my_ip> <peer_ip> <tcp|udp> <my_port_from> <my_port_to> <peer_port_from> <peer_port_to> [transport|tunnel]\r\n");
    printf("  ipsec ike_del <ike_server_ip> <is_child_ipv6:0|1> <my_ip> <peer_ip> <tcp|udp> <my_port_from> <my_port_to> <peer_port_from> <peer_port_to> [transport|tunnel]\r\n");
#endif
    printf("  ipsec status\r\n");
}

int cmd_ipsec(int argc, char **argv)
{
    if (argc < 2) {
        cmd_ipsec_usage();
        return 0;
    }

    if (strcmp(argv[1], "init") == 0) {
        ipsecif_service_init();
        printf("IPsec service initialized\r\n");
        return 0;
    }

    if (strcmp(argv[1], "ifadd") == 0) {
        struct netif *underlay;
        ip4_addr_t ipaddr, mask, gw;
        err_t err;

        if (argc < 3) {
            printf("Usage: ipsec ifadd <underlay_if> [ip] [mask] [gw]\r\n");
            return 0;
        }

        underlay = netif_find(argv[2]);
        if (underlay == NULL) {
            printf("Interface not found: %s\r\n", argv[2]);
            return 0;
        }

        if (argc >= 6) {
            if (!ip4addr_aton(argv[3], &ipaddr) ||
                !ip4addr_aton(argv[4], &mask) ||
                !ip4addr_aton(argv[5], &gw)) {
                printf("Invalid IP/mask/gw\r\n");
                return 0;
            }
        } else {
            IP4_ADDR(&ipaddr, 0, 0, 0, 0);
            IP4_ADDR(&mask, 0, 0, 0, 0);
            IP4_ADDR(&gw, 0, 0, 0, 0);
        }

        err = ipsecif_add(&g_ipsec_tun_netif, underlay, &ipaddr, &mask, &gw);
        if (err != ERR_OK) {
            printf("ipsec ifadd failed: %d\r\n", err);
            return 0;
        }
        g_ipsec_tun_created = 1;
        printf("ipsec tunnel if added on underlay %s as %c%c%d\r\n",
               argv[2], g_ipsec_tun_netif.name[0], g_ipsec_tun_netif.name[1],
               g_ipsec_tun_netif.num);
        return 0;
    }

    if (strcmp(argv[1], "ifdel") == 0) {
        if (!g_ipsec_tun_created) {
            printf("ipsec tunnel if not created\r\n");
            return 0;
        }
        ipsecif_remove(&g_ipsec_tun_netif);
        g_ipsec_tun_created = 0;
        printf("ipsec tunnel if removed\r\n");
        return 0;
    }

    if (strcmp(argv[1], "create") == 0) {
        int is_ipv6;
        uint16_t my_port, peer_port;
        uint8_t proto, enc, integ;
        uint32_t spi_c, spi_s;
        uint8_t ik[64], ck[64];
        size_t ik_len, ck_len;
        int use_transport_mode;
        int index = -1;
        err_t err;

        if (argc < 14) {
            printf("Usage: ipsec create <is_ipv6:0|1> <my_ip> <my_port> <peer_ip> <peer_port> <tcp|udp> <spi_c> <spi_s> <enc> <integ> <ik_hex> <ck_hex> [transport|tunnel]\r\n");
            return 0;
        }

        is_ipv6 = atoi(argv[2]);
        my_port = (uint16_t)atoi(argv[4]);
        peer_port = (uint16_t)atoi(argv[6]);
        if (parse_proto(argv[7], &proto) != 0) {
            printf("Invalid proto: %s\r\n", argv[7]);
            return 0;
        }
        spi_c = (uint32_t)strtoul(argv[8], NULL, 0);
        spi_s = (uint32_t)strtoul(argv[9], NULL, 0);
        if (parse_encryption(argv[10], &enc) != 0) {
            printf("Invalid encryption: %s\r\n", argv[10]);
            return 0;
        }
        if (parse_integrity(argv[11], &integ) != 0) {
            printf("Invalid integrity: %s\r\n", argv[11]);
            return 0;
        }
        if (parse_hex_bytes(argv[12], ik, sizeof(ik), &ik_len) != 0) {
            printf("Invalid ik hex\r\n");
            return 0;
        }
        if (parse_hex_bytes(argv[13], ck, sizeof(ck), &ck_len) != 0) {
            printf("Invalid ck hex\r\n");
            return 0;
        }
        use_transport_mode = parse_mode(argc >= 15 ? argv[14] : NULL);
        if (use_transport_mode < 0) {
            printf("Invalid mode: %s\r\n", argv[14]);
            return 0;
        }

        err = ipsecif_create_channel(is_ipv6, argv[3], my_port, argv[5], peer_port,
                                     proto, spi_c, spi_s, enc, integ,
                                     ik, ik_len, ck, ck_len, use_transport_mode,
                                     &index);
        if (err != ERR_OK) {
            printf("ipsec create failed: %d\r\n", err);
            return 0;
        }
        printf("ipsec channel created, index=%d\r\n", index);
        return 0;
    }

    if (strcmp(argv[1], "del") == 0) {
        int index;
        err_t err;
        if (argc < 3) {
            printf("Usage: ipsec del <index>\r\n");
            return 0;
        }
        index = atoi(argv[2]);
        err = ipsecif_remove_channel(index);
        if (err != ERR_OK) {
            printf("ipsec del failed: %d\r\n", err);
            return 0;
        }
        printf("ipsec channel removed, index=%d\r\n", index);
        return 0;
    }

#ifdef CONFIG_LWIP_IKE
    if (strcmp(argv[1], "ike_create") == 0 || strcmp(argv[1], "ike_del") == 0) {
        int is_child_ipv6;
        uint8_t proto;
        uint16_t my_port_from, my_port_to, peer_port_from, peer_port_to;
        int use_transport_mode;
        err_t err;
        int is_create = (strcmp(argv[1], "ike_create") == 0);

        if (argc < 11) {
            printf("Usage: ipsec %s <ike_server_ip> <is_child_ipv6:0|1> <my_ip> <peer_ip> <tcp|udp> <my_port_from> <my_port_to> <peer_port_from> <peer_port_to> [transport|tunnel]\r\n",
                   argv[1]);
            return 0;
        }

        is_child_ipv6 = atoi(argv[3]);
        if (parse_proto(argv[6], &proto) != 0) {
            printf("Invalid proto: %s\r\n", argv[6]);
            return 0;
        }
        my_port_from = (uint16_t)atoi(argv[7]);
        my_port_to = (uint16_t)atoi(argv[8]);
        peer_port_from = (uint16_t)atoi(argv[9]);
        peer_port_to = (uint16_t)atoi(argv[10]);
        use_transport_mode = parse_mode(argc >= 12 ? argv[11] : NULL);
        if (use_transport_mode < 0) {
            printf("Invalid mode: %s\r\n", argv[11]);
            return 0;
        }

        if (is_create) {
            err = ipsecif_create_channel_ike(argv[2], use_transport_mode, is_child_ipv6,
                                             argv[4], argv[5], proto,
                                             my_port_from, my_port_to,
                                             peer_port_from, peer_port_to,
                                             my_ah_esp_proposal);
        } else {
            err = ipsecif_remove_channel_ike(argv[2], use_transport_mode, is_child_ipv6,
                                             argv[4], argv[5], proto,
                                             my_port_from, my_port_to,
                                             peer_port_from, peer_port_to);
        }
        if (err != ERR_OK) {
            printf("ipsec %s failed: %d\r\n", argv[1], err);
            return 0;
        }
        printf("ipsec %s request sent\r\n", argv[1]);
        return 0;
    }
#endif

    if (strcmp(argv[1], "status") == 0) {
        printf("ipsec service: enabled\r\n");
        if (g_ipsec_tun_created) {
            printf("ipsec tunnel if: %c%c%d up\r\n",
                   g_ipsec_tun_netif.name[0], g_ipsec_tun_netif.name[1],
                   g_ipsec_tun_netif.num);
        } else {
            printf("ipsec tunnel if: not created\r\n");
        }
        return 0;
    }

    cmd_ipsec_usage();
    return 0;
}

#endif /* CONFIG_SHELL_CMD_IPSEC */
