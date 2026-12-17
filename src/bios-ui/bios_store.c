// A firmware's set-up bound to the settings store (bios_store.h, bd o62.7.2).
#include "bios_store.h"

#include <string.h>

#include "bios_widgets.h"

// A walk over every row of a config, sub-panes' too.
typedef struct walk walk_t;
typedef void (*visit_fn)(walk_t *k, const bios_widget_t *w, const bios_field_t *f);
struct walk {
	bios_store_t *s;
	visit_fn visit;
	uint16_t tag;            // the section being filled
	settings_section_t *sec; // and its table
};

static void fault(bios_store_t *s, const char *what) {
	if (!s->fault) {
		s->fault = what;
	}
}

static void walk_pane(walk_t *k, const bios_widget_t *w, const bios_pane_t *p, unsigned depth) {
	for (unsigned i = 0; i < p->n; ++i) {
		const bios_field_t *f = &p->fields[i];
		k->visit(k, w, f);
		if (f->kind == BIOS_FIELD_PANE && f->pane) {
			if (depth + 1 >= BIOS_DEPTH) {
				fault(k->s, "sub-panes deeper than the frame takes");
			} else {
				walk_pane(k, w, f->pane, depth + 1);
			}
		}
	}
}

static void walk(walk_t *k) {
	const bios_config_t *c = k->s->config;
	for (unsigned i = 0; i < c->n; ++i) {
		walk_pane(k, c->widgets[i], &c->widgets[i]->pane, 0);
	}
}

static bool stored_kind(bios_field_kind_t kind) {
	return kind == BIOS_FIELD_CHOICE || kind == BIOS_FIELD_TEXT || kind == BIOS_FIELD_SECRET ||
		kind == BIOS_FIELD_ADDRESS;
}

// A BIOS_MACHINE row's key and section are the config's (the Line widget's
// Use: each machine's own key in its own section).
static uint16_t field_key(const bios_store_t *s, const bios_field_t *f) {
	if (f->flags & BIOS_MACHINE) {
		const bios_config_t *c = s->config;
		return c->machine && c->line ? c->line->key : 0;
	}
	return f->key;
}

static uint16_t field_section(const bios_store_t *s, const bios_widget_t *w, const bios_field_t *f) {
	if (f->flags & BIOS_MACHINE) {
		return (uint16_t)SETTINGS_SECTION_MACHINE(s->config->machine);
	}
	return f->section ? f->section : w->section;
}

// A stored value's bytes in RAM.
static unsigned field_size(const bios_field_t *f) {
	return f->kind == BIOS_FIELD_CHOICE ? 1 : f->kind == BIOS_FIELD_ADDRESS ? 4 : f->max + 1u;
}

// What is wrong with a row as the store has it, or NULL.
static const char *field_fault(const bios_store_t *s, const bios_widget_t *w, const bios_field_t *f) {
	const uint16_t key = field_key(s, f);
	if (f->key && (f->flags & BIOS_MACHINE)) {
		return "a key of its own on a row kept under the machine's";
	}
	if (!key) { // a BIOS_MACHINE row without the config's key is not stored
		return stored_kind(f->kind) && w->section && !(f->flags & BIOS_MACHINE) ? "a stored row without a key" : NULL;
	}
	if (key > 0x7fff) {
		return "a key past 7FFFh";
	}
	if (!stored_kind(f->kind)) {
		return "a key on a row that holds no value";
	}
	if (!field_section(s, w, f)) {
		return "a key on a row of a widget without a section";
	}
	if (!w->work) {
		return "a key on a widget without a working struct";
	}
	if ((f->kind == BIOS_FIELD_TEXT || f->kind == BIOS_FIELD_SECRET) && (!f->max || f->max > BIOS_TEXT_MAX)) {
		return "a text whose max is not 1 to BIOS_TEXT_MAX";
	}
	if (f->kind == BIOS_FIELD_CHOICE && (!f->choice || !f->choice->n)) {
		return "a choice without its choices";
	}
	if (f->offset + field_size(f) > w->size) {
		return "a value past its widget's struct";
	}
	return NULL;
}

static bool section_tag_ok(uint16_t tag) {
	return (tag & SETTINGS_LIST) && tag != 0xffff;
}

