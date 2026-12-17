// The old records' writing, as settings.c and record.c had it before bd
// o62.12.2 (old_record.h).
#include "old_record.h"

#include <string.h>

#include "crc32.h"

#define CRC_OFFSET 12

static const record_kind_t settings_kind = {.magic = {'D', 'V', 'T', 'S'}, .version = 1};

static void put32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

void old_record_encode(uint8_t *rec, unsigned size, const record_kind_t *kind, uint32_t seq, const void *payload,
	uint8_t len) {
	memset(rec, 0xff, size);
	memcpy(rec, kind->magic, 4);
	rec[4] = kind->version;
	rec[5] = len;
	rec[6] = rec[7] = 0;
	put32(rec + 8, seq);
	memcpy(rec + RECORD_HEADER_SIZE, payload, len);
	put32(rec + CRC_OFFSET, crc32_update(crc32_update(0, rec, CRC_OFFSET), rec + RECORD_HEADER_SIZE, len));
}

void old_settings_encode(const settings_t *s, uint32_t seq, uint8_t out[SETTINGS_RECORD_SIZE]) {
	old_record_encode(out, SETTINGS_RECORD_SIZE, &settings_kind, seq, s, SETTINGS_FIELDS);
	uint8_t *t = out + SETTINGS_TEXT_OFFSET;
	size_t len = 0;
	while (len < SETTINGS_TARGET_MAX && s->printer_target[len]) {
		++len;
	}
	t[0] = 'T';
	t[1] = (uint8_t)len;
	memcpy(t + 6, s->printer_target, len);
	put32(t + 2, crc32_update(0, t + 6, len));
	uint8_t *u = out + SETTINGS_TEXT2_OFFSET;
	size_t type_len = strnlen(s->telnet_type, SETTINGS_TYPE_MAX);
	size_t host_len = strnlen(s->telnet_host, SETTINGS_HOST_MAX);
	u[0] = 'U';
	u[1] = (uint8_t)(type_len + 1 + host_len);
	memcpy(u + 6, s->telnet_type, type_len);
	u[6 + type_len] = '\0';
	memcpy(u + 7 + type_len, s->telnet_host, host_len);
	put32(u + 2, crc32_update(0, u + 6, u[1]));
#if WIFI_MODEM
	// NUL-separated: the SSID, the password, the SSH user and password.
	uint8_t *n = out + SETTINGS_NET_OFFSET;
	const char *parts[] = {s->wifi_ssid, s->wifi_password, s->ssh_user, s->ssh_password};
	const size_t maxes[] = {SETTINGS_SSID_MAX, SETTINGS_PASSWORD_MAX, SETTINGS_SSH_USER_MAX,
		SETTINGS_SSH_PASSWORD_MAX};
	size_t net_len = 0;
	for (size_t i = 0; i < 4; ++i) {
		size_t part = strnlen(parts[i], maxes[i]);
		if (i) {
			n[6 + net_len++] = '\0';
		}
		memcpy(n + 6 + net_len, parts[i], part);
		net_len += part;
	}
	n[0] = 'N';
	n[1] = (uint8_t)net_len;
	put32(n + 2, crc32_update(0, n + 6, net_len));
	uint8_t *a = out + SETTINGS_ADDR_OFFSET;
	a[0] = 'A';
	a[5] = s->wifi_addressing;
	memcpy(a + 6, s->wifi_address, sizeof s->wifi_address);
	put32(a + 1, crc32_update(0, a + 5, SETTINGS_ADDR_SIZE - 5));
#endif
}
