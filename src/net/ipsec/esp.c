#ifdef CONFIG_LWIP_IPSEC
/** @file esp.c
 *  @brief This module contains the Encapsulating Security Payload code
 *
 *  <B>OUTLINE:</B>
 *
 *  <B>IMPLEMENTATION:</B>
 * All functions work in-place (i.g. mainipulate directly the original
 * packet without copying any data). For the encapsulation routine,
 * the caller must ensure that space for the new IP and ESP header are
 * available in front of the packet:
 *
 *  <pre>
 *                              | pointer to packet header
 *     ________________________\/________________________________________________
 *    |          |       |      |                             | padd       | ev. |
 *    | Ethernet | newIP | ESP  |   original (inner) packet   | next-proto | ICV |
 *    |__________|_______|______|_____________________________|____________|_____|
 *    |                         |                             |                  |
 *    |<-room for new headers-->|                             |<-   room tail  ->|
 *  </pre>
 *
 */

#include <string.h>
#include <stdint.h>

#include "lwip/ip.h"
#include "lwip/prot/ip6.h"
#include "lwip/inet_chksum.h"
#include "ipsec_proc.h"
#include "common_ipsec.h"
#include "esp.h"
#include "spd.h"
#include "sad.h"
#include "encr.h"
#include "integ.h"
#include "sa.h"

/**
 * Decapsulates an IP packet containing an ESP header.
 */
ipsec_status ipsec_esp_decapsulate_4(struct ip_hdr *hdr, int *len)
{
    uint8_t ip_header_len = (hdr->_v_hl & 0x0f) * 4;
    uint8_t *inner_hdr;
    struct esp_header *esp_header;
    sad_entry_t *sad_entry;
    uint8_t ivlen;

    // The packet is protected. Follow step 3a p. 61 in the RFC.
    esp_header = (struct esp_header *)((uint8_t *)hdr + ip_header_len);
    // No network-to-host conversion of the SPI as we store our SPIs in network byte order internally
    if ((sad_entry = sad_get_incoming_entry_by_spi(esp_header->spi)) == NULL)
    {
        return IPSEC_STATUS_FAILURE;
    }
    if (sad_entry->sa.encr == SA_ENCR_NULL) // See note in sa.c
        ivlen = 0;
    else
        ivlen = sa_encr_ivlen[sad_entry->sa.encr];
    /**
     * Derive variables that are SA dependent
     */
    const uint8_t icvlen = sad_entry->sa.integ ? IPSEC_ICVLEN : 0;
    uint8_t *iv = ((uint8_t *)esp_header) + sizeof(struct esp_header);
    uint16_t auth_data_len = ntohs(hdr->_len) - ip_header_len - icvlen;

    // Prepare encryption data
    encr_data_t encr_data;
    integ_data_t integ_data;
    uint8_t esp_marker = PROTO_ESP;

    // Assert integrity (if protected)
    if (sad_entry->sa.integ)
    {
        integ_data.type = sad_entry->sa.integ;
        integ_data.data = (uint8_t *)esp_header;
        integ_data.datalen = auth_data_len;
        integ_data.keymat = &sad_entry->sa.sk_a[0];
        integ_data.out = (uint8_t *)&encr_data.icv;
        integ(&integ_data);
    }

    // Confidentiality
    encr_data.type = sad_entry->sa.encr;
    encr_data.keymat = &sad_entry->sa.sk_e[0];
    encr_data.keylen = sad_entry->sa.encr_keylen;
    encr_data.integ_data = (uint8_t *)esp_header;
    encr_data.encr_data = iv;
    encr_data.encr_datalen = auth_data_len - sizeof(struct esp_header);
    encr_data.ip_next_hdr = &esp_marker; // Non-NULL to indicate ESP header
    espsk_unpack(&encr_data);

    /**
     * Verify ICV
     */
    if (memcmp((uint8_t *)esp_header + auth_data_len, &encr_data.icv, sizeof(encr_data.icv)))
    {
        // IPSECDBG_PRINTF("IPsec: ICV mismatch, dropping packet.\n");
        return IPSEC_STATUS_FAILURE;
    }

    /**
     * Replay protection (dynamic SAs only!)
     */
    if (SAD_ENTRY_IS_DYNAMIC(sad_entry) && sad_incoming_replay(sad_entry, ntohl(esp_header->seqno)))
    {
        // IPSECDBG_PRINTF(IPSEC "Error: This packet is a replay\n");
        return IPSEC_STATUS_FAILURE;
    }

    inner_hdr = iv + ivlen;
    if (sad_entry->mode == IPSEC_TUNNEL)
    {
        *len = ntohs(((struct ip_hdr *)inner_hdr)->_len);
        memcpy((void *)hdr, (void *)inner_hdr, ntohs(((struct ip_hdr *)inner_hdr)->_len));
    }
    else
    {
        uint32_t inner_len = auth_data_len - sizeof(struct esp_header) - 2 - encr_data.padlen - ivlen;
        hdr->_proto = *encr_data.ip_next_hdr;
        memcpy((void *)esp_header, (void *)inner_hdr, inner_len);
        *len = ip_header_len + inner_len;
        hdr->_len = ntohs(ip_header_len + inner_len);
        hdr->_chksum = 0;
        hdr->_chksum = inet_chksum(hdr, ip_header_len);
    }

    return IPSEC_STATUS_SUCCESS;
}

