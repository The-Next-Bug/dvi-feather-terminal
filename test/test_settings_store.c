// The settings store (src/settings/settings_store.h, bd o62.7.1;
// docs/agents/settings-flash.md): the DVTB record, its items, the slots.
#include "test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "crc32.h"
#include "dvt_macros.h"
#include "settings_store.h"

// ---- made-up sections: a display, a line, two machines'

typedef struct {
	uint8_t mode, colors, status;
} display_t;

typedef struct {
	uint8_t baud;
	char target[13]; // a text of 12
	uint8_t address[4];
} line_t;

typedef struct {
	uint8_t speed;
} machine_t;

static display_t display;
static line_t line;
static machine_t trs80, cpm;

static const uint8_t modes[] = {1, 0, 3, 4};
static const uint8_t hues[] = {0, 1, 2, 3};
static const uint8_t onoff[] = {1, 0};
static const uint8_t speeds[] = {2, 4, 8};

static const settings_store_field_t display_fields[] = {
	// Not in the order of their keys: they are written in it.
	{.key = 0x05, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(display_t, status), .values = onoff, .n_values = 2},
	{.key = 0x01, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(display_t, mode), .values = modes, .n_values = 4},
	{.key = 0x02, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(display_t, colors), .values = hues, .n_values = 4},
};
static const settings_store_field_t line_fields[] = {
	{.key = 0x02, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(line_t, baud)},
	{.key = 0x12, .kind = SETTINGS_KIND_TEXT, .max = 12, .offset = offsetof(line_t, target)},
	{.key = 0x23, .kind = SETTINGS_KIND_ADDRESS, .offset = offsetof(line_t, address)},
};
static const settings_store_field_t machine_fields[] = {
	{.key = 0x02, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(machine_t, speed), .values = speeds, .n_values = 3},
};

static void display_defaults(void *d) {
	*(display_t *)d = (display_t){.mode = 1, .colors = 0, .status = 1};
}

static void line_defaults(void *d) {
	*(line_t *)d = (line_t){.baud = 8, .target = "pr:631", .address = {192, 168, 1, 10}};
}

static void machine_defaults(void *d) {
	*(machine_t *)d = (machine_t){.speed = 4};
}

#define DISPLAY {SETTINGS_SECTION_DISPLAY, display_fields, COUNT(display_fields), &display, display_defaults}
#define LINE {SETTINGS_SECTION_LINE, line_fields, COUNT(line_fields), &line, line_defaults}

static const settings_section_t trs80_sections[] = {
	DISPLAY, LINE,
	{SETTINGS_SECTION_MACHINE(MACHINE_TAG_TRS80_M4), machine_fields, COUNT(machine_fields), &trs80, machine_defaults},
};
static const settings_section_t cpm_sections[] = {
	DISPLAY, LINE,
	{SETTINGS_SECTION_MACHINE(MACHINE_TAG_Z80_CPM), machine_fields, COUNT(machine_fields), &cpm, machine_defaults},
};
static const settings_schema_t trs80_schema = {trs80_sections, COUNT(trs80_sections)};
static const settings_schema_t cpm_schema = {cpm_sections, COUNT(cpm_sections)};

// ---- two slots in RAM

static uint8_t flash[SETTINGS_STORE_SLOTS][SETTINGS_RECORD_MAX];
static unsigned writes;
static bool write_breaks; // the flash does not take it

static const uint8_t *slot_read(void *ctx, unsigned slot) {
	(void)ctx;
	return flash[slot];
}

static bool slot_write(void *ctx, unsigned slot, const uint8_t *rec) {
	(void)ctx;
	++writes;
	memcpy(flash[slot], rec, SETTINGS_RECORD_MAX);
	if (write_breaks) {
		flash[slot][SETTINGS_HEADER_SIZE + 6] ^= 1; // in the body: as a torn write leaves it
	}
	return true; // the store reads it back itself
}

static const settings_slots_t slots = {.read = slot_read, .write = slot_write};

static void erase(void) {
	memset(flash, 0xff, sizeof flash);
	writes = 0;
	write_breaks = false;
}

