// keyview (bd c0e.1.6): the platform without the terminal. It starts the
// board and the USB host as the terminal does (system.h), then shows
// every key event (key down/up, its HID usage and name, the modifiers
// after it, the time) as a line on the screen, newest at the bottom; the
// status line has the keys held, the event count and the lock LEDs (Caps,
// Num and Scroll Lock toggle them, so the keyboard's LEDs are checked
// too). F12 is an event like the rest.
//
// The event list is keyview's guest in the platform's shell (shell.h, bd
// c0e.3.4; keyroute.c gives the key events to one or the other, bd
// c0e.6.4): a start screen for SHELL_START_MS whose U installs
// FIRMWARE.UF2 (the way back to the terminal without a PC), and while the event list runs, the
// escape, Ctrl+Alt+Del held for 2 s (KEYROUTE_ESCAPE_DEFAULT; a short
// press is an event like the rest), for set-up: bios-ui's frame (bd
// o62.1, keyview_bios.c), the test bed of the platform's widgets. The
// event list then shows what a guest gets: the escape's keys going down,
// their ups when set-up takes over, and nothing of the keys that close it.
//
// A second program on the platform (bd c0e.1): what dvt_program's cold
// code, SRAM check and build.sh are proven on, and a hardware check for
// the key events (c0e.6).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "diskcard.h"
#include "crash.h"
#include "hidkeys.h"
#include "keyview_bios.h"
#include "keyview_storage.h"
#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "system.h"
#include "usbkbd.h"
#include "usbname.h"
#include "video.h"

#define COLS 80
#define HEAD_ROW 0
#define TITLE_ROW 1
#define HINT_ROW 2                 // under the title: how the menu opens
#define FIRST_ROW 3                // the event lines
#define LAST_ROW (SCREEN_ROWS - 2) // the newest
#define STATUS_ROW SHELL_STATUS_ROW
// The rows set-up covers (all but the status line), kept while it is open.
#define KEPT_TOP 0
#define KEPT_ROWS (LAST_ROW + 1 - KEPT_TOP)

#define USAGE_CAPS_LOCK 0x39
#define USAGE_SCROLL_LOCK 0x47
#define USAGE_NUM_LOCK 0x53

static screen_t screen;
static uint8_t held[256 / 8]; // usages down
static uint32_t events;
static uint8_t leds;
static bool status_changed = true;
static system_start_t start; // its settings: the terminal's, keyview's own over them

// The guest: each event a line.
static void on_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	char mods[48];
	usbname_modifiers(ev->modifiers, mods, sizeof mods);
	char line[96]; // room for all of it; cut to the screen's width
	snprintf(line, sizeof line, "%10lu  %-4s  %02Xh  %-12s  %s", (unsigned long)ev->time_ms,
		ev->down ? "down" : "up", ev->usage, usbname_key(ev->usage), mods);
	line[COLS] = '\0';
	screen_scroll_up(&screen, FIRST_ROW, LAST_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, LAST_ROW, line, ev->down ? PALETTE_BOLD_TEXT : PALETTE_TEXT, PALETTE_BACKGROUND);

	uint8_t bit = (uint8_t)(1u << (ev->usage & 7));
	if (ev->down) {
		held[ev->usage >> 3] |= bit;
		if (ev->usage == USAGE_CAPS_LOCK) {
			leds ^= HIDKEYS_LED_CAPS_LOCK;
		} else if (ev->usage == USAGE_NUM_LOCK) {
			leds ^= HIDKEYS_LED_NUM_LOCK;
		} else if (ev->usage == USAGE_SCROLL_LOCK) {
			leds ^= HIDKEYS_LED_SCROLL_LOCK;
		}
	} else {
		held[ev->usage >> 3] &= (uint8_t)~bit;
	}
	++events;
	status_changed = true;
}

