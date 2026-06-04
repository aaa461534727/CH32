/* SPDX-License-Identifier: GPL-2.0 */
/*
 * SM2 Elliptic Curve Cryptography Implementation
 */
#include "sm2.h"
#include "sm3.h"
#include "ch32v30x.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WCNT 8

/* SM2 curve constants */
static const uint32_t SM2_P[8] = {
	0xFFFFFFFF, 0xFFFFFFFF, 0x00000000, 0xFFFFFFFF,
	0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE
};

static const uint32_t SM2_N[8] = {
	0x39D54123, 0x53BBF409, 0x21C6052B, 0x7203DF6B,
	0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE
};

static const uint32_t SM2_A[8] = {
	0xFFFFFFFC, 0xFFFFFFFF, 0x00000000, 0xFFFFFFFF,
	0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE
};

static const uint32_t SM2_B[8] = {
	0x4D940E93, 0xDDBCBD41, 0x15AB8F92, 0xF39789F5,
	0xCF6509A7, 0x4D5A9E4B, 0x9D9F5E34, 0x28E9FA9E
};

static const uint32_t SM2_Gx[8] = {
	0x334C74C7, 0x715A4589, 0xF2660BE1, 0x8FE30BBF,
	0x6A39C994, 0x5F990446, 0x1F198119, 0x32C4AE2C
};

static const uint32_t SM2_Gy[8] = {
	0x2139F0A0, 0x02DF32E5, 0xC62A4740, 0xD0A9877C,
	0x6B692153, 0x59BDCEE3, 0xF4F6779C, 0xBC3736A2
};

/* Big number functions */
static int bn_cmp(const uint32_t *a, const uint32_t *b)
{
	for (int i = WCNT - 1; i >= 0; i--) {
		if (a[i] > b[i])
			return 1;
		if (a[i] < b[i])
			return -1;
	}
	return 0;
}

static void bn_set_zero(uint32_t *r)
{
	memset(r, 0, sizeof(uint32_t) * WCNT);
}

static void bn_set(uint32_t *r, const uint32_t *a)
{
	memcpy(r, a, sizeof(uint32_t) * WCNT);
}

static int bn_is_zero(const uint32_t *a)
{
	for (int i = 0; i < WCNT; i++) {
		if (a[i] != 0)
			return 0;
	}
	return 1;
}

static uint32_t bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
	uint64_t t = 0;
	for (int i = 0; i < WCNT; i++) {
		t += (uint64_t)a[i] + b[i];
		r[i] = (uint32_t)t;
		t >>= 32;
	}
	return (uint32_t)t;
}

static uint32_t bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
	uint64_t t = 0;
	for (int i = 0; i < WCNT; i++) {
		t = (uint64_t)a[i] - b[i] - t;
		r[i] = (uint32_t)t;
		t = (t >> 32) & 1;
	}
	return (uint32_t)t;
}

static void bn_mod_add(uint32_t *r, const uint32_t *a, const uint32_t *b,
		       const uint32_t *m)
{
	if (bn_add(r, a, b)) {
		bn_sub(r, r, m);
	} else {
		if (bn_cmp(r, m) >= 0)
			bn_sub(r, r, m);
	}
}

static void bn_mod_sub(uint32_t *r, const uint32_t *a, const uint32_t *b,
		       const uint32_t *m)
{
	if (bn_sub(r, a, b))
		bn_add(r, r, m);
}

static void bn_mul_long(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
	uint32_t t[16];
	bn_set_zero(t);
	memset(t + 8, 0, 32);

	for (int i = 0; i < 8; i++) {
		uint64_t c = 0;
		for (int j = 0; j < 8; j++) {
			uint64_t p = (uint64_t)a[i] * b[j] + t[i + j] + c;
			t[i + j] = (uint32_t)p;
			c = p >> 32;
		}
		t[i + 8] = c;
	}
	memcpy(r, t, sizeof(uint32_t) * 16);
}

static int bn_bitlen(const uint32_t *a)
{
	for (int i = WCNT - 1; i >= 0; i--) {
		if (a[i] != 0) {
			for (int j = 31; j >= 0; j--) {
				if ((a[i] >> j) & 1)
					return i * 32 + j + 1;
			}
		}
	}
	return 0;
}

