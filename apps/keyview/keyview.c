// keyview (bd c0e.1.6): the platform without the terminal. It starts the
// board and the USB host as the terminal does (system.h), then shows
// every key event (key down/up, its HID usage and name, the modifiers
// after it, the time) as a line on the screen, newest at the bottom; the
// status line has the keys held, the event count and the lock LEDs (Caps,
// Num and Scroll Lock toggle them, so the keyboard's LEDs are checked
// too). F12 is an event like the rest.
//
// USB mice too (bd c0e.11, usbmouse.h): a line under the hint with the
// mice attached, the buttons held, the pointer's place and the wheel's
// turns added up; a pointer (a cell shown reversed) moving over the event
// lines; and a line among the keys' for each button going down or up and
// each turn of the wheel. Motion alone is no line: a mouse reports up to
// a thousand times a second. The mice are polled only while the event
// list has the keys (usbmouse_enable).
//
// The event list is keyview's guest in the platform's shell (shell.h, bd
// c0e.3.4; keyroute.c gives the key events to one or the other, bd
// c0e.6.4): a start screen for SHELL_START_MS whose B opens
// set-up (its Exit tab installs FIRMWARE.UF2, the way back to the terminal
// without a PC), and while the event list runs, the escape, Ctrl+Alt+Del held for 2 s (KEYROUTE_ESCAPE_DEFAULT; a short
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
#include "usbmouse.h"
#include "usbname.h"
#include "video.h"

#define COLS 80
#define HEAD_ROW 0
#define TITLE_ROW 1
#define HINT_ROW 2                 // under the title: how set-up opens
#define MOUSE_ROW 3                // the mice
#define FIRST_ROW 4                // the event lines
#define LAST_ROW (SCREEN_ROWS - 2) // the newest
#define STATUS_ROW SHELL_STATUS_ROW
// The rows set-up covers (all but the status line), kept while it is open.
#define KEPT_TOP 0
#define KEPT_ROWS (LAST_ROW + 1 - KEPT_TOP)

#define USAGE_CAPS_LOCK 0x39
#define USAGE_SCROLL_LOCK 0x47
#define USAGE_NUM_LOCK 0x53

static screen_t screen = {.lines = SCREEN_LINES};
static uint8_t held[256 / 8]; // usages down
static uint32_t events;
static uint8_t leds;
static bool status_changed = true;
static system_start_t start; // its settings: the terminal's, keyview's own over them

// The mice, added up from their events: the pointer's place in counts
// (POINTER_X/Y_COUNTS a cell), clamped to the event lines.
#define POINTER_X_COUNTS 8
#define POINTER_Y_COUNTS 16
static struct {
	uint8_t buttons;
	int32_t x, y;          // counts
	int32_t wheel, pan;    // turns, added up
	uint32_t reports;      // events
	bool changed;          // the mouse line to draw again
	bool shown;            // the event list is on the screen (not set-up, not the start screen)
	bool drawn;            // the pointer is on the screen, over saved
	uint8_t col, row;      // where it is
	uint8_t glyph, fg, bg, attr; // the cell under it
} mouse = {.changed = true};

// The pointer off the screen, the cell under it as it was: before
// anything scrolls or covers the event lines.
static void pointer_hide(void) {
	if (mouse.drawn) {
		screen_put_attr(&screen, mouse.col, mouse.row, mouse.glyph, mouse.fg, mouse.bg, mouse.attr);
		mouse.drawn = false;
	}
}

// The pointer where the mouse is: its cell shown reversed.
static void pointer_show(void) {
	if (!mouse.shown) {
		return;
	}
	pointer_hide();
	mouse.col = (uint8_t)(mouse.x / POINTER_X_COUNTS);
	mouse.row = (uint8_t)(FIRST_ROW + mouse.y / POINTER_Y_COUNTS);
	const screen_line_t *line = screen_line(&screen, mouse.row);
	mouse.glyph = line->glyph[mouse.col];
	mouse.fg = line->fg[mouse.col];
	mouse.bg = line->bg[mouse.col];
	mouse.attr = line->attr[mouse.col];
	screen_put_attr(&screen, mouse.col, mouse.row, mouse.glyph, mouse.bg, mouse.fg, mouse.attr);
	mouse.drawn = true;
}

// A line at the bottom of the event list, the rest up one.
static void add_line(const char *text, uint8_t fg) {
	pointer_hide();
	screen_scroll_up(&screen, FIRST_ROW, LAST_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, LAST_ROW, text, fg, PALETTE_BACKGROUND);
	pointer_show();
}

// The guest: each event a line.
static void on_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	char mods[48];
	usbname_modifiers(ev->modifiers, mods, sizeof mods);
	char line[96]; // room for all of it; cut to the screen's width
	snprintf(line, sizeof line, "%10lu  %-4s  %02Xh  %-12s  %s", (unsigned long)ev->time_ms,
		ev->down ? "down" : "up", ev->usage, usbname_key(ev->usage), mods);
	line[COLS] = '\0';
	add_line(line, ev->down ? PALETTE_BOLD_TEXT : PALETTE_TEXT);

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
	add_line(what, PALETTE_BOLD_TEXT);
}

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) {
	return v < lo ? lo : v > hi ? hi : v;
}

// The buttons' usual names (hidmouse.h: buttons 1-5), the rest by number.
static const char *const button_names[HIDMOUSE_BUTTONS] = {
	"left", "right", "middle", "back", "forward", "", "", "",
};

