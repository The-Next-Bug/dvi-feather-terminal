#include "hidmouse.h"

#include <string.h>

// Report descriptor items (USB HID 1.11, 6.2.2): a prefix byte (data size
// in bits 0-1, 3 meaning 4 bytes; type in bits 2-3; tag in bits 4-7), then
// the data, little-endian.
#define TYPE_MAIN 0
#define TYPE_GLOBAL 1
#define TYPE_LOCAL 2
#define LONG_ITEM 0xfe

#define MAIN_INPUT 0x8
#define MAIN_COLLECTION 0xa
#define MAIN_END_COLLECTION 0xc

#define GLOBAL_USAGE_PAGE 0x0
#define GLOBAL_LOGICAL_MIN 0x1
#define GLOBAL_REPORT_SIZE 0x7
#define GLOBAL_REPORT_ID 0x8
#define GLOBAL_REPORT_COUNT 0x9
#define GLOBAL_PUSH 0xa
#define GLOBAL_POP 0xb

#define LOCAL_USAGE 0x0
#define LOCAL_USAGE_MIN 0x1
#define LOCAL_USAGE_MAX 0x2

// Input item flags.
#define INPUT_CONSTANT 0x01
#define INPUT_VARIABLE 0x02
#define INPUT_RELATIVE 0x04

#define COLLECTION_APPLICATION 0x01

// Usages, the page in the top 16 bits.
#define PAGE_DESKTOP 0x01
#define PAGE_BUTTON 0x09
#define PAGE_CONSUMER 0x0c
#define USAGE(page, id) ((uint32_t)(page) << 16 | (id))
#define USAGE_POINTER USAGE(PAGE_DESKTOP, 0x01)
#define USAGE_MOUSE USAGE(PAGE_DESKTOP, 0x02)
#define USAGE_X USAGE(PAGE_DESKTOP, 0x30)
#define USAGE_Y USAGE(PAGE_DESKTOP, 0x31)
#define USAGE_WHEEL USAGE(PAGE_DESKTOP, 0x38)
#define USAGE_PAN USAGE(PAGE_CONSUMER, 0x238)

#define MAX_USAGES 16 // local usages kept for one main item; later ones repeat the last
#define MAX_REPORTS 16 // report IDs whose input bits are counted (a receiver's many devices)
#define STACK 4       // PUSH depth

typedef struct {
	uint16_t page;
	int32_t logical_min;
	uint32_t size, count;
	uint8_t id;
} globals_t;

typedef struct {
	uint32_t usages[MAX_USAGES];
	unsigned n;
	uint32_t min, max;
	bool has_min, has_max;
} locals_t;

// What the parse found: each field with the report ID it is in.
typedef struct {
	hidmouse_field_t field;
	uint8_t id;
	bool found, relative;
} found_t;

typedef struct {
	found_t x, y, wheel, pan;
	uint16_t button_offset[HIDMOUSE_BUTTONS];
	uint8_t button_id[HIDMOUSE_BUTTONS];
	bool button_found[HIDMOUSE_BUTTONS];
	uint32_t bits[MAX_REPORTS]; // the input bits counted so far in each report
	uint8_t ids[MAX_REPORTS];   // its ID
} fields_t;

// A local usage with no page of its own gets the current one.
static uint32_t full_usage(uint32_t data, unsigned size, uint16_t page) {
	return size == 4 ? data : USAGE(page, data);
}

// The bits counted so far in the input report with this ID; NULL if there
// are more IDs than kept.
static uint32_t *report_bits(uint32_t bits[MAX_REPORTS], uint8_t ids[MAX_REPORTS], unsigned *n, uint8_t id) {
	for (unsigned i = 0; i < *n; ++i) {
		if (ids[i] == id) {
			return &bits[i];
		}
	}
	if (*n == MAX_REPORTS) {
		return NULL;
	}
	ids[*n] = id;
	bits[*n] = 0;
	return &bits[(*n)++];
}

static void note(found_t *f, uint8_t id, uint32_t offset, const globals_t *g, uint8_t flags) {
	if (f->found || offset > UINT16_MAX) {
		return; // the first wins
	}
	f->found = true;
	f->id = id;
	f->relative = flags & INPUT_RELATIVE;
	f->field.offset = (uint16_t)offset;
	f->field.size = (uint8_t)(g->size > 32 ? 32 : g->size);
	f->field.is_signed = g->logical_min < 0;
}