static void bn_mod_general(uint32_t *r, const uint32_t *a, int a_words,
			   const uint32_t *m)
{
	if (a_words == 8 && bn_cmp(a, m) < 0) {
		bn_set(r, a);
		return;
	}

	uint32_t d[16];
	memset(d, 0, sizeof(d));
	memcpy(d, a, sizeof(uint32_t) * a_words);

	int m_bits = bn_bitlen(m);
	int d_bits = 0;

	for (int i = 15; i >= 0; i--) {
		if (d[i]) {
			for (int j = 31; j >= 0; j--) {
				if ((d[i] >> j) & 1) {
					d_bits = i * 32 + j + 1;
					goto found;
				}
			}
		}
	}
found:
	if (d_bits < m_bits) {
		memcpy(r, d, sizeof(uint32_t) * 8);
		return;
	}

	uint32_t m_shifted[16];

	while (d_bits >= m_bits) {
		int shift = d_bits - m_bits;

		memset(m_shifted, 0, sizeof(m_shifted));
		int w = shift / 32;
		int b = shift % 32;

		for (int i = 0; i < 8; i++) {
			m_shifted[i + w] |= m[i] << b;
			if (b && (i + w + 1 < 16))
				m_shifted[i + w + 1] |= m[i] >> (32 - b);
		}

		int ge = 1;
		for (int i = 15; i >= 0; i--) {
			if (d[i] > m_shifted[i])
				break;
			if (d[i] < m_shifted[i]) {
				ge = 0;
				break;
			}
		}

		if (ge) {
			uint64_t t = 0;
			for (int i = 0; i < 16; i++) {
				t = (uint64_t)d[i] - m_shifted[i] - t;
				d[i] = (uint32_t)t;
				t = (t >> 32) & 1;
			}
		} else {
			if (shift == 0)
				break;
		}
		d_bits--;
	}

	memcpy(r, d, sizeof(uint32_t) * 8);
}

static void bn_mod_p(uint32_t *r, const uint32_t *d)
{
	bn_mod_general(r, d, 16, SM2_P);
}

static void bn_mod_n(uint32_t *r, const uint32_t *d)
{
	bn_mod_general(r, d, 16, SM2_N);
}

static void bn_mul_mod(uint32_t *r, const uint32_t *a, const uint32_t *b,
		       const uint32_t *m)
{
	uint32_t d[16];
	bn_mul_long(d, a, b);
	if (m == SM2_P)
		bn_mod_p(r, d);
	else if (m == SM2_N)
		bn_mod_n(r, d);
	else
		bn_mod_general(r, d, 16, m);
}

static void bn_inv_mod(uint32_t *r, const uint32_t *a, const uint32_t *m)
{
	uint32_t exp[8];
	uint32_t base[8];
	uint32_t res[8];

	bn_set(base, a);
	uint32_t two[8] = {2};
	bn_sub(exp, m, two);

	memset(res, 0, sizeof(res));
	res[0] = 1;

	int bits = bn_bitlen(exp);
	for (int i = 0; i < bits; i++) {
		int w = i / 32;
		int b = i % 32;
		if ((exp[w] >> b) & 1)
			bn_mul_mod(res, res, base, m);
		bn_mul_mod(base, base, base, m);
	}
	bn_set(r, res);
}

static void sm2_to_bytes(uint8_t *dst, const uint32_t *src)
{
	for (int i = 0; i < 8; i++) {
		uint32_t w = src[7 - i];
		dst[i * 4 + 0] = (w >> 24) & 0xFF;
		dst[i * 4 + 1] = (w >> 16) & 0xFF;
		dst[i * 4 + 2] = (w >> 8) & 0xFF;
		dst[i * 4 + 3] = (w >> 0) & 0xFF;
	}
}

static void sm2_from_bytes(uint32_t *dst, const uint8_t *src)
{
	for (int i = 0; i < 8; i++) {
		uint32_t w = ((uint32_t)src[i * 4 + 0] << 24) |
			     ((uint32_t)src[i * 4 + 1] << 16) |
			     ((uint32_t)src[i * 4 + 2] << 8) |
			     ((uint32_t)src[i * 4 + 3]);
		dst[7 - i] = w;
	}
}

/* Hardware RNG */
static uint32_t get_rand(void)
{
	while ((RNG->SR & (1 << 0)) == 0)
		;
	if (RNG->SR & 0x06) {
		RNG->CR &= ~(1 << 2);
		RNG->CR |= (1 << 2);
		while ((RNG->SR & (1 << 0)) == 0)
			;
	}
	return RNG->DR;
}

