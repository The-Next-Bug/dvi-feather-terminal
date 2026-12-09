// The platform's start-up (system.h, bd c0e.3.1): the order apps/terminal's
// main() has always brought the board up in, for every program. In SRAM:
// system_start runs between video_init and nvflash_retime, when nothing
// may be read from flash (scripts/check_sram_only.py's window).

#include <assert.h>

#include "pico/stdlib.h"

#include "audio.h"
#include "blank.h"
#include "bell.h"
#include "board.h"
#include "crash.h"
#include "diag.h"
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
static bool serial_used;
const char *system_name = "?";
static blank_t blank;
static bool blanked;

// The palette shown (built from the Colors and Palette settings).
static struct {
	uint16_t table[PALETTE_SIZE];
	bool built;
	uint8_t hue, mono;
} palette;

static inline void output_pin(unsigned pin, bool level) {
	gpio_init(pin);
	gpio_put(pin, level);
	gpio_set_dir(pin, GPIO_OUT);
}

void system_start(const system_config_t *config, system_start_t *start) {
	if (config->name) {
		system_name = config->name;
	}
#if defined(BOARD_PSRAM_CS_PIN) && !PSRAM_BANKS
	// The PSRAM shares the QSPI bus with the flash. Its CE pull-up against
	// the pad's reset pull-down leaves CE barely above its input-high level,
	// so drive it high: nothing uses the PSRAM in this build (PSRAM_BANKS
	// builds leave the pin to the SDK's PSRAM setup, XIP_CS1).
	output_pin(BOARD_PSRAM_CS_PIN, 1);
#endif
#ifdef BOARD_USB_VBUS_EN_PIN
	// The board switches the USB port's 5 V (the RP2350 cannot supply it),
	// on the PicoTop also the HDMI connector's +5V, which some monitors
	// want before they look at the signal: so before video_init (bd gy1).
	output_pin(BOARD_USB_VBUS_EN_PIN, BOARD_USB_VBUS_EN_LEVEL);
#endif
	// The WiFi modem's lines (bd xir.15): DTR active and RST/BOOT released
	// from the start, so the module boots from its flash as before.
	modem_lines_init();
	diag_init();
	// Read the settings while the flash is still in its boot-time setup.
	nvflash_init();
	const uint8_t *slots[SETTINGS_SLOTS];
	for (unsigned i = 0; i < SETTINGS_SLOTS; ++i) {
		slots[i] = nvflash_sector(i);
	}
	settings_load(slots, &start->settings, &save_target);
	const settings_t *s = &start->settings;

	video_init(SETTINGS_DISPLAY_WIDTH(s->display));
	// The PSRAM's timing for the new clock; it leaves the flash's XIP set
	// up for the boot clock, so first.
	start->psram = extram_retime();
	// Before anything reads flash at the new clock: the settings saves,
	// a logo kept in flash, and the cold code left there
	// (ld/section_copy_to_ram_rodata.incl), palette.c's included.
	nvflash_retime();
	// The wall clock from the board's RTC (I2C clocked from clk_peri, final
	// now).
	rtc_init();
	audio_set_fitted(s->sound_dac != 0); // not started at all when not fitted
	bell_init(); // its sample rate from clk_sys, final now
	if (config->serial) {
		// After video_init: the baud divisor depends on the final clk_peri.
		// Diagnostic builds write to the UART with blocking calls, which a
		// CTS that is unwired or held off would block forever: RTS only
		// there.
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
	led_init();
	// Before the USB host logs anything: it may keep a crash's log text.
	start->previous_crash = crash_init();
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
	static uint8_t record[SETTINGS_RECORD_SIZE]; // RAM, for the flash ROM routines
	settings_encode(s, save_target.seq, record);
	if (!nvflash_write(save_target.slot, record)) {
		return false;
	}
	save_target.slot = (save_target.slot + 1) % SETTINGS_SLOTS;
	++save_target.seq;
	return true;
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
