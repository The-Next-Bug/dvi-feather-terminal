// The WiFi modem in the terminal (bd xir.17): the board's (src/system's
// wifimodem.c, which the TRS-80 shares) started from power-on in WiFi modem
// mode (the Port setting, WIFI_MODEM builds), its HWINFO record, and its
// panel in SET-UP. While it is busy the line is its own: the terminal,
// CP/M's SIO2, the printer and keys leave it alone (modem_glue_busy). Cold:
// in flash (ld/).

#include "terminal.h"

#include <assert.h>
#include <stdio.h>

#include "board.h"
#include "modempanel.h"

static void files_unmount(void) {
	fw_unmount(false);
}

static const wifimodem_files_t files = {.mount = fw_mount, .unmount = files_unmount, .stick = fw_stick};

void modem_glue_start(void) {
	// Hayes's echo and codes for CP/M programs; quiet for the terminal.
	wifimodem_start(&settings, settings.mode == SETTINGS_MODE_CPM, &files);
}

#if WIFI_MODEM

// HWINFO's record (port 12): the module, what the start-up found, its
// lines. HWINFO wraps the detail; a long network name cuts the lines off.
#define PIN(n) "GP" BOARD_STR(n)
#define MODEM_LINES BOARD_UART_NAME " " BOARD_STR(BOARD_MODEM_BAUD) " RTS/CTS, DCD/DTR/RST/BOOT " \
	PIN(BOARD_MODEM_DCD_PIN) "/" BOARD_STR(BOARD_MODEM_DTR_PIN) "/" BOARD_STR(BOARD_MODEM_RST_PIN) "/" \
	BOARD_STR(BOARD_MODEM_BOOT_PIN)
size_t modem_record(uint8_t *buf) {
	char text[224]; // the longest names fit; hwinfo_record cuts to HWINFO_MAX
	uint8_t st = HWINFO_ST_PRESENT;
	const char *version = wifimodem_version()[0] ? wifimodem_version() : "?";
	const char *chip = wifimodem_module();
	switch (wifimodem_status()) {
	case MODEM_STATUS_NONE:
		snprintf(text, sizeof text, "%s: off, Port is the serial line (SET-UP); " MODEM_LINES, chip);
		return hwinfo_record(buf, HWINFO_ST_ABSENT, "WiFi modem", text);
	case MODEM_STATUS_STARTING:
		snprintf(text, sizeof text, "%s: %s; " MODEM_LINES, chip, wifimodem_step());
		break;
	case MODEM_STATUS_WIFI:
		snprintf(text, sizeof text, "%s, Zimodem %s, on %s as %s%s%s; " MODEM_LINES, chip, version,
			wifimodem_ssid(), wifimodem_ip(), wifimodem_fixed() ? " (static)" : "",
			wifimodem_carrier() ? ", connected" : "");
		break;
	case MODEM_STATUS_NO_WIFI:
		snprintf(text, sizeof text, "%s, Zimodem %s, no network (SET-UP's Modem panel); " MODEM_LINES, chip,
			version);
		break;
	default:
		st = HWINFO_ST_NOT_FOUND;
		snprintf(text, sizeof text, "%s did not answer (SET-UP's Modem panel: Reset modem); " MODEM_LINES, chip);
		break;
	}
	return hwinfo_record(buf, st, "WiFi modem", text);
}

// ---- the Modem panel in SET-UP (Return on the Port row, bd xir.17.4) ----

static_assert(MODEMPANEL_ROWS <= SETUP_ROWS, "the Modem panel fits SET-UP's rows");

void modem_panel_open(const settings_t *edited) {
	wifimodem_panel_open(edited);
}

static void panel_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	wifimodem_panel_draw(s, top, fg, bg, border);
}

static int panel_input(uint8_t c, uint32_t now) {
	return wifimodem_panel_input(c, now);
}

static int panel_tick(uint32_t now) {
	return wifimodem_panel_tick(now);
}

static bool setup_saved(void) {
	return !setup_changed(&setupflow.ui);
}

static void panel_run(int action) {
	if (action == MODEMPANEL_CANCEL) {
		setupflow_main(NULL);
		return;
	}
	wifimodem_panel_run(action, &setupflow.ui.values, setup_saved);
	setupflow_draw();
}

// SET-UP left without saving (setupflow_config_t.modem_unsaved).
void modem_panel_unsaved(void) {
	wifimodem_unsaved(&settings);
}

static_assert(MODEMPANEL_NONE == 0 && MODEMPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");

const setupflow_panel_t modem_panel = {
	.rows = MODEMPANEL_ROWS, .later = UINT32_MAX, .draw = panel_draw, .input = panel_input, .tick = panel_tick,
	.run = panel_run,
};

#else

size_t modem_record(uint8_t *buf) {
	(void)buf;
	return 0;
}

#endif