// A mouse event (usbmouse.h, from inside the USB stack): added up, the
// pointer moved, a line for each button and each wheel; nothing drawn while
// the event list is not on the screen.
static void on_mouse(void *ctx, const mouse_event_t *ev) {
	(void)ctx;
	mouse.buttons = ev->buttons;
	mouse.x = clamp(mouse.x + ev->dx, 0, COLS * POINTER_X_COUNTS - 1);
	mouse.y = clamp(mouse.y + ev->dy, 0, (LAST_ROW - FIRST_ROW + 1) * POINTER_Y_COUNTS - 1);
	mouse.wheel += ev->wheel;
	mouse.pan += ev->pan;
	++mouse.reports;
	mouse.changed = true;
	if (!mouse.shown) {
		return;
	}
	char line[96];
	for (unsigned b = 0; b < HIDMOUSE_BUTTONS; ++b) {
		if (ev->changed & (1u << b)) {
			const bool down = ev->buttons & (1u << b);
			snprintf(line, sizeof line, "%10lu  %-4s  btn  button %u %s", (unsigned long)ev->time_ms,
				down ? "down" : "up", b + 1, button_names[b]);
			add_line(line, down ? PALETTE_BOLD_TEXT : PALETTE_TEXT);
		}
	}
	if (ev->wheel) {
		snprintf(line, sizeof line, "%10lu  turn  whl  wheel %+d", (unsigned long)ev->time_ms, ev->wheel);
		add_line(line, PALETTE_TEXT);
	}
	if (ev->pan) {
		snprintf(line, sizeof line, "%10lu  turn  pan  wheel left/right %+d", (unsigned long)ev->time_ms, ev->pan);
		add_line(line, PALETTE_TEXT);
	}
	pointer_show();
}

// The mouse line: the mice, the buttons held (their numbers), the pointer's
// cell, the wheels added up and the reports.
static void draw_mouse(void) {
	char held[HIDMOUSE_BUTTONS + 1];
	for (unsigned b = 0; b < HIDMOUSE_BUTTONS; ++b) {
		held[b] = mouse.buttons & (1u << b) ? (char)('1' + b) : '-';
	}
	held[HIDMOUSE_BUTTONS] = '\0';
	char text[COLS + 1];
	snprintf(text, sizeof text, "   mice %u  buttons %s  at %2u,%-2u  wheel %+ld  left/right %+ld  reports %lu",
		usbmouse_count(), held, (unsigned)(mouse.x / POINTER_X_COUNTS), (unsigned)(mouse.y / POINTER_Y_COUNTS),
		(long)mouse.wheel, (long)mouse.pan, (unsigned long)mouse.reports);
	screen_clear_line(&screen, MOUSE_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, MOUSE_ROW, text, PALETTE_TEXT, PALETTE_BACKGROUND);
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
	screen_puts(&screen, 0, HINT_ROW, "   Hold Ctrl+Alt+Del for 2 s for set-up (a short press is an event).",
		PALETTE_DIM, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, TITLE_ROW, "   time ms  key   usage name          modifiers after", PALETTE_DIM,
		PALETTE_BACKGROUND);
	status_changed = true;
	mouse.shown = true;
	mouse.changed = true;
	pointer_show();
}

// Set-up over the event list: the rows under it kept and put back when it
// closes, so the list goes on where it was.
static uint8_t setup_stash_buf[SCREEN_STASH_BYTES(KEPT_ROWS, COLS)];
static screen_stash_t setup_stash;
#define SETUP_TAG 'S'

static void keys_cover(unsigned top, unsigned rows) {
	(void)top; // within KEPT_TOP .. LAST_ROW
	(void)rows;
	mouse.shown = false;
	pointer_hide(); // not kept under set-up: drawn again where the mouse is then
	if (!screen_stash_holds(&setup_stash, SETUP_TAG)) {
		screen_stash_push(&setup_stash, &screen, SETUP_TAG, KEPT_TOP, KEPT_ROWS);
	}
}

static void keys_uncover(void) {
	screen_stash_pop(&setup_stash, &screen, SETUP_TAG, PALETTE_TEXT, PALETTE_BACKGROUND);
	status_changed = true;
	mouse.shown = true;
	mouse.changed = true;
	pointer_show();
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "keyview: USB key events on " KEYVIEW_BOARD,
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
// defaults (800x600).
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
	system_need_psram(&screen);
	screen_stash_init(&setup_stash, setup_stash_buf, sizeof setup_stash_buf);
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
	usbmouse_init(on_mouse, NULL); // before the host starts: the mice already attached too
	usbkbd_init(on_usb_key, NULL);
	video_start(&screen);

	unsigned keyboards = ~0u, mice = ~0u;
	for (;;) {
		usbkbd_poll();
		system_poll(); // the hang check, a USB stick coming or going, the LED
		usbkbd_set_leds(leds);
		if (crash_redraw_status() || clock_tick()) { // a hang report was over the status line
			status_changed = true;
		}
		const bool guest = shell_poll() == SHELL_GUEST;
		usbmouse_enable(guest); // the mice polled only while the event list has the keys
		if (guest && (status_changed || usbkbd_count() != keyboards)) {
			keyboards = usbkbd_count();
			status_changed = false;
			draw_status(keyboards);
		}
		if (guest && mouse.shown && (mouse.changed || usbmouse_count() != mice)) {
			mice = usbmouse_count();
			mouse.changed = false;
			draw_mouse();
		}
		video_update(&screen);
	}
}
