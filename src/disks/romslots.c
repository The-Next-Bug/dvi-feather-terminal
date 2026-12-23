#include "romslots.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drives.h"
#include "dvt_macros.h"
#include "ff.h"

static const romslots_config_t *config;
static romslot_state_t states[ROMSLOTS_MAX];
static bool failed[ROMSLOTS_MAX];

void romslots_init(const romslots_config_t *c) {
	config = c;
	memset(states, 0, sizeof states);
	memset(failed, 0, sizeof failed);
}

const romslots_config_t *romslots_config(void) {
	return config;
}

void romslots_defaults(romslot_choice_t choices[ROMSLOTS_MAX]) {
	memset(choices, 0, ROMSLOTS_MAX * sizeof choices[0]);
	for (unsigned i = 0; i < config->n; ++i) {
		snprintf(choices[i].file, sizeof choices[i].file, "%s", config->slots[i].file ? config->slots[i].file : "");
		choices[i].address = config->slots[i].address;
		choices[i].on = config->slots[i].needed || !config->slots[i].off;
	}
}

// ---- ROMS.CFG

static void config_path(char path[DRIVES_PATH_MAX]) {
	snprintf(path, DRIVES_PATH_MAX, "%s/ROMS.CFG", drives_dir());
}

// The next field of *p, up to a comma, without the blanks around it and in
// capitals; "" past the last.
static char *field(char **p) {
	char *s = *p, *end = s + strcspn(s, ",");
	*p = *end ? end + 1 : end;
	*end = '\0';
	s += strspn(s, " \t");
	for (end = s + strlen(s); end > s && (end[-1] == ' ' || end[-1] == '\t'); --end) {
		end[-1] = '\0';
	}
	for (char *c = s; *c; ++c) {
		*c = (char)toupper((unsigned char)*c);
	}
	return s;
}

// A line; as it may be edited by hand, what makes no sense is left as it is
// by default.
static void read_line(char *line, romslot_choice_t choices[ROMSLOTS_MAX]) {
	char *equals = strchr(line, '=');
	if (!equals) {
		return;
	}
	*equals = '\0';
	const char *label = field(&line);
	unsigned i = 0;
	while (i < config->n && strcmp(config->slots[i].label, label) != 0) {
		++i;
	}
	if (i == config->n) {
		return;
	}
	char *rest = equals + 1;
	const char *file = field(&rest);
	if (strlen(file) <= ROM_FILE_MAX && !strpbrk(file, "/\\:")) {
		strcpy(choices[i].file, file);
	}
	const char *address = field(&rest);
	char *end;
	unsigned long a = strtoul(address, &end, 16);
	if (end != address && !*end) {
		choices[i].address = (uint32_t)a;
	}
	const char *on = field(&rest);
	if (!config->slots[i].needed && (strcmp(on, "ON") == 0 || strcmp(on, "OFF") == 0)) {
		choices[i].on = on[1] == 'N';
	}
}

// Twice what a line we write takes.
#define CONFIG_TEXT (ROMSLOTS_MAX * 64)

// A slot's line as written: LABEL=FILE,ADDRESS,ON, the address empty where it
// is the slot's own.
static size_t write_line(char *text, size_t size, const char *prefix, unsigned i, const romslot_choice_t *c) {
	char address[12] = "";
	if (c->address != config->slots[i].address) {
		snprintf(address, sizeof address, "%04lX", (unsigned long)c->address);
	}
	int n = snprintf(text, size, "%s%s=%s,%s,%s\r\n", prefix, config->slots[i].label, c->file, address,
		c->on ? "ON" : "OFF");
	return n < 0 ? 0 : (size_t)n < size ? (size_t)n : size - 1;
}

// A set file's text, read and written: static, as core 0's stack is small;
// in the PSRAM where there is one.
static char set_text[DRIVES_SET_TEXT + 1] DVT_PSRAM_BSS(romslots);

