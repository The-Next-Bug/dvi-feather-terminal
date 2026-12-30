// The shell around a guest program (src/ui/shell.h, bd c0e.10.2): a guest
// without disks, as keyview and gfxtest have it, and a PC-like machine
// whose card the shell keeps: mounted with its drives while the guest runs,
// on the Storage tab of set-up (not tested here), let go before an update or
// a restart.

#include <stdio.h>
#include <string.h>

#include "bios_widgets.h"
#include "crc32.h"
#include "diskcard.h"
#include "diskio_ram.h"
#include "dvt_macros.h"
#include "ff.h"
#include "fwflow.h"
#include "scratch.h"
#include "shell.h"
#include "test.h"
#include "test_helpers.h"
#include "w_storage.h"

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
	CHECK_EQ(f_open(&f, FWFLOW_FILE, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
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
static void (*in_busy)(void); // what the keyboards do meanwhile
static void busy(void) {
	++busy_calls;
	if (in_busy) {
		in_busy();
	}
}
static bool anything_open(void) {
	return drives_name(0) || drives_name(1) || drives_name(2) || diskcard_mounted() || diskcard_fs()->fs_type;
}
static void restart(void) {
	++restarts;
	mounted_at_restart = anything_open();
}
static const firmware_id_t running = {.name = "pc", .version = "v1", .board = "host"};
static uint32_t check_ms; // how long reading the file takes
static bool check(const char *path, firmware_id_t *id, char *info, size_t n) {
	clock_ms += check_ms;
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
// The output, and the guest's picture on it.
static unsigned out_w, out_h;
static bool picture_shown, covered_with_picture;
static unsigned pictures, picture_w, picture_h;
static void output(unsigned *w, unsigned *h) {
	*w = out_w;
	*h = out_h;
}
static void picture_off(void) {
	picture_shown = false;
}
static uint32_t lit_ms; // when the shell last kept the screen from blanking
static void keep_lit(void) {
	lit_ms = clock_ms;
}
static const shell_platform_t host = {
	.now = now, .keyboards = count_keyboards, .stick = stick, .card_info = card_info, .card_pins = "GP4-7",
	.hardware = hardware, .show = show, .output = output, .picture_off = picture_off, .busy = busy, .keep_lit = keep_lit, .restart = restart, .firmware = &running, .check = check, .stage = stage,
	.commit = commit,
};

// ---- the guest ----

static screen_t screen = {.lines = SCREEN_LINES};
static unsigned starts, guest_keys, covers, covered_top, covered_rows, uncovers, resets, cold_boots, closings;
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
	++covers;
	covered_with_picture |= picture_shown;
}
static void guest_picture(unsigned w, unsigned h) {
	CHECK(starts && !picture_shown); // nothing drawn from what it changes
	picture_shown = true;
	picture_w = w;
	picture_h = h;
	++pictures;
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
	.reset = reset, .cold_boot = cold_boot, .closing = closing,
};
static const shell_machine_t plain_machine = {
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
	.slots = rom_slots, .n = 3, .memory = rom_memory, .base = 0xc000,
	.size = sizeof rom_memory,
};
static const shell_machine_t rom_machine = {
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

// Its set-up: a row to change, the page, the machine's reset and cold boot;
// and the platform's firmware update on the Exit tab.
typedef struct {
	uint8_t speed;
} settings_test_t;
static settings_test_t values, values_opened;
static unsigned applies, bios_closes;
enum { ACTION_PAGE, ACTION_RESET, ACTION_COLD_BOOT };
static const bios_choice_t speeds = {3, {0, 1, 2}, {"4 MHz", "8 MHz", "12 MHz"}};
static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Speed", .offset = BIOS_AT(settings_test_t, speed), .choice = &speeds},
	{.kind = BIOS_FIELD_ACTION, .name = "The page", .id = ACTION_PAGE},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset", .id = ACTION_RESET},
	{.kind = BIOS_FIELD_ACTION, .name = "Cold boot", .id = ACTION_COLD_BOOT},
};
static void setup_apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	++applies;
}
static void setup_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == ACTION_PAGE) {
		bios_page(b);
	} else {
		bios_after(b, id == ACTION_RESET ? BIOS_AFTER_RESET : BIOS_AFTER_COLD_BOOT);
	}
}
static const bios_widget_t the_widget = {
	.title = "The PC", .tab = BIOS_TAB_MACHINE, .pane = {.fields = fields, .n = COUNT(fields)},
	.work = &values, .opened = &values_opened, .size = sizeof values, .apply = setup_apply, .action = setup_action,
};
static const bios_widget_t *const widgets[] = {&the_widget, &bios_firmware_widget};
static const bios_config_t setup = {.title = "the set-up", .widgets = widgets, .n = COUNT(widgets)};
static const bios_config_t *current_setup = &setup; // start's
static void bios_closed(void) {
	++bios_closes;
}

