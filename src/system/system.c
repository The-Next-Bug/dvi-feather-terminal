// The platform's start-up (system.h, bd c0e.3.1): the order apps/terminal's
// main() has always brought the board up in, for every program. In SRAM:
// system_start runs between video_init and nvflash_retime, when nothing
// may be read from flash (scripts/check_sram_only.py's window).

#include <assert.h>

#include <string.h>

#include "pico/stdlib.h"

#include "audio.h"
#include "blank.h"
#include "bell.h"
#include "bios_store.h"
#include "board.h"
#include "crash.h"
#include "diag.h"
#include "early_pins.h"
#include "extram.h"
#include "led.h"
#include "modem_lines.h"
#include "nvflash.h"
#include "palette.h"
#include "rtc.h"
#include "serial.h"
#include "system.h"
#include "system_internal.h"
#include "usbmsc.h"
#include "video.h"

static_assert(NVFLASH_SECTORS == SETTINGS_SLOTS && NVFLASH_RECORD_SIZE == SETTINGS_RECORD_SIZE,
	"a settings slot is a flash sector holding one record");

static settings_target_t save_target;
static const system_record_t *own; // the program's own settings, and where they go next
static record_target_t own_target;
static uint8_t record[NVFLASH_RECORD_SIZE]; // being saved: in RAM, for the flash ROM routines
static bool serial_used;
// The audio's, once system_sound started it: through pointers, so a program
// without it does not link the engine (bios_board.c reaches it only here).
static void (*sound_levels)(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted);
static void (*sound_bell)(void);
const char *system_name = "?";
static blank_t blank;
static bool blanked;

// The palette shown (built from the Colors and Palette settings).
static struct {
	uint16_t table[PALETTE_SIZE];
	bool built;
	uint8_t hue, mono;
} palette;

video_mode_t system_display_mode(uint8_t display) {
	return display == SETTINGS_DISPLAY_1024 ? VIDEO_MODE_1024X600
		: display == SETTINGS_DISPLAY_640X480 ? VIDEO_MODE_640X480
		: display == SETTINGS_DISPLAY_720X400 ? VIDEO_MODE_720X400
		: display == SETTINGS_DISPLAY_720X480 ? VIDEO_MODE_720X480
		: display == SETTINGS_DISPLAY_720X576 ? VIDEO_MODE_720X576 : VIDEO_MODE_800X600;
}

uint8_t system_display_setting(video_mode_t mode) {
	return mode == VIDEO_MODE_1024X600 ? SETTINGS_DISPLAY_1024
		: mode == VIDEO_MODE_640X480 ? SETTINGS_DISPLAY_640X480
		: mode == VIDEO_MODE_720X400 ? SETTINGS_DISPLAY_720X400
		: mode == VIDEO_MODE_720X480 ? SETTINGS_DISPLAY_720X480
		: mode == VIDEO_MODE_720X576 ? SETTINGS_DISPLAY_720X576 : SETTINGS_DISPLAY_800;
}

// The sectors of a pair.
static void pair_slots(unsigned pair, const uint8_t *slots[RECORD_SLOTS]) {
	for (unsigned i = 0; i < RECORD_SLOTS; ++i) {
		slots[i] = nvflash_sector(pair, i);
	}
}

// The settings store's slots over a pair (ctx: the pair's number).
static const uint8_t *store_read(void *ctx, unsigned slot) {
	return nvflash_sector((unsigned)(uintptr_t)ctx, slot);
}

static bool store_write(void *ctx, unsigned slot, const uint8_t *rec) {
	return nvflash_write_len((unsigned)(uintptr_t)ctx, slot, rec, SETTINGS_RECORD_MAX);
}

static_assert(SETTINGS_STORE_SLOTS == NVFLASH_SECTORS && SETTINGS_RECORD_MAX <= NVFLASH_SECTOR_SIZE,
	"a store slot is a flash sector holding one record");