// Whether a line starts with the set's ROM prefix (in capitals or not).
static bool rom_line(const char *line) {
	for (const char *p = ROMSLOTS_SET_PREFIX; *p; ++p, ++line) {
		if (toupper((unsigned char)*line) != *p) {
			return false;
		}
	}
	return true;
}

bool romslots_set_read(const char *set, romslot_choice_t choices[ROMSLOTS_MAX]) {
	char path[DRIVES_PATH_MAX];
	FIL f;
	romslots_defaults(choices);
	if (!config || !drives_set_path(path, set) || f_open(&f, path, FA_READ) != FR_OK) {
		return false;
	}
	UINT n = 0;
	f_read(&f, set_text, DRIVES_SET_TEXT, &n);
	f_close(&f);
	set_text[n] = '\0';
	bool any = false;
	for (char *p = set_text; *p;) {
		char *line = p;
		p += strcspn(p, "\r\n");
		if (*p) {
			*p++ = '\0';
		}
		if (rom_line(line)) {
			any = true;
			read_line(line + sizeof ROMSLOTS_SET_PREFIX - 1, choices);
		}
	}
	return any;
}

bool romslots_set_write(const char *set, const romslot_choice_t choices[ROMSLOTS_MAX]) {
	char path[DRIVES_PATH_MAX];
	if (!config || !drives_set_path(path, set)) {
		return false;
	}
	FIL f;
	size_t n = 0;
	if (f_open(&f, path, FA_READ) == FR_OK) { // its other lines first, as they are
		UINT got = 0;
		f_read(&f, set_text, DRIVES_SET_TEXT, &got);
		f_close(&f);
		set_text[got] = '\0';
		for (size_t at = 0; at < got;) {
			size_t len = strcspn(set_text + at, "\r\n");
			if (len && !rom_line(set_text + at)) {
				memmove(set_text + n, set_text + at, len);
				n += len;
				set_text[n++] = '\r';
				set_text[n++] = '\n';
			}
			at += len;
			at += strspn(set_text + at, "\r\n");
		}
	} else {
		char dir[DRIVES_PATH_MAX];
		snprintf(dir, sizeof dir, "%s/SETS", drives_dir());
		FRESULT r = f_mkdir(dir);
		if (r != FR_OK && r != FR_EXIST) {
			return false;
		}
	}
	for (unsigned i = 0; i < config->n && n < DRIVES_SET_TEXT; ++i) {
		n += write_line(set_text + n, DRIVES_SET_TEXT + 1 - n, ROMSLOTS_SET_PREFIX, i, &choices[i]);
	}
	UINT written;
	if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
		return false;
	}
	bool ok = f_write(&f, set_text, (UINT)n, &written) == FR_OK && written == n;
	return f_close(&f) == FR_OK && ok;
}

void romslots_read(romslot_choice_t choices[ROMSLOTS_MAX]) {
	char path[DRIVES_PATH_MAX];
	FIL f;
	romslots_defaults(choices);
	config_path(path);
	if (f_open(&f, path, FA_READ) != FR_OK) {
		return;
	}
	char text[CONFIG_TEXT + 1];
	UINT n = 0;
	f_read(&f, text, CONFIG_TEXT, &n);
	f_close(&f);
	text[n] = '\0';
	for (char *p = text; *p;) {
		char *line = p;
		p += strcspn(p, "\r\n");
		if (*p) {
			*p++ = '\0';
		}
		read_line(line, choices);
	}
}

