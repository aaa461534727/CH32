#ifdef CONFIG_LWIP_IPSEC
#include <stdint.h>
#include <string.h>
#include "ipsec.h"
#if defined(CONFIG_LWIP_IKE_CORE) && defined(CONFIG_MBEDTLS_DHM_C)
#include "ike.h"
#endif
#include "spd.h"
#include "sad.h"
#include "spd_conf.h"
#include "sa.h"
#include "lwip/ip.h"
#include "lwip/ip_addr.h"
#include "lwip/ip6_addr.h"
#include "xy_system.h"

#define MAX_IPSEC_COMMUNICATION_NUM 4

typedef struct
{
    IPSEC_ENCRYPTION_TYPE encryption;
    sa_encr_transform_type_t sa_encr;
    uint32_t key_len;
} encryption_key_info_t;

encryption_key_info_t encryption_key_info[] = {
    {IPSEC_ENCRYPTION_NULL, SA_ENCR_NULL, 0},
    {IPSEC_ENCRYPTION_AES_CTR_128, SA_ENCR_AES_CTR, 16},
    {IPSEC_ENCRYPTION_AES_CBC_128, SA_ENCR_AES_CBC, 16},
    {IPSEC_ENCRYPTION_AES_CBC_192, SA_ENCR_AES_CBC, 24},
    {IPSEC_ENCRYPTION_AES_CBC_256, SA_ENCR_AES_CBC, 32},
    {IPSEC_ENCRYPTION_3DES, SA_ENCR_3DES, 24}};

typedef struct
{
    IPSEC_INTEGRITY_TYPE integrity;
    sa_integ_transform_type_t sa_integ;
    uint32_t key_len;
} integrity_key_info_t;

integrity_key_info_t integrity_key_info[] = {
    {IPSEC_INTEGRITY_HMAC_MD5_96, SA_INTEG_HMAC_MD5_96, 16},
    {IPSEC_INTEGRITY_HMAC_SHA1_96, SA_INTEG_HMAC_SHA1_96, 20},
    {IPSEC_INTEGRITY_AES_XCBC_MAC_96, SA_INTEG_AES_XCBC_MAC_96, 16}};

typedef struct
{
    int in_use;
    int is_ipv6;
    char my_addr_str[40];
    char peer_addr_str[40];
    uint16_t my_port;
    uint16_t peer_port;
    IPSEC_SUB_PROTO protocol;
    uint32_t spi_c;
    uint32_t spi_s;
    IPSEC_ENCRYPTION_TYPE encryption;
    IPSEC_INTEGRITY_TYPE integrity;
    uint8_t ik[20];
    uint8_t ck[32];
    int use_transport_mode;

    spd_proposal_tuple_t ah_esp_proposal[MAX_PROPOSAL_NUM];
    spd_entry_t *spd_entry;
    sad_entry_t *sad_outgoing_entry;
    sad_entry_t *sad_incoming_entry;
} ipsec_communication_info_t;

ipsec_communication_info_t ipsec_communication_info_table[MAX_IPSEC_COMMUNICATION_NUM];
osMutexId_t ipsec_communication_mutex;

int get_free_ipsec_communication_info()
{
    int i;
    // osMutexAcquire(ipsec_communication_mutex, osWaitForever);
    for (i = 0; i < MAX_IPSEC_COMMUNICATION_NUM; i++)
    {
        if (ipsec_communication_info_table[i].in_use == 0)
        {
            ipsec_communication_info_table[i].in_use = 1;
            // osMutexRelease(ipsec_communication_mutex);
            return i;
        }
    }
    // osMutexRelease(ipsec_communication_mutex);
    ipsec_assert(0);
    return -1;
}