static const shell_page_t *page; // start's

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
static bool with_picture; // start's

static void start(const shell_machine_t *m) {
	static shell_config_t config;
	config = (shell_config_t){
		.screen = &screen, .title = "the test",
		.starts_now = "Any other key starts it now.", .countdown = "It starts in %u s.", .box_bg = 4,
		.guest_key = guest_key, .guest_start = guest_start, .cover = guest_cover, .uncover = guest_uncover,
		.machine = m, .page = page, .bios = current_setup, .bios_closed = bios_closed,
		.picture = with_picture ? guest_picture : NULL,
		.logo = with_logo ? logo_show : NULL, .logo_end = with_logo ? logo_end : NULL,
	};
	clock_ms = 1000;
	keyboards = 1;
	shows = busy_calls = restarts = commits = 0;
	values = (settings_test_t){0};
	applies = bios_closes = 0;
	out_w = 800;
	out_h = 600;
	picture_shown = covered_with_picture = false;
	pictures = covers = 0;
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
#define UP 0x52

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
	clock_ms += BIOS_ESC_TIMEOUT_MS;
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

static void screen_copy(char *out) {
	for (unsigned i = 0; i < SCREEN_ROWS * 80; ++i) {
		out[i] = (char)screen_glyph(&screen, i % 80, i / 80);
	}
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

// In set-up, on its first tab: to the Exit tab's update, the search done.
static void update_pane(void) {
	key(TAB);
	key(UP);
	key(RETURN);
	mode = shell_poll();
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(shown("Firmware update"));
}

// On its first tab: row n's action, then set-up left.
static void setup_row(unsigned n) {
	while (n--) {
		key(DOWN);
	}
	key(RETURN);
	key(ESC);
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
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(shown("the set-up") && shown("The PC"));
	CHECK_EQ(covered_top, 0);
	CHECK_EQ(covered_rows, BIOS_ROWS);
	unsigned before = guest_keys;
	CHECK(!diskcard_mounted());

	update_pane();
	CHECK(shown("pc v1"));
	CHECK(diskcard_fs()->fs_type != 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK_EQ(diskcard_fs()->fs_type, 0); // let go again
	CHECK_EQ(bios_closes, 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(uncovers, 1);
	CHECK_EQ(bios_closes, 1);
	CHECK_EQ(guest_keys, before);
	CHECK(!shown("the set-up"));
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
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(shown("the set-up"));
	key(KEYROUTE_USAGE_F11); // not over set-up
	CHECK_EQ(resets, 1);
	key(KEYROUTE_USAGE_F12); // its Esc
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(!shown("the set-up"));
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_BIOS);
	update_pane();
	key(KEYROUTE_USAGE_F12); // out of the sub-pane
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(!shown("Firmware update"));
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	CHECK_EQ(guest_keys, 0);
	// Both within a pass: the reset, then set-up, which has the next key.
	event(KEYROUTE_USAGE_F11, true);
	event(KEYROUTE_USAGE_F12, true);
	event(RIGHT, true);
	mode = shell_poll();
	CHECK_EQ(resets, 2);
	CHECK_EQ(guest_keys, 0);
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(shown("[8 MHz]"));
	event(KEYROUTE_USAGE_F11, false);
	event(KEYROUTE_USAGE_F12, false);
	event(RIGHT, false);
	key(ESC);
	type("n");
	CHECK_EQ(mode, SHELL_GUEST);
	hold_escape();
	CHECK_EQ(mode, SHELL_BIOS);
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

static const shell_page_t a_page = {.open = page_open,
	.key = page_key, .draw = page_draw, .close = page_close};

// A row of set-up's opens it over set-up; Esc is the page's, F12 goes back to
// set-up as it was: its tab, its row and what was edited, nothing applied,
// kept or reset by it, no key held or left over there.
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
	guest_keys = 0; // the escape's chord was the guest's
	key(RIGHT);
	CHECK(shown("[8 MHz]"));
	key(DOWN);
	const unsigned applied = applies;
	key(RETURN);
	CHECK_EQ(mode, SHELL_PAGE);
	CHECK_EQ(page_opens, 1);
	CHECK_EQ(covered_top, 0);
	CHECK_EQ(covered_rows, SHELL_STATUS_ROW);
	CHECK(shown("The page.") && !shown("the set-up"));
	CHECK(page_draws > 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_PAGE);
	type("aw");
	CHECK_EQ(mode, SHELL_PAGE);
	CHECK_EQ(page_downs, 3);
	CHECK_EQ(page_last, 0x1a);
	CHECK_EQ(resets, 0);
	CHECK_EQ(guest_keys, 0);
	key(KEYROUTE_USAGE_F12);
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK_EQ(page_closes, 1);
	CHECK_EQ(page_downs, 3);
	CHECK(shown("the set-up") && shown("[8 MHz]") && !shown("The page."));
	CHECK_EQ(applies, applied);
	CHECK_EQ(bios_closes + uncovers, 0);
	key(RETURN); // again, its row still selected, and Pause leaves it too
	CHECK_EQ(page_opens, 2);
	key(KEYROUTE_USAGE_PAUSE);
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK_EQ(page_closes, 2);
	key(ESC); // changed still: it asks
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(shown("Save the changes?"));
	type("n");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(values.speed, 0);
	CHECK_EQ(guest_keys, 0);

	// What a row asked for before the page is done as set-up closes.
	key(KEYROUTE_USAGE_F12);
	key(DOWN);
	key(DOWN);
	key(RETURN);
	key(UP);
	key(RETURN);
	CHECK_EQ(mode, SHELL_PAGE);
	key(KEYROUTE_USAGE_F12);
	CHECK_EQ(resets, 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	page = NULL;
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

	// Set-up's reset and cold boot, done as it closes.
	hold_escape();
	CHECK(mounted(0, "DOS")); // under set-up too
	setup_row(2);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	hold_escape();
	setup_row(3);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(resets, 1);
	CHECK_EQ(uncovers, 2);

	// A machine without a cold boot of its own.
	start(&plain_machine);
	key(RETURN);
	hold_escape();
	setup_row(3);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 0);
	CHECK_EQ(resets, 1);
}

// Keys during the Storage tab's long work (bd fna): taken from the
// keyboards, but dropped, and none repeats afterwards.
static void keys_meanwhile(void) {
	event(UP, true); // held on
}

static drives_installed_t slow_install(uint8_t *scratch, drives_step_t step, void *ctx) {
	(void)scratch;
	for (uint32_t i = 1; i <= 4; ++i) {
		clock_ms += 1000;
		step(ctx, "DOS", i, 4);
	}
	return (drives_installed_t){.written = 1};
}

static void test_keys_during_work(void) {
	static const shell_machine_t slow = {.reset = reset, .disks = {.install = slow_install}};
	static const bios_widget_t *const storage[] = {&bios_storage_widget};
	static const bios_config_t with_storage = {.title = "the set-up", .widgets = storage, .n = 1};
	make_card(true);
	card_in = true;
	current_setup = &with_storage;
	start(&slow);
	key(RETURN);
	hold_escape();
	key(0x4d); // End: The card
	key(RETURN);
	CHECK(shown("Install the built-in disks"));
	key(DOWN);
	key(UP);
	if (!shown("SD card")) {
		CHECK(!"the card's pane");
	}
	in_busy = keys_meanwhile;
	event(RETURN, true); // Install, its key let go only after
	mode = shell_poll();
	in_busy = NULL;
	CHECK(busy_calls >= 4);
	CHECK(shown("Installed"));
	char before[SCREEN_ROWS * 80], after[SCREEN_ROWS * 80];
	screen_copy(before);
	for (unsigned i = 0; i < 50; ++i) {
		clock_ms += 100;
		mode = shell_poll();
	}
	screen_copy(after);
	CHECK(memcmp(before, after, sizeof before) == 0);
	event(UP, false);
	event(RETURN, false);
	current_setup = &setup;
}

// Set-up's update: the machine's disks stay open unless it is installed.
static void test_machine_update(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	key(RETURN);
	hold_escape();
	update_pane();
	CHECK(shown("pc v1"));
	key(ESC);
	CHECK(diskcard_mounted() && mounted(0, "DOS"));
	uint8_t sector[512];
	CHECK_EQ(drives_read_sector(0, 0, 0, 1, sector, sizeof sector, NULL), DRIVES_ST_OK);
	memset(sector, 0xa5, sizeof sector);
	CHECK_EQ(drives_write_sector(0, 2, 0, 3, sector, NULL), DRIVES_ST_OK); // not flushed yet
	key(RETURN);
	mode = shell_poll();
	CHECK(shown("Install it and restart"));
	key(RETURN);
	type("y");
	mode = shell_poll();
	CHECK_EQ(commits, 1);
	CHECK(!mounted_at_commit);

	// What was written is there after the restart.
	start(&machine);
	key(RETURN);
	memset(sector, 0, sizeof sector);
	CHECK_EQ(drives_read_sector(0, 2, 0, 3, sector, sizeof sector, NULL), DRIVES_ST_OK);
	CHECK_EQ(sector[0], 0xa5);
	CHECK_EQ(sector[511], 0xa5);

	// The Exit tab's restart likewise.
	hold_escape();
	key(TAB);
	for (unsigned i = 0; i < 3; ++i) {
		key(DOWN);
	}
	key(RETURN);
	CHECK_EQ(restarts, 1);
	CHECK(!mounted_at_restart);
}

// The screen does not blank under set-up, nor for the time an update's file
// took to read; with the keys the guest's, only they keep it lit.
static void test_keeps_lit(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	CHECK_EQ(lit_ms, clock_ms); // the start screen
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);
	const uint32_t guest_since = clock_ms;
	clock_ms += 60000;
	mode = shell_poll();
	CHECK(lit_ms <= guest_since);
	hold_escape();
	CHECK_EQ(lit_ms, clock_ms);
	clock_ms += 60000; // set-up left alone
	mode = shell_poll();
	CHECK_EQ(lit_ms, clock_ms);

	check_ms = 90000;
	const uint32_t before = clock_ms;
	update_pane();
	check_ms = 0;
	CHECK(clock_ms - before >= 90000);
	CHECK(shown("Install it and restart"));
	CHECK_EQ(lit_ms, clock_ms); // at the question
	key(ESC);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
}

// From the start screen, before the machine has the card.
static void test_start_update(void) {
	make_card(true);
	card_in = true;
	start(&machine);
	type("b");
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK_EQ(covered_rows, 0); // no guest to cover
	CHECK(diskcard_mounted() && shown("keyboards 1") && !shown("It starts in"));
	clock_ms += 2 * SHELL_START_MS; // no countdown under it
	keyboards = 2;
	mode = shell_poll();
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(shown("keyboards 2"));
	update_pane();
	CHECK(shown("pc v1"));
	key(ESC);
	CHECK_EQ(starts, 0);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST); // left: the guest starts
	CHECK_EQ(starts, 1);
	CHECK(strcmp(a_at_start, "DOS") == 0);

	// No card while the machine runs: the update says so, and a card put in
	// now is the update's only.
	diskio_ram_free();
	drives_init(&pc);
	card_in = false;
	start(&machine);
	key(RETURN);
	hold_escape();
	update_pane();
	CHECK(shown("none found (GP4-7)"));
	key(ESC);
	make_card(true);
	card_in = true;
	key(RETURN);
	mode = shell_poll();
	CHECK(shown("pc v1"));
	key(ESC);
	CHECK(!drives_name(0) && !diskcard_mounted());
}

// What was found, on the start screen: a machine's card is looked at once
// that has been seen, and again for set-up and the start.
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
	type("b");
	CHECK_EQ(mode, SHELL_BIOS);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(strcmp(a_at_start, "DOS") == 0);
}

