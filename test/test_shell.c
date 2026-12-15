// The shell around a guest program (src/ui/shell.h, bd c0e.10.2): a guest
// without disks, as keyview and gfxtest have it, and a PC-like machine
// whose card the shell keeps: mounted with its drives while the guest runs,
// changed from the menu, let go before an update or a restart.

#include <stdio.h>
#include <string.h>

#include "crc32.h"
#include "diskcard.h"
#include "diskio_ram.h"
#include "ff.h"
#include "fwpanel.h"
#include "scratch.h"
#include "shell.h"
#include "test.h"
#include "test_helpers.h"

#define VOLUME_SECTORS (64u * 1024 * 1024 / 512)

// ---- the machine's disks ----

enum { FLOPPY = 1, HARD };
static const drives_geometry_t geometry[] = {
	[FLOPPY - 1] = DRIVES_GEOMETRY("360 KB floppy", "360", 40, 2, 9, 512, 1, true),
	[HARD - 1] = DRIVES_GEOMETRY("10 MB hard disk", "10MB", 306, 4, 17, 512, 1, true),
};
static const drives_slot_t slots[] = {
	{"A", DRIVES_TAKES(FLOPPY), .unit = 0x00, .image = "DOS"},
	{"B", DRIVES_TAKES(FLOPPY), .unit = 0x01},
	{"HD0", DRIVES_TAKES(HARD), .unit = 0x80, .fixed = true},
};
static const drives_config_t pc = {
	.dir = "/PC", .ext = "IMG", .drives = 3, .formats = 2, .blank = 0xf6, .geometry = geometry, .slots = slots,
};

static uint8_t buf[SCRATCH_SIZE];

// A card with the floppies DOS and WORK, the hard disk C, and
// FIRMWARE.UF2; by itself, so that the shell finds it as after power-on.
static void make_card(bool disks) {
	static FATFS fs;
	drives_init(&pc);
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, buf, sizeof buf), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	if (disks) {
		CHECK_EQ(drives_create("DOS", FLOPPY, buf, sizeof buf, NULL, NULL), DRIVES_OK);
		CHECK_EQ(drives_create("WORK", FLOPPY, buf, sizeof buf, NULL, NULL), DRIVES_OK);
		CHECK_EQ(drives_create("C", HARD, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	}
	FIL f;
	CHECK_EQ(f_open(&f, FWPANEL_FILE, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
	CHECK_EQ(f_unmount(""), FR_OK);
}

// ---- the board ----

static uint32_t clock_ms;
static bool card_in;
static unsigned keyboards, shows, busy_calls, restarts, commits;
static bool mounted_at_commit, mounted_at_restart; // a drive, or the card

static uint32_t now(void) {
	return clock_ms;
}
static unsigned count_keyboards(void) {
	return keyboards;
}
static bool stick_in;
static bool stick(void) {
	return stick_in;
}
static const char *card_info(void) {
	return card_in ? "RAM, 64 MB" : NULL;
}
static bool hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	if (i == 1) { // 0: one this board does not have
		strcpy(name, "CPU");
		strcpy(text, "8088 at 4 MHz");
	}
	return i < 2;
}
static void show(screen_t *s) {
	(void)s;
	++shows;
}
static void busy(void) {
	++busy_calls;
}
static bool anything_open(void) {
	return drives_name(0) || drives_name(1) || drives_name(2) || diskcard_mounted() || diskcard_fs()->fs_type;
}
static void restart(void) {
	++restarts;
	mounted_at_restart = anything_open();
}
static const firmware_id_t running = {.name = "pc", .version = "v1", .board = "host"};
static bool check(const char *path, firmware_id_t *id, char *info, size_t n) {
	*id = running;
	snprintf(info, n, "%s", path);
	return true;
}
static bool stage(const char *path, void (*progress)(void *ctx, uint32_t done, uint32_t total), void *ctx,
	char *info, size_t n) {
	(void)path;
	(void)info;
	(void)n;
	progress(ctx, 1, 1);
	return true;
}
static void commit(void) {
	++commits;
	mounted_at_commit = anything_open();
}
static const shell_platform_t host = {
	.now = now, .keyboards = count_keyboards, .stick = stick, .card_info = card_info, .card_pins = "GP4-7",
	.hardware = hardware, .show = show, .busy = busy, .restart = restart, .firmware = &running, .check = check, .stage = stage,
	.commit = commit,
};

// ---- the guest ----

static screen_t screen;
static unsigned starts, guest_keys, covered_top, covered_rows, uncovers, resets, cold_boots, closings;
static char a_at_start[DRIVES_NAME_MAX + 1]; // what was in A: when the guest started
static shell_mode_t mode;

static void guest_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	guest_keys += ev->down;
}
static void guest_start(void) {
	++starts;
	snprintf(a_at_start, sizeof a_at_start, "%s", drives_name(0) ? drives_name(0) : "");
	screen_puts(&screen, 0, 0, "the guest", 7, 0);
}
static void guest_cover(unsigned top, unsigned rows) {
	covered_top = top;
	covered_rows = rows;
}
static void guest_uncover(void) {
	++uncovers;
}
static void reset(void) {
	++resets;
}
static void cold_boot(void) {
	++cold_boots;
}
static void closing(void) {
	++closings;
}

static const shell_machine_t machine = {
	.disks = {.drives_title = "The PC's drives", .disks_title = "The PC's disks", .no_disks = "None yet: N makes one"},
	.reset = reset, .cold_boot = cold_boot, .closing = closing,
};
static const shell_machine_t plain_machine = {
	.disks = {.drives_title = "The PC's drives", .disks_title = "The PC's disks", .no_disks = "None yet: N makes one"},
	.reset = reset,
};

// One that needs two ROMs from the card: either version of the first.
static uint8_t bios[2][1024], video_rom[512], rom_memory[0x4000];
#define bios_buf (rom_memory + 0x3c00)
#define video_buf rom_memory
static rom_t bios_versions[2], video_versions[1];
static const romslot_t rom_slots[] = {
	{"VIDEO", "The video ROM", 0xc000, 512, "VIDEO.ROM", video_versions, 1, .needed = true},
	{"OPT", "An option ROM", 0xd000, 2048, NULL, video_versions, 0, .needed = false},
	{"BIOS", "The BIOS", 0xfc00, 1024, "BIOS.ROM", bios_versions, 2, .needed = true},
};
static const romslots_config_t roms = {
	.title = "The PC's ROMs", .slots = rom_slots, .n = 3, .memory = rom_memory, .base = 0xc000,
	.size = sizeof rom_memory,
};
static const shell_machine_t rom_machine = {
	.disks = {.drives_title = "The PC's drives", .disks_title = "The PC's disks", .no_disks = "None yet: N makes one"},
	.reset = reset, .cold_boot = cold_boot, .roms = &roms,
};

static void make_roms(void) {
	memset(bios[0], 2, sizeof bios[0]);
	memset(bios[1], 1, sizeof bios[1]);
	memset(video_rom, 9, sizeof video_rom);
	bios_versions[0] = (rom_t){"BIOS 2", sizeof bios[0], crc32_update(0, bios[0], sizeof bios[0])};
	bios_versions[1] = (rom_t){"BIOS 1", sizeof bios[1], crc32_update(0, bios[1], sizeof bios[1])};
	video_versions[0] = (rom_t){"Video", sizeof video_rom, crc32_update(0, video_rom, sizeof video_rom)};
}

// A file put on the card as a PC would, the shell's mount aside.
static void put(const char *path, const uint8_t *data, unsigned n) {
	static FATFS fs;
	FIL f;
	UINT done;
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, data, n, &done), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
	CHECK_EQ(f_unmount(""), FR_OK);
}

