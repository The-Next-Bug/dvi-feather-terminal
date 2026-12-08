// keyview (bd c0e.1.6): the platform without the terminal. It starts the
// video and the USB host as the terminal does, then shows every key event
// (key down/up, its HID usage and name, the modifiers after it, the time)
// as a line on the screen, newest at the bottom; the status line has the
// keys held, the event count and the lock LEDs (Caps, Num and Scroll Lock
// toggle them, so the keyboard's LEDs are checked too). No key does
// anything else: F12 is an event like the rest.
//
// A second program on the platform (bd c0e.1): what dvt_program's cold
// code, SRAM check and build.sh are proven on, a hardware check for the key
// events (c0e.6), and the start of the platform's start-up library (c0e.3).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"

#include "board.h"
#include "hidkeys.h"
#include "nvflash.h"
#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "usbkbd.h"
#include "usbname.h"
#include "video.h"

#define COLS 80
#define HEAD_ROW 0
#define TITLE_ROW 1
#define FIRST_ROW 3                // the event lines
#define LAST_ROW (SCREEN_ROWS - 2) // the newest
#define STATUS_ROW (SCREEN_ROWS - 1)

#define USAGE_CAPS_LOCK 0x39
#define USAGE_SCROLL_LOCK 0x47
#define USAGE_NUM_LOCK 0x53

static screen_t screen;
static uint16_t palette_table[PALETTE_SIZE];
static uint8_t held[256 / 8]; // usages down
static uint32_t events;
static uint8_t leds;
static bool status_changed = true;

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
	static settings_t settings;
	settings_target_t unused;
	settings_load(slots, &settings, &unused);

	video_init(SETTINGS_DISPLAY_WIDTH(settings.display));
	// XIP set up for the new clock: cold code (usbname.c, TinyUSB's
	// enumeration, palette.c) may run from here on.
	nvflash_retime();
	palette_build(palette_table, settings.colors, settings.palette);
	video_set_palette(palette_table);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, HEAD_ROW, "keyview: USB key events on " KEYVIEW_BOARD, PALETTE_BOLD_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(&screen, 0, TITLE_ROW, "   time ms  key   usage name          modifiers after", PALETTE_DIM,
		PALETTE_BACKGROUND);
	usbkbd_init(on_key, NULL);
	video_start(&screen);

	unsigned keyboards = ~0u;
	for (;;) {
		usbkbd_poll();
		usbkbd_set_leds(leds);
		if (status_changed || usbkbd_count() != keyboards) {
			keyboards = usbkbd_count();
			status_changed = false;
			draw_status(keyboards);
		}
		video_update(&screen);
	}
}
