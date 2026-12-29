// The Storage widget (w_storage.h, bd o62.4): drives, drive sets with their
// ROMs, the ROM slots, the disks on the card, ROM files from a stick.
#include "w_storage.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "drives.h"
#include "dvt_macros.h"
#include "romfile.h"
#include "romslots.h"

#define FILES_MAX 32 // ROM files offered, of the card or a folder of the stick
#define STICK_PATH_MAX 80 // the longest directory on the stick it goes into

// The rows' ids.
enum {
	ID_SET = 1,
	ID_DRIVE = 0x10,   // + the drive
	ID_ROM = 0x20,     // + the slot
	ID_ROM_MATCH = 0x28, // + the slot: which known ROM its file is, under it
	ID_SAVE_SET = 0x30,
	ID_SAVE_SET_YES, // the new set's name is taken: saved over it
	ID_SET_SAVE_YES, // the set in use saved again, as now picked
	ID_REMOVE_SET,
	ID_REMOVE_SET_YES,
	ID_DISK,
	ID_DISK_FORMAT,
	ID_RENAME,
	ID_DELETE,
	ID_DELETE_YES,
	ID_PROTECT,
	ID_FORMAT,
	ID_MAKE,
	ID_STICK,
	ID_REPLACE_YES,
	ID_CARD,
	ID_INSTALL,
	ID_INSTALL_YES,
	ID_FORMAT_CARD,
	ID_FORMAT_CARD_YES,
	ID_LOOK,
};

// The names typed: the widget's working struct, not stored (size 0).
typedef struct {
	char set[DRIVES_NAME_MAX + 1];
	char disk[DRIVES_NAME_MAX + 1];  // the disk picked's new name
	char blank[DRIVES_NAME_MAX + 1]; // a blank disk's
} storage_names_t;
static storage_names_t names;

static struct {
	const drivepanel_program_t *program; // the shell's
	drivepanel_t dp;                     // the drives, the images, the sets
	bool has_roms;
	romslot_choice_t roms[ROMSLOTS_MAX];  // picked
	romslot_choice_t saved[ROMSLOTS_MAX]; // in ROMS.CFG
	// Which ROM each slot's pick is, and the pick it was looked up for: that
	// reads the whole file, too slow for every time the row is drawn. NULL:
	// to be looked up.
	const char *match[ROMSLOTS_MAX];
	romslot_choice_t matched[ROMSLOTS_MAX];
	rom_file_t files[FILES_MAX]; // the ROM files on the card
	unsigned n_files;
	rom_file_t stick[FILES_MAX]; // the stick's folder: folders first
	unsigned n_stick, stick_at;
	char stick_dir[STICK_PATH_MAX + 1];
	bool stick_read;
	drives_format_t new_format;
	bios_t *b; // during a long job, to show it
	char message[80];
	// The set last put in or saved ("": none), and its ROM lines, to tell
	// when the drives and ROMs are not that set any more.
	char current[DRIVES_NAME_MAX + 1];
	romslot_choice_t current_roms[ROMSLOTS_MAX];
	bool current_has_roms;
} st DVT_PSRAM_BSS(w_storage); // set-up's, cold code only

static const char *say(bios_t *b, const char *fmt, const char *a, const char *c) {
	snprintf(st.message, sizeof st.message, fmt, a, c);
	bios_message(b, st.message);
	return st.message;
}

// ---- reading the card

static void read_rom_files(void) {
	st.n_files = 0;
	memset(st.match, 0, sizeof st.match); // a file may be another now
	const romslots_config_t *c = romslots_config();
	if (c && rom_files(drives_dir(), drives_ext(), c->size, false, st.files, FILES_MAX, &st.n_files) != ROM_OK) {
		st.n_files = 0;
	}
}

static int current_index(void);
static void set_current(const char *name);

// The card as it is; the set in use read again (the drives' set if none,
// or it is gone).
static void read_card(void) {
	drivepanel_open(&st.dp, st.program);
	st.has_roms = romslots_config() != NULL;
	if (st.has_roms) {
		romslots_read(st.saved);
		memcpy(st.roms, st.saved, sizeof st.roms);
		read_rom_files();
	}
	if (!st.new_format) {
		st.new_format = 1;
	}
	if (current_index() >= 0) {
		set_current(st.current);
	} else {
		set_current(st.dp.set >= 0 ? st.dp.sets[st.dp.set] : NULL);
	}
}

static bool drives_picked(void) {
	return memcmp(st.dp.choice, st.dp.mounted, sizeof st.dp.choice) != 0;
}

static bool roms_picked(void) {
	return st.has_roms && memcmp(st.roms, st.saved, sizeof st.roms) != 0;
}

