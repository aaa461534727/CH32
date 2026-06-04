/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 		Main IKEv2 functions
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

#ifndef __IKE_H__
#define __IKE_H__

#include <stdint.h>
#include "lwip/ip_addr.h"

typedef enum
{
    IKE_STATE_NONE = 1,
    IKE_STATE_INIT,
    IKE_STATE_INIT_SENT,
    IKE_STATE_INIT_RECEIVED,
    IKE_STATE_AUTH_SENT,
    IKE_STATE_AUTH_RECEIVED
} ike_state_e;

typedef enum
{
    IKE_IPV4_TYPE,
    IKE_IPV6_TYPE
} IKE_IP_TYPE;

typedef enum
{
    IKE_OPERATION_CREATE,
    IKE_OPERATION_DELETE
} IKE_OPERATION_TYPE;

// only support ipv4 ike communication now for simplicity, but both ipv4 and ipv6 traffic selector could be negotiated
typedef struct ike_msg_s
{
    IKE_OPERATION_TYPE ike_operation;
    ip_addr_t ike_server_addr;

    int use_transport_mode;

    IKE_IP_TYPE ts_ip_type; // 0: ipv4, 1: ipv6
    ip_addr_t my_addr;
    ip_addr_t peer_addr;

    /**
     * Next layer protocol type.
     *
     * A value of SPD_SELECTOR_NL_ANY_PROTOCOL is magic and should be interpreted as ANY protocol.
     */
    uint8_t nextlayer_proto;

    uint16_t my_port_from, my_port_to;     // Next layer destination port range
    uint16_t peer_port_from, peer_port_to; // Next layer destination port range

    uint8_t *child_offer;
} ike_msg_t;

/**
 * Call this to initiate the IKEv2 service
 */
void ike_init(void);
int send_msg_2_ike(IKE_OPERATION_TYPE ike_operation, int use_transport_mode, int is_child_ipv6, ip_addr_t *ike_server_addr, ip_addr_t *my_addr, ip_addr_t *peer_addr, uint8_t nextlayer_proto, uint16_t my_port_from, uint16_t my_port_to, uint16_t peer_port_from, uint16_t peer_port_to, uint8_t *child_offer);

#endif

/** @} */