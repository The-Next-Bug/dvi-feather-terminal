#ifndef SETTINGS_H
#define SETTINGS_H

// The settings every firmware reads (settings_t), their choices and the
// rules between them. Portable C (no pico-sdk), host-tested.
//
// settings_t is the runtime view, never stored as it is: system_start fills
// it from the settings store (settings_store.h; bios_store_to_settings), every
// firmware's widgets keeping it in step. Releases up to v0.20.3 kept it in a
// record of their own, which nothing reads any more (bd o62.12.4): their
// settings are not carried over.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef WIFI_MODEM
#define WIFI_MODEM 0
#endif
#define SETTINGS_TARGET_MAX 63   // the printer's target (= PRINTJOB_TARGET_MAX)
#define SETTINGS_TYPE_MAX 40     // telnet's terminal type override (= TELNET_TYPE_MAX)
#define SETTINGS_HOST_MAX 63     // telnet's host[:port]
#define SETTINGS_SSID_MAX 32     // a WiFi network's name
#define SETTINGS_PASSWORD_MAX 63 // a WPA2 passphrase
#define SETTINGS_SSH_USER_MAX 32
#define SETTINGS_SSH_PASSWORD_MAX 63
#define SETTINGS_ADDRESSES 4     // the WiFi modem's static addresses: SETTINGS_ADDR_*

// One byte per setting up to printer_target, each the place of its entry in
// settings_fields (settings_field: by offsetof), then the texts.
typedef struct {
	uint8_t columns;    // power-on width: 80 or 132
	uint8_t backspace;  // what Backspace sends at power-on/RIS: 0x7f DEL or 0x08 BS (default: CP/M wants it)
	uint8_t local_echo; // 1: keys typed are also shown on the terminal
	uint8_t baud;       // index: see settings_baud_rate
	uint8_t framing;    // index: see settings_framing
	uint8_t newline;    // LNM at power-on/RIS: 1 on
	uint8_t colors;    // hue: PALETTE_HUE_* (palette.h)
	uint8_t palette;    // 1: mono, every color a level of the hue (palette.h)
	uint8_t mode;       // SETTINGS_MODE_*: what the screen and keyboard are for
	uint8_t status_line; // 1: shown; 0: row 24 left blank (the text area stays 24 rows);
	                     // SETTINGS_STATUS_DEBUG(_USB, _SERIAL): video and main-loop timing (USB events, serial counts) instead
	uint8_t blank_after; // minutes without a key before the screen blanks; 0: never (blank.h)
	// term_type's values skip 1 (the retired 80 columns layout's place):
	// the settings store keeps them, so none is reused.
	uint8_t term_type; // SETTINGS_TERM_*: the personality and mode at power-on/RIS
	// The status line's clock (set-up's Clock & Sound tab):
	uint8_t clock;         // SETTINGS_CLOCK_*: 24-hour, 12-hour, or off
	uint8_t clock_seconds; // 1: with the seconds
	uint8_t clock_date;    // SETTINGS_DATE_*: the date before the time, or none
	uint8_t bell;          // 0 (SETTINGS_BELL_OFF) to SETTINGS_BELL_MAX: the bell's level (bell.c)
	uint8_t usb_log;       // SETTINGS_USB_LOG_*: the USB host's log kept in USBLOG.TXT on the SD card
	// The sound (the same tab, with Bell; bd 1ls.18.5):
	uint8_t sound_level;   // 0 (off) to SETTINGS_SOUND_MAX: the AY-3-8910's level (audio.c)
	uint8_t sound_dac;     // 1: the board's DAC is fitted; 0: no sound at all, no AY on the ports
	uint8_t sound_stereo;  // SETTINGS_STEREO_*: the AY's channels left and right (bd 1ls.18.9)
	uint8_t flow;          // SETTINGS_FLOW_*: flow control on the serial line (bd dmt.27)
	uint8_t display;       // SETTINGS_DISPLAY_*: the DVI mode (bd cpx.6)
	// The printer on TTY2 (set-up's Line tab, bd wt6.4; printjob.h):
	uint8_t printer;       // SETTINGS_PRINTER_*: off (TTY2 a serial port) or IPP
	uint8_t printer_text;  // IPP: 1 text (AT+PRINTA), 0 raw (AT+PRINTR)
	uint8_t printer_idle;  // seconds without a byte that end a job
	uint8_t telnet;        // SETTINGS_TELNET_*: telnet for the host's bytes (set-up's Line tab, bd xir.10)
	uint8_t port;          // SETTINGS_PORT_*: the terminal UART as a serial port or the WiFi modem (bd xir.17.3)
	uint8_t charset;       // SETTINGS_CHARSET_*: the host's bytes from 0x80 as UTF-8 or Latin-1 (bd cvc)
	uint8_t cpu_speed;     // MHz of the Z80 machine (CP/M mode), or SETTINGS_SPEED_FREE (bd c0e.7)
	// New one-byte settings go above this line (with their settings_fields
	// entry). The texts:
	char printer_target[SETTINGS_TARGET_MAX + 1]; // host:port/path, NUL-padded
	char telnet_type[SETTINGS_TYPE_MAX + 1];      // TTYPE's name; empty: the Terminal type's
	char telnet_host[SETTINGS_HOST_MAX + 1];      // the last host dialed (F11), host[:port]
#if WIFI_MODEM
	char wifi_ssid[SETTINGS_SSID_MAX + 1];        // the WiFi modem's network
	char wifi_password[SETTINGS_PASSWORD_MAX + 1]; // its passphrase, plain text
	char ssh_user[SETTINGS_SSH_USER_MAX + 1];     // the call's SSH login
	char ssh_password[SETTINGS_SSH_PASSWORD_MAX + 1]; // its password, plain text
	uint8_t wifi_addressing; // SETTINGS_ADDRESSING_*: the modem's address from DHCP or static
	uint8_t wifi_address[SETTINGS_ADDRESSES][4]; // static: SETTINGS_ADDR_* (kept under DHCP too)
#endif
	// The set-up frame's Line widget's (bd o62.3.1; bios_store.h's
	// BIOS_MOVED_LINE). After the texts, so no settings_fields entry lands
	// on them.
	uint8_t line_mode;  // SETTINGS_LINE_*: what is on the line
	uint8_t modem_baud; // the managed modem's rate: an index as baud's, 921600 or faster
} settings_t;

