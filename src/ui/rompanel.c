#include "rompanel.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drives.h"

#define SLOT_COL (PANEL_LEFT + 3)
#define ON_COL 11
#define FILE_COL 16
#define ADDRESS_COL 34
#define ROM_COL 47

static void look(rompanel_t *p, unsigned slot) {
	romslots_look(slot, &p->choices[slot], &p->states[slot]);
}

static void look_all(rompanel_t *p) {
	for (unsigned i = 0; i < romslots_config()->n; ++i) {
		look(p, i);
	}
}

// The card's files, and what the choices come to with them.
static void read_card(rompanel_t *p) {
	(void)rom_files(drives_dir(), drives_ext(), romslots_config()->size, false, p->files, ROMPANEL_FILES, &p->n_files);
	look_all(p);
}

void rompanel_open(rompanel_t *p, const char *problem) {
	memset(p, 0, sizeof *p);
	p->problem = problem;
	romslots_read(p->choices);
	read_card(p);
	if (problem) {
		p->message = problem;
	} else if (p->n_files == ROMPANEL_FILES) {
		snprintf(p->message_buf, sizeof p->message_buf, "Only the first %u files in %s are offered",
			ROMPANEL_FILES, drives_dir());
		p->message = p->message_buf;
	}
}

static const char *default_file(const rompanel_t *p) {
	const char *file = romslots_config()->slots[p->slot].file;
	return file ? file : "";
}

// Choice i for the selected slot: 0 none, then the files, after the default
// one where that is not among them (missing). NULL past the last.
static const char *file_choice(const rompanel_t *p, unsigned i) {
	if (i-- == 0) {
		return "";
	}
	const char *wanted = default_file(p);
	bool there = !wanted[0];
	for (unsigned f = 0; f < p->n_files; ++f) {
		there |= strcmp(p->files[f].name, wanted) == 0;
	}
	if (!there && i-- == 0) {
		return wanted;
	}
	return i < p->n_files ? p->files[i].name : NULL;
}

// The next one, round. A file chosen earlier that is gone from the card is
// not among them: from it the steps start at none.
static void step(rompanel_t *p, int dir) {
	char *file = p->choices[p->slot].file;
	int n = 0, at = 0;
	for (const char *f; (f = file_choice(p, (unsigned)n)) != NULL; ++n) {
		if (strcmp(f, file) == 0) {
			at = n;
		}
	}
	const char *next = file_choice(p, (unsigned)((at + dir + n) % n));
	snprintf(file, ROM_FILE_MAX + 1, "%s", next);
	look(p, p->slot);
}

static void toggle(rompanel_t *p) {
	if (romslots_config()->slots[p->slot].needed) {
		p->message = "The machine does not start without this one: it stays on";
		return;
	}
	p->choices[p->slot].on = !p->choices[p->slot].on;
	p->states[p->slot].on = p->choices[p->slot].on;
}

static void no_room(rompanel_t *p, unsigned slot) {
	const romslots_config_t *config = romslots_config();
	snprintf(p->message_buf, sizeof p->message_buf, "%s does not fit there: ROMs can be at %04lX-%04lX",
		config->slots[slot].label, (unsigned long)config->base, (unsigned long)(config->base + config->size - 1));
	p->message = p->message_buf;
}

// The address typed: empty, the slot's own. One the ROMs cannot be at is
// refused, the prompt left open.
static void set_address(rompanel_t *p) {
	const romslots_config_t *config = romslots_config();
	uint32_t address = p->address[0] ? (uint32_t)strtoul(p->address, NULL, 16) : config->slots[p->slot].address;
	romslot_choice_t choice = p->choices[p->slot];
	romslot_state_t state;
	choice.address = address;
	romslots_look(p->slot, &choice, &state);
	if (state.result == ROM_NO_ROOM || address - config->base >= config->size) {
		no_room(p, p->slot);
		return;
	}
	p->choices[p->slot] = choice;
	p->states[p->slot] = state;
	p->typing = false;
}

static void save(rompanel_t *p) {
	for (unsigned i = 0; i < romslots_config()->n; ++i) {
		if (p->choices[i].on && p->states[i].result == ROM_NO_ROOM) {
			p->slot = i;
			no_room(p, i);
			return;
		}
	}
	if (!romslots_write(p->choices)) {
		p->message = "Not saved: the card cannot be written";
		return;
	}
	p->changed = true;
	p->message = "Saved. The machine starts again with these ROMs when you leave.";
}