/**
 * Encapsulates an IP packet into an ESP packet which will again be added to an IP packet.
 */
ipsec_status ipsec_esp_encapsulate_4(struct ip_hdr *packet, int *len, sad_entry_t *sad_entry)
{
    uint8_t ip_header_len = (packet->_v_hl & 0x0f) * 4;
    struct esp_header *esp_header = (struct esp_header *)((uint8_t *)packet + ip_header_len);
    struct ip_hdr *new_ip_header = packet;
    uint16_t data_len;
    uint8_t next_header;
    uint8_t ivlen;
    if (sad_entry->sa.encr == SA_ENCR_NULL) // See note in sa.c
        ivlen = 0;
    else
        ivlen = sa_encr_ivlen[sad_entry->sa.encr];

    if (sad_entry->mode == IPSEC_TUNNEL)
    {
        data_len = ntohs(packet->_len);
        /* Backup next header before updating to "ESP" */
        next_header = 0x04;

        /* Move IP payload, leaving space to ESP header */
        memmove(((uint8_t *)packet) + sizeof(struct ip_hdr) + sizeof(struct esp_header) + ivlen, packet, data_len);
    }
    else
    {
        data_len = ntohs(packet->_len) - ip_header_len;
        /* Backup next header before updating to "ESP" */
        next_header = packet->_proto;

        /* Move IP payload, leaving space to ESP header */
        memmove(((uint8_t *)packet) + sizeof(struct ip_hdr) + sizeof(struct esp_header) + ivlen, (uint8_t *)packet + ip_header_len, data_len);
    }

    /* Set ESP header */
    esp_header->spi = sad_entry->spi;
    esp_header->seqno = htonl(++sad_entry->seqno);

    if (!esp_header->seqno)
    {
        // IPSECDBG_PRINTF(IPSEC "Error: Sequence number overflow. Removing SAD entry.\n");
        sad_remove_outgoing_entry(sad_entry);
        goto drop;
    }

    // IPSECDBG_PRINTF("Outgoing before pack:\n");
    // MEMPRINT("Outgoing before pack:\n", (uint8_t *)esp_header, data_len + 30);
    encr_data_t encr_data = {
        .type = sad_entry->sa.encr,
        .keymat = sad_entry->sa.sk_e,
        .keylen = sad_entry->sa.encr_keylen,
        .integ_data = (uint8_t *)esp_header,
        .encr_data = (uint8_t *)esp_header + sizeof(struct esp_header),
        .encr_datalen = data_len + ivlen,
        .ops = sad_entry->seqno,
        .ip_next_hdr = &next_header};
    espsk_pack(&encr_data);
    // IPSECDBG_PRINTF("Outgoing after pack:\n");
    // MEMPRINT("Outgoing after pack:\n", (uint8_t *)esp_header, data_len + 30);

    /**
     * Extend IP length
     *
     * At this point data_len accounts for everything above IP (UDP/TCP + data).
     * In addition to that we have: ESP header + IV + Padding + Padding length field + Next header field
     */
    data_len += sizeof(struct esp_header) + ivlen + encr_data.padlen + 2;
    // data_len = encr_data.encr_datalen + ivlen + sizeof(struct esp_header);
    // IPSECDBG_PRINTF("encr_data.padlen: %u data_len: %u\n", encr_data.padlen, data_len);

    /**
     * Integrity
     */
    if (sad_entry->sa.integ)
    {
        // IPSECDBG_PRINTF("data_len: %u\n", data_len);
        // MEMPRINT("Before integ:\n", (uint8_t *)esp_header, data_len + 30);
        integ_data_t integ_data = {
            .type = sad_entry->sa.integ,
            .data = (uint8_t *)esp_header,          // The start of the data
            .datalen = data_len,                    // the length of the data
            .keymat = sad_entry->sa.sk_a,           // The start of the KEYMAT
            .out = (uint8_t *)esp_header + data_len // Where the output will be written. Always IPSEC_ICVLEN bytes.
        };
        integ(&integ_data);
        // MEMPRINT("After integ:\n", (uint8_t *)esp_header, data_len + 30);

        /**
         * Extend IP length to accomodate the ICV
         */
        data_len += IPSEC_ICVLEN;
    }

    /* set ip header fields */
    new_ip_header->_len = htons(data_len + sizeof(struct ip_hdr));
    new_ip_header->_proto = IPSEC_PROTO_ESP;
    new_ip_header->_v_hl = 0x45;
    // new_ip_header->_tos = tos;
    // new_ip_header->id = 1000; /**@todo id must be generated properly and incremented */
    new_ip_header->_offset = 0;
    // new_ip_header->ttl = 64;
    new_ip_header->_chksum = 0;
    // new_ip_header->src = src_addr;
    // new_ip_header->dest = dest_addr;

    new_ip_header->_chksum = inet_chksum(new_ip_header, sizeof(struct ip_hdr));

    *len = data_len + sizeof(struct ip_hdr);

    return IPSEC_STATUS_SUCCESS;
drop:
    return IPSEC_STATUS_FAILURE;
}