// The drives as mounted, the ROMs as saved, read again; the picks kept. True
// if other ROMs are saved now (Install may do it), with none picked.
static bool reread(void) {
	int choice[DRIVES];
	memcpy(choice, st.dp.choice, sizeof choice);
	char picked[DRIVES][DRIVES_NAME_MAX + 1];
	for (unsigned d = 0; d < DRIVES; ++d) {
		strcpy(picked[d], choice[d] >= 0 ? st.dp.images[choice[d]] : "");
	}
	romslot_choice_t roms[ROMSLOTS_MAX];
	memcpy(roms, st.roms, sizeof roms);
	const bool had_picks = roms_picked();
	const unsigned disk = st.dp.disk;
	read_card();
	for (unsigned d = 0; d < DRIVES; ++d) {
		st.dp.choice[d] = -1;
		for (unsigned i = 0; picked[d][0] && i < st.dp.n_images; ++i) {
			if (strcmp(st.dp.images[i], picked[d]) == 0) {
				st.dp.choice[d] = (int)i;
			}
		}
	}
	st.dp.disk = disk < st.dp.n_images ? disk : 0;
	if (had_picks) {
		memcpy(st.roms, roms, sizeof roms);
		return false;
	}
	return st.has_roms && memcmp(roms, st.saved, sizeof roms) != 0;
}

// ---- the set in use: the one last put in or saved

static int current_index(void) {
	for (unsigned i = 0; st.current[0] && i < st.dp.n_sets; ++i) {
		if (strcmp(st.dp.sets[i], st.current) == 0) {
			return (int)i;
		}
	}
	return -1;
}

static void set_current(const char *name) {
	char copy[DRIVES_NAME_MAX + 1]; // name may be st.current itself
	snprintf(copy, sizeof copy, "%s", name ? name : "");
	strcpy(st.current, copy);
	st.current_has_roms = copy[0] && st.has_roms && romslots_set_read(copy, st.current_roms);
}

static bool same_rom(const romslot_choice_t *a, const romslot_choice_t *b) {
	return a->on == b->on && a->address == b->address && strcmp(a->file, b->file) == 0;
}

// The drives or ROMs picked are not the set in use any more.
static bool modified(void) {
	const int at = current_index();
	if (at < 0) {
		return false;
	}
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (st.dp.choice[d] != st.dp.set_choice[at][d]) {
			return true;
		}
	}
	for (unsigned i = 0; st.current_has_roms && i < romslots_config()->n; ++i) {
		if (!same_rom(&st.roms[i], &st.current_roms[i])) {
			return true;
		}
	}
	return false;
}

// The picks mounted and written: what was changed, and what the machine
// needs for it when set-up closes.
static void apply(bios_t *b) {
	bool failed = false;
	unsigned changed = 0;
	if (drives_picked()) {
		changed = drivepanel_apply(&st.dp, &failed);
		if (st.dp.restart) {
			bios_after(b, BIOS_AFTER_RESET);
		}
	}
	bool roms_failed = false;
	if (roms_picked()) {
		roms_failed = !romslots_write(st.roms);
		bios_after(b, BIOS_AFTER_COLD_BOOT);
		++changed;
	}
	read_card();
	bios_message(b, failed ? "A disk could not be mounted (not a disk image?)"
		: roms_failed          ? "ROMS.CFG could not be written (card full?)"
		: !changed             ? "No changes."
		: (b->after & BIOS_AFTER_COLD_BOOT) ? "Done: the machine boots cold when set-up closes."
		: (b->after & BIOS_AFTER_RESET)     ? "Done: the machine resets when set-up closes."
		                                    : "Done.");
}

// ---- the ROM slots' choices: off (a slot that may be), none, its default
// file, the ROM files on the card

#define ROM_CHOICES (FILES_MAX + 3)

static unsigned rom_choices(unsigned slot, romslot_choice_t out[ROM_CHOICES]) {
	const romslot_t *s = &romslots_config()->slots[slot];
	const uint32_t address = st.roms[slot].address;
	unsigned n = 0;
	if (!s->needed) {
		out[n++] = (romslot_choice_t){.on = false, .address = address};
	}
	out[n++] = (romslot_choice_t){.on = true, .address = address};
	if (s->file) {
		out[n] = (romslot_choice_t){.on = true, .address = address};
		snprintf(out[n].file, sizeof out[n].file, "%s", s->file);
		++n;
	}
	for (unsigned i = 0; i < st.n_files && n < ROM_CHOICES; ++i) {
		if (s->file && strcmp(st.files[i].name, s->file) == 0) {
			continue;
		}
		out[n] = (romslot_choice_t){.on = true, .address = address};
		snprintf(out[n].file, sizeof out[n].file, "%s", st.files[i].name);
		++n;
	}
	return n;
}

