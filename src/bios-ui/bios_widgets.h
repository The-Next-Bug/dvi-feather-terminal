#ifndef BIOS_WIDGETS_H
#define BIOS_WIDGETS_H

// The platform's widgets (bd o62.1, o62.2; docs/agents/setup-ui.md): one for each piece of the board's hardware, which a firmware lists in
// its bios_config_t or leaves out, and never makes a copy of its own.

#include "bios.h"
#include "settings.h"

// Main: the firmware running, its version and board (bios_board_t's
// firmware). Nothing to change.
extern const bios_widget_t bios_main_widget;

// Display (bd o62.2.1): the video mode (applied, then kept on a key), Colors,
// Palette, Blank after, the Status line (shown, hidden, or a debug line where
// the board has one). The board's for every firmware: the settings store's
// DISPLAY section (machine_tag.h), its keys below. bios_display is the values
// in use; the firmware fills it at start (the store, bd o62.7).
typedef struct {
	uint8_t display;     // SETTINGS_DISPLAY_* (settings.h)
	uint8_t colors;      // PALETTE_HUE_*
	uint8_t palette;     // 1: mono
	uint8_t blank_after; // minutes; 0: never
	uint8_t status_line; // settings_t's: 1 shown; 0 hidden; SETTINGS_STATUS_DEBUG(_USB, _SERIAL) a debug line
} bios_display_t;
#define BIOS_DISPLAY_MODE 0x01
#define BIOS_DISPLAY_COLORS 0x02
#define BIOS_DISPLAY_PALETTE 0x03
#define BIOS_DISPLAY_BLANK 0x04
#define BIOS_DISPLAY_STATUS 0x05
extern bios_display_t bios_display;
void bios_display_defaults(bios_display_t *d);
extern const bios_widget_t bios_display_widget;

// Clock (bd o62.2.2), on the Clock & Sound tab: the Date and Time, set at
// once (the board's, never stored: Esc does not undo them), the chip keeping
// them, and the status line's clock, the board's for every firmware: the
// store's CLOCK section. Left out where the board keeps no time
// (bios_board_t's time). bios_time_widget is the Main tab's Date and Time.
typedef struct {
	uint8_t clock;   // SETTINGS_CLOCK_*: 24 h, 12 h, off
	uint8_t seconds; // 1: with the seconds
	uint8_t date;    // SETTINGS_DATE_*: the date before the time, or none
} bios_clock_t;
#define BIOS_CLOCK_CLOCK 0x01
#define BIOS_CLOCK_SECONDS 0x02
#define BIOS_CLOCK_DATE 0x03
extern bios_clock_t bios_clock;
void bios_clock_defaults(bios_clock_t *c);
extern const bios_widget_t bios_clock_widget;
extern const bios_widget_t bios_time_widget;

// Sound (bd o62.2.3), on the Clock & Sound tab: the bell's and the sound
// chip's levels, the DAC fitted, the chip's stereo, heard at once; the
// board's for every firmware: the store's SOUND section. Left out on a board
// without a DAC (bios_board_t's dac).
typedef struct {
	uint8_t bell;   // 0 (off) to SETTINGS_BELL_MAX
	uint8_t chip;   // the AY-3-8910's: 0 (off) to SETTINGS_SOUND_MAX
	uint8_t dac;    // 1: the board's DAC is fitted; 0: no sound at all
	uint8_t stereo; // SETTINGS_STEREO_*
} bios_sound_t;
#define BIOS_SOUND_BELL 0x01
#define BIOS_SOUND_CHIP 0x02
#define BIOS_SOUND_DAC 0x03
#define BIOS_SOUND_STEREO 0x04
extern bios_sound_t bios_sound;
void bios_sound_defaults(bios_sound_t *s);
extern const bios_widget_t bios_sound_widget;

