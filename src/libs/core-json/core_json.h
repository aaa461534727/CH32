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
 * @file core_json.h
 * @brief Include this header file to use coreJSON in your application.
 */

#ifndef CORE_JSON_H_
#define CORE_JSON_H_

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

/* *INDENT-OFF* */
#ifdef __cplusplus
extern "C" {
#endif
/* *INDENT-ON* */

/**
 *  @brief By default, has the stand behavior of assert() for
 *  parameter checking. To swap out the assert(), define this
 *  macro with the desired behavior.  */
#ifndef CORE_JSON_ASSERT
#define CORE_JSON_ASSERT(expr) assert(expr)
#endif

/**
 * @ingroup json_enum_types
 * @brief Return codes from coreJSON library functions.
 */
typedef enum {
	JSON_PARTIAL =
		0, /**< @brief JSON document is valid so far but incomplete. */
	JSON_SUCCESS, /**< @brief JSON document is valid and complete. */
	JSON_ILLEGAL_DOCUMENT, /**< @brief JSON document is invalid or malformed. */
	JSON_MAX_DEPTH_EXCEEDED, /**< @brief JSON document has nesting that exceeds JSON_MAX_DEPTH. */
	JSON_NOT_FOUND, /**< @brief Query key could not be found in the JSON document. */
	JSON_NULL_PARAMETER, /**< @brief Pointer parameter passed to a function is NULL. */
	JSON_BAD_PARAMETER /**< @brief Query key is empty, or any subpart is empty, or max is 0. */
} json_status_t;

/**
 * @brief Parse a buffer to determine if it contains a valid JSON document.
 *
 * @param[in] buf  The buffer to parse.
 * @param[in] max  The size of the buffer.
 *
 * @note The maximum nesting depth may be specified by defining the macro
 * JSON_MAX_DEPTH.  The default is 32 of sizeof(char).
 *
 * @note By default, a valid JSON document may contain a single element
 * (e.g., string, boolean, number).  To require that a valid document
 * contain an object or array, define JSON_VALIDATE_COLLECTIONS_ONLY.
 *
 * @return #JSON_SUCCESS if the buffer contents are valid JSON;
 * #JSON_NULL_PARAMETER if buf is NULL;
 * #JSON_BAD_PARAMETER if max is 0;
 * #JSON_ILLEGAL_DOCUMENT if the buffer contents are NOT valid JSON;
 * #JSON_MAX_DEPTH_EXCEEDED if object and array nesting exceeds a threshold;
 * #JSON_PARTIAL if the buffer contents are potentially valid but incomplete.
 *
 * <b>Example</b>
 * @code{c}
 *	 // Variables used in this example.
 *	 json_status_t result;
 *	 char buffer[] = "{\"foo\":\"abc\",\"bar\":{\"foo\":\"xyz\"}}";
 *	 size_t bufferLength = sizeof( buffer ) - 1;
 *
 *	 result = json_validate( buffer, bufferLength );
 *
 *	 // JSON document is valid.
 *	 assert( result == JSON_SUCCESS );
 * @endcode
 */
/* @[declare_json_validate] */
json_status_t json_validate(const char *buf, size_t max);
/* @[declare_json_validate] */

/**
 * @brief Find a key or array index in a JSON document and output the
 * pointer @p out_value to its value.
 *
 * Any value may also be an object or an array to a maximum depth.  A search
 * may descend through nested objects or arrays when the query contains matching
 * key strings or array indexes joined by a separator.
 *
 * For example, if the provided buffer contains <code>{"foo":"abc","bar":{"foo":"xyz"}}</code>,
 * then a search for 'foo' would output <code>abc</code>, 'bar' would output
 * <code>{"foo":"xyz"}</code>, and a search for 'bar.foo' would output
 * <code>xyz</code>.
 *
 * If the provided buffer contains <code>[123,456,{"foo":"abc","bar":[88,99]}]</code>,
 * then a search for '[1]' would output <code>456</code>, '[2].foo' would output
 * <code>abc</code>, and '[2].bar[0]' would output <code>88</code>.
 *
 * On success, the pointer @p out_value points to a location in buf.  No null
 * termination is done for the value.  For valid JSON it is safe to place
 * a null character at the end of the value, so long as the character
 * replaced is put back before running another search.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] query  The object keys and array indexes to search for.
 * @param[in] query_length  Length of the key.
 * @param[out] out_value  A pointer to receive the address of the value found.
 * @param[out] out_value_length  A pointer to receive the length of the value found.
 *
 * @note The maximum nesting depth may be specified by defining the macro
 * JSON_MAX_DEPTH.  The default is 32 of sizeof(char).
 *
 * @note json_search() performs validation, but stops upon finding a matching
 * key and its value. To validate the entire JSON document, use json_validate().
 *
 * @return #JSON_SUCCESS if the query is matched and the value output;
 * #JSON_NULL_PARAMETER if any pointer parameters are NULL;
 * #JSON_BAD_PARAMETER if the query is empty, or the portion after a separator is empty,
 * or max is 0, or an index is too large to convert to a signed 32-bit integer;
 * #JSON_NOT_FOUND if the query has no match.
 *
 * <b>Example</b>
 * @code{c}
 *	 // Variables used in this example.
 *	 json_status_t result;
 *	 char buffer[] = "{\"foo\":\"abc\",\"bar\":{\"foo\":\"xyz\"}}";
 *	 size_t bufferLength = sizeof( buffer ) - 1;
 *	 char query[] = "bar.foo";
 *	 size_t queryLength = sizeof( query ) - 1;
 *	 char * value;
 *	 size_t valueLength;
 *
 *	 // Calling json_validate() is not necessary if the document is guaranteed to be valid.
 *	 result = json_validate( buffer, bufferLength );
 *
 *	 if( result == JSON_SUCCESS )
 *	 {
 *		 result = json_search( buffer, bufferLength, query, queryLength,
 *							   &value, &valueLength );
 *	 }
 *
 *	 if( result == JSON_SUCCESS )
 *	 {
 *		 // The pointer "value" will point to a location in the "buffer".
 *		 char save = value[ valueLength ];
 *		 // After saving the character, set it to a null byte for printing.
 *		 value[ valueLength ] = '\0';
 *		 // "Found: bar.foo -> xyz" will be printed.
 *		 printf( "Found: %s -> %s\n", query, value );
 *		 // Restore the original character.
 *		 value[ valueLength ] = save;
 *	 }
 * @endcode
 *
 * @note The maximum index value is ~2 billion ( 2^31 - 9 ).
 */
/* @[declare_json_search] */
#define json_search(buf, max, query, query_length, out_value,   \
		    out_value_length)                           \
	json_search_t(buf, max, query, query_length, out_value, \
		      out_value_length, NULL)
