/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __MD5_H__
#define __MD5_H__

#include <stddef.h>
#include <stdint.h>

typedef struct {
	uint32_t state[4];
	uint32_t count[2];
	uint8_t buffer[64];
} MD5_CTX;

void MD5Init(MD5_CTX *context);
void MD5Update(MD5_CTX *context, const uint8_t *input, unsigned int inputLen);
void MD5Final(uint8_t digest[16], MD5_CTX *context);
void md5_hash_string(const char *input, char *output_hex);

#endif /* __MD5_H__ */
