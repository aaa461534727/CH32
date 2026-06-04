/*
 * coreJSON v3.3.0
 * Copyright (C) 2020 Amazon.com, Inc. or its affiliates.  All Rights Reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

/**
 * @file core_json.c
 * @brief The source file that implements the user-facing functions in core_json.h.
 */

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include "core_json.h"

/** @cond DO_NOT_DOCUMENT */

/* A compromise to satisfy both MISRA and CBMC */
typedef union {
	char c;
	uint8_t u;
} char_;

#if (CHAR_MIN == 0)
#define is_ascii(x) ((x) <= '\x7F')
#else
#define is_ascii(x) ((x) >= '\0')
#endif
#define is_cntrl(x) (is_ascii(x) && ((x) < ' '))
#define is_digit(x) (((x) >= '0') && ((x) <= '9'))
/* NB. This is whitespace as defined by the JSON standard (ECMA-404). */
#define is_space(x) \
	(((x) == ' ') || ((x) == '\t') || ((x) == '\n') || ((x) == '\r'))

#define is_open_bracket(x) (((x) == '{') || ((x) == '['))
#define is_close_bracket(x) (((x) == '}') || ((x) == ']'))
#define is_curly_pair(x, y) (((x) == '{') && ((y) == '}'))
#define is_square_pair(x, y) (((x) == '[') && ((y) == ']'))
#define is_matching_bracket(x, y) (is_curly_pair(x, y) || is_square_pair(x, y))
#define is_square_open(x) ((x) == '[')
#define is_square_close(x) ((x) == ']')

/**
 * @brief Advance buffer index beyond whitespace.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 */
static void skip_space(const char *buf, size_t *start, size_t max)
{
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	for (i = *start; i < max; i++) {
		if (!is_space(buf[i])) {
			break;
		}
	}

	*start = i;
}

/**
 * @brief Count the leading 1s in a byte.
 *
 * The high-order 1 bits of the first byte in a UTF-8 encoding
 * indicate the number of additional bytes to follow.
 *
 * @return the count
 */
static size_t count_high_bits(uint8_t c)
{
	uint8_t n = c;
	size_t i = 0;

	while ((n & 0x80U) != 0U) {
		i++;
		n = (n & 0x7FU) << 1U;
	}

	return i;
}

/**
 * @brief Is the value a legal Unicode code point and encoded with
 * the fewest bytes?
 *
 * The last Unicode code point is 0x10FFFF.
 *
 * Unicode 3.1 disallows UTF-8 interpretation of non-shortest form sequences.
 * 1 byte encodes 0 through 7 bits
 * 2 bytes encode 8 through 5+6 = 11 bits
 * 3 bytes encode 12 through 4+6+6 = 16 bits
 * 4 bytes encode 17 through 3+6+6+6 = 21 bits
 *
 * Unicode 3.2 disallows UTF-8 code point values in the surrogate range,
 * [U+D800 to U+DFFF].
 *
 * @note Disallow ASCII, as this is called only for multibyte sequences.
 */
