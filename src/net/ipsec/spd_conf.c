#ifdef CONFIG_LWIP_IPSEC
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 			SPD configuration
 *	\details
 * 			This file contains functions for SPD configuration.
 *
 * 			All values and definitions described herein pertains to RFC 4301 (Security Architecture for IP) and
 * 			RFC 5996 (Internet Key Exchange Protocol Version 2). Sections of special interests are:
 *
 * 			RFC 4301: 4.4.1 (Security Policy Database)
 * 			RFC 5996: 3.3 (Security Association Payload)
 *
 * 			Please see spd.h for a quick overview of the data format.
 * \author
 *				Vilhelm Jutvik <ville@imorgon.se>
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

#include "sa.h"
#include "spd.h"
#include "lwip/ip.h"
#include "spd_conf.h"
#include "lwip/sockets.h"

/**
 * IKEv2 proposals as described in RFC 5996 with the following exceptions:
 *
 * > Every proposal must offer integrity protection. This is provided through a combined mode
 *   transform _or_ via the integrity dito.
 */
const spd_proposal_tuple_t spdconf_ike_proposal[] =
    {
        // IKE proposal
        {SA_CTRL_NEW_PROPOSAL, SA_PROTO_IKE},
        {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CTR},
        {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
        {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},
        {SA_CTRL_TRANSFORM_TYPE_DH, SA_IKE_MODP_GROUP},
        {SA_CTRL_TRANSFORM_TYPE_PRF, SA_PRF_AES128_CBC},
        // Terminate the offer
        {SA_CTRL_END_OF_OFFER, 0}};

const spd_proposal_tuple_t spdconf_ike_open_proposal[6] =
    {
        // IKE proposal
        {SA_CTRL_NEW_PROPOSAL, SA_PROTO_IKE},
        {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_NULL},
        {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},
        {SA_CTRL_TRANSFORM_TYPE_DH, SA_IKE_MODP_GROUP},
        {SA_CTRL_TRANSFORM_TYPE_PRF, SA_PRF_HMAC_SHA1},
        // Terminate the offer
        {SA_CTRL_END_OF_OFFER, 0}};

// const spd_proposal_tuple_t my_ah_esp_proposal[10] =
//     {
//         // ESP proposal
//         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
//         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_NULL},
//         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CTR},
//         {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
//         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CBC},
//         {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
//         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},

//         // AH proposal
//         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_AH},
//         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},

//         // Terminate the offer
//         {SA_CTRL_END_OF_OFFER, 0}};

const spd_proposal_tuple_t my_ah_esp_proposal[] =
    {
        // ESP proposal
        {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
        {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_NULL},
        {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CTR},
        {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
        {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CBC},
        {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
        {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},

        // Terminate the offer
        {SA_CTRL_END_OF_OFFER, 0}};

const spd_proposal_tuple_t my_ah_esp_proposal_table[][MAX_PROPOSAL_NUM] =
    {
        {// ESP proposal
         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CTR},
         {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_AES_XCBC_MAC_96},
         // Terminate the offer
         {SA_CTRL_END_OF_OFFER, 0}},

        {// ESP proposal
         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_NULL},
         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},
         // Terminate the offer
         {SA_CTRL_END_OF_OFFER, 0}},

        {// ESP proposal
         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CBC},
         {SA_CTRL_ATTRIBUTE_KEY_LEN, 16}, /* Key len in _bytes_ (128 bits) */
         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_MD5_96},
         // Terminate the offer
         {SA_CTRL_END_OF_OFFER, 0}},

        {// ESP proposal
         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CBC},
         {SA_CTRL_ATTRIBUTE_KEY_LEN, 24}, /* Key len in _bytes_ (192 bits) */
         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},
         // Terminate the offer
         {SA_CTRL_END_OF_OFFER, 0}},

        {// ESP proposal
         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_AES_CBC},
         {SA_CTRL_ATTRIBUTE_KEY_LEN, 32}, /* Key len in _bytes_ (256 bits) */
         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_MD5_96},
         // Terminate the offer
         {SA_CTRL_END_OF_OFFER, 0}},

        {// ESP proposal
         {SA_CTRL_NEW_PROPOSAL, SA_PROTO_ESP},
         {SA_CTRL_TRANSFORM_TYPE_ENCR, SA_ENCR_3DES},
         {SA_CTRL_TRANSFORM_TYPE_INTEG, SA_INTEG_HMAC_SHA1_96},
         // Terminate the offer
         {SA_CTRL_END_OF_OFFER, 0}}

};

int construct_proposal(spd_proposal_tuple_t proposal[MAX_PROPOSAL_NUM], sa_encr_transform_type_t sa_encr, uint32_t sa_encr_keylen, sa_integ_transform_type_t sa_integ, uint32_t sa_integ_keylen)
{
    int i;
    proposal[0].type = SA_CTRL_NEW_PROPOSAL;
    proposal[0].value = SA_PROTO_ESP;
    proposal[1].type = SA_CTRL_TRANSFORM_TYPE_ENCR;
    proposal[1].value = sa_encr;
    i = 2;
    if (sa_encr == SA_ENCR_AES_CTR || sa_encr == SA_ENCR_AES_CBC)
    {
        proposal[i].type = SA_CTRL_ATTRIBUTE_KEY_LEN;
        proposal[i].value = sa_encr_keylen;
        i++;
    }
    proposal[i].type = SA_CTRL_TRANSFORM_TYPE_INTEG;
    proposal[i].value = sa_integ;
    i++;
    proposal[i].type = SA_CTRL_END_OF_OFFER;
    proposal[i].value = 0;
    return 0;
}

/** @} */
#endif