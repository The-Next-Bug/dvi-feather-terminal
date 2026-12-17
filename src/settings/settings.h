#ifndef SETTINGS_H
#define SETTINGS_H

// Settings kept in flash across power cycles (SET-UP). Portable C (no
// pico-sdk), host-tested; nvflash.c does the flash access.
//
// Two flash sectors are used in turn: each save erases the sector that does
// not hold the newest valid record and programs one record (two flash
// pages, bd xir.17.1) at its start. Power lost during a save leaves the other sector's record,
// so the previous settings stand.
//
// Record (little-endian): magic "DVTS", version, payload length, 2 reserved,
// sequence number (u32), CRC-32 of bytes 0-11 and the payload, payload. The
// payload is one byte per setting in the order of settings_t; settings are
// only appended, so an older record just lacks the newer ones (they keep
// their defaults). The version changes only if the layout ever has to.
//
// Text settings (the printer's target, bd wt6.4) are in a block of their own
// at the page's end (SETTINGS_TEXT_OFFSET): 'T', the length, CRC-32 of the
// text, the text (printable ASCII). Firmware from before it never reads
// there, and its records leave it erased (0xFF): no block, the default.
// The telnet texts (bd xir.10) are a second block just before it
// (SETTINGS_TEXT2_OFFSET): 'U', the length, CRC-32, the terminal type, a
// NUL, the host.
//
// The record was one 256-byte page until bd xir.17.1; with the WiFi modem
// mode (WIFI_MODEM builds) it is two, and
// the first (SETTINGS_PAGE0_SIZE) keeps that layout byte for byte, so older
// firmware still reads the record it finds (only its page 0). The second
// page holds the WiFi network (SETTINGS_NET_OFFSET): 'N', the length,
// CRC-32, then NUL-separated texts: the SSID, the password, the SSH user
// and password (bd xir.17.12); parts added
// later go after them, and a block without them leaves them empty. The
// page ends with the address block (SETTINGS_ADDR_OFFSET, bd xir.17.8):
// 'A', CRC-32 of the rest, DHCP or static, then the static address, mask,
// gateway and DNS server, 4 bytes each; without one, DHCP. A save
// by older firmware programs page 0 only, so page 1 reads erased: no
// network, nothing else lost.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "record.h"

#ifndef WIFI_MODEM
#define WIFI_MODEM 0
#endif
#define SETTINGS_PAGE0_SIZE 256 // the one-page record's layout: header, payload, text blocks
#if WIFI_MODEM
#define SETTINGS_RECORD_SIZE 512 // two flash pages, the network in the second
#else
#define SETTINGS_RECORD_SIZE SETTINGS_PAGE0_SIZE // builds without the WiFi modem
#endif
#define SETTINGS_TARGET_MAX 63   // the printer's target (= PRINTJOB_TARGET_MAX)
// The text block: 'T', length, CRC-32 (4), the text.
#define SETTINGS_TEXT_OFFSET (SETTINGS_PAGE0_SIZE - 6 - SETTINGS_TARGET_MAX)
#define SETTINGS_TYPE_MAX 40 // telnet's terminal type override (= TELNET_TYPE_MAX)
#define SETTINGS_HOST_MAX 63 // telnet's host[:port]
// The second text block: 'U', length, CRC-32 (4), the type, NUL, the host.
#define SETTINGS_TEXT2_OFFSET (SETTINGS_TEXT_OFFSET - 6 - SETTINGS_TYPE_MAX - 1 - SETTINGS_HOST_MAX)
#define SETTINGS_SSID_MAX 32     // a WiFi network's name
#define SETTINGS_PASSWORD_MAX 63 // a WPA2 passphrase
#define SETTINGS_SSH_USER_MAX 32
#define SETTINGS_SSH_PASSWORD_MAX 63
// The network block in page 1: 'N', length, CRC-32 (4),
// "ssid\0password\0sshuser\0sshpassword" (the SSH login since bd
// xir.17.12; an older block has the first two only).
#define SETTINGS_NET_OFFSET SETTINGS_PAGE0_SIZE
// The address block, at page 1's end: 'A', CRC-32 (4), addressing (1),
// SETTINGS_ADDRESSES x 4 bytes.
#define SETTINGS_ADDRESSES 4
#define SETTINGS_ADDR_SIZE (1 + 4 + 1 + SETTINGS_ADDRESSES * 4)
#define SETTINGS_ADDR_OFFSET (SETTINGS_RECORD_SIZE - SETTINGS_ADDR_SIZE)
#define SETTINGS_NET_TEXT_MAX (SETTINGS_ADDR_OFFSET - SETTINGS_NET_OFFSET - 6)
#define SETTINGS_SLOTS RECORD_SLOTS         // flash sectors used in turn

