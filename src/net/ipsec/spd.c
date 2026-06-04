#ifdef CONFIG_LWIP_IPSEC
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 		The SPD's interface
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

/** @} */

#include "spd.h"
#include "ipsec_proc.h"
#include "common_ipsec.h"
#include "spd_conf.h"
#include <string.h>
#include "xy_system.h"

/**
 * Return the SPD entry that applies to traffic of type \c addr
 *
 * \return the first entry (from the top) whose selector includes the address \c addr. NULL is returned if no such is found
 * (shouldn't happen because there *should* be a catch-all entry at the SPD's end).
 *
 */

spd_entry_t *spd_entry_list = NULL;
osMutexId_t spd_entry_mutex;

void insert_spd_entry(spd_entry_t *entry)
{
    if (entry == NULL)
    {
        return;
    }
    osMutexAcquire(spd_entry_mutex, osWaitForever);

    entry->next = spd_entry_list;
    spd_entry_list = entry;

    osMutexRelease(spd_entry_mutex);
}

spd_entry_t *spd_get_entry_by_addr(ipsec_addr_t *addr)
{
    spd_entry_t *spd_entry;
    osMutexAcquire(spd_entry_mutex, osWaitForever);
    spd_entry = spd_entry_list;
    while (spd_entry)
    {
        if (ipsec_a_is_member_of_b(addr, (ipsec_addr_set_t *)&spd_entry->selector))
        {
            osMutexRelease(spd_entry_mutex);
            return spd_entry;
        }
        spd_entry = spd_entry->next;
    }
    osMutexRelease(spd_entry_mutex);
    return NULL;
}

void spd_delete_entry_by_addr(ipsec_addr_t *addr)
{
    spd_entry_t *spd_entry, *prev = NULL;
    osMutexAcquire(spd_entry_mutex, osWaitForever);
    spd_entry = spd_entry_list;
    while (spd_entry)
    {
        if (ipsec_a_is_member_of_b(addr, (ipsec_addr_set_t *)&spd_entry->selector))
        {
            if (prev)
            {
                prev->next = spd_entry->next;
            }
            else
            {
                spd_entry_list = spd_entry->next;
            }
            xy_free(spd_entry);
            osMutexRelease(spd_entry_mutex);
            return;
        }
        prev = spd_entry;
        spd_entry = spd_entry->next;
    }
    osMutexRelease(spd_entry_mutex);
    return;
}

void spd_delete_entry(spd_entry_t *spd_entry)
{
    spd_entry_t *cur, *prev = NULL;
    osMutexAcquire(spd_entry_mutex, osWaitForever);
    cur = spd_entry_list;
    while (cur)
    {
        if (cur == spd_entry)
        {
            if (prev)
                prev->next = cur->next;
            else
                spd_entry_list = cur->next;
            xy_free(cur);
            osMutexRelease(spd_entry_mutex);
            return;
        }
        prev = cur;
        cur = cur->next;
    }
    osMutexRelease(spd_entry_mutex);
    return;
}

spd_entry_t *create_new_spd_entry(uint8_t is_ipv6, ip_addr_t *my_addr, ip_addr_t *peer_addr_from, ip_addr_t *peer_addr_to, uint8_t nextlayer_proto, uint16_t my_port_from, uint16_t my_port_to, uint16_t peer_port_from, uint16_t peer_port_to, const spd_proposal_tuple_t *child_offer)
{
    spd_entry_t *spd_entry = (spd_entry_t *)xy_malloc(sizeof(spd_entry_t));

    spd_entry->next = NULL;
    memcpy(&spd_entry->selector.my_addr, my_addr, sizeof(ip_addr_t));
    memcpy(&spd_entry->selector.peer_addr_from, peer_addr_from, sizeof(ip_addr_t));
    memcpy(&spd_entry->selector.peer_addr_to, peer_addr_to, sizeof(ip_addr_t));
    spd_entry->selector.ip_type = is_ipv6 ? IPSEC_IPV6_TYPE : IPSEC_IPV4_TYPE;
    spd_entry->selector.nextlayer_proto = nextlayer_proto;
    spd_entry->selector.my_port_from = my_port_from;
    spd_entry->selector.my_port_to = my_port_to;
    spd_entry->selector.peer_port_from = peer_port_from;
    spd_entry->selector.peer_port_to = peer_port_to;

    spd_entry->offer = child_offer == NULL ? my_ah_esp_proposal : child_offer;

    insert_spd_entry(spd_entry);

    return spd_entry;
}

void spd_init()
{
    spd_entry_mutex = osMutexNew(NULL);
}

/** @} */
#endif