static rompanel_action_t cursor_key(rompanel_t *p, panel_key_t key) {
	unsigned n = romslots_config()->n;
	switch (key) {
	case PANEL_KEY_UP:
		p->slot = (p->slot + n - 1) % n;
		return ROMPANEL_REDRAW;
	case PANEL_KEY_DOWN:
		p->slot = (p->slot + 1) % n;
		return ROMPANEL_REDRAW;
	case PANEL_KEY_RIGHT:
		step(p, 1);
		return ROMPANEL_REDRAW;
	case PANEL_KEY_LEFT:
		step(p, -1);
		return ROMPANEL_REDRAW;
	default:
		return ROMPANEL_NONE;
	}
}

static void browse(rompanel_t *p) {
	if (p->problem) {
		p->message = p->problem;
		return;
	}
	p->browsing = true;
	rombrowser_open(&p->browser, p->files, ROMPANEL_FILES);
}

// Whether a slot was last loaded from that file, or would have been.
static bool in_use(const char *file) {
	for (unsigned i = 0; i < romslots_config()->n; ++i) {
		const romslot_state_t *s = romslots_state(i);
		if (s->on && strcmp(s->report.file, file) == 0) {
			return true;
		}
	}
	return false;
}

static rompanel_action_t browser_key(rompanel_t *p, panel_key_t key, uint8_t c) {
	switch (rombrowser_key(&p->browser, key, c)) {
	case ROMBROWSER_NONE:
		return ROMPANEL_NONE;
	case ROMBROWSER_COPIED:
		p->changed |= in_use(p->files[p->browser.at].name);
		break;
	case ROMBROWSER_CLOSE:
		p->browsing = false;
		read_card(p);
		break;
	default:
		break;
	}
	return ROMPANEL_REDRAW;
}

rompanel_action_t rompanel_stick(rompanel_t *p, bool there) {
	if (there == p->stick) {
		return ROMPANEL_NONE;
	}
	p->stick = there;
	if (!p->browsing) {
		return ROMPANEL_NONE;
	}
	rombrowser_open(&p->browser, p->files, ROMPANEL_FILES); // another stick, or none
	return ROMPANEL_REDRAW;
}

static rompanel_action_t byte_key(rompanel_t *p, uint8_t c) {
	if (p->typing) {
		if (panel_is_enter(c)) {
			set_address(p);
		} else {
			panel_text_key(p->address, sizeof p->address - 1, (uint8_t)toupper(c), isxdigit(c));
		}
		return ROMPANEL_REDRAW;
	}
	if (panel_is_enter(c)) {
		save(p);
		return ROMPANEL_REDRAW;
	}
	switch (toupper(c)) {
	case ' ':
		toggle(p);
		return ROMPANEL_REDRAW;
	case 'A':
		p->typing = true;
		p->address[0] = '\0';
		return ROMPANEL_REDRAW;
	case 'C':
		browse(p);
		return ROMPANEL_REDRAW;
	case 'R':
		romslots_defaults(p->choices);
		look_all(p);
		p->message = "All as the machine comes: Return saves it";
		return ROMPANEL_REDRAW;
	default:
		return ROMPANEL_NONE;
	}
}

// Escape: closes the prompt, else the panel.
static rompanel_action_t escape(rompanel_t *p) {
	if (!p->typing) {
		return ROMPANEL_CLOSE;
	}
	p->typing = false;
	return ROMPANEL_REDRAW;
}

rompanel_action_t rompanel_input(rompanel_t *p, uint8_t c, uint32_t now_ms) {
	panel_key_t key = panel_keys_input(&p->keys, c, now_ms);
	if (key == PANEL_KEY_NONE) {
		return ROMPANEL_NONE;
	}
	if (p->browsing) {
		return browser_key(p, key, c);
	}
	bool had_message = p->message != NULL;
	p->message = NULL;
	rompanel_action_t a = key == PANEL_KEY_ESCAPE ? escape(p)
		: key == PANEL_KEY_BYTE ? byte_key(p, c)
		: p->typing ? ROMPANEL_NONE
		: cursor_key(p, key);
	return a == ROMPANEL_NONE && had_message ? ROMPANEL_REDRAW : a;
}

rompanel_action_t rompanel_tick(rompanel_t *p, uint32_t now_ms) {
	if (!panel_keys_tick(&p->keys, now_ms)) {
		return ROMPANEL_NONE;
	}
	return p->browsing ? browser_key(p, PANEL_KEY_ESCAPE, 0) : escape(p);
}

// ---- drawing

static const char *rom_text(const romslot_state_t *s) {
	switch (s->result) {
	case ROM_OK:
		return s->report.rom ? s->report.rom->name : "not one known";
	case ROM_NONE:
		return "";
	case ROM_MISSING:
		return "missing";
	case ROM_NO_ROOM:
		return "does not fit there";
	case ROM_NO_CARD:
		return "no card";
	default:
		return "cannot be read";
	}
}

