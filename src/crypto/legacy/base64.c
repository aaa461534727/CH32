/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * Base64 Encoding
 *
 * Copyright (c) 2026 OrayOS Project
 */

#include "base64.h"

static const char b64_table[] =
	"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void base64_encode(const unsigned char *src, size_t len, char *dst,
		   size_t dst_len)
{
	int i = 0, j = 0;
	int v = 0;

	while (i < (int)len) {
		v = src[i++];
		dst[j++] = b64_table[(v >> 2) & 0x3F];
		v = (v << 4) & 0x30;
		if (i < (int)len) {
			v |= (src[i] >> 4) & 0x0F;
			dst[j++] = b64_table[v];
			v = (src[i++] << 2) & 0x3C;
			if (i < (int)len) {
				v |= (src[i] >> 6) & 0x03;
				dst[j++] = b64_table[v];
				dst[j++] = b64_table[src[i++] & 0x3F];
			} else {
				dst[j++] = b64_table[v];
				dst[j++] = '=';
			}
		} else {
			dst[j++] = b64_table[v];
			dst[j++] = '=';
			dst[j++] = '=';
		}
	}
	dst[j] = '\0';
}
