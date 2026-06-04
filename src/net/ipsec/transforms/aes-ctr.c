#ifdef CONFIG_LWIP_IPSEC
/**
 * \file
 *         AES-CTR block cipher mode of operation (RFC 3686)
 * \brief
 *				 Only 128 bit key sizes supported at this time
 * \author
 *         Simon Duquennoy <simonduq@sics.se>
 *				 Vilhelm Jutvik <ville@imorgon.se>, adapted for IKEv2
 *
 *
 */

#include <stdlib.h>
#include <string.h>
#include "sa.h"
#include "lwip/ip.h"
#include "encr.h"
#include "ipsec_proc.h"
#include "mbedtls/aes.h"

#define AESCTR_NONCESIZE 4
#define AESCTR_BLOCKSIZE 16
#define AESCTR_IVSIZE 8 // Same as in sa_encr_ivlen[encr_data->type]

/*---------------------------------------------------------------------------*/
void aes_ctr(encr_data_t *encr_data)
{
    size_t offset = 0;
    int ret;
    uint8_t *data = encr_data->encr_data + AESCTR_IVSIZE;
    uint16_t datalen = encr_data->encr_datalen - AESCTR_IVSIZE;
    uint8_t nonce_counter[16];
    uint8_t stream_block[16];
    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);

    // Pad the data for 32 bit-word alignment, add trailing headers and adjust encr_datalen accordingly
    memcpy(nonce_counter, &encr_data->keymat[encr_data->keylen], AESCTR_NONCESIZE);
    memcpy((uint8_t *)nonce_counter + AESCTR_NONCESIZE, encr_data->encr_data, AESCTR_IVSIZE);
    *(uint32_t *)((uint8_t *)nonce_counter + AESCTR_NONCESIZE + AESCTR_IVSIZE) = htonl(1);

    // Encrypt everything from encr_data continuing for encr_datalen bytes
    ret = mbedtls_aes_setkey_enc(&ctx, encr_data->keymat, encr_data->keylen * 8);
    if (ret != 0)
    {
        ipsec_assert(0);
    }

    ret = mbedtls_aes_crypt_ctr(&ctx, datalen, &offset, nonce_counter, stream_block, data, data);
    if (ret != 0)
    {
        ipsec_assert(0);
    }
    mbedtls_aes_free(&ctx);
}
#endif