static void draw_slot(const rompanel_t *p, screen_t *s, unsigned row, unsigned i, uint8_t fg, uint8_t bg) {
	const romslot_t *slot = &romslots_config()->slots[i];
	const romslot_choice_t *c = &p->choices[i];
	const romslot_state_t *st = &p->states[i];
	char text[SCREEN_MAX_COLS + 1];
	panel_draw_name(s, row, slot->label, i == p->slot, fg, bg);
	screen_puts(s, ON_COL, row, c->on ? "on" : "off", fg, bg);
	snprintf(text, sizeof text, "< %-*s >", ROM_FILE_MAX, c->file[0] ? c->file : "none");
	screen_puts(s, FILE_COL, row, text, i == p->slot ? bg : fg, i == p->slot ? fg : bg);
	uint32_t length = st->length ? st->length : slot->size;
	snprintf(text, sizeof text, "%04lX-%04lX%s", (unsigned long)c->address,
		(unsigned long)(c->address + length - 1), c->address == slot->address ? "" : "*");
	screen_puts(s, ADDRESS_COL, row, text, fg, bg);
	screen_puts(s, ROM_COL, row, rom_text(st), fg, bg);
}

// The first later slot that takes some of the selected one's addresses, or
// the first earlier one it takes some of: n if none.
static unsigned overlap(const rompanel_t *p) {
	const unsigned n = romslots_config()->n;
	const romslot_state_t *a = &p->states[p->slot];
	for (unsigned i = 0; i < n; ++i) {
		const romslot_state_t *b = &p->states[i];
		if (i != p->slot && a->on && b->on && a->length && b->length && a->address < b->address + b->length &&
			b->address < a->address + a->length) {
			return i;
		}
	}
	return n;
}

// The two rows about the selected slot: what it is for; then the message,
// what it overlaps, or its file.
static void draw_about(const rompanel_t *p, screen_t *s, unsigned row, uint8_t fg, uint8_t bg) {
	const romslots_config_t *config = romslots_config();
	const romslot_t *slot = &config->slots[p->slot];
	const romslot_state_t *st = &p->states[p->slot];
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, "%s: by default %s, %lu bytes at %04lX%s", slot->what,
		slot->file ? slot->file : "none", (unsigned long)slot->size, (unsigned long)slot->address,
		slot->needed ? "; needed" : slot->off ? ", off" : "");
	screen_puts(s, SLOT_COL, row, text, fg, bg);
	unsigned other = overlap(p);
	if (p->typing && !p->message) {
		snprintf(text, sizeof text, "Address of %s, hex: %s_  (Return sets it, empty: the default)", slot->label,
			p->address);
	} else if (p->message) {
		snprintf(text, sizeof text, "%s", p->message);
	} else if (other < config->n) {
		snprintf(text, sizeof text, "%s overlaps %s: where they meet, %s is what is there", slot->label,
			config->slots[other].label, config->slots[other > p->slot ? other : p->slot].label);
	} else if (st->result == ROM_MISSING) {
		snprintf(text, sizeof text, "%s is not in %s on the card", st->report.file, drives_dir());
	} else if (st->report.file[0]) {
		const char *fit = st->report.size > slot->size ? ", longer than the slot"
			: st->report.size < slot->size ? ", the rest padded" : "";
		snprintf(text, sizeof text, "%s: %lu bytes%s, CRC-32 %08lx", st->report.file, (unsigned long)st->report.size,
			fit, (unsigned long)st->report.crc);
	} else {
		return;
	}
	screen_puts(s, SLOT_COL, row + 1, text, fg, bg);
}

void rompanel_draw(const rompanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	const romslots_config_t *config = romslots_config();
	screen_frame(s, top, ROMPANEL_ROWS, config->title, fg, bg, border);
	if (p->browsing) {
		rombrowser_draw(&p->browser, s, top + 1, ROMPANEL_ROWS - 2, fg, bg);
		return;
	}
	screen_puts(s, SLOT_COL, top + 1, "Slot", fg, bg);
	screen_puts(s, FILE_COL, top + 1, "File", fg, bg);
	screen_puts(s, ADDRESS_COL, top + 1, "Address", fg, bg);
	screen_puts(s, ROM_COL, top + 1, "ROM", fg, bg);
	for (unsigned i = 0; i < config->n; ++i) {
		draw_slot(p, s, top + 2 + i, i, fg, bg);
	}
	draw_about(p, s, top + 2 + ROMSLOTS_MAX, fg, bg);
	screen_puts(s, PANEL_LEFT, top + ROMPANEL_ROWS - 3,
		" Up/Down slot   Left/Right file   Space on or off   A address   Return save", fg, bg);
	screen_puts(s, PANEL_LEFT, top + ROMPANEL_ROWS - 2, " C copy files from a USB stick   R all back to the defaults   Esc back", fg, bg);
}