// A record of body (len bytes) at sequence seq into rec.
static void make(uint8_t *rec, uint32_t seq, const uint8_t *body, unsigned len) {
	memset(rec, 0xff, SETTINGS_RECORD_MAX);
	memcpy(rec, "DVTB", 4);
	rec[4] = 1;
	rec[5] = 0;
	rec[6] = (uint8_t)len;
	rec[7] = (uint8_t)(len >> 8);
	for (unsigned i = 0; i < 4; ++i) {
		rec[8 + i] = (uint8_t)(seq >> (8 * i));
	}
	memcpy(rec + SETTINGS_HEADER_SIZE, body, len);
	uint32_t crc = crc32_update(crc32_update(0, rec, 12), rec + SETTINGS_HEADER_SIZE, len);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> (8 * i));
	}
}

static bool valid(const uint8_t *rec) {
	uint32_t seq;
	const uint8_t *body;
	unsigned len;
	return settings_store_valid(rec, &seq, &body, &len);
}

// ---- the tests

// Written, read back the same; the bytes as the format has them.
static void test_store_round_trip(void) {
	erase();
	display = (display_t){.mode = 3, .colors = 2, .status = 0};
	line = (line_t){.baud = 12, .target = "ipp://p:631", .address = {10, 0, 0, 7}};
	trs80 = (machine_t){.speed = 8};
	CHECK(settings_store_save(&trs80_schema, &slots));
	CHECK_EQ(writes, 1u);
	const uint8_t *r = flash[0];
	CHECK(memcmp(r, "DVTB\x01\x00", 6) == 0);
	CHECK_EQ(r[8], 1); // the first sequence number
	const uint8_t want_display[] = {
		0x01, 0x80, 15, 0, // DISPLAY, 3 fields
		0x01, 0, 1, 0, 3,  // by key
		0x02, 0, 1, 0, 2,
		0x05, 0, 1, 0, 0,
	};
	CHECK(memcmp(r + SETTINGS_HEADER_SIZE, want_display, sizeof want_display) == 0);
	const uint8_t *l = r + SETTINGS_HEADER_SIZE + sizeof want_display;
	CHECK_EQ(l[0], 0x04);
	CHECK_EQ(l[1], 0x80);
	CHECK_EQ(l[2], 5 + 4 + 11 + 8); // baud, target (no padding), address
	CHECK(memcmp(l + 4 + 5, "\x12\x00\x0b\x00ipp://p:631", 15) == 0);
	const uint8_t *m = l + 4 + l[2];
	CHECK(memcmp(m, "\x02\xc0\x05\x00\x02\x00\x01\x00\x08", 9) == 0);
	CHECK_EQ(r[6], sizeof want_display + 4 + l[2] + 9);
	CHECK_EQ(r[SETTINGS_HEADER_SIZE + r[6]], 0xff); // erased after it

	display = (display_t){0};
	line = (line_t){0};
	trs80 = (machine_t){0};
	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 3);
	CHECK_EQ(display.colors, 2);
	CHECK_EQ(display.status, 0);
	CHECK_EQ(line.baud, 12);
	CHECK(strcmp(line.target, "ipp://p:631") == 0);
	CHECK(memcmp(line.address, "\x0a\x00\x00\x07", 4) == 0);
	CHECK_EQ(trs80.speed, 8);

	// Saved again: the other slot, one more
	display.mode = 0;
	CHECK(settings_store_save(&trs80_schema, &slots));
	CHECK_EQ(flash[1][8], 2);
	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 0);
	CHECK(settings_store_save(&trs80_schema, &slots));
	CHECK_EQ(flash[0][8], 3);
}

// Another machine's section is skipped, and dropped on save; the platform's
// are kept.
static void test_store_other_machine(void) {
	erase();
	display = (display_t){.mode = 4, .colors = 1, .status = 1};
	line_defaults(&line);
	cpm.speed = 2;
	CHECK(settings_store_save(&cpm_schema, &slots));
	trs80.speed = 8;
	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 4);
	CHECK_EQ(trs80.speed, 4); // its default: the record has none of its own
	cpm.speed = 8;
	CHECK(settings_store_load(&cpm_schema, &slots));
	CHECK_EQ(cpm.speed, 2);

	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK(settings_store_save(&trs80_schema, &slots));
	cpm.speed = 8;
	CHECK(settings_store_load(&cpm_schema, &slots));
	CHECK_EQ(cpm.speed, 4); // the TRS-80 dropped it
	CHECK_EQ(display.mode, 4);
}

