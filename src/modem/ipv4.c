#include "ipv4.h"

#include <stddef.h>
#include <stdio.h>

bool ipv4_parse(const char *text, uint8_t out[4]) {
	const char *p = text;
	for (int i = 0; i < 4; ++i) {
		unsigned v = 0, digits = 0;
		while (*p >= '0' && *p <= '9') {
			if (++digits > 3) {
				return false;
			}
			v = v * 10 + (unsigned)(*p++ - '0');
		}
		if (!digits || v > 255 || *p != (i < 3 ? '.' : '\0')) {
			return false;
		}
		out[i] = (uint8_t)v;
		++p;
	}
	return true;
}

void ipv4_format(const uint8_t a[4], char out[IPV4_TEXT_MAX + 1]) {
	snprintf(out, IPV4_TEXT_MAX + 1, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
}

bool ipv4_is_zero(const uint8_t a[4]) {
	return !(a[0] | a[1] | a[2] | a[3]);
}

static uint32_t to_u32(const uint8_t a[4]) {
	return (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
}

const char *ipv4_static_problem(const uint8_t ip[4], const uint8_t mask[4], const uint8_t gateway[4],
	const uint8_t dns[4]) {
	uint32_t m = to_u32(mask), a = to_u32(ip), g = to_u32(gateway);
	// Contiguous: the ones, then the zeros; ~m + 1 a power of two.
	if (m == 0 || m == 0xffffffffu || ((~m + 1) & ~m) != 0) {
		return "The subnet mask is not one (255.255.255.0, say)";
	}
	if ((a & ~m) == 0 || (a & ~m) == ~m) {
		return "The address is its subnet's own or broadcast address";
	}
	if ((g & m) != (a & m) || (g & ~m) == 0 || (g & ~m) == ~m || g == a) {
		return "The gateway is not another host on the address's subnet";
	}
	if (ipv4_is_zero(dns)) {
		return "The DNS server is not set";
	}
	return NULL;
}