/* @[declare_json_search] */

/**
 * @brief The largest value usable as an array index in a query
 * for json_search(), ~2 billion.
 */
#define MAX_INDEX_VALUE (0x7FFFFFF7) /* 2^31 - 9 */

/**
 * @ingroup json_enum_types
 * @brief Value types from the JSON standard.
 */
typedef enum {
	JSON_INVALID = 0, /**< @brief Not a valid JSON type. */
	JSON_STRING, /**< @brief A quote delimited sequence of Unicode characters. */
	JSON_NUMBER, /**< @brief A rational number. */
	JSON_TRUE, /**< @brief The literal value true. */
	JSON_FALSE, /**< @brief The literal value false. */
	JSON_NULL, /**< @brief The literal value null. */
	JSON_OBJECT, /**< @brief A collection of zero or more key-value pairs. */
	JSON_ARRAY /**< @brief A collection of zero or more values. */
} json_types_t;

/**
 * @brief Same as json_search(), but also outputs a type for the value found
 *
 * See @ref json_search for documentation of common behavior.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] query  The object keys and array indexes to search for.
 * @param[in] query_length  Length of the key.
 * @param[out] out_value  A pointer to receive the address of the value found.
 * @param[out] out_value_length  A pointer to receive the length of the value found.
 * @param[out] out_type  An enum indicating the JSON-specific type of the value.
 */