// The line's mode (settings_t.line_mode, the Line widget's Mode): a plain
// serial port, or a Zimodem on it, which dials out and prints. Later modes
// take new values, never reusing one.
#define SETTINGS_LINE_SERIAL 0
#define SETTINGS_LINE_MODEM 1
// The Zimodem's kind (the Line widget's Modem): wired to the serial port's pins only, or
// the board's own, which the firmware starts and flashes (WIFI_MODEM boards):
// port is SETTINGS_PORT_WIFI exactly then.
#define SETTINGS_LINE_MODEM_BARE 0
#define SETTINGS_LINE_MODEM_MANAGED 1

// The WiFi modem's addressing (bd xir.17.8) and the static addresses, in
// settings_t's wifi_address.
#define SETTINGS_ADDRESSING_DHCP 0
#define SETTINGS_ADDRESSING_STATIC 1
#define SETTINGS_ADDR_IP 0
#define SETTINGS_ADDR_MASK 1
#define SETTINGS_ADDR_GATEWAY 2
#define SETTINGS_ADDR_DNS 3

// Telnet (telnet.h's telnet_mode_t, same values): off, once the host sends
// a command, or always.
#define SETTINGS_TELNET_OFF 0
#define SETTINGS_TELNET_AUTO 1
#define SETTINGS_TELNET_ON 2

// What the call window dials (bd xir.17.12): ATD"host" (telnet, or any
// TCP service), or ATDS"user:password@host" (SSH: the XH-C3F's Zimodem
// only; WIFI_MODEM builds, which keep the login).
#define SETTINGS_PROTO_TELNET 0
#define SETTINGS_PROTO_SSH 1

// The terminal UART (bd xir.17.3): a plain serial port, or the board's WiFi
// modem (WIFI_MODEM builds only; elsewhere the field is kept but has no
// effect): the line then runs at modem_baud's rate, 8N1, with RTS/CTS,
// whatever Baud rate, Data/parity/stop and Flow control say. A change
// reboots.
#define SETTINGS_PORT_SERIAL 0
#define SETTINGS_PORT_WIFI 1