const settings_slots_t system_settings_slots = {
	.read = store_read, .write = store_write, .ctx = (void *)(uintptr_t)NVFLASH_PAIR_SETTINGS};

static void own_load(const system_record_t *r) {
	const uint8_t *slots[RECORD_SLOTS];
	pair_slots(r->pair, slots);
	own = r;
	int newest = record_newest(slots, &r->kind, NVFLASH_RECORD_SIZE - RECORD_HEADER_SIZE, &own_target);
	if (newest >= 0) {
		unsigned len;
		uint32_t seq;
		const uint8_t *saved = record_decode(slots[newest], &r->kind, NVFLASH_RECORD_SIZE - RECORD_HEADER_SIZE,
			&len, &seq);
		memcpy(r->data, saved, len < r->len ? len : r->len);
	}
}

// The next save of a pair's record goes to its other sector.
static bool store(unsigned pair, record_target_t *target) {
	if (!nvflash_write(pair, target->slot, record)) {
		return false;
	}
	target->slot = (target->slot + 1) % RECORD_SLOTS;
	++target->seq;
	return true;
}

void system_start(const system_config_t *config, system_start_t *start) {
	if (config->name) {
		system_name = config->name;
	}
	// The PSRAM's select and the USB port's 5 V (on the PicoTop also the
	// HDMI +5V, which some monitors want before they look at the signal):
	// so before video_init.
	early_pins_init();
	if (config->modem) {
		config->modem();
	}
	diag_init();
	// Read the settings while the flash is still in its boot-time setup.
	nvflash_init();
	const uint8_t *slots[SETTINGS_SLOTS];
	pair_slots(NVFLASH_PAIR_TERMINAL, slots);
	start->record_found = settings_load(slots, &start->settings, &save_target);
	const settings_t *s = &start->settings;

	if (config->record) {
		own_load(config->record);
	}
	// The settings store (bd o62.7.5): cold code, read while the flash is
	// still in its boot-time setup, before video_init.
	if (config->bios) {
		start->bios_saved = bios_store_bind(config->bios, &system_settings_slots);
		if (!start->bios_saved && start->record_found && config->bios_from_record) {
			bios_store_from_settings(&start->settings, config->bios_moved);
			config->bios_from_record(&start->settings);
		} else if (start->bios_saved && start->record_found && (config->bios_moved & BIOS_MOVED_LINE) &&
			!bios_store_bound_found(SETTINGS_SECTION_LINE)) {
			// Saved by a build before the Line widget: the line is still
			// the old record's (bd o62.5.3).
			bios_store_from_settings(&start->settings, BIOS_MOVED_LINE);
			if (config->bios_line_from_record) {
				config->bios_line_from_record(&start->settings);
			}
		}
		bios_store_to_settings(&start->settings, config->bios_moved);
	}
	int mode = config->video_mode ? config->video_mode() : -1;

	video_init(mode >= 0 ? (video_mode_t)mode : system_display_mode(s->display));
	// The PSRAM's timing for the new clock; it leaves the flash's XIP set
	// up for the boot clock, so first.
	start->psram = extram_retime();
	// Before anything reads flash at the new clock: the settings saves,
	// a logo kept in flash, and the cold code left there
	// (ld/section_copy_to_ram_rodata.incl), palette.c's included.
	nvflash_retime();
	// From here clk_sys and clk_peri are final, and flash may be read:
	// the extras, through pointers so a program without one does not link
	// it (system.h).
	if (config->rtc) {
		config->rtc();
	}
	if (config->sound) {
		config->sound(s);
	}
	if (config->serial) {
		config->serial(s);
	}
	led_init();
	// Before the USB host logs anything: it may keep a crash's log text.
	start->previous_crash = crash_init();
}

void system_modem(void) {
	// The WiFi modem's lines (bd xir.15): DTR active and RST/BOOT released
	// from the start, so the module boots from its flash.
	modem_lines_init();
}

void system_rtc(void) {
	rtc_init(); // the I2C clocked from clk_peri, final now
}

