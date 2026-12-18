#ifndef IPV4_H
#define IPV4_H

// IPv4 addresses as text and 4 bytes, for the WiFi modem's static
// addressing (bd xir.17.8): the WiFi network page's fields, the settings, and
// what Zimodem's ATI9 reports. Portable C, host-tested (test_modem).

#include <stdbool.h>
#include <stdint.h>

#define IPV4_TEXT_MAX 15 // "255.255.255.255"

// "a.b.c.d": four decimal numbers 0-255 of 1-3 digits, nothing else.
bool ipv4_parse(const char *text, uint8_t out[4]);

// out holds IPV4_TEXT_MAX + 1 bytes.
void ipv4_format(const uint8_t a[4], char out[IPV4_TEXT_MAX + 1]);

bool ipv4_is_zero(const uint8_t a[4]);

// What is wrong with a static set-up (address, mask, gateway, DNS server),
// or NULL: the mask's ones contiguous and not 0 or /32, the address a host
// on its subnet (not the network's or the broadcast address), the gateway
// on the same subnet (and not the address), the DNS server set.
const char *ipv4_static_problem(const uint8_t ip[4], const uint8_t mask[4], const uint8_t gateway[4],
	const uint8_t dns[4]);

#endif