// The guest's settings (test_optionpanel has the panel's own tests).
static uint8_t setting[2];
static unsigned saves, modes_shown;
static void set_display(void) {
	++modes_shown;
}
static bool save_fails;
static bool save(void) {
	if (save_fails) {
		return false;
	}
	++saves;
	return true;
}
static const settings_field_t display_field = {"Display", 2, {1, 2}, {"low", "high"}, SETTINGS_PAGE_NONE};
static const settings_field_t color_field = {"Color", 2, {1, 2}, {"red", "blue"}, SETTINGS_PAGE_NONE};
static const optionpanel_field_t fields[] = {{&display_field, 0}, {&color_field, 0}};
static const optionpanel_program_t program = {
	.title = "The guest's settings", .menu = "the settings: color", .fields = fields, .n = 2, .values = setting,
	.display = 0, .set_display = set_display, .save = save,
};
static const optionpanel_program_t *options; // start's
static const shell_page_t *page;              // start's too

// The program's logo (bd k3o.23): whether the output has room for it.
static bool logo_fits, logo_on;
static unsigned logos;
static bool logo_show(void) {
	++logos;
	logo_on = logo_fits;
	return logo_fits;
}
static void logo_end(void) {
	CHECK(logo_on);
	logo_on = false;
}
static bool with_logo; // start's

// A panel of the program's own (bd k3o.17): a byte 'x' changes something
// the program keeps (extra), Return closes it, as Escape does.
static unsigned panel_opens, panel_bytes, panel_ticks, put_backs;
static bool extra, extra_saved;
static void own_open(void) {
	++panel_opens;
}
static shell_panel_action_t own_input(uint8_t c, uint32_t now_ms) {
	(void)now_ms;
	++panel_bytes;
	if (c == 'x') {
		extra = true;
		return SHELL_PANEL_REDRAW;
	}
	return c == '\r' || c == 0x1b ? SHELL_PANEL_CLOSE : SHELL_PANEL_NONE;
}
static shell_panel_action_t own_tick(uint32_t now_ms) {
	(void)now_ms;
	++panel_ticks;
	return SHELL_PANEL_NONE;
}
static void own_draw(screen_t *s, unsigned top) {
	screen_puts(s, 0, top, extra ? "The own panel: x" : "The own panel", 7, 0);
}
static const shell_panel_t own_panel = {.letter = 'p', .line = " P  the own panel", .rows = 6, .open = own_open,
	.input = own_input, .tick = own_tick, .draw = own_draw};
static const shell_panel_t *const own_panels[] = {&own_panel};
static bool with_panel; // start's
static bool extra_changed(void) {
	return extra != extra_saved;
}
static void extra_put_back(void) {
	++put_backs;
	extra = extra_saved;
}

static void start(const shell_machine_t *m) {
	static shell_config_t config;
	config = (shell_config_t){
		.screen = &screen, .title = "the test", .menu_title = "test menu", .menu_note = " The note.",
		.starts_now = "Any other key starts it now.", .countdown = "It starts in %u s.", .box_bg = 4,
		.guest_key = guest_key, .guest_start = guest_start, .cover = guest_cover, .uncover = guest_uncover,
		.machine = m, .options = options, .page = page,
		.logo = with_logo ? logo_show : NULL, .logo_end = with_logo ? logo_end : NULL,
		.panels = with_panel ? own_panels : NULL, .n_panels = with_panel, .changed = with_panel ? extra_changed : NULL,
		.put_back = with_panel ? extra_put_back : NULL,
	};
	clock_ms = 1000;
	keyboards = 1;
	shows = busy_calls = restarts = commits = 0;
	starts = guest_keys = covered_top = covered_rows = uncovers = resets = cold_boots = closings = 0;
	screen_init(&screen, 80, 7, 0);
	shell_init(&config, &host);
	mode = shell_poll();
}

// ---- keys ----

#define ESC 0x29
#define RETURN 0x28
#define TAB 0x2b
#define RIGHT 0x4f
#define DOWN 0x51
#define F10 0x43

static void event(uint8_t usage, bool down) {
	static uint8_t modifiers;
	if (usage >= HIDKEYS_LEFT_CTRL) {
		uint8_t bit = (uint8_t)(1u << (usage - HIDKEYS_LEFT_CTRL));
		modifiers = (uint8_t)(down ? modifiers | bit : modifiers & ~bit);
	}
	shell_usb_key(NULL, &(key_event_t){.usage = usage, .down = down, .modifiers = modifiers, .time_ms = clock_ms});
}

// A key pressed and let go, and long enough for a lone ESC to count.
static void key(uint8_t usage) {
	event(usage, true);
	event(usage, false);
	mode = shell_poll();
	clock_ms += PANEL_ESC_TIMEOUT_MS;
	mode = shell_poll();
}

static void type(const char *letters) {
	for (; *letters; ++letters) {
		key((uint8_t)(*letters - 'a' + 4));
	}
}

static void hold_escape(void) {
	event(HIDKEYS_LEFT_CTRL, true);
	event(HIDKEYS_LEFT_CTRL + 2, true); // Alt
	event(KEYROUTE_USAGE_DELETE, true);
	mode = shell_poll();
	clock_ms += KEYROUTE_ESCAPE_HOLD_MS;
	mode = shell_poll();
	event(KEYROUTE_USAGE_DELETE, false);
	event(HIDKEYS_LEFT_CTRL + 2, false);
	event(HIDKEYS_LEFT_CTRL, false);
	mode = shell_poll();
}

static bool shown(const char *want) {
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		char line[81] = "";
		for (unsigned c = 0; c < 80; ++c) {
			line[c] = (char)screen_glyph(&screen, c, r);
		}
		if (strstr(line, want)) {
			return true;
		}
	}
	return false;
}

static bool mounted(unsigned drive, const char *name) {
	return drives_name(drive) && strcmp(drives_name(drive), name) == 0;
}

// ---- the tests ----

