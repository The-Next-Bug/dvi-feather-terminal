// Set-up on the board (terminal.h): its flow is portable
// (src/ui/setupflow.c), the terminal's widgets and the call window too
// (terminal_bios.c); here are the platform they run on, the demo screen,
// and the card and the stick for what reads files. Cold: in flash (ld/).

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "audio.h"
#include "bell.h"
#include "bios_board.h"
#include "bios_store.h"
#include "cpmboot.h"
#include "board.h"
#include "demo.h"
#include "diskcard.h"
#include "ff.h"
#include "fwupdate.h"
#include "hstx_dvi.h"
#include "palette.h"
#include "raster.h"
#include "rtc.h"
#include "sdcard.h"
#include "system.h"
#include "term_build.h"
#include "terminal.h"
#include "terminal_bios.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "w_storage.h"
#include "video.h"

// ---- the card and the stick. In CP/M mode the monitor keeps the card
// mounted (with the drives' images open); in terminal mode the card is
// mounted only while set-up's frame is open (its Storage tab: the drives as
// CP/M mode will have them), or by what needs it meanwhile (the USB log, an
// update). The stick (volume 1) is usbmsc.c's, mounted in both modes.

bool fw_stick(void) {
	return usbmsc_status().mounted;
}

bool fw_mount(char *info, size_t n) {
	if (cpm.on) {
		// Put in since the start, maybe: nothing is open on it yet.
		if (diskcard_mounted() || diskcard_mount()) {
			return true;
		}
		diskcard_found(info, n);
		return false;
	}
	if (diskcard_mounted()) {
		return true; // set-up's, with the drives
	}
	FRESULT r = f_mount(diskcard_fs(), "", 1);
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

void fw_unmount(bool commit) {
	if ((cpm.on || diskcard_mounted()) && !commit) {
		return; // the monitor's, or set-up's
	}
	// The stick stays mounted: the rename left its file system in sync.
	if (cpm.on || diskcard_mounted()) {
		diskcard_unmount(); // also closes what XLS/XPIP had open on the stick
	} else {
		f_unmount("");
	}
}

static const fwpanel_platform_t firmware = {
	.mount = fw_mount,
	.stick = fw_stick,
	.check = fwupdate_check,
	.running = &firmware_id,
	.stage = fwupdate_stage,
	.unmount = fw_unmount,
	.commit = fwupdate_commit,
	.show = setupflow_show_firmware,
};

// ---- the rest of the board

static uint32_t now_ms(void) {
	return to_ms_since_boot(get_absolute_time());
}

static void show(void) {
	video_update(&screen);
}

static void restart(void) {
	watchdog_reboot(0, 0, 0);
	while (true) {
		tight_loop_contents();
	}
}

// The demo screen at cols, with `what` on its status line.
void draw_demo(unsigned cols, const char *what) {
	cols = raster_layouts() > RASTER_132 ? cols : 80;
	char status[SCREEN_MAX_COLS + 1];
	snprintf(status, sizeof status, " demo | %u x 24 | build %s (%s, %s) | %s",
		cols, TERM_BUILD_ID, TERM_BUILD_COMMIT, TERM_BUILD_DATE, what);
	// The mode as sent (bd cpx.4: it said 800x600p60 at 1024x600 too).
	const uint32_t frame_us = hstx_dvi_frame_us();
	char mode[24];
	snprintf(mode, sizeof mode, "%ux%up%lu", hstx_timing.h_active, hstx_timing.v_active,
		(unsigned long)((1000000u + frame_us / 2) / frame_us));
	demo_draw(&screen, cols, mode, raster_font_name(raster_layout(cols)), raster_layouts() > RASTER_132, status);
}

static const setupflow_machine_t machine = {.closed = cpm_setup_closed};

// The set-up frame closed (setupflow.h): the line's and the terminal's
// widgets' values into the settings and, changed, in use (a new terminal type
// resets the terminal; the line's rate, framing and flow, the printer and
// telnet are set again); setupflow sets the width from them afterwards. A
// new line mode or modem restarted the board instead.
static void bios_closed(void) {
	const settings_t before = settings;
	bios_store_to_settings(&settings, BIOS_MOVED_LINE);
	terminal_bios_to_settings(&settings);
	if (memcmp(&before, &settings, sizeof settings) != 0) {
		apply_settings(&settings); // the terminal's modes, the Z80's speed, the line
	}
	default_columns = settings_columns(&settings);
	setupflow_width(&settings);
	if (!cpm.on) {
		diskcard_unmount(); // bios_opening's; the USB log mounts it again
	}
}

// In terminal mode the card for the Storage tab, while the frame is open.
static void bios_opening(void) {
	if (!cpm.on) {
		diskcard_mount();
	}
}

static const setupflow_config_t config = {
	.screen = &screen,
	.term = &term,
	.stash = &stash,
	.settings = &settings,
	.now = now_ms,
	.show = show,
	.busy = crash_heartbeat,
	.restart = restart,
	.demo = draw_demo,
	.sound_present = bell_present,
	.sound_attach = audio_attach_ay,
	.sound_write = audio_ay_write,
	.sound_read = audio_ay_read,
	.bios = &terminal_bios,
	.bios_board = &system_bios_board,
	.hardware = hardware_row,
	.hardware_look = hardware_look,
	.firmware = &firmware,
	.keyboards = usbkbd_count,
	.stick = fw_stick,
	.bios_closed = bios_closed,
	.bios_opening = bios_opening,
	.clear_settings = system_settings_clear,
	.call = &terminal_call,
};

void setup_glue_init(void) {
	setupflow_init(&config, cpm.on ? &machine : NULL);
	terminal_bios_init(&(terminal_bios_board_t){.settings = &settings, .cpm = cpm.on, .width = setupflow_width,
		.calls = &telnet_calls, .demo = setupflow_demo});
	if (!cpm.on) {
		cpmboot_card(&cpm_start); // in CP/M mode cpmboot_init's
	}
	bios_storage_init(&cpm_drivepanel, crash_heartbeat); // set-up's Storage tab, in both modes
}

void setup_feed(const uint8_t *data, size_t len) {
#if USB_RESTART_KEY
	// Test builds (bd nxv): J on set-up's Exit tab restarts the USB host.
	if (len && setupflow.panel == SETUPFLOW_BIOS && bios_tab(&setupflow_bios) == BIOS_TAB_EXIT &&
		(data[0] == 'j' || data[0] == 'J')) {
		usbkbd_request_reset("jkey");
		return;
	}
#endif
	setupflow_feed(data, len);
}
