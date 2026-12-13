#include "shell.h"

#include <assert.h>
#include <stdio.h>

#include "diskcard.h"
#include "ff.h"
#include "fwpanel.h"
#include "palette.h"
#include "panel.h"
#include "vtkeys.h"

#define COLS 80

static_assert(SHELL_FW_TOP + DRIVEPANEL_ROWS <= SHELL_STATUS_ROW, "the disk panel fits above the status line");
static_assert(SHELL_FW_TOP + FWPANEL_ROWS <= SHELL_STATUS_ROW, "the firmware panel fits above the status line");
static_assert(SHELL_MENU_TOP + SHELL_MENU_MACHINE_ROWS <= SHELL_STATUS_ROW, "the menu fits above the status line");

static const shell_config_t *cfg;
static const shell_platform_t *plat;
static shell_mode_t mode = SHELL_START;

// The keys: the guest's, or the shell's side (the start screen, the menu,
// the panels), whose keys the VT100 encoder makes bytes of for
// the main loop (events come from inside usbkbd_poll).
static keyroute_t route;
static vtkeys_t menu_keys;
static const vtkeys_modes_t menu_modes; // ANSI, cursor keys ESC [ x: what SET-UP takes
static uint8_t menu_bytes[64];
static unsigned menu_head, menu_tail; // the next to read, the next to write
static panel_keys_t menu_decoder;
static bool menu_requested; // the escape fired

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
	vtkeys_key(&menu_keys, ev, &menu_modes);
}

static void on_escape(void *ctx) {
	(void)ctx;
	menu_requested = true;
}

void shell_usb_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	keyroute_event(&route, ev);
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
static const char *menu_message; // what the menu's last key did
static char message_buf[COLS + 1];

static const char *card_info(void) {
	return plat->card_info();
}

static void card_closing(void) {
	if (cfg->machine->closing) {
		cfg->machine->closing();
	}
}

static const diskcard_config_t card_config = {.info = card_info, .closing = card_closing,
	.no_card = "No SD card found (S in the menu looks again)"};

static void disks_init(void) {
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
}

static bool fixed_mounted(void) {
	for (unsigned d = 0; d < drives_count(); ++d) {
		if (drives_slot(d)->fixed && drives_name(d)) {
			return true;
		}
	}
	return false;
}

// What was found at a look at the card; unformatted: what to do about a card
// without a file system, or "".
static void card_say(bool ok, const char *unformatted) {
	const char *info = plat->card_info();
	if (ok) {
		snprintf(message_buf, sizeof message_buf, " SD card: %s", info ? info : "mounted");
	} else if (info) {
		snprintf(message_buf, sizeof message_buf, " SD card: no FAT file system on it%s", unformatted);
	} else {
		snprintf(message_buf, sizeof message_buf, " SD card: none found (%s)", plat->card_pins);
	}
}

