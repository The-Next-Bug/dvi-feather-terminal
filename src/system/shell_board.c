// The board for the shell (shell_board.h): the clock, the USB host, the SD
// card, the video, the hang check and the firmware update. Cold code in
// flash (ld/): it runs only from the main loop, after nvflash_retime.

#include "shell_board.h"

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "board.h"
#include "crash.h"
#include "fwupdate.h"
#include "sdcard.h"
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

static void restart(void) {
	watchdog_reboot(0, 0, 0);
	for (;;) {
		tight_loop_contents();
	}
}

const shell_platform_t shell_board = {
	.now = now_ms,
	.keyboards = usbkbd_count,
	.stick = stick,
	.card_info = sdcard_info,
	.card_pins = BOARD_SD_PINS_TEXT,
	.show = show,
	.busy = crash_heartbeat,
	.restart = restart,
	.firmware = &firmware_id,
	.check = fwupdate_check,
	.stage = fwupdate_stage,
	.commit = fwupdate_commit,
};
