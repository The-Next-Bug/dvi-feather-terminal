#include "demobox.h"

#include <stdio.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "font.h"
#include "runner.h"
#include "w_storage.h"

// ---- its ROMs, rom_gen.py's: the main one where it starts, and option
// ROMs, looked for through the rest of their address space as a PC does

#define ROM_BASE 0x8000u
#define ROM_SPACE 0x8000u
#define ROM_SIZE 2048 // a slot's; option ROMs start at multiples of it
#define ROM_COLORS 16 // five, RGB565, low byte first
#define ROM_TEXT 32

static uint8_t rom_space[ROM_SPACE];
static const char main_magic[12] = "DEMOBOX ROM", option_magic[12] = "DEMOBOX OPT";
static const rom_t main_versions[] = {
	{"version 1.1", ROM_SIZE, 0xbc53b4dd},
	{"version 1.0", ROM_SIZE, 0x993aae01},
};
static const rom_t option_versions[] = {
	{"option 1.0", 1024, 0xb183540f},
};
static const romslot_t rom_slots[] = {
	{"MAIN", "The main ROM", ROM_BASE, ROM_SIZE, "BOX11.ROM", main_versions, sizeof main_versions / sizeof main_versions[0],
		.needed = true},
	{"OPT", "An option ROM", 0xc000, ROM_SIZE, "OPTION.ROM", option_versions,
		sizeof option_versions / sizeof option_versions[0], .needed = false},
};
static const romslots_config_t roms = {
	.title = "The demo machine's ROMs",
	.slots = rom_slots,
	.n = sizeof rom_slots / sizeof rom_slots[0],
	.memory = rom_space,
	.base = ROM_BASE,
	.size = ROM_SPACE,
};

// ---- its disks

#define FLOPPY_SECTOR 256
#define HARD_SECTOR 512

static const drives_geometry_t geometry[] = {
	[DEMOBOX_FLOPPY - 1] = DRIVES_GEOMETRY("160 KB floppy", "160", 40, 1, 16, FLOPPY_SECTOR, 1, true),
	[DEMOBOX_HARD - 1] = DRIVES_GEOMETRY("5 MB hard disk", "5MB", 160, 4, 16, HARD_SECTOR, 0, true),
};
static const drives_slot_t slots[] = {
	{"A", DRIVES_TAKES(DEMOBOX_FLOPPY), .unit = DEMOBOX_UNIT_FLOPPY},
	{"HD0", DRIVES_TAKES(DEMOBOX_HARD), .unit = DEMOBOX_UNIT_HARD, .fixed = true},
};
const drives_config_t demobox_disks = {
	.dir = "/DEMOBOX",
	.ext = "IMG",
	.drives = sizeof slots / sizeof slots[0],
	.formats = sizeof geometry / sizeof geometry[0],
	.blank = 0,
	.geometry = geometry,
	.slots = slots,
};

// ---- its screen: a character and an attribute (colors) a cell

enum { BACKGROUND, BORDER, TEXT, BRIGHT, DIM, COLORS };

static uint8_t vmem[4096];
static uint16_t lut[16];
static uint16_t font[FONT_GLYPHS * FONT_12X24_HEIGHT];
static uint32_t decoded[DEMOBOX_COLS * DEMOBOX_ROWS];
static gfx_cells_t cells;

#define HEAD_ROW 0 // the ROM's lines
#define HEAD_ROWS 2
#define OPTION_ROW 2 // the option ROM's
#define TIME_ROW 4
#define STARTS_ROW 5
#define HARD_ROW 7
#define FLOPPY_ROW 8
#define NOTES_ROW 10
#define INPUT_ROW (NOTES_ROW + DEMOBOX_NOTES + 1)
#define HELP_ROW (INPUT_ROW + 2)
_Static_assert(HELP_ROW < DEMOBOX_ROWS, "the help is on the screen");

// text on row from col on, the rest of the row blank.
static void put_line(unsigned col, unsigned row, const char *text, unsigned color) {
	uint8_t *cell = vmem + 2 * (row * DEMOBOX_COLS + col);
	for (unsigned c = col; c < DEMOBOX_COLS; ++c) {
		*cell++ = *text ? (uint8_t)*text++ : ' ';
		*cell++ = (uint8_t)(BACKGROUND << 4 | color);
	}
}