// One byte per setting; the payload stores them in this order (append only).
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
	// Payload byte 11 held the retired 80 columns layout (0 centered 8x16,
	// 1 full width), so term_type's values avoid 1: older records come back
	// as VT100 (0, or 1 rejected as invalid).
	uint8_t term_type; // SETTINGS_TERM_*: the personality and mode at power-on/RIS
	// The status line's clock (SET-UP's Clock panel, not its main rows):
	uint8_t clock;         // SETTINGS_CLOCK_*: 24-hour, 12-hour, or off
	uint8_t clock_seconds; // 1: with the seconds
	uint8_t clock_date;    // SETTINGS_DATE_*: the date before the time, or none
	uint8_t bell;          // 0 (SETTINGS_BELL_OFF) to SETTINGS_BELL_MAX: the bell's level (bell.c)
	uint8_t usb_log;       // SETTINGS_USB_LOG_*: the USB host's log kept in USBLOG.TXT on the SD card
	// The sound (the Clock and sound panel, with Bell; bd 1ls.18.5):
	uint8_t sound_level;   // 0 (off) to SETTINGS_SOUND_MAX: the AY-3-8910's level (audio.c)
	uint8_t sound_dac;     // 1: the board's DAC is fitted; 0: no sound at all, no AY on the ports
	uint8_t sound_stereo;  // SETTINGS_STEREO_*: the AY's channels left and right (bd 1ls.18.9)
	uint8_t flow;          // SETTINGS_FLOW_*: flow control on the serial line (bd dmt.27)
	uint8_t display;       // SETTINGS_DISPLAY_*: the DVI mode (bd cpx.6)
	uint8_t display_was;   // not in SET-UP: the mode before an unconfirmed change, or SETTINGS_DISPLAY_NONE
	// The printer on TTY2 (SET-UP's Printer panel, bd wt6.4; printjob.h):
	uint8_t printer;       // SETTINGS_PRINTER_*: off (TTY2 a serial port) or IPP
	uint8_t printer_text;  // IPP: 1 text (AT+PRINTA), 0 raw (AT+PRINTR)
	uint8_t printer_idle;  // seconds without a byte that end a job
	uint8_t telnet;        // SETTINGS_TELNET_*: telnet for the host's bytes (SET-UP's Telnet panel, bd xir.10)
	uint8_t port;          // SETTINGS_PORT_*: the terminal UART as a serial port or the WiFi modem (bd xir.17.3)
	uint8_t charset;       // SETTINGS_CHARSET_*: the host's bytes from 0x80 as UTF-8 or Latin-1 (bd cvc)
	uint8_t call_proto;    // SETTINGS_PROTO_*: what the Telnet panel dials, telnet or SSH (bd xir.17.12)
	uint8_t cpu_speed;     // MHz of the Z80 machine (CP/M mode), or SETTINGS_SPEED_FREE (bd c0e.7)
	// New one-byte settings go above this line. Text settings, in the
	// record's text blocks, not the payload:
	char printer_target[SETTINGS_TARGET_MAX + 1]; // host:port/path, NUL-padded
	char telnet_type[SETTINGS_TYPE_MAX + 1];      // TTYPE's name; empty: the Terminal type's
	char telnet_host[SETTINGS_HOST_MAX + 1];      // the last host dialed (F11), host[:port]
