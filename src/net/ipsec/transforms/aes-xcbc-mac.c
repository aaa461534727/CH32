#ifdef CONFIG_LWIP_IPSEC
/**
 * \file
 *         AES-XCBC Message Authentication Code mode of operation (RCF 3566)
 */

#include <string.h>
#include "lwip/ip.h"
#include "sa.h"
#include "ipsec_proc.h"
#include "common_ipsec.h"
#include "integ.h"
#include "mbedtls/aes.h"

#define XCBC_BLOCKLEN 16

void aes_xcbc(integ_data_t *data, int res_len)
{
    // Steps according to RCF 3566: Section 4
    int ret = 0;
    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    // Step 1
    ret = mbedtls_aes_setkey_enc(&ctx, data->keymat, XCBC_BLOCKLEN * 8);
    if (ret != 0)
    {
        ipsec_assert(0);
    }

    uint8_t key[3][XCBC_BLOCKLEN];
    uint8_t pattern = 1;
    uint16_t i;
    for (i = 0; i < 3; ++i, ++pattern)
    {
        uint8_t j;
        for (j = 0; j < XCBC_BLOCKLEN; ++j)
            key[i][j] = pattern;

        ret = mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_ENCRYPT, (uint8_t *)key[i], (uint8_t *)key[i]);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
    }

    // Step 2-3
    uint8_t res[XCBC_BLOCKLEN];
    uint8_t temp_out[XCBC_BLOCKLEN];
    memset(res, 0, XCBC_BLOCKLEN);
    mbedtls_aes_init(&ctx);
    ret = mbedtls_aes_setkey_enc(&ctx, (uint8_t *)key[0], XCBC_BLOCKLEN * 8);
    if (ret != 0)
    {
        ipsec_assert(0);
    }
    for (i = 0; i < (data->datalen - 1) / XCBC_BLOCKLEN; i++)
    {
        ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, 16, res, data->data + i * XCBC_BLOCKLEN, temp_out);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
    }

    // Step 4-5
    int remain = data->datalen % XCBC_BLOCKLEN;
    uint8_t lastblock[XCBC_BLOCKLEN];
    if (remain == 0)
    {
        memcpy(lastblock, data->data + i * XCBC_BLOCKLEN, XCBC_BLOCKLEN);
        for (i = 0; i < XCBC_BLOCKLEN; i++)
            lastblock[i] ^= key[1][i];
        ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, 16, res, lastblock, temp_out);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
    }
    else
    {
        memcpy(lastblock, data->data + i * XCBC_BLOCKLEN, remain);
        lastblock[remain] = 0x80;
        for (i = remain + 1; i < XCBC_BLOCKLEN; i++)
        {
            lastblock[i] = 0;
        }
        for (i = 0; i < XCBC_BLOCKLEN; i++)
            lastblock[i] ^= key[2][i];
        ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, 16, res, lastblock, temp_out);
        if (ret != 0)
        {
            ipsec_assert(0);
        }
    }
    memcpy(data->out, res, res_len);
    mbedtls_aes_free(&ctx);
}
/*---------------------------------------------------------------------------*/
#endif