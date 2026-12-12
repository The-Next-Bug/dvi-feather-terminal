#ifndef RECORD_H
#define RECORD_H

// A record in flash that survives a torn write: a few bytes of a program's
// own (the payload) with a magic, a version, a sequence number and a CRC,
// saved in RECORD_SLOTS flash sectors in turn, the newest valid one read.
// The terminal's settings (settings.c) are one, with text blocks of their
// own after it; a guest program keeps its own kind in its own sectors
// (system.h's system_record_t, bd c0e.2). Portable C, host-tested.
//
// Layout: magic, version, the payload's length, two zero bytes, the
// sequence number, CRC-32 of those 12 bytes and the payload, the payload.
// Payloads only grow: a longer one than the reader knows is cut, a shorter
// one leaves the rest at its defaults.

#include <stdbool.h>
#include <stdint.h>

#define RECORD_SLOTS 2
#define RECORD_HEADER_SIZE 16

typedef struct {
	char magic[4]; // whose it is
	uint8_t version;
} record_kind_t;

// Where the next save goes and with which sequence number.
typedef struct {
	unsigned slot;
	uint32_t seq;
} record_target_t;

// Write a record of len payload bytes to rec (size bytes: the rest filled
// with 0xff, as erased flash).
void record_encode(uint8_t *rec, unsigned size, const record_kind_t *kind, uint32_t seq, const void *payload,
	uint8_t len);

// rec's payload (*len bytes, at most max), or NULL if it is no valid record
// of this kind.
const uint8_t *record_decode(const uint8_t *rec, const record_kind_t *kind, unsigned max, unsigned *len,
	uint32_t *seq);

// The slot with the newest valid record, or -1; *next says where the next
// save goes.
int record_newest(const uint8_t *const slots[RECORD_SLOTS], const record_kind_t *kind, unsigned max,
	record_target_t *next);

#endif
