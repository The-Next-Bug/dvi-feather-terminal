// The Z80 machine's hardware information device (port 12, machine.h; bd
// 1ls.9) and the same as rows for the screen (hwlist.h): the board and its
// hardware for HWINFO.COM, from the board header
// and what the firmware found. What the board does not have gets no
// record (0 bytes: HWINFO skips it). Cold code
// in flash (ld/): it runs only when a program asks.

#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "ay8910.h"
#include "bell.h"
#include "board.h"
#include "boardinfo.h"
#include "diskcard.h"
#include "diskio.h"
#include "drivepanel.h"
#include "extram.h"
#include "rtc.h"
#include "sdcard.h"
#include "serial.h"
#include "terminal.h"
#include "term_build.h"
#include "usbkbd.h"
#include "usbmsc.h"

#ifndef PSRAM_BANKS
#define PSRAM_BANKS 0
#endif
#ifndef VIDEO_DIAG
#define VIDEO_DIAG 0
#endif

// "GP<pin>", as text at compile time (board.h's pins are plain numbers).
#define GP(pin) "GP" BOARD_STR(pin)

static size_t cpu_record(uint8_t *buf) {
	char cpu[32], flash[40], text[80];
	boardinfo_cpu(cpu, sizeof cpu);
	boardinfo_flash(flash, sizeof flash);
	snprintf(text, sizeof text, "%s; flash %s", cpu, flash);
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "CPU", text);
}

static size_t memory_record(uint8_t *buf) {
	char text[64];
	unsigned banks = machine_banks();
	uint8_t *bank1 = machine_bank(1);
	// The PSRAM is mapped at 0x11000000, above the flash; SRAM at 0x20000000.
	bool psram = bank1 && (uintptr_t)bank1 < 0x20000000u;
	snprintf(text, sizeof text, "64 KB + %u x 48 KB banks%s", banks,
		!banks ? " (CP/M 3 needs one)" : psram ? " in PSRAM" : " in SRAM");
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "Z80 memory", text);
}

static size_t psram_record(uint8_t *buf) {
#ifdef BOARD_PSRAM_CS_PIN
	char text[64];
	if (!PSRAM_BANKS) {
		return hwinfo_record(buf, HWINFO_ST_PLANNED, "PSRAM",
			"CS1 on " GP(BOARD_PSRAM_CS_PIN) ", not used by this build");
	}
	size_t size = extram_size();
	if (!size) {
		return hwinfo_record(buf, HWINFO_ST_NOT_FOUND, "PSRAM", "none answered on CS1 (" GP(BOARD_PSRAM_CS_PIN) ")");
	}
	const drives_geometry_t *ramdisk = drives_geometry(drives_ramdisk_format());
	snprintf(text, sizeof text, "%u KB on CS1 (" GP(BOARD_PSRAM_CS_PIN) "), Z80 banks%s%s", (unsigned)(size / 1024),
		ramdisk ? ", RAM disk " : "", ramdisk ? ramdisk->short_name : "");
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "PSRAM", text);
#else
	(void)buf;
	return 0;
#endif
}

static size_t rtc_record(uint8_t *buf) {
#ifdef BOARD_HAS_RTC
	char text[HWINFO_MAX];
	const char *name = rtc_chip_name(), *tick = "", *battery = rtc_battery_low() ? ", battery low" : "";
#ifdef BOARD_RTC_SQW_PIN
	tick = rtc_ticking() ? ", 1 Hz on " GP(BOARD_RTC_SQW_PIN) : ", no 1 Hz on " GP(BOARD_RTC_SQW_PIN);
#endif
	switch (rtc_state()) {
	case RTC_OK:
		snprintf(text, sizeof text, "%s on " BOARD_RTC_PINS_TEXT "%s%s", name, tick, battery);
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Real-time clock", text);
	case RTC_NOT_SET:
		snprintf(text, sizeof text, "%s on " BOARD_RTC_PINS_TEXT "%s%s, time not set (battery?): SET-UP's C sets it",
			name, tick, battery);
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Real-time clock", text);
	default:
		snprintf(text, sizeof text, "%s on " BOARD_RTC_PINS_TEXT " did not answer", name);
		return hwinfo_record(buf, HWINFO_ST_NOT_FOUND, "Real-time clock", text);
	}
#else
	(void)buf;
	return 0;
#endif
}

static size_t video_record(uint8_t *buf) {
	char text[96];
	boardinfo_video(text, sizeof text);
	const size_t n = strlen(text);
	snprintf(text + n, sizeof text - n, ", %u x %u text + status line", screen.cols, TERM_ROWS);
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "Video", text);
}

