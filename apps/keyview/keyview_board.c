// keyview's board for set-up's widgets (bios_board_t, bios.h) on the RP2350:
// what is fitted, and the hooks that are a call into the platform already
// (the clock). The rest stays NULL until the board's own table (bd o62.9):
// those values are only kept.
#include "keyview_board.h"

#include "rtc.h"

static const char *clock_chip(void) {
	const rtc_state_t st = rtc_state();
	return st == RTC_NONE || st == RTC_MISSING ? NULL : rtc_chip_name();
}

const bios_board_t keyview_board = {
	.time = rtc_now,
	.set_time = rtc_set,
	.clock_chip = clock_chip,
};