char demobox_char(unsigned col, unsigned row) {
	return (char)vmem[2 * (row * DEMOBOX_COLS + col)];
}

gfx_cells_t *demobox_video(unsigned w, unsigned h, unsigned bottom) {
	// The terminal's font for this width, in SRAM: core 1 must not read flash.
	unsigned rows = w >= 1024 ? FONT_12X24_HEIGHT : w >= 800 ? FONT_10X20_HEIGHT : FONT_8X16_HEIGHT;
	const uint16_t *src = w >= 1024 ? font_12x24 : w >= 800 ? font_10x20 : font_9x16;
	for (unsigned i = 0; i < FONT_GLYPHS * rows; ++i) {
		font[i] = w == 640 ? font_8x16[i] : src[i];
	}
	uint8_t cell_w = (uint8_t)(w / DEMOBOX_COLS);
	cells = (gfx_cells_t){
		.mem = vmem, .mem_mask = sizeof vmem - 1, .cols = DEMOBOX_COLS, .rows = DEMOBOX_ROWS,
		.stride = 2 * DEMOBOX_COLS, .cell_bytes = 2, .font = font, .font_rows = (uint8_t)rows,
		.glyph_w = cell_w, .cell_w = cell_w, .cursor_row = INPUT_ROW,
		.cursor_col = cells.cursor_col, // where draw_note put it: the machine starts before its video
		.cursor_top = (uint8_t)(rows - 3),
		.cursor_bottom = (uint8_t)(rows - 2), .lut = lut, .decoded = decoded,
	};
	gfx_place_center(&cells.place, w, h - bottom, (unsigned)DEMOBOX_COLS * cell_w, DEMOBOX_ROWS * rows, 1, 1);
	cells.place.out_h = (uint16_t)h;
	cells.place.border = lut[BORDER];
	gfx_cells_refresh(&cells);
	return &cells;
}

// ---- what it does

#define TICK_HZ 10
#define NOTE_MAX 70 // characters, with its NUL well within a sector

static runner_t runner;
static runner_event_t tick_event;
static uint32_t ticks, resets, cold_boots;
static speaker_t speaker;
static runner_event_t speaker_event;
static char note[NOTE_MAX + 1]; // being typed; a reset keeps it, as memory
static unsigned note_len;

static char notes[DEMOBOX_NOTES][FLOPPY_SECTOR]; // as on the floppy, a sector each
static uint8_t notes_mounts; // drives_mounts when they were read
static bool notes_there;

// Its memory's copy of the fixed disk's first sector.
static uint8_t hard[HARD_SECTOR];
static const char hard_magic[8] = "DEMOBOX";

// ---- its speaker: on or off, switched by an event as a timer chip would

typedef struct {
	uint16_t hz, ms; // whole periods of it; hz 0 ends a sound
} tone_t;
static const tone_t click[] = {{1000, 1}, {0, 0}};
static const tone_t written[] = {{523, 80}, {659, 80}, {784, 80}, {1047, 240}, {0, 0}}; // C E G C

static const tone_t *tones;  // what comes after this one
static unsigned changes;     // left of this one, the next to 1 if even
static uint32_t half_ns;

speaker_t *demobox_speaker(void) {
	return &speaker;
}

// The event's own time, not the time it is called: that is in steps of the
// main loop's passes.
static void on_speaker(void) {
	const uint64_t at = speaker_event.at;
	if (!changes) {
		if (!tones->hz) {
			return;
		}
		half_ns = 500000000u / tones->hz;
		changes = 2u * (tones->hz * tones->ms / 1000u);
		++tones;
	}
	speaker_level(&speaker, at, changes % 2 ? 0 : SPEAKER_ONE);
	--changes;
	runner_at(&runner, &speaker_event, at + half_ns, 0);
}

static void play(const tone_t *sound) {
	tones = sound;
	changes = 0;
	runner_at(&runner, &speaker_event, runner.time_ns, 0);
}

static void quiet(void) {
	runner_cancel(&runner, &speaker_event);
	speaker_level(&speaker, runner.time_ns, 0);
}

// ---- what it draws

