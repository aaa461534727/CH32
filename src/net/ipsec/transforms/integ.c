#ifdef CONFIG_LWIP_IPSEC
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 		Wrapper for calls to integrity transforms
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

#include "integ.h"
#include "ipsec_proc.h"
#include "sa.h"
#include <string.h>
#include "mbedtls/md.h"

extern void aes_xcbc(integ_data_t *data, int res_len);

void integ(integ_data_t *data)
{
    int ret = 0;
    switch (data->type)
    {
    case SA_INTEG_HMAC_MD5_96:
    {
        char temp_out[16];

        const mbedtls_md_info_t *md_info;

        if ((md_info = mbedtls_md_info_from_type(MBEDTLS_MD_MD5)) == NULL)
            ipsec_assert(0);

        ret = mbedtls_md_hmac(md_info, data->keymat, SA_INTEG_KEYMATLEN_BY_TYPE(SA_INTEG_HMAC_MD5_96), data->data, data->datalen, temp_out);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
        memcpy(data->out, temp_out, 12);
    }

    break;
    case SA_INTEG_HMAC_SHA1_96: // MUST         MUST          IMPLEMENTED
    {
        char temp_out[20];

        const mbedtls_md_info_t *md_info;

        if ((md_info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1)) == NULL)
            ipsec_assert(0);

        ret = mbedtls_md_hmac(md_info, data->keymat, SA_INTEG_KEYMATLEN_BY_TYPE(SA_INTEG_HMAC_SHA1_96), data->data, data->datalen, temp_out);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
        memcpy(data->out, temp_out, 12);
    }

    break;

    case SA_INTEG_AES_XCBC_MAC_96: // SHOULD+      SHOULD+       IMPLEMENTED
        aes_xcbc(data, IPSEC_ICVLEN);
        break;

    default:
        PRINTF(IPSEC "Error: Integrity transform not supported\n");
    }
}

/** @} */
#endif