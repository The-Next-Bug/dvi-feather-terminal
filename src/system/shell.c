// The platform's shell around a guest program (shell.h, bd c0e.3.4):
// keyview's start screen, menu and firmware panel, shared. Cold code in
// flash (ld/): it runs only from the main loop, after nvflash_retime.

#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "board.h"
#include "ff.h"
#include "fwpanel.h"
#include "fwupdate.h"
#include "palette.h"
#include "panel.h"
#include "sdcard.h"
#include "shell.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "video.h"
#include "vtkeys.h"

#define COLS 80

static const shell_config_t *cfg;
static shell_mode_t mode = SHELL_START;

// The keys: the guest's, or the shell's side (the start screen, the menu,
// the firmware panel), whose keys the VT100 encoder makes bytes of for
// the main loop (events come from inside usbkbd_poll).
static keyroute_t route;
static vtkeys_t menu_keys;
static const vtkeys_modes_t menu_modes; // ANSI, cursor keys ESC [ x: what SET-UP takes
static uint8_t menu_bytes[64];
static unsigned menu_head, menu_tail; // the next to read, the next to write
static panel_keys_t menu_decoder;
static bool menu_requested; // the escape fired

static uint32_t now_ms(void) {
	return to_ms_since_boot(get_absolute_time());
}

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

// ---- the firmware panel's platform: the card mounted only while the
// panel is open (the shell's own FATFS), the stick usbmsc.c's (volume 1)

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
	fwpanel_draw(&fw, cfg->screen, SHELL_FW_TOP, PALETTE_TEXT, PALETTE_BACKGROUND, cfg->box_bg);
}

// Show the panel now: the long steps hold up the main loop. The commit
// leaves the screen as it was last drawn: core 1 keeps showing it from
// SRAM while the flash is rewritten.
static void fw_show(const fwpanel_t *p) {
	(void)p;
	fw_draw();
	video_update(cfg->screen);
}

static const fwpanel_platform_t fw_platform = {
	.mount = fw_mount,
	.stick = fw_stick,
	.check = fwupdate_check,
	.running = &firmware_id,
	.stage = fwupdate_stage,
	.unmount = fw_unmount,
	.commit = fwupdate_commit,
	.show = fw_show,
};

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

// The start screen, its countdown from the top. Its keys are the shell's:
// the guest has not started.
static void start_open(void) {
	screen_t *s = cfg->screen;
	mode = SHELL_START;
	keyroute_menu(&route, true, now_ms());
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
	start_deadline = now_ms() + SHELL_START_MS;
	start_shown = ~0u;
	start_keyboards = usbkbd_count();
	start_stick = fw_stick();
	start_draw_status();
}

// The guest: its keys, the escape set, its screen.
static void guest_open(void) {
	mode = SHELL_GUEST;
	keyroute_menu(&route, false, now_ms());
	keyroute_escape_t escape = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&route, &escape, on_escape, NULL);
	clear_rows(0, SHELL_STATUS_ROW);
	cfg->guest_start();
}

// ---- the menu over the running guest

static void menu_draw(void) {
	screen_frame(cfg->screen, SHELL_MENU_TOP, SHELL_MENU_ROWS, cfg->menu_title, PALETTE_TEXT, PALETTE_BACKGROUND,
		cfg->box_bg);
	const char *const rows[] = {
		" U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)",
		" R  restart the board",
		" Esc or Return  back",
		"",
		cfg->menu_note,
	};
	for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
		screen_puts(cfg->screen, PANEL_LEFT, SHELL_MENU_TOP + 1 + i, rows[i], PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

// From the escape, or back from the panel opened from it (which cleared
// its rows). The guest's rows around the box stay.
static void menu_open(void) {
	mode = SHELL_MENU;
	keyroute_menu(&route, true, now_ms()); // the escape did already
	cover(SHELL_MENU_TOP, SHELL_MENU_ROWS);
	menu_draw();
}

static void menu_close(void) {
	clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
	if (cfg->uncover) {
		cfg->uncover();
	}
	mode = SHELL_GUEST;
	keyroute_menu(&route, false, now_ms());
}

static void fw_open(bool from_menu) {
	mode = SHELL_UPDATE;
	fw_from_menu = from_menu;
	if (from_menu) {
		cover(SHELL_FW_TOP, SHELL_STATUS_ROW - SHELL_FW_TOP); // the panel is taller than the menu
	}
	clear_rows(from_menu ? SHELL_FW_TOP : SHELL_START_COUNT_ROW, SHELL_STATUS_ROW - 1);
	fwpanel_open(&fw);
	fw_work = true; // the search
	fw_draw();
}

// ---- the shell side's keys: PANEL_KEY_BYTE with its byte, or another
// key (PANEL_KEY_NONE: none); on the start screen any key counts

static void start_service(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_BYTE && (c == 'u' || c == 'U')) {
		fw_open(false);
		return;
	}
	uint32_t now = now_ms();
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
				clear_rows(SHELL_FW_TOP, SHELL_STATUS_ROW - 1);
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

// The shell side's next key: its bytes through the decoder; a lone ESC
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

void shell_init(const shell_config_t *config) {
	cfg = config;
	keyroute_init(&route, config->guest_key, config->guest_ctx, on_menu_key, NULL);
	vtkeys_init(&menu_keys, menu_output, NULL);
	start_open();
}

shell_mode_t shell_poll(void) {
	uint32_t now = now_ms();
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
	if (mode == SHELL_START) {
		start_service(key, c);
	} else if (mode == SHELL_UPDATE) {
		fw_service(key, c);
	} else if (mode == SHELL_MENU) {
		menu_service(key, c);
	}
	return mode;
}
