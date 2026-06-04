#include "wireguard-platform.h"

#include <stdlib.h>
#include "crypto.h"
#include "lwip/sys.h"
#ifdef CONFIG_DRIVER_RTC
#include "rtc.h"
#endif

// This file contains a sample Wireguard platform integration

// DO NOT USE THIS FUNCTION - IMPLEMENT A BETTER RANDOM BYTE GENERATOR IN YOUR IMPLEMENTATION
void wireguard_random_bytes(void *bytes, size_t size) {
	int x;
	uint8_t *out = (uint8_t *)bytes;
	for (x=0; x < size; x++) {
		out[x] = rand() % 0xFF;
	}
}

uint32_t wireguard_sys_now() {
	// Default to the LwIP system time
	return sys_now();
}

// WireGuard handshakes rely on a monotonically increasing TAI64N timestamp.
// Use RTC epoch seconds when available; otherwise fallback to a high epoch base
// plus uptime to avoid replay rejection by peers that have seen newer timestamps.
void wireguard_tai64n_now(uint8_t *output) {
	// See https://cr.yp.to/libtai/tai64.html
	// 64 bit seconds from 1970 = 8 bytes
	// 32 bit nano seconds from current second

	uint64_t millis = sys_now();
	uint64_t unix_seconds;

#ifdef CONFIG_DRIVER_RTC
	time_t rtc_now = rtc_get_time();
	if (rtc_now > 1700000000) {
		unix_seconds = (uint64_t)rtc_now;
	} else {
		unix_seconds = 1893456000ULL + (millis / 1000ULL); // 2030-01-01 fallback
	}
#else
	unix_seconds = 1893456000ULL + (millis / 1000ULL); // 2030-01-01 fallback
#endif

	// Split into seconds offset + nanos
	uint64_t seconds = 0x400000000000000aULL + unix_seconds;
	uint32_t nanos = (millis % 1000) * 1000;
	U64TO8_BIG(output + 0, seconds);
	U32TO8_BIG(output + 8, nanos);
}

bool wireguard_is_under_load() {
	return false;
}

