/* SPDX-License-Identifier: GPL-2.0 */
/*
 * SM3 Hash Algorithm Implementation
 */
#include "sm3.h"
#include <stdio.h>

#define SM3_ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

#define SM3_P0(x) ((x) ^ SM3_ROL((x), 9) ^ SM3_ROL((x), 17))
#define SM3_P1(x) ((x) ^ SM3_ROL((x), 15) ^ SM3_ROL((x), 23))

#define SM3_FF0(x, y, z) ((x) ^ (y) ^ (z))
#define SM3_FF1(x, y, z) (((x) & (y)) | ((x) & (z)) | ((y) & (z)))

#define SM3_GG0(x, y, z) ((x) ^ (y) ^ (z))
#define SM3_GG1(x, y, z) (((x) & (y)) | (~(x) & (z)))

static void sm3_compress(uint32_t digest[8], const uint8_t block[64])
{
	uint32_t A, B, C, D, E, F, G, H;
	uint32_t W[68], W1[64];
	int j;

	for (j = 0; j < 16; j++) {
		W[j] = ((uint32_t)block[j * 4 + 0] << 24) |
		       ((uint32_t)block[j * 4 + 1] << 16) |
		       ((uint32_t)block[j * 4 + 2] << 8) |
		       ((uint32_t)block[j * 4 + 3]);
	}

	for (j = 16; j < 68; j++) {
		W[j] = SM3_P1(W[j - 16] ^ W[j - 9] ^ SM3_ROL(W[j - 3], 15)) ^
		       SM3_ROL(W[j - 13], 7) ^ W[j - 6];
	}

	for (j = 0; j < 64; j++)
		W1[j] = W[j] ^ W[j + 4];

	A = digest[0];
	B = digest[1];
	C = digest[2];
	D = digest[3];
	E = digest[4];
	F = digest[5];
	G = digest[6];
	H = digest[7];

	for (j = 0; j < 16; j++) {
		uint32_t SS1 = SM3_ROL((SM3_ROL(A, 12) + E +
				       SM3_ROL(0x79cc4519, j)), 7);
		uint32_t SS2 = SS1 ^ SM3_ROL(A, 12);
		uint32_t TT1 = SM3_FF0(A, B, C) + D + SS2 + W1[j];
		uint32_t TT2 = SM3_GG0(E, F, G) + H + SS1 + W[j];
		D = C;
		C = SM3_ROL(B, 9);
		B = A;
		A = TT1;
		H = G;
		G = SM3_ROL(F, 19);
		F = E;
		E = SM3_P0(TT2);
	}

	for (j = 16; j < 64; j++) {
		uint32_t SS1 = SM3_ROL((SM3_ROL(A, 12) + E +
				       SM3_ROL(0x7a879d8a, j)), 7);
		uint32_t SS2 = SS1 ^ SM3_ROL(A, 12);
		uint32_t TT1 = SM3_FF1(A, B, C) + D + SS2 + W1[j];
		uint32_t TT2 = SM3_GG1(E, F, G) + H + SS1 + W[j];
		D = C;
		C = SM3_ROL(B, 9);
		B = A;
		A = TT1;
		H = G;
		G = SM3_ROL(F, 19);
		F = E;
		E = SM3_P0(TT2);
	}

	digest[0] ^= A;
	digest[1] ^= B;
	digest[2] ^= C;
	digest[3] ^= D;
	digest[4] ^= E;
	digest[5] ^= F;
	digest[6] ^= G;
	digest[7] ^= H;
}

void sm3_init(sm3_ctx_t *ctx)
{
	ctx->digest[0] = 0x7380166f;
	ctx->digest[1] = 0x4914b2b9;
	ctx->digest[2] = 0x172442d7;
	ctx->digest[3] = 0xda8a0600;
	ctx->digest[4] = 0xa96f30bc;
	ctx->digest[5] = 0x163138aa;
	ctx->digest[6] = 0xe38dee4d;
	ctx->digest[7] = 0xb0fb0e4e;
	ctx->nblocks = 0;
	ctx->num = 0;
}

void sm3_update(sm3_ctx_t *ctx, const uint8_t *data, size_t data_len)
{
	if (ctx->num) {
		size_t left = 64 - ctx->num;

		if (data_len < left) {
			memcpy(ctx->block + ctx->num, data, data_len);
			ctx->num += data_len;
			return;
		} else {
			memcpy(ctx->block + ctx->num, data, left);
			sm3_compress(ctx->digest, ctx->block);
			ctx->nblocks++;
			data += left;
			data_len -= left;
			ctx->num = 0;
		}
	}

	while (data_len >= 64) {
		sm3_compress(ctx->digest, data);
		ctx->nblocks++;
		data += 64;
		data_len -= 64;
	}

	if (data_len) {
		memcpy(ctx->block, data, data_len);
		ctx->num = data_len;
	}
}

void sm3_final(sm3_ctx_t *ctx, uint8_t *digest)
{
	uint64_t total_bits = ((uint64_t)ctx->nblocks * 512) + (ctx->num * 8);

	ctx->block[ctx->num] = 0x80;

	if (ctx->num >= 56) {
		memset(ctx->block + ctx->num + 1, 0, 63 - ctx->num);
		sm3_compress(ctx->digest, ctx->block);
		memset(ctx->block, 0, 64);
	} else {
		memset(ctx->block + ctx->num + 1, 0, 56 - ctx->num - 1);
	}

	uint32_t len_high = (uint32_t)(total_bits >> 32);
	uint32_t len_low = (uint32_t)(total_bits & 0xFFFFFFFF);

	ctx->block[56] = (len_high >> 24) & 0xFF;
	ctx->block[57] = (len_high >> 16) & 0xFF;
	ctx->block[58] = (len_high >> 8) & 0xFF;
	ctx->block[59] = len_high & 0xFF;
	ctx->block[60] = (len_low >> 24) & 0xFF;
	ctx->block[61] = (len_low >> 16) & 0xFF;
	ctx->block[62] = (len_low >> 8) & 0xFF;
	ctx->block[63] = len_low & 0xFF;

	sm3_compress(ctx->digest, ctx->block);

	for (int i = 0; i < 8; i++) {
		uint32_t w = ctx->digest[i];
		digest[i * 4 + 0] = (w >> 24) & 0xFF;
		digest[i * 4 + 1] = (w >> 16) & 0xFF;
		digest[i * 4 + 2] = (w >> 8) & 0xFF;
		digest[i * 4 + 3] = w & 0xFF;
	}
}

void sm3_hash(const uint8_t *data, size_t len, uint8_t *digest)
{
	sm3_ctx_t ctx;

	sm3_init(&ctx);
	sm3_update(&ctx, data, len);
	sm3_final(&ctx, digest);
}

void sm3_hash_string(const char *str, char *hex_output)
{
	uint8_t digest[32];

	sm3_hash((const uint8_t *)str, strlen(str), digest);

	for (int i = 0; i < 32; i++)
		sprintf(hex_output + i * 2, "%02x", digest[i]);
	hex_output[64] = '\0';
}