// A guest without disks: the card is only the update's.
static void test_plain_guest(void) {
	make_card(true);
	card_in = true;
	start(NULL);
	CHECK_EQ(mode, SHELL_START);
	CHECK(shown("the test") && shown("It starts in 10 s.") && shown("keyboards 1"));
	clock_ms += 9000;
	keyboards = 2;
	mode = shell_poll();
	CHECK(shown("It starts in 1 s.") && shown("keyboards 2"));
	CHECK(shown("8088 at 4 MHz") && !shown("SD card  ") && !shown("Disk drives"));
	clock_ms += 1000;
	mode = shell_poll();
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(starts, 1);
	CHECK(!diskcard_mounted() && !drives_name(0));
	type("ab");
	CHECK_EQ(guest_keys, 2);

	hold_escape();
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("test menu") && shown(" U  update") && shown(" R  restart the board") && shown("The note."));
	CHECK(!shown(" D  ") && !shown(" W  ") && !shown(" S  "));
	CHECK_EQ(covered_top, SHELL_MENU_TOP);
	CHECK_EQ(covered_rows, SHELL_MENU_ROWS);
	unsigned before = guest_keys;
	type("dwcs"); // a machine's
	CHECK_EQ(mode, SHELL_MENU);
	CHECK_EQ(resets + cold_boots, 0);
	CHECK(!diskcard_mounted());

	type("u");
	CHECK_EQ(mode, SHELL_UPDATE);
	CHECK_EQ(covered_top, SHELL_FW_TOP);
	CHECK(shown("pc v1"));
	CHECK(diskcard_fs()->fs_type != 0);
	type("n");
	CHECK_EQ(mode, SHELL_MENU);
	CHECK_EQ(diskcard_fs()->fs_type, 0); // let go again
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(uncovers, 1);
	CHECK_EQ(guest_keys, before);
	CHECK(!shown("test menu"));
}

// F11, F12 and Pause for a machine that has them not.
static void test_hot_keys(void) {
	static shell_machine_t hot;
	hot = machine;
	make_card(true);
	card_in = true;
	start(&hot); // another machine's: its own keys
	key(RETURN);
	key(KEYROUTE_USAGE_F11);
	key(KEYROUTE_USAGE_F12);
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(guest_keys, 3);
	CHECK_EQ(resets, 0);

	hot.hot_keys = true;
	start(&hot);
	key(KEYROUTE_USAGE_F12); // nothing on the start screen
	CHECK_EQ(mode, SHELL_START);
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 0);
	key(KEYROUTE_USAGE_F11);
	CHECK_EQ(resets, 1);
	CHECK_EQ(mode, SHELL_GUEST);
	key(KEYROUTE_USAGE_F12);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("test menu") && shown("(F11 "));
	key(KEYROUTE_USAGE_F11); // not over the menu
	CHECK_EQ(resets, 1);
	key(KEYROUTE_USAGE_F12);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(!shown("test menu"));
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_MENU);
	type("d");
	CHECK_EQ(mode, SHELL_DISKS);
	key(KEYROUTE_USAGE_F12); // nor out of a panel
	CHECK_EQ(mode, SHELL_DISKS);
	key(ESC);
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	CHECK_EQ(guest_keys, 0);
	// Both within a pass: the reset, then the menu, which has the next key.
	event(KEYROUTE_USAGE_F11, true);
	event(KEYROUTE_USAGE_F12, true);
	event(RETURN, true);
	mode = shell_poll();
	CHECK_EQ(resets, 2);
	CHECK_EQ(guest_keys, 0);
	CHECK_EQ(mode, SHELL_GUEST); // Return closed it
	event(KEYROUTE_USAGE_F11, false);
	event(KEYROUTE_USAGE_F12, false);
	event(RETURN, false);
	hold_escape();
	CHECK_EQ(mode, SHELL_MENU);
}

// ---- a program's page: every key event but F12's and Pause's downs

static unsigned page_opens, page_closes, page_downs, page_draws;
static uint8_t page_last; // the last usage it had

static void page_open(void) {
	++page_opens;
}

static void page_key(const key_event_t *ev) {
	page_last = ev->usage;
	page_downs += ev->down;
}

static void page_draw(screen_t *s, unsigned rows) {
	++page_draws;
	CHECK_EQ(rows, SHELL_STATUS_ROW);
	screen_puts(s, 0, 0, "The page.", 7, 0);
}

static void page_close(void) {
	++page_closes;
}

static const shell_page_t a_page = {.letter = 'k', .line = " K  the page", .open = page_open,
	.key = page_key, .draw = page_draw, .close = page_close};

// K opens it over the whole guest; Esc is the page's, F12 goes back to the
// menu, without a key held or left over there.
static void test_page(void) {
	static shell_machine_t hot;
	hot = machine;
	hot.hot_keys = true;
	make_card(true);
	card_in = true;
	page = &a_page;
	page_opens = page_closes = page_downs = page_draws = 0;
	start(&hot);
	key(RETURN);
	hold_escape();
	CHECK_EQ(covered_rows, SHELL_MENU_MACHINE_ROWS - 3); // all but M and V
	CHECK(shown(" K  the page"));
	guest_keys = 0; // the escape's chord was the guest's
	type("k");
	CHECK_EQ(mode, SHELL_PAGE);
	CHECK_EQ(page_opens, 1);
	CHECK_EQ(covered_top, 0);
	CHECK_EQ(covered_rows, SHELL_STATUS_ROW);
	CHECK(shown("The page.") && !shown("test menu"));
	CHECK(page_draws > 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_PAGE);
	type("aw"); // not the menu's W
	CHECK_EQ(mode, SHELL_PAGE);
	CHECK_EQ(page_downs, 3);
	CHECK_EQ(page_last, 0x1a);
	CHECK_EQ(resets, 0);
	CHECK_EQ(guest_keys, 0);
	key(KEYROUTE_USAGE_F12);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK_EQ(page_closes, 1);
	CHECK_EQ(page_downs, 3);
	CHECK(shown("test menu") && !shown("The page."));
	CHECK_EQ(covered_top, SHELL_MENU_TOP);
	CHECK(uncovers > 0);
	type("k"); // again, and Pause leaves it too
	CHECK_EQ(page_opens, 2);
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK_EQ(page_closes, 2);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	page = NULL;
}