// An Input item inside the mouse's collection: each of its fields that is a
// button, X, Y, the wheel or AC Pan.
static void input(fields_t *f, const globals_t *g, const locals_t *l, uint32_t base, uint8_t flags) {
	if ((flags & INPUT_CONSTANT) || !(flags & INPUT_VARIABLE)) {
		return; // padding, or an array (keys, not axes)
	}
	for (uint32_t i = 0; i < g->count; ++i) {
		uint32_t usage;
		if (l->has_min) {
			usage = l->min + i;
			if (l->has_max && usage > l->max) {
				return;
			}
		} else if (l->n) {
			usage = l->usages[i < l->n ? i : l->n - 1];
		} else {
			return;
		}
		uint32_t offset = base + i * g->size;
		if (usage >> 16 == PAGE_BUTTON) {
			unsigned b = usage & 0xffff;
			if (b >= 1 && b <= HIDMOUSE_BUTTONS && g->size == 1 && !f->button_found[b - 1] && offset <= UINT16_MAX) {
				f->button_found[b - 1] = true;
				f->button_id[b - 1] = g->id;
				f->button_offset[b - 1] = (uint16_t)offset;
			}
		} else if (usage == USAGE_X) {
			note(&f->x, g->id, offset, g, flags);
		} else if (usage == USAGE_Y) {
			note(&f->y, g->id, offset, g, flags);
		} else if (usage == USAGE_WHEEL) {
			note(&f->wheel, g->id, offset, g, flags);
		} else if (usage == USAGE_PAN) {
			note(&f->pan, g->id, offset, g, flags);
		}
	}
}

// A field found in the report the mouse uses, else none.
static hidmouse_field_t in_report(const found_t *f, uint8_t id) {
	if (f->found && f->id == id && f->field.size) {
		return f->field;
	}
	return (hidmouse_field_t){0};
}

bool hidmouse_parse(hidmouse_layout_t *layout, const uint8_t *desc, uint16_t len) {
	static fields_t f; // static: the 2 KB stack; called from the main loop only
	memset(&f, 0, sizeof f);
	globals_t g = {0}, stack[STACK];
	unsigned sp = 0;
	locals_t l = {0};
	unsigned reports = 0;
	unsigned depth = 0, mouse_depth = 0; // mouse_depth: the mouse's collection's, 0 outside it
	bool mouse_done = false;

	for (uint16_t at = 0; at < len;) {
		uint8_t prefix = desc[at++];
		if (prefix == LONG_ITEM) {
			if (at + 1 >= len) {
				break;
			}
			at = (uint16_t)(at + 2 + desc[at]); // its size, its tag, its data
			continue;
		}
		unsigned size = prefix & 3;
		size = size == 3 ? 4 : size;
		if (at + size > len) {
			break;
		}
		uint32_t data = 0;
		for (unsigned i = 0; i < size; ++i) {
			data |= (uint32_t)desc[at + i] << (8 * i);
		}
		int32_t sdata = size == 1 ? (int8_t)data : size == 2 ? (int16_t)data : (int32_t)data;
		at = (uint16_t)(at + size);
		unsigned type = (prefix >> 2) & 3, tag = prefix >> 4;

		if (type == TYPE_GLOBAL) {
			if (tag == GLOBAL_USAGE_PAGE) {
				g.page = (uint16_t)data;
			} else if (tag == GLOBAL_LOGICAL_MIN) {
				g.logical_min = sdata;
			} else if (tag == GLOBAL_REPORT_SIZE) {
				g.size = data;
			} else if (tag == GLOBAL_REPORT_ID) {
				g.id = (uint8_t)data;
			} else if (tag == GLOBAL_REPORT_COUNT) {
				g.count = data;
			} else if (tag == GLOBAL_PUSH && sp < STACK) {
				stack[sp++] = g;
			} else if (tag == GLOBAL_POP && sp) {
				g = stack[--sp];
			}
		} else if (type == TYPE_LOCAL) {
			if (tag == LOCAL_USAGE && l.n < MAX_USAGES) {
				l.usages[l.n++] = full_usage(data, size, g.page);
			} else if (tag == LOCAL_USAGE_MIN) {
				l.min = full_usage(data, size, g.page);
				l.has_min = true;
			} else if (tag == LOCAL_USAGE_MAX) {
				l.max = full_usage(data, size, g.page);
				l.has_max = true;
			}
		} else if (type == TYPE_MAIN) {
			if (tag == MAIN_COLLECTION) {
				++depth;
				uint32_t usage = l.n ? l.usages[0] : 0;
				if (!mouse_depth && !mouse_done && data == COLLECTION_APPLICATION &&
					(usage == USAGE_MOUSE || usage == USAGE_POINTER)) {
					mouse_depth = depth;
				}
			} else if (tag == MAIN_END_COLLECTION) {
				if (depth && depth == mouse_depth) {
					mouse_depth = 0;
					mouse_done = f.x.found; // a pointer collection without X: try the next
				}
				depth -= depth > 0;
			} else if (tag == MAIN_INPUT) {
				uint32_t *b = report_bits(f.bits, f.ids, &reports, g.id);
				if (b) {
					if (mouse_depth) {
						input(&f, &g, &l, *b, (uint8_t)data);
					}
					*b += g.size * g.count;
				}
			}
			memset(&l, 0, sizeof l); // every main item ends the locals
		}
	}

	if (!f.x.found || !f.y.found || f.x.id != f.y.id || !f.x.relative || !f.y.relative) {
		return false;
	}
	hidmouse_layout_t out = {.report_id = f.x.id};
	out.x = in_report(&f.x, out.report_id);
	out.y = in_report(&f.y, out.report_id);
	if (f.wheel.relative) {
		out.wheel = in_report(&f.wheel, out.report_id);
	}
	if (f.pan.relative) {
		out.pan = in_report(&f.pan, out.report_id);
	}
	// The buttons from 1 while they follow one another, a bit each: how
	// every mouse lays them out.
	for (unsigned b = 0; b < HIDMOUSE_BUTTONS && f.button_found[b] && f.button_id[b] == out.report_id; ++b) {
		if (b && f.button_offset[b] != f.button_offset[0] + b) {
			break;
		}
		out.button_offset = f.button_offset[0];
		out.buttons = (uint8_t)(b + 1);
	}
	*layout = out;
	return true;
}