// The host's bytes from 0x80 (bd cvc): UTF-8, or Latin-1 as before. UTF-8
// only for the VT100 in terminal mode (settings_utf8).
#define SETTINGS_CHARSET_LATIN1 0
#define SETTINGS_CHARSET_UTF8 1
// The managed modem's rate by default, and the one it goes back to when a
// faster one fails; = BOARD_MODEM_BAUD (system.c checks it).
#define SETTINGS_MODEM_BAUD 921600

// The printer (settings_t.printer; printjob.h's PRINTJOB_* values).
#define SETTINGS_PRINTER_OFF 0
#define SETTINGS_PRINTER_IPP 1
// 2 was raw TCP (JetDirect), dropped: never reused.
#define SETTINGS_PRINTER_IDLE_DEFAULT 30

#define SETTINGS_MODE_TERMINAL 0 // a serial terminal on UART0
#define SETTINGS_MODE_CPM 1      // the console of the Z80 CP/M machine (machine.h)

// The Z80's speed: as fast as it goes, or held to that many MHz
// (machine_set_speed).
#define SETTINGS_SPEED_FREE 0

#define SETTINGS_TERM_VT100 0 // VT100, ANSI mode
#define SETTINGS_TERM_VT52 2  // VT100 in VT52 mode (DECANM reset)
#define SETTINGS_TERM_ADM3A 3 // Lear Siegler ADM-3A (80 columns)

#define SETTINGS_STATUS_DEBUG 2 // status_line: core 1 timing, late lines, frame rate, main-loop time
#define SETTINGS_STATUS_DEBUG_USB 3 // status_line: the USB host's last events (usbkbd_log)
#define SETTINGS_STATUS_DEBUG_SERIAL 4 // status_line: the serial line's rates, buffer, holds, errors (bd xir.4)

#define SETTINGS_CLOCK_24H 24
#define SETTINGS_CLOCK_12H 12
#define SETTINGS_CLOCK_OFF 0

#define SETTINGS_DATE_NONE 0
#define SETTINGS_DATE_ISO 1   // 2026-10-22
#define SETTINGS_DATE_SHORT 2 // Thu 22 Oct

// The bell's level, 2 dB a step (bell.c).
#define SETTINGS_BELL_OFF 0
#define SETTINGS_BELL_DEFAULT 3 // safe in headphones
#define SETTINGS_BELL_MAX 10

#define SETTINGS_SOUND_DEFAULT 7
#define SETTINGS_SOUND_MAX 10

// The AY's layout, ay8910.h's AY_STEREO_* (a program can pick another
// through MACHINE_AY_STEREO). Mono by default: A and C each in one ear
// only tires on headphones.
#define SETTINGS_STEREO_MONO 0
#define SETTINGS_STEREO_ABC 1 // A left, B center, C right
#define SETTINGS_STEREO_ACB 2 // A left, C center, B right

// Flow control on the terminal UART (serial.c). RTS/CTS needs the board's
// CTS and RTS pins (SET-UP does not offer it without them); XON/XOFF takes
// ^Q and ^S out of the received bytes.
#define SETTINGS_FLOW_NONE 0
#define SETTINGS_FLOW_RTSCTS 1
#define SETTINGS_FLOW_XONXOFF 2

// The DVI mode (video.c, hstx_dvi.c). Set-up's Display widget changes it at
// once and keeps it only once a key was pressed in it (displayask.h). The
// default is the build's DVI_MODE (SETTINGS_DISPLAY_DEFAULT): 800x600, as
// 1024x600 disturbs 2.4 GHz WiFi (user, 2026-12-15, bd n0u).
#define SETTINGS_DISPLAY_800 0  // 800x600
#define SETTINGS_DISPLAY_1024 1 // 1024x600
// 2 is never a mode (the old records' "no change waiting").
// PC and video modes, 80 columns only (bd c0e.5.5):
#define SETTINGS_DISPLAY_640X480 3 // 60 Hz
#define SETTINGS_DISPLAY_720X400 4 // 70 Hz
#define SETTINGS_DISPLAY_720X480 5 // 59.94 Hz (480p)
#define SETTINGS_DISPLAY_720X576 6 // 50 Hz (576p)
#ifndef SETTINGS_DISPLAY_DEFAULT
#define SETTINGS_DISPLAY_DEFAULT SETTINGS_DISPLAY_800
#endif