static size_t serial_record(uint8_t *buf) {
	char text[64];
	unsigned data, stop;
	char parity;
	settings_framing(&settings, &data, &parity, &stop);
	snprintf(text, sizeof text, BOARD_UART_NAME " TX " GP(BOARD_UART_TX_PIN) " / RX " GP(BOARD_UART_RX_PIN)
		", %u %u%c%u%s", serial_baud(), data, parity, stop, cpm.on ? " (SIO2)" : "");
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "Serial port", text);
}

// The Flow control setting as the serial line uses it.
static size_t flow_record(uint8_t *buf) {
	switch (serial_flow()) {
	case SERIAL_FLOW_XONXOFF:
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Flow control", "XON/XOFF (set-up's Line tab)");
	case SERIAL_FLOW_RTSCTS:
#if !BOARD_HAS_RTSCTS
		break; // not without the pins
#elif VIDEO_DIAG
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Flow control",
			"RTS/CTS (Line tab): RTS " GP(BOARD_UART_RTS_PIN) ", CTS off for VIDEO_DIAG");
#else
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Flow control",
			"RTS/CTS (Line tab): RTS " GP(BOARD_UART_RTS_PIN) " / CTS " GP(BOARD_UART_CTS_PIN));
#endif
	case SERIAL_FLOW_NONE:
		break;
	}
	return hwinfo_record(buf, HWINFO_ST_ABSENT, "Flow control", BOARD_HAS_RTSCTS
		? "off (set-up's Line tab: RTS/CTS or XON/XOFF)" : "off (Line tab: XON/XOFF; no CTS/RTS pins)");
}

static size_t sd_record(uint8_t *buf) {
	char text[HWINFO_MAX];
	const char *info = sdcard_info();
	if (!info) {
		return hwinfo_record(buf, HWINFO_ST_ABSENT, "SD card", "no card; " BOARD_SD_PINS_TEXT);
	}
	if (cpm.on) {
		diskcard_found(text, sizeof text); // with its file system
	} else {
		snprintf(text, sizeof text, "%s", info);
	}
	const size_t n = strlen(text);
	snprintf(text + n, sizeof text - n, "; " BOARD_SD_PINS_TEXT);
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "SD card", text);
}

static size_t usb_record(uint8_t *buf) {
	char text[64];
	unsigned keyboards = usbkbd_count();
	snprintf(text, sizeof text, "native USB port, %u keyboard%s"
#ifdef BOARD_USB_VBUS_EN_PIN
		", VBUS on " GP(BOARD_USB_VBUS_EN_PIN)
#endif
		, keyboards, keyboards == 1 ? "" : "s");
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "USB host", text);
}

static size_t stick_record(uint8_t *buf) {
	char text[HWINFO_MAX];
	usbmsc_stick(text, sizeof text);
	const bool mounted = usbmsc_status().mounted;
	const size_t n = strlen(text);
	snprintf(text + n, sizeof text - n, "%s", mounted && cpm.on ? " (USB: to XLS, XPIP, XERA)" : "");
	return hwinfo_record(buf, mounted ? HWINFO_ST_PRESENT : HWINFO_ST_ABSENT, "USB stick", text);
}

static size_t led_record(uint8_t *buf) {
#ifdef PICO_DEFAULT_LED_PIN
	if (VIDEO_DIAG) {
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Status LED", GP(PICO_DEFAULT_LED_PIN) ", VIDEO_DIAG's");
	}
	return hwinfo_record(buf, HWINFO_ST_PRESENT, "Status LED", GP(PICO_DEFAULT_LED_PIN) ": disks, serial, heartbeat");
#else
	(void)buf;
	return 0;
#endif
}

static size_t bell_record(uint8_t *buf) {
#if BOARD_AUDIO_I2S
#define BELL_PINS BOARD_AUDIO_I2S_NAME " on " GP(BOARD_AUDIO_I2S_BCK_PIN) " BCK, " GP(BOARD_AUDIO_I2S_WS_PIN) \
	" WS, " GP(BOARD_AUDIO_I2S_DATA_PIN) " DATA"
	if (bell_present()) {
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Bell", BELL_PINS ": a beep on BEL");
	}
	if (!audio_fitted()) {
		return hwinfo_record(buf, HWINFO_ST_ABSENT, "Bell", BELL_PINS ": not fitted (SET-UP's Sound DAC)");
	}
	return hwinfo_record(buf, HWINFO_ST_NOT_FOUND, "Bell", BELL_PINS ": no PIO or DMA channel free");
#undef BELL_PINS
#else
	(void)buf;
	return 0;
#endif
}

