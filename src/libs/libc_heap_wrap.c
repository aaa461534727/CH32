/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * Redirect libc allocation APIs to FreeRTOS heap.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "FreeRTOS.h"

struct wrap_hdr {
	size_t size;
};

static void *wrap_alloc(size_t size)
{
	struct wrap_hdr *h;
	size_t total;

	if (size == 0) {
		size = 1;
	}

	if (size > (SIZE_MAX - sizeof(*h))) {
		return NULL;
	}

	total = sizeof(*h) + size;
	h = (struct wrap_hdr *)pvPortMalloc(total);
	if (!h) {
		return NULL;
	}
	h->size = size;
	return (void *)(h + 1);
}

static void wrap_free(void *ptr)
{
	struct wrap_hdr *h;

	if (!ptr) {
		return;
	}
	h = ((struct wrap_hdr *)ptr) - 1;
	vPortFree((void *)h);
}

static size_t wrap_size(void *ptr)
{
	struct wrap_hdr *h = ((struct wrap_hdr *)ptr) - 1;
	return h->size;
}

void *__wrap_malloc(size_t size)
{
	return wrap_alloc(size);
}

void __wrap_free(void *ptr)
{
	wrap_free(ptr);
}

void *__wrap_calloc(size_t nmemb, size_t size)
{
	void *p;
	size_t total;

	if (nmemb == 0 || size == 0) {
		return wrap_alloc(1);
	}
	if (nmemb > (SIZE_MAX / size)) {
		return NULL;
	}
	total = nmemb * size;
	p = wrap_alloc(total);
	if (p) {
		memset(p, 0, total);
	}
	return p;
}

void *__wrap_realloc(void *ptr, size_t size)
{
	void *nptr;
	size_t old_size;
	size_t copy_len;

	if (!ptr) {
		return wrap_alloc(size);
	}
	if (size == 0) {
		wrap_free(ptr);
		return NULL;
	}

	old_size = wrap_size(ptr);
	nptr = wrap_alloc(size);
	if (!nptr) {
		return NULL;
	}

	copy_len = old_size < size ? old_size : size;
	memcpy(nptr, ptr, copy_len);
	wrap_free(ptr);
	return nptr;
}

/* newlib reentrant allocators */
void *__wrap__malloc_r(void *reent, size_t size)
{
	(void)reent;
	return __wrap_malloc(size);
}

void __wrap__free_r(void *reent, void *ptr)
{
	(void)reent;
	__wrap_free(ptr);
}

void *__wrap__calloc_r(void *reent, size_t nmemb, size_t size)
{
	(void)reent;
	return __wrap_calloc(nmemb, size);
}

void *__wrap__realloc_r(void *reent, void *ptr, size_t size)
{
	(void)reent;
	return __wrap_realloc(ptr, size);
}

