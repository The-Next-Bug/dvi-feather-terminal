// keyview (bd c0e.1.6): the platform without the terminal. It starts the
// video and the USB host as the terminal does, then shows every key event
// (key down/up, its HID usage and name, the modifiers after it, the time)
// as a line on the screen, newest at the bottom; the status line has the
// keys held, the event count and the lock LEDs (Caps, Num and Scroll Lock
// toggle them, so the keyboard's LEDs are checked too). F12 is an event
// like the rest.
//
// The event list is keyview's guest, and keyview has a menu over it (bd
// c0e.6.4): keyroute.c gives the key events to one or the other. The
// menu's keys go through the VT100 encoder (vtkeys.c, ANSI) and the
// panels' decoder (panel.c), as SET-UP's do. How the menu is reached is
// keyview's own choice, as it is each program's:
//   - at start, a screen for START_MS (bd c0e.1.8), the boot window: U
//     there installs FIRMWARE.UF2 from the SD card or a USB stick (the
//     terminal's firmware panel, fwpanel.c), the way back to the terminal
//     on boards without a BOOTSEL button (the Frankless units); any other
//     key starts the event list;
//   - while the event list runs, the escape: Ctrl+Alt+Del held for 2 s
//     (KEYROUTE_ESCAPE_DEFAULT; a short press is an event like the rest).
//     The menu offers the update, a restart, and the way back.
// The event list then shows what a guest gets: the escape's keys going
// down, their ups when the menu takes over, and nothing of the keys that
// close it.
//
// A second program on the platform (bd c0e.1): what dvt_program's cold
// code, SRAM check and build.sh are proven on, a hardware check for the key
// events (c0e.6), and the start of the platform's start-up library (c0e.3).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/watchdog.h"

#include "board.h"
#include "ff.h"
#include "fwpanel.h"
#include "fwupdate.h"
#include "hidkeys.h"
#include "keyroute.h"
#include "nvflash.h"
#include "palette.h"
#include "panel.h"
#include "screen.h"
#include "sdcard.h"
#include "settings.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "usbname.h"
#include "video.h"
#include "vtkeys.h"

#define COLS 80
#define HEAD_ROW 0
#define TITLE_ROW 1
#define FIRST_ROW 3                // the event lines
#define LAST_ROW (SCREEN_ROWS - 2) // the newest
#define STATUS_ROW (SCREEN_ROWS - 1)

#define START_MS 10000 // as the terminal's logo: monitors take seconds to show a new signal
#define START_HINT_ROW 2
#define START_COUNT_ROW 6
#define FW_TOP 9 // the firmware panel's box

#define MENU_TOP 12 // the menu's box
#define MENU_ROWS 8
#define HINT_ROW 2 // under the title: how the menu opens
// The rows the menu and the firmware panel opened from it cover, kept
// while they are open.
#define KEPT_TOP FW_TOP
#define KEPT_ROWS (LAST_ROW + 1 - FW_TOP)

#define USAGE_CAPS_LOCK 0x39
#define USAGE_SCROLL_LOCK 0x47
#define USAGE_NUM_LOCK 0x53

static screen_t screen;
static uint16_t palette_table[PALETTE_SIZE];
static uint8_t held[256 / 8]; // usages down
static uint32_t events;
static uint8_t leds;
static bool status_changed = true;
static settings_t settings;

typedef enum {
	MODE_START,  // the start screen: U or the countdown
	MODE_UPDATE, // the firmware panel
	MODE_MENU,   // the menu over the event list
	MODE_KEYS,   // keyview itself: the guest has the keys
} keyview_mode_t;

static keyview_mode_t mode = MODE_START;

// The keys: the event list (the guest) or the menu side (the start screen,
// the menu, the firmware panel), whose keys the VT100 encoder makes bytes
// of for the main loop (events come from inside usbkbd_poll).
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