// A SETTINGS_DISPLAY_* mode's name, as SET-UP shows it: "1024x600".
const char *settings_display_name(uint8_t display);

// Whether the mode has room for 80 columns only.
static inline bool settings_display_only_80(uint8_t display) {
	return display >= SETTINGS_DISPLAY_640X480;
}

#define SETTINGS_USB_LOG_OFF 0
#define SETTINGS_USB_LOG_SD 1 // appended to the SD card's USBLOG.TXT (src/system/usblog.c)

// The one-byte settings, in settings_t order: the values and their names of
// those shown by name outside a widget's own row, as set-up shows a fixed
// row's value in use (settings_field_fixed) and a Display mode's name. The
// others are empty (n_choices 0): the set-up frame's widgets have the lists,
// some of them from the SETTINGS_CHOICES_* below.
#define SETTINGS_FIELDS 29
#define SETTINGS_MAX_CHOICES 18

// Choice lists of the set-up frame's widgets (the terminal's,
// apps/terminal/terminal_bios.c, and the Line's): count, values, labels, for
// a bios_choice_t and, where it has the setting, settings_fields[], so the
// two cannot drift apart.
#define SETTINGS_CHOICES_COLUMNS 2, {80, 132}, {"80", "132"}
#define SETTINGS_CHOICES_BACKSPACE 2, {0x7f, 0x08}, {"DEL", "BS"}
#define SETTINGS_CHOICES_OFF_ON 2, {0, 1}, {"off", "on"}
#define SETTINGS_CHOICES_MODE 2, {SETTINGS_MODE_TERMINAL, SETTINGS_MODE_CPM}, {"terminal", "CP/M machine"}
#define SETTINGS_CHOICES_TERM_TYPE 3, {SETTINGS_TERM_VT100, SETTINGS_TERM_VT52, SETTINGS_TERM_ADM3A}, \
	{"VT100", "VT52", "ADM-3A"}
#define SETTINGS_CHOICES_CHARSET 2, {SETTINGS_CHARSET_UTF8, SETTINGS_CHARSET_LATIN1}, {"UTF-8", "Latin-1"}
// The line's (the Line widget's too): Baud rate by rate, the stored values
// baud_rates' indices (74880 and those over 921600 appended later); Data/parity/stop; Flow control;
// the printer's IPP sends and Job ends after.
#define SETTINGS_CHOICES_BAUD 18, {0, 1, 2, 3, 4, 5, 6, 7, 12, 8, 9, 10, 11, 13, 14, 15, 16, 17}, \
	{"300", "1200", "2400", "4800", "9600", "19200", "38400", "57600", "74880", "115200", "230400", "460800", \
		"921600", "1000000", "1500000", "2000000", "3000000", "4000000"}
// The managed modem's, of the same indices.
#define SETTINGS_CHOICES_MODEM_BAUD 6, {11, 13, 14, 15, 16, 17}, \
	{"921600", "1000000", "1500000", "2000000", "3000000", "4000000"}
#define SETTINGS_MODEM_BAUD_DEFAULT 11 // SETTINGS_MODEM_BAUD
#define SETTINGS_CHOICES_FRAMING 8, {0, 1, 2, 3, 4, 5, 6, 7}, {"8N1", "8E1", "8O1", "8N2", "7E1", "7O1", "7N1", "7N2"}
#define SETTINGS_CHOICES_FLOW 3, {SETTINGS_FLOW_NONE, SETTINGS_FLOW_RTSCTS, SETTINGS_FLOW_XONXOFF}, \
	{"none", "RTS/CTS", "XON/XOFF"}
#define SETTINGS_CHOICES_IPP_SENDS 2, {1, 0}, {"text (AT+PRINTA)", "raw (AT+PRINTR)"}
#define SETTINGS_CHOICES_JOB_IDLE 5, {5, 10, 30, 60, 120}, \
	{"5 s idle", "10 s idle", "30 s idle", "60 s idle", "120 s idle"}
