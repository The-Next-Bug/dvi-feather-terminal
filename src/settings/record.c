#include "record.h"

#include <stddef.h>
#include <string.h>

#include "crc32.h"

#define CRC_OFFSET 12

static uint32_t get32(const uint8_t *p) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static uint32_t record_crc(const uint8_t *rec, unsigned len) {
	return crc32_update(crc32_update(0, rec, CRC_OFFSET), rec + RECORD_HEADER_SIZE, len);
}

void record_encode(uint8_t *rec, unsigned size, const record_kind_t *kind, uint32_t seq, const void *payload,
	uint8_t len) {
	memset(rec, 0xff, size);
	memcpy(rec, kind->magic, 4);
	rec[4] = kind->version;
	rec[5] = len;
	rec[6] = rec[7] = 0;
	put32(rec + 8, seq);
	memcpy(rec + RECORD_HEADER_SIZE, payload, len);
	put32(rec + CRC_OFFSET, record_crc(rec, len));
}

const uint8_t *record_decode(const uint8_t *rec, const record_kind_t *kind, unsigned max, unsigned *len,
	uint32_t *seq) {
	unsigned n = rec[5];
	if (memcmp(rec, kind->magic, 4) != 0 || rec[4] != kind->version || n > max ||
		get32(rec + CRC_OFFSET) != record_crc(rec, n)) {
		return NULL;
	}
	*len = n;
	*seq = get32(rec + 8);
	return rec + RECORD_HEADER_SIZE;
}

int record_newest(const uint8_t *const slots[RECORD_SLOTS], const record_kind_t *kind, unsigned max,
	record_target_t *next) {
	int newest = -1;
	uint32_t newest_seq = 0;
	for (unsigned i = 0; i < RECORD_SLOTS; ++i) {
		unsigned len;
		uint32_t seq;
		// Sequence numbers are compared modulo 2^32, so they may wrap.
		if (record_decode(slots[i], kind, max, &len, &seq) && (newest < 0 || (int32_t)(seq - newest_seq) > 0)) {
			newest = (int)i;
			newest_seq = seq;
		}
	}
	next->slot = newest < 0 ? 0 : ((unsigned)newest + 1) % RECORD_SLOTS;
	next->seq = newest < 0 ? 1 : newest_seq + 1;
	return newest;
}