static void rom_step(unsigned slot, int dir) {
	static romslot_choice_t c[ROM_CHOICES]; // not on core 0's small stack
	const unsigned n = rom_choices(slot, c);
	const romslot_choice_t *now = &st.roms[slot];
	unsigned at = 0;
	while (at < n && !(c[at].on == now->on && (!now->on || strcmp(c[at].file, now->file) == 0))) {
		++at;
	}
	at = at == n ? 0 : (at + n + (unsigned)dir) % n;
	st.roms[slot] = c[at];
}

// ---- the stick's ROM files

static void read_stick(void) {
	st.n_stick = st.stick_at = 0;
	const romslots_config_t *c = romslots_config();
	if (!st.stick_dir[0]) {
		strcpy(st.stick_dir, "1:");
	}
	if (!c || rom_files(st.stick_dir, drives_ext(), c->size, true, st.stick, FILES_MAX, &st.n_stick) != ROM_OK) {
		st.n_stick = 0;
	}
	st.stick_read = true;
}

static bool stick_in(const bios_t *b) {
	const bios_board_t *board = bios_board(b);
	return board && board->stick && board->stick();
}

// Return on the stick's row: up a folder, into one, or the file copied.
static void stick_enter(bios_t *b, bool replace) {
	if (!stick_in(b)) {
		bios_message(b, "No USB stick.");
		return;
	}
	const bool top = strcmp(st.stick_dir, "1:") == 0;
	if (!top && st.stick_at == 0) { // ".."
		char *slash = strrchr(st.stick_dir, '/');
		*(slash && slash > st.stick_dir + 2 ? slash : st.stick_dir + 2) = '\0';
		read_stick();
		return;
	}
	const unsigned at = st.stick_at - (top ? 0u : 1u);
	if (at >= st.n_stick) {
		return;
	}
	const rom_file_t *f = &st.stick[at];
	if (!f->size) {
		size_t n = strlen(st.stick_dir);
		if (n + 1 + strlen(f->name) <= STICK_PATH_MAX) {
			snprintf(st.stick_dir + n, sizeof st.stick_dir - n, "/%s", f->name);
			read_stick();
		}
		return;
	}
	if (!replace && rom_there(drives_dir(), f->name)) {
		say(b, "%s is on the card: replace it? Y / N", f->name, "");
		bios_ask(b, &bios_storage_widget, st.message, ID_REPLACE_YES);
		return;
	}
	const rom_copy_t r = rom_copy(st.stick_dir, f->name, drives_dir());
	read_rom_files();
	if (r != ROM_COPY_OK) {
		say(b, r == ROM_COPY_READ ? "%s could not be read from the stick" : "%s could not be written to the card",
			f->name, "");
		return;
	}
	// A ROM in use copied over: the machine starts again with it.
	for (unsigned i = 0; i < romslots_config()->n; ++i) {
		if (st.saved[i].on && strcmp(st.saved[i].file, f->name) == 0) {
			bios_after(b, BIOS_AFTER_COLD_BOOT);
		}
	}
	say(b, "Copied %s to %s on the card.", f->name, drives_dir());
}

// ---- long jobs: the panel's progress shown as it goes

static void job_show(const drivepanel_t *p) {
	if (st.b) {
		bios_message(st.b, p->message_buf);
		bios_draw(st.b);
		const bios_board_t *board = bios_board(st.b);
		if (board && board->show) {
			board->show();
		}
	}
}

static drivepanel_progress_t progress = {.show = job_show}; // busy: bios_storage_init's

void bios_storage_init(const drivepanel_program_t *program, void (*busy)(void)) {
	st.program = program;
	progress.busy = busy;
}

// A drivepanel job, then the card read again, its message kept: the picks
// too, unless the card is another now (formatted, or looked at again).
static void job(bios_t *b, drivepanel_action_t a) {
	st.b = b;
	drivepanel_run(&st.dp, a, &progress);
	st.b = NULL;
	if (st.dp.restart) {
		bios_after(b, BIOS_AFTER_RESET);
	}
	if (st.dp.other_roms) {
		bios_after(b, BIOS_AFTER_COLD_BOOT);
	}
	snprintf(st.message, sizeof st.message, "%s", st.dp.message ? st.dp.message : "");
	if (a == DRIVEPANEL_FORMAT || a == DRIVEPANEL_LOOK_AGAIN) {
		read_card();
	} else if (reread()) {
		bios_after(b, BIOS_AFTER_COLD_BOOT);
	}
	bios_message(b, st.message);
}

// The drives and ROMs picked as set name (replacing one of that name),
// which is then the set in use.
static void save_set(bios_t *b, const char *name) {
	char saving[DRIVES_NAME_MAX + 1];
	snprintf(saving, sizeof saving, "%s", name);
	strcpy(st.dp.name, saving);
	drivepanel_save_set(&st.dp);
	const bool roms_ok = !st.has_roms || romslots_set_write(saving, st.roms);
	snprintf(st.message, sizeof st.message, "%s%s", st.dp.message, roms_ok ? "" : ", but not its ROMs");
	reread();
	set_current(saving);
	bios_message(b, st.message);
}