static void draw_time(void) {
	char text[DEMOBOX_COLS + 1];
	snprintf(text, sizeof text, "Running for %lu.%lu s", (unsigned long)(ticks / TICK_HZ),
		(unsigned long)(ticks % TICK_HZ * 10 / TICK_HZ));
	put_line(1, TIME_ROW, text, TEXT);
}

static void draw_note(void) {
	char text[NOTE_MAX + 3];
	snprintf(text, sizeof text, "> %s", note);
	put_line(1, INPUT_ROW, text, BRIGHT);
	cells.cursor_col = (int16_t)(3 + note_len);
}

// A drive's line: its label, then what is in it, or why it cannot be used.
static void draw_drive(unsigned row, unsigned unit, uint8_t status, const char *more) {
	unsigned d = drives_of_unit(unit);
	const char *name = drives_name(d);
	char text[DEMOBOX_COLS + 1];
	if (!name) {
		snprintf(text, sizeof text, "%s: no disk", drives_slot(d)->label);
	} else if (status != DRIVES_ST_OK) {
		snprintf(text, sizeof text, "%s: %s: disk error %u", drives_slot(d)->label, name, status);
	} else {
		snprintf(text, sizeof text, "%s: %s, a %s%s", drives_slot(d)->label, name,
			drives_geometry(drives_format(d))->name, more);
	}
	put_line(1, row, text, name ? TEXT : DIM);
}

// The fixed disk's count of starts, one more.
static void hard_start(void) {
	unsigned d = drives_of_unit(DEMOBOX_UNIT_HARD);
	uint8_t status = drives_read_sector(d, 0, 0, 0, hard, sizeof hard, NULL);
	uint32_t starts = 0;
	if (status == DRIVES_ST_OK) {
		if (memcmp(hard, hard_magic, sizeof hard_magic) == 0) {
			memcpy(&starts, hard + sizeof hard_magic, sizeof starts);
		} else {
			memcpy(hard, hard_magic, sizeof hard_magic);
		}
		++starts;
		memcpy(hard + sizeof hard_magic, &starts, sizeof starts);
		status = drives_write_sector(d, 0, 0, 0, hard, NULL);
	}
	char more[40];
	snprintf(more, sizeof more, ", started from %lu time%s", (unsigned long)starts, starts == 1 ? "" : "s");
	draw_drive(HARD_ROW, DEMOBOX_UNIT_HARD, status, more);
}

static void draw_notes(uint8_t status) {
	draw_drive(FLOPPY_ROW, DEMOBOX_UNIT_FLOPPY, status, ", its notes:");
	for (unsigned i = 0; i < DEMOBOX_NOTES; ++i) {
		put_line(3, NOTES_ROW + i, notes[i], TEXT);
	}
}

// The floppy's notes: after a start, and when another was put in.
static void notes_read(void) {
	unsigned d = drives_of_unit(DEMOBOX_UNIT_FLOPPY);
	notes_mounts = drives_mounts(d);
	notes_there = drives_name(d) != NULL;
	uint8_t status = DRIVES_ST_OK;
	memset(notes, 0, sizeof notes);
	for (unsigned i = 0; notes_there && status == DRIVES_ST_OK && i < DEMOBOX_NOTES; ++i) {
		status = drives_read_sector(d, 0, 0, i + 1, (uint8_t *)notes[i], FLOPPY_SECTOR, NULL);
		notes[i][NOTE_MAX] = 0;
	}
	draw_notes(status);
}

// Return: the note on the floppy, after the last; with no room the oldest
// goes. False if it could not be written.
static bool note_write(void) {
	unsigned i = 0;
	while (i < DEMOBOX_NOTES && notes[i][0]) {
		++i;
	}
	unsigned from = i;
	if (i == DEMOBOX_NOTES) {
		memmove(notes[0], notes[1], sizeof notes - sizeof notes[0]);
		from = 0;
		--i;
	}
	memset(notes[i], 0, sizeof notes[i]);
	memcpy(notes[i], note, note_len);
	uint8_t status = DRIVES_ST_OK;
	for (; from <= i && status == DRIVES_ST_OK; ++from) {
		status = drives_write_sector(drives_of_unit(DEMOBOX_UNIT_FLOPPY), 0, 0, from + 1,
			(const uint8_t *)notes[from], NULL);
	}
	draw_notes(status);
	return status == DRIVES_ST_OK;
}

