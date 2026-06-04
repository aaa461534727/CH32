/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * Base64 Encoding
 *
 * Copyright (c) 2026 OrayOS Project
 */

#ifndef _BASE64_H_
#define _BASE64_H_

#include <stddef.h>

/*
 * base64_encode - Encode data to Base64
 * @src: Source data
 * @len: Source data length
 * @dst: Destination buffer
 * @dst_len: Destination buffer size
 */
void base64_encode(const unsigned char *src, size_t len, char *dst,
		   size_t dst_len);

#endif /* _BASE64_H_ */