#if WIFI_MODEM
	char wifi_ssid[SETTINGS_SSID_MAX + 1];        // the WiFi modem's network (page 1)
	char wifi_password[SETTINGS_PASSWORD_MAX + 1]; // its passphrase, plain text
	char ssh_user[SETTINGS_SSH_USER_MAX + 1];     // the Telnet panel's SSH login (page 1)
	char ssh_password[SETTINGS_SSH_PASSWORD_MAX + 1]; // its password, plain text
	uint8_t wifi_addressing; // SETTINGS_ADDRESSING_*: the modem's address from DHCP or static (page 1)
	uint8_t wifi_address[SETTINGS_ADDRESSES][4]; // static: SETTINGS_ADDR_* (kept under DHCP too)
#endif
	// The set-up frame's Line widget's (bd o62.3.1; bios_store.h's
	// BIOS_MOVED_LINE): kept in the settings store's LINE section, never in
	// this record. At the struct's very end, after every record field, so a
	// later settings_fields entry never lands on them.
	uint8_t line_mode;  // SETTINGS_LINE_*: what is on the line
	uint8_t line_modem; // SETTINGS_LINE_MODEM_*: which Zimodem, in SETTINGS_LINE_MODEM mode
} settings_t;

// The line's mode (settings_t.line_mode, the Line widget's Mode): a plain
// serial port, or a Zimodem on it, which dials out and prints. Later modes
// take new values, never reusing one.
#define SETTINGS_LINE_SERIAL 0
#define SETTINGS_LINE_MODEM 1
// The Zimodem's kind (line_modem): wired to the serial port's pins only, or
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

// What the Telnet panel dials (bd xir.17.12): ATD"host" (telnet, or any
// TCP service), or ATDS"user:password@host" (SSH: the XH-C3F's Zimodem
// only; WIFI_MODEM builds, which keep the login).
#define SETTINGS_PROTO_TELNET 0
#define SETTINGS_PROTO_SSH 1

// The terminal UART (bd xir.17.3): a plain serial port, or the board's WiFi
// modem (WIFI_MODEM builds only; elsewhere the field is kept but has no
// effect): the line then runs at SETTINGS_MODEM_BAUD, 8N1, with RTS/CTS,
// whatever Baud rate, Data/parity/stop and Flow control say. A change
// reboots.
#define SETTINGS_PORT_SERIAL 0
#define SETTINGS_PORT_WIFI 1

// The host's bytes from 0x80 (bd cvc): UTF-8, or Latin-1 as before. UTF-8
// only for the VT100 in terminal mode (settings_utf8).
#define SETTINGS_CHARSET_LATIN1 0
#define SETTINGS_CHARSET_UTF8 1
#define SETTINGS_MODEM_BAUD 921600 // = BOARD_MODEM_BAUD (main.c checks it)

// The printer (settings_t.printer; printjob.h's PRINTJOB_* values).
#define SETTINGS_PRINTER_OFF 0
#define SETTINGS_PRINTER_IPP 1
// 2 was raw TCP (JetDirect), dropped: such a record comes back as off.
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

// The bell's level, 2 dB a step (bell.c). Records from before the levels
// held off/low/medium/high as 0-3: they come back as levels 0-3, never
// louder than the default.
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

// The DVI mode (video.c, hstx_dvi.c). SET-UP changes it at once and saves it
// only after a key was pressed in it (setupflow.h). Firmware before bd
// c0e.12.1 restarted into it and asked then, the old mode in display_was: a
// start still asks for such a record, else it is SETTINGS_DISPLAY_NONE. The
// default is the build's DVI_MODE (SETTINGS_DISPLAY_DEFAULT).
#define SETTINGS_DISPLAY_800 0  // 800x600
#define SETTINGS_DISPLAY_1024 1 // 1024x600
#define SETTINGS_DISPLAY_NONE 2 // display_was: no change waiting to be kept
// PC and video modes, 80 columns only (bd c0e.5.5):
#define SETTINGS_DISPLAY_640X480 3 // 60 Hz
#define SETTINGS_DISPLAY_720X400 4 // 70 Hz
#define SETTINGS_DISPLAY_720X480 5 // 59.94 Hz (480p)
#define SETTINGS_DISPLAY_720X576 6 // 50 Hz (576p)
#ifndef SETTINGS_DISPLAY_DEFAULT
#define SETTINGS_DISPLAY_DEFAULT SETTINGS_DISPLAY_1024
#endif

