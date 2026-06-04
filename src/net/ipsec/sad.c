#ifdef CONFIG_LWIP_IPSEC
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 		The SAD and its interface
 * \author
 *		Vilhelm Jutvik <ville@imorgon.se>
 *
 */

/*
 * Copyright (c) 2012, Vilhelm Jutvik.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the Institute nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 * GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
 * NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * This file is part of the Contiki operating system.
 */

/**
 * Implementation of the SAD (and the SPD-S cache) as described in RFC 4301.
 *
 */
#include "lwip/ip.h"
#include "sad.h"
#include "spd.h"
#include <string.h>

// Security Association Database
sad_entry_t *sad_incoming_list = NULL;
sad_entry_t *sad_outgoing_list = NULL;

osMutexId_t sad_incoming_mutex;
osMutexId_t sad_outgoing_mutex;

/**
 * Allocating SPI values for incoming traffic.
 *
 * We can match an incoming packet to the IPSec stack by using its SPI (given that we don't support NAT nor multicast,
 * which we don't). This is possible since we're the one assigning this value in the SAi2 payload of
 * the IKE exchange. next_sad_initiator_spi keeps track of the highest value we've assigned so far.
 */
uint32_t next_sad_local_spi = SAD_DYNAMIC_SPI_START;

void sad_init()
{
    // next_sad_local_spi = SAD_DYNAMIC_SPI_START;
    sad_incoming_mutex = osMutexNew(NULL);
    sad_outgoing_mutex = osMutexNew(NULL);
}

/**
 * Anti-replay: Assert that the sequence number fits in the window of this SA
 * and update it.
 */
uint8_t sad_incoming_replay(sad_entry_t *entry, uint32_t seqno)
{
    // Get offset to the highest registered sequence number
    PRINTF("Incoming SA replay protection: seqno %u spi %x\n", entry->seqno, ntohl(entry->spi));

    if (seqno > entry->seqno)
    {
        // Highest sequence number observed. Window shifts to the right.
        entry->win = entry->win << (seqno - entry->seqno);
        entry->win = entry->win | 1U;
        entry->seqno = seqno;
    }
    else
    {
        // Sequence number is below the high end of the window
        uint32_t offset = entry->seqno - seqno;
        uint32_t mask = 1U << offset;
        if (offset > 31 || entry->win & mask)
        {
            PRINTF(IPSEC "Error: Dropping packet because its sequence number is outside the reception window or it has been seen before (replay)\n");
            return 1; // The sequence number is outside the window or the window position is occupied
        }

        entry->win |= mask;
    }

    return 0;
}

/**
 * Inserts an entry into the SAD for outgoing traffic.
 *
 * \param time_of_creation Time of creation. A value of zero signifies that this is a manual SA.
 */
sad_entry_t *sad_create_outgoing_entry(uint32_t time_of_creation)
{
    PRINTF(IPSEC "Allocating memory for outgoing SA struct\n");
    sad_entry_t *newentry = xy_malloc(sizeof(sad_entry_t));

    if (newentry == NULL)
    {
        ipsec_assert(0);
    }

    // Should we not assert that there's no traffic_desc overlap so that the invariant is upheld?

    // Outgoing entry's SPI is usually decided by the other party
    SAD_RESET_ENTRY(newentry, time_of_creation);
    osMutexAcquire(sad_outgoing_mutex, osWaitForever);
    newentry->next = sad_outgoing_list;
    sad_outgoing_list = newentry;
    osMutexRelease(sad_outgoing_mutex);
    return newentry;
}

/**
 * Create a new SAD entry for incoming traffic, insert it into the incomming SAD and allocate a new SPI
 *
 * \param time_of_creation Time of creation. A value of zero signifies that this is a manual SA.
 */