int create_ipsec_communication(int is_ipv6, char *my_addr_str, uint16_t my_port, char *peer_addr_str, uint16_t peer_port, IPSEC_SUB_PROTO protocol, uint32_t spi_c, uint32_t spi_s, IPSEC_ENCRYPTION_TYPE encryption, IPSEC_INTEGRITY_TYPE integrity, uint8_t *ik, uint8_t *ck, int use_transport_mode)
{
    ipsec_addr_t packet_desc;
    ipsec_addr_set_t traffic_desc;
    ip_addr_t my_addr, peer_addr;
    sad_entry_t *sad_outgoing_entry, *sad_incoming_entry;
    spd_entry_t *spd_entry;
    ipsec_communication_info_t *ipsec_communication_info;
    sa_encr_transform_type_t sa_encr = 0;
    sa_integ_transform_type_t sa_integ = 0;
    uint32_t sa_encr_keylen = 0, sa_integ_keylen = 0;
    int i, index = -1;

    memset(&packet_desc, 0, sizeof(ipsec_addr_t));
    memset(&traffic_desc, 0, sizeof(ipsec_addr_set_t));
    if (is_ipv6)
    {
#if LWIP_IPV6
        packet_desc.ip_type = IPSEC_IPV6_TYPE;
        if (!ipaddr_aton(my_addr_str, &my_addr) || !ipaddr_aton(peer_addr_str, &peer_addr))
        {
            return -1;
        }
        memcpy(&packet_desc.peer_addr, &peer_addr, sizeof(ip_addr_t));

        traffic_desc.ip_type = IPSEC_IPV6_TYPE;
        memcpy(&traffic_desc.my_addr, &my_addr, sizeof(ip_addr_t));
        memcpy(&traffic_desc.peer_addr_from, &peer_addr, sizeof(ip_addr_t));
        memcpy(&traffic_desc.peer_addr_to, &peer_addr, sizeof(ip_addr_t));
#else
        return -1;
#endif
    }
    else
    {
        packet_desc.ip_type = IPSEC_IPV4_TYPE;
        ip4addr_aton(my_addr_str, &my_addr);
        ip4addr_aton(peer_addr_str, &peer_addr);
        memcpy(&packet_desc.peer_addr, &peer_addr, sizeof(ip4_addr_t));

        traffic_desc.ip_type = IPSEC_IPV4_TYPE;
        memcpy(&traffic_desc.my_addr, &my_addr, sizeof(ip4_addr_t));
        memcpy(&traffic_desc.peer_addr_from, &peer_addr, sizeof(ip4_addr_t));
        memcpy(&traffic_desc.peer_addr_to, &peer_addr, sizeof(ip4_addr_t));
    }
    packet_desc.nextlayer_proto = protocol;
    packet_desc.my_port_from = my_port;
    packet_desc.my_port_to = my_port;
    packet_desc.peer_port_from = peer_port;
    packet_desc.peer_port_to = peer_port;

    traffic_desc.nextlayer_proto = protocol;
    traffic_desc.my_port_from = my_port;
    traffic_desc.my_port_to = my_port;
    traffic_desc.peer_port_from = peer_port;
    traffic_desc.peer_port_to = peer_port;

    osMutexAcquire(ipsec_communication_mutex, osWaitForever);

    sad_outgoing_entry = sad_get_outgoing_entry(&packet_desc);
    if (sad_outgoing_entry == NULL)
    {
        spd_entry = spd_get_entry_by_addr(&packet_desc);
        if (spd_entry == NULL)
        {
            for (i = 0; i < sizeof(encryption_key_info) / sizeof(encryption_key_info[0]); i++)
            {
                if (encryption == encryption_key_info[i].encryption)
                {
                    sa_encr = encryption_key_info[i].sa_encr;
                    sa_encr_keylen = encryption_key_info[i].key_len;
                }
            }
            if (sa_encr == 0)
            {
                ipsec_assert(0);
            }

            for (i = 0; i < sizeof(integrity_key_info) / sizeof(integrity_key_info[0]); i++)
            {
                if (integrity == integrity_key_info[i].integrity)
                {
                    sa_integ = integrity_key_info[i].sa_integ;
                    sa_integ_keylen = integrity_key_info[i].key_len;
                }
            }
            if (sa_integ == 0)
            {
                ipsec_assert(0);
            }

            index = get_free_ipsec_communication_info();
            ipsec_communication_info = &ipsec_communication_info_table[index];
            construct_proposal(ipsec_communication_info->ah_esp_proposal, sa_encr, sa_encr_keylen, sa_integ, sa_integ_keylen);
            spd_entry = create_new_spd_entry(is_ipv6, &my_addr, &peer_addr, &peer_addr, protocol, my_port, my_port, peer_port, peer_port, ipsec_communication_info->ah_esp_proposal);
            if (spd_entry == NULL)
            {
                ipsec_assert(0);
            }
            sad_outgoing_entry = sad_create_outgoing_entry_manual(htonl(spi_s), SA_PROTO_ESP, sa_encr, sa_encr_keylen, sa_integ, sa_integ_keylen, ck, ik, &traffic_desc, use_transport_mode ? IPSEC_TRANSPORT : IPSEC_TUNNEL);
            if (sad_outgoing_entry == NULL)
            {
                ipsec_assert(0);
            }
            sad_incoming_entry = sad_create_incoming_entry_manual(htonl(spi_c), SA_PROTO_ESP, sa_encr, sa_encr_keylen, sa_integ, sa_integ_keylen, ck, ik, &traffic_desc, use_transport_mode ? IPSEC_TRANSPORT : IPSEC_TUNNEL);
            if (sad_incoming_entry == NULL)
            {
                ipsec_assert(0);
            }
            ipsec_communication_info->is_ipv6 = is_ipv6;
            strcpy(ipsec_communication_info->my_addr_str, my_addr_str);
            strcpy(ipsec_communication_info->peer_addr_str, peer_addr_str);
            ipsec_communication_info->my_port = my_port;
            ipsec_communication_info->peer_port = peer_port;
            ipsec_communication_info->protocol = protocol;
            ipsec_communication_info->spi_c = spi_c;
            ipsec_communication_info->spi_s = spi_s;
            ipsec_communication_info->encryption = encryption;
            ipsec_communication_info->integrity = integrity;
            memcpy(ipsec_communication_info->ik, ik, sa_integ_keylen);
            memcpy(ipsec_communication_info->ck, ck, sa_encr_keylen);
            ipsec_communication_info->use_transport_mode = use_transport_mode;

            ipsec_communication_info->spd_entry = spd_entry;
            ipsec_communication_info->sad_outgoing_entry = sad_outgoing_entry;
            ipsec_communication_info->sad_incoming_entry = sad_incoming_entry;
            xy_printf(0, PLATFORM_AP, INFO_LOG, "[create_ipsec_communication]index:%d,spi_s:0x%x,spi_c:0x%x,protol:%d,src:[%s: %d],dst[%s: %d]",
                index, spi_s, spi_c, protocol, my_addr_str, my_port, peer_addr_str, peer_port);
        }
        else
        {
            ipsec_assert(0);
        }
    }
    osMutexRelease(ipsec_communication_mutex);
    return index;
}

int remove_ipsec_communication(int index)
{
    if (index < 0 || index >= MAX_IPSEC_COMMUNICATION_NUM)
        return -1;
    ipsec_communication_info_t *ipsec_communication_info = &ipsec_communication_info_table[index];
    osMutexAcquire(ipsec_communication_mutex, osWaitForever);
    if (ipsec_communication_info->in_use)
    {
        sad_remove_outgoing_entry(ipsec_communication_info->sad_outgoing_entry);
        sad_remove_incoming_entry(ipsec_communication_info->sad_incoming_entry);
        spd_delete_entry(ipsec_communication_info->spd_entry);
        memset(ipsec_communication_info, 0, sizeof(ipsec_communication_info_t));
    }
    osMutexRelease(ipsec_communication_mutex);
    return 0;
}

void ipsec_init()
{
#if defined(CONFIG_LWIP_IKE_CORE) && defined(CONFIG_MBEDTLS_DHM_C)
    ike_init();
#endif
    sad_init();
    spd_init();
    ipsec_communication_mutex = osMutexNew(NULL);
    memset(ipsec_communication_info_table, 0, sizeof(ipsec_communication_info_t) * MAX_IPSEC_COMMUNICATION_NUM);
}
#endif