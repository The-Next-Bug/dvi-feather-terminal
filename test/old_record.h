#ifndef OLD_RECORD_H
#define OLD_RECORD_H

// The old settings records as releases up to v0.20.3 wrote them (record.h,
// settings.h's DVTS record), for the tests of their import: the firmware only
// reads them now (bd o62.12.2), so the writing is the tests' own.

#include <stdint.h>

#include "record.h"
#include "settings.h"

// Write a record of len payload bytes to rec (size bytes: the rest filled
// with 0xff, as erased flash).
void old_record_encode(uint8_t *rec, unsigned size, const record_kind_t *kind, uint32_t seq, const void *payload,
	uint8_t len);

// The terminal's record of s, number seq, into out.
void old_settings_encode(const settings_t *s, uint32_t seq, uint8_t out[SETTINGS_RECORD_SIZE]);

#endif
