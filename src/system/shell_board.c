// The board for the shell (shell_board.h): the clock, the USB host, the SD
// card, the video, the hang check and the firmware update. Cold code in
// flash (ld/): it runs only from the main loop, after nvflash_retime.

#include "shell_board.h"

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "board.h"
#include "boardinfo.h"
#include "crash.h"
#include "extram.h"
#include "fwupdate.h"
#include "sdcard.h"
#include "system.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "video.h"

static uint32_t now_ms(void) {
	return to_ms_since_boot(get_absolute_time());
}

static bool stick(void) {
	return usbmsc_status().mounted;
}

static void show(screen_t *s) {
	video_update(s);
}

static void output(unsigned *w, unsigned *h) {
	*w = video_width();
	*h = video_height();
}

static void picture_off(void) {
	video_set_guest(NULL);
}

// Between two pieces of long work, from the main loop.
static void busy(void) {
	crash_heartbeat();
	usbkbd_poll();
}

static void restart(void) {
	watchdog_reboot(0, 0, 0);
	for (;;) {
		tight_loop_contents();
	}
}

// The board's part of the list: the machine's card and drives are the
// shell's, keyboards and a stick on its status line.
static bool hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	switch (i) {
	case 0:
		strcpy(name, "Board");
		strcpy(text, PICO_BOARD);
		return true;
	case 1:
		strcpy(name, "CPU");
		boardinfo_cpu(text, HWLIST_TEXT_MAX);
		return true;
	case 2:
		strcpy(name, "Flash");
		boardinfo_flash(text, HWLIST_TEXT_MAX);
		return true;
	case 3:
#ifdef BOARD_PSRAM_CS_PIN
		strcpy(name, "PSRAM");
		if (extram_size()) {
			snprintf(text, HWLIST_TEXT_MAX, "%u KB", (unsigned)(extram_size() / 1024));
		} else {
			strcpy(text, "none found");
		}
#endif
		return true;
	case 4:
		strcpy(name, "Video");
		boardinfo_video(text, HWLIST_TEXT_MAX);
		return true;
	default:
		return false;
	}
}

const shell_platform_t shell_board = {
	.now = now_ms,
	.keyboards = usbkbd_count,
	.stick = stick,
	.card_info = sdcard_info,
	.card_pins = BOARD_SD_PINS_TEXT,
	.hardware = hardware,
	.show = show,
	.output = output,
	.picture_off = picture_off,
	.busy = busy,
	.keep_lit = system_keep_lit,
	.restart = restart,
	.firmware = &firmware_id,
	.check = fwupdate_check,
	.stage = fwupdate_stage,
	.commit = fwupdate_commit,
	.clear_settings = system_settings_clear,
};