// Unknown sections and keys, wrong lengths and kinds, choices not offered
// and bad texts leave their settings at the defaults; the first of a
// repeated tag counts.
static void test_store_dropped(void) {
	const uint8_t body[] = {
		0x99, 0x80, 5, 0, 0x01, 0, 1, 0, 9,          // a platform section to come
		0x01, 0xc0, 5, 0, 0x02, 0, 1, 0, 2,          // Z80_CPM's
		0x01, 0x80, 26, 0,                           // DISPLAY
		0x01, 0, 2, 0, 3, 0,                         //   mode: two bytes
		0x02, 0, 1, 0, 9,                            //   colors: not a choice
		0x7f, 0, 1, 0, 1,                            //   an unknown key
		0x05, 0, 1, 0, 0,                            //   status: hidden
		0x05, 0, 1, 0, 1,                            //   again: the first counts
		0x01, 0x80, 5, 0, 0x01, 0, 1, 0, 0,          // DISPLAY again: the first counts
		0x04, 0x80, 33, 0,                           // LINE
		0x12, 0, 13, 0, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', // a text too long
		0x23, 0, 3, 0, 1, 2, 3,                      //   address: three bytes
		0x02, 0, 1, 0, 200,                          //   baud: any byte
		0x01, 0x81, 0, 0,                            //   a group to come: skipped
		0x02, 0xc0, 5, 0, 0x02, 0, 1, 0, 3,          // TRS80_M4's: 3 is not a speed
	};
	uint8_t rec[SETTINGS_RECORD_MAX];
	make(rec, 5, body, sizeof body);
	CHECK(valid(rec));
	uint32_t seq;
	const uint8_t *b;
	unsigned len;
	CHECK(settings_store_valid(rec, &seq, &b, &len));
	CHECK_EQ(seq, 5);
	CHECK_EQ(len, sizeof body);
	display = (display_t){.mode = 9, .colors = 9, .status = 9};
	trs80.speed = 9;
	settings_store_decode(&trs80_schema, b, len);
	CHECK_EQ(display.mode, 1);   // its default
	CHECK_EQ(display.colors, 0); // its default
	CHECK_EQ(display.status, 0);
	CHECK(strcmp(line.target, "pr:631") == 0);
	CHECK(memcmp(line.address, "\xc0\xa8\x01\x0a", 4) == 0);
	CHECK_EQ(line.baud, 200);
	CHECK_EQ(trs80.speed, 4);

	// A text with a control byte, one with a space and of its longest
	const uint8_t texts[] = {
		0x04, 0x80, 23, 0,
		0x12, 0, 3, 0, 'a', 0x0d, 'b',
		0x12, 0, 12, 0, 'a', ' ', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l',
	};
	make(rec, 5, texts, sizeof texts);
	CHECK(settings_store_valid(rec, &seq, &b, &len));
	settings_store_decode(&trs80_schema, b, len);
	CHECK(strcmp(line.target, "pr:631") == 0); // the first counts, and is bad
	const uint8_t text[] = {
		0x04, 0x80, 16, 0,
		0x12, 0, 12, 0, 'a', ' ', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l',
	};
	make(rec, 5, text, sizeof text);
	CHECK(settings_store_valid(rec, &seq, &b, &len));
	settings_store_decode(&trs80_schema, b, len);
	CHECK(strcmp(line.target, "a cdefghijkl") == 0);
	CHECK_EQ(line.target[12], '\0');
	const uint8_t empty[] = {0x04, 0x80, 4, 0, 0x12, 0, 0, 0};
	make(rec, 5, empty, sizeof empty);
	CHECK(settings_store_valid(rec, &seq, &b, &len));
	settings_store_decode(&trs80_schema, b, len);
	CHECK_EQ(line.target[0], '\0');
}

