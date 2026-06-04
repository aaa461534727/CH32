#ifdef CONFIG_LWIP_IPSEC
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 			Common functionality for IPsec described in RFC 4301
 * \author
 *			Vilhelm Jutvik <ville@imorgon.se>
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

#include <string.h>
#include "common_ipsec.h"

uint8_t ip4_addr_a_is_in_closed_interval_bc(ip4_addr_t *a, ip4_addr_t *b, ip4_addr_t *c)
{
    return memcmp(a, b, sizeof(ip4_addr_t)) >= 0 && memcmp(a, c, sizeof(ip4_addr_t)) <= 0;
}

uint8_t ip6_addr_a_is_in_closed_interval_bc(ip_addr_t *a, ip_addr_t *b, ip_addr_t *c)
{
    return memcmp(a, b, 16) >= 0 && memcmp(a, c, 16) <= 0;
}

/**
 * Compares an address and an adresses set and returns a value indicating whether or not \b a is a member of the set \b b.
 *
 * \return  1 if \b a is a \b member of \b b, 0 otherwise.
 */
uint8_t ipsec_a_is_member_of_b(ipsec_addr_t *a, ipsec_addr_set_t *b)
{
    if (a->ip_type == b->ip_type)
    {
        return (a->ip_type == IPSEC_IPV6_TYPE ? ip6_addr_a_is_in_closed_interval_bc(&a->peer_addr, &b->peer_addr_from, &b->peer_addr_to) : ip4_addr_a_is_in_closed_interval_bc(&a->peer_addr, &b->peer_addr_from, &b->peer_addr_to)) &&
               a_is_in_closed_interval_bc(a->my_port_from, a->my_port_to, b->my_port_from, b->my_port_to) &&
               a_is_in_closed_interval_bc(a->peer_port_from, a->peer_port_to, b->peer_port_from, b->peer_port_to) &&
               (b->nextlayer_proto == SPD_SELECTOR_NL_ANY_PROTOCOL || a->nextlayer_proto == b->nextlayer_proto);
    }
    return 0;
}

/**
 * Get a random string. Any given output will be reproduced for the same seed and len.
 */
void ipsec_random(uint8_t *out, uint16_t len)
{
    uint8_t *ptr;
    for (ptr = out; ptr < out + len; ++ptr)
        *ptr = (uint8_t)rand();
}

/** @} */
#endif