static void bn_rand_mod_n(uint32_t *r)
{
	do {
		for (int i = 0; i < 8; i++)
			r[i] = get_rand();
		uint32_t d[16];
		memcpy(d, r, 32);
		memset(d + 8, 0, 32);
		bn_mod_n(r, d);
	} while (bn_is_zero(r));
}

void sm2_init(void)
{
	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_RNG, ENABLE);
	RNG->CR |= (1 << 2);
}

/* Elliptic curve operations */
typedef struct {
	uint32_t x[8];
	uint32_t y[8];
	uint32_t z[8];
} sm2_jac_point;

static void ecc_dbl(sm2_jac_point *r, const sm2_jac_point *p)
{
	if (bn_is_zero(p->z)) {
		bn_set_zero(r->z);
		return;
	}

	uint32_t t1[8], t2[8], t3[8], t4[8];

	bn_mul_mod(t1, p->z, p->z, SM2_P);
	bn_mod_sub(t2, p->x, t1, SM2_P);
	bn_mod_add(t1, p->x, t1, SM2_P);
	bn_mul_mod(t2, t2, t1, SM2_P);
	bn_mod_add(t1, t2, t2, SM2_P);
	bn_mod_add(t2, t2, t1, SM2_P);

	bn_mul_mod(t3, p->y, p->y, SM2_P);
	bn_mul_mod(t4, p->x, t3, SM2_P);
	bn_mod_add(t4, t4, t4, SM2_P);
	bn_mod_add(t4, t4, t4, SM2_P);
	bn_mul_mod(r->z, p->y, p->z, SM2_P);
	bn_mod_add(r->z, r->z, r->z, SM2_P);

	bn_mul_mod(t3, t3, t3, SM2_P);
	bn_mod_add(t3, t3, t3, SM2_P);
	bn_mod_add(t3, t3, t3, SM2_P);
	bn_mod_add(t3, t3, t3, SM2_P);

	bn_mul_mod(r->x, t2, t2, SM2_P);
	bn_mod_sub(r->x, r->x, t4, SM2_P);
	bn_mod_sub(r->x, r->x, t4, SM2_P);

	bn_mod_sub(t1, t4, r->x, SM2_P);
	bn_mul_mod(r->y, t2, t1, SM2_P);
	bn_mod_sub(r->y, r->y, t3, SM2_P);
}

static void ecc_add(sm2_jac_point *r, const sm2_jac_point *p,
		    const sm2_jac_point *q)
{
	if (bn_is_zero(p->z)) {
		*r = *q;
		return;
	}
	if (bn_is_zero(q->z)) {
		*r = *p;
		return;
	}

	uint32_t t1[8], t2[8], t3[8], t4[8], h[8], rr[8];
	uint32_t z1z1[8], z2z2[8];

	bn_mul_mod(z1z1, p->z, p->z, SM2_P);
	bn_mul_mod(z2z2, q->z, q->z, SM2_P);

	bn_mul_mod(t1, p->x, z2z2, SM2_P);
	bn_mul_mod(t2, q->x, z1z1, SM2_P);

	bn_mul_mod(t3, p->y, z2z2, SM2_P);
	bn_mul_mod(t3, t3, q->z, SM2_P);
	bn_mul_mod(t4, q->y, z1z1, SM2_P);
	bn_mul_mod(t4, t4, p->z, SM2_P);

	if (bn_cmp(t1, t2) == 0) {
		if (bn_cmp(t3, t4) == 0) {
			ecc_dbl(r, p);
		} else {
			bn_set_zero(r->z);
		}
		return;
	}

	bn_mod_sub(h, t2, t1, SM2_P);
	bn_mod_sub(rr, t4, t3, SM2_P);

	bn_mul_mod(r->z, p->z, q->z, SM2_P);
	bn_mul_mod(r->z, r->z, h, SM2_P);

	bn_mul_mod(t2, h, h, SM2_P);
	bn_mul_mod(h, t2, h, SM2_P);
	bn_mul_mod(t2, t1, t2, SM2_P);

	bn_mul_mod(r->x, rr, rr, SM2_P);
	bn_mod_sub(r->x, r->x, h, SM2_P);
	bn_mod_sub(r->x, r->x, t2, SM2_P);
	bn_mod_sub(r->x, r->x, t2, SM2_P);

	bn_mod_sub(t1, t2, r->x, SM2_P);
	bn_mul_mod(r->y, rr, t1, SM2_P);
	bn_mul_mod(t1, t3, h, SM2_P);
	bn_mod_sub(r->y, r->y, t1, SM2_P);
}