#define SETTINGS_BAUD_DEFAULT 8 // 115200
#define SETTINGS_CHOICES_SPEED 8, {SETTINGS_SPEED_FREE, 2, 4, 6, 8, 10, 12, 15}, \
	{"free running", "2 MHz", "4 MHz", "6 MHz", "8 MHz", "10 MHz", "12 MHz", "15 MHz"}

typedef struct {
	uint8_t n_choices;
	uint8_t values[SETTINGS_MAX_CHOICES];
	const char *labels[SETTINGS_MAX_CHOICES];
} settings_field_t;

// What a field shows for value: "" for none of its choices.
const char *settings_field_label(const settings_field_t *f, uint8_t value);

extern const settings_field_t settings_fields[SETTINGS_FIELDS];

// A field's value in s (i < SETTINGS_FIELDS).
static inline uint8_t *settings_field(settings_t *s, unsigned i) {
	return (uint8_t *)s + i;
}

unsigned settings_baud_rate(const settings_t *s);

// Set the printer's target (cut at SETTINGS_TARGET_MAX, anything but
// printable ASCII dropped), NUL-padded so settings compare with memcmp.
void settings_set_target(settings_t *s, const char *target);

// Likewise telnet's terminal type and host (no spaces in either).
void settings_set_telnet_type(settings_t *s, const char *type);
void settings_set_telnet_host(settings_t *s, const char *host);

#if WIFI_MODEM
// The WiFi network (spaces allowed, printable ASCII only).
void settings_set_wifi_ssid(settings_t *s, const char *ssid);
void settings_set_wifi_password(settings_t *s, const char *password);
// The SSH login: the user (no spaces), the password (spaces allowed).
void settings_set_ssh_user(settings_t *s, const char *user);
void settings_set_ssh_password(settings_t *s, const char *password);
// Whether the WiFi modem has a static address (wifi_addressing).
bool settings_static_ip(const settings_t *s);
#endif

// The width in use: the Columns setting, but 80 for the ADM-3A and in the
// Display modes with no room for more.
unsigned settings_columns(const settings_t *s);

// Whether the terminal UART is the WiFi modem (Port, in a WIFI_MODEM build).
bool settings_wifi(const settings_t *s);

// Whether the host's bytes are UTF-8: Character set UTF-8, for the VT100
// in terminal mode (CP/M programs and the VT52 and ADM-3A send 8-bit or
// 7-bit bytes; SET-UP shows the field fixed at Latin-1 there).
bool settings_utf8(const settings_t *s);

// The flow control in use (SETTINGS_FLOW_*): RTS/CTS for the WiFi modem,
// else the Flow control setting.
unsigned settings_flow(const settings_t *s);

// s, in place, with the values in use for the terminal's rows other settings
// decide (Columns under the ADM-3A, Character set): what set-up shows on a
// fixed row. In place: no second settings_t on the stack (set-up's drawing).
void settings_use(settings_t *s);

// Why field i is decided by the other settings and has no effect as it is
// (Columns under the ADM-3A: "ADM-3A", or in a Display mode with room for
// 80 only: its name; Character set but for the VT100 in terminal mode; the
// Z80's speed in terminal mode), or NULL when it can be changed. Set-up skips
// such a row and shows the value in use; the stored value is kept for when it
// counts again. The Line widget fixes its own rows.
const char *settings_field_fixed(const settings_t *s, unsigned i);

// Data bits (7 or 8), parity ('N', 'E' or 'O') and stop bits (1 or 2).
void settings_framing(const settings_t *s, unsigned *data_bits, char *parity, unsigned *stop_bits);

// What the Colors and Palette settings give besides the palette table
// (palette_build(table, s->colors, s->palette)): the status line's palette
// indices (in color: bold text on blue, or with a phosphor's hue on a dark
// shade of it; in mono the text colors reversed) and the logo's hue.
typedef struct {
	uint8_t status_fg, status_bg; // palette indices: the status line and set-up's bars
	uint8_t logo_fg;              // RGB222 text color, for splash_tint
} settings_colors_t;

settings_colors_t settings_colors(const settings_t *s);
// The same from the two values (the Display widget's).
settings_colors_t settings_colors_of(uint8_t colors, uint8_t palette);

void settings_defaults(settings_t *s);

#endif