// The set the Set row shows: the one picked, else the one in use.
static int shown_set(void) {
	return st.dp.set >= 0 ? st.dp.set : current_index();
}

// A name typed, in capitals; false (and the message) if it cannot be one.
static bool name_typed(bios_t *b, const char *typed, const char *what) {
	char upper[DRIVES_NAME_MAX + 1];
	size_t n = strlen(typed);
	for (size_t i = 0; i <= n; ++i) {
		upper[i] = (char)toupper((unsigned char)typed[i]);
	}
	if (!drives_set_name_ok(upper)) {
		say(b, "Type a %s first: 1 to 8 letters and digits.", what, "");
		return false;
	}
	strcpy(st.dp.name, upper);
	return true;
}

// ---- the rows

static const bios_field_t disks_fields[] = {
	{.kind = BIOS_FIELD_LIST, .name = "Disk", .id = ID_DISK,
		.help = "The disk images on the card, and the drive each is in: Left and Right pick one."},
	{.kind = BIOS_FIELD_INFO, .name = "Its format", .id = ID_DISK_FORMAT},
	{.kind = BIOS_FIELD_TEXT, .name = "Rename to", .offset = BIOS_AT(storage_names_t, disk), .max = DRIVES_NAME_MAX,
		.flags = BIOS_ENTER, .id = ID_RENAME,
		.help = "A new name (8 letters and digits at most), then Return renames the disk picked. It stays in its "
			"drive, and its sets follow."},
	{.kind = BIOS_FIELD_ACTION, .name = "Delete it", .id = ID_DELETE,
		.help = "The disk picked off the card, after Y. A drive it is in is left empty."},
	{.kind = BIOS_FIELD_ACTION, .name = "Write protection", .id = ID_PROTECT, .flags = BIOS_SHOWS,
		.help = "Return turns the disk's write protection on or off."},
	{.kind = BIOS_FIELD_LIST, .name = "Blank disk's format", .id = ID_FORMAT,
		.help = "The format a blank disk is made in."},
	{.kind = BIOS_FIELD_TEXT, .name = "New blank disk", .offset = BIOS_AT(storage_names_t, blank),
		.max = DRIVES_NAME_MAX, .flags = BIOS_ENTER, .id = ID_MAKE,
		.help = "A name (8 letters and digits at most), then Return makes a blank disk of the format above. A "
			"large one takes a while."},
};
static const bios_pane_t disks_pane = {.title = "Disks on the card", .fields = disks_fields,
	.n = COUNT(disks_fields)};

static const bios_field_t stick_fields[] = {
	{.kind = BIOS_FIELD_LIST, .name = "On the stick", .id = ID_STICK,
		.help = "The files on the USB stick that can be ROMs, and its folders. Return copies a file to the card "
			"(asking first if it is there), or opens a folder."},
};
static const bios_pane_t stick_pane = {.title = "ROMs from a USB stick", .fields = stick_fields,
	.n = COUNT(stick_fields)};

static const bios_field_t card_fields[] = {
	{.kind = BIOS_FIELD_INFO, .name = "SD card", .id = ID_CARD},
	{.kind = BIOS_FIELD_ACTION, .name = "Install the built-in disks", .id = ID_INSTALL,
		.help = "Writes the machine's own disks (and ROMs, if it has any) to the card. Those there already are "
			"REPLACED: what was saved on them is lost (asked first). Other disks are kept."},
	{.kind = BIOS_FIELD_ACTION, .name = "Format the card", .id = ID_FORMAT_CARD,
		.help = "Everything on the card goes, every machine's disks too. Asked first."},
	{.kind = BIOS_FIELD_ACTION, .name = "Look at the card again", .id = ID_LOOK,
		.help = "After the card was taken out or another put in: the boards cannot tell by themselves."},
};
static const bios_pane_t card_pane = {.title = "The card", .fields = card_fields, .n = COUNT(card_fields)};

#define DRIVE_ROW(i) \
	{.kind = BIOS_FIELD_LIST, .name = "Drive", .id = ID_DRIVE + (i), \
		.help = "The disks on the card this drive takes, and none. A * marks a pick not in yet: Return (or F10) " \
			"puts the picks in."}