bool romslots_write(const romslot_choice_t choices[ROMSLOTS_MAX]) {
	romslot_choice_t defaults[ROMSLOTS_MAX];
	char path[DRIVES_PATH_MAX], text[CONFIG_TEXT + 1];
	size_t n = 0;
	romslots_defaults(defaults);
	for (unsigned i = 0; i < config->n; ++i) {
		const romslot_choice_t *c = &choices[i], *d = &defaults[i];
		if (strcmp(c->file, d->file) == 0 && c->address == d->address && c->on == d->on) {
			continue;
		}
		n += write_line(text + n, sizeof text - n, "", i, c);
	}
	config_path(path);
	if (!n) {
		FRESULT r = f_unlink(path);
		return r == FR_OK || r == FR_NO_FILE;
	}
	FIL f;
	UINT written;
	if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
		return false;
	}
	bool ok = f_write(&f, text, (UINT)n, &written) == FR_OK && written == n;
	return f_close(&f) == FR_OK && ok;
}

// ---- loading

void romslots_look(unsigned n, const romslot_choice_t *choice, romslot_state_t *state) {
	const romslot_t *slot = &config->slots[n];
	*state = (romslot_state_t){.on = choice->on, .address = choice->address};
	state->result = choice->file[0]
		? rom_identify(drives_dir(), choice->file, slot->known, slot->n_known, &state->report)
		: ROM_NONE;
	if (state->result != ROM_OK) {
		return;
	}
	// The file has to fit in what there is from its address on; padding is
	// only as long as that.
	uint32_t at = choice->address - config->base; // below base: past the end
	uint32_t room = at < config->size ? config->size - at : 0;
	if (state->report.size > room) {
		state->result = ROM_NO_ROOM;
		return;
	}
	state->length = state->report.size > slot->size ? state->report.size : slot->size;
	state->length = state->length < room ? state->length : room;
}

bool romslots_load(void) {
	romslot_choice_t choices[ROMSLOTS_MAX];
	bool ok = true;
	romslots_read(choices);
	memset(config->memory, 0xff, config->size);
	for (unsigned i = 0; i < config->n; ++i) {
		romslot_state_t *s = &states[i];
		failed[i] = false;
		if (!choices[i].on) {
			*s = (romslot_state_t){.address = choices[i].address};
			continue;
		}
		romslots_look(i, &choices[i], s);
		if (s->result == ROM_OK) {
			uint8_t *to = config->memory + (s->address - config->base);
			memset(to, 0xff, s->length);
			s->result = rom_read(drives_dir(), s->report.file, to, s->report.size);
		}
		if (s->result == ROM_OK) {
			continue;
		}
		s->length = 0;
		const romslot_t *slot = &config->slots[i];
		bool by_default = slot->file && strcmp(choices[i].file, slot->file) == 0;
		bool empty = !slot->needed && (s->result == ROM_NONE ||
			(by_default && (s->result == ROM_MISSING || s->result == ROM_NO_CARD)));
		failed[i] = !empty;
		ok &= empty;
	}
	return ok;
}

const romslot_state_t *romslots_state(unsigned n) {
	return &states[n];
}

bool romslots_failed(unsigned n) {
	return failed[n];
}

void romslots_message(char *text, size_t size, unsigned n) {
	const char *what = config->slots[n].what, *dir = drives_dir();
	const romslot_state_t *s = &states[n];
	const rom_report_t *r = &s->report;
	if (!s->on) {
		snprintf(text, size, "%s: off", what);
		return;
	}
	switch (s->result) {
	case ROM_OK:
		snprintf(text, size, "%s: %s (%s)", what, r->rom ? r->rom->name : "not one known", r->file);
		break;
	case ROM_NONE:
		snprintf(text, size, "%s: none chosen", what);
		break;
	case ROM_MISSING:
		snprintf(text, size, "%s: %s/%s is not on the card", what, dir, r->file);
		break;
	case ROM_NO_ROOM:
		snprintf(text, size, "%s: %s does not fit at %04lXh", what, r->file, (unsigned long)s->address);
		break;
	case ROM_NO_CARD:
		snprintf(text, size, "%s: no SD card to load %s from", what, r->file);
		break;
	case ROM_IO_ERROR:
		snprintf(text, size, "%s: the SD card could not be read", what);
		break;
	}
}
