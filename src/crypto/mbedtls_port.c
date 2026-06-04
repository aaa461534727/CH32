#include "FreeRTOS.h"
#include "mbedtls/platform.h"
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "ch32v30x_rng.h"

void *mbedtls_port_calloc(size_t nmemb, size_t size)
{
	size_t total = nmemb * size;
	void *ptr = pvPortMalloc(total);
	if (ptr) {
		memset(ptr, 0, total);
	} else {
		printf("mbedtls calloc failed: nmemb=%u size=%u total=%u free=%u min=%u\n",
		       (unsigned)nmemb, (unsigned)size, (unsigned)total,
		       (unsigned)xPortGetFreeHeapSize(),
		       (unsigned)xPortGetMinimumEverFreeHeapSize());
	}
	return ptr;
}

void mbedtls_port_free(void *ptr)
{
	vPortFree(ptr);
}

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len,
			  size_t *olen)
{
	size_t i;
	uint32_t val;
	(void)data;

	for (i = 0; i < len; i += 4) {
		// Wait for data ready
		while (RNG_GetFlagStatus(RNG_FLAG_DRDY) == RESET)
			;
		val = RNG_GetRandomNumber();
		size_t copy_len = (len - i) >= 4 ? 4 : (len - i);
		memcpy(output + i, &val, copy_len);
	}
	*olen = len;
	return 0;
}