// V: the program's settings, with a machine or without.
static void test_options(void) {
	make_card(true);
	card_in = true;
	for (unsigned with = 0; with < 2; ++with) {
		options = &program;
		setting[0] = setting[1] = 1;
		start(with ? &machine : NULL);
		saves = modes_shown = 0;
		key(RETURN);
		hold_escape();
		CHECK(shown(" V  the settings: color"));
		type("v");
		CHECK_EQ(mode, SHELL_OPTIONS);
		CHECK(shown("The guest's settings") && !shown("test menu"));
		CHECK_EQ(covered_top, SHELL_STATUS_ROW - OPTIONPANEL_ROWS(2));
		CHECK_EQ(covered_rows, OPTIONPANEL_ROWS(2));
		key(DOWN);
		key(RIGHT);
		CHECK_EQ(setting[1], 2);
		key(ESC);
		CHECK_EQ(mode, SHELL_MENU);
		CHECK_EQ(setting[1], 1);
		CHECK(shown("test menu") && !shown("The guest's settings") && !shown("saved"));
		type("v");
		key(RIGHT);
		covered_rows = 0;
		key(RETURN);
		CHECK_EQ(modes_shown, 1);
		CHECK_EQ(covered_top, DISPLAYASK_TOP); // the question's box only
		CHECK_EQ(covered_rows, DISPLAYASK_ROWS);
		CHECK(shown("Press any key to keep it.") && !shown("The guest's settings"));
		clock_ms += DISPLAYASK_MS;
		mode = shell_poll();
		CHECK_EQ(modes_shown, 2); // no key: the old one
		CHECK_EQ(covered_rows, OPTIONPANEL_ROWS(2));
		CHECK(shown("The guest's settings") && shown("No key came") && !shown("Press any key"));
		key(RIGHT);
		key(RETURN);
		CHECK_EQ(modes_shown, 3);
		key(RIGHT); // an arrow's bytes are no menu keys: C is the cold boot
		CHECK_EQ(mode, SHELL_MENU);
		CHECK(shown(" F10 or S  save the settings: not saved yet"));
		CHECK_EQ(saves, 0); // the menu's
		CHECK_EQ(cold_boots, 0);
		CHECK_EQ(setting[0], 2);
		type("s");
		CHECK_EQ(saves, 1);
		CHECK_EQ(mode, SHELL_GUEST);
		CHECK_EQ(guest_keys, 3); // the escape's
	}
	options = NULL;
	start(NULL);
	key(RETURN);
	hold_escape();
	CHECK(!shown(" V  "));
	type("v");
	CHECK_EQ(mode, SHELL_MENU);
}

// A key on the start screen starts the machine with its card mounted and
// its drives as saved; what it writes reaches the card by itself.
static void test_machine_card(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	CHECK(!diskcard_mounted());
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(strcmp(a_at_start, "DOS") == 0); // there when the guest started
	CHECK(diskcard_mounted() && !diskcard_problem());

	uint8_t sector[512];
	memset(sector, 0x5a, sizeof sector);
	CHECK_EQ(drives_write_sector(0, 1, 0, 1, sector, NULL), DRIVES_ST_OK);
	mode = shell_poll();
	clock_ms += 300;
	(void)diskio_ram_max_write();
	mode = shell_poll();
	CHECK(diskio_ram_max_write() > 0);

	// The menu, with the machine's entries.
	hold_escape();
	CHECK_EQ(covered_rows, SHELL_MENU_MACHINE_ROWS - 4); // no M, V or page
	CHECK(!shown(" M  "));
	CHECK(shown(" D  the disks") && shown(" W  reset the machine") && shown(" C  cold boot") &&
		!shown(" S  ") && shown(" U  update") && shown("The note."));
	CHECK(mounted(0, "DOS")); // under the menu too
	type("w");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	hold_escape();
	type("c");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(resets, 1);
	CHECK_EQ(uncovers, 2);

	// A machine without a cold boot of its own.
	start(&plain_machine);
	key(RETURN);
	hold_escape();
	CHECK_EQ(covered_rows, SHELL_MENU_MACHINE_ROWS - 5);
	CHECK(!shown(" C  cold boot"));
	type("c");
	CHECK_EQ(mode, SHELL_MENU);
}

// D: the mount panel. A floppy changes under the machine, the hard disk
// resets it when the menu closes.
static void test_machine_disks(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	key(RETURN);
	hold_escape();
	type("d");
	CHECK_EQ(mode, SHELL_DISKS);
	CHECK_EQ(covered_top, SHELL_FW_TOP);
	CHECK(shown("The PC's drives") && shown("DOS") && !shown("test menu"));
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	CHECK_EQ(mode, SHELL_DISKS);
	CHECK(shown("Done"));
	CHECK(mounted(0, "DOS") && mounted(1, "WORK"));
	key(ESC);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(!shown("The PC's drives") && shown("The note."));
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 0);

	hold_escape();
	type("d");
	key(DOWN);
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	CHECK(mounted(drives_of_unit(0x80), "C"));
	// Another change after it does not forget the reset.
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	CHECK(!drives_name(1));
	key(ESC);
	CHECK(shown("The machine resets when the menu closes"));
	CHECK_EQ(resets, 0);
	key(RETURN);
	CHECK_EQ(resets, 1);
	hold_escape();
	CHECK(shown("The note.")); // once
	key(ESC);
	CHECK_EQ(resets, 1);

	// A new disk, the hang check kept quiet; the card formatted with the
	// shell's own hooks.
	hold_escape();
	type("d");
	key(TAB);
	type("nnewdisk");
	key(RETURN);
	key(RETURN);
	CHECK(shown("Made NEWDISK, a blank 360 KB floppy"));
	CHECK(busy_calls > 0 && shows > 0);
	type("f");
	CHECK(shown("RAM, 64 MB, as FAT12/16"));
	unsigned closed = closings;
	type("format");
	key(RETURN);
	CHECK(shown("Formatted"));
	CHECK(closings > closed);
	CHECK(diskcard_mounted() && !drives_name(0));
	CHECK_EQ(drives_image_format("DOS"), DRIVES_NONE);
	key(ESC);
	type("w"); // the reset it needs, by hand: not twice
	CHECK_EQ(resets, 2);
	hold_escape();
	key(ESC);
	CHECK_EQ(resets, 2);
}

// The menu left with settings not saved: it asks, whichever way.
static void test_options_asked(void) {
	make_card(true);
	card_in = true;
	options = &program;
	setting[0] = setting[1] = 1;
	saves = modes_shown = 0;
	start(&machine);
	key(RETURN);
	hold_escape();
	CHECK(shown(" F10 or S  save the settings") && !shown("not saved yet"));
	key(ESC); // nothing changed
	CHECK_EQ(mode, SHELL_GUEST);

	// Back, then N: as before, the display mode too.
	hold_escape();
	type("v");
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	type("v");
	key(RIGHT);
	key(RETURN);
	key(RETURN); // keeps the display mode
	CHECK_EQ(modes_shown, 1);
	CHECK(setting[0] == 2 && setting[1] == 2);
	key(ESC);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("Save the changes? Y / N, Esc: back"));
	type("wcu"); // no answers
	CHECK_EQ(mode, SHELL_MENU);
	CHECK_EQ(resets + cold_boots, 0);
	key(ESC);
	CHECK(mode == SHELL_MENU && !shown("Save the changes?") && shown("not saved yet"));
	key(RETURN);
	CHECK(shown("Save the changes?"));
	type("n");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(setting[0] == 1 && setting[1] == 1);
	CHECK_EQ(modes_shown, 2);
	CHECK_EQ(saves, 0);

	// A reset and a cold boot ask first, and are done after either answer.
	hold_escape();
	type("v");
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	type("w");
	CHECK_EQ(mode, SHELL_MENU);
	CHECK_EQ(resets, 0);
	type("y");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	CHECK_EQ(saves, 1);
	hold_escape();
	CHECK(!shown("not saved yet"));
	type("v");
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	type("cn");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(setting[1], 2); // as saved
	CHECK_EQ(saves, 1);

	// F10; and one that fails leaves the menu up.
	hold_escape();
	type("v");
	key(DOWN);
	key(RIGHT);
	key(RETURN);
	save_fails = true;
	key(F10);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("Saving to flash failed") && shown("not saved yet"));
	save_fails = false;
	key(F10);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(saves, 2);
	options = NULL;
}