// Line (bd o62.3; docs/agents/setup-ui.md), on its tab: the serial line
// as one chain, the board's for every firmware: the store's LINE section.
//
//   Mode            a plain serial port, or a Zimodem on it, which dials out
//                   and prints (the line_modes[] table: what each gives)
//   Modem           (the modem's mode) bare on the port's pins, or the
//                   board's managed one (WIFI_MODEM boards; else fixed at
//                   bare, saying why)
//   Baud, Framing, Flow  the line; fixed at Modem rate's, 8N1 RTS/CTS under the
//                   managed modem; RTS/CTS offered only where the board has
//                   the pins
//   Network         (the managed modem) a sub-pane: Network, Password,
//                   Addressing and the four static addresses (WIFI_MODEM
//                   builds only, else not in the struct and not stored), the
//                   modem's state, Join, Reset, Defaults, its firmware's
//                   update (bios_board_t's modem hooks)
//   Use             the machine's uses (bios_config_t.line) the mode gives;
//                   kept in the machine's section (BIOS_MACHINE)
//   What it sees    the use's text
//   Printer rows    IPP sends, Job ends after, Target, the last job: in the
//                   modem's mode, for a use that prints
// Mode and Modem restart the board when saved.
typedef struct {
	uint8_t mode;     // SETTINGS_LINE_* (settings.h)
	uint8_t baud;     // settings_t's: baud_rates' index
	uint8_t framing;  // settings_t's
	uint8_t flow;     // SETTINGS_FLOW_*
	uint8_t modem;    // SETTINGS_LINE_MODEM_*
	uint8_t printer_text; // IPP: 1 text (AT+PRINTA), 0 raw (AT+PRINTR)
	uint8_t printer_idle; // seconds without a byte that end a job
	char printer_target[SETTINGS_TARGET_MAX + 1]; // host:port/path
#if WIFI_MODEM
	// The managed modem's network: only builds with it keep it (a build
	// without drops the keys when it saves, as settings_t has them).
	char ssid[SETTINGS_SSID_MAX + 1];
	char password[SETTINGS_PASSWORD_MAX + 1];
	uint8_t modem_baud; // settings_t's: 921600 or faster
	uint8_t addressing; // SETTINGS_ADDRESSING_*
	uint8_t address[SETTINGS_ADDRESSES][4]; // SETTINGS_ADDR_*: static's, kept under DHCP too
#endif
	// Not in the LINE section: the machine's, under its own key
	// (bios_line_uses_t.key); here as the Use row edits it with the rest.
	uint8_t use; // in the machine's list
} bios_serial_t;
#define BIOS_LINE_MODE 0x01
#define BIOS_LINE_BAUD 0x02
#define BIOS_LINE_FRAMING 0x03
#define BIOS_LINE_FLOW 0x04
#define BIOS_LINE_MODEM 0x05
#define BIOS_LINE_MODEM_BAUD 0x06 // the managed modem's (bd 878; WIFI_MODEM builds)
#define BIOS_LINE_IPP_SENDS 0x10
#define BIOS_LINE_JOB_IDLE 0x11
#define BIOS_LINE_TARGET 0x12
// The managed modem's network (bd o62.3.2; WIFI_MODEM builds).
#define BIOS_LINE_SSID 0x20
#define BIOS_LINE_PASSWORD 0x21
#define BIOS_LINE_ADDRESSING 0x22
#define BIOS_LINE_IP 0x23 // then the subnet mask, gateway, DNS server: 0x23 + SETTINGS_ADDR_*
#define BIOS_LINE_MASK 0x24
#define BIOS_LINE_GATEWAY 0x25
#define BIOS_LINE_DNS 0x26
extern bios_serial_t bios_serial;
void bios_serial_defaults(bios_serial_t *s);
extern const bios_widget_t bios_line_widget;

// What a line mode gives a use (line_use_t.needs).
#define LINE_BYTES 0x01 // bytes in and out
#define LINE_DIAL 0x02  // dialing out: AT commands, telnet, SSH
#define LINE_PRINT 0x04 // printing: Zimodem's AT+PRINT

// One of the machine's ways of putting a device on the line.
typedef struct {
	const char *name; // the Use row's: "RS-232 (ports E8h-EBh)"
	const char *sees; // what the machine sees, shown under it
	uint8_t needs;    // LINE_*: what the mode must give
	// Rows of the machine's own for this use (the terminal's call, o62.5): a
	// widget on the Line tab, listed in the config after the Line widget,
	// whose present is bios_line_own_shown's; NULL: none.
	const bios_widget_t *own;
} line_use_t;

struct bios_line_uses {
	const line_use_t *uses; // the Use row's values are their indices
	uint8_t n;              // at most BIOS_CHOICES_MAX
	uint16_t key;           // the use's key in the machine's section
};

// For a use's own widget's present: whether own is the chosen use's, and
// the mode gives that use.
bool bios_line_own_shown(const bios_t *b, const bios_widget_t *own);
// Whether the line's mode, as set-up has it (edited, saved or not), gives
// what (LINE_*): a use's own rows that need more than the use (the
// terminal's call, LINE_DIAL).
bool bios_line_gives(uint8_t what);

// Diagnostics (bd o62.2.4), on its tab: the USB log; the board's for every
// firmware: the store's DIAG section.
typedef struct {
	uint8_t usb_log; // SETTINGS_USB_LOG_*
} bios_diag_t;
// 0x01 was the status line's debug, now Display's Status line: not used again.
#define BIOS_DIAG_USB_LOG 0x02
extern bios_diag_t bios_diag;
void bios_diag_defaults(bios_diag_t *g);
extern const bios_widget_t bios_diag_widget;

// Hardware (bd o62.2.5): the hardware found (bios_board_t's hardware rows,
// as hwlist.h's) in a sub-pane of the Diagnostics tab, read only; and
// bios_summary_widget, a few of them on the Main tab (CPU, flash, PSRAM, the
// card, the RTC, USB). Nothing stored.
extern const bios_widget_t bios_hardware_widget;
extern const bios_widget_t bios_summary_widget;

// Firmware, on the Exit tab: the update (fwflow.h) as a sub-pane. Shown
// where the board has one (bios_board_t's update).
extern const bios_widget_t bios_firmware_widget;

// Every platform widget, for a firmware's bios_config_t: list them all, so a
// widget added here comes to every firmware, and none drops another's section
// on save (a widget whose hardware is missing is left out of the screen, its
// values still kept). The Storage widget (src/ui/w_storage.h) and the
// machine's own come after.
#define BIOS_PLATFORM_WIDGETS \
	&bios_main_widget, &bios_time_widget, &bios_summary_widget, &bios_display_widget, &bios_clock_widget, \
	&bios_sound_widget, &bios_diag_widget, &bios_hardware_widget, &bios_firmware_widget

#endif