static void add_tag(bios_store_t *s, uint16_t tag) {
	if (!tag) {
		return;
	}
	if (!section_tag_ok(tag)) {
		fault(s, "a section tag that is no section's");
		return;
	}
	for (unsigned i = 0; i < s->schema.n; ++i) {
		if (s->sections[i].tag == tag) {
			return;
		}
	}
	if (s->schema.n == BIOS_STORE_SECTIONS) {
		fault(s, "more sections than BIOS_STORE_SECTIONS");
		return;
	}
	// In the order of their tags: the platform's first, the machine's last.
	unsigned at = s->schema.n++;
	for (; at && s->sections[at - 1].tag > tag; --at) {
		s->sections[at] = s->sections[at - 1];
	}
	s->sections[at] = (settings_section_t){.tag = tag};
}

static void visit_tags(walk_t *k, const bios_widget_t *w, const bios_field_t *f) {
	const char *wrong = field_fault(k->s, w, f);
	if (wrong) {
		fault(k->s, wrong);
	} else if (field_key(k->s, f)) {
		add_tag(k->s, field_section(k->s, w, f));
	}
}

static void visit_fields(walk_t *k, const bios_widget_t *w, const bios_field_t *f) {
	bios_store_t *s = k->s;
	const uint16_t key = field_key(s, f);
	if (!key || field_fault(s, w, f) || field_section(s, w, f) != k->tag) {
		return;
	}
	settings_section_t *sec = k->sec;
	for (unsigned i = 0; i < sec->n; ++i) {
		if (sec->fields[i].key == key) {
			fault(s, "a key twice in a section");
			return;
		}
	}
	const unsigned used = (unsigned)(sec->fields - s->fields) + sec->n;
	if (used == BIOS_STORE_FIELDS || sec->n == UINT8_MAX) {
		fault(s, "more stored rows than BIOS_STORE_FIELDS");
		return;
	}
	const bool text = f->kind == BIOS_FIELD_TEXT || f->kind == BIOS_FIELD_SECRET;
	s->fields[used] = (settings_store_field_t){
		.key = key,
		.kind = f->kind == BIOS_FIELD_CHOICE ? SETTINGS_KIND_CHOICE : text ? SETTINGS_KIND_TEXT : SETTINGS_KIND_ADDRESS,
		.max = text ? f->max : 0,
		.offset = f->offset,
		.values = f->kind == BIOS_FIELD_CHOICE ? f->choice->values : NULL,
		.n_values = f->kind == BIOS_FIELD_CHOICE ? f->choice->n : 0,
		.data = w->work,
	};
	++sec->n;
	s->longest += SETTINGS_ITEM_HEADER + (text ? f->max : field_size(f));
}

const char *bios_store_init(bios_store_t *s, const bios_config_t *config) {
	memset(s, 0, sizeof *s);
	s->config = config;
	s->schema.sections = s->sections;
	if (config->machine) {
		if (config->machine > MACHINE_TAG_MAX) {
			fault(s, "a machine tag past MACHINE_TAG_MAX");
		} else {
			add_tag(s, (uint16_t)SETTINGS_SECTION_MACHINE(config->machine));
		}
	}
	for (unsigned i = 0; i < config->n; ++i) {
		add_tag(s, config->widgets[i]->section);
	}
	walk(&(walk_t){.s = s, .visit = visit_tags});
	// Each section's fields one after the other in the one table.
	settings_store_field_t *next = s->fields;
	for (unsigned i = 0; i < s->schema.n && !s->fault; ++i) {
		settings_section_t *sec = &s->sections[i];
		sec->fields = next;
		walk(&(walk_t){.s = s, .visit = visit_fields, .tag = sec->tag, .sec = sec});
		next += sec->n;
		s->longest += SETTINGS_ITEM_HEADER;
	}
	if (s->longest > SETTINGS_BODY_MAX) {
		fault(s, "a record longer than SETTINGS_BODY_MAX");
	}
	return s->fault;
}

void bios_store_defaults(const bios_config_t *config) {
	for (unsigned i = 0; i < config->n; ++i) {
		const bios_widget_t *w = config->widgets[i];
		if (w->defaults && w->work) {
			w->defaults(w->work);
		}
	}
}

bool bios_store_load(const bios_store_t *s, const settings_slots_t *slots) {
	bios_store_defaults(s->config);
	// The sections have no defaults of their own: the widgets' are set.
	return !s->fault && settings_store_load(&s->schema, slots);
}

bool bios_store_save(const bios_store_t *s, const settings_slots_t *slots) {
	return !s->fault && settings_store_save(&s->schema, slots);
}

static bios_store_t bound;
static const settings_slots_t *bound_slots; // NULL: nothing bound, nowhere to save

bool bios_store_bind(const bios_config_t *config, const settings_slots_t *slots) {
	bound_slots = slots;
	bios_store_init(&bound, config);
	return bios_store_load(&bound, slots);
}

bool bios_store_bound_save(bios_t *b) {
	(void)b;
	return bound_slots && bios_store_save(&bound, bound_slots);
}

