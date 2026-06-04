/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * SHA1 Hash Algorithm
 *
 * Copyright (c) 2026 OrayOS Project
 */

#ifndef _SHA1_H_
#define _SHA1_H_

#include <stdint.h>

/* SHA1 Context */
typedef struct {
	uint32_t state[5];
	uint32_t count[2];
	unsigned char buffer[64];
} sha1_context;

/*
 * sha1_init - Initialize SHA1 context
 * @ctx: SHA1 context to initialize
 */
void sha1_init(sha1_context *ctx);

/*
 * sha1_update - Update SHA1 hash with data
 * @ctx: SHA1 context
 * @input: Input data
 * @length: Input data length
 */
void sha1_update(sha1_context *ctx, const unsigned char *input,
		 uint32_t length);

/*
 * sha1_finish - Finalize SHA1 hash and get digest
 * @ctx: SHA1 context
 * @digest: Output buffer (20 bytes)
 */
void sha1_finish(sha1_context *ctx, unsigned char digest[20]);

#endif /* _SHA1_H_ */