// The logo first, over the start screen: its time, or a key; B under it is
// set-up. Where it does not fit, the start screen at once.
static void test_logo(void) {
	make_card(true);
	card_in = true;
	with_logo = logo_fits = true;
	logos = 0;
	start(&machine);
	CHECK(logo_on && logos == 1);
	CHECK(shown("B: set-up") && shown("It starts in 10 s."));
	clock_ms += SHELL_LOGO_MS - 1;
	mode = shell_poll();
	CHECK(logo_on);
	clock_ms += 1;
	mode = shell_poll();
	CHECK(!logo_on && !shown("B: set-up"));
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

	// B is set-up; back from it, the guest.
	start(&machine);
	type("b");
	CHECK(!logo_on);
	CHECK_EQ(mode, SHELL_BIOS);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(logo_on == false && logos == 1 + 1 + 1);

	logo_fits = false;
	start(&machine);
	CHECK(!logo_on && !shown("B: set-up") && shown("It starts in 10 s."));
	with_logo = false;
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
	type("b");
	update_pane();
	CHECK(shown("pc v1") && !shown("The BIOS"));
	key(ESC);
	CHECK_EQ(mode, SHELL_BIOS);
	key(ESC);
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
	CHECK_EQ(mode, SHELL_BIOS);

	// Cold booted with one gone, it stands still until that is there again,
	// set-up from there or not.
	CHECK_EQ(f_unlink("/PC/BIOS.ROM"), FR_OK);
	setup_row(3);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK_EQ(cold_boots, 0);
	type("b");
	CHECK_EQ(mode, SHELL_BIOS);
	key(ESC);
	CHECK_EQ(mode, SHELL_ROMS);
	diskcard_unmount();
	put("/PC/BIOS.ROM", bios[1], sizeof bios[1]);
	type("c");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(cold_boots, 1);
	CHECK_EQ(starts, 1);
	hold_escape();

	// Running, it needs them no more.
	diskio_ram_free();
	card_in = false;
	setup_row(2);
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

// The guest's picture (bd wxr): made when it starts, off under set-up, and
// made again for the output there is when set-up closes.
static void test_picture(void) {
	make_card(true);
	card_in = true;
	with_picture = true;
	start(&machine);
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(pictures, 1);
	CHECK(picture_shown && picture_w == 800 && picture_h == 600);

	hold_escape();
	CHECK_EQ(mode, SHELL_BIOS);
	CHECK(!picture_shown && covers == 1);
	out_w = 640; // the Display tab's doing
	out_h = 480;
	mode = shell_poll();
	CHECK(!picture_shown);
	key(ESC);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(pictures, 2);
	CHECK(picture_shown && picture_w == 640 && picture_h == 480);

	// Closed with nothing changed, and by the machine's reset.
	hold_escape();
	key(ESC);
	CHECK(picture_shown && pictures == 3);
	hold_escape();
	setup_row(2);
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK_EQ(resets, 1);
	CHECK(picture_shown && pictures == 4 && covers == 3 && uncovers == 3);

	// A ROM gone at a cold boot: its screen, and set-up from there, are one
	// cover.
	make_roms();
	put("/PC/BIOS.ROM", bios[0], sizeof bios[0]);
	put("/PC/VIDEO.ROM", video_rom, sizeof video_rom);
	start(&rom_machine);
	key(RETURN);
	CHECK_EQ(mode, SHELL_GUEST);
	hold_escape();
	CHECK_EQ(f_unlink("/PC/BIOS.ROM"), FR_OK);
	setup_row(3);
	CHECK_EQ(mode, SHELL_ROMS);
	type("b");
	CHECK_EQ(mode, SHELL_BIOS);
	key(ESC);
	CHECK_EQ(mode, SHELL_ROMS);
	CHECK(!picture_shown && pictures == 1 && covers == 1 && uncovers == 0);
	diskcard_unmount();
	put("/PC/BIOS.ROM", bios[0], sizeof bios[0]);
	type("c");
	CHECK_EQ(mode, SHELL_GUEST);
	CHECK(picture_shown && pictures == 2 && uncovers == 1 && cold_boots == 1);
	CHECK(!covered_with_picture);
	with_picture = false;
}

int main(void) {
	RUN(test_plain_guest);
	RUN(test_picture);
	RUN(test_hot_keys);
	RUN(test_page);
	RUN(test_machine_card);
	RUN(test_keys_during_work);
	RUN(test_machine_update);
	RUN(test_keeps_lit);
	RUN(test_start_update);
	RUN(test_start_hardware);
	RUN(test_logo);
	RUN(test_machine_roms);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