const char *bios_store_bound_fault(void) {
	return bound_slots ? bound.fault : NULL;
}

bool bios_store_bound_found(uint16_t tag) {
	for (unsigned i = 0; bound_slots && i < bound.schema.n && i < 32; ++i) {
		if (bound.schema.sections[i].tag == tag) {
			return (settings_store_found >> i) & 1u;
		}
	}
	return false;
}

void bios_store_from_settings(const settings_t *s, unsigned moved) {
	if (moved & BIOS_MOVED_DISPLAY) {
		bios_display.display = s->display;
		bios_display.colors = s->colors;
		bios_display.palette = s->palette;
		bios_display.blank_after = s->blank_after;
		bios_display.status_line = s->status_line;
	}
	if (moved & BIOS_MOVED_CLOCK) {
		bios_clock.clock = s->clock;
		bios_clock.seconds = s->clock_seconds;
		bios_clock.date = s->clock_date;
	}
	if (moved & BIOS_MOVED_SOUND) {
		bios_sound.bell = s->bell;
		bios_sound.chip = s->sound_level;
		bios_sound.dac = s->sound_dac;
		bios_sound.stereo = s->sound_stereo;
	}
	if (moved & BIOS_MOVED_DIAG) {
		bios_diag.usb_log = s->usb_log;
	}
	if (moved & BIOS_MOVED_LINE) {
		// An old record has no mode: a Zimodem was on the line when the port
		// was the WiFi modem, the CP/M printer was on or a host was dialed;
		// the managed one exactly when the port was.
		const bool wifi = s->port == SETTINGS_PORT_WIFI;
		bios_serial.mode = wifi || s->printer == SETTINGS_PRINTER_IPP || s->telnet_host[0] ? SETTINGS_LINE_MODEM
			: SETTINGS_LINE_SERIAL;
		bios_serial.modem = wifi ? SETTINGS_LINE_MODEM_MANAGED : SETTINGS_LINE_MODEM_BARE;
		bios_serial.baud = s->baud;
		bios_serial.framing = s->framing;
		bios_serial.flow = s->flow;
		bios_serial.printer_text = s->printer_text;
		bios_serial.printer_idle = s->printer_idle;
		memcpy(bios_serial.printer_target, s->printer_target, sizeof bios_serial.printer_target);
#if WIFI_MODEM
		memcpy(bios_serial.ssid, s->wifi_ssid, sizeof bios_serial.ssid);
		memcpy(bios_serial.password, s->wifi_password, sizeof bios_serial.password);
		bios_serial.addressing = s->wifi_addressing;
		memcpy(bios_serial.address, s->wifi_address, sizeof bios_serial.address);
#endif
	}
}

void bios_store_to_settings(settings_t *s, unsigned moved) {
	if (moved & BIOS_MOVED_DISPLAY) {
		s->display = bios_display.display;
		s->colors = bios_display.colors;
		s->palette = bios_display.palette;
		s->blank_after = bios_display.blank_after;
		s->status_line = bios_display.status_line;
	}
	if (moved & BIOS_MOVED_CLOCK) {
		s->clock = bios_clock.clock;
		s->clock_seconds = bios_clock.seconds;
		s->clock_date = bios_clock.date;
	}
	if (moved & BIOS_MOVED_SOUND) {
		s->bell = bios_sound.bell;
		s->sound_level = bios_sound.chip;
		s->sound_dac = bios_sound.dac;
		s->sound_stereo = bios_sound.stereo;
	}
	if (moved & BIOS_MOVED_DIAG) {
		s->usb_log = bios_diag.usb_log;
	}
	if (moved & BIOS_MOVED_LINE) {
		s->line_mode = bios_serial.mode;
		s->line_modem = bios_serial.modem;
		s->port = bios_serial.mode == SETTINGS_LINE_MODEM && bios_serial.modem == SETTINGS_LINE_MODEM_MANAGED
			? SETTINGS_PORT_WIFI : SETTINGS_PORT_SERIAL;
		s->baud = bios_serial.baud;
		s->framing = bios_serial.framing;
		s->flow = bios_serial.flow;
		s->printer_text = bios_serial.printer_text;
		s->printer_idle = bios_serial.printer_idle;
		settings_set_target(s, bios_serial.printer_target);
#if WIFI_MODEM
		settings_set_wifi_ssid(s, bios_serial.ssid);
		settings_set_wifi_password(s, bios_serial.password);
		s->wifi_addressing = bios_serial.addressing;
		memcpy(s->wifi_address, bios_serial.address, sizeof s->wifi_address);
#endif
	}
}