sad_entry_t *sad_create_incoming_entry(uint32_t time_of_creation)
{
    PRINTF(IPSEC "Allocating memory for incoming SA struct\n");
    sad_entry_t *newentry = xy_malloc(sizeof(sad_entry_t));

    if (newentry == NULL)
    {
        ipsec_assert(0);
    }

    SAD_RESET_ENTRY(newentry, time_of_creation);
    newentry->spi = htonl(next_sad_local_spi++);
    osMutexAcquire(sad_incoming_mutex, osWaitForever);
    newentry->next = sad_incoming_list;
    sad_incoming_list = newentry;
    osMutexRelease(sad_incoming_mutex);

    return newentry;
}

sad_entry_t *sad_create_outgoing_entry_manual(uint32_t spi, sa_ipsec_proto_type_t proto, sa_encr_transform_type_t encr, uint32_t encr_keylen, sa_integ_transform_type_t integ, uint32_t integ_keylen, uint8_t *sk_e, uint8_t *sk_a, ipsec_addr_set_t *traffic_desc, uint8_t mode)
{
    sad_entry_t *entry = xy_malloc(sizeof(sad_entry_t));

    if (entry == NULL)
    {
        ipsec_assert(0);
    }

    SAD_RESET_ENTRY(entry, 0);
    entry->spi = spi;
    entry->sa.proto = proto;
    entry->sa.encr = encr;
    entry->sa.encr_keylen = encr_keylen;
    entry->sa.integ = integ;
    memcpy(entry->sa.sk_e, sk_e, encr_keylen);
    memcpy(entry->sa.sk_a, sk_a, integ_keylen);
    memcpy(&entry->traffic_desc, traffic_desc, sizeof(ipsec_addr_set_t));
    entry->mode = mode;
    osMutexAcquire(sad_outgoing_mutex, osWaitForever);
    entry->next = sad_outgoing_list;
    sad_outgoing_list = entry;
    osMutexRelease(sad_outgoing_mutex);

    return entry;
}

sad_entry_t *sad_create_incoming_entry_manual(uint32_t spi, sa_ipsec_proto_type_t proto, sa_encr_transform_type_t encr, uint32_t encr_keylen, sa_integ_transform_type_t integ, uint32_t integ_keylen, uint8_t *sk_e, uint8_t *sk_a, ipsec_addr_set_t *traffic_desc, uint8_t mode)
{
    sad_entry_t *entry = xy_malloc(sizeof(sad_entry_t));

    if (entry == NULL)
    {
        ipsec_assert(0);
    }

    SAD_RESET_ENTRY(entry, 0);
    entry->spi = spi;
    entry->sa.proto = proto;
    entry->sa.encr = encr;
    entry->sa.encr_keylen = encr_keylen;
    entry->sa.integ = integ;
    memcpy(entry->sa.sk_e, sk_e, encr_keylen);
    memcpy(entry->sa.sk_a, sk_a, integ_keylen);
    memcpy(&entry->traffic_desc, traffic_desc, sizeof(ipsec_addr_set_t));
    entry->mode = mode;
    osMutexAcquire(sad_incoming_mutex, osWaitForever);
    entry->next = sad_incoming_list;
    sad_incoming_list = entry;
    osMutexRelease(sad_incoming_mutex);

    return entry;
}

/**
 * SAD lookup by address for outgoing traffic.
 *
 * \param addr The address
 *
 * \return A pointer to the SAD entry whose \c traffic_desc address set includes the address of \c addr.
 * NULL is returned if there's no such match.
 *
 */
sad_entry_t *sad_get_outgoing_entry(ipsec_addr_t *addr)
{
    sad_entry_t *entry;

    osMutexAcquire(sad_outgoing_mutex, osWaitForever);

    entry = sad_outgoing_list;
    while (entry)
    {
        if (ipsec_a_is_member_of_b(addr, &entry->traffic_desc))
        {
            osMutexRelease(sad_outgoing_mutex);
            return entry;
        }
        entry = entry->next;
    }

    osMutexRelease(sad_outgoing_mutex);

    return NULL;
}