// A SETTINGS_DISPLAY_* mode's name, as SET-UP shows it: "1024x600".
const char *settings_display_name(uint8_t display);

// Whether the mode has room for 80 columns only.
static inline bool settings_display_only_80(uint8_t display) {
	return display >= SETTINGS_DISPLAY_640X480;
}

#define SETTINGS_USB_LOG_OFF 0
#define SETTINGS_USB_LOG_SD 1 // appended to the SD card's USBLOG.TXT (src/system/usblog.c)

// The settings, in settings_t order, with the values each can take (the
// first choice need not be the default), their names and the SET-UP page
// they were on: SET-UP's own rows (SETTINGS_MAIN_FIELDS of them, in
// settings_main_field's order), one of its panels, or none: the set-up
// frame's (bd o62.5), whose widgets show them. The terminal's SET-UP page
// and panels are gone (bd o62.5.3): the pages only group the fields now.
#define SETTINGS_FIELDS 31
#define SETTINGS_MAIN_FIELDS (3 + WIFI_MODEM) // the Port row in WIFI_MODEM builds
#define SETTINGS_MAX_CHOICES 13

// Choice lists that the set-up frame's widgets show too (the terminal's,
// apps/terminal/terminal_bios.c): count, values, labels, written once here
// for settings_fields[] and the widget's bios_choice_t, so the two cannot
// drift apart.
#define SETTINGS_CHOICES_COLUMNS 2, {80, 132}, {"80", "132"}
#define SETTINGS_CHOICES_BACKSPACE 2, {0x7f, 0x08}, {"DEL", "BS"}
#define SETTINGS_CHOICES_OFF_ON 2, {0, 1}, {"off", "on"}
#define SETTINGS_CHOICES_MODE 2, {SETTINGS_MODE_TERMINAL, SETTINGS_MODE_CPM}, {"terminal", "CP/M machine"}
#define SETTINGS_CHOICES_TERM_TYPE 3, {SETTINGS_TERM_VT100, SETTINGS_TERM_VT52, SETTINGS_TERM_ADM3A}, \
	{"VT100", "VT52", "ADM-3A"}
#define SETTINGS_CHOICES_CHARSET 2, {SETTINGS_CHARSET_UTF8, SETTINGS_CHARSET_LATIN1}, {"UTF-8", "Latin-1"}
// The line's (the Line widget's too): Baud rate by rate, the stored values
// baud_rates' indices (74880 appended last); Data/parity/stop; Flow control;
// the printer's IPP sends and Job ends after.
#define SETTINGS_CHOICES_BAUD 13, {0, 1, 2, 3, 4, 5, 6, 7, 12, 8, 9, 10, 11}, \
	{"300", "1200", "2400", "4800", "9600", "19200", "38400", "57600", "74880", "115200", "230400", "460800", \
		"921600"}
#define SETTINGS_CHOICES_FRAMING 8, {0, 1, 2, 3, 4, 5, 6, 7}, {"8N1", "8E1", "8O1", "8N2", "7E1", "7O1", "7N1", "7N2"}
#define SETTINGS_CHOICES_FLOW 3, {SETTINGS_FLOW_NONE, SETTINGS_FLOW_RTSCTS, SETTINGS_FLOW_XONXOFF}, \
	{"none", "RTS/CTS", "XON/XOFF"}
#define SETTINGS_CHOICES_IPP_SENDS 2, {1, 0}, {"text (AT+PRINTA)", "raw (AT+PRINTR)"}
#define SETTINGS_CHOICES_JOB_IDLE 5, {5, 10, 30, 60, 120}, \
	{"5 s idle", "10 s idle", "30 s idle", "60 s idle", "120 s idle"}
#define SETTINGS_BAUD_DEFAULT 8 // 115200
#define SETTINGS_CHOICES_SPEED 8, {SETTINGS_SPEED_FREE, 2, 4, 6, 8, 10, 12, 15}, \
	{"free running", "2 MHz", "4 MHz", "6 MHz", "8 MHz", "10 MHz", "12 MHz", "15 MHz"}

