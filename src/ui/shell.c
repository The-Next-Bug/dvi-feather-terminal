#include "shell.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "diskcard.h"
#include "ff.h"
#include "fwpanel.h"
#include "palette.h"
#include "panel.h"
#include "rompanel.h"
#include "w_storage.h"
#include "vtkeys.h"

#define COLS 80

static_assert(SHELL_FW_TOP + DRIVEPANEL_ROWS <= SHELL_STATUS_ROW, "the disk panel fits above the status line");
static_assert(SHELL_FW_TOP + ROMPANEL_ROWS <= SHELL_STATUS_ROW, "the ROM panel fits above the status line");
static_assert(SHELL_FW_TOP + FWPANEL_ROWS <= SHELL_STATUS_ROW, "the firmware panel fits above the status line");
static_assert(DISPLAYASK_TOP >= SHELL_FW_TOP, "the display mode's question is where the panels are");
static_assert(OPTIONPANEL_ROWS(OPTIONPANEL_MAX) <= SHELL_STATUS_ROW - SHELL_FW_TOP, "the settings fit where the panels are");
static_assert(SHELL_MENU_TOP + SHELL_MENU_MACHINE_ROWS + SHELL_PANELS_MAX <= SHELL_STATUS_ROW,
	"the menu fits above the status line");
static_assert(SHELL_LOGO_MS < SHELL_START_MS, "the logo is off before the guest starts");

static const shell_config_t *cfg;
static const shell_platform_t *plat;
static shell_mode_t mode = SHELL_START;
static shell_mode_t panel_from; // where the firmware and ROM panels were opened: they go back there
static bool started;            // the guest has started
static bool first_setup;        // the frame opened once for a board with nothing saved (bios_unsaved)
static bios_t bios;             // the set-up frame, when the program has one
static bios_board_t bios_board_info;

static void panel_open(shell_mode_t panel);
static void bios_start(void);
static void bios_first(void);
static void menu_open(void);
static bool menu_byte(uint8_t *c);

// The keys: the guest's, or the shell's side (the start screen, the menu,
// the panels), whose keys the VT100 encoder makes bytes of for
// the main loop (events come from inside usbkbd_poll).
static keyroute_t route;
static vtkeys_t menu_keys;
static const vtkeys_modes_t menu_modes = {.backtab = true}; // ANSI, cursor keys ESC [ x: what SET-UP takes
static uint8_t menu_bytes[64];
static unsigned menu_head, menu_tail; // the next to read, the next to write
static panel_keys_t menu_decoder;
static bool menu_requested; // the escape fired, or a hot key
static bool menu_dismissed; // the hot key again
static bool reset_requested; // a hot key's
static bool page_left; // F12 or Pause on the program's page

static void menu_output(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	for (size_t i = 0; i < len; ++i) {
		unsigned next = (menu_tail + 1) % sizeof menu_bytes;
		if (next == menu_head) {
			return; // full: the rest dropped
		}
		menu_bytes[menu_tail] = data[i];
		menu_tail = next;
	}
}

static void on_menu_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (mode != SHELL_PAGE) {
		vtkeys_key(&menu_keys, ev, &menu_modes);
	} else if (ev->down && (ev->usage == KEYROUTE_USAGE_F12 || ev->usage == KEYROUTE_USAGE_PAUSE)) {
		page_left = true;
	} else {
		cfg->page->key(ev);
	}
}

// Between the menu and the page: no key held or repeating for either, no
// byte left over.
static void menu_keys_reset(void) {
	vtkeys_init(&menu_keys, menu_output, NULL);
	menu_head = menu_tail = 0;
}

static void on_escape(void *ctx) {
	(void)ctx;
	menu_requested = true;
}

// A machine's hot keys going down, only noted here (inside usbkbd_poll);
// their ups find nobody who saw the down. True: no key for anybody else.
static bool hot_key(const key_event_t *ev) {
	if (!cfg->machine || !cfg->machine->hot_keys || !ev->down) {
		return false;
	}
	const bool menu = ev->usage == KEYROUTE_USAGE_F12 || ev->usage == KEYROUTE_USAGE_PAUSE;
	if ((mode == SHELL_MENU || mode == SHELL_OPTIONS || mode == SHELL_BIOS) && menu) {
		menu_dismissed = true;
		return true;
	}
	if (keyroute_menu_open(&route)) {
		return false;
	}
	if (menu) {
		keyroute_menu(&route, true, ev->time_ms); // keys after it are the menu's
		menu_requested = true;
		return true;
	}
	if (ev->usage == KEYROUTE_USAGE_F11) {
		reset_requested = true;
		return true;
	}
	return false;
}

void shell_usb_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (!hot_key(ev)) {
		keyroute_event(&route, ev);
	}
}

