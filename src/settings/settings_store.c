// The settings store (settings_store.h, bd o62.7.1).
#include "settings_store.h"

#include <string.h>

#include "crc32.h"
#include "scratch.h"

static const uint8_t magic[4] = {'D', 'V', 'T', 'B'};

static uint16_t get16(const uint8_t *p) {
	return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t get32(const uint8_t *p) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put16(uint8_t *p, uint16_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v) {
	put16(p, (uint16_t)v);
	put16(p + 2, (uint16_t)(v >> 16));
}

static settings_item_t item_at(const uint8_t *p) {
	return (settings_item_t){.tag = get16(p), .length = get16(p + 2)};
}

// A list's items fill it exactly, every list among them too, at most
// SETTINGS_DEPTH lists deep (depth: this one's).
static bool list_valid(const uint8_t *p, unsigned len, unsigned depth) {
	if (depth > SETTINGS_DEPTH) {
		return false;
	}
	unsigned at = 0;
	while (at < len) {
		if (len - at < SETTINGS_ITEM_HEADER) {
			return false;
		}
		const settings_item_t it = item_at(p + at);
		at += SETTINGS_ITEM_HEADER;
		if (it.tag == 0 || it.tag == 0xffff || it.length > len - at) {
			return false;
		}
		if ((it.tag & SETTINGS_LIST) && !list_valid(p + at, it.length, depth + 1)) {
			return false;
		}
		at += it.length;
	}
	return true;
}

bool settings_store_valid(const uint8_t *rec, uint32_t *seq, const uint8_t **body, unsigned *len) {
	if (memcmp(rec, magic, sizeof magic) != 0 || get16(rec + 4) != SETTINGS_STORE_VERSION) {
		return false;
	}
	const unsigned n = get16(rec + 6);
	if (n > SETTINGS_BODY_MAX) {
		return false;
	}
	uint32_t crc = crc32_update(0, rec, 12);
	crc = crc32_update(crc, rec + SETTINGS_HEADER_SIZE, n);
	if (crc != get32(rec + 12) || !list_valid(rec + SETTINGS_HEADER_SIZE, n, 1)) {
		return false;
	}
	*seq = get32(rec + 8);
	*body = rec + SETTINGS_HEADER_SIZE;
	*len = n;
	return true;
}

int settings_store_newest(const uint8_t *const slots[SETTINGS_STORE_SLOTS], settings_store_target_t *next) {
	int newest = -1;
	uint32_t newest_seq = 0;
	for (unsigned i = 0; i < SETTINGS_STORE_SLOTS; ++i) {
		uint32_t seq;
		const uint8_t *body;
		unsigned len;
		if (settings_store_valid(slots[i], &seq, &body, &len) &&
			(newest < 0 || (int32_t)(seq - newest_seq) > 0)) {
			newest = (int)i;
			newest_seq = seq;
		}
	}
	*next = newest < 0 ? (settings_store_target_t){.slot = 0, .seq = 1}
		: (settings_store_target_t){.slot = (unsigned)(newest + 1) % SETTINGS_STORE_SLOTS, .seq = newest_seq + 1};
	return newest;
}

// Whether an earlier item of the list at p (up to at) has tag.
static bool seen(const uint8_t *p, unsigned at, uint16_t tag) {
	for (unsigned i = 0; i < at;) {
		const settings_item_t it = item_at(p + i);
		if (it.tag == tag) {
			return true;
		}
		i += SETTINGS_ITEM_HEADER + it.length;
	}
	return false;
}

static bool choice_ok(const settings_store_field_t *f, uint8_t v) {
	if (!f->values) {
		return true;
	}
	for (unsigned i = 0; i < f->n_values; ++i) {
		if (f->values[i] == v) {
			return true;
		}
	}
	return false;
}

// Where a field's value is.
static uint8_t *field_at(const settings_section_t *sec, const settings_store_field_t *f) {
	return (uint8_t *)(f->data ? f->data : sec->data) + f->offset;
}

// A field's value into the struct, if it suits it.
static void field_apply(const settings_section_t *sec, const settings_store_field_t *f, const uint8_t *v,
	unsigned len) {
	uint8_t *to = field_at(sec, f);
	switch (f->kind) {
	case SETTINGS_KIND_CHOICE:
		if (len == 1 && choice_ok(f, v[0])) {
			*to = v[0];
		}
		break;
	case SETTINGS_KIND_TEXT:
		if (len > f->max) {
			return;
		}
		for (unsigned i = 0; i < len; ++i) {
			if (v[i] < 0x20 || v[i] > 0x7e) {
				return;
			}
		}
		memcpy(to, v, len);
		memset(to + len, 0, f->max + 1u - len);
		break;
	case SETTINGS_KIND_ADDRESS:
		if (len == 4) {
			memcpy(to, v, 4);
		}
		break;
	default:
		break;
	}
}

static void section_apply(const settings_section_t *sec, const uint8_t *p, unsigned len) {
	for (unsigned at = 0; at < len;) {
		const settings_item_t it = item_at(p + at);
		const uint8_t *v = p + at + SETTINGS_ITEM_HEADER;
		for (unsigned i = 0; i < sec->n && !seen(p, at, it.tag); ++i) {
			if (sec->fields[i].key == it.tag) { // a list's tag has bit 15: never a key
				field_apply(sec, &sec->fields[i], v, it.length);
				break;
			}
		}
		at += SETTINGS_ITEM_HEADER + it.length;
	}
}

uint32_t settings_store_found;

void settings_store_decode(const settings_schema_t *schema, const uint8_t *body, unsigned len) {
	settings_store_found = 0;
	for (unsigned i = 0; i < schema->n; ++i) {
		const settings_section_t *sec = &schema->sections[i];
		if (sec->defaults) {
			sec->defaults(sec->data);
		}
	}
	for (unsigned at = 0; at < len;) {
		const settings_item_t it = item_at(body + at);
		for (unsigned i = 0; i < schema->n && (it.tag & SETTINGS_LIST) && !seen(body, at, it.tag); ++i) {
			if (schema->sections[i].tag == it.tag) {
				section_apply(&schema->sections[i], body + at + SETTINGS_ITEM_HEADER, it.length);
				settings_store_found |= i < 32 ? 1u << i : 0;
				break;
			}
		}
		at += SETTINGS_ITEM_HEADER + it.length;
	}
}

// An item's header and value at *at, if it fits before end.
static bool put_item(uint8_t *p, unsigned *at, unsigned end, uint16_t tag, const uint8_t *v, unsigned len) {
	if (end - *at < SETTINGS_ITEM_HEADER + len) {
		return false;
	}
	put16(p + *at, tag);
	put16(p + *at + 2, (uint16_t)len);
	if (len) {
		memcpy(p + *at + SETTINGS_ITEM_HEADER, v, len);
	}
	*at += SETTINGS_ITEM_HEADER + len;
	return true;
}

static bool section_encode(const settings_section_t *sec, uint8_t *p, unsigned *at, unsigned end) {
	const unsigned head = *at;
	if (!put_item(p, at, end, sec->tag, NULL, 0)) {
		return false;
	}
	// Its fields in the order of their keys.
	uint16_t last = 0;
	for (;;) {
		const settings_store_field_t *f = NULL;
		for (unsigned i = 0; i < sec->n; ++i) {
			const uint16_t key = sec->fields[i].key;
			if (key > last && (!f || key < f->key)) {
				f = &sec->fields[i];
			}
		}
		if (!f) {
			break;
		}
		last = f->key;
		const uint8_t *v = field_at(sec, f);
		const unsigned len = f->kind == SETTINGS_KIND_CHOICE ? 1
			: f->kind == SETTINGS_KIND_ADDRESS ? 4
			: (unsigned)strnlen((const char *)v, f->max);
		if (!put_item(p, at, end, f->key, v, len)) {
			return false;
		}
	}
	put16(p + head + 2, (uint16_t)(*at - head - SETTINGS_ITEM_HEADER));
	return true;
}

bool settings_store_encode(const settings_schema_t *schema, uint32_t seq, uint8_t *rec) {
	memset(rec, 0xff, SETTINGS_RECORD_MAX);
	unsigned at = SETTINGS_HEADER_SIZE;
	for (unsigned i = 0; i < schema->n; ++i) {
		if (!section_encode(&schema->sections[i], rec, &at, SETTINGS_RECORD_MAX)) {
			return false;
		}
	}
	const unsigned len = at - SETTINGS_HEADER_SIZE;
	memcpy(rec, magic, sizeof magic);
	put16(rec + 4, SETTINGS_STORE_VERSION);
	put16(rec + 6, (uint16_t)len);
	put32(rec + 8, seq);
	uint32_t crc = crc32_update(0, rec, 12);
	put32(rec + 12, crc32_update(crc, rec + SETTINGS_HEADER_SIZE, len));
	return true;
}

static void both(const settings_slots_t *slots, const uint8_t *s[SETTINGS_STORE_SLOTS]) {
	for (unsigned i = 0; i < SETTINGS_STORE_SLOTS; ++i) {
		s[i] = slots->read(slots->ctx, i);
	}
}

bool settings_store_load(const settings_schema_t *schema, const settings_slots_t *slots) {
	const uint8_t *s[SETTINGS_STORE_SLOTS];
	both(slots, s);
	settings_store_target_t next;
	const int newest = settings_store_newest(s, &next);
	uint32_t seq;
	const uint8_t *body = NULL;
	unsigned len = 0;
	if (newest >= 0) {
		settings_store_valid(s[newest], &seq, &body, &len);
	}
	settings_store_decode(schema, body, len);
	return newest >= 0;
}

// The record is built in the scratch buffer (scratch.h): not on core 0's
// small stack, and no SRAM of its own (a save comes from set-up's F10, never
// while a disk is installed or the firmware staged).
_Static_assert(SETTINGS_RECORD_MAX <= SCRATCH_SIZE, "a record fits the scratch buffer");

bool settings_store_save(const settings_schema_t *schema, const settings_slots_t *slots) {
	uint8_t *rec = scratch_acquire();
	if (!rec) {
		return false;
	}
	const uint8_t *s[SETTINGS_STORE_SLOTS];
	both(slots, s);
	settings_store_target_t next;
	settings_store_newest(s, &next);
	bool ok = settings_store_encode(schema, next.seq, rec) && slots->write(slots->ctx, next.slot, rec);
	ok = ok && memcmp(slots->read(slots->ctx, next.slot), rec, SETTINGS_RECORD_MAX) == 0;
	scratch_release(rec);
	return ok;
}