static void on_tick(void) {
	++ticks;
	draw_time();
	cells.cursor_hidden = ticks / (TICK_HZ / 2) & 1;
	unsigned d = drives_of_unit(DEMOBOX_UNIT_FLOPPY);
	if (notes_mounts != drives_mounts(d) || notes_there != (drives_name(d) != NULL)) {
		notes_read();
	}
}

// ---- its keyboard: letters (capitals), digits, the space, a few signs

#define USAGE_A 0x04
#define USAGE_1 0x1e
#define USAGE_0 0x27
#define USAGE_RETURN 0x28
#define USAGE_BACKSPACE 0x2a
#define USAGE_SPACE 0x2c
#define USAGE_COMMA 0x36
#define USAGE_PERIOD 0x37

static uint8_t keys[16]; // usages
static unsigned keys_head, keys_tail;

void demobox_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	unsigned next = (keys_tail + 1) % sizeof keys;
	if (ev->down && next != keys_head) {
		keys[keys_tail] = ev->usage;
		keys_tail = next;
	}
}

static void type(uint8_t usage) {
	const unsigned len = note_len;
	char c = 0;
	if (usage >= USAGE_A && usage < USAGE_1) {
		c = (char)('A' + usage - USAGE_A);
	} else if (usage >= USAGE_1 && usage < USAGE_0) {
		c = (char)('1' + usage - USAGE_1);
	} else if (usage == USAGE_0) {
		c = '0';
	} else if (usage == USAGE_SPACE) {
		c = ' ';
	} else if (usage == USAGE_COMMA) {
		c = ',';
	} else if (usage == USAGE_PERIOD) {
		c = '.';
	} else if (usage == USAGE_BACKSPACE && note_len) {
		note[--note_len] = 0;
	} else if (usage == USAGE_RETURN && note_len && notes_there) {
		if (note_write()) {
			play(written);
		}
		memset(note, 0, sizeof note);
		note_len = 0;
		draw_note();
		return;
	}
	if (c && note_len < NOTE_MAX) {
		note[note_len++] = c;
	}
	if (note_len != len && !speaker_event.queued) { // over a tune the keys are silent
		play(click);
	}
	draw_note();
}

// ---- starting it

static runner_cpu_state_t no_cpu(uint32_t cycles, uint32_t *done) {
	(void)cycles;
	*done = 0;
	return RUNNER_CPU_WAITING; // for the next interrupt
}
static runner_cpu_t cpu = {.run = no_cpu};

// Text of a ROM, which may be any file: printable characters, up to the
// space's end. Returns where the next one starts.
static uint32_t put_rom_line(unsigned row, uint32_t at, unsigned color) {
	char text[DEMOBOX_COLS + 1];
	unsigned n = 0;
	while (at < ROM_SPACE && rom_space[at] >= ' ' && rom_space[at] < 0x7f && n < DEMOBOX_COLS - 1) {
		text[n++] = (char)rom_space[at++];
	}
	text[n] = '\0';
	put_line(1, row, text, color);
	return at + 1;
}

// What the CPU would do: run the ROM where it starts, and the first option
// ROM there is. Without a program there, plain colors and a word about it.
static void boot_roms(void) {
	if (memcmp(rom_space, main_magic, sizeof main_magic) != 0) {
		static const uint16_t plain[COLORS] = {0x0000, 0x0000, 0xc618, 0xffff, 0x7bef};
		memcpy(lut, plain, sizeof plain);
		put_line(1, HEAD_ROW, "There is no program of this machine's at 8000.", BRIGHT);
	} else {
		for (unsigned i = 0; i < COLORS; ++i) {
			lut[i] = (uint16_t)(rom_space[ROM_COLORS + 2 * i] | rom_space[ROM_COLORS + 2 * i + 1] << 8);
		}
		uint32_t at = ROM_TEXT;
		for (unsigned i = 0; i < HEAD_ROWS; ++i) {
			at = put_rom_line(HEAD_ROW + i, at, i ? TEXT : BRIGHT);
		}
	}
	cells.place.border = lut[BORDER];
	for (uint32_t at = 0; at < ROM_SPACE; at += ROM_SIZE) {
		if (memcmp(rom_space + at, option_magic, sizeof option_magic) == 0) {
			char where[8];
			(void)put_rom_line(OPTION_ROW, at + ROM_TEXT, TEXT);
			snprintf(where, sizeof where, "%04lX:", (unsigned long)(ROM_BASE + at));
			for (unsigned i = 0; where[i]; ++i) { // over the blanks its text starts with
				vmem[2 * (OPTION_ROW * DEMOBOX_COLS + 1 + i)] = (uint8_t)where[i];
			}
			break;
		}
	}
}