static void clear_rows(unsigned from, unsigned to) {
	for (unsigned r = from; r <= to; ++r) {
		screen_clear_line(cfg->screen, r, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void cover(unsigned top, unsigned rows) {
	if (cfg->cover) {
		cfg->cover(top, rows);
	}
}

// ---- the machine's card (diskcard.c) and disks

static drivepanel_program_t disks_program;
static drivepanel_t disks;
static bool reset_due; // a fixed drive's disk changed: the machine resets when the menu closes
static bool roms_due;  // other ROMs were picked: loaded then, and a cold boot
static const char *menu_message; // what the menu's last key did

static const char *card_info(void) {
	return plat->card_info();
}

static void card_closing(void) {
	if (cfg->machine->closing) {
		cfg->machine->closing();
	}
}

static diskcard_config_t card_config = {.info = card_info, .closing = card_closing,
	.no_card = "No SD card found"};

// What was found at the last look at the card.
static void card_say(char *text, size_t n) {
	static const char head[] = "SD card: ";
	snprintf(text, n, "%s", head);
	diskcard_found(text + sizeof head - 1, n - (sizeof head - 1));
}

static void card_check(char *text, size_t n) {
	diskcard_mount();
	card_say(text, n);
}

static void disks_init(void) {
	card_config.card_pins = plat->card_pins;
	diskcard_init(&card_config);
	disks_program = cfg->machine->disks;
	if (!disks_program.card_problem) {
		disks_program.card_problem = diskcard_problem;
	}
	if (!disks_program.card) {
		disks_program.card = diskcard_text;
	}
	if (!disks_program.format) {
		disks_program.format = diskcard_format;
	}
	if (!disks_program.look_again) {
		disks_program.look_again = card_check;
	}
	bios_storage_init(&disks_program, plat->busy); // the set-up frame's Storage widget, where the program lists it
}

static void disks_draw(void) {
	drivepanel_draw(&disks, cfg->screen, SHELL_FW_TOP, PALETTE_TEXT, PALETTE_BACKGROUND, cfg->box_bg);
}

// A disk being written holds up the main loop: the panel shown as it goes.
static void disks_show(const drivepanel_t *p) {
	(void)p;
	disks_draw();
	plat->show(cfg->screen);
}

// ---- the firmware panel's platform: a machine's card is mounted already,
// its disks open, and stays so until the commit; otherwise the card is
// mounted only while the panel is open. The stick is volume 1, mounted as
// long as it is there.

static fwpanel_t fw;
static bool fw_work;

static bool fw_mount(char *info, size_t n) {
	if (cfg->machine && (!drives_count() || !started)) {
		diskcard_mount(); // maybe another card, with no disks' panel to say so, and nothing open on this one
	}
	if (diskcard_mounted()) {
		return true;
	}
	FRESULT r = f_mount(diskcard_fs(), "", 1);
	if (r == FR_OK) {
		return true;
	}
	if (!plat->card_info()) {
		snprintf(info, n, "none found (%s)", plat->card_pins);
	} else {
		snprintf(info, n, "no FAT file system on it (error %d)", (int)r);
	}
	return false;
}

static void fw_unmount(bool commit) {
	if (!diskcard_mounted()) {
		f_unmount(""); // nothing else is open
	} else if (commit) {
		diskcard_unmount();
	}
}

static void fw_draw(void) {
	fwpanel_draw(&fw, cfg->screen, SHELL_FW_TOP, PALETTE_TEXT, PALETTE_BACKGROUND, cfg->box_bg);
}

// Show the panel now: the long steps hold up the main loop. The commit
// leaves the screen as it was last drawn: core 1 keeps showing it from
// SRAM while the flash is rewritten.
static void fw_show(const fwpanel_t *p) {
	(void)p;
	fw_draw();
	plat->show(cfg->screen);
}

static fwpanel_platform_t fw_platform = {
	.mount = fw_mount,
	.unmount = fw_unmount,
	.show = fw_show,
}; // the rest is the board's (shell_init)

// ---- the start screen

static uint32_t start_deadline;
static unsigned start_shown; // seconds left, as drawn
static unsigned start_keyboards;
static bool start_stick;
// The program's logo over the start screen: still to be shown (in the first
// pass), shown, or none (over, or the program has none).
static enum { LOGO_NONE, LOGO_DUE, LOGO_ON } logo;
static uint32_t logo_until;

static void start_draw_status(void) {
	char text[COLS + 1];
	snprintf(text, sizeof text, " keyboards %u  USB stick %s%s", start_keyboards, start_stick ? "mounted" : "none",
		logo == LOGO_ON ? "   U: update the firmware   any other key: go on" : "");
	screen_clear_line(cfg->screen, SHELL_STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(cfg->screen, 0, SHELL_STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// A machine's rows after the board's: its card and its drives.
static bool start_looked; // at a machine's card, once the screen is up: it can take a second

static bool machine_row(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	if (i == 0) {
		strcpy(name, "SD card");
		if (start_looked) {
			diskcard_found(text, HWLIST_TEXT_MAX);
		} else {
			strcpy(text, "...");
		}
	} else if (i == 1 && drives_count()) {
		strcpy(name, "Disk drives");
		drivepanel_drives_text(text, HWLIST_TEXT_MAX);
	}
	return i < 2;
}

static bool start_seen; // a pass is over, so the program has shown the screen

static void start_draw_hardware(void) {
	screen_t *s = cfg->screen;
	unsigned row = SHELL_START_HARDWARE_ROW;
	if (plat->hardware) {
		row += hwlist_draw(s, plat->hardware, row, SHELL_STATUS_ROW - row, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	if (cfg->machine) {
		hwlist_draw(s, machine_row, row, SHELL_STATUS_ROW - row, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void start_poll_status(void) {
	if (plat->keyboards() != start_keyboards || plat->stick() != start_stick) {
		start_keyboards = plat->keyboards();
		start_stick = plat->stick();
		start_draw_status();
	}
}

// The start screen, its countdown from the top. Its keys are the shell's:
// the guest has not started.
static void start_open(void) {
	screen_t *s = cfg->screen;
	mode = SHELL_START;
	keyroute_menu(&route, true, plat->now());
	clear_rows(0, SHELL_STATUS_ROW);
	screen_puts(s, 0, 0, cfg->title, PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, SHELL_START_HINT_ROW,
		"U  updates the firmware from FIRMWARE.UF2 on the SD card or a USB stick", PALETTE_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(s, 0, SHELL_START_HINT_ROW + 1,
		"   (back to the terminal: its dvi_terminal.uf2 named FIRMWARE.UF2).", PALETTE_DIM, PALETTE_BACKGROUND);
	screen_puts(s, 0, SHELL_START_HINT_ROW + 3, cfg->starts_now, PALETTE_TEXT, PALETTE_BACKGROUND);
	if (cfg->previous_crash) {
		screen_puts(s, 0, SHELL_START_CRASH_ROW, "The last run ended with:", PALETTE_TEXT, PALETTE_BACKGROUND);
		screen_puts(s, 0, SHELL_START_CRASH_ROW + 1, cfg->previous_crash, PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	}
	start_deadline = plat->now() + SHELL_START_MS;
	start_shown = ~0u;
	start_keyboards = plat->keyboards();
	start_stick = plat->stick();
	start_draw_status();
	start_draw_hardware();
}

// ---- a machine's ROMs (romslots.h), and the screen while one is missing

#define ROMS_LIST_ROW 6   // after the card's line: what was found, then what would do
#define ROMS_KEYS_ROW 18  // and the five rows below it

static bool has_roms(void) {
	return cfg->machine && cfg->machine->roms;
}

// Set-up has the Storage tab (w_storage.h): the drives, the disks, the card
// and the ROMs are there, so the old D and M screens are not offered (bd
// o62.8.3).
static bool storage_in_bios(void) {
	for (unsigned i = 0; cfg->bios && i < cfg->bios->n; ++i) {
		if (cfg->bios->widgets[i] == &bios_storage_widget) {
			return true;
		}
	}
	return false;
}

// The ROMs known for the slots without one, as many as fit from row to
// above the keys.
static void roms_draw_known(unsigned row) {
	const romslots_config_t *roms = cfg->machine->roms;
	char text[COLS + 1];
	bool headed = false;
	for (unsigned i = 0; i < roms->n; ++i) {
		for (unsigned k = 0; romslots_failed(i) && k < roms->slots[i].n_known; ++k) {
			const rom_t *rom = &roms->slots[i].known[k];
			if (!headed) {
				screen_puts(cfg->screen, 0, row++, " The versions known (the file may have another name: M picks it):",
					PALETTE_TEXT, PALETTE_BACKGROUND);
				headed = true;
			}
			if (row >= ROMS_KEYS_ROW - 1) {
				return;
			}
			snprintf(text, sizeof text, "   %-30s %7lu bytes  CRC-32 %08lx", rom->name, (unsigned long)rom->size,
				(unsigned long)rom->crc);
			screen_puts(cfg->screen, 0, row++, text, PALETTE_TEXT, PALETTE_BACKGROUND);
		}
	}
}

// Whether the program has built-in disks to install, which may bring its ROMs
// along (the TRS-80's do): D on the ROMs' screen, where set-up has no
// Storage tab for them.
static bool can_install(void) {
	return cfg->machine && cfg->machine->disks.install && drives_count() && !storage_in_bios();
}

// Over the guest's whole screen, if other ROMs were picked while it ran.
static void roms_open(void) {
	const char *keys[6];
	unsigned n = 0;
	keys[n++] = " C or Return  look again, after changing the card";
	if (storage_in_bios()) {
		keys[n++] = " B  set-up: its Storage tab installs the disks and ROMs, picks and copies ROMs";
	} else {
		keys[n++] = " M  pick ROM files, or copy them from a USB stick";
		if (cfg->bios) {
			keys[n++] = " B  set-up: display, clock, the machine, its storage";
		}
	}
	if (can_install()) {
		keys[n++] = " D  the drives: I installs the built-in disks, and ROMs where it has them";
	}
	keys[n++] = " U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)";
	keys[n++] = " R  restart the board";
	screen_t *s = cfg->screen;
	char text[COLS + 1];
	mode = SHELL_ROMS;
	if (started) {
		cover(0, SHELL_STATUS_ROW);
	}
	clear_rows(0, SHELL_STATUS_ROW);
	screen_puts(s, 0, 0, cfg->title, PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, 2, "The machine cannot start without its ROMs.", PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	card_say(text, sizeof text);
	screen_puts(s, 1, ROMS_LIST_ROW - 2, text, PALETTE_TEXT, PALETTE_BACKGROUND);
	unsigned row = ROMS_LIST_ROW - 1;
	for (unsigned i = 0; i < cfg->machine->roms->n; ++i) {
		romslots_message(text, sizeof text, i);
		screen_puts(s, 1, row++, text, romslots_failed(i) ? PALETTE_BOLD_TEXT : PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	roms_draw_known(row + 1);
	for (unsigned i = 0; i < n; ++i) {
		screen_puts(s, 0, ROMS_KEYS_ROW + i, keys[i], PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	start_draw_status();
}

// The guest with the keys, its rows its own again.
static void guest_mode(void) {
	if (started && cfg->uncover) {
		cfg->uncover();
	}
	mode = SHELL_GUEST;
	keyroute_menu(&route, false, plat->now());
}

// The guest started, or after other ROMs were picked its machine as from
// power-on: the card (with look, mounted again) and drives, the ROMs (a
// needed one missing: its screen instead), the keys, the escape set.
static void guest_open(bool look) {
	const shell_machine_t *m = cfg->machine;
	if (m && look) {
		diskcard_mount();
	}
	if (has_roms() && !romslots_load()) {
		roms_open();
		return;
	}
	reset_due = roms_due = false;
	clear_rows(0, SHELL_STATUS_ROW);
	if (!started && cfg->bios && cfg->bios_unsaved && !first_setup) {
		// Nothing saved: set-up first (bd o62.7.4), its card and ROMs as
		// the guest would have them; the guest starts when it closes.
		bios_first();
		return;
	}
	guest_mode();
	if (started) {
		(m->cold_boot ? m->cold_boot : m->reset)();
		return;
	}
	keyroute_escape_t escape = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&route, &escape, on_escape, NULL);
	started = true;
	cfg->guest_start();
}

// ---- the menu over the running guest

#define MENU_LINES (SHELL_MENU_MACHINE_ROWS + SHELL_PANELS_MAX - 2)

// The program's settings: options->values are the working copy, and in use;
// these are as saved, or at the start as the program had them.
static uint8_t options_saved[OPTIONPANEL_MAX];
static bool asking;                // whether to save them, on the way out
static void (*asking_start)(void); // what menu_close is given then

static bool options_changed(void) {
	return (cfg->options && memcmp(cfg->options->values, options_saved, cfg->options->n) != 0) ||
		(cfg->changed && cfg->changed());
}

// The menu's lines, the last two what the last key did, or its question, and
// the note.
static unsigned menu_lines(const char *lines[MENU_LINES]) {
	unsigned n = 0;
	if (cfg->machine && drives_count() && !storage_in_bios()) {
		lines[n++] = " D  the disks: mount, make, rename and delete them, format the card";
	}
	if (cfg->bios && cfg->bios_in_menu) {
		lines[n++] = " B  set-up: display, clock, sound, the serial line, the machine, its storage";
	}
	if (cfg->options && cfg->options->n) {
		static char options[COLS + 1];
		snprintf(options, sizeof options, " V  %s", cfg->options->menu);
		lines[n++] = options;
	}
	if (cfg->machine) {
		if (cfg->machine->roms && !storage_in_bios()) {
			lines[n++] = " M  the ROMs: pick their files and addresses, copy files from a USB stick";
		}
		lines[n++] = cfg->machine->hot_keys ? " W  reset the machine (F11 does without the menu)" : " W  reset the machine";
		if (cfg->machine->cold_boot) {
			lines[n++] = " C  cold boot: the machine as from power-on";
		}
	}
	if (cfg->page) {
		lines[n++] = cfg->page->line;
	}
	for (unsigned i = 0; i < cfg->n_panels; ++i) {
		lines[n++] = cfg->panels[i]->line;
	}
	if (cfg->options) {
		lines[n++] = options_changed() ? " F10 or S  save the settings: not saved yet" : " F10 or S  save the settings";
	}
	lines[n++] = " U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)";
	lines[n++] = " R  restart the board";
	lines[n++] = " Esc or Return  back";
	lines[n++] = asking ? " " PANEL_ASK_SAVE : menu_message ? menu_message : "";
	lines[n++] = roms_due ? " The machine boots cold when the menu closes: its ROMs changed."
		: reset_due ? " The machine resets when the menu closes: its disks changed."
		: cfg->menu_note;
	return n;
}

static void menu_draw(void) {
	const char *lines[MENU_LINES];
	unsigned n = menu_lines(lines);
	screen_frame(cfg->screen, SHELL_MENU_TOP, n + 2, cfg->menu_title, PALETTE_TEXT, PALETTE_BACKGROUND, cfg->box_bg);
	for (unsigned i = 0; i < n; ++i) {
		screen_puts(cfg->screen, PANEL_LEFT, SHELL_MENU_TOP + 1 + i, lines[i], PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

// From the escape, or back from a panel opened from it (which cleared its
// rows). The guest's rows around the box stay.
static void menu_open(void) {
	mode = SHELL_MENU;
	asking = false;
	keyroute_menu(&route, true, plat->now()); // the escape did already
	const char *lines[MENU_LINES];
	cover(SHELL_MENU_TOP, menu_lines(lines) + 2);
	menu_draw();
}

// Back to the guest; start: its machine's reset or cold boot, or NULL, when
// only disks that changed under it reset it. Other ROMs are a cold boot,
// whatever was asked for.
static void menu_close(void (*start)(void)) {
	if (roms_due) {
		guest_open(false);
		return;
	}
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
	guest_mode();
	if (!start && reset_due) {
		start = cfg->machine->reset;
	}
	reset_due = false;
	if (start) {
		start();
	}
}

// The same, but asking first where settings are not saved. Asking already:
// the menu again.
static void menu_leave(void (*start)(void)) {
	if (!asking && !options_changed()) {
		menu_close(start);
		return;
	}
	asking = !asking;
	asking_start = start;
	menu_message = NULL;
	menu_draw();
}

// Save the settings and leave; the menu stays if they could not be.
static void menu_save(void (*start)(void)) {
	asking = false;
	if (cfg->options->save()) {
		memcpy(options_saved, cfg->options->values, cfg->options->n);
		menu_close(start);
		return;
	}
	menu_message = " Saving to flash failed";
	menu_draw();
}

// The settings as saved, in use again.
static void options_put_back(void) {
	const optionpanel_program_t *o = cfg->options;
	const bool display = o->display < o->n && o->values[o->display] != options_saved[o->display];
	if (cfg->put_back) {
		cfg->put_back(); // before changed, which then has them in use
	}
	memcpy(o->values, options_saved, o->n);
	if (o->changed) {
		o->changed();
	}
	if (display) {
		o->set_display();
	}
}

static void menu_answer(panel_answer_t a) {
	if (a == PANEL_ANSWER_YES) {
		menu_save(asking_start);
	} else if (a == PANEL_ANSWER_NO) {
		asking = false;
		options_put_back();
		menu_close(asking_start);
	} else if (a == PANEL_ANSWER_BACK) {
		menu_leave(NULL);
	}
}

// A panel from the menu, taller than it.
static void panel_rows(void) {
	cover(SHELL_FW_TOP, SHELL_STATUS_ROW - SHELL_FW_TOP);
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
}

// From the menu, or from the ROMs' screen (whose ROMs it may install).
static void disks_open(void) {
	panel_open(SHELL_DISKS);
	drivepanel_open(&disks, &disks_program);
	disks_draw();
}

// ---- the program's settings: as few rows as they take, so that the picture
// above shows what they do

static optionpanel_t options;

static unsigned options_top(void) {
	return SHELL_STATUS_ROW - OPTIONPANEL_ROWS(cfg->options->n);
}

static void options_draw(void) {
	optionpanel_draw(&options, cfg->screen, options_top(), PALETTE_TEXT, PALETTE_BACKGROUND, cfg->box_bg);
}

static void options_open(void) {
	mode = SHELL_OPTIONS;
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
	cover(options_top(), SHELL_STATUS_ROW - options_top());
	optionpanel_open(&options, cfg->options);
	options_draw();
}

static void options_action(optionpanel_action_t a) {
	if (a == OPTIONPANEL_CLOSE) {
		clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
		menu_open();
		return;
	}
	if (a == OPTIONPANEL_MODE) { // the program placed its picture again
		clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
		if (options.asking) {
			cover(DISPLAYASK_TOP, DISPLAYASK_ROWS);
		} else {
			cover(options_top(), SHELL_STATUS_ROW - options_top());
		}
	}
	if (a != OPTIONPANEL_NONE) {
		options_draw();
	}
}

// ---- the program's page: every row above the status line

static void page_open(void) {
	mode = SHELL_PAGE;
	page_left = false;
	menu_keys_reset();
	clear_rows(0, SHELL_STATUS_ROW - 1);
	cover(0, SHELL_STATUS_ROW);
	cfg->page->open();
}

static void page_service(void) {
	if (!page_left) {
		cfg->page->draw(cfg->screen, SHELL_STATUS_ROW);
		return;
	}
	cfg->page->close();
	menu_keys_reset();
	clear_rows(0, SHELL_STATUS_ROW - 1);
	if (cfg->uncover) {
		cfg->uncover(); // the guest's rows above the menu
	}
	menu_open();
}

// ---- the program's panels: as tall as each is, above the status line

static const shell_panel_t *program_panel; // the one open

static unsigned program_panel_top(void) {
	return SHELL_STATUS_ROW - program_panel->rows;
}

static void program_panel_draw(void) {
	program_panel->draw(cfg->screen, program_panel_top());
}

static void program_panel_open(const shell_panel_t *p) {
	mode = SHELL_PANEL;
	program_panel = p;
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
	cover(program_panel_top(), p->rows);
	clear_rows(program_panel_top(), SHELL_STATUS_ROW - 1);
	p->open();
	program_panel_draw();
}

static void program_panel_action(shell_panel_action_t a) {
	if (a == SHELL_PANEL_CLOSE) {
		clear_rows(program_panel_top(), SHELL_STATUS_ROW - 1);
		if (cfg->uncover) {
			cfg->uncover(); // the guest's rows above the menu
		}
		menu_open();
	} else if (a == SHELL_PANEL_REDRAW) {
		program_panel_draw();
	}
}

static void program_panel_service(uint32_t now) {
	uint8_t c;
	while (mode == SHELL_PANEL && menu_byte(&c)) {
		program_panel_action(program_panel->input(c, now));
	}
	if (mode == SHELL_PANEL) {
		program_panel_action(program_panel->tick(now));
	}
}

// The firmware or the ROM panel, from the menu, the start screen or the
// ROMs': it goes back there.
static void panel_open(shell_mode_t panel) {
	panel_from = mode;
	mode = panel;
	if (panel_from == SHELL_MENU) {
		panel_rows();
	} else {
		clear_rows(panel_from == SHELL_ROMS ? ROMS_LIST_ROW - 2 : SHELL_START_COUNT_ROW, SHELL_STATUS_ROW - 1);
	}
}

static void panel_closed(void) {
	if (panel_from == SHELL_MENU) {
		clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
		menu_open();
	} else if (panel_from == SHELL_ROMS) {
		roms_open();
	} else {
		start_open();
	}
}

static rompanel_t rom_panel;

static void rom_panel_draw(void) {
	rompanel_draw(&rom_panel, cfg->screen, SHELL_FW_TOP, PALETTE_TEXT, PALETTE_BACKGROUND, cfg->box_bg);
}

static void rom_panel_open(void) {
	panel_open(SHELL_ROM_PANEL);
	if (!drives_count() || (!diskcard_mounted() && panel_from == SHELL_ROMS)) {
		diskcard_mount(); // put in since, or another one; with drives C in their panel looks
	}
	rompanel_open(&rom_panel, diskcard_problem());
	rom_panel_draw();
}

static void fw_open(void) {
	panel_open(SHELL_UPDATE);
	fwpanel_open(&fw);
	fw_work = true; // the search
	fw_draw();
}

// ---- the set-up frame (bios.h), in place of the menu

static void restart(void);

static void bios_show(void) {
	plat->show(cfg->screen);
}

_Static_assert(HWLIST_NAME_MAX == BIOS_HW_NAME_MAX && HWLIST_TEXT_MAX == BIOS_HW_TEXT_MAX,
	"set-up's hardware rows are hwlist's");

// Set-up's hardware list: the board's rows, then a machine's (its card and
// drives), as the start screen has them.
static bool bios_hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	unsigned board_rows = 0;
	char n[HWLIST_NAME_MAX + 1], t[HWLIST_TEXT_MAX];
	while (plat->hardware && plat->hardware(board_rows, n, t)) {
		++board_rows;
	}
	if (i < board_rows) {
		return plat->hardware(i, name, text);
	}
	return cfg->machine && machine_row(i - board_rows, name, text);
}

static void bios_start(void) {
	mode = SHELL_BIOS;
	keyroute_menu(&route, true, plat->now()); // the escape did already
	if (started) { // before, the rows are the shell's own
		cover(0, BIOS_ROWS);
	}
	bios_board_info = plat->bios ? *plat->bios : (bios_board_t){0};
	bios_board_info.firmware = plat->firmware;
	bios_board_info.update = &fw_platform;
	bios_board_info.show = bios_show;
	bios_board_info.hardware = plat->hardware || cfg->machine ? bios_hardware : NULL;
	bios_board_info.keyboards = plat->keyboards;
	bios_board_info.stick = plat->stick;
	bios_open(&bios, cfg->bios, &(bios_host_t){.screen = cfg->screen, .fg = PALETTE_TEXT, .bg = PALETTE_BACKGROUND,
		.dim = PALETTE_DIM, .bar_fg = cfg->box_fg, .bar_bg = cfg->box_bg, .board = &bios_board_info});
}

// Set-up before the guest has started: once only (not again when the ROMs
// are found), saying so where nothing is saved.
static void bios_first(void) {
	first_setup = true;
	bios_start();
	if (cfg->bios_unsaved) {
		bios_message(&bios, BIOS_UNSAVED_MESSAGE);
		bios_draw(&bios);
	}
}

static void bios_event(bios_event_t e) {
	if ((e == BIOS_EVENT_CLOSE || e == BIOS_EVENT_RESET || e == BIOS_EVENT_COLD_BOOT) && cfg->bios_closed) {
		cfg->bios_closed();
	}
	if ((e == BIOS_EVENT_CLOSE || e == BIOS_EVENT_RESET || e == BIOS_EVENT_COLD_BOOT) && !started) {
		// Set-up before the guest started (the first one, or from the ROMs'
		// screen) is over: the guest starts as from power-on, or the ROMs'
		// screen again if one is still missing.
		guest_open(false);
	} else if (e == BIOS_EVENT_COLD_BOOT && cfg->machine) {
		guest_open(false); // its ROMs again (their screen if a needed one is missing), and a cold boot
	} else if (e == BIOS_EVENT_CLOSE || e == BIOS_EVENT_RESET || e == BIOS_EVENT_COLD_BOOT) {
		clear_rows(0, SHELL_STATUS_ROW - 1);
		guest_mode();
		if (e == BIOS_EVENT_RESET && cfg->machine) {
			cfg->machine->reset();
		}
	} else if (e == BIOS_EVENT_CLEAR_ALL) {
		if (plat->clear_settings) {
			plat->clear_settings();
		}
		restart();
	} else if (e == BIOS_EVENT_RESTART) {
		restart();
	}
}

static void bios_service(uint32_t now) {
	uint8_t c;
	while (mode == SHELL_BIOS && menu_byte(&c)) {
		bios_event(bios_input(&bios, c, now));
	}
	if (mode == SHELL_BIOS) {
		bios_event(bios_tick(&bios, now));
	}
	if (mode == SHELL_BIOS) {
		bios_event(bios_poll(&bios)); // the widgets' slow work: never inside the USB stack
	}
}

// ---- the shell side's keys: PANEL_KEY_BYTE with its byte, or another
// key (PANEL_KEY_NONE: none); on the start screen any key counts

static bool is_update_key(panel_key_t key, uint8_t c) {
	return key == PANEL_KEY_BYTE && (c == 'u' || c == 'U');
}

// The logo over the start screen (shown in the first pass, as the program's
// video has started by then): taken off by a key or its time. True: the key
// was only for that.
static bool logo_service(panel_key_t key, uint8_t c) {
	if (logo == LOGO_DUE) {
		logo = cfg->logo() ? LOGO_ON : LOGO_NONE;
		logo_until = plat->now() + SHELL_LOGO_MS;
		start_draw_status();
	}
	if (logo != LOGO_ON || (key == PANEL_KEY_NONE && (int32_t)(plat->now() - logo_until) < 0)) {
		return false;
	}
	logo = LOGO_NONE;
	cfg->logo_end();
	start_draw_status();
	return key != PANEL_KEY_NONE && !is_update_key(key, c);
}

static void start_service(panel_key_t key, uint8_t c) {
	if (logo != LOGO_NONE && logo_service(key, c)) {
		key = PANEL_KEY_NONE; // the screen, its countdown going on
	}
	if (is_update_key(key, c)) {
		fw_open();
		return;
	}
	uint32_t now = plat->now();
	if (key != PANEL_KEY_NONE || (int32_t)(now - start_deadline) >= 0) {
		guest_open(true);
		return;
	}
	unsigned left = (start_deadline - now + 999) / 1000;
	if (left != start_shown) {
		start_shown = left;
		char text[COLS + 1];
		snprintf(text, sizeof text, cfg->countdown, left);
		screen_clear_line(cfg->screen, SHELL_START_COUNT_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
		screen_puts(cfg->screen, 0, SHELL_START_COUNT_ROW, text, PALETTE_DIM, PALETTE_BACKGROUND);
	}
	start_poll_status();
	if (cfg->machine && !start_looked && start_seen) {
		diskcard_mount();
		start_looked = true;
		start_draw_hardware();
	}
	start_seen = true;
}

// The board started again, a machine's card let go first.
static void restart(void) {
	if (cfg->machine) {
		diskcard_unmount();
	}
	plat->restart();
}

static void roms_service(panel_key_t key, uint8_t c) {
	start_poll_status();
	if (key != PANEL_KEY_BYTE) {
		return;
	}
	if (c == 'u' || c == 'U') {
		fw_open();
	} else if (c == 'r' || c == 'R') {
		restart();
	} else if ((c == 'm' || c == 'M') && !storage_in_bios()) {
		rom_panel_open();
	} else if ((c == 'd' || c == 'D') && can_install()) {
		disks_open();
	} else if ((c == 'b' || c == 'B') && cfg->bios) {
		bios_first(); // closed, the ROMs are looked for again (bios_event)
	} else if (c == 'c' || c == 'C' || panel_is_enter(c)) {
		guest_open(true);
	}
}

static void menu_service(panel_key_t key, uint8_t c) {
	const shell_machine_t *m = cfg->machine;
	if (asking) {
		menu_answer(panel_answer(key, c));
		return;
	}
	if (key == PANEL_KEY_ESCAPE || (key == PANEL_KEY_BYTE && panel_is_enter(c))) {
		menu_leave(NULL);
		return;
	}
	if (cfg->options && panel_is_save(key, c)) {
		menu_save(NULL);
		return;
	}
	if (key != PANEL_KEY_BYTE) {
		return;
	}
	menu_message = NULL;
	switch (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c) {
	case 'u':
		fw_open();
		return;
	case 'r':
		restart();
		return;
	case 'd':
		if (m && drives_count() && !storage_in_bios()) {
			disks_open();
			return;
		}
		break;
	case 'b':
		if (cfg->bios && cfg->bios_in_menu) {
			clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1); // the menu's box
			bios_start();
			return;
		}
		break;
	case 'v':
		if (cfg->options && cfg->options->n) {
			options_open();
			return;
		}
		break;
	case 'm':
		if (has_roms() && !storage_in_bios()) {
			rom_panel_open();
			return;
		}
		break;
	case 'w':
		if (m) {
			menu_leave(m->reset);
			return;
		}
		break;
	case 'c':
		if (m && m->cold_boot) {
			menu_leave(m->cold_boot);
			return;
		}
		break;
	default:
		if (cfg->page && c == cfg->page->letter) {
			page_open();
			return;
		}
		for (unsigned i = 0; i < cfg->n_panels; ++i) {
			if (c == cfg->panels[i]->letter) {
				program_panel_open(cfg->panels[i]);
				return;
			}
		}
		break;
	}
	menu_draw();
}

// A byte for the mount panel (it has a key decoder of its own), or its
// Escape key's timeout; the work at once, as this is the main loop.
static void disks_action(drivepanel_action_t a) {
	static drivepanel_progress_t progress = {.show = disks_show};
	if (a == DRIVEPANEL_CANCEL && panel_from == SHELL_ROMS) {
		guest_open(false); // the ROMs looked for again: the machine starts, or their screen
		return;
	}
	if (a == DRIVEPANEL_CANCEL) {
		clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
		menu_open();
		return;
	}
	if (drivepanel_is_work(a)) {
		progress.busy = plat->busy;
		drivepanel_run(&disks, a, &progress);
		reset_due |= disks.restart;
	}
	if (a != DRIVEPANEL_NONE) {
		disks_draw();
	}
}

// Keys for the firmware panel and its work, from the main loop (never
// inside the USB stack). Leaving it, or a failure's key, goes back to where
// it was opened: the menu, or the start screen with its countdown restarted.
static void fw_service(panel_key_t key, uint8_t c) {
	if (key != PANEL_KEY_NONE) {
		// The panel takes bytes: Escape as ESC, other keys as nothing.
		uint8_t byte = key == PANEL_KEY_BYTE ? (uint8_t)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c)
			: key == PANEL_KEY_ESCAPE ? 0x1b : 0;
		fwpanel_action_t a = fwpanel_input(&fw, byte);
		if (a == FWPANEL_CANCEL) {
			fwpanel_close(&fw, &fw_platform);
			fw_work = false;
			panel_closed();
			return;
		}
		if (a == FWPANEL_WORK) {
			fw_work = true;
		}
		fw_draw();
	}
	if (fw_work) {
		fw_work = false;
		fwpanel_run(&fw, &fw_platform); // staging ends in the restart
		fw_draw();
	}
}

// The shell side's next byte, false: none.
static bool menu_byte(uint8_t *c) {
	if (menu_head == menu_tail) {
		return false;
	}
	*c = menu_bytes[menu_head];
	menu_head = (menu_head + 1) % sizeof menu_bytes;
	return true;
}

static void disks_service(uint32_t now) {
	uint8_t c;
	while (mode == SHELL_DISKS && menu_byte(&c)) {
		disks_action(drivepanel_input(&disks, c, now));
	}
	if (mode == SHELL_DISKS) {
		disks_action(drivepanel_tick(&disks, now));
	}
}

static void options_service(uint32_t now) {
	uint8_t c;
	while (mode == SHELL_OPTIONS && menu_byte(&c)) {
		options_action(optionpanel_input(&options, c, now));
	}
	if (mode == SHELL_OPTIONS) {
		options_action(optionpanel_tick(&options, now));
	}
}

// Left with other ROMs, the machine starts with them: from the ROMs'
// screen at once, from the menu when that closes.
static void rom_panel_action(rompanel_action_t a) {
	if (a == ROMPANEL_REDRAW) {
		rom_panel_draw();
	} else if (a == ROMPANEL_CLOSE && rom_panel.changed && panel_from == SHELL_ROMS) {
		guest_open(false);
	} else if (a == ROMPANEL_CLOSE) {
		roms_due |= rom_panel.changed;
		panel_closed();
	}
}

static void rom_panel_service(uint32_t now) {
	uint8_t c;
	rom_panel_action(rompanel_stick(&rom_panel, plat->stick()));
	while (mode == SHELL_ROM_PANEL && menu_byte(&c)) {
		rom_panel_action(rompanel_input(&rom_panel, c, now));
	}
	if (mode == SHELL_ROM_PANEL) {
		rom_panel_action(rompanel_tick(&rom_panel, now));
	}
}

// The shell side's next key: its bytes through the decoder; a lone ESC
// once its timeout is over. PANEL_KEY_NONE: none.
static panel_key_t menu_key(uint8_t *c, uint32_t now) {
	while (menu_byte(c)) {
		panel_key_t key = panel_keys_input(&menu_decoder, *c, now);
		if (key != PANEL_KEY_NONE) {
			return key;
		}
	}
	*c = 0;
	return panel_keys_tick(&menu_decoder, now) ? PANEL_KEY_ESCAPE : PANEL_KEY_NONE;
}

void shell_init(const shell_config_t *config, const shell_platform_t *platform) {
	cfg = config;
	plat = platform;
	menu_head = menu_tail = 0;
	menu_requested = menu_dismissed = reset_requested = reset_due = fw_work = page_left = false;
	menu_message = NULL;
	fw_platform.stick = plat->stick;
	fw_platform.running = plat->firmware;
	fw_platform.check = plat->check;
	fw_platform.stage = plat->stage;
	fw_platform.commit = plat->commit;
	started = roms_due = asking = start_looked = start_seen = first_setup = false;
	logo = cfg->logo ? LOGO_DUE : LOGO_NONE;
	assert(cfg->n_panels <= SHELL_PANELS_MAX);
	if (cfg->options) {
		assert(cfg->options->n <= OPTIONPANEL_MAX);
		memcpy(options_saved, cfg->options->values, cfg->options->n);
	}
	bios_storage_init(NULL, NULL);
	if (cfg->machine) {
		disks_init();
		romslots_init(cfg->machine->roms);
	}
	keyroute_init(&route, config->guest_key, config->guest_ctx, on_menu_key, NULL);
	vtkeys_init(&menu_keys, menu_output, NULL);
	start_open();
}

shell_mode_t shell_poll(void) {
	uint32_t now = plat->now();
	keyroute_tick(&route, now); // the escape's hold
	if (reset_requested) { // before a menu opened after it
		reset_requested = false;
		cfg->machine->reset();
	}
	if (menu_requested && cfg->bios && !cfg->bios_in_menu) {
		menu_requested = false;
		bios_start();
	} else if (menu_requested) {
		menu_requested = false;
		menu_message = NULL;
		menu_open();
	} else if (menu_dismissed && mode == SHELL_BIOS) {
		bios_event(bios_escape(&bios));
	} else if (menu_dismissed && mode == SHELL_MENU) {
		menu_leave(NULL);
	} else if (menu_dismissed && mode == SHELL_OPTIONS) {
		options_action(optionpanel_other_key(&options)); // any key for its question
	}
	menu_dismissed = false;
	uint8_t c = 0;
	panel_key_t key = PANEL_KEY_NONE;
	if (keyroute_menu_open(&route)) {
		vtkeys_tick(&menu_keys, &menu_modes, now); // a held key repeats
		if (mode != SHELL_DISKS && mode != SHELL_OPTIONS && mode != SHELL_ROM_PANEL && mode != SHELL_PAGE &&
			mode != SHELL_PANEL && mode != SHELL_BIOS) { // they decode their own
			key = menu_key(&c, now);
		}
	}
	if (mode == SHELL_START) {
		start_service(key, c);
	} else if (mode == SHELL_ROMS) {
		roms_service(key, c);
	} else if (mode == SHELL_UPDATE) {
		fw_service(key, c);
	} else if (mode == SHELL_MENU) {
		menu_service(key, c);
	} else if (mode == SHELL_DISKS) {
		disks_service(now);
	} else if (mode == SHELL_OPTIONS) {
		options_service(now);
	} else if (mode == SHELL_ROM_PANEL) {
		rom_panel_service(now);
	} else if (mode == SHELL_PAGE) {
		page_service();
	} else if (mode == SHELL_PANEL) {
		program_panel_service(now);
	} else if (mode == SHELL_BIOS) {
		bios_service(now);
	}
	if ((mode == SHELL_UPDATE || mode == SHELL_ROM_PANEL) && panel_from != SHELL_MENU) {
		start_poll_status(); // the screen under the panel has that line
	}
	if (cfg->machine) {
		drives_poll(now);
	}
	return mode;
}