/* @[declare_json_searcht] */
json_status_t json_search_t(char *buf, size_t max, const char *query,
			    size_t query_length, char **out_value,
			    size_t *out_value_length, json_types_t *out_type);
/* @[declare_json_searcht] */

/**
 * @brief Same as json_search_t(), but with const qualified buf and out_value arguments.
 *
 * See @ref json_search for documentation of common behavior.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in] query  The object keys and array indexes to search for.
 * @param[in] query_length  Length of the key.
 * @param[out] out_value  A pointer to receive the address of the value found.
 * @param[out] out_value_length  A pointer to receive the length of the value found.
 * @param[out] out_type  An enum indicating the JSON-specific type of the value.
 */
/* @[declare_json_searchconst] */
json_status_t json_search_const(const char *buf, size_t max, const char *query,
				size_t query_length, const char **out_value,
				size_t *out_value_length,
				json_types_t *out_type);
/* @[declare_json_searchconst] */

/**
 * @ingroup json_struct_types
 * @brief Structure to represent a key-value pair.
 */
typedef struct {
	const char
		*key; /**< @brief Pointer to the code point sequence for key. */
	size_t key_length; /**< @brief Length of the code point sequence for key. */
	const char *
		value; /**< @brief Pointer to the code point sequence for value. */
	size_t value_length; /**< @brief Length of the code point sequence for value. */
	json_types_t json_type; /**< @brief JSON-specific type of the value. */
} json_pair_t;

/**
 * @brief Output the next key-value pair or value from a collection.
 *
 * This function may be used in a loop to output each key-value pair from an object,
 * or each value from an array.  For the first invocation, the integers pointed to by
 * start and next should be initialized to 0.  These will be updated by the function.
 * If another key-value pair or value is present, the output structure is populated
 * and #JSON_SUCCESS is returned; otherwise the structure is unchanged and #JSON_NOT_FOUND
 * is returned.
 *
 * @param[in] buf  The buffer to search.
 * @param[in] max  size of the buffer.
 * @param[in,out] start  The index at which the collection begins.
 * @param[in,out] next  The index at which to seek the next value.
 * @param[out] out_pair  A pointer to receive the next key-value pair.
 *
 * @note This function expects a valid JSON document; run json_validate() first.
 *
 * @note For an object, the out_pair structure will reference a key and its value.
 * For an array, only the value will be referenced (i.e., out_pair.key will be NULL).
 *
 * @return #JSON_SUCCESS if a value is output;
 * #JSON_ILLEGAL_DOCUMENT if the buffer does not contain a collection;
 * #JSON_NOT_FOUND if there are no further values in the collection.
 *
 * <b>Example</b>
 * @code{c}
 *	 // Variables used in this example.
 *	 static char * json_types[] =
 *	 {
 *		 "invalid",
 *		 "string",
 *		 "number",
 *		 "true",
 *		 "false",
 *		 "null",
 *		 "object",
 *		 "array"
 *	 };
 *
 *	 void show( const char * json,
 *				size_t length )
 *	 {
 *		 size_t start = 0, next = 0;
 *		 json_pair_t pair = { 0 };
 *		 json_status_t result;
 *
 *		 result = json_validate( json, length );
 *		 if( result == JSON_SUCCESS )
 *		 {
 *			 result = json_iterate( json, length, &start, &next, &pair );
 *		 }
 *
 *		 while( result == JSON_SUCCESS )
 *		 {
 *			 if( pair.key != NULL )
 *			 {
 *				 printf( "key: %.*s\t", ( int ) pair.key_length, pair.key );
 *			 }
 *
 *			 printf( "value: (%s) %.*s\n", json_types[ pair.json_type ],
 *					 ( int ) pair.value_length, pair.value );
 *
 *			 result = json_iterate( json, length, &start, &next, &pair );
 *		 }
 *	 }
 * @endcode
 */
/* @[declare_json_iterate] */
json_status_t json_iterate(const char *buf, size_t max, size_t *start,
			   size_t *next, json_pair_t *out_pair);
/* @[declare_json_iterate] */

/* *INDENT-OFF* */
#ifdef __cplusplus
}
#endif
/* *INDENT-ON* */

#endif /* ifndef CORE_JSON_H_ */