static void boot(void) {
	quiet();
	for (unsigned row = 0; row < DEMOBOX_ROWS; ++row) {
		put_line(0, row, "", TEXT);
	}
	boot_roms();
	char text[DEMOBOX_COLS + 1];
	snprintf(text, sizeof text, "Resets since the cold boot: %lu; cold boots: %lu", (unsigned long)resets,
		(unsigned long)cold_boots);
	put_line(1, STARTS_ROW, text, TEXT);
	put_line(1, HELP_ROW, "Type a note, Return writes it on the floppy. Ctrl+Alt+Del for 2 s: set-up.", DIM);
	hard_start();
	notes_read();
	draw_note();
	ticks = 0;
	draw_time();
	keys_head = keys_tail;
	runner_at(&runner, &tick_event, runner_time(&runner, 0) + 1000000000u / TICK_HZ, 1000000000u / TICK_HZ);
}

static void reset(void) {
	++resets;
	boot();
}

// As from power-on: its memory is gone. The count is the demonstration's.
static void cold_boot(void) {
	++cold_boots;
	resets = 0;
	memset(note, 0, sizeof note);
	note_len = 0;
	boot();
}

void demobox_start(uint64_t (*clock_us)(void)) {
	cpu.clock_us = clock_us;
	runner_init(&runner, &cpu);
	memset(&tick_event, 0, sizeof tick_event);
	tick_event.fn = on_tick;
	memset(&speaker_event, 0, sizeof speaker_event);
	speaker_event.fn = on_speaker;
	speaker_init(&speaker);
	cold_boots = 0;
	cold_boot();
}

void demobox_run(uint32_t max_us) {
	while (keys_head != keys_tail) {
		type(keys[keys_head]);
		keys_head = (keys_head + 1) % sizeof keys;
	}
	runner_run(&runner, max_us);
	speaker_advance(&speaker, runner.time_ns);
	gfx_cells_refresh(&cells);
}

const shell_machine_t demobox_machine = {
	.disks = {
		.drives_title = "The demo machine's drives",
		.disks_title = "The demo machine's disks",
		.no_disks = "No disks in /DEMOBOX yet: N makes one",
	},
	.reset = reset,
	.cold_boot = cold_boot,
	.roms = &roms,
};

// ---- its set-up (bd o62.12.1): the platform's widgets, the Storage tab for
// its drives and ROMs, and its reset and cold boot on the Machine tab. It
// has no settings of its own, so no section of its own either.

enum { ACTION_RESET, ACTION_COLD_BOOT };

static const bios_field_t machine_fields[] = {
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = ACTION_RESET,
		.help = "As its reset button, when set-up closes: a note being typed stays."},
	{.kind = BIOS_FIELD_ACTION, .name = "Cold boot", .id = ACTION_COLD_BOOT,
		.help = "As from power-on, its ROMs loaded again, when set-up closes."},
};

static void machine_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	bios_after(b, id == ACTION_COLD_BOOT ? BIOS_AFTER_COLD_BOOT : BIOS_AFTER_RESET);
	bios_message(b, id == ACTION_COLD_BOOT ? "Done: the machine boots cold when set-up closes."
		: "Done: the machine resets when set-up closes.");
}

static const bios_widget_t machine_widget = {
	.title = "The demo machine",
	.tab = BIOS_TAB_MACHINE,
	.pane = {.fields = machine_fields, .n = COUNT(machine_fields)},
	.action = machine_action,
};

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_storage_widget, // its drives and ROMs (the shell's card)
	&machine_widget,
};

const bios_config_t demobox_bios = {
	.title = "demobox set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true,
};