static void ecc_mul(sm2_jac_point *r, const sm2_jac_point *p,
		    const uint32_t *k)
{
	sm2_jac_point tmp = *p;
	bn_set_zero(r->z);

	int bits = bn_bitlen(k);
	for (int i = 0; i < bits; i++) {
		int w = i / 32;
		int b = i % 32;
		if ((k[w] >> b) & 1)
			ecc_add(r, r, &tmp);
		ecc_dbl(&tmp, &tmp);
	}
}

static void ecc_jac_to_affine(sm2_point *aff, const sm2_jac_point *jac)
{
	uint32_t zi[8], z2[8], z3[8];
	if (bn_is_zero(jac->z)) {
		bn_set_zero(aff->x);
		bn_set_zero(aff->y);
		return;
	}

	bn_inv_mod(zi, jac->z, SM2_P);
	bn_mul_mod(z2, zi, zi, SM2_P);
	bn_mul_mod(z3, z2, zi, SM2_P);
	bn_mul_mod(aff->x, jac->x, z2, SM2_P);
	bn_mul_mod(aff->y, jac->y, z3, SM2_P);
}

/* Key generation */
int sm2_gen_keypair(uint8_t *private_key, uint8_t *public_key_x,
		    uint8_t *public_key_y)
{
	uint32_t d[8];
	sm2_jac_point G, P;
	sm2_point affP;

	do {
		bn_rand_mod_n(d);
	} while (bn_is_zero(d));

	bn_set(G.x, SM2_Gx);
	bn_set(G.y, SM2_Gy);
	bn_set_zero(G.z);
	G.z[0] = 1;

	ecc_mul(&P, &G, d);
	ecc_jac_to_affine(&affP, &P);

	sm2_to_bytes(private_key, d);
	sm2_to_bytes(public_key_x, affP.x);
	sm2_to_bytes(public_key_y, affP.y);

	return 0;
}

/* ID digest */
static void sm2_compute_za(uint8_t *Za, const uint8_t *id, size_t id_len,
			   const uint32_t *Px, const uint32_t *Py)
{
	sm3_ctx_t ctx;
	uint8_t buf[32];
	uint16_t len_bits = id_len * 8;
	uint8_t entl[2] = {(len_bits >> 8) & 0xFF, len_bits & 0xFF};

	sm3_init(&ctx);
	sm3_update(&ctx, entl, 2);
	sm3_update(&ctx, id, id_len);

	sm2_to_bytes(buf, SM2_A);
	sm3_update(&ctx, buf, 32);
	sm2_to_bytes(buf, SM2_B);
	sm3_update(&ctx, buf, 32);
	sm2_to_bytes(buf, SM2_Gx);
	sm3_update(&ctx, buf, 32);
	sm2_to_bytes(buf, SM2_Gy);
	sm3_update(&ctx, buf, 32);

	sm2_to_bytes(buf, Px);
	sm3_update(&ctx, buf, 32);
	sm2_to_bytes(buf, Py);
	sm3_update(&ctx, buf, 32);

	sm3_final(&ctx, Za);
}