// What the demo machine would have done (keyview_storage.h), as a line.
static void machine_said(const char *what) {
	screen_scroll_up(&screen, FIRST_ROW, LAST_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, LAST_ROW, what, PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
}

// The status line's clock (bios_board.h), as last drawn.
static char clock_text[DATETIME_CLOCK_MAX + 1];

// The status line, reversed: the keys held, then the counts and LEDs, the
// clock at the right; blank where set-up's Status line hides it.
static void draw_status(unsigned keyboards) {
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	if (!start.settings.status_line) {
		screen_clear_line(&screen, STATUS_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
		return;
	}
	const unsigned clock = (unsigned)strlen(clock_text);
	char text[COLS + 1];
	int n = snprintf(text, sizeof text, " keyboards %u  events %lu  LEDs %s%s%s  held:", keyboards,
		(unsigned long)events, leds & HIDKEYS_LED_NUM_LOCK ? "N" : "-", leds & HIDKEYS_LED_CAPS_LOCK ? "C" : "-",
		leds & HIDKEYS_LED_SCROLL_LOCK ? "S" : "-");
	for (unsigned usage = 0; usage < 256 && n > 0 && (size_t)n < sizeof text - 1; ++usage) {
		if (held[usage >> 3] & (1u << (usage & 7))) {
			const char *name = usbname_key((uint8_t)usage);
			char unnamed[4];
			if (!*name) {
				snprintf(unnamed, sizeof unnamed, "%02X", usage);
				name = unnamed;
			}
			n += snprintf(text + n, sizeof text - (size_t)n, " %s", name);
		}
	}
	text[clock ? COLS - clock - 2 : COLS] = '\0'; // the clock's room, a space before and after it
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
	if (clock) {
		screen_puts(&screen, COLS - clock - 1, STATUS_ROW, clock_text, PALETTE_BACKGROUND, PALETTE_TEXT);
	}
}

// Whether the clock's text changed since it was drawn (twice a second: the
// colons blink).
static bool clock_tick(void) {
	char now[DATETIME_CLOCK_MAX + 1];
	system_status_clock(now);
	if (strcmp(now, clock_text) == 0) {
		return false;
	}
	strcpy(clock_text, now);
	return true;
}

// keyview itself: the event lines start empty.
static void keys_start(void) {
	screen_puts(&screen, 0, HEAD_ROW, "keyview: USB key events on " KEYVIEW_BOARD, PALETTE_BOLD_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(&screen, 0, HINT_ROW, "   Hold Ctrl+Alt+Del for 2 s for the menu (a short press is an event).",
		PALETTE_DIM, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, TITLE_ROW, "   time ms  key   usage name          modifiers after", PALETTE_DIM,
		PALETTE_BACKGROUND);
	status_changed = true;
}

// Set-up over the event list: the rows under it kept and put back when it
// closes, so the list goes on where it was.
static uint8_t menu_stash_buf[SCREEN_STASH_BYTES(KEPT_ROWS, COLS)];
static screen_stash_t menu_stash;
#define MENU_TAG 'M'

static void keys_cover(unsigned top, unsigned rows) {
	(void)top; // within KEPT_TOP .. LAST_ROW
	(void)rows;
	if (!screen_stash_holds(&menu_stash, MENU_TAG)) {
		screen_stash_push(&menu_stash, &screen, MENU_TAG, KEPT_TOP, KEPT_ROWS);
	}
}

static void keys_uncover(void) {
	screen_stash_pop(&menu_stash, &screen, MENU_TAG, PALETTE_TEXT, PALETTE_BACKGROUND);
	status_changed = true;
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "keyview: USB key events on " KEYVIEW_BOARD,
	.menu_title = "keyview menu",
	.menu_note = " The key events had the keys; now the menu has them.",
	.starts_now = "Any other key starts keyview now.",
	.countdown = "keyview starts in %u s.",
	.guest_key = on_key,
	.guest_start = keys_start,
	.cover = keys_cover,
	.uncover = keys_uncover,
	.bios = &keyview_bios,
	.machine = &keyview_machine, // its demo drives and ROMs: the card is the shell's
};

// Its status line or colors changed in set-up (bios_board.h).
static void settings_changed(void) {
	status_changed = true;
}

// keyview's settings (bd o62.7.2, o62.7.5): the settings store's record,
// every firmware's, read by system_start (its Display mode the one it starts
// in), all of the platform's sections: so with no record yet, the widgets'
// defaults (800x600), never the terminal's old record (user, 2026-12-16).
static system_bios_t bios_program = {
	.settings = &start.settings,
	.moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE,
	.changed = settings_changed,
	.log_fs = NULL, // set in main: the shell's card
};

// A key while the screen is blanked only wakes it.
static void on_usb_key(void *ctx, const key_event_t *ev) {
	if (!ev->down || !system_wake()) {
		shell_usb_key(ctx, ev);
	}
}

int main(void) {
	// The board up as the terminal brings it up (system.h), with keyview's
	// settings.
	system_start(&(system_config_t){.name = "keyview", .rtc = system_rtc, .sound = system_sound,
		.bios = &keyview_bios, .bios_moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE}, &start);
	const settings_t *settings = &start.settings;
	system_show_palette(settings);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	screen_stash_init(&menu_stash, menu_stash_buf, sizeof menu_stash_buf);
	shell.previous_crash = start.previous_crash;
	shell.bios_unsaved = !start.bios_saved; // nothing saved: set-up first
	shell.box_bg = settings_colors(settings).status_bg;
	shell.box_fg = settings_colors(settings).status_fg;
	// The board's for set-up's widgets too.
	static shell_platform_t board;
	board = shell_board;
	board.bios = &system_bios_board;
	bios_program.log_fs = diskcard_fs(); // mounted by the shell, for its demo drives
	system_bios_init(&bios_program);
	drives_init(&keyview_disks);
	keyview_machine_said = machine_said;
	shell_init(&shell, &board);
	usbkbd_init(on_usb_key, NULL);
	video_start(&screen);

	unsigned keyboards = ~0u;
	for (;;) {
		usbkbd_poll();
		system_poll(); // the hang check, a USB stick coming or going, the LED
		usbkbd_set_leds(leds);
		if (crash_redraw_status() || clock_tick()) { // a hang report was over the status line
			status_changed = true;
		}
		if (shell_poll() == SHELL_GUEST && (status_changed || usbkbd_count() != keyboards)) {
			keyboards = usbkbd_count();
			status_changed = false;
			draw_status(keyboards);
		}
		video_update(&screen);
	}
}
