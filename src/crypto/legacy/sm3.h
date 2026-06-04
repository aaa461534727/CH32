/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __SM3_H
#define __SM3_H

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	uint32_t digest[8];
	uint32_t nblocks;
	uint8_t block[64];
	int num;
} sm3_ctx_t;

void sm3_init(sm3_ctx_t *ctx);
void sm3_update(sm3_ctx_t *ctx, const uint8_t *data, size_t data_len);
void sm3_final(sm3_ctx_t *ctx, uint8_t *digest);
void sm3_hash(const uint8_t *data, size_t len, uint8_t *digest);
void sm3_hash_string(const char *str, char *hex_output);

#ifdef __cplusplus
}
#endif

#endif /* __SM3_H */