// S: the card mounted again, and the drives as saved on it. It may be
// another card with disks of the same names, so a machine with a fixed
// drive, before or now, starts again.
static void card_check(void) {
	reset_due |= fixed_mounted();
	bool ok = diskcard_mount();
	reset_due |= fixed_mounted();
	card_say(ok, " (D, then F formats it)");
	menu_message = message_buf;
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
static shell_mode_t fw_back; // where leaving it goes: the menu, the start screen or the ROMs'

static bool fw_mount(char *info, size_t n) {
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

static void start_draw_status(void) {
	char text[COLS + 1];
	snprintf(text, sizeof text, " keyboards %u  USB stick %s", start_keyboards, start_stick ? "mounted" : "none");
	screen_clear_line(cfg->screen, SHELL_STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(cfg->screen, 0, SHELL_STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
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
}

// ---- a machine's ROMs (romfile.h), and the screen while one is missing

#define ROMS_LIST_ROW 6   // after the card's line: what was found, then what would do
#define ROMS_KEYS_ROW 20  // and the two rows below it

static rom_result_t rom_results[SHELL_ROMS_MAX];
static rom_report_t rom_reports[SHELL_ROMS_MAX];

const rom_report_t *shell_rom(unsigned n) {
	return &rom_reports[n];
}

// All of them, also after one is missing: the screen then says everything
// that is wrong at once.
static bool roms_load(void) {
	const shell_machine_t *m = cfg->machine;
	bool ok = true;
	for (unsigned i = 0; i < m->n_roms; ++i) {
		const shell_rom_t *r = &m->roms[i];
		rom_results[i] = rom_load(drives_dir(), r->known, r->n, r->buf, &rom_reports[i]);
		ok &= rom_results[i] == ROM_LOADED;
	}
	return ok;
}

// Every version of the missing ROMs that fits from row to above the keys.
static void roms_draw_known(unsigned row) {
	const shell_machine_t *m = cfg->machine;
	char text[COLS + 1];
	for (unsigned i = 0; i < m->n_roms; ++i) {
		for (unsigned k = 0; rom_results[i] != ROM_LOADED && k < m->roms[i].n; ++k) {
			const rom_t *rom = &m->roms[i].known[k];
			if (row >= ROMS_KEYS_ROW - 1) {
				return;
			}
			snprintf(text, sizeof text, "   %-30s %7lu bytes  CRC-32 %08lx", rom->name, (unsigned long)rom->size,
				(unsigned long)rom->crc);
			screen_puts(cfg->screen, 0, row++, text, PALETTE_TEXT, PALETTE_BACKGROUND);
		}
	}
}

static void roms_open(void) {
	const shell_machine_t *m = cfg->machine;
	screen_t *s = cfg->screen;
	char text[COLS + 1];
	mode = SHELL_ROMS;
	clear_rows(0, SHELL_STATUS_ROW);
	screen_puts(s, 0, 0, cfg->title, PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, 2, m->n_roms == 1 ? "The machine cannot start without its ROM."
		: "The machine cannot start without its ROMs.", PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	card_say(diskcard_mounted(), "");
	screen_puts(s, 0, ROMS_LIST_ROW - 2, message_buf, PALETTE_TEXT, PALETTE_BACKGROUND);
	unsigned row = ROMS_LIST_ROW - 1;
	for (unsigned i = 0; i < m->n_roms; ++i) {
		rom_message(text, sizeof text, m->roms[i].what, drives_dir(), rom_results[i], &rom_reports[i]);
		screen_puts(s, 1, row++, text, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	snprintf(text, sizeof text, " These will do, in %s on the card, whatever the file is called:", drives_dir());
	screen_puts(s, 0, row + 1, text, PALETTE_TEXT, PALETTE_BACKGROUND);
	roms_draw_known(row + 2);
	screen_puts(s, 0, ROMS_KEYS_ROW, " S or Return  look again, after changing the card", PALETTE_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(s, 0, ROMS_KEYS_ROW + 1,
		" U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)", PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, ROMS_KEYS_ROW + 2, " R  restart the board", PALETTE_TEXT, PALETTE_BACKGROUND);
	start_draw_status();
}

// The guest: a machine's card, drives and ROMs (one missing: its screen
// instead), its keys, the escape set, its screen.
static void guest_open(void) {
	if (cfg->machine) {
		diskcard_mount();
		if (!roms_load()) {
			roms_open();
			return;
		}
	}
	mode = SHELL_GUEST;
	keyroute_menu(&route, false, plat->now());
	keyroute_escape_t escape = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&route, &escape, on_escape, NULL);
	clear_rows(0, SHELL_STATUS_ROW);
	cfg->guest_start();
}

// ---- the menu over the running guest

#define MENU_LINES (SHELL_MENU_MACHINE_ROWS - 2)

// The menu's lines, the last two what the last key did and the note.
static unsigned menu_lines(const char *lines[MENU_LINES]) {
	unsigned n = 0;
	if (cfg->machine) {
		lines[n++] = " D  the disks: mount, make, rename and delete them, format the card";
		lines[n++] = " W  reset the machine";
		if (cfg->machine->cold_boot) {
			lines[n++] = " C  cold boot: the machine as from power-on";
		}
		lines[n++] = " S  check the SD card again, after changing it";
	}
	lines[n++] = " U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)";
	lines[n++] = " R  restart the board";
	lines[n++] = " Esc or Return  back";
	lines[n++] = menu_message ? menu_message : "";
	lines[n++] = reset_due ? " The machine resets when the menu closes: its disks changed." : cfg->menu_note;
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
	keyroute_menu(&route, true, plat->now()); // the escape did already
	const char *lines[MENU_LINES];
	cover(SHELL_MENU_TOP, menu_lines(lines) + 2);
	menu_draw();
}

// Back to the guest; start: its machine's reset or cold boot, or NULL, when
// only disks that changed under it reset it.
static void menu_close(void (*start)(void)) {
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
	if (cfg->uncover) {
		cfg->uncover();
	}
	mode = SHELL_GUEST;
	keyroute_menu(&route, false, plat->now());
	if (!start && reset_due) {
		start = cfg->machine->reset;
	}
	reset_due = false;
	if (start) {
		start();
	}
}

// A panel from the menu, taller than it.
static void panel_rows(void) {
	cover(SHELL_FW_TOP, SHELL_STATUS_ROW - SHELL_FW_TOP);
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
}

static void disks_open(void) {
	mode = SHELL_DISKS;
	panel_rows();
	drivepanel_open(&disks, &disks_program);
	disks_draw();
}

// The update, from the menu, the start screen or the ROMs': it goes back there.
static void fw_open(void) {
	fw_back = mode;
	mode = SHELL_UPDATE;
	if (fw_back == SHELL_MENU) {
		panel_rows();
	} else {
		clear_rows(fw_back == SHELL_ROMS ? ROMS_LIST_ROW - 2 : SHELL_START_COUNT_ROW, SHELL_STATUS_ROW - 1);
	}
	fwpanel_open(&fw);
	fw_work = true; // the search
	fw_draw();
}

// ---- the shell side's keys: PANEL_KEY_BYTE with its byte, or another
// key (PANEL_KEY_NONE: none); on the start screen any key counts

static void start_service(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_BYTE && (c == 'u' || c == 'U')) {
		fw_open();
		return;
	}
	uint32_t now = plat->now();
	if (key != PANEL_KEY_NONE || (int32_t)(now - start_deadline) >= 0) {
		guest_open();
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
	} else if (c == 's' || c == 'S' || panel_is_enter(c)) {
		guest_open();
	}
}

static void menu_service(panel_key_t key, uint8_t c) {
	const shell_machine_t *m = cfg->machine;
	if (key == PANEL_KEY_ESCAPE || (key == PANEL_KEY_BYTE && panel_is_enter(c))) {
		menu_close(NULL);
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
		if (m) {
			disks_open();
			return;
		}
		break;
	case 'w':
		if (m) {
			menu_close(m->reset);
			return;
		}
		break;
	case 'c':
		if (m && m->cold_boot) {
			menu_close(m->cold_boot);
			return;
		}
		break;
	case 's':
		if (m) {
			card_check();
		}
		break;
	default:
		break;
	}
	menu_draw();
}

// A byte for the mount panel (it has a key decoder of its own), or its
// Escape key's timeout; the work at once, as this is the main loop.
static void disks_action(drivepanel_action_t a) {
	static drivepanel_progress_t progress = {.show = disks_show};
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
			if (fw_back == SHELL_MENU) {
				clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
				menu_open();
			} else if (fw_back == SHELL_ROMS) {
				roms_open();
			} else {
				start_open();
			}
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
	menu_requested = reset_due = fw_work = false;
	menu_message = NULL;
	fw_platform.stick = plat->stick;
	fw_platform.running = plat->firmware;
	fw_platform.check = plat->check;
	fw_platform.stage = plat->stage;
	fw_platform.commit = plat->commit;
	if (cfg->machine) {
		disks_init();
	}
	keyroute_init(&route, config->guest_key, config->guest_ctx, on_menu_key, NULL);
	vtkeys_init(&menu_keys, menu_output, NULL);
	start_open();
}

shell_mode_t shell_poll(void) {
	uint32_t now = plat->now();
	keyroute_tick(&route, now); // the escape's hold
	if (menu_requested) {
		menu_requested = false;
		menu_message = NULL;
		menu_open();
	}
	uint8_t c = 0;
	panel_key_t key = PANEL_KEY_NONE;
	if (keyroute_menu_open(&route)) {
		vtkeys_tick(&menu_keys, &menu_modes, now); // a held key repeats
		if (mode != SHELL_DISKS) {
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
	}
	if (cfg->machine) {
		drives_poll(now);
	}
	return mode;
}