void hidmouse_boot(hidmouse_layout_t *layout) {
	*layout = (hidmouse_layout_t){
		.buttons = 5,
		.button_offset = 0,
		.x = {.offset = 8, .size = 8, .is_signed = true},
		.y = {.offset = 16, .size = 8, .is_signed = true},
		.wheel = {.offset = 24, .size = 8, .is_signed = true},
	};
}

void hidmouse_init(hidmouse_t *m, const hidmouse_layout_t *layout) {
	m->layout = *layout;
	m->buttons = 0;
}

// The field's bits from the report (0 past its end), sign-extended if it
// is signed.
static int32_t field(const uint8_t *data, uint16_t len, hidmouse_field_t f) {
	if (!f.size) {
		return 0;
	}
	uint32_t v = 0;
	for (unsigned i = 0; i < f.size; ++i) {
		unsigned bit = f.offset + i;
		if (bit / 8 < len && (data[bit / 8] >> (bit % 8) & 1)) {
			v |= 1u << i;
		}
	}
	if (f.is_signed && f.size < 32 && (v >> (f.size - 1) & 1)) {
		v |= ~0u << f.size;
	}
	return f.is_signed ? (int32_t)v : (int32_t)(v > INT32_MAX ? INT32_MAX : v);
}

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) {
	return v < lo ? lo : v > hi ? hi : v;
}

void hidmouse_report(hidmouse_t *m, const uint8_t *report, uint16_t len, uint32_t now_ms, mouse_event_fn fn,
	void *ctx) {
	const hidmouse_layout_t *l = &m->layout;
	if (l->report_id) {
		if (!len || report[0] != l->report_id) {
			return;
		}
		++report;
		--len;
	}
	uint8_t buttons = 0;
	for (unsigned b = 0; b < l->buttons; ++b) {
		unsigned bit = l->button_offset + b;
		if (bit / 8 < len && (report[bit / 8] >> (bit % 8) & 1)) {
			buttons |= (uint8_t)(1u << b);
		}
	}
	mouse_event_t ev = {
		.dx = (int16_t)clamp(field(report, len, l->x), INT16_MIN, INT16_MAX),
		.dy = (int16_t)clamp(field(report, len, l->y), INT16_MIN, INT16_MAX),
		.wheel = (int8_t)clamp(field(report, len, l->wheel), INT8_MIN, INT8_MAX),
		.pan = (int8_t)clamp(field(report, len, l->pan), INT8_MIN, INT8_MAX),
		.buttons = buttons,
		.changed = (uint8_t)(buttons ^ m->buttons),
		.time_ms = now_ms,
	};
	m->buttons = buttons;
	if (ev.dx || ev.dy || ev.wheel || ev.pan || ev.changed) {
		fn(ctx, &ev);
	}
}

void hidmouse_release(hidmouse_t *m, uint32_t now_ms, mouse_event_fn fn, void *ctx) {
	if (!m->buttons) {
		return;
	}
	mouse_event_t ev = {.changed = m->buttons, .time_ms = now_ms};
	m->buttons = 0;
	fn(ctx, &ev);
}
