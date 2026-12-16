// keyview's board for set-up's widgets (bios_board_t, bios.h) on the RP2350:
// what is fitted, and the hooks that are a call into the platform already
// (the palette, the video mode, the clock, the bell and the levels). The rest
// stays NULL until the board's own table (bd o62.9): those values are only
// kept.
#include "keyview_board.h"

#include "audio.h"
#include "bell.h"
#include "board.h"
#include "rtc.h"
#include "settings.h"
#include "system.h"
#include "video.h"

static void colors(uint8_t hue, uint8_t mono) {
	static settings_t look; // only its colors read: static, as core 0's stack is small
	look.colors = hue;
	look.palette = mono;
	system_show_palette(&look);
}

static void set_mode(uint8_t display) {
	video_set_mode(system_display_mode(display));
}

static const char *clock_chip(void) {
	const rtc_state_t st = rtc_state();
	return st == RTC_NONE || st == RTC_MISSING ? NULL : rtc_chip_name();
}

static bool dac(void) {
	return BOARD_AUDIO_I2S != 0;
}

static void levels(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted) {
	audio_set_fitted(fitted);
	bell_set_level(bell);
	audio_set_ay_level(chip);
	audio_set_stereo(stereo);
}

const bios_board_t keyview_board = {
	.colors = colors,
	.video_mode = set_mode,
	.time = rtc_now,
	.set_time = rtc_set,
	.clock_chip = clock_chip,
	.dac = dac,
	.levels = levels,
	.bell = bell_ring,
};