/**
 * Decapsulates an IP packet containing an ESP header.
 */
ipsec_status ipsec_esp_decapsulate_6(struct ip6_hdr *hdr, int *len)
{
    uint8_t ip_header_len = sizeof(struct ip6_hdr);
    uint8_t *inner_hdr;
    struct esp_header *esp_header;
    sad_entry_t *sad_entry;
    uint8_t ivlen;

    // The packet is protected. Follow step 3a p. 61 in the RFC.
    esp_header = (struct esp_header *)((uint8_t *)hdr + sizeof(struct ip6_hdr));
    // No network-to-host conversion of the SPI as we store our SPIs in network byte order internally
    if ((sad_entry = sad_get_incoming_entry_by_spi(esp_header->spi)) == NULL)
    {
        return IPSEC_STATUS_FAILURE;
    }
    if (sad_entry->sa.encr == SA_ENCR_NULL) // See note in sa.c
        ivlen = 0;
    else
        ivlen = sa_encr_ivlen[sad_entry->sa.encr];
    /**
     * Derive variables that are SA dependent
     */
    const uint8_t icvlen = sad_entry->sa.integ ? IPSEC_ICVLEN : 0;
    uint8_t *iv = ((uint8_t *)esp_header) + sizeof(struct esp_header);
    uint16_t auth_data_len = ntohs(hdr->_plen) - icvlen;

    // Prepare encryption data
    encr_data_t encr_data;
    integ_data_t integ_data;
    uint8_t esp_marker = PROTO_ESP;

    // Assert integrity (if protected)
    if (sad_entry->sa.integ)
    {
        integ_data.type = sad_entry->sa.integ;
        integ_data.data = (uint8_t *)esp_header;
        integ_data.datalen = auth_data_len;
        integ_data.keymat = &sad_entry->sa.sk_a[0];
        integ_data.out = (uint8_t *)&encr_data.icv;
        integ(&integ_data);
    }

    // Confidentiality
    encr_data.type = sad_entry->sa.encr;
    encr_data.keymat = &sad_entry->sa.sk_e[0];
    encr_data.keylen = sad_entry->sa.encr_keylen;
    encr_data.integ_data = (uint8_t *)esp_header;
    encr_data.encr_data = iv;
    encr_data.encr_datalen = auth_data_len - sizeof(struct esp_header);
    encr_data.ip_next_hdr = &esp_marker; // Non-NULL to indicate ESP header
    espsk_unpack(&encr_data);

    /**
     * Verify ICV
     */
    if (memcmp((uint8_t *)esp_header + auth_data_len, &encr_data.icv, sizeof(encr_data.icv)))
    {
        // IPSECDBG_PRINTF("IPsec: ICV mismatch, dropping packet.\n");
        return IPSEC_STATUS_FAILURE;
    }

    /**
     * Replay protection (dynamic SAs only!)
     */
    if (SAD_ENTRY_IS_DYNAMIC(sad_entry) && sad_incoming_replay(sad_entry, ntohl(esp_header->seqno)))
    {
        // IPSECDBG_PRINTF(IPSEC "Error: This packet is a replay\n");
        return IPSEC_STATUS_FAILURE;
    }
    inner_hdr = iv + ivlen;
    if (sad_entry->mode == IPSEC_TUNNEL)
    {
        *len = ntohs(((struct ip6_hdr *)inner_hdr)->_plen) + sizeof(struct ip6_hdr);

        memcpy((void *)hdr, (void *)inner_hdr, ntohs(((struct ip6_hdr *)inner_hdr)->_plen) + sizeof(struct ip6_hdr));
    }
    else
    {
        uint32_t inner_len = auth_data_len - sizeof(struct esp_header) - 2 - encr_data.padlen - ivlen;
        hdr->_nexth = *encr_data.ip_next_hdr;
        memcpy((void *)esp_header, (void *)inner_hdr, inner_len);
        *len = ip_header_len + inner_len;
        hdr->_plen = ntohs(inner_len);
    }

    return IPSEC_STATUS_SUCCESS;
}