// No card detect, so the disks' panel looks again: C.
static void test_machine_check_card(void) {
	diskio_ram_free();
	drives_init(&pc);
	card_in = false;
	start(&machine);
	key(RETURN);
	CHECK_EQ(starts, 1); // without disks
	CHECK_EQ(a_at_start[0], 0);
	CHECK(diskcard_problem() != NULL);
	hold_escape();
	type("d");
	CHECK(shown("No SD card found") && shown("C check the card"));
	type("c");
	CHECK_EQ(mode, SHELL_DISKS);
	CHECK(shown("SD card: none found (GP4-7)"));
	key(TAB);
	CHECK(shown("The PC's drives") && shown("C check the card"));
	key(TAB);

	make_card(true);
	card_in = true;
	type("c");
	CHECK(shown("SD card: RAM, 64 MB") && shown("The PC's disks")); // the same page
	CHECK(mounted(0, "DOS"));
	key(TAB);
	CHECK(shown("DOS") && !shown("SD card: RAM"));
	key(ESC);
	key(ESC);
	CHECK_EQ(resets, 0); // only a floppy
	hold_escape();

	// With the hard disk it may be another card's: a reset.
	CHECK_EQ(drives_mount(2, "C"), DRIVES_OK);
	drives_save_config();
	type("dc");
	CHECK(mounted(2, "C"));
	key(ESC);
	CHECK(shown("The machine resets when the menu closes"));
	key(ESC);
	CHECK_EQ(resets, 1);

	// Pulled out, the hard disk with it.
	hold_escape();
	diskio_ram_free();
	card_in = false;
	type("dc");
	CHECK(!drives_name(0) && !drives_name(2));
	key(ESC);
	key(ESC);
	CHECK_EQ(resets, 2);

	// Not a card FatFs can read: said so, and formatted there.
	diskio_ram_init(VOLUME_SECTORS);
	card_in = true;
	hold_escape();
	type("dc");
	CHECK(shown("no FAT file system on it"));
	CHECK(shown("No FAT file system on the card: F formats it"));
	type("fformat");
	key(RETURN);
	CHECK(diskcard_mounted());
}

// U: the machine's disks stay open unless the update is installed.
static void test_machine_update(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	key(RETURN);
	hold_escape();
	type("u");
	CHECK(shown("pc v1"));
	type("n");
	CHECK(diskcard_mounted() && mounted(0, "DOS"));
	uint8_t sector[512];
	CHECK_EQ(drives_read_sector(0, 0, 0, 1, sector, sizeof sector, NULL), DRIVES_ST_OK);
	memset(sector, 0xa5, sizeof sector);
	CHECK_EQ(drives_write_sector(0, 2, 0, 3, sector, NULL), DRIVES_ST_OK); // not flushed yet
	type("uy");
	CHECK_EQ(commits, 1);
	CHECK(!mounted_at_commit);

	// What was written is there after the restart.
	start(&machine);
	key(RETURN);
	memset(sector, 0, sizeof sector);
	CHECK_EQ(drives_read_sector(0, 2, 0, 3, sector, sizeof sector, NULL), DRIVES_ST_OK);
	CHECK_EQ(sector[0], 0xa5);
	CHECK_EQ(sector[511], 0xa5);

	// R likewise.
	hold_escape();
	type("r");
	CHECK_EQ(restarts, 1);
	CHECK(!mounted_at_restart);
}

// From the start screen, before the machine has the card.
static void test_start_update(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	type("u");
	CHECK_EQ(mode, SHELL_UPDATE);
	CHECK(shown("pc v1"));
	type("n");
	CHECK_EQ(mode, SHELL_START);
	CHECK(diskcard_mounted());
	key(RETURN);
	CHECK(strcmp(a_at_start, "DOS") == 0);

	// No card while the machine runs: U says so, and a card put in now is
	// the update's only.
	diskio_ram_free();
	drives_init(&pc);
	card_in = false;
	start(&machine);
	key(RETURN);
	hold_escape();
	type("u");
	CHECK(shown("none found (GP4-7)"));
	key(ESC);
	make_card(true);
	card_in = true;
	type("u");
	CHECK(shown("pc v1"));
	type("n");
	CHECK(!drives_name(0) && !diskcard_mounted());
}

// What was found, on the start screen: a machine's card is looked at once
// that has been seen, and again for the update and the start.
static void test_start_hardware(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	CHECK(shown("8088 at 4 MHz") && shown("SD card") && !shown("DOS") && !diskcard_mounted());
	mode = shell_poll();
	CHECK_EQ(mode, SHELL_START);
	CHECK(diskcard_mounted() && shown("A: DOS"));

	diskio_ram_free();
	drives_init(&pc);
	card_in = false;
	start(&machine);
	shell_poll();
	CHECK(shown("none found (GP4-7)") && shown("none mounted"));
	make_card(true); // put in now
	card_in = true;
	type("u");
	CHECK_EQ(mode, SHELL_UPDATE);
	CHECK(shown("pc v1"));
	type("n");
	CHECK(shown("A: DOS"));
	key(RETURN);
	CHECK(strcmp(a_at_start, "DOS") == 0);
}

// The logo first, over the start screen: its time, or a key; U under it is
// the update. Where it does not fit, the start screen at once.
static void test_logo(void) {
	make_card(true);
	card_in = true;
	with_logo = logo_fits = true;
	logos = 0;
	start(&machine);
	CHECK(logo_on && logos == 1);
	CHECK(shown("U: update the firmware") && shown("It starts in 10 s."));
	clock_ms += SHELL_LOGO_MS - 1;
	mode = shell_poll();
	CHECK(logo_on);
	clock_ms += 1;
	mode = shell_poll();
	CHECK(!logo_on && !shown("U: update the firmware"));
	CHECK_EQ(mode, SHELL_START);
	clock_ms += SHELL_START_MS - SHELL_LOGO_MS;
	mode = shell_poll();
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(logos, 1);

	// A key only takes it off; the countdown goes on.
	start(&machine);
	clock_ms += 1000;
	key(RETURN);
	CHECK(!logo_on);
	CHECK_EQ(mode, SHELL_START);
	CHECK_EQ(starts, 0);
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);

	// U is the update; back from it, the start screen.
	start(&machine);
	type("u");
	CHECK(!logo_on);
	CHECK_EQ(mode, SHELL_UPDATE);
	type("n");
	CHECK_EQ(mode, SHELL_START);
	CHECK(logo_on == false && logos == 1 + 1 + 1);

	logo_fits = false;
	start(&machine);
	CHECK(!logo_on && !shown("U: update the firmware") && shown("It starts in 10 s."));
	with_logo = false;
}