/* Sign */
int sm2_sign(const uint8_t *private_key, const uint8_t *id, size_t id_len,
	     const uint8_t *msg, size_t msg_len, uint8_t *sig_r,
	     uint8_t *sig_s)
{
	uint32_t d[8], k[8], r[8], s[8], x1[8], e[8], t[8];
	sm2_jac_point G, Kg;
	sm2_point affKg;
	sm2_jac_point P;
	sm2_point affP;
	uint8_t Za[32];
	uint8_t digest[32];
	sm3_ctx_t ctx;

	sm2_from_bytes(d, private_key);

	bn_set(G.x, SM2_Gx);
	bn_set(G.y, SM2_Gy);
	bn_set_zero(G.z);
	G.z[0] = 1;
	ecc_mul(&P, &G, d);
	ecc_jac_to_affine(&affP, &P);

	if (!id) {
		id = (const uint8_t *)"1234567812345678";
		id_len = 16;
	}
	sm2_compute_za(Za, id, id_len, affP.x, affP.y);

	sm3_init(&ctx);
	sm3_update(&ctx, Za, 32);
	sm3_update(&ctx, msg, msg_len);
	sm3_final(&ctx, digest);
	sm2_from_bytes(e, digest);

	while (1) {
		bn_rand_mod_n(k);
		if (bn_is_zero(k))
			continue;

		ecc_mul(&Kg, &G, k);
		ecc_jac_to_affine(&affKg, &Kg);
		memcpy(x1, affKg.x, 32);

		bn_mod_add(r, e, x1, SM2_N);
		if (bn_is_zero(r))
			continue;

		bn_mod_add(t, r, k, SM2_N);
		if (bn_is_zero(t))
			continue;

		uint32_t one[8] = {1};
		bn_mod_add(t, one, d, SM2_N);
		bn_inv_mod(t, t, SM2_N);

		uint32_t tmp[8];
		bn_mul_mod(tmp, r, d, SM2_N);
		bn_mod_sub(x1, k, tmp, SM2_N);
		bn_mul_mod(s, t, x1, SM2_N);
		if (bn_is_zero(s))
			continue;

		break;
	}

	sm2_to_bytes(sig_r, r);
	sm2_to_bytes(sig_s, s);
	return 0;
}

/* Verify */
int sm2_verify(const uint8_t *public_key_x, const uint8_t *public_key_y,
	       const uint8_t *id, size_t id_len, const uint8_t *msg,
	       size_t msg_len, const uint8_t *sig_r, const uint8_t *sig_s)
{
	uint32_t Px[8], Py[8], r[8], s[8], t[8], e[8], R[8];
	sm2_jac_point G, P, res;
	sm2_point affRes;

	sm2_from_bytes(Px, public_key_x);
	sm2_from_bytes(Py, public_key_y);
	sm2_from_bytes(r, sig_r);
	sm2_from_bytes(s, sig_s);

	if (bn_is_zero(r) || bn_cmp(r, SM2_N) >= 0)
		return -1;
	if (bn_is_zero(s) || bn_cmp(s, SM2_N) >= 0)
		return -1;

	bn_mod_add(t, r, s, SM2_N);
	if (bn_is_zero(t))
		return -1;

	uint8_t Za[32], digest[32];
	if (!id) {
		id = (const uint8_t *)"1234567812345678";
		id_len = 16;
	}
	sm2_compute_za(Za, id, id_len, Px, Py);

	sm3_ctx_t ctx;
	sm3_init(&ctx);
	sm3_update(&ctx, Za, 32);
	sm3_update(&ctx, msg, msg_len);
	sm3_final(&ctx, digest);
	sm2_from_bytes(e, digest);

	bn_set(G.x, SM2_Gx);
	bn_set(G.y, SM2_Gy);
	bn_set_zero(G.z);
	G.z[0] = 1;
	bn_set(P.x, Px);
	bn_set(P.y, Py);
	bn_set_zero(P.z);
	P.z[0] = 1;

	sm2_jac_point sG, tP;
	ecc_mul(&sG, &G, s);
	ecc_mul(&tP, &P, t);
	ecc_add(&res, &sG, &tP);

	ecc_jac_to_affine(&affRes, &res);

	bn_mod_add(R, e, affRes.x, SM2_N);

	if (bn_cmp(R, r) == 0)
		return 0;
	return -1;
}

