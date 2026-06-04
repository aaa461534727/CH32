#ifdef CONFIG_LWIP_IPSEC
#include <stdint.h>
#include <string.h>
#include "ipsec_proc.h"
#include "lwip/ip.h"
#include "lwip/netifapi.h"
#include "lwip/tcpip.h"
#include "lwip/prot/tcp.h"
#include "lwip/prot/udp.h"
#include "lwip/prot/ip.h"
#include "lwip/prot/ip6.h"
#include "common_ipsec.h"
#include "esp.h"
#include "spd.h"
#include "sad.h"
#include "encr.h"

struct pbuf *ipsec_output(struct pbuf *p)
{
    struct pbuf *ret_p;
    uint8_t *payload = p->payload;
    uint8_t ip_version = (payload[0] >> 4) & 0x0F;

    ipsec_addr_t packet_desc = {0};
    struct ip_hdr *hdr;
#if LWIP_IPV6
    struct ip6_hdr *hdr6;
#endif
    uint8_t nextlayer_proto;
    uint8_t *next_hdr;
    uint32_t added_len;

    if (ip_version == 4)
    {
        packet_desc.ip_type = IPSEC_IPV4_TYPE;
        hdr = (struct ip_hdr *)payload;
        memcpy(&packet_desc.peer_addr, &hdr->dest, sizeof(ip4_addr_t));
        packet_desc.nextlayer_proto = nextlayer_proto = hdr->_proto;
        next_hdr = (uint8_t *)hdr + (hdr->_v_hl & 0x0F) * 4;
        added_len = IPSEC_MAX_ESP_HLEN_4;
    }
    else
    {
#if LWIP_IPV6
        packet_desc.ip_type = IPSEC_IPV6_TYPE;
        hdr6 = (struct ip6_hdr *)payload;
        ip_addr_copy_from_ip6(packet_desc.peer_addr, hdr6->dest);
        packet_desc.nextlayer_proto = nextlayer_proto = IP6H_NEXTH(hdr6);
        next_hdr = (uint8_t *)hdr6 + sizeof(struct ip6_hdr);
        added_len = IPSEC_MAX_ESP_HLEN_6;
        if (nextlayer_proto != IP_PROTO_TCP && nextlayer_proto != IP_PROTO_UDP)
        {
            return p;
        }
#else
        return p;
#endif
    }

    if (nextlayer_proto == IP_PROTO_ICMP)
    {
    }
    else if (nextlayer_proto == IP_PROTO_TCP)
    {
        struct tcp_hdr *tcphdr = (struct tcp_hdr *)next_hdr;
        packet_desc.my_port_from = ntohs(tcphdr->src);
        packet_desc.my_port_to = ntohs(tcphdr->src);
        packet_desc.peer_port_from = ntohs(tcphdr->dest);
        packet_desc.peer_port_to = ntohs(tcphdr->dest);
    }
    else if (nextlayer_proto == IP_PROTO_UDP)
    {
        struct udp_hdr *udphdr = (struct udp_hdr *)next_hdr;
        packet_desc.my_port_from = ntohs(udphdr->src);
        packet_desc.my_port_to = ntohs(udphdr->src);
        packet_desc.peer_port_from = ntohs(udphdr->dest);
        packet_desc.peer_port_to = ntohs(udphdr->dest);
    }
    else
    {
        ipsec_assert(0);
    }
    spd_entry_t *spd_entry = spd_get_entry_by_addr(&packet_desc);
    if (spd_entry == NULL)
    {
        return p;
    }
    sad_entry_t *sad_entry = sad_get_outgoing_entry(&packet_desc);
    if (sad_entry == NULL)
    {
        return NULL;
    }
    sa_child_t *sa = &sad_entry->sa;
    if (sa->proto == SA_PROTO_ESP)
    {
        ret_p = pbuf_alloc(PBUF_LINK, p->tot_len + added_len, PBUF_RAM);
        pbuf_copy(ret_p, p);
        int out_len;
        ipsec_status encap_ret;
        if (ip_version == 4)
            encap_ret = ipsec_esp_encapsulate_4(ret_p->payload, &out_len, sad_entry);
        else
            encap_ret = ipsec_esp_encapsulate_6(ret_p->payload, &out_len, sad_entry);
        if (encap_ret != IPSEC_STATUS_SUCCESS)
        {
            pbuf_free(ret_p);
            return NULL;
        }
        ret_p->len = ret_p->tot_len = out_len;
        return ret_p;
    }
    else if (sa->proto == SA_PROTO_AH)
    {
        ipsec_assert(0);
    }
    else
    {
        ipsec_assert(0);
    }
    return NULL;
}

struct pbuf *ipsec_input(struct pbuf *p)
{
    struct pbuf *ret_p;
    uint8_t *payload = p->payload;
    uint8_t ip_version = (payload[0] >> 4) & 0x0F;
    struct ip_hdr *hdr;
#if LWIP_IPV6
    struct ip6_hdr *hdr6;
#endif
    uint8_t nextlayer_proto;
    uint8_t *next_hdr;

    if (ip_version == 4)
    {
        nextlayer_proto = ((struct ip_hdr *)payload)->_proto;
    }
    else
    {
#if LWIP_IPV6
        nextlayer_proto = IP6H_NEXTH((struct ip6_hdr *)payload);
#else
        return p;
#endif
    }

    if (nextlayer_proto != PROTO_ESP)
    {
        return p;
    }

    ret_p = pbuf_alloc(PBUF_RAW, p->tot_len, PBUF_RAM);
    pbuf_copy(ret_p, p);
    int out_len;
    ipsec_status encap_ret;
    if (ip_version == 4)
    {
        hdr = (struct ip_hdr *)ret_p->payload;
        encap_ret = ipsec_esp_decapsulate_4(hdr, &out_len);
    }
    else
    {
#if LWIP_IPV6
        hdr6 = (struct ip6_hdr *)ret_p->payload;
        encap_ret = ipsec_esp_decapsulate_6(hdr6, &out_len);
#else
        pbuf_free(ret_p);
        return NULL;
#endif
    }

    if (encap_ret != IPSEC_STATUS_SUCCESS)
    {
        pbuf_free(ret_p);
        return NULL;
    }
    ret_p->len = ret_p->tot_len = out_len;
    ipsec_addr_t packet_desc = {0};

    if (ip_version == 4)
    {
        packet_desc.ip_type = IPSEC_IPV4_TYPE;
        memcpy(&packet_desc.peer_addr, &hdr->src, sizeof(ip4_addr_t));
        packet_desc.nextlayer_proto = nextlayer_proto = hdr->_proto;
        next_hdr = (uint8_t *)hdr + (hdr->_v_hl & 0x0F) * 4;
    }
    else
    {
#if LWIP_IPV6
        packet_desc.ip_type = IPSEC_IPV6_TYPE;
        ip_addr_copy_from_ip6(packet_desc.peer_addr, hdr6->src);
        packet_desc.nextlayer_proto = nextlayer_proto = IP6H_NEXTH(hdr6);
        next_hdr = (uint8_t *)hdr6 + sizeof(struct ip6_hdr);
        if (nextlayer_proto != IP_PROTO_TCP && nextlayer_proto != IP_PROTO_UDP)
        {
            pbuf_free(ret_p);
            return NULL;
        }
#else
        pbuf_free(ret_p);
        return NULL;
#endif
    }

    if (nextlayer_proto == IP_PROTO_ICMP)
    {
    }
    else if (nextlayer_proto == IP_PROTO_TCP)
    {
        struct tcp_hdr *tcphdr = (struct tcp_hdr *)next_hdr;
        packet_desc.my_port_from = ntohs(tcphdr->dest);
        packet_desc.my_port_to = ntohs(tcphdr->dest);
        packet_desc.peer_port_from = ntohs(tcphdr->src);
        packet_desc.peer_port_to = ntohs(tcphdr->src);
    }
    else if (nextlayer_proto == IP_PROTO_UDP)
    {
        struct udp_hdr *udphdr = (struct udp_hdr *)next_hdr;
        packet_desc.my_port_from = ntohs(udphdr->dest);
        packet_desc.my_port_to = ntohs(udphdr->dest);
        packet_desc.peer_port_from = ntohs(udphdr->src);
        packet_desc.peer_port_to = ntohs(udphdr->src);
    }
    else
    {
        ipsec_assert(0);
    }
    spd_entry_t *spd_entry = spd_get_entry_by_addr(&packet_desc);
    if (spd_entry == NULL)
    {
        pbuf_free(ret_p);
        return NULL;
    }
    return ret_p;
}

#endif