// Items that do not fit their lists, lists too deep, tags never used: no
// valid record.
static void test_store_structure(void) {
	uint8_t rec[SETTINGS_RECORD_MAX];
	const uint8_t empty[1] = {0};
	make(rec, 1, empty, 0);
	CHECK(valid(rec)); // an empty body
	const uint8_t over[] = {0x01, 0x80, 6, 0, 0x01, 0, 1, 0, 3};
	make(rec, 1, over, sizeof over);
	CHECK(!valid(rec)); // longer than the body
	const uint8_t under[] = {0x01, 0x80, 4, 0, 0x01, 0, 1, 0, 3};
	make(rec, 1, under, sizeof under);
	CHECK(!valid(rec)); // the list not filled exactly
	const uint8_t half[] = {0x01, 0x80, 2, 0, 0x01, 0};
	make(rec, 1, half, sizeof half);
	CHECK(!valid(rec)); // half a header in a list
	const uint8_t zero[] = {0x00, 0x00, 0, 0};
	make(rec, 1, zero, sizeof zero);
	CHECK(!valid(rec));
	const uint8_t ffff[] = {0x01, 0x80, 4, 0, 0xff, 0xff, 0, 0};
	make(rec, 1, ffff, sizeof ffff);
	CHECK(!valid(rec));
	// The body, a section, a group: three lists, fields in the last
	const uint8_t deep3ok[] = {0x01, 0x80, 9, 0, 0x01, 0x81, 5, 0, 0x01, 0, 1, 0, 3};
	make(rec, 1, deep3ok, sizeof deep3ok);
	CHECK(valid(rec));
	const uint8_t deep4[] = {0x01, 0x80, 13, 0, 0x01, 0x81, 9, 0, 0x01, 0x82, 5, 0, 0x01, 0, 1, 0, 3};
	make(rec, 1, deep4, sizeof deep4);
	CHECK(!valid(rec)); // a fourth list
	const uint8_t ok[] = {0x01, 0x80, 5, 0, 0x01, 0, 1, 0, 3};
	make(rec, 1, ok, sizeof ok);
	CHECK(valid(rec));
	rec[4] = 2; // a version it does not know
	CHECK(!valid(rec));
	make(rec, 1, ok, sizeof ok);
	rec[6] = (uint8_t)(SETTINGS_BODY_MAX + 1);
	rec[7] = (uint8_t)((SETTINGS_BODY_MAX + 1) >> 8);
	CHECK(!valid(rec)); // longer than a record can be
	make(rec, 1, ok, sizeof ok);
	for (unsigned i = 0; i < SETTINGS_HEADER_SIZE + sizeof ok; ++i) { // any bit of it counts
		rec[i] ^= 0x04;
		CHECK(!valid(rec));
		rec[i] ^= 0x04;
	}
	CHECK(valid(rec));
}

// The old format, an erased slot, or both slots bad: no record, and the
// defaults.
static void test_store_no_record(void) {
	erase();
	display.mode = 9;
	CHECK(!settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 1);
	// The old record: "DVTS" at the start
	const uint8_t ok[] = {0x01, 0x80, 5, 0, 0x01, 0, 1, 0, 3};
	make(flash[0], 1, ok, sizeof ok);
	memcpy(flash[0], "DVTS", 4);
	display.mode = 9;
	CHECK(!settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 1);
	settings_store_target_t next;
	const uint8_t *s[SETTINGS_STORE_SLOTS] = {flash[0], flash[1]};
	CHECK_EQ(settings_store_newest(s, &next), -1);
	CHECK_EQ(next.slot, 0);
	CHECK_EQ(next.seq, 1);
}

// A save torn on the way: the other slot counts, and the next save goes
// over the torn one.
static void test_store_torn(void) {
	erase();
	display = (display_t){.mode = 3, .colors = 1, .status = 1};
	CHECK(settings_store_save(&trs80_schema, &slots));
	display.mode = 4;
	write_breaks = true;
	CHECK(!settings_store_save(&trs80_schema, &slots)); // did not read back
	write_breaks = false;
	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 3);
	settings_store_target_t next;
	const uint8_t *s[SETTINGS_STORE_SLOTS] = {flash[0], flash[1]};
	CHECK_EQ(settings_store_newest(s, &next), 0);
	CHECK_EQ(next.slot, 1);
	CHECK_EQ(next.seq, 2);
	display.mode = 0;
	CHECK(settings_store_save(&trs80_schema, &slots));
	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 0);
}