/* Encrypt C1C3C2 */
int sm2_encrypt(const uint8_t *public_key_x, const uint8_t *public_key_y,
		const uint8_t *data, size_t data_len, uint8_t *ciphertext)
{
	uint32_t Px[8], Py[8], k[8];
	sm2_jac_point G, P, C1;
	sm2_point affC1, affP;
	uint32_t x2[8], y2[8];
	sm3_ctx_t ctx;

	sm2_from_bytes(Px, public_key_x);
	sm2_from_bytes(Py, public_key_y);

	bn_set(G.x, SM2_Gx);
	bn_set(G.y, SM2_Gy);
	bn_set_zero(G.z);
	G.z[0] = 1;
	bn_set(P.x, Px);
	bn_set(P.y, Py);
	bn_set_zero(P.z);
	P.z[0] = 1;

	while (1) {
		bn_rand_mod_n(k);
		if (bn_is_zero(k))
			continue;

		ecc_mul(&C1, &G, k);
		ecc_jac_to_affine(&affC1, &C1);

		sm2_jac_point kP;
		ecc_mul(&kP, &P, k);
		ecc_jac_to_affine(&affP, &kP);
		bn_set(x2, affP.x);
		bn_set(y2, affP.y);

		break;
	}

	ciphertext[0] = 0x04;
	sm2_to_bytes(ciphertext + 1, affC1.x);
	sm2_to_bytes(ciphertext + 33, affC1.y);

	uint8_t x2b[32], y2b[32];
	sm2_to_bytes(x2b, x2);
	sm2_to_bytes(y2b, y2);

	sm3_init(&ctx);
	sm3_update(&ctx, x2b, 32);
	sm3_update(&ctx, data, data_len);
	sm3_update(&ctx, y2b, 32);
	sm3_final(&ctx, ciphertext + 65);

	uint32_t ct = 1;
	uint8_t key_stream[32];
	uint8_t *out_c2 = ciphertext + 65 + 32;
	size_t i, j;

	for (i = 0; i < data_len;) {
		sm3_init(&ctx);
		sm3_update(&ctx, x2b, 32);
		sm3_update(&ctx, y2b, 32);

		uint8_t ct_be[4];
		ct_be[0] = (ct >> 24) & 0xFF;
		ct_be[1] = (ct >> 16) & 0xFF;
		ct_be[2] = (ct >> 8) & 0xFF;
		ct_be[3] = ct & 0xFF;
		sm3_update(&ctx, ct_be, 4);
		sm3_final(&ctx, key_stream);
		ct++;

		for (j = 0; j < 32 && i < data_len; j++, i++)
			out_c2[i] = data[i] ^ key_stream[j];
	}

	return data_len + 97;
}

/* Decrypt */
int sm2_decrypt(const uint8_t *private_key, const uint8_t *ciphertext,
		size_t ciphertext_len, uint8_t *plaintext)
{
	if (ciphertext_len < 97)
		return -1;

	size_t data_len = ciphertext_len - 97;
	uint32_t d[8], x2[8], y2[8];
	sm2_jac_point C1;
	sm2_point affC1;
	sm2_point affP;

	sm2_from_bytes(d, private_key);

	if (ciphertext[0] != 0x04)
		return -1;
	sm2_from_bytes(affC1.x, ciphertext + 1);
	sm2_from_bytes(affC1.y, ciphertext + 33);

	bn_set(C1.x, affC1.x);
	bn_set(C1.y, affC1.y);
	bn_set_zero(C1.z);
	C1.z[0] = 1;
	sm2_jac_point P;
	ecc_mul(&P, &C1, d);
	ecc_jac_to_affine(&affP, &P);

	bn_set(x2, affP.x);
	bn_set(y2, affP.y);

	uint8_t x2b[32], y2b[32];
	sm2_to_bytes(x2b, x2);
	sm2_to_bytes(y2b, y2);

	const uint8_t *in_c2 = ciphertext + 97;

	uint32_t ct = 1;
	uint8_t key_stream[32];
	sm3_ctx_t ctx;
	size_t i, j;

	for (i = 0; i < data_len;) {
		sm3_init(&ctx);
		sm3_update(&ctx, x2b, 32);
		sm3_update(&ctx, y2b, 32);

		uint8_t ct_be[4];
		ct_be[0] = (ct >> 24) & 0xFF;
		ct_be[1] = (ct >> 16) & 0xFF;
		ct_be[2] = (ct >> 8) & 0xFF;
		ct_be[3] = ct & 0xFF;
		sm3_update(&ctx, ct_be, 4);
		sm3_final(&ctx, key_stream);
		ct++;

		for (j = 0; j < 32 && i < data_len; j++, i++)
			plaintext[i] = in_c2[i] ^ key_stream[j];
	}

	uint8_t hash[32];
	sm3_init(&ctx);
	sm3_update(&ctx, x2b, 32);
	sm3_update(&ctx, plaintext, data_len);
	sm3_update(&ctx, y2b, 32);
	sm3_final(&ctx, hash);

	if (memcmp(hash, ciphertext + 65, 32) != 0)
		return -2;

	return data_len;
}