static void levels(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted) {
	audio_set_fitted(fitted);
	bell_set_level(bell);
	audio_set_ay_level(chip);
	audio_set_stereo(stereo);
}

void system_sound(const settings_t *s) {
	audio_set_fitted(s->sound_dac != 0); // not started at all when not fitted
	bell_set_level(s->bell);
	audio_set_ay_level(s->sound_level);
	bell_init(); // its sample rate from clk_sys, final now
	sound_levels = levels;
	sound_bell = bell_ring;
}

bool system_sound_started(void) {
	return sound_levels != NULL;
}

void system_sound_levels(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted) {
	if (sound_levels) {
		sound_levels(bell, chip, stereo, fitted);
	}
}

void system_bell(void) {
	if (sound_bell) {
		sound_bell();
	}
}

void system_serial(const settings_t *s) {
	// After video_init: the baud divisor depends on the final clk_peri.
	// Diagnostic builds write to the UART with blocking calls, which a CTS
	// that is unwired or held off would block forever: RTS only there.
	serial_init(BOARD_UART_INST, settings_baud_rate(s), BOARD_UART_TX_PIN, BOARD_UART_RX_PIN,
#if BOARD_HAS_RTSCTS
		VIDEO_DIAG ? SERIAL_NO_PIN : BOARD_UART_CTS_PIN, BOARD_UART_RTS_PIN);
#else
		SERIAL_NO_PIN, SERIAL_NO_PIN);
#endif
	serial_used = true;
	system_serial_apply(s);
	diag_mark("serial_init done");
}

void system_show_palette(const settings_t *s) {
	if (palette.built && palette.hue == s->colors && palette.mono == s->palette) {
		return;
	}
	palette_build(palette.table, s->colors, s->palette);
	video_set_palette(palette.table);
	palette.built = true;
	palette.hue = s->colors;
	palette.mono = s->palette;
}

#if WIFI_MODEM
static_assert(BOARD_MODEM_BAUD == SETTINGS_MODEM_BAUD, "the WiFi modem's rate is the settings' SETTINGS_MODEM_BAUD");
#endif

void system_serial_apply(const settings_t *s) {
	if (!serial_used) {
		return;
	}
	unsigned data_bits, stop_bits;
	char parity;
	settings_framing(s, &data_bits, &parity, &stop_bits);
	serial_configure(settings_baud_rate(s), data_bits, parity, stop_bits);
	unsigned flow = settings_flow(s);
	serial_set_flow(flow == SETTINGS_FLOW_RTSCTS ? SERIAL_FLOW_RTSCTS
		: flow == SETTINGS_FLOW_XONXOFF ? SERIAL_FLOW_XONXOFF : SERIAL_FLOW_NONE);
}

bool system_settings_store(const settings_t *s) {
	settings_encode(s, save_target.seq, record);
	return store(NVFLASH_PAIR_TERMINAL, &save_target);
}

bool system_record_store(void) {
	if (!own) {
		return false;
	}
	record_encode(record, sizeof record, &own->kind, own_target.seq, own->data, own->len);
	return store(own->pair, &own_target);
}

void system_settings_clear(void) {
	nvflash_erase(NVFLASH_BOTTOM, NVFLASH_PAIRS * NVFLASH_SECTORS * NVFLASH_SECTOR_SIZE);
}

static uint32_t now_ms(void) {
	return to_ms_since_boot(get_absolute_time());
}

void system_poll(void) {
	crash_heartbeat();
	usbmsc_poll(); // a USB stick plugged in or pulled: mount or unmount it
	usblog_poll();
	blanked = blank_tick(&blank, now_ms());
	led_poll(blanked);
	video_set_blank(blanked);
}

void system_set_blank_after(uint32_t ms) {
	blank_init(&blank, ms, now_ms());
}

bool system_wake(void) {
	return blank_activity(&blank, now_ms());
}

void system_keep_lit(void) {
	blank_activity(&blank, now_ms());
}

bool system_blanked(void) {
	return blanked;
}