#define ROM_ROW(i) \
	{.kind = BIOS_FIELD_LIST, .name = "ROM", .id = ID_ROM + (i), \
		.help = "Off, none, the slot's own file, or another ROM file on the card; under it, which ROM that is. A * " \
			"marks a pick not kept yet: Return (or F10) keeps it, and the machine boots cold with it when set-up closes."}, \
	{.kind = BIOS_FIELD_INFO, .name = "", .id = ID_ROM_MATCH + (i), .flags = BIOS_WIDE}

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_LIST, .name = "Set", .id = ID_SET,
		.help = "The drive sets on the card: each picks the drives' disks, and the ROMs where it has them; what "
			"it lacks is said. A * marks a pick not in yet: Return (or F10) puts it in. Once the drives or ROMs "
			"are changed, the set says modified, and Return saves them over it."},
	DRIVE_ROW(0), DRIVE_ROW(1), DRIVE_ROW(2), DRIVE_ROW(3), DRIVE_ROW(4), DRIVE_ROW(5), DRIVE_ROW(6), DRIVE_ROW(7),
	ROM_ROW(0), ROM_ROW(1), ROM_ROW(2), ROM_ROW(3), ROM_ROW(4), ROM_ROW(5), ROM_ROW(6), ROM_ROW(7),
	{.kind = BIOS_FIELD_TEXT, .name = "Save as new set", .offset = BIOS_AT(storage_names_t, set),
		.max = DRIVES_NAME_MAX, .flags = BIOS_ENTER, .id = ID_SAVE_SET,
		.help = "Type a name (up to 8 letters and digits), then Return saves the disks picked and the ROMs as a "
			"set of that name, asking first if there is one."},
	{.kind = BIOS_FIELD_ACTION, .name = "Remove the set", .id = ID_REMOVE_SET,
		.help = "The set shown off the card, after Y. Its disks stay."},
	{.kind = BIOS_FIELD_PANE, .name = "Disks on the card", .pane = &disks_pane},
	{.kind = BIOS_FIELD_PANE, .name = "ROMs from a USB stick", .pane = &stick_pane},
	{.kind = BIOS_FIELD_PANE, .name = "The card", .pane = &card_pane},
};

static const char *card_problem(void) {
	return st.program && st.program->card_problem ? st.program->card_problem() : NULL;
}

static bool present(const bios_t *b) {
	(void)b;
	return st.program && drives_count();
}

static void storage_open(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	memset(&names, 0, sizeof names);
	st.stick_read = false;
	st.stick_dir[0] = '\0';
	read_card();
}

static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
	if (f->id >= ID_DRIVE && f->id < ID_DRIVE + DRIVES) {
		return f->id - ID_DRIVE < (int)drives_count();
	}
	if (f->id >= ID_ROM && f->id < ID_ROM + ROMSLOTS_MAX) {
		return st.has_roms && f->id - ID_ROM < (int)romslots_config()->n;
	}
	if (f->id >= ID_ROM_MATCH && f->id < ID_ROM_MATCH + ROMSLOTS_MAX) {
		const unsigned slot = (unsigned)(f->id - ID_ROM_MATCH);
		return st.has_roms && slot < romslots_config()->n && st.roms[slot].on && st.roms[slot].file[0] &&
			!card_problem();
	}
	if (f->pane == &stick_pane) {
		return st.has_roms;
	}
	switch (f->id) {
	case ID_REMOVE_SET:
		return shown_set() >= 0;
	case ID_PROTECT:
		return drives_can_protect();
	case ID_INSTALL:
		return st.program->install != NULL;
	case ID_FORMAT_CARD:
		return st.program->format != NULL;
	case ID_LOOK:
		return st.program->look_again != NULL;
	default:
		(void)b;
		return true;
	}
}

static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	(void)in_use;
	(void)n;
	const char *problem = card_problem();
	if (problem && f->id != ID_LOOK && f->kind != BIOS_FIELD_PANE && f->kind != BIOS_FIELD_INFO) {
		return problem;
	}
	if ((f->id == ID_DISK || f->id == ID_RENAME || f->id == ID_DELETE || f->id == ID_PROTECT) && !st.dp.n_images) {
		return "no disks on the card";
	}
	if (f->id == ID_STICK && !stick_in(b)) {
		return "no USB stick";
	}
	return NULL;
}

static void label(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *text, size_t n) {
	(void)b;
	(void)w;
	if (f->id >= ID_DRIVE && f->id < ID_DRIVE + DRIVES && drives_slot((unsigned)(f->id - ID_DRIVE))) {
		const drives_slot_t *slot = drives_slot((unsigned)(f->id - ID_DRIVE));
		snprintf(text, n, slot->what ? "Drive %s (%s)" : "Drive %s", slot->label, slot->what);
	} else if (f->id >= ID_ROM && f->id < ID_ROM + ROMSLOTS_MAX && st.has_roms) {
		snprintf(text, n, "%s", romslots_config()->slots[f->id - ID_ROM].what);
	}
}

static const char *image(int i) {
	return i >= 0 ? st.dp.images[i] : "none";
}