// The program's own panel: from the menu, over the rows it asks for, its
// bytes its own; what it changed is asked about, put back or saved with the
// settings.
static void test_program_panel(void) {
	make_card(true);
	card_in = true;
	options = &program;
	with_panel = true;
	extra = extra_saved = false;
	panel_opens = panel_bytes = put_backs = saves = 0;
	start(&machine);
	key(RETURN);
	hold_escape();
	CHECK(shown(" P  the own panel"));
	type("p");
	CHECK_EQ(mode, SHELL_PANEL);
	CHECK_EQ(panel_opens, 1);
	CHECK_EQ(covered_top, SHELL_STATUS_ROW - 6);
	CHECK_EQ(covered_rows, 6);
	CHECK(shown("The own panel") && !shown("test menu"));
	CHECK(panel_ticks > 0);
	type("x");
	CHECK(shown("The own panel: x"));
	key(RETURN);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("not saved yet") && !shown("The own panel"));
	key(ESC);
	CHECK(shown("Save the changes?"));
	type("n");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(put_backs, 1);
	CHECK(!extra);

	hold_escape();
	type("px");
	key(ESC);
	CHECK_EQ(mode, SHELL_MENU);
	type("s");
	CHECK_EQ(saves, 1);
	CHECK_EQ(mode, SHELL_GUEST);
	with_panel = false;
	options = NULL;
}

// A machine that needs ROMs: it does not start until they are on the card.
static void test_machine_roms(void) {
	make_roms();
	diskio_ram_free();
	drives_init(&pc);
	card_in = false;
	start(&rom_machine);
	key(RETURN);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK_EQ(starts, 0);
	CHECK(shown("The machine cannot start without its ROMs.") && shown("SD card: none found (GP4-7)"));
	CHECK(shown("The BIOS: no SD card") && shown("The video ROM: no SD card"));
	CHECK(shown("BIOS 2 ") && shown("BIOS 1 ") && shown("512 bytes") && shown("keyboards 1"));
	keyboards = 2;
	hold_escape(); // no guest to leave: nothing
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(shown("keyboards 2"));
	CHECK_EQ(guest_keys, 0);

	// A card without them; then one that is not a ROM, and one that is.
	make_card(true);
	card_in = true;
	type("c");
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(shown("SD card: RAM, 64 MB") && shown("The BIOS: /PC/BIOS.ROM is not on the card"));
	diskcard_unmount(); // pulled out
	uint8_t other[1024] = {0};
	put("/PC/OTHER.ROM", other, sizeof other);
	put("/PC/VIDEO.ROM", video_rom, sizeof video_rom);
	key(RETURN);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(shown("The BIOS: /PC/BIOS.ROM is not on the card"));
	CHECK(shown("The video ROM: Video (VIDEO.ROM)") && !shown("512 bytes")); // no longer asked for
	CHECK(shown("An option ROM: none chosen")); // not what keeps it
	CHECK_EQ(starts, 0);

	// The update from here, and back.
	type("u");
	CHECK_EQ(mode, SHELL_UPDATE);
	CHECK(shown("pc v1") && !shown("The BIOS"));
	type("n");
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(shown("The BIOS: /PC/BIOS.ROM"));

	// The card put right.
	diskcard_unmount();
	put("/PC/BIOS.ROM", bios[1], sizeof bios[1]);
	type("c");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(starts, 1);
	CHECK(strcmp(a_at_start, "DOS") == 0);
	CHECK(memcmp(bios_buf, bios[1], 1024) == 0 && memcmp(video_buf, video_rom, sizeof video_rom) == 0);
	CHECK(romslots_state(2)->report.rom == &bios_versions[1]);
	CHECK(!shown("cannot start"));
	hold_escape();
	CHECK_EQ(mode, SHELL_MENU);

	// Running, it needs them no more.
	diskio_ram_free();
	card_in = false;
	type("dc");
	CHECK(!diskcard_mounted());
	key(ESC);
	type("w");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);

	// R on that screen lets the card go first; no file system is said so.
	diskio_ram_init(VOLUME_SECTORS);
	card_in = true;
	start(&rom_machine);
	key(RETURN);
	CHECK(shown("no FAT file system on it"));
	type("r");
	CHECK_EQ(restarts, 1);
	CHECK(!mounted_at_restart);
}

#define UP 0x52
#define SPACE 0x2c
#define BACKSPACE 0x2a

static void type_hex(const char *digits) {
	for (; *digits; ++digits) {
		key((uint8_t)(*digits == '0' ? 0x27 : *digits <= '9' ? *digits - '1' + 0x1e : *digits - 'a' + 4));
	}
}

// Its machine running, with the older BIOS and the video ROM found by
// themselves, and a file that is no ROM known.
static void start_with_roms(void) {
	static uint8_t other[3000];
	make_roms();
	make_card(true);
	card_in = true;
	memset(other, 0x77, sizeof other);
	put("/PC/BIOS.ROM", bios[1], sizeof bios[1]);
	put("/PC/OTHER.ROM", other, sizeof other);
	put("/PC/VIDEO.ROM", video_rom, sizeof video_rom);
	start(&rom_machine);
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);
}