static void on_usb_key(void *ctx, const key_event_t *ev) {
	keyroute_event(ctx, ev);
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

// The status line, reversed: the keys held, then the counts and LEDs.
static void draw_status(unsigned keyboards) {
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
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// The firmware panel's platform: the card mounted only while the panel is
// open (keyview's own FATFS), the stick usbmsc.c's (volume 1).
static FATFS card_fs;
static fwpanel_t fw;
static bool fw_work;
static bool fw_from_menu; // leaving it goes back to the menu, not the start screen

static bool fw_stick(void) {
	return usbmsc_status().mounted;
}

static bool fw_mount(char *info, size_t n) {
	FRESULT r = f_mount(&card_fs, "", 1);
	if (r == FR_OK) {
		return true;
	}
	if (sdcard_type() == SDCARD_NONE) {
		snprintf(info, n, "none found (" BOARD_SD_PINS_TEXT ")");
	} else {
		snprintf(info, n, "no FAT file system on it (error %d)", (int)r);
	}
	return false;
}

static void fw_unmount(bool commit) {
	(void)commit; // nothing else is open; the stick's rename left it in sync
	f_unmount("");
}

static void fw_draw(void) {
	fwpanel_draw(&fw, &screen, FW_TOP, PALETTE_TEXT, PALETTE_BACKGROUND, settings_colors(&settings).status_bg);
}

// Show the panel now: the long steps hold up the main loop. The commit
// leaves the screen as it was last drawn: core 1 keeps showing it from RAM
// while the flash is rewritten.
static void fw_show(const fwpanel_t *p) {
	(void)p;
	fw_draw();
	video_update(&screen);
}

static const fwpanel_platform_t fw_platform = {
	.mount = fw_mount,
	.stick = fw_stick,
	.check = fwupdate_check,
	.stage = fwupdate_stage,
	.unmount = fw_unmount,
	.commit = fwupdate_commit,
	.show = fw_show,
};

static uint32_t start_deadline;
static unsigned start_shown; // seconds left, as drawn
static unsigned start_keyboards;
static bool start_stick;

static void clear_rows(unsigned from, unsigned to) {
	for (unsigned r = from; r <= to; ++r) {
		screen_clear_line(&screen, r, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void start_draw_status(void) {
	char text[COLS + 1];
	snprintf(text, sizeof text, " keyboards %u  USB stick %s", start_keyboards,
		start_stick ? "mounted" : "none");
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// The start screen, its countdown from the top. Its keys are the menu
// side's: the event list has not started.
static void start_open(void) {
	mode = MODE_START;
	keyroute_menu(&route, true, to_ms_since_boot(get_absolute_time()));
	clear_rows(0, STATUS_ROW);
	screen_puts(&screen, 0, HEAD_ROW, "keyview: USB key events on " KEYVIEW_BOARD, PALETTE_BOLD_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(&screen, 0, START_HINT_ROW, "U  updates the firmware from FIRMWARE.UF2 on the SD card or a USB stick",
		PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, START_HINT_ROW + 1, "   (back to the terminal: its dvi_terminal.uf2 named FIRMWARE.UF2).",
		PALETTE_DIM, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, START_HINT_ROW + 3, "Any other key starts keyview now.", PALETTE_TEXT,
		PALETTE_BACKGROUND);
	start_deadline = to_ms_since_boot(get_absolute_time()) + START_MS;
	start_shown = ~0u;
	start_keyboards = usbkbd_count();
	start_stick = fw_stick();
	start_draw_status();
}

// keyview itself: the event lines start empty, the keys the guest's, the
// escape set.
static void keys_open(void) {
	mode = MODE_KEYS;
	keyroute_menu(&route, false, to_ms_since_boot(get_absolute_time()));
	keyroute_escape_t escape = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&route, &escape, on_escape, NULL);
	clear_rows(0, STATUS_ROW);
	screen_puts(&screen, 0, HEAD_ROW, "keyview: USB key events on " KEYVIEW_BOARD, PALETTE_BOLD_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(&screen, 0, HINT_ROW, "   Hold Ctrl+Alt+Del for 2 s for the menu (a short press is an event).",
		PALETTE_DIM, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, TITLE_ROW, "   time ms  key   usage name          modifiers after", PALETTE_DIM,
		PALETTE_BACKGROUND);
	status_changed = true;
}

// The menu over the event list: the rows under it (and under the firmware
// panel opened from it) kept and put back when it closes, so the list goes
// on where it was.
static uint8_t menu_stash_buf[SCREEN_STASH_BYTES(KEPT_ROWS, COLS)];
static screen_stash_t menu_stash;
#define MENU_TAG 'M'

static void menu_draw(void) {
	screen_frame(&screen, MENU_TOP, MENU_ROWS, "keyview menu", PALETTE_TEXT, PALETTE_BACKGROUND,
		settings_colors(&settings).status_bg);
	static const char *const rows[] = {
		" U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)",
		" R  restart the board",
		" Esc or Return  back to the key events",
		"",
		" The key events had the keys; now the menu has them.",
	};
	for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
		screen_puts(&screen, PANEL_LEFT, MENU_TOP + 1 + i, rows[i], PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void menu_open(void) {
	if (mode != MODE_MENU && !screen_stash_holds(&menu_stash, MENU_TAG)) {
		screen_stash_push(&menu_stash, &screen, MENU_TAG, KEPT_TOP, KEPT_ROWS);
	}
	mode = MODE_MENU;
	keyroute_menu(&route, true, to_ms_since_boot(get_absolute_time())); // the escape did already
	menu_draw();
}

static void menu_close(void) {
	screen_stash_pop(&menu_stash, &screen, MENU_TAG, PALETTE_TEXT, PALETTE_BACKGROUND);
	mode = MODE_KEYS;
	keyroute_menu(&route, false, to_ms_since_boot(get_absolute_time()));
	status_changed = true;
}

static void fw_open(bool from_menu) {
	mode = MODE_UPDATE;
	fw_from_menu = from_menu;
	if (!from_menu) {
		clear_rows(START_COUNT_ROW, STATUS_ROW - 1);
	}
	fwpanel_open(&fw);
	fw_work = true; // the search
	fw_draw();
}

// A key from the menu side, decoded: PANEL_KEY_BYTE with its byte, or
// another key; for the start screen any key counts.
static void start_service(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_BYTE && (c == 'u' || c == 'U')) {
		fw_open(false);
		return;
	}
	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (key != PANEL_KEY_NONE || (int32_t)(now - start_deadline) >= 0) {
		keys_open();
		return;
	}
	unsigned left = (start_deadline - now + 999) / 1000;
	if (left != start_shown) {
		start_shown = left;
		char text[COLS + 1];
		snprintf(text, sizeof text, "keyview starts in %u s.", left);
		screen_clear_line(&screen, START_COUNT_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
		screen_puts(&screen, 0, START_COUNT_ROW, text, PALETTE_DIM, PALETTE_BACKGROUND);
	}
	if (usbkbd_count() != start_keyboards || fw_stick() != start_stick) {
		start_keyboards = usbkbd_count();
		start_stick = fw_stick();
		start_draw_status();
	}
}

static void menu_service(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_ESCAPE || (key == PANEL_KEY_BYTE && panel_is_enter(c))) {
		menu_close();
	} else if (key == PANEL_KEY_BYTE && (c == 'u' || c == 'U')) {
		fw_open(true);
	} else if (key == PANEL_KEY_BYTE && (c == 'r' || c == 'R')) {
		watchdog_reboot(0, 0, 0);
		for (;;) {
			tight_loop_contents();
		}
	}
}

// Keys for the panel and its work, from the main loop (never inside the
// USB stack). Leaving it, or a failure's key, goes back to where it was
// opened: the menu, or the start screen with its countdown restarted.
static void fw_service(panel_key_t key, uint8_t c) {
	if (key != PANEL_KEY_NONE) {
		// The panel takes bytes: Escape as ESC, other keys as nothing.
		uint8_t byte = key == PANEL_KEY_BYTE ? (uint8_t)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c)
			: key == PANEL_KEY_ESCAPE ? 0x1b : 0;
		fwpanel_action_t a = fwpanel_input(&fw, byte);
		if (a == FWPANEL_CANCEL) {
			fwpanel_close(&fw, &fw_platform);
			fw_work = false;
			if (fw_from_menu) {
				clear_rows(FW_TOP, STATUS_ROW - 1);
				menu_open();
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

// The menu side's next key: its bytes through the decoder; a lone ESC
// once its timeout is over. PANEL_KEY_NONE: none.
static panel_key_t menu_key(uint8_t *c, uint32_t now) {
	while (menu_head != menu_tail) {
		*c = menu_bytes[menu_head];
		menu_head = (menu_head + 1) % sizeof menu_bytes;
		panel_key_t key = panel_keys_input(&menu_decoder, *c, now);
		if (key != PANEL_KEY_NONE) {
			return key;
		}
	}
	*c = 0;
	return panel_keys_tick(&menu_decoder, now) ? PANEL_KEY_ESCAPE : PANEL_KEY_NONE;
}

int main(void) {
#ifdef BOARD_PSRAM_CS_PIN
	// The PSRAM shares the QSPI bus with the flash and keyview never uses
	// it: its select held high (as the terminal's main() without
	// PSRAM_BANKS).
	gpio_init(BOARD_PSRAM_CS_PIN);
	gpio_put(BOARD_PSRAM_CS_PIN, 1);
	gpio_set_dir(BOARD_PSRAM_CS_PIN, GPIO_OUT);
#endif
#ifdef BOARD_USB_VBUS_EN_PIN
	// The board switches the USB port's 5 V: on before anything else.
	gpio_init(BOARD_USB_VBUS_EN_PIN);
	gpio_put(BOARD_USB_VBUS_EN_PIN, BOARD_USB_VBUS_EN_LEVEL);
	gpio_set_dir(BOARD_USB_VBUS_EN_PIN, GPIO_OUT);
#endif
	// The terminal's saved Display, Colors and Palette, so keyview shows
	// in the mode the monitor already takes. Read while the flash is in its
	// boot-time setup; never written.
	nvflash_init();
	const uint8_t *slots[SETTINGS_SLOTS];
	for (unsigned i = 0; i < SETTINGS_SLOTS; ++i) {
		slots[i] = nvflash_sector(i);
	}
	settings_target_t unused;
	settings_load(slots, &settings, &unused);

	video_init(SETTINGS_DISPLAY_WIDTH(settings.display));
	// XIP set up for the new clock: cold code (usbname.c, TinyUSB's
	// enumeration, palette.c) may run from here on.
	nvflash_retime();
	palette_build(palette_table, settings.colors, settings.palette);
	video_set_palette(palette_table);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_stash_init(&menu_stash, menu_stash_buf, sizeof menu_stash_buf);
	keyroute_init(&route, on_key, NULL, on_menu_key, NULL);
	vtkeys_init(&menu_keys, menu_output, NULL);
	usbkbd_init(on_usb_key, &route);
	video_start(&screen);
	start_open();

	unsigned keyboards = ~0u;
	for (;;) {
		usbkbd_poll();
		usbmsc_poll(); // a USB stick plugged in or pulled: mount or unmount it
		usbkbd_set_leds(leds);
		uint32_t now = to_ms_since_boot(get_absolute_time());
		keyroute_tick(&route, now); // the escape's hold
		if (menu_requested) {
			menu_requested = false;
			menu_open();
		}
		uint8_t c = 0;
		panel_key_t key = PANEL_KEY_NONE;
		if (keyroute_menu_open(&route)) {
			vtkeys_tick(&menu_keys, &menu_modes, now); // a held key repeats
			key = menu_key(&c, now);
		}
		if (mode == MODE_START) {
			start_service(key, c);
		} else if (mode == MODE_UPDATE) {
			fw_service(key, c);
		} else if (mode == MODE_MENU) {
			menu_service(key, c);
		} else if (status_changed || usbkbd_count() != keyboards) {
			keyboards = usbkbd_count();
			status_changed = false;
			draw_status(keyboards);
		}
		video_update(&screen);
	}
}
