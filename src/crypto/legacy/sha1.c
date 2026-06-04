/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * SHA1 Hash Algorithm
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include "sha1.h"
#include <string.h>

#define ROL32(value, bits) (((value) << (bits)) | ((value) >> (32 - (bits))))

static void sha1_transform(uint32_t state[5], const unsigned char buffer[64])
{
	uint32_t a, b, c, d, e, temp;
	uint32_t w[80];
	int i;

	for (i = 0; i < 16; i++) {
		w[i] = ((uint32_t)buffer[i * 4] << 24) |
		       ((uint32_t)buffer[i * 4 + 1] << 16) |
		       ((uint32_t)buffer[i * 4 + 2] << 8) |
		       ((uint32_t)buffer[i * 4 + 3]);
	}
	for (i = 16; i < 80; i++) {
		w[i] = ROL32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	}

	a = state[0];
	b = state[1];
	c = state[2];
	d = state[3];
	e = state[4];

	for (i = 0; i < 20; i++) {
		temp = ROL32(a, 5) + ((b & c) | (~b & d)) + e + w[i] +
		       0x5A827999;
		e = d;
		d = c;
		c = ROL32(b, 30);
		b = a;
		a = temp;
	}
	for (i = 20; i < 40; i++) {
		temp = ROL32(a, 5) + (b ^ c ^ d) + e + w[i] + 0x6ED9EBA1;
		e = d;
		d = c;
		c = ROL32(b, 30);
		b = a;
		a = temp;
	}
	for (i = 40; i < 60; i++) {
		temp = ROL32(a, 5) + ((b & c) | (b & d) | (c & d)) + e + w[i] +
		       0x8F1BBCDC;
		e = d;
		d = c;
		c = ROL32(b, 30);
		b = a;
		a = temp;
	}
	for (i = 60; i < 80; i++) {
		temp = ROL32(a, 5) + (b ^ c ^ d) + e + w[i] + 0xCA62C1D6;
		e = d;
		d = c;
		c = ROL32(b, 30);
		b = a;
		a = temp;
	}

	state[0] += a;
	state[1] += b;
	state[2] += c;
	state[3] += d;
	state[4] += e;
}

void sha1_init(sha1_context *ctx)
{
	ctx->state[0] = 0x67452301;
	ctx->state[1] = 0xEFCDAB89;
	ctx->state[2] = 0x98BADCFE;
	ctx->state[3] = 0x10325476;
	ctx->state[4] = 0xC3D2E1F0;
	ctx->count[0] = ctx->count[1] = 0;
}

void sha1_update(sha1_context *ctx, const unsigned char *input, uint32_t length)
{
	uint32_t i = 0, j;

	j = (ctx->count[0] >> 3) & 63;
	if ((ctx->count[0] += length << 3) < (length << 3))
		ctx->count[1]++;
	ctx->count[1] += (length >> 29);

	if ((j + length) > 63) {
		memcpy(&ctx->buffer[j], input, (i = 64 - j));
		sha1_transform(ctx->state, ctx->buffer);
		for (; i + 63 < length; i += 64)
			sha1_transform(ctx->state, &input[i]);
		j = 0;
	}
	memcpy(&ctx->buffer[j], &input[i], length - i);
}

void sha1_finish(sha1_context *ctx, unsigned char digest[20])
{
	uint32_t i;
	unsigned char finalcount[8];
	unsigned char c = 0x80;
	unsigned char zero = 0;

	for (i = 0; i < 8; i++) {
		finalcount[i] = (unsigned char)((ctx->count[(i >= 4 ? 0 : 1)] >>
						 ((3 - (i & 3)) * 8)) &
						255);
	}

	sha1_update(ctx, &c, 1);
	while ((ctx->count[0] & 504) != 448) {
		sha1_update(ctx, &zero, 1);
	}
	sha1_update(ctx, finalcount, 8);

	for (i = 0; i < 20; i++) {
		digest[i] = (unsigned char)((ctx->state[i >> 2] >>
					     ((3 - (i & 3)) * 8)) &
					    255);
	}
}
