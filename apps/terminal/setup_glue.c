// SET-UP on the board (terminal.h): its flow and panels are portable
// (src/ui/setupflow.c); here are the platform it runs on, the demo screen,
// and the card and the stick for the panels that read files. Cold: in flash
// (ld/).

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "audio.h"
#include "bell.h"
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
#include "usbkbd.h"
#include "usbmsc.h"
#include "video.h"

// ---- the card and the stick. In CP/M mode the monitor keeps the card
// mounted (with the drives' images open); in terminal mode the card is
// mounted only while a panel needs it, by itself: no drives, no monitor
// (diskcard.h). The stick (volume 1) is usbmsc.c's, mounted in both modes.

bool fw_stick(void) {
	return usbmsc_status().mounted;
}

bool fw_mount(char *info, size_t n) {
	if (cpm.on) {
		return true;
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
	if (cpm.on && !commit) {
		return; // the monitor's
	}
	// The stick stays mounted: the rename left its file system in sync.
	if (cpm.on) {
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

static void set_display(uint8_t display) {
	video_set_mode(system_display_mode(display));
}

static bool time_kept(void) {
	rtc_state_t st = rtc_state();
	return st != RTC_NONE && st != RTC_MISSING;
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

// CP/M mode: M goes to the monitor's menu, with the program to be resumed.
// The machine stops if the Drives panel took its disks away; the monitor
// shows the drives as they are now.
static void closed(bool menu, bool changed, bool disks_gone) {
	if (changed && disks_gone) {
		cpm.running = false;
	}
	if (!cpm.running && (menu || changed)) {
		monitor_drives_changed(disks_gone);
	} else if (menu) {
		cpm.running = false;
		monitor_enter(NULL, true);
	}
}

static const setupflow_machine_t machine = {.drives = &monitor_drivepanel, .closed = closed};

static const setupflow_config_t config = {
	.screen = &screen,
	.term = &term,
	.stash = &stash,
	.title = "DVI Terminal build " TERM_BUILD_ID,
	.settings = &settings,
	.set_display = set_display,
	.no_rtscts = !BOARD_HAS_RTSCTS,
	.has_dac = BOARD_AUDIO_I2S != 0,
	.now = now_ms,
	.show = show,
	.busy = crash_heartbeat,
	.restart = restart,
	.store = settings_store,
	.apply = apply_settings,
	.demo = draw_demo,
	.palette = system_show_palette,
	.bell_level = bell_set_level,
	.bell = bell_ring,
	.sound_level = audio_set_ay_level,
	.sound_stereo = audio_set_stereo,
	.sound_present = bell_present,
	.sound_attach = audio_attach_ay,
	.sound_write = audio_ay_write,
	.sound_read = audio_ay_read,
	.time = rtc_now,
	.set_time = rtc_set,
	.time_kept = time_kept,
	.printer_last = printer_last_job,
	.telnet = &telnet_calls,
	.hardware = hardware_row,
	.hardware_look = hardware_look,
	.firmware = &firmware,
#if WIFI_MODEM
	.modem = &modem_panel,
	.modem_open = modem_panel_open,
#endif
};

void setup_glue_init(void) {
	setupflow_init(&config, cpm.on ? &machine : NULL);
}

void setup_feed(const uint8_t *data, size_t len) {
#if USB_RESTART_KEY
	// Test builds (bd nxv): J on SET-UP's page restarts the USB host.
	if (len && setupflow.panel == SETUPFLOW_MAIN && (data[0] == 'j' || data[0] == 'J')) {
		usbkbd_request_reset("jkey");
		return;
	}
#endif
	setupflow_feed(data, len);
}
