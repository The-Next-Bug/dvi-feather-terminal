// The WiFi modem in the terminal (bd xir.17): the board's (src/system's
// wifimodem.c, which the TRS-80 shares) started from power-on in WiFi modem
// mode (set-up's Line tab, WIFI_MODEM builds) and its HWINFO record; set-up's
// Line tab works it through the board's hooks (src/system/bios_board.c).
// While it is busy the line is its own: the terminal,
// CP/M's SIO2, the printer and keys leave it alone (modem_glue_busy). Cold:
// in flash (ld/).

#include "terminal.h"

#include <stdio.h>

#include "board.h"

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
		snprintf(text, sizeof text, "%s: off, the line is not the managed modem's (set-up's Line tab); " MODEM_LINES,
			chip);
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
		snprintf(text, sizeof text, "%s, Zimodem %s, no network (set-up's Line tab: WiFi network); " MODEM_LINES, chip,
			version);
		break;
	default:
		st = HWINFO_ST_NOT_FOUND;
		snprintf(text, sizeof text, "%s did not answer (set-up's Line tab, WiFi network: Reset the modem); " MODEM_LINES,
			chip);
		break;
	}
	return hwinfo_record(buf, st, "WiFi modem", text);
}

#else

size_t modem_record(uint8_t *buf) {
	(void)buf;
	return 0;
}

#endif
