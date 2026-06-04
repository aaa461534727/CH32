/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __SM2_H
#define __SM2_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SM2_NUM_BITS 256
#define SM2_NUM_BYTES 32
#define SM2_NUM_WORDS (SM2_NUM_BITS / 32)

/* Key pair structure */
typedef struct {
	uint32_t d[SM2_NUM_WORDS];	/* Private Key */
	uint32_t Px[SM2_NUM_WORDS];	/* Public Key X */
	uint32_t Py[SM2_NUM_WORDS];	/* Public Key Y */
} sm2_key_pair;

/* Point structure */
typedef struct {
	uint32_t x[SM2_NUM_WORDS];
	uint32_t y[SM2_NUM_WORDS];
} sm2_point;

/* Initialization */
void sm2_init(void);

/* Key Generation */
int sm2_gen_keypair(uint8_t *private_key, uint8_t *public_key_x,
		    uint8_t *public_key_y);

/* Sign */
int sm2_sign(const uint8_t *private_key, const uint8_t *id, size_t id_len,
	     const uint8_t *msg, size_t msg_len, uint8_t *sig_r,
	     uint8_t *sig_s);

/* Verify */
int sm2_verify(const uint8_t *public_key_x, const uint8_t *public_key_y,
	       const uint8_t *id, size_t id_len, const uint8_t *msg,
	       size_t msg_len, const uint8_t *sig_r, const uint8_t *sig_s);

/* Encrypt (C1C3C2 format) */
int sm2_encrypt(const uint8_t *public_key_x, const uint8_t *public_key_y,
		const uint8_t *data, size_t data_len, uint8_t *ciphertext);

/* Decrypt */
int sm2_decrypt(const uint8_t *private_key, const uint8_t *ciphertext,
		size_t ciphertext_len, uint8_t *plaintext);

#ifdef __cplusplus
}
#endif

#endif /* __SM2_H */