// Which ROM a slot's file is, or what is wrong with it: the row under the
// slot's (a known ROM's name is too long to go beside the file's).
static const char *rom_match(unsigned slot) {
	const romslot_choice_t *c = &st.roms[slot];
	if (!st.match[slot] || memcmp(c, &st.matched[slot], sizeof *c) != 0) {
		romslot_state_t s;
		romslots_look(slot, c, &s);
		st.matched[slot] = *c;
		st.match[slot] = s.result == ROM_MISSING ? "missing"
			: s.result == ROM_NO_ROOM            ? "no room"
			: s.result != ROM_OK                 ? "unreadable"
			: s.report.rom                       ? s.report.rom->name
			                                     : "unknown";
	}
	return st.match[slot];
}

static void info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	text[0] = '\0';
	if (id == ID_SET) {
		const int at = shown_set();
		snprintf(text, n, "%s", at >= 0 ? st.dp.sets[at] : st.dp.n_sets ? "none of them" : "no sets");
	} else if (id >= ID_DRIVE && id < ID_DRIVE + DRIVES) {
		snprintf(text, n, "%s", image(st.dp.choice[id - ID_DRIVE]));
	} else if (id >= ID_ROM && id < ID_ROM + ROMSLOTS_MAX) {
		const romslot_choice_t *c = &st.roms[id - ID_ROM];
		snprintf(text, n, "%s", !c->on ? "off" : c->file[0] ? c->file : "none");
	} else if (id >= ID_ROM_MATCH && id < ID_ROM_MATCH + ROMSLOTS_MAX) {
		snprintf(text, n, "  %s", rom_match((unsigned)(id - ID_ROM_MATCH)));
	} else if (id == ID_DISK && st.dp.disk < st.dp.n_images) {
		snprintf(text, n, "%s", st.dp.images[st.dp.disk]);
	} else if (id == ID_DISK_FORMAT && st.dp.disk < st.dp.n_images) {
		char format[DRIVES_TEXT_MAX];
		drives_format_text(st.dp.formats[st.dp.disk], format);
		snprintf(text, n, "%s", format);
	} else if (id == ID_PROTECT && st.dp.disk < st.dp.n_images) {
		snprintf(text, n, "%s", st.dp.formats[st.dp.disk] & DRIVES_DMK_PROTECTED ? "on" : "off");
	} else if (id == ID_FORMAT && drives_geometry(st.new_format)) {
		snprintf(text, n, "%s", drives_geometry(st.new_format)->name);
	} else if (id == ID_STICK) {
		const bool top = strcmp(st.stick_dir, "1:") == 0;
		if (!st.stick_read || !stick_in(b)) {
			snprintf(text, n, "-");
		} else if (!top && st.stick_at == 0) {
			snprintf(text, n, "%s/.. (up)", st.stick_dir + 3); // past "1:/"
		} else if (st.stick_at - (top ? 0u : 1u) < st.n_stick) {
			const rom_file_t *f = &st.stick[st.stick_at - (top ? 0 : 1)];
			snprintf(text, n, f->size ? "%s, %lu bytes" : "%s/", f->name, (unsigned long)f->size);
		} else {
			snprintf(text, n, "no ROM files here");
		}
	} else if (id == ID_CARD) {
		const char *problem = card_problem();
		if (problem) {
			snprintf(text, n, "%s", problem);
		} else if (!st.program->card || !st.program->card(text, n)) {
			snprintf(text, n, "in, %u disk%s", st.dp.n_images, st.dp.n_images == 1 ? "" : "s");
		}
	}
}

// An image's size, as "1440 KB", "32 MB" or "2.0 GB".
static void size_text(uint32_t bytes, char *text, size_t n) {
	const uint32_t kb = (bytes + 512) >> 10, mb = (kb + 512) >> 10;
	if (kb < 10240) {
		snprintf(text, n, "%lu KB", (unsigned long)kb);
	} else if (mb < 1024) {
		snprintf(text, n, "%lu MB", (unsigned long)mb);
	} else {
		const uint32_t tenths = (mb * 10 + 512) >> 10;
		snprintf(text, n, "%lu.%lu GB", (unsigned long)(tenths / 10), (unsigned long)(tenths % 10));
	}
}

