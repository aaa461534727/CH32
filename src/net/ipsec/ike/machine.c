#if defined(CONFIG_LWIP_IKE_CORE)
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 		Helper functions for the state machines
 * \details
 * 		Definitions for the Mealy State Machine implementing the behavior of IKEv2.
 * 		Everything in this file pertains to RFC 5996 (hereafter referred to as "the RFC").
 *
 * 		The machine is designed for memory efficiency, translating into an emphasis of code
 * 		reuse and small memory buffers.
 *
 * 		Code reuse is improved by only placing state transition code into the states. Transition-specific
 * 		code with side effects and message generation are placed in the edges' functions
 * 		(which can be reused over multiple different transitions).
 *
 * 		As for the latter, instead of storing a copy (approx. 100 B - 1 kB) of the last transmitted message, should a retransmission
 * 		be warranted the last transition is simply undone and then redone. This is accomplished by using the
 * 		associated functions do_ and undo, respectively.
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

#include <string.h>
#include <stdlib.h>
#include "common_ike.h"
#include "machine.h"
#include "payload.h"
#include "ike.h"
#include "lwip/ip.h"
#include "spd_conf.h"

/**
 * IKEv2's behaviour is implemented as a mealy machine. These are its states:
 *
 *
 * Cost of using memory pointers (16 bit pointers):
 *   4 B * session_count   # References for current and past state (RAM)
 *   4 B * state_count     # With the assumption that each state references two other states, on average (ROM)
 *
 * Cost of using enums (8 bit enums, 16 bit pointers):
 *   4 B * session_count   # State id and state
 *   2 B * state_count     # With the assumption that each state references two other states, on average
 */

#define SA_INDEX(arg) arg - 1

// Initialize the session table
ike_statem_session_t *sessions_list = NULL;
osMutexId_t sessions_mutex;

// State machine declaration
// IKE_STATEM_DECLARE_STATEFN(name, type)
// ike_statem_statefn_ret_t ike_statem_##name##_##type##(ike_statem_session_t *session)

/**
 * Next free value for IKE SPI allocation. To be incremented upon creation of a new IKE SA.
 */
// uint16_t next_my_spi;

// Initialize the state machine
void ike_statem_init()
{
    sessions_mutex = osMutexNew(NULL);
}

void insert_session(ike_statem_session_t *session)
{
    if (session == NULL)
    {
        return;
    }
    osMutexAcquire(sessions_mutex, osWaitForever);

    session->next = sessions_list;
    sessions_list = session;

    osMutexRelease(sessions_mutex);
}

ike_statem_session_t *ike_statem_session_init()
{
    PRINTF(IPSEC_IKE "Allocating memory for IKE session struct\n");
    ike_statem_session_t *session = xy_malloc(sizeof(ike_statem_session_t));

    if (session == NULL)
    {
        PRINTF(IPSEC_IKE_ERROR "Could not initiate IKE session\n");
        ipsec_assert(0);
    }

    PRINTF(IPSEC_IKE "Initiating IKE session %p\n", session);
    insert_session(session);

    session->msg_buf = xy_malloc(IKE_BUF_LEN);

    // Set the SPIs.
    session->peer_spi_high = 0U;
    session->peer_spi_low = 0U;
    do
    {
        IKE_STATEM_MYSPI_SET_NEXT(session->initiator_and_my_spi);
    } while (IKE_STATEM_MYSPI_GET_MYSPI(session) == 0);

    session->my_msg_id = session->peer_msg_id = 0;

    PRINTF(IPSEC_IKE "Allocating memory for IKE session ephemeral info struct\n");
    // malloc() will do as this memory will soon be freed and thus won't clog up the heap for long.
    session->ephemeral_info = xy_malloc(sizeof(ike_statem_ephemeral_info_t));

    if (session->ephemeral_info == NULL)
    {
        PRINTF(IPSEC_IKE_ERROR "Could not allocate memory for ephemeral data structures\n");
        ipsec_assert(0);
    }

    // This random seed will be used for generating our nonce
    ipsec_random(session->ephemeral_info->my_nonce, IKE_PAYLOAD_MYNONCE_LEN);

    /**
     * Generate the private key
     *
     * We're not interested in reusing the DH exponentials across sessions ("2.12.  Reuse of Diffie-Hellman Exponentials")
     * as the author finds the cost of storing them in memory exceeding the cost of the computation.
     */
    PRINTF(IPSEC_IKE "Generating private ECC key\n");

    mbedtls_entropy_context *entropy = &session->ephemeral_info->entropy;
    mbedtls_ctr_drbg_context *ctr_drbg = &session->ephemeral_info->ctr_drbg;
    const char *custom_str = "ecdh_xy";
    mbedtls_entropy_init(entropy);
    mbedtls_ctr_drbg_init(ctr_drbg);

    if (mbedtls_ctr_drbg_seed(ctr_drbg, mbedtls_entropy_func, entropy, (const unsigned char *)custom_str, strlen(custom_str)) != 0)
    {
        ipsec_assert(0);
    }

    mbedtls_ecp_group_id grp_id = get_mbedtls_ecp_group_id(SA_IKE_MODP_GROUP);
    if (grp_id == MBEDTLS_ECP_DP_NONE)
    {
        uint32_t modp_bytes_value = get_mbedtls_modp_bytes_value(SA_IKE_MODP_GROUP);
        if (modp_bytes_value == 0)
        {
            ipsec_assert(0);
        }

        // only support 2048 modp now, TODO: support other modp
        if (SA_IKE_MODP_GROUP != SA_DH_2048_MODP_GROUP)
        {
            ipsec_assert(0);
        }
        session->ephemeral_info->ecp_modp_flag = MODP_FLAG;
        mbedtls_dhm_init(&session->ephemeral_info->ecp_modp_info.dhm_ctx);
        const unsigned char dhm_p[] = MBEDTLS_DHM_RFC3526_MODP_2048_P_BIN;
        const unsigned char dhm_g[] = MBEDTLS_DHM_RFC3526_MODP_2048_G_BIN;
        mbedtls_mpi P, G;
        mbedtls_mpi_init(&P);
        mbedtls_mpi_init(&G);
        if (mbedtls_mpi_read_binary(&P, dhm_p, sizeof(dhm_p)) < 0 || mbedtls_mpi_read_binary(&G, dhm_g, sizeof(dhm_g)) < 0)
        {
            ipsec_assert(0);
        }
        if (mbedtls_dhm_set_group(&session->ephemeral_info->ecp_modp_info.dhm_ctx, &P, &G) != 0)
        {
            ipsec_assert(0);
        }

        mbedtls_mpi_free(&P);
        mbedtls_mpi_free(&G);

        size_t pub_key_len = mbedtls_dhm_get_len(&session->ephemeral_info->ecp_modp_info.dhm_ctx);
        uint8_t *pub_key_encode_buf = xy_malloc(pub_key_len);
        if (mbedtls_dhm_make_public(&session->ephemeral_info->ecp_modp_info.dhm_ctx, pub_key_len, pub_key_encode_buf, pub_key_len, mbedtls_ctr_drbg_random, ctr_drbg) != 0)
        {
            ipsec_assert(0);
        }
        xy_free(pub_key_encode_buf);
    }
    else
    {
        session->ephemeral_info->ecp_modp_flag = ECP_FLAG;
        mbedtls_ecp_group_init(&session->ephemeral_info->ecp_modp_info.ecp_info.grp);
        mbedtls_mpi_init(&session->ephemeral_info->ecp_modp_info.ecp_info.my_prv_key);
        mbedtls_ecp_point_init(&session->ephemeral_info->ecp_modp_info.ecp_info.my_pub_key);

        if (mbedtls_ecp_group_load(&session->ephemeral_info->ecp_modp_info.ecp_info.grp, grp_id) != 0)
        {
            ipsec_assert(0);
        }

        if (mbedtls_ecp_gen_keypair(&session->ephemeral_info->ecp_modp_info.ecp_info.grp, &session->ephemeral_info->ecp_modp_info.ecp_info.my_prv_key, &session->ephemeral_info->ecp_modp_info.ecp_info.my_pub_key, mbedtls_ctr_drbg_random, ctr_drbg) != 0)
        {
            ipsec_assert(0);
        }
    }

    return session;
}

