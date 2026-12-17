#ifndef RECORD_H
#define RECORD_H

// The old settings records in flash (bd o62.12.2): a few bytes of a
// program's own (the payload) with a magic, a version, a sequence number and
// a CRC, saved by releases up to v0.20.3 in RECORD_SLOTS flash sectors in
// turn. The terminal's (settings.c's DVTS, with text blocks of their own
// after it) and the TRS-80's (system.h's system_record_t) are read once, for
// a board upgrading from such a release; nothing writes them any more (the
// settings store, settings_store.h, has replaced them). Portable C,
// host-tested.
//
// Layout: magic, version, the payload's length, two zero bytes, the
// sequence number, CRC-32 of those 12 bytes and the payload, the payload.
// Payloads only grew: a longer one than the reader knows is cut, a shorter
// one leaves the rest at its defaults.

#include <stdbool.h>
#include <stdint.h>

#define RECORD_SLOTS 2
#define RECORD_HEADER_SIZE 16

typedef struct {
	char magic[4]; // whose it is
	uint8_t version;
} record_kind_t;

// rec's payload (*len bytes, at most max), or NULL if it is no valid record
// of this kind.
const uint8_t *record_decode(const uint8_t *rec, const record_kind_t *kind, unsigned max, unsigned *len,
	uint32_t *seq);

// The slot with the newest valid record, or -1.
int record_newest(const uint8_t *const slots[RECORD_SLOTS], const record_kind_t *kind, unsigned max);

#endif