static const char *note(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	if (f->id == ID_SET && modified() && (st.dp.set < 0 || st.dp.set == current_index())) {
		return "modified";
	}
	if (f->id == ID_SET && st.dp.set >= 0) {
		static char text[48];
		const unsigned missing = st.dp.set_missing[st.dp.set], misfits = st.dp.set_misfits[st.dp.set];
		const char *picked = drives_picked() || roms_picked() ? "*" : "";
		if (missing || misfits) {
			snprintf(text, sizeof text, "%u %s%s", missing + misfits, missing ? "missing" : "misfit", picked);
			return text;
		}
		return *picked ? picked : NULL;
	}
	if (f->id >= ID_DRIVE && f->id < ID_DRIVE + DRIVES) {
		const unsigned d = (unsigned)(f->id - ID_DRIVE);
		static char text[24];
		const char *star = st.dp.choice[d] != st.dp.mounted[d] ? "*" : "";
		if (st.dp.choice[d] < 0) {
			return *star ? star : NULL;
		}
		char size[16];
		size_text(st.dp.sizes[st.dp.choice[d]], size, sizeof size);
		snprintf(text, sizeof text, "%s%s%s", star, *star ? " " : "", size);
		return text;
	}
	if (f->id >= ID_ROM && f->id < ID_ROM + ROMSLOTS_MAX && st.has_roms) {
		const unsigned slot = (unsigned)(f->id - ID_ROM);
		return memcmp(&st.roms[slot], &st.saved[slot], sizeof st.roms[slot]) != 0 ? "*" : NULL;
	}
	if (f->id == ID_DISK && st.dp.disk < st.dp.n_images) {
		static char text[24];
		char size[16];
		size_text(st.dp.sizes[st.dp.disk], size, sizeof size);
		for (unsigned d = 0; d < drives_count(); ++d) {
			if (st.dp.mounted[d] == (int)st.dp.disk) {
				snprintf(text, sizeof text, "in %s, %s", drives_slot(d)->label, size);
				return text;
			}
		}
		snprintf(text, sizeof text, "%s", size);
		return text;
	}
	return NULL;
}