static bool shortest_utf8(size_t length, uint32_t value)
{
	bool ret = false;
	uint32_t min = 0U, max = 0U;

	CORE_JSON_ASSERT((length >= 2U) && (length <= 4U));

	switch (length) {
	case 2:
		min = (uint32_t)1 << 7U;
		max = ((uint32_t)1 << 11U) - 1U;
		break;

	case 3:
		min = (uint32_t)1 << 11U;
		max = ((uint32_t)1 << 16U) - 1U;
		break;

	default:
		min = (uint32_t)1 << 16U;
		max = 0x10FFFFU;
		break;
	}

	if ((value >= min) && (value <= max) &&
	    ((value < 0xD800U) || (value > 0xDFFFU))) {
		ret = true;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond a UTF-8 code point.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a valid code point was present;
 * false otherwise.
 *
 * 00-7F	Single-byte character
 * 80-BF	Trailing byte
 * C0-DF	Leading byte of two-byte character
 * E0-EF	Leading byte of three-byte character
 * F0-F7	Leading byte of four-byte character
 * F8-FB	Illegal (formerly leading byte of five-byte character)
 * FC-FD	Illegal (formerly leading byte of six-byte character)
 * FE-FF	Illegal
 *
 * The octet values C0, C1, and F5 to FF are illegal, since C0 and C1
 * would introduce a non-shortest sequence, and F5 or above would
 * introduce a value greater than the last code point, 0x10FFFF.
 */
static bool skip_utf8_multi_byte(const char *buf, size_t *start, size_t max)
{
	bool ret = false;
	size_t i = 0U, bit_count = 0U, j = 0U;
	uint32_t value = 0U;
	char_ c;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;
	CORE_JSON_ASSERT(i < max);
	CORE_JSON_ASSERT(!is_ascii(buf[i]));

	c.c = buf[i];

	if ((c.u > 0xC1U) && (c.u < 0xF5U)) {
		bit_count = count_high_bits(c.u);
		value = ((uint32_t)c.u) &
			(((uint32_t)1 << (7U - bit_count)) - 1U);

		/* The bit count is 1 greater than the number of bytes,
		 * e.g., when j is 2, we skip one more byte. */
		for (j = bit_count - 1U; j > 0U; j--) {
			i++;

			if (i >= max) {
				break;
			}

			c.c = buf[i];

			/* Additional bytes must match 10xxxxxx. */
			if ((c.u & 0xC0U) != 0x80U) {
				break;
			}

			value = (value << 6U) | (c.u & 0x3FU);
		}

		if ((j == 0U) && (shortest_utf8(bit_count, value) == true)) {
			*start = i + 1U;
			ret = true;
		}
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond an ASCII or UTF-8 code point.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a valid code point was present;
 * false otherwise.
 */
static bool skip_utf8(const char *buf, size_t *start, size_t max)
{
	bool ret = false;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	if (*start < max) {
		if (is_ascii(buf[*start])) {
			*start += 1U;
			ret = true;
		} else {
			ret = skip_utf8_multi_byte(buf, start, max);
		}
	}

	return ret;
}

/**
 * @brief Convert a hexadecimal character to an integer.
 *
 * @param[in] c  The character to convert.
 *
 * @return the integer value upon success or NOT_A_HEX_CHAR on failure.
 */
#define NOT_A_HEX_CHAR (0x10U)
static uint8_t hex_to_int(char c)
{
	char_ n;

	n.c = c;

	if ((c >= 'a') && (c <= 'f')) {
		n.c -= 'a';
		n.u += 10U;
	} else if ((c >= 'A') && (c <= 'F')) {
		n.c -= 'A';
		n.u += 10U;
	} else if (is_digit(c)) {
		n.c -= '0';
	} else {
		n.u = NOT_A_HEX_CHAR;
	}

	return n.u;
}

/**
 * @brief Advance buffer index beyond a single \u Unicode
 * escape sequence and output the value.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[out] outValue  The value of the hex digits.
 *
 * @return true if a valid escape sequence was present;
 * false otherwise.
 *
 * @note For the sake of security, \u0000 is disallowed.
 */
static bool skip_one_hex_escape(const char *buf, size_t *start, size_t max,
				uint16_t *out_value)
{
	bool ret = false;
	size_t i = 0U, end = 0U;
	uint16_t value = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));
	CORE_JSON_ASSERT(out_value != NULL);

	i = *start;
#define HEX_ESCAPE_LENGTH (6U) /* e.g., \u1234 */
	/* MISRA Ref 14.3.1 [Configuration dependent invariant] */
	/* More details at: https://github.com/FreeRTOS/coreJSON/blob/main/MISRA.md#rule-143 */
	/* coverity[misra_c_2012_rule_14_3_violation] */
	end = (i <= (SIZE_MAX - HEX_ESCAPE_LENGTH)) ? (i + HEX_ESCAPE_LENGTH) :
						      SIZE_MAX;

	if ((end < max) && (buf[i] == '\\') && (buf[i + 1U] == 'u')) {
		for (i += 2U; i < end; i++) {
			uint8_t n = hex_to_int(buf[i]);

			if (n == NOT_A_HEX_CHAR) {
				break;
			}

			value = (value << 4U) | n;
		}
	}

	if ((i == end) && (value > 0U)) {
		ret = true;
		*out_value = value;
		*start = i;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond one or a pair of \u Unicode escape sequences.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * Surrogate pairs are two escape sequences that together denote
 * a code point outside the Basic Multilingual Plane.  They must
 * occur as a pair with the first "high" value in [U+D800, U+DBFF],
 * and the second "low" value in [U+DC00, U+DFFF].
 *
 * @return true if a valid escape sequence was present;
 * false otherwise.
 *
 * @note For the sake of security, \u0000 is disallowed.
 */
#define is_high_surrogate(x) (((x) >= 0xD800U) && ((x) <= 0xDBFFU))
#define is_low_surrogate(x) (((x) >= 0xDC00U) && ((x) <= 0xDFFFU))

static bool skip_hex_escape(const char *buf, size_t *start, size_t max)
{
	bool ret = false;
	size_t i = 0U;
	uint16_t value = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	if (skip_one_hex_escape(buf, &i, max, &value) == true) {
		if (is_high_surrogate(value)) {
			if ((skip_one_hex_escape(buf, &i, max, &value) ==
			     true) &&
			    (is_low_surrogate(value))) {
				ret = true;
			}
		} else if (is_low_surrogate(value)) {
			/* premature low surrogate */
		} else {
			ret = true;
		}
	}

	if (ret == true) {
		*start = i;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond an escape sequence.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a valid escape sequence was present;
 * false otherwise.
 *
 * @note For the sake of security, \NUL is disallowed.
 */
static bool skip_escape(const char *buf, size_t *start, size_t max)
{
	bool ret = false;
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	if ((i < (max - 1U)) && (buf[i] == '\\')) {
		char c = buf[i + 1U];

		switch (c) {
		case '\0':
			break;

		case 'u':
			ret = skip_hex_escape(buf, &i, max);
			break;

		case '"':
		case '\\':
		case '/':
		case 'b':
		case 'f':
		case 'n':
		case 'r':
		case 't':
			i += 2U;
			ret = true;
			break;

		default:

			/* a control character: (NUL,SPACE) */
			if (is_cntrl(c)) {
				i += 2U;
				ret = true;
			}

			break;
		}
	}

	if (ret == true) {
		*start = i;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond a double-quoted string.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a valid string was present;
 * false otherwise.
 */
static bool skip_string(const char *buf, size_t *start, size_t max)
{
	bool ret = false;
	size_t i = 0;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	if ((i < max) && (buf[i] == '"')) {
		i++;

		while (i < max) {
			if (buf[i] == '"') {
				ret = true;
				i++;
				break;
			}

			if (buf[i] == '\\') {
				if (skip_escape(buf, &i, max) != true) {
					break;
				}
			}
			/* An unescaped control character is not allowed. */
			else if (is_cntrl(buf[i])) {
				break;
			} else if (skip_utf8(buf, &i, max) != true) {
				break;
			} else {
				/* MISRA 15.7 */
			}
		}
	}

	if (ret == true) {
		*start = i;
	}

	return ret;
}

/**
 * @brief Compare the leading n bytes of two character sequences.
 *
 * @param[in] a  first character sequence
 * @param[in] b  second character sequence
 * @param[in] n  number of bytes
 *
 * @return true if the sequences are the same;
 * false otherwise
 */
static bool strn_eq(const char *a, const char *b, size_t n)
{
	size_t i = 0U;

	CORE_JSON_ASSERT((a != NULL) && (b != NULL));

	for (i = 0; i < n; i++) {
		if (a[i] != b[i]) {
			break;
		}
	}

	return (i == n) ? true : false;
}

/**
 * @brief Advance buffer index beyond a literal.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[in] literal  The type of literal.
 * @param[in] length  The length of the literal.
 *
 * @return true if the literal was present;
 * false otherwise.
 */
static bool skip_literal(const char *buf, size_t *start, size_t max,
			 const char *literal, size_t length)
{
	bool ret = false;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));
	CORE_JSON_ASSERT(literal != NULL);

	if ((*start < max) && (length <= (max - *start))) {
		ret = strn_eq(&buf[*start], literal, length);
	}

	if (ret == true) {
		*start += length;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond a JSON literal.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a valid literal was present;
 * false otherwise.
 */
static bool skip_any_literal(const char *buf, size_t *start, size_t max)
{
	bool ret = false;

#define skip_lit_(x) \
	(skip_literal(buf, start, max, (x), (sizeof(x) - 1UL)) == true)

	if (skip_lit_("true")) {
		ret = true;
	} else if (skip_lit_("false")) {
		ret = true;
	} else if (skip_lit_("null")) {
		ret = true;
	} else {
		ret = false;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond one or more digits.
 * Optionally, output the integer value of the digits.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[out] outValue  The integer value of the digits.
 *
 * @note outValue may be NULL.  If not NULL, and the output
 * exceeds ~2 billion, then -1 is output.
 *
 * @return true if a digit was present;
 * false otherwise.
 */
#define MAX_FACTOR (MAX_INDEX_VALUE / 10)
static bool skip_digits(const char *buf, size_t *start, size_t max,
			int32_t *out_value)
{
	bool ret = false;
	size_t i = 0U, save_start = 0U;
	int32_t value = 0;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	save_start = *start;

	for (i = *start; i < max; i++) {
		if (!is_digit(buf[i])) {
			break;
		}

		if ((out_value != NULL) && (value > -1)) {
			int8_t n = (int8_t)hex_to_int(buf[i]);

			if (value <= MAX_FACTOR) {
				value = (value * 10) + n;
			} else {
				value = -1;
			}
		}
	}

	if (i > save_start) {
		ret = true;
		*start = i;

		if (out_value != NULL) {
			*out_value = value;
		}
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond the decimal portion of a number.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 */
static void skip_decimals(const char *buf, size_t *start, size_t max)
{
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	if ((i < max) && (buf[i] == '.')) {
		i++;

		if (skip_digits(buf, &i, max, NULL) == true) {
			*start = i;
		}
	}
}

/**
 * @brief Advance buffer index beyond the exponent portion of a number.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 */
static void skip_exponent(const char *buf, size_t *start, size_t max)
{
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	if ((i < max) && ((buf[i] == 'e') || (buf[i] == 'E'))) {
		i++;

		if ((i < max) && ((buf[i] == '-') || (buf[i] == '+'))) {
			i++;
		}

		if (skip_digits(buf, &i, max, NULL) == true) {
			*start = i;
		}
	}
}

/**
 * @brief Advance buffer index beyond a number.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a valid number was present;
 * false otherwise.
 */
static bool skip_number(const char *buf, size_t *start, size_t max)
{
	bool ret = false;
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	if ((i < max) && (buf[i] == '-')) {
		i++;
	}

	if (i < max) {
		/* JSON disallows superfluous leading zeroes, so an
		 * initial zero must either be alone, or followed by
		 * a decimal or exponent.
		 *
		 * Should there be a digit after the zero, that digit
		 * will not be skipped by this function, and later parsing
		 * will judge this an illegal document. */
		if (buf[i] == '0') {
			ret = true;
			i++;
		} else {
			ret = skip_digits(buf, &i, max, NULL);
		}
	}

	if (ret == true) {
		skip_decimals(buf, &i, max);
		skip_exponent(buf, &i, max);
		*start = i;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond a scalar value.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a scalar value was present;
 * false otherwise.
 */
static bool skip_any_scalar(const char *buf, size_t *start, size_t max)
{
	bool ret = false;

	if (skip_string(buf, start, max) == true) {
		ret = true;
	} else if (skip_any_literal(buf, start, max) == true) {
		ret = true;
	} else if (skip_number(buf, start, max) == true) {
		ret = true;
	} else {
		ret = false;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond a comma separator
 * and surrounding whitespace.
 *
 * JSON uses a comma to separate values in an array and key-value
 * pairs in an object.  JSON does not permit a trailing comma.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return true if a non-terminal comma was present;
 * false otherwise.
 */
static bool skip_space_and_comma(const char *buf, size_t *start, size_t max)
{
	bool ret = false;
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	skip_space(buf, start, max);
	i = *start;

	if ((i < max) && (buf[i] == ',')) {
		i++;
		skip_space(buf, &i, max);

		if ((i < max) && !is_close_bracket(buf[i])) {
			ret = true;
			*start = i;
		}
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond the scalar values of an array.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @note Stops advance if a value is an object or array.
 */
static void skip_array_scalars(const char *buf, size_t *start, size_t max)
{
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	while (i < max) {
		if (skip_any_scalar(buf, &i, max) != true) {
			break;
		}

		if (skip_space_and_comma(buf, &i, max) != true) {
			break;
		}
	}

	*start = i;
}

/**
 * @brief Advance buffer index beyond the scalar key-value pairs
 * of an object.
 *
 * In JSON, objects consist of comma-separated key-value pairs.
 * A key is always a string (a scalar) while a value may be a
 * scalar, an object, or an array.  A colon must appear between
 * each key and value.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @note Stops advance if a value is an object or array.
 */
static void skip_object_scalars(const char *buf, size_t *start, size_t max)
{
	size_t i = 0U;
	bool comma = false;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	while (i < max) {
		if (skip_string(buf, &i, max) != true) {
			break;
		}

		skip_space(buf, &i, max);

		if ((i < max) && (buf[i] != ':')) {
			break;
		}

		i++;
		skip_space(buf, &i, max);

		if ((i < max) && is_open_bracket(buf[i])) {
			*start = i;
			break;
		}

		if (skip_any_scalar(buf, &i, max) != true) {
			break;
		}

		comma = skip_space_and_comma(buf, &i, max);
		*start = i;

		if (comma != true) {
			break;
		}
	}
}

/**
 * @brief Advance buffer index beyond one or more scalars.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[in] mode  The first character of an array '[' or object '{'.
 */
static void skip_scalars(const char *buf, size_t *start, size_t max, char mode)
{
	bool mode_is_open_bracket = (bool)is_open_bracket(mode);

	/* assert function may be implemented in macro using a # or ## operator.
	 * Using a local variable here to prevent macro replacement is subjected
	 * to macro itself. */
	CORE_JSON_ASSERT(mode_is_open_bracket != false);

	/* Adding this line to avoid unused variable warning in release mode. */
	(void)mode_is_open_bracket;

	skip_space(buf, start, max);

	if (mode == '[') {
		skip_array_scalars(buf, start, max);
	} else {
		skip_object_scalars(buf, start, max);
	}
}

/**
 * @brief Advance buffer index beyond a collection and handle nesting.
 *
 * A stack is used to continue parsing the prior collection type
 * when a nested collection is finished.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 *
 * @return #JSONSuccess if the buffer contents are a valid JSON collection;
 * #JSONIllegalDocument if the buffer contents are NOT valid JSON;
 * #JSONMaxDepthExceeded if object and array nesting exceeds a threshold;
 * #JSONPartial if the buffer contents are potentially valid but incomplete.
 */
#ifndef JSON_MAX_DEPTH
#define JSON_MAX_DEPTH 32
#endif
static json_status_t skip_collection(const char *buf, size_t *start, size_t max)
{
	json_status_t ret = JSON_PARTIAL;
	char c, stack[JSON_MAX_DEPTH];
	int16_t depth = -1;
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));

	i = *start;

	while (i < max) {
		c = buf[i];
		i++;

		switch (c) {
		case '{':
		case '[':
			depth++;

			if (depth >= JSON_MAX_DEPTH) {
				ret = JSON_MAX_DEPTH_EXCEEDED;
				break;
			}

			stack[depth] = c;
			skip_scalars(buf, &i, max, stack[depth]);
			break;

		case '}':
		case ']':

			if ((depth > 0) && (depth < JSON_MAX_DEPTH) &&
			    is_matching_bracket(stack[depth], c)) {
				depth--;

				if ((skip_space_and_comma(buf, &i, max) ==
				     true) &&
				    is_open_bracket(stack[depth])) {
					skip_scalars(buf, &i, max,
						     stack[depth]);
				}

				break;
			}

			ret = ((depth == 0) &&
			       is_matching_bracket(stack[depth], c)) ?
				      JSON_SUCCESS :
				      JSON_ILLEGAL_DOCUMENT;
			break;

		default:
			ret = JSON_ILLEGAL_DOCUMENT;
			break;
		}

		if (ret != JSON_PARTIAL) {
			break;
		}
	}

	if (ret == JSON_SUCCESS) {
		*start = i;
	}

	return ret;
}

/** @endcond */

/**
 * See core_json.h for docs.
 *
 * Verify that the entire buffer contains exactly one scalar
 * or collection within optional whitespace.
 */
json_status_t json_validate(const char *buf, size_t max)
{
	json_status_t ret;
	size_t i = 0U;

	if (buf == NULL) {
		ret = JSON_NULL_PARAMETER;
	} else if (max == 0U) {
		ret = JSON_BAD_PARAMETER;
	} else {
		skip_space(buf, &i, max);

/** @cond DO_NOT_DOCUMENT */
#ifndef JSON_VALIDATE_COLLECTIONS_ONLY
		if (skip_any_scalar(buf, &i, max) == true) {
			ret = JSON_SUCCESS;
		} else
#endif
		/** @endcond */
		{
			ret = skip_collection(buf, &i, max);
		}
	}

	if ((ret == JSON_SUCCESS) && (i < max)) {
		skip_space(buf, &i, max);

		if (i != max) {
			ret = JSON_ILLEGAL_DOCUMENT;
		}
	}

	return ret;
}

/** @cond DO_NOT_DOCUMENT */

/**
 * @brief Output index and length for the next value.
 *
 * Also advances the buffer index beyond the value.
 * The value may be a scalar or a collection.
 * The start index should point to the beginning of the value.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[out] value  A pointer to receive the index of the value.
 * @param[out] valueLength  A pointer to receive the length of the value.
 *
 * @return true if a value was present;
 * false otherwise.
 */
static bool next_value(const char *buf, size_t *start, size_t max,
		       size_t *value, size_t *value_length)
{
	bool ret = true;
	size_t i = 0U, valueStart = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));
	CORE_JSON_ASSERT((value != NULL) && (value_length != NULL));

	i = *start;
	valueStart = i;

	if (skip_any_scalar(buf, &i, max) == true) {
		*value = valueStart;
		*value_length = i - valueStart;
	} else if (skip_collection(buf, &i, max) == JSON_SUCCESS) {
		*value = valueStart;
		*value_length = i - valueStart;
	} else {
		ret = false;
	}

	if (ret == true) {
		*start = i;
	}

	return ret;
}

/**
 * @brief Output indexes for the next key-value pair of an object.
 *
 * Also advances the buffer index beyond the key-value pair.
 * The value may be a scalar or a collection.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[out] key  A pointer to receive the index of the key.
 * @param[out] key_length  A pointer to receive the length of the key.
 * @param[out] value  A pointer to receive the index of the value.
 * @param[out] valueLength  A pointer to receive the length of the value.
 *
 * @return true if a key-value pair was present;
 * false otherwise.
 */
static bool next_key_value_pair(const char *buf, size_t *start, size_t max,
				size_t *key, size_t *key_length, size_t *value,
				size_t *value_length)
{
	bool ret = true;
	size_t i = 0U, keyStart = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) && (max > 0U));
	CORE_JSON_ASSERT((key != NULL) && (key_length != NULL));
	CORE_JSON_ASSERT((value != NULL) && (value_length != NULL));

	i = *start;
	keyStart = i;

	if (skip_string(buf, &i, max) == true) {
		*key = keyStart + 1U;
		*key_length = i - keyStart - 2U;
	} else {
		ret = false;
	}

	if (ret == true) {
		skip_space(buf, &i, max);

		if ((i < max) && (buf[i] == ':')) {
			i++;
			skip_space(buf, &i, max);
		} else {
			ret = false;
		}
	}

	if (ret == true) {
		ret = next_value(buf, &i, max, value, value_length);
	}

	if (ret == true) {
		*start = i;
	}

	return ret;
}

/**
 * @brief Find a key in a JSON object and output a pointer to its value.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] query  The object keys and array indexes to search for.
 * @param[in] queryLength  Length of the key.
 * @param[out] outValue  A pointer to receive the index of the value found.
 * @param[out] outValueLength  A pointer to receive the length of the value found.
 *
 * Iterate over the key-value pairs of an object, looking for a matching key.
 *
 * @return true if the query is matched and the value output;
 * false otherwise.
 *
 * @note Parsing stops upon finding a match.
 */
static bool object_search(const char *buf, size_t max, const char *query,
			  size_t query_length, size_t *out_value,
			  size_t *out_value_length)
{
	bool ret = false;

	size_t i = 0U, key = 0U, key_length = 0U, value = 0U, value_length = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (query != NULL));
	CORE_JSON_ASSERT((out_value != NULL) && (out_value_length != NULL));

	skip_space(buf, &i, max);

	if ((i < max) && (buf[i] == '{')) {
		i++;
		skip_space(buf, &i, max);

		while (i < max) {
			if (next_key_value_pair(buf, &i, max, &key, &key_length,
						&value,
						&value_length) != true) {
				break;
			}

			if ((query_length == key_length) &&
			    (strn_eq(query, &buf[key], key_length) == true)) {
				ret = true;
				break;
			}

			if (skip_space_and_comma(buf, &i, max) != true) {
				break;
			}
		}
	}

	if (ret == true) {
		*out_value = value;
		*out_value_length = value_length;
	}

	return ret;
}

/**
 * @brief Find an index in a JSON array and output a pointer to its value.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] queryIndex  The index to search for.
 * @param[out] outValue  A pointer to receive the index of the value found.
 * @param[out] outValueLength  A pointer to receive the length of the value found.
 *
 * Iterate over the values of an array, looking for a matching index.
 *
 * @return true if the queryIndex is found and the value output;
 * false otherwise.
 *
 * @note Parsing stops upon finding a match.
 */
static bool array_search(const char *buf, size_t max, uint32_t query_index,
			 size_t *out_value, size_t *out_value_length)
{
	bool ret = false;
	size_t i = 0U, value = 0U, value_length = 0U;
	uint32_t current_index = 0U;

	CORE_JSON_ASSERT(buf != NULL);
	CORE_JSON_ASSERT((out_value != NULL) && (out_value_length != NULL));

	skip_space(buf, &i, max);

	if ((i < max) && (buf[i] == '[')) {
		i++;
		skip_space(buf, &i, max);

		while (i < max) {
			if (next_value(buf, &i, max, &value, &value_length) !=
			    true) {
				break;
			}

			if (current_index == query_index) {
				ret = true;
				break;
			}

			if ((skip_space_and_comma(buf, &i, max) != true) ||
			    (current_index == UINT32_MAX)) {
				break;
			}

			current_index++;
		}
	}

	if (ret == true) {
		*out_value = value;
		*out_value_length = value_length;
	}

	return ret;
}

/**
 * @brief Advance buffer index beyond a query part.
 *
 * The part is the portion of the query which is not
 * a separator or array index.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in,out] start  The index at which to begin.
 * @param[in] max  The size of the buffer.
 * @param[out] outLength  The length of the query part.
 *
 * @return true if a valid string was present;
 * false otherwise.
 */
#ifndef JSON_QUERY_KEY_SEPARATOR
#define JSON_QUERY_KEY_SEPARATOR '.'
#endif
#define is_separator(x) ((x) == JSON_QUERY_KEY_SEPARATOR)
static bool skip_query_part(const char *buf, size_t *start, size_t max,
			    size_t *out_length)
{
	bool ret = false;
	size_t i = 0U;

	CORE_JSON_ASSERT((buf != NULL) && (start != NULL) &&
			 (out_length != NULL));
	CORE_JSON_ASSERT(max > 0U);

	i = *start;

	while ((i < max) && !is_separator(buf[i]) && !is_square_open(buf[i])) {
		i++;
	}

	if (i > *start) {
		ret = true;
		*out_length = i - *start;
		*start = i;
	}

	return ret;
}

/**
 * @brief Handle a nested search by iterating over the parts of the query.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] query  The object keys and array indexes to search for.
 * @param[in] queryLength  Length of the key.
 * @param[out] outValue  A pointer to receive the index of the value found.
 * @param[out] outValueLength  A pointer to receive the length of the value found.
 *
 * @return #JSON_SUCCESS if the query is matched and the value output;
 * #JSON_BAD_PARAMETER if the query is empty, or any part is empty,
 * or an index is too large to convert;
 * #JSON_NOT_FOUND if the query is NOT found.
 *
 * @note Parsing stops upon finding a match.
 */
static json_status_t multi_search(const char *buf, size_t max,
				  const char *query, size_t query_length,
				  size_t *out_value, size_t *out_value_length)
{
	json_status_t ret = JSON_SUCCESS;
	size_t i = 0U, start = 0U, query_start = 0U, value = 0U, length = max;

	CORE_JSON_ASSERT((buf != NULL) && (query != NULL));
	CORE_JSON_ASSERT((out_value != NULL) && (out_value_length != NULL));
	CORE_JSON_ASSERT((max > 0U) && (query_length > 0U));

	while (i < query_length) {
		bool found = false;

		if (is_square_open(query[i])) {
			int32_t query_index = -1;
			i++;

			(void)skip_digits(query, &i, query_length,
					  &query_index);

			if ((query_index < 0) || (i >= query_length) ||
			    !is_square_close(query[i])) {
				ret = JSON_BAD_PARAMETER;
				break;
			}

			i++;

			found = array_search(&buf[start], length,
					     (uint32_t)query_index, &value,
					     &length);
		} else {
			size_t key_length = 0;

			query_start = i;

			if ((skip_query_part(query, &i, query_length,
					     &key_length) != true) ||
			    /* catch an empty key part or a trailing separator */
			    (i == (query_length - 1U))) {
				ret = JSON_BAD_PARAMETER;
				break;
			}

			found = object_search(&buf[start], length,
					      &query[query_start], key_length,
					      &value, &length);
		}

		if (found == false) {
			ret = JSON_NOT_FOUND;
			break;
		}

		start += value;

		if ((i < query_length) && is_separator(query[i])) {
			i++;
		}
	}

	if (ret == JSON_SUCCESS) {
		*out_value = start;
		*out_value_length = length;
	}

	return ret;
}

/**
 * @brief Return a JSON type based on a separator character or
 * the first character of a value.
 *
 * @param[in] c  The character to classify.
 *
 * @return an enum of json_types_t
 */
static json_types_t get_type(char c)
{
	json_types_t t;

	switch (c) {
	case '"':
		t = JSON_STRING;
		break;

	case '{':
		t = JSON_OBJECT;
		break;

	case '[':
		t = JSON_ARRAY;
		break;

	case 't':
		t = JSON_TRUE;
		break;

	case 'f':
		t = JSON_FALSE;
		break;

	case 'n':
		t = JSON_NULL;
		break;

	default:
		t = JSON_NUMBER;
		break;
	}

	return t;
}

/** @endcond */

/**
 * See core_json.h for docs.
 */
json_status_t json_search_const(const char *buf, size_t max, const char *query,
				size_t query_length, const char **out_value,
				size_t *out_value_length,
				json_types_t *out_type)
{
	json_status_t ret;
	size_t value = 0U;

	if ((buf == NULL) || (query == NULL) || (out_value == NULL) ||
	    (out_value_length == NULL)) {
		ret = JSON_NULL_PARAMETER;
	} else if ((max == 0U) || (query_length == 0U)) {
		ret = JSON_BAD_PARAMETER;
	} else {
		ret = multi_search(buf, max, query, query_length, &value,
				   out_value_length);
	}

	if (ret == JSON_SUCCESS) {
		json_types_t t = get_type(buf[value]);

		if (t == JSON_STRING) {
			/* strip the surrounding quotes */
			value++;
			*out_value_length -= 2U;
		}

		*out_value = &buf[value];

		if (out_type != NULL) {
			*out_type = t;
		}
	}

	return ret;
}

/**
 * See core_json.h for docs.
 */
json_status_t json_search_t(char *buf, size_t max, const char *query,
			    size_t query_length, char **out_value,
			    size_t *out_value_length, json_types_t *out_type)
{
	/* MISRA Ref 11.3.1 [Pointer conversion] */
	/* More details at: https://github.com/FreeRTOS/coreJSON/blob/main/MISRA.md#rule-113 */
	/* coverity[misra_c_2012_rule_11_3_violation] */
	return json_search_const((const char *)buf, max, query, query_length,
				 (const char **)out_value, out_value_length,
				 out_type);
}

/** @cond DO_NOT_DOCUMENT */

/**
 * @brief Output the next key-value pair or value from a collection.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] start  The index at which the collection begins.
 * @param[in,out] next  The index at which to seek the next value.
 * @param[out] outKey  A pointer to receive the index of the value found.
 * @param[out] outKeyLength  A pointer to receive the length of the value found.
 * @param[out] outValue  A pointer to receive the index of the value found.
 * @param[out] outValueLength  A pointer to receive the length of the value found.
 *
 * @return #JSON_SUCCESS if a value is output;
 * #JSON_ILLEGAL_DOCUMENT if the buffer does not begin with '[' or '{';
 * #JSON_NOT_FOUND if there are no further values in the collection.
 */
static json_status_t iterate(const char *buf, size_t max, size_t *start,
			     size_t *next, size_t *out_key,
			     size_t *out_key_length, size_t *out_value,
			     size_t *out_value_length)
{
	json_status_t ret = JSON_NOT_FOUND;
	bool found = false;

	CORE_JSON_ASSERT((buf != NULL) && (max > 0U));
	CORE_JSON_ASSERT((start != NULL) && (next != NULL));
	CORE_JSON_ASSERT((out_key != NULL) && (out_key_length != NULL));
	CORE_JSON_ASSERT((out_value != NULL) && (out_value_length != NULL));

	if (*start < max) {
		switch (buf[*start]) {
		case '[':
			found = next_value(buf, next, max, out_value,
					   out_value_length);

			if (found == true) {
				*out_key = 0;
				*out_key_length = 0;
			}

			break;

		case '{':
			found = next_key_value_pair(buf, next, max, out_key,
						    out_key_length, out_value,
						    out_value_length);
			break;

		default:
			ret = JSON_ILLEGAL_DOCUMENT;
			break;
		}
	}

	if (found == true) {
		ret = JSON_SUCCESS;
		(void)skip_space_and_comma(buf, next, max);
	}

	return ret;
}

/** @endcond */

/**
 * See core_json.h for docs.
 */
json_status_t json_iterate(const char *buf, size_t max, size_t *start,
			   size_t *next, json_pair_t *out_pair)
{
	json_status_t ret;
	size_t key = 0U, key_length = 0U, value = 0U, value_length = 0U;

	if ((buf == NULL) || (start == NULL) || (next == NULL) ||
	    (out_pair == NULL)) {
		ret = JSON_NULL_PARAMETER;
	} else if ((max == 0U) || (*start >= max) || (*next > max)) {
		ret = JSON_BAD_PARAMETER;
	} else {
		skip_space(buf, start, max);

		if (*next <= *start) {
			*next = *start + 1U;
			skip_space(buf, next, max);
		}

		ret = iterate(buf, max, start, next, &key, &key_length, &value,
			      &value_length);
	}

	if (ret == JSON_SUCCESS) {
		json_types_t t = get_type(buf[value]);

		if (t == JSON_STRING) {
			/* strip the surrounding quotes */
			value++;
			value_length -= 2U;
		}

		out_pair->key = (key == 0U) ? NULL : &buf[key];
		out_pair->key_length = key_length;
		out_pair->value = &buf[value];
		out_pair->value_length = value_length;
		out_pair->json_type = t;
	}

	return ret;
}