#define SETTINGS_PAGE_MAIN 0
// 1 was the Clock and sound panel's.
#define SETTINGS_PAGE_NONE 2  // kept, not shown (display_was)
#define SETTINGS_PAGE_PRINTER 3 // the Printer panel's (gone: the Line tab's)
#define SETTINGS_PAGE_TELNET 4  // the Telnet panel's (gone: the Line tab's and the call window's)
#define SETTINGS_PAGE_BIOS 5    // the set-up frame's (its widgets'), on no page of SET-UP's

typedef struct {
	const char *name;
	uint8_t n_choices;
	uint8_t values[SETTINGS_MAX_CHOICES];
	const char *labels[SETTINGS_MAX_CHOICES];
	uint8_t page; // SETTINGS_PAGE_*
} settings_field_t;

// What a field shows for value: "" for none of its choices.
const char *settings_field_label(const settings_field_t *f, uint8_t value);

extern const settings_field_t settings_fields[SETTINGS_FIELDS];

// The field shown on SET-UP's row (< SETTINGS_MAIN_FIELDS): the line's,
// the Port first (WIFI_MODEM), Flow control under Data/parity/stop.
unsigned settings_main_field(unsigned row);

// A field's value in s (i < SETTINGS_FIELDS).
static inline uint8_t *settings_field(settings_t *s, unsigned i) {
	return (uint8_t *)s + i;
}

// The same of a const s, without a copy (settings_t is 400 bytes in
// WIFI_MODEM builds, core 0's stack 2 KB).
static inline uint8_t settings_value(const settings_t *s, unsigned i) {
	return ((const uint8_t *)s)[i];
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

// s with the values in use for the fields other settings decide (Columns
// under the ADM-3A, the WiFi modem's Baud rate, Data/parity/stop and Flow
// control): what
// SET-UP shows on a fixed row.
settings_t settings_in_use(const settings_t *s);

// Why field i is decided by the other settings and has no effect as it is
// (Columns under the ADM-3A: "ADM-3A", or in a Display mode with room for
// 80 only: its name; Baud rate, Data/parity/stop and Flow
// control for the WiFi modem: "WiFi modem"; the Z80's speed in terminal
// mode), or NULL when it can be changed.
// SET-UP skips such a field and shows the value in use; the stored value is
// kept for when it counts again.
const char *settings_field_fixed(const settings_t *s, unsigned i);

// Data bits (7 or 8), parity ('N', 'E' or 'O') and stop bits (1 or 2).
void settings_framing(const settings_t *s, unsigned *data_bits, char *parity, unsigned *stop_bits);

// What the Colors and Palette settings give besides the palette table
// (palette_build(table, s->colors, s->palette)): the status line's palette
// indices (in color: bold text on blue, or with a phosphor's hue on a dark
// shade of it; in mono the text colors reversed) and the logo's hue.
typedef struct {
	uint8_t status_fg, status_bg; // palette indices: the status line and the SET-UP panel
	uint8_t logo_fg;              // RGB222 text color, for splash_tint
} settings_colors_t;

settings_colors_t settings_colors(const settings_t *s);
// The same from the two values (the Display widget's).
settings_colors_t settings_colors_of(uint8_t colors, uint8_t palette);

// Where the next save goes and with which sequence number.
typedef record_target_t settings_target_t;

void settings_defaults(settings_t *s);

// Encode s as record number seq into out (the rest filled with 0xff, as
// erased flash).
void settings_encode(const settings_t *s, uint32_t seq, uint8_t out[SETTINGS_RECORD_SIZE]);

// Decode a record: false if it is not a valid record (erased, torn or
// foreign data). Settings missing from the record, or with values out of
// range, are left at their defaults.
bool settings_decode(const uint8_t rec[SETTINGS_RECORD_SIZE], settings_t *s, uint32_t *seq);

// Load the newest valid record of slots[0..SETTINGS_SLOTS-1] into s
// (defaults if there is none) and say where the next save goes. Returns
// whether a record was found.
bool settings_load(const uint8_t *const slots[SETTINGS_SLOTS], settings_t *s, settings_target_t *next);

#endif
