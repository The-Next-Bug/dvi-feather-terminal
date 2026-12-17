#include <string.h>

#include "old_record.h"
#include "record.h"
#include "settings.h"
#include "test.h"

// The old records in flash (record.h), as the import reads them.

#define SIZE 256
#define MAX (SIZE - RECORD_HEADER_SIZE)

static const record_kind_t ours = {.magic = {'G', 'F', 'X', 'T'}, .version = 1};
static uint8_t flash[RECORD_SLOTS][SIZE];
static const uint8_t *const slots[RECORD_SLOTS] = {flash[0], flash[1]};

static void test_round_trip(void) {
	const uint8_t data[3] = {7, 0, 255};
	unsigned len = 0;
	uint32_t seq = 0;
	old_record_encode(flash[0], SIZE, &ours, 0x12345678, data, sizeof data);
	const uint8_t *p = record_decode(flash[0], &ours, MAX, &len, &seq);
	CHECK(p != NULL);
	CHECK_EQ(len, 3);
	CHECK_EQ(seq, 0x12345678);
	CHECK(p && memcmp(p, data, 3) == 0);
	CHECK_EQ(flash[0][RECORD_HEADER_SIZE + 3], 0xff); // as erased
	CHECK(record_decode(flash[0], &ours, 2, &len, &seq) == NULL); // longer than it can be
	for (unsigned i = 0; i < RECORD_HEADER_SIZE + 3; ++i) { // any bit of it counts
		flash[0][i] ^= 0x10;
		CHECK(record_decode(flash[0], &ours, MAX, &len, &seq) == NULL);
		flash[0][i] ^= 0x10;
	}
}

// Another firmware's record, or another version's, is none.
static void test_kinds(void) {
	settings_t s;
	unsigned len;
	uint32_t seq;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	settings_defaults(&s);
	old_settings_encode(&s, 1, rec);
	CHECK(record_decode(rec, &ours, MAX, &len, &seq) == NULL);
	const uint8_t one = 1;
	old_record_encode(rec, sizeof rec, &ours, 1, &one, 1);
	CHECK(!settings_decode(rec, &s, &seq));
	const uint8_t *both[SETTINGS_SLOTS] = {rec, rec};
	CHECK(!settings_load(both, &s));
	record_kind_t v2 = ours;
	v2.version = 2;
	CHECK(record_decode(rec, &v2, MAX, &len, &seq) == NULL);
}

// Saved in turn; the newest valid one counts, over the sequence's wrap too.
static void test_slots(void) {
	memset(flash, 0xff, sizeof flash);
	CHECK_EQ(record_newest(slots, &ours, MAX), -1);
	uint32_t seq = 0xfffffffe;
	unsigned slot = 0;
	for (uint8_t i = 0; i < 6; ++i, ++seq, slot = 1 - slot) {
		old_record_encode(flash[slot], SIZE, &ours, seq, &i, 1);
		CHECK_EQ(record_newest(slots, &ours, MAX), (int)slot);
		CHECK_EQ(flash[slot][RECORD_HEADER_SIZE], i);
	}
	// The last write torn: the one before it.
	unsigned last = 1 - slot;
	flash[last][RECORD_HEADER_SIZE] = 0xff;
	CHECK_EQ(record_newest(slots, &ours, MAX), 1 - (int)last);
}

int main(void) {
	RUN(test_round_trip);
	RUN(test_kinds);
	RUN(test_slots);
	return tests_done();
}
