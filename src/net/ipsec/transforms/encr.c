#ifdef CONFIG_LWIP_IPSEC
/**
 * \addtogroup ipsec
 * @{
 */

/**
 * \file
 * 		Interface that pads, unpads, encrypts and decrypts ESP headers using any given encryption method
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

#include "encr.h"
#include "common_ipsec.h"
#include <string.h>
#include "mbedtls/aes.h"

extern void aes_ctr(encr_data_t *encr_data);

/**
 * Pads the end of an ESP or SK payload with the monotonically increasing byte pattern
 * 1, 2, 3, 4... as described in RFC 4303 p. 15. The pad length field will be populated accordingly,
 * and, if non-zero, the ip_next_hdr field will be written.
 *
 * data.encr_datalen and data.tail will be updated accordingly.
 */
static void espsk_pad(encr_data_t *data, uint8_t blocklen)
{
    // PRINTF("Pad: adjusting encr_datalen %u B (+ 1 + ip_next_hdr) to %u B boundary\n", data->encr_datalen, blocklen);
    // PRINTF("data->encr_data %4x\n", data->encr_data);
    uint8_t *tail = data->encr_data + data->encr_datalen;
    // PRINTF("tail at %4x\n", tail);

    uint8_t hdrlen = 1 + (data->ip_next_hdr > 0);
    uint8_t pad = blocklen - (data->encr_datalen + hdrlen) % blocklen;

    // Write the 1, 2, 3... pattern
    uint8_t n;
    for (n = 0; n <= pad; ++n)
        tail[n] = n + 1;

    tail += pad + hdrlen;
    data->encr_datalen += pad + hdrlen;
    data->padlen = pad;
    // PRINTF("tail at %4x\n", tail);
    if (data->ip_next_hdr)
    {
        // negative indices... undefined behaviour across compilers, but this works in mspgcc
        tail[-1] = *data->ip_next_hdr;
        tail[-2] = pad;
    }
    else
        tail[-1] = pad;
    // printf("Pad: Encr_datalen %u\n", data->encr_datalen);
}

/**
 * Reads the trailing headers and adjust data.encr_datalen, data.tail and data.ip_next_hdr
 */
static void espsk_unpad(encr_data_t *data)
{
    if (data->ip_next_hdr)
    {
        // Next header comes last
        data->ip_next_hdr = data->encr_data + data->encr_datalen - 1;
        data->padlen = *(data->encr_data + data->encr_datalen - 2);
    }
    else
    {
        // No next header
        data->padlen = *(data->encr_data + data->encr_datalen - 1);
    }
    // printf("Pad: ip_next_hdr %hu padlen %hu\n", *(data->ip_next_hdr), data->padlen);

    // According to the RFC of ESP we SHOULD check that the padding pattern is correct (p. 15),
    // (presumably to assert correct cryptographic handling) but I don't see that we can afford it.
    // The pattern is specific to each transform, requiring something more than just a plain for-loop.
}

/**
 * The Encryption payload of IKEv2 (abbreviated SK) is closely modelled upon the ESP header of IPsec. This is true in
 * regard to transforms as well as the wire format. The unpack (used in conjunction with incoming traffic) and the
 * pack (for outgoing) functions in this file can handle both formats.
 *
 * The functions accepts an argument of type *encr_data_t. Please see espsk.h for an explanation of
 * the significance of this struct's members.
 *
 */

/**
  * Takes the data at data->data + block-size and encrypts it in situ, adding padding at the end.
  * This is what the memory will look like after the function has returned:
  *
    +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    ~                    Encrypted IKE Payloads                     ~
    +               +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    |               |             Padding (0-255 octets)            |
    +-+-+-+-+-+-+-+-+                               +-+-+-+-+-+-+-+-+
    |                                               |  Pad Length   |
    +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
  *
  * \return The number of bytes encrypted (the length of the fields Encrypted IKE Payloads (including the IV), Padding and Pad Length).
  */
void espsk_pack(encr_data_t *data)
{
    int ret = 0;

    switch (data->type)
    {
    case SA_ENCR_3DES:
    {
        ipsec_assert(0);
    }
    break;

    case SA_ENCR_AES_CBC:
    {
        // Confidentiality only

        espsk_pad(data, 16);               // CBC has a block size of 16 bytes
        ipsec_random(data->encr_data, 16); // CBC prefers a random IV FIX: Assert that MR doesn't write the IV
        uint8_t iv[16];
        memcpy(iv, data->encr_data, 16);

        mbedtls_aes_context ctx;
        mbedtls_aes_init(&ctx);

        ret = mbedtls_aes_setkey_enc(&ctx, data->keymat, data->keylen * 8);
        if (ret != 0)
        {
            ipsec_assert(0);
        }

        ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, data->encr_datalen - 16, iv, &data->encr_data[16], &data->encr_data[16]);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
        mbedtls_aes_free(&ctx);
    }
    break;

    case SA_ENCR_AES_CTR: // SHOULD
        // Confidentiality only

        // Pad the data for 32 bit-word alignment, add trailing headers and adjust encr_datalen accordingly
        espsk_pad(data, 4);
        *((uint32_t *)data->encr_data) = data->ops; // AES CTR's IV must be unique, but not necessarily random.

        // Encrypt everything from encr_data continuing for encr_datalen bytes
        aes_ctr(data);
        break;

    case SA_ENCR_NULL:
        espsk_pad(data, 4);
        break;

    default:
        PRINTF(IPSEC "Error: Unknown encryption type\n");
    }
}

/**
  * Decrypts the data in an SK payload in situ. data.start should point to the IV payload. data.datalen should be the length
  * of the the IV field, the encrypted IKE payload, the padding and the pad length field.
  *
  BEFORE:
    +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    ~                    Encrypted IKE Payloads                     ~
    +               +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    |               |             Padding (0-255 octets)            |
    +-+-+-+-+-+-+-+-+                               +-+-+-+-+-+-+-+-+
    |                                               |  Pad Length   |
    +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+

  AFTER:
    +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    ~                    Decrypted IKE Payloads                     ~
    +               +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    |               |             Padding (0-255 octets)            |
    +-+-+-+-+-+-+-+-+                               +-+-+-+-+-+-+-+-+
    |                                               |  Pad Length   |
    +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+

  *
  */
void espsk_unpack(encr_data_t *data)
{
    int ret = 0;
    switch (data->type)
    {
    case SA_ENCR_3DES:
    {
        ipsec_assert(0);
        break;
    }
    case SA_ENCR_AES_CBC: // SHOULD+
    {
        mbedtls_aes_context ctx;
        mbedtls_aes_init(&ctx);

        ret = mbedtls_aes_setkey_dec(&ctx, data->keymat, data->keylen * 8);
        if (ret != 0)
        {
            ipsec_assert(0);
        }

        ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_DECRYPT, data->encr_datalen - 16, data->encr_data, &data->encr_data[16], &data->encr_data[16]);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
        mbedtls_aes_free(&ctx);

        break;
    }

    case SA_ENCR_AES_CTR: // SHOULD
        // Confidentiality only
        aes_ctr(data);
        break;

    case SA_ENCR_NULL:
        break;

    default:
        PRINTF(IPSEC "Error: Unknown encryption type\n");
    }
    espsk_unpad(data);
}

/** @} */
#endif