sad_entry_t *sad_get_incoming_entry(ipsec_addr_t *addr)
{
    sad_entry_t *entry;

    osMutexAcquire(sad_incoming_mutex, osWaitForever);

    entry = sad_incoming_list;
    while (entry)
    {
        if (ipsec_a_is_member_of_b(addr, &entry->traffic_desc))
        {
            osMutexRelease(sad_incoming_mutex);
            return entry;
        }
        entry = entry->next;
    }

    osMutexRelease(sad_incoming_mutex);

    return NULL;
}

/**
 * SAD lookup by SPI number for incoming traffic.
 *
 * \param spi The SPI number of the sought entry (in network byte order)
 *
 * \return A pointer to the SAD entry whose SPI match that of \c spi. NULL is returned if there's no such match.
 *
 */
sad_entry_t *sad_get_incoming_entry_by_spi(uint32_t spi)
{
    sad_entry_t *entry;

    osMutexAcquire(sad_incoming_mutex, osWaitForever);

    entry = sad_incoming_list;
    while (entry)
    {
        if (entry->spi == spi)
        {
            osMutexRelease(sad_incoming_mutex);
            return entry;
        }
        entry = entry->next;
    }

    osMutexRelease(sad_incoming_mutex);

    return NULL;
}

void sad_delete_outgoing_entry(ipsec_addr_t *addr)
{
    sad_entry_t *entry;
    sad_entry_t *prev = NULL;

    osMutexAcquire(sad_outgoing_mutex, osWaitForever);

    entry = sad_outgoing_list;
    while (entry)
    {
        if (ipsec_a_is_member_of_b(addr, &entry->traffic_desc))
        {
            if (prev)
            {
                prev->next = entry->next;
            }
            else
            {
                sad_outgoing_list = entry->next;
            }
            xy_free(entry);
            break;
        }
        prev = entry;
        entry = entry->next;
    }

    osMutexRelease(sad_outgoing_mutex);
}

void sad_delete_incoming_entry(ipsec_addr_t *addr)
{
    sad_entry_t *entry;
    sad_entry_t *prev = NULL;

    osMutexAcquire(sad_incoming_mutex, osWaitForever);

    entry = sad_incoming_list;
    while (entry)
    {
        if (ipsec_a_is_member_of_b(addr, &entry->traffic_desc))
        {
            if (prev)
            {
                prev->next = entry->next;
            }
            else
            {
                sad_incoming_list = entry->next;
            }
            xy_free(entry);
            break;
        }
        prev = entry;
        entry = entry->next;
    }

    osMutexRelease(sad_incoming_mutex);
}

/**
 * Remove outgoing SAD entry (i.e. kill SA)
 */
void sad_remove_outgoing_entry(sad_entry_t *sad_entry)
{
    sad_entry_t *cur, *prev = NULL;
    osMutexAcquire(sad_outgoing_mutex, osWaitForever);
    cur = sad_outgoing_list;
    while (cur)
    {
        if (cur == sad_entry)
        {
            if (prev)
                prev->next = cur->next;
            else
                sad_outgoing_list = cur->next;
            xy_free(cur);
            break;
        }
        prev = cur;
        cur = cur->next;
    }
    osMutexRelease(sad_outgoing_mutex);
}

/**
 * Remove SAD entry (i.e. kill SA)
 */
void sad_remove_incoming_entry(sad_entry_t *sad_entry)
{
    sad_entry_t *cur, *prev = NULL;
    osMutexAcquire(sad_incoming_mutex, osWaitForever);
    cur = sad_incoming_list;
    while (cur)
    {
        if (cur == sad_entry)
        {
            if (prev)
                prev->next = cur->next;
            else
                sad_incoming_list = cur->next;
            xy_free(cur);
            break;
        }
        prev = cur;
        cur = cur->next;
    }
    osMutexRelease(sad_incoming_mutex);
}

/** @} */
#endif