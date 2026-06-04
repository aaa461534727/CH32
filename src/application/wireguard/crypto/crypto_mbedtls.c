#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include "crypto.h"
#include <mbedtls/chachapoly.h>
#include <mbedtls/ecp.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ecdh.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <string.h>

/* X25519 Implementation using MbedTLS */
int wireguard_x25519_mbedtls(uint8_t *public_key, const uint8_t *private_key,
			     const uint8_t *base_point)
{
	mbedtls_ecp_group grp;
	mbedtls_mpi d, Q_x, Q_z, z_inv;
	mbedtls_ecp_point Q;
	int ret = -1;

	mbedtls_ecp_group_init(&grp);
	mbedtls_mpi_init(&d);
	mbedtls_mpi_init(&Q_x);
	mbedtls_mpi_init(&Q_z);
	mbedtls_mpi_init(&z_inv);
	mbedtls_ecp_point_init(&Q);

	// Initialize Curve25519 (MBEDTLS_ECP_DP_CURVE25519)
	if (mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_CURVE25519) != 0) {
		goto cleanup;
	}

	// X25519 private keys are 32 bytes little-endian. MbedTLS expects big-endian.
	uint8_t rev_private[32];
	uint8_t rev_base[32];

	for (int i = 0; i < 32; i++) {
		rev_private[i] = private_key[31 - i];
		if (base_point)
			rev_base[i] = base_point[31 - i];
	}

	mbedtls_mpi_read_binary(&d, rev_private, 32);

	// Import base point (u-coordinate)
	if (base_point) {
		// Load u-coordinate into Q.X. Set Q.Z to 1.
		mbedtls_mpi_read_binary(&Q.X, rev_base, 32);
		mbedtls_mpi_lset(&Q.Z, 1);
	} else {
		// Use Generator point
		mbedtls_ecp_copy(&Q, &grp.G);
	}

	// Perform Multiplication: R = d * Q
	mbedtls_ecp_point R;
	mbedtls_ecp_point_init(&R);

	if (mbedtls_ecp_mul(&grp, &R, &d, &Q, NULL, NULL) != 0) {
		memset(public_key, 0, 32);
		mbedtls_ecp_point_free(&R);
		goto cleanup;
	}

	// Export result (R.X) to big-endian buffer
	uint8_t rev_out[32];
	mbedtls_mpi_write_binary(&R.X, rev_out, 32);

	// Convert back to little-endian
	for (int i = 0; i < 32; i++) {
		public_key[i] = rev_out[31 - i];
	}

	ret = 0; // Success
	mbedtls_ecp_point_free(&R);

cleanup:
	mbedtls_ecp_point_free(&Q);
	mbedtls_mpi_free(&z_inv);
	mbedtls_mpi_free(&Q_z);
	mbedtls_mpi_free(&Q_x);
	mbedtls_mpi_free(&d);
	mbedtls_ecp_group_free(&grp);
	return ret;
}

/* ChaCha20-Poly1305 AEAD Implementation using MbedTLS */
/* 
 * WireGuard uses RFC 7539 ChaCha20Poly1305.
 * MbedTLS supports this via mbedtls_chachapoly_auth_decrypt/encrypt.
 */

void wireguard_aead_encrypt_mbedtls(uint8_t *dst, const uint8_t *src,
				    size_t srclen, const uint8_t *ad,
				    size_t adlen, uint64_t counter,
				    const uint8_t *key)
{
	mbedtls_chachapoly_context ctx;
	uint8_t nonce[12];

	// Construct 12-byte nonce: 4 bytes zero + 8 bytes counter (LE)
	memset(nonce, 0, 4);
	U64TO8_LITTLE(nonce + 4, counter);

	mbedtls_chachapoly_init(&ctx);

	if (mbedtls_chachapoly_setkey(&ctx, key) != 0) {
		goto cleanup;
	}

	if (mbedtls_chachapoly_starts(&ctx, nonce,
				      MBEDTLS_CHACHAPOLY_ENCRYPT) != 0) {
		goto cleanup;
	}

	if (adlen > 0) {
		if (mbedtls_chachapoly_update_aad(&ctx, ad, adlen) != 0) {
			goto cleanup;
		}
	}

	if (srclen > 0) {
		if (mbedtls_chachapoly_update(&ctx, srclen, src, dst) != 0) {
			goto cleanup;
		}
	}

	// Tag appended to dst
	mbedtls_chachapoly_finish(&ctx, dst + srclen);

cleanup:
	mbedtls_chachapoly_free(&ctx);
}

bool wireguard_aead_decrypt_mbedtls(uint8_t *dst, const uint8_t *src,
				    size_t srclen, const uint8_t *ad,
				    size_t adlen, uint64_t counter,
				    const uint8_t *key)
{
	mbedtls_chachapoly_context ctx;
	uint8_t nonce[12];
	int ret;

	// Construct 12-byte nonce
	memset(nonce, 0, 4);
	U64TO8_LITTLE(nonce + 4, counter);

	mbedtls_chachapoly_init(&ctx);

	if (mbedtls_chachapoly_setkey(&ctx, key) != 0) {
		mbedtls_chachapoly_free(&ctx);
		return false;
	}

	// Calculate ciphertext length (excluding tag)
	if (srclen < 16) {
		mbedtls_chachapoly_free(&ctx);
		return false;
	}
	size_t ciphertext_len = srclen - 16;
	const uint8_t *tag = src + ciphertext_len;

	ret = mbedtls_chachapoly_auth_decrypt(&ctx, ciphertext_len, nonce, ad,
					      adlen, tag, src, dst);

	mbedtls_chachapoly_free(&ctx);
	return (ret == 0);
}