// M in the menu: files, addresses, on and off, the defaults.
static void test_rom_panel(void) {
	start_with_roms();
	hold_escape();
	CHECK_EQ(covered_rows, SHELL_MENU_MACHINE_ROWS - 3); // no V or page
	CHECK(shown(" M  the ROMs"));
	type("m");
	CHECK_EQ(mode, SHELL_ROM_PANEL);
	CHECK(shown("The PC's ROMs") && shown("> VIDEO  on   < VIDEO.ROM    >  C000-C1FF    Video"));
	CHECK(shown("  OPT    on   < none         >  D000-D7FF "));
	CHECK(shown("  BIOS   on   < BIOS.ROM     >  FC00-FFFF    BIOS 1"));
	CHECK(shown("The video ROM: by default VIDEO.ROM, 512 bytes at C000; needed"));
	CHECK(shown("VIDEO.ROM: 512 bytes, CRC-32 "));

	// Escape without Return: nothing.
	key(RIGHT); // round: none, then the files
	CHECK(shown("> VIDEO  on   < none         >"));
	key(RIGHT);
	CHECK(shown("> VIDEO  on   < BIOS.ROM     >"));
	key(ESC);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("The note."));
	type("m");
	CHECK(shown("> VIDEO  on   < VIDEO.ROM    >"));

	// Any file, longer than the slot, at another address.
	key(DOWN);
	key(RIGHT);
	key(RIGHT);
	CHECK(shown("> OPT    on   < OTHER.ROM    >  D000-DBB7    not one known"));
	CHECK(shown("OTHER.ROM: 3000 bytes, longer than the slot"));
	type("a");
	type_hex("bfff");
	key(RETURN);
	CHECK(shown("OPT does not fit there: ROMs can be at C000-FFFF"));
	for (unsigned i = 0; i < 4; ++i) {
		key(BACKSPACE);
	}
	type_hex("c100");
	CHECK(shown("Address of OPT, hex: C100_"));
	key(RETURN);
	CHECK(shown("C100-CCB7*") && shown("OPT overlaps VIDEO: where they meet, OPT is what is there"));
	type("a");
	type_hex("e000");
	key(RETURN);
	key(RETURN);
	CHECK(shown("Saved."));
	CHECK_EQ(cold_boots + resets, 0);
	CHECK_EQ(rom_memory[0x2000], 0xff); // not while the machine may still run
	key(ESC);
	CHECK_EQ(mode, SHELL_MENU);
	CHECK(shown("The machine boots cold when the menu closes: its ROMs changed."));
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(starts, 1);
	CHECK(rom_memory[0x2000] == 0x77 && rom_memory[0x2000 + 2999] == 0x77 && rom_memory[0x2000 + 3000] == 0xff);
	hold_escape();
	CHECK(shown("The note.")); // once

	// Kept on the card.
	start(&rom_machine);
	key(RETURN);
	CHECK_EQ(rom_memory[0x2000], 0x77);

	// Off; a needed one stays on.
	hold_escape();
	type("m");
	key(SPACE);
	CHECK(shown("it stays on") && shown("> VIDEO  on "));
	key(DOWN);
	CHECK(shown("OTHER.ROM    >  E000-EBB7*"));
	key(SPACE);
	CHECK(shown("> OPT    off"));
	key(RETURN);
	key(ESC);
	type("w"); // a reset asked for: the new ROMs all the same
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(rom_memory[0x2000], 0xff);
	CHECK_EQ(cold_boots, 1);

	// R: as the machine comes, saved by Return like the rest.
	hold_escape();
	type("mr");
	CHECK(shown("  OPT    on   < none         >  D000-D7FF "));
	key(RETURN);
	key(ESC);
	key(ESC);
	CHECK_EQ(f_stat("/PC/ROMS.CFG", NULL), FR_NO_FILE);
	CHECK_EQ(cold_boots, 2);
}

// A ROM that is gone stops the machine, whose screen then says so,
// and another is picked there.
static void test_rom_panel_missing(void) {
	start_with_roms();
	hold_escape();
	type("m");
	key(RETURN);
	key(ESC);
	CHECK_EQ(f_unlink("/PC/BIOS.ROM"), FR_OK);
	unsigned before = uncovers;
	key(ESC);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK_EQ(cold_boots, 0);
	CHECK_EQ(covered_top, 0); // the guest's picture all covered
	CHECK_EQ(covered_rows, SHELL_STATUS_ROW);
	CHECK_EQ(uncovers, before);
	CHECK(shown("The BIOS: /PC/BIOS.ROM is not on the card"));
	hold_escape();
	CHECK_EQ(mode, SHELL_ROMS);

	type("m");
	CHECK_EQ(mode, SHELL_ROM_PANEL);
	CHECK(shown("BIOS.ROM     >  FC00-FFFF    missing"));
	key(ESC);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(shown(" M  pick ROM files"));
	type("m");
	key(UP); // round to the BIOS
	CHECK(shown("BIOS.ROM is not in /PC on the card"));
	key(0x50); // Left: none; its default is still offered, as missing
	CHECK(shown("> BIOS   on   < none         >"));
	key(RIGHT);
	CHECK(shown("> BIOS   on   < BIOS.ROM     >  FC00-FFFF    missing"));
	key(RIGHT);
	key(RIGHT);
	CHECK(shown("> BIOS   on   < VIDEO.ROM    >"));
	key(RETURN);
	key(ESC); // and it starts again
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(starts, 1);
	CHECK_EQ(uncovers, before + 1);
	CHECK_EQ(bios_buf[0], 9);

	// One too long for where it is cannot be saved.
	hold_escape();
	type("m");
	key(UP);
	key(0x50); // Left: OTHER.ROM
	CHECK(shown("OTHER.ROM    >  FC00-FFFF    does not fit there"));
	key(DOWN);
	key(RETURN);
	CHECK(shown("BIOS does not fit there") && shown("> BIOS "));
	key(ESC);
	key(ESC);
	CHECK_EQ(cold_boots, 1);
}