static void step(bios_t *b, const bios_widget_t *w, const bios_field_t *f, int dir) {
	(void)w;
	st.dp.message = NULL;
	if (f->id == ID_SET) {
		if (st.dp.set < 0) {
			st.dp.set = current_index(); // on from the set in use
		}
		drivepanel_step_set(&st.dp, dir);
		if (st.dp.set >= 0 && st.has_roms) {
			romslot_choice_t roms[ROMSLOTS_MAX];
			if (romslots_set_read(st.dp.sets[st.dp.set], roms)) {
				memcpy(st.roms, roms, sizeof roms);
			}
		}
		if (st.dp.message) {
			say(b, "%s.", st.dp.message, "");
		}
	} else if (f->id >= ID_DRIVE && f->id < ID_DRIVE + DRIVES) {
		drivepanel_step_drive(&st.dp, (unsigned)(f->id - ID_DRIVE), dir);
	} else if (f->id >= ID_ROM && f->id < ID_ROM + ROMSLOTS_MAX) {
		rom_step((unsigned)(f->id - ID_ROM), dir);
	} else if (f->id == ID_DISK && st.dp.n_images) {
		st.dp.disk = (st.dp.disk + st.dp.n_images + (unsigned)dir) % st.dp.n_images;
	} else if (f->id == ID_FORMAT) {
		unsigned n = 0;
		while (drives_geometry((drives_format_t)(n + 1))) {
			++n;
		}
		if (n) {
			const drives_geometry_t *g;
			do { // one of any size is no size to make
				st.new_format = (drives_format_t)((st.new_format - 1 + n + (unsigned)dir) % n + 1);
				g = drives_geometry(st.new_format);
			} while ((g->any_size || g->read_only) && n > 1);
		}
	} else if (f->id == ID_STICK) {
		const unsigned n = st.n_stick + (strcmp(st.stick_dir, "1:") == 0 ? 0 : 1);
		if (n) {
			st.stick_at = (st.stick_at + n + (unsigned)dir) % n;
		}
	}
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	if (id == ID_SET && modified() && (st.dp.set < 0 || st.dp.set == current_index())) {
		// The set in use, changed: Return saves it again, after Y.
		bios_ask(b, w, say(b, "Save these drives and ROMs as set %s? Y / N", st.current, ""), ID_SET_SAVE_YES);
		return;
	}
	if (id == ID_SET || (id >= ID_DRIVE && id < ID_DRIVE + DRIVES) || (id >= ID_ROM && id < ID_ROM + ROMSLOTS_MAX)) {
		const int picked_set = id == ID_SET ? st.dp.set : -1;
		char name[DRIVES_NAME_MAX + 1] = "";
		if (picked_set >= 0) {
			strcpy(name, st.dp.sets[picked_set]);
		}
		apply(b);
		if (name[0]) {
			set_current(name); // the set put in is the one in use now
		}
		return;
	}
	switch (id) {
	case ID_SAVE_SET:
		if (name_typed(b, names.set, "set name")) {
			bool taken = false;
			for (unsigned i = 0; i < st.dp.n_sets; ++i) {
				taken |= strcmp(st.dp.sets[i], st.dp.name) == 0;
			}
			if (taken) {
				bios_ask(b, w, say(b, "Set %s is there already: save over it? Y / N", st.dp.name, ""), ID_SAVE_SET_YES);
				break;
			}
			save_set(b, st.dp.name);
			memset(names.set, 0, sizeof names.set);
		}
		break;
	case ID_SAVE_SET_YES:
		if (name_typed(b, names.set, "set name")) {
			save_set(b, st.dp.name);
			memset(names.set, 0, sizeof names.set);
		}
		break;
	case ID_SET_SAVE_YES: {
		char name[DRIVES_NAME_MAX + 1];
		strcpy(name, st.current);
		if (drives_picked() || roms_picked()) {
			apply(b); // in use first, as a set is saved from what is
		}
		save_set(b, name);
		break;
	}
	case ID_REMOVE_SET:
		if (shown_set() >= 0) {
			bios_ask(b, w, say(b, "Remove set %s? Y / N", st.dp.sets[shown_set()], ""), ID_REMOVE_SET_YES);
		}
		break;
	case ID_REMOVE_SET_YES:
		st.dp.set = shown_set();
		if (st.dp.set >= 0 && strcmp(st.dp.sets[st.dp.set], st.current) == 0) {
			set_current(NULL);
		}
		drivepanel_remove_set(&st.dp);
		say(b, "%s.", st.dp.message, "");
		reread();
		break;
	case ID_RENAME:
		if (name_typed(b, names.disk, "new name")) {
			job(b, DRIVEPANEL_RENAME_DISK);
			memset(names.disk, 0, sizeof names.disk);
		}
		break;
	case ID_DELETE:
		if (st.dp.disk < st.dp.n_images) {
			bios_ask(b, w, say(b, "Delete %s from the card? Y / N", st.dp.images[st.dp.disk], ""), ID_DELETE_YES);
		}
		break;
	case ID_DELETE_YES:
		job(b, DRIVEPANEL_DELETE_DISK);
		break;
	case ID_PROTECT:
		job(b, DRIVEPANEL_PROTECT_DISK);
		break;
	case ID_MAKE:
		if (name_typed(b, names.blank, "name")) {
			st.dp.new_format = st.new_format;
			job(b, DRIVEPANEL_CREATE_DISK);
			memset(names.blank, 0, sizeof names.blank);
		}
		break;
	case ID_STICK:
	case ID_REPLACE_YES:
		stick_enter(b, id == ID_REPLACE_YES);
		break;
	case ID_INSTALL: {
		const char *question = st.program->replaces ? st.program->replaces() : NULL;
		if (question) {
			bios_ask(b, w, question, ID_INSTALL_YES);
			break;
		}
		if (drivepanel_has_builtin(&st.dp)) {
			bios_ask(b, w, "Replace the built-in disks? What was saved on them is lost. Y / N", ID_INSTALL_YES);
			break;
		}
		job(b, DRIVEPANEL_INSTALL);
		break;
	}
	case ID_INSTALL_YES:
		job(b, DRIVEPANEL_INSTALL);
		break;
	case ID_FORMAT_CARD:
		bios_ask(b, w, "Format the card? Everything on it goes. Y / N", ID_FORMAT_CARD_YES);
		break;
	case ID_FORMAT_CARD_YES:
		job(b, DRIVEPANEL_FORMAT);
		break;
	case ID_LOOK:
		job(b, DRIVEPANEL_LOOK_AGAIN);
		bios_after(b, BIOS_AFTER_COLD_BOOT * st.has_roms); // its ROMs may be others now
		break;
	default:
		break;
	}
}

static void pane_open(bios_t *b, const bios_widget_t *w, const bios_pane_t *pane, bool opened) {
	(void)w;
	if (pane == &stick_pane && opened) {
		strcpy(st.stick_dir, "1:");
		if (stick_in(b)) {
			read_stick();
		}
	}
}

static bool changed(const bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	return drives_picked() || roms_picked();
}

static void put_back(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	memcpy(st.dp.choice, st.dp.mounted, sizeof st.dp.choice);
	memcpy(st.roms, st.saved, sizeof st.roms);
}

// F10: the picks are put in too.
static bool before_save(bios_t *b, const bios_widget_t *w) {
	(void)w;
	if (drives_picked() || roms_picked()) {
		apply(b);
	}
	return true;
}

const bios_widget_t bios_storage_widget = {
	.title = "Drives and ROMs",
	.tab = BIOS_TAB_STORAGE,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.work = &names, // the names typed; not compared (size 0) nor stored
	.present = present,
	.open = storage_open,
	.shown = shown,
	.fixed = fixed,
	.label = label,
	.info = info,
	.note = note,
	.step = step,
	.action = action,
	.pane_open = pane_open,
	.changed = changed,
	.put_back = put_back,
	.before_save = before_save,
};