// The emulated AY, heard through the bell's DAC, and its stereo layout
// (bd 1ls.18.9): none without a DAC.
static size_t sound_record(uint8_t *buf) {
#if BOARD_AUDIO_I2S
	if (bell_present()) {
		static const char *const layouts[] = {"mono", "ABC stereo", "ACB stereo"};
		uint8_t reg = audio_ay_read(AY_STEREO_REG);
		unsigned in_use = (reg >> 4 & 3) - 1u;
		char text[HWINFO_MAX];
		snprintf(text, sizeof text, "AY-3-8910 (emulated, 1.8432 MHz) on ports D8h/D0h, 32 kHz; %s (%s)",
			layouts[in_use < 3 ? in_use : 0], reg & 3 ? "the program's" : "SET-UP's");
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Sound chip", text);
	}
	if (!audio_fitted()) {
		return hwinfo_record(buf, HWINFO_ST_ABSENT, "Sound chip", "AY-3-8910: the DAC is not fitted (SET-UP)");
	}
	return hwinfo_record(buf, HWINFO_ST_NOT_FOUND, "Sound chip", "AY-3-8910: the DAC is not set up");
#else
	(void)buf;
	return 0;
#endif
}

static size_t drives_record(uint8_t *buf) {
	char text[HWINFO_MAX];
	drivepanel_drives_text(text, sizeof text);
	bool any = false;
	for (unsigned d = 0; d < DRIVES; ++d) {
		any |= drives_name(d) != NULL;
	}
	return hwinfo_record(buf, any ? HWINFO_ST_PRESENT : HWINFO_ST_ABSENT, "Disk drives", text);
}

size_t cpm_hwinfo(uint8_t item, uint8_t *buf) {
	switch (item) {
	case HWINFO_FIRMWARE:
		return hwinfo_text(buf, "DVI Feather Terminal " TERM_BUILD_ID " (" TERM_BUILD_DATE ")");
	case HWINFO_BOARD:
		return hwinfo_text(buf, PICO_BOARD);
	case HWINFO_CPU:
		return cpu_record(buf);
	case HWINFO_MEMORY:
		return memory_record(buf);
	case HWINFO_PSRAM:
		return psram_record(buf);
	case HWINFO_VIDEO:
		return video_record(buf);
	case HWINFO_SERIAL:
		return serial_record(buf);
	case HWINFO_FLOW_CONTROL:
		return flow_record(buf);
	case HWINFO_SD_CARD:
		return sd_record(buf);
	case HWINFO_USB_HOST:
		return usb_record(buf);
	case HWINFO_USB_STICK:
		return stick_record(buf);
	case HWINFO_LED:
		return led_record(buf);
	case HWINFO_DRIVES:
		return drives_record(buf);
	case HWINFO_SOUND:
		return sound_record(buf);
	case HWINFO_PRINTER:
		return printer_record(buf);
	case HWINFO_MODEM:
		return modem_record(buf);
	case HWINFO_RTC:
		return rtc_record(buf);
	case HWINFO_BELL:
		return bell_record(buf);
	default:
		return 0;
	}
}

// The same records as rows; what only the Z80 machine has is left out
// without it.
bool hardware_row(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	static const uint8_t items[] = {HWINFO_CPU, HWINFO_PSRAM, HWINFO_VIDEO, HWINFO_RTC, HWINFO_SERIAL,
		HWINFO_FLOW_CONTROL, HWINFO_MODEM, HWINFO_USB_HOST /* as devices */, HWINFO_USB_STICK, HWINFO_BELL, HWINFO_SD_CARD,
		// the machine's
		HWINFO_MEMORY, HWINFO_SOUND, HWINFO_PRINTER, HWINFO_DRIVES};
	if (i == 0) {
		strcpy(name, "Board");
		strcpy(text, PICO_BOARD);
		return true;
	}
	if (i > sizeof items || (!cpm.on && items[i - 1] == HWINFO_MEMORY)) {
		return false;
	}
	if (items[i - 1] == HWINFO_USB_HOST) {
		strcpy(name, "USB devices");
		usbmsc_devices(text, HWLIST_TEXT_MAX);
		return true;
	}
	static uint8_t buf[HWINFO_MAX]; // status, name, text
	if (cpm_hwinfo(items[i - 1], buf)) {
		const char *found = (const char *)buf + 1;
		snprintf(name, HWLIST_NAME_MAX + 1, "%.*s", HWLIST_NAME_MAX, found);
		snprintf(text, HWLIST_TEXT_MAX, "%s", found + strlen(found) + 1);
	}
	return true;
}

// Terminal mode has not looked at the card yet, or another is in by now.
void hardware_look(void) {
	if (!cpm.on) {
		disk_initialize(0);
	}
}