// The sequence numbers wrap.
static void test_store_wrap(void) {
	const uint8_t a[] = {0x01, 0x80, 5, 0, 0x01, 0, 1, 0, 3};
	const uint8_t b[] = {0x01, 0x80, 5, 0, 0x01, 0, 1, 0, 4};
	make(flash[0], 0xffffffffu, a, sizeof a);
	make(flash[1], 0, b, sizeof b);
	settings_store_target_t next;
	const uint8_t *s[SETTINGS_STORE_SLOTS] = {flash[0], flash[1]};
	CHECK_EQ(settings_store_newest(s, &next), 1);
	CHECK_EQ(next.slot, 0);
	CHECK_EQ(next.seq, 1);
	CHECK(settings_store_load(&trs80_schema, &slots));
	CHECK_EQ(display.mode, 4);
	make(flash[0], 1, a, sizeof a);
	make(flash[1], 0x80000002u, b, sizeof b); // more than half round ahead: older
	CHECK_EQ(settings_store_newest(s, &next), 0);
}

// A schema bigger than a record is not written.
static void test_store_too_big(void) {
	static char texts[80][13];
	static settings_store_field_t many[80];
	for (unsigned i = 0; i < COUNT(many); ++i) {
		memset(texts[i], 'x', 12);
		texts[i][12] = '\0';
		many[i] = (settings_store_field_t){.key = (uint16_t)(i + 1), .kind = SETTINGS_KIND_TEXT, .max = 12,
			.offset = (uint16_t)(i * 13)};
	}
	const settings_section_t big[] = {{SETTINGS_SECTION_LINE, many, COUNT(many), texts, NULL}};
	const settings_schema_t schema = {big, 1};
	erase();
	CHECK(!settings_store_save(&schema, &slots)); // 80 x 16 bytes
	CHECK_EQ(writes, 0u);
	const settings_section_t fits[] = {{SETTINGS_SECTION_LINE, many, 60, texts, NULL}};
	const settings_schema_t smaller = {fits, 1};
	CHECK(settings_store_save(&smaller, &slots)); // 4 + 60 x 16 = 964 bytes
	CHECK(valid(flash[0]));
}

// A section whose fields are in two structs (field data, as bios_store.c
// makes them for widgets sharing a section), without defaults of its own.
static void test_store_field_data(void) {
	static machine_t a, b;
	const settings_store_field_t fields[] = {
		{.key = 0x01, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(machine_t, speed), .values = speeds,
			.n_values = 3, .data = &a},
		{.key = 0x02, .kind = SETTINGS_KIND_CHOICE, .offset = offsetof(machine_t, speed), .values = speeds,
			.n_values = 3, .data = &b},
	};
	const settings_section_t sections[] = {{SETTINGS_SECTION_MACHINE(MACHINE_TAG_KEYVIEW), fields, 2, NULL, NULL}};
	const settings_schema_t schema = {sections, 1};
	erase();
	a.speed = 2;
	b.speed = 8;
	CHECK(settings_store_save(&schema, &slots));
	a.speed = b.speed = 4;
	CHECK(settings_store_load(&schema, &slots));
	CHECK_EQ(a.speed, 2);
	CHECK_EQ(b.speed, 8);
	erase();
	CHECK(!settings_store_load(&schema, &slots)); // no defaults: left as they were
	CHECK_EQ(a.speed, 2);
}

int main(void) {
	RUN(test_store_round_trip);
	RUN(test_store_other_machine);
	RUN(test_store_dropped);
	RUN(test_store_structure);
	RUN(test_store_no_record);
	RUN(test_store_torn);
	RUN(test_store_wrap);
	RUN(test_store_too_big);
	RUN(test_store_field_data);
	return tests_done();
}