// A stick with ROMs: BIOS.ROM at the top and in ROMS/OLD, among others.
static void make_stick(void) {
	static FATFS fs;
	static const char *const extra[] = {"A.TXT", "C.TXT", "D.TXT", "E.TXT", "F.TXT", "G.TXT", "H.TXT", "I.TXT"};
	diskio_ram_init_drive(1, 4096);
	const MKFS_PARM opt = {.fmt = FM_FAT | FM_SFD};
	CHECK_EQ(f_mkfs("1:", &opt, buf, sizeof buf), FR_OK);
	CHECK_EQ(f_mount(&fs, "1:", 1), FR_OK);
	CHECK_EQ(f_mkdir("1:/ROMS"), FR_OK);
	CHECK_EQ(f_mkdir("1:/ROMS/OLD"), FR_OK);
	CHECK_EQ(f_mkdir("1:/EMPTY"), FR_OK);
	static const struct {
		const char *path;
		const uint8_t *data;
		unsigned n;
	} files[] = {{"1:/BIOS.ROM", bios[0], 1024}, {"1:/ROMS/OLD/BIOS.ROM", bios[1], 1024},
		{"1:/ROMS/VIDEO.ROM", video_rom, 512}, {"1:/DISK.IMG", bios[0], 1024}};
	for (unsigned i = 0; i < sizeof files / sizeof files[0] + sizeof extra / sizeof extra[0]; ++i) {
		char path[32];
		bool named = i < sizeof files / sizeof files[0];
		snprintf(path, sizeof path, "1:/ROMS/%s", named ? "" : extra[i - sizeof files / sizeof files[0]]);
		FIL f;
		UINT done;
		CHECK_EQ(f_open(&f, named ? files[i].path : path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
		CHECK_EQ(f_write(&f, named ? files[i].data : bios[0], named ? files[i].n : 10, &done), FR_OK);
		CHECK_EQ(f_close(&f), FR_OK);
	}
	stick_in = true;
}

static void pull_stick(void) {
	f_unmount("1:");
	diskio_ram_free_drive(1);
	stick_in = false;
}

#define LEFT 0x50
#define PAGE_DOWN 0x4e

// A new card and a stick with the ROMs: copied from the screen for a missing
// ROM, the machine starts.
static void test_rom_copy_bootstrap(void) {
	make_roms();
	make_card(false); // without the directory too
	card_in = true;
	start(&rom_machine);
	key(RETURN);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(shown(" M  pick ROM files, or copy them from a USB stick"));
	type("m");
	type("c");
	CHECK(shown("No USB stick: plug one in") && shown("USB stick: /"));
	key(RETURN);
	CHECK(shown("No USB stick: plug one in"));
	make_stick();
	mode = shell_poll(); // seen by itself
	CHECK(!shown("No USB stick"));
	CHECK(shown("keyboards 1  USB stick mounted"));
	CHECK(shown(" > EMPTY             directory") && shown("   ROMS              directory"));
	CHECK(shown("   BIOS.ROM             1024 bytes") && !shown("DISK.IMG"));

	key(RETURN);
	CHECK(shown("USB stick: /EMPTY") && shown("Nothing here that can be a ROM"));
	key(LEFT);
	CHECK(shown("> EMPTY")); // where it came from
	key(DOWN);
	key(RETURN);
	CHECK(shown("USB stick: /ROMS") && shown("> OLD") && !shown("VIDEO.ROM"));
	key(PAGE_DOWN);
	key(PAGE_DOWN);
	CHECK(shown("> VIDEO.ROM") && !shown("OLD "));
	key(RETURN);
	CHECK(shown("Copied VIDEO.ROM to /PC on the card"));
	key(BACKSPACE);
	CHECK(shown("> ROMS") && shown("USB stick: / "));
	key(DOWN);
	key(DOWN); // the last one: stays
	key(RETURN);
	CHECK(shown("Copied BIOS.ROM to /PC on the card"));
	CHECK_EQ(starts, 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_ROM_PANEL);
	CHECK(shown("< VIDEO.ROM    >  C000-C1FF    Video") && shown("< BIOS.ROM     >  FC00-FFFF    BIOS 2"));
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(starts, 1);
	CHECK_EQ(bios_buf[0], 2);
	pull_stick();
}

// A ROM updated while the machine runs.
static void test_rom_copy_update(void) {
	start_with_roms(); // BIOS 1
	make_stick();
	hold_escape();
	type("mc");
	key(DOWN);
	key(DOWN);
	key(RETURN);
	CHECK(shown("Replace BIOS.ROM in /PC on the card? (Y/N)"));
	type("n");
	CHECK(!shown("Replace") && !shown("Copied"));
	key(RETURN);
	key(ESC); // the question only
	CHECK(shown("USB stick: /") && !shown("Replace"));
	key(ESC);
	CHECK(shown("FC00-FFFF    BIOS 1"));
	key(ESC);
	CHECK(shown("The note."));
	type("mc");
	key(DOWN);
	key(DOWN);
	key(RETURN);
	type("y");
	CHECK(shown("Copied BIOS.ROM"));
	key(ESC);
	CHECK(shown("FC00-FFFF    BIOS 2"));
	CHECK_EQ(bios_buf[0], 1);
	key(ESC);
	CHECK(shown("The machine boots cold when the menu closes"));
	key(ESC);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(bios_buf[0], 2);

	// One no slot has is only copied. The stick pulled out while browsing.
	hold_escape();
	type("mc");
	key(DOWN);
	key(RETURN);
	key(DOWN);
	key(RETURN);
	CHECK(shown("Copied A.TXT"));
	pull_stick();
	mode = shell_poll();
	CHECK(shown("USB stick: / ") && shown("No USB stick: plug one in") && !shown("C.TXT"));
	key(ESC);
	key(ESC);
	CHECK(shown("The note."));
	key(ESC);
	CHECK_EQ(cold_boots, 1);
}

// D deletes from the stick, after Y, and never from the card.
static void test_rom_browser_delete(void) {
	start_with_roms();
	make_stick();
	hold_escape();
	type("mcd");
	CHECK(shown("Only files can be deleted") && shown("> EMPTY"));
	key(DOWN);
	key(RETURN);
	key(DOWN); // A.TXT, after OLD
	type("d");
	CHECK(shown("Delete A.TXT from the USB stick? (Y/N)"));
	key(DOWN); // not while it asks
	CHECK(shown("> A.TXT"));
	type("n");
	CHECK(shown("> A.TXT") && !shown("Delete A.TXT"));
	type("d");
	key(ESC);
	CHECK(shown("> A.TXT") && !shown("Delete A.TXT"));
	type("dy");
	CHECK(shown("Deleted A.TXT from the USB stick") && shown("> C.TXT"));
	CHECK_EQ(f_stat("1:/ROMS/A.TXT", NULL), FR_NO_FILE);
	CHECK_EQ(f_stat("1:/ROMS/C.TXT", NULL), FR_OK);
	key(PAGE_DOWN);
	type("dy"); // the last one, of the name of a ROM in use
	CHECK(shown("Deleted VIDEO.ROM") && shown("> I.TXT"));
	CHECK_EQ(f_stat("/PC/VIDEO.ROM", NULL), FR_OK);
	CHECK_EQ(f_unlink("1:/ROMS/I.TXT"), FR_OK); // so that it fails
	type("dy");
	CHECK(shown("Not deleted: I.TXT") && shown("> I.TXT"));

	// The only one in its directory.
	key(LEFT);
	key(RETURN);
	key(RETURN);
	CHECK(shown("USB stick: /ROMS/OLD") && shown("> BIOS.ROM"));
	type("dy");
	CHECK(shown("Deleted BIOS.ROM"));
	type("d"); // nothing left
	CHECK(!shown("Delete "));
	pull_stick();
	mode = shell_poll();
	type("d");
	CHECK(!shown("Delete "));
	key(ESC);
	key(ESC);
	key(ESC);
	CHECK_EQ(cold_boots, 0); // the machine's own ROMs are as they were
}

// No card to copy to.
static void test_rom_copy_no_card(void) {
	make_roms();
	diskio_ram_free();
	drives_init(&pc);
	card_in = false;
	start(&rom_machine);
	key(RETURN);
	type("mc");
	CHECK_EQ(mode, SHELL_ROM_PANEL);
	CHECK(shown("No SD card found") && !shown("USB stick: /"));
}

int main(void) {
	RUN(test_plain_guest);
	RUN(test_hot_keys);
	RUN(test_page);
	RUN(test_options);
	RUN(test_options_asked);
	RUN(test_machine_card);
	RUN(test_machine_disks);
	RUN(test_machine_check_card);
	RUN(test_machine_update);
	RUN(test_start_update);
	RUN(test_start_hardware);
	RUN(test_logo);
	RUN(test_program_panel);
	RUN(test_machine_roms);
	RUN(test_rom_panel);
	RUN(test_rom_panel_missing);
	RUN(test_rom_copy_bootstrap);
	RUN(test_rom_copy_update);
	RUN(test_rom_browser_delete);
	RUN(test_rom_copy_no_card);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