/**
 * Initializes an new IKE session with the purpose of creating an SA in response to triggering_pkt_addr
 * and commanding_entry
 */
ike_statem_session_t *ike_statem_setup_initiator_session(ip_addr_t *peer_addr, spd_entry_t *commanding_entry)
{
    ike_statem_session_t *session = ike_statem_session_init();

    if (session == NULL)
        return NULL;

    // Populate the session entry
    memcpy(&session->peer, peer_addr, sizeof(ip_addr_t));

    // We're the initiator
    IKE_STATEM_MYSPI_SET_I(session->initiator_and_my_spi);

    // Populate the ephemeral information with connection setup information

    session->ephemeral_info->spd_entry = commanding_entry;
    session->my_msg_id = 0;
    session->peer_msg_id = 0;

    // IKE_STATEM_TRANSITION(session);
    return session;
}

void ike_statem_remove_session(ike_statem_session_t *session)
{
    // STOP_RETRANSTIMER(session); // It might be active, producing accidential transmissions
    ike_statem_session_t *cur, *prev = NULL;
    osMutexAcquire(sessions_mutex, osWaitForever);
    cur = sessions_list;
    while (cur)
    {
        if (cur == session)
        {
            if (prev)
                prev->next = cur->next;
            else
                sessions_list = cur->next;
            break;
        }
        prev = cur;
        cur = cur->next;
    }
    osMutexRelease(sessions_mutex);
    return;
}

/**
 * Clean an IKE session when the SA has been established
 */
void ike_statem_clean_session(ike_statem_session_t *session)
{
    if (session->ephemeral_info)
    {
        mbedtls_ctr_drbg_free(&session->ephemeral_info->ctr_drbg);
        mbedtls_entropy_free(&session->ephemeral_info->entropy);
        if (session->ephemeral_info->ecp_modp_flag == ECP_FLAG)
        {
            mbedtls_mpi_free(&session->ephemeral_info->ecp_modp_info.ecp_info.my_prv_key);
            mbedtls_ecp_group_free(&session->ephemeral_info->ecp_modp_info.ecp_info.grp);
            mbedtls_ecp_point_free(&session->ephemeral_info->ecp_modp_info.ecp_info.my_pub_key);
        }
        else if (session->ephemeral_info->ecp_modp_flag == MODP_FLAG)
        {
            mbedtls_dhm_free(&session->ephemeral_info->ecp_modp_info.dhm_ctx);
        }
        xy_free(session->ephemeral_info);
        session->ephemeral_info = NULL;
    }
    if (session->msg_buf)
    {
        xy_free(session->msg_buf);
        session->msg_buf = NULL;
    }
}

void ike_statem_delete_session(ike_statem_session_t *session)
{
    ike_statem_remove_session(session);
    ike_statem_clean_session(session);
    xy_free(session);
}

/**
 * Get a session by the initiator's SPI
 */
/*
ike_statem_session_t *ike_statem_find_session(uint32_t initiator_spi) {
  ike_statem_session_t *session;
  for (session = list_head(sessions);
        session != NULL && session->initiator_spi != initiator_spi;
        session = list_item_next(session))
    ;
  return session;
}
*/

/** @} */
#endif