/**
 * Encapsulates an IP packet into an ESP packet which will again be added to an IP packet.
 */
ipsec_status ipsec_esp_encapsulate_6(struct ip6_hdr *packet, int *len, sad_entry_t *sad_entry)
{
    uint8_t ip_header_len = sizeof(struct ip6_hdr);
    struct esp_header *esp_header = (struct esp_header *)((uint8_t *)packet + ip_header_len);
    struct ip6_hdr *new_ip6_header = packet;
    uint16_t data_len;
    uint8_t next_header;
    uint8_t ivlen;
    if (sad_entry->sa.encr == SA_ENCR_NULL) // See note in sa.c
        ivlen = 0;
    else
        ivlen = sa_encr_ivlen[sad_entry->sa.encr];

    if (sad_entry->mode == IPSEC_TUNNEL)
    {
        data_len = ntohs(packet->_plen) + ip_header_len;

        /* Backup next header before updating to "ESP" */
        next_header = 0x29;

        /* Move IP payload, leaving space to ESP header */
        memmove(((uint8_t *)packet) + sizeof(struct ip6_hdr) + sizeof(struct esp_header) + ivlen, packet, data_len);
    }
    else
    {
        data_len = ntohs(packet->_plen);

        /* Backup next header before updating to "ESP" */
        next_header = packet->_nexth;

        /* Move IP payload, leaving space to ESP header */
        memmove(((uint8_t *)packet) + sizeof(struct ip6_hdr) + sizeof(struct esp_header) + ivlen, (uint8_t *)packet + ip_header_len, data_len);
    }

    /* Set ESP header */
    esp_header->spi = sad_entry->spi;
    esp_header->seqno = htonl(++sad_entry->seqno);

    if (!esp_header->seqno)
    {
        // IPSECDBG_PRINTF(IPSEC "Error: Sequence number overflow. Removing SAD entry.\n");
        sad_remove_outgoing_entry(sad_entry);
        goto drop;
    }

    // IPSECDBG_PRINTF("Outgoing before pack:\n");
    // MEMPRINT("Outgoing before pack:\n", (uint8_t *)esp_header, data_len + 30);
    encr_data_t encr_data = {
        .type = sad_entry->sa.encr,
        .keymat = sad_entry->sa.sk_e,
        .keylen = sad_entry->sa.encr_keylen,
        .integ_data = (uint8_t *)esp_header,
        .encr_data = (uint8_t *)esp_header + sizeof(struct esp_header),
        .encr_datalen = data_len + ivlen,
        .ops = sad_entry->seqno,
        .ip_next_hdr = &next_header};
    espsk_pack(&encr_data);
    // IPSECDBG_PRINTF("Outgoing after pack:\n");
    // MEMPRINT("Outgoing after pack:\n", (uint8_t *)esp_header, data_len + 30);

    /**
     * Extend IP length
     *
     * At this point data_len accounts for everything above IP (UDP/TCP + data).
     * In addition to that we have: ESP header + IV + Padding + Padding length field + Next header field
     */
    data_len += sizeof(struct esp_header) + ivlen + encr_data.padlen + 2;
    // data_len = encr_data.encr_datalen + ivlen + sizeof(struct esp_header);
    // IPSECDBG_PRINTF("encr_data.padlen: %u data_len: %u\n", encr_data.padlen, data_len);

    /**
     * Integrity
     */
    if (sad_entry->sa.integ)
    {
        // IPSECDBG_PRINTF("data_len: %u\n", data_len);
        // MEMPRINT("Before integ:\n", (uint8_t *)esp_header, data_len + 30);
        integ_data_t integ_data = {
            .type = sad_entry->sa.integ,
            .data = (uint8_t *)esp_header,          // The start of the data
            .datalen = data_len,                    // the length of the data
            .keymat = sad_entry->sa.sk_a,           // The start of the KEYMAT
            .out = (uint8_t *)esp_header + data_len // Where the output will be written. Always IPSEC_ICVLEN bytes.
        };
        integ(&integ_data);
        // MEMPRINT("After integ:\n", (uint8_t *)esp_header, data_len + 30);

        /**
         * Extend IP length to accomodate the ICV
         */
        data_len += IPSEC_ICVLEN;
    }

    /* set ip header fields */
    new_ip6_header->_plen = htons(data_len);
    new_ip6_header->_nexth = IPSEC_PROTO_ESP;
    // new_ip6_header->_v_tc_fl = htonl(0x60000000);
    // new_ip6_header->_hoplim = 255;

    *len = data_len + sizeof(struct ip6_hdr);

    return IPSEC_STATUS_SUCCESS;
drop:
    return IPSEC_STATUS_FAILURE;
}
#endif