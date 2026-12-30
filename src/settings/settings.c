#include "settings.h"

#include <stddef.h>
#include <string.h>

#include "dvt_macros.h"
#include "palette.h"
#include "screen.h" // RGB222

_Static_assert(offsetof(settings_t, printer_target) == SETTINGS_FIELDS, "one byte per setting, then the texts");

// Indexed by the stored value (append only: the settings store keeps the
// index); set-up lists them by rate (SETTINGS_CHOICES_BAUD). 230400 and up
// are for a host with RTS/CTS (the Frankless's Zimodem, ATB): without flow
// control the terminal falls behind a full-screen burst at these rates.
// 74880: the ESP8266's boot ROM's rate (bd ubc), its boot text readable on
// the terminal. Over 921600 (bd 878): the rates an ESP8266's UART has exactly
// or within 1.3%.
static const unsigned baud_rates[] = {300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800,
	921600, 74880, 1000000, 1500000, 2000000, 3000000, 4000000};
#define BAUD_DEFAULT SETTINGS_BAUD_DEFAULT

static const struct {
	uint8_t data_bits;
	char parity;
	uint8_t stop_bits;
} framings[] = {
	{8, 'N', 1}, {8, 'E', 1}, {8, 'O', 1}, {8, 'N', 2},
	{7, 'E', 1}, {7, 'O', 1}, {7, 'N', 1}, {7, 'N', 2},
};

// The text color of each hue, for the logo's tint.
// The status line's and set-up's bar in color, behind bold text: white's
// ANSI blue; a phosphor's a dark shade of its hue from xterm's color cube,
// which stays in color there (its ANSI blue is a shade of the hue): (0, 95,
// 0), (135, 95, 0), (0, 0, 135).
static const uint8_t bar_bgs[PALETTE_HUES] = {PALETTE_BLUE, 22, 94, 18};

static const uint8_t logo_fgs[PALETTE_HUES] = {
	RGB222(2, 2, 2), RGB222(0, 2, 0), RGB222(2, 1, 0), RGB222(0, 1, 3),
};

const settings_field_t settings_fields[SETTINGS_FIELDS] = {
	[offsetof(settings_t, columns)] = {SETTINGS_CHOICES_COLUMNS},
	[offsetof(settings_t, display)] = {6, {SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_800, SETTINGS_DISPLAY_640X480,
		SETTINGS_DISPLAY_720X400, SETTINGS_DISPLAY_720X480, SETTINGS_DISPLAY_720X576},
		{"1024x600", "800x600", "640x480", "720x400", "720x480", "720x576"}},
	[offsetof(settings_t, charset)] = {SETTINGS_CHOICES_CHARSET},
	[offsetof(settings_t, cpu_speed)] = {SETTINGS_CHOICES_SPEED},
};

bool settings_wifi(const settings_t *s) {
	return WIFI_MODEM && s->port == SETTINGS_PORT_WIFI;
}

bool settings_utf8(const settings_t *s) {
	return s->charset == SETTINGS_CHARSET_UTF8 && s->term_type == SETTINGS_TERM_VT100 &&
		s->mode == SETTINGS_MODE_TERMINAL;
}

unsigned settings_flow(const settings_t *s) {
	return settings_wifi(s) ? SETTINGS_FLOW_RTSCTS : s->flow;
}

unsigned settings_baud_rate(const settings_t *s) {
	if (settings_wifi(s)) {
		const unsigned rate = s->modem_baud < COUNT(baud_rates) ? baud_rates[s->modem_baud] : 0;
		return rate > SETTINGS_MODEM_BAUD ? rate : SETTINGS_MODEM_BAUD;
	}
	return baud_rates[s->baud < COUNT(baud_rates) ? s->baud : BAUD_DEFAULT];
}

unsigned settings_columns(const settings_t *s) {
	return s->term_type == SETTINGS_TERM_ADM3A || settings_display_only_80(s->display) ? 80 : s->columns;
}

const char *settings_field_label(const settings_field_t *f, uint8_t value) {
	for (unsigned i = 0; i < f->n_choices; ++i) {
		if (f->values[i] == value) {
			return f->labels[i];
		}
	}
	return "";
}

const char *settings_display_name(uint8_t display) {
	return settings_field_label(&settings_fields[offsetof(settings_t, display)], display);
}

const char *settings_field_fixed(const settings_t *s, unsigned i) {
	if (i == offsetof(settings_t, columns) && s->term_type == SETTINGS_TERM_ADM3A) {
		return "ADM-3A";
	}
	if (i == offsetof(settings_t, columns) && settings_display_only_80(s->display)) {
		return settings_display_name(s->display);
	}
	if (i == offsetof(settings_t, charset) && s->term_type != SETTINGS_TERM_VT100) {
		return s->term_type == SETTINGS_TERM_ADM3A ? "ADM-3A" : "VT52";
	}
	if (i == offsetof(settings_t, charset) && s->mode != SETTINGS_MODE_TERMINAL) {
		return "CP/M";
	}
	if (i == offsetof(settings_t, cpu_speed) && s->mode != SETTINGS_MODE_CPM) {
		return "CP/M mode";
	}
	return NULL;
}

void settings_use(settings_t *s) {
	// Every value from the settings as they were, then stored.
	const uint8_t columns = (uint8_t)settings_columns(s);
	const uint8_t charset = settings_utf8(s) ? SETTINGS_CHARSET_UTF8 : SETTINGS_CHARSET_LATIN1;
	s->columns = columns;
	s->charset = charset;
}

void settings_framing(const settings_t *s, unsigned *data_bits, char *parity, unsigned *stop_bits) {
	unsigned i = !settings_wifi(s) && s->framing < COUNT(framings) ? s->framing : 0; // the modem: 8N1
	*data_bits = framings[i].data_bits;
	*parity = framings[i].parity;
	*stop_bits = framings[i].stop_bits;
}

settings_colors_t settings_colors(const settings_t *s) {
	return settings_colors_of(s->colors, s->palette);
}

settings_colors_t settings_colors_of(uint8_t colors, uint8_t palette) {
	unsigned hue = colors < PALETTE_HUES ? colors : PALETTE_HUE_WHITE;
	return (settings_colors_t){
		.status_fg = palette ? PALETTE_BACKGROUND : PALETTE_BOLD_TEXT,
		.status_bg = palette ? PALETTE_TEXT : bar_bgs[hue],
		.logo_fg = logo_fgs[hue],
	};
}

void settings_defaults(settings_t *s) {
	*s = (settings_t){.columns = 80, .backspace = 0x08, .local_echo = 0, .baud = BAUD_DEFAULT,
		.framing = 0, .newline = 0, .colors = 0, .palette = 0, .mode = SETTINGS_MODE_TERMINAL,
		.status_line = 1, .blank_after = 0, .term_type = SETTINGS_TERM_VT100, .clock = SETTINGS_CLOCK_24H,
		.clock_seconds = 0, .clock_date = SETTINGS_DATE_NONE, .bell = SETTINGS_BELL_DEFAULT,
		.usb_log = SETTINGS_USB_LOG_OFF, .sound_level = SETTINGS_SOUND_DEFAULT, .sound_dac = 1,
		.sound_stereo = SETTINGS_STEREO_MONO, .flow = SETTINGS_FLOW_NONE,
		.display = SETTINGS_DISPLAY_DEFAULT,
		.printer = SETTINGS_PRINTER_OFF, .printer_text = 1, .printer_idle = SETTINGS_PRINTER_IDLE_DEFAULT,
		.telnet = SETTINGS_TELNET_OFF, .port = SETTINGS_PORT_SERIAL, .charset = SETTINGS_CHARSET_UTF8,
		.cpu_speed = SETTINGS_SPEED_FREE};
}

// Copy src into dst (size max + 1): printable ASCII only (and no spaces
// unless spaces), cut at max, NUL-padded so settings compare with memcmp.
static void set_text(char *dst, size_t max, const char *src, bool spaces) {
	size_t n = 0;
	memset(dst, 0, max + 1);
	for (; *src && n < max; ++src) {
		if (*src >= (spaces ? 0x20 : 0x21) && *src < 0x7f) {
			dst[n++] = *src;
		}
	}
}

void settings_set_target(settings_t *s, const char *target) {
	set_text(s->printer_target, SETTINGS_TARGET_MAX, target, true);
}

void settings_set_telnet_type(settings_t *s, const char *type) {
	set_text(s->telnet_type, SETTINGS_TYPE_MAX, type, false);
}

void settings_set_telnet_host(settings_t *s, const char *host) {
	set_text(s->telnet_host, SETTINGS_HOST_MAX, host, false);
}

#if WIFI_MODEM
void settings_set_wifi_ssid(settings_t *s, const char *ssid) {
	set_text(s->wifi_ssid, SETTINGS_SSID_MAX, ssid, true);
}

void settings_set_wifi_password(settings_t *s, const char *password) {
	set_text(s->wifi_password, SETTINGS_PASSWORD_MAX, password, true);
}

void settings_set_ssh_user(settings_t *s, const char *user) {
	set_text(s->ssh_user, SETTINGS_SSH_USER_MAX, user, false);
}

void settings_set_ssh_password(settings_t *s, const char *password) {
	set_text(s->ssh_password, SETTINGS_SSH_PASSWORD_MAX, password, true);
}

bool settings_static_ip(const settings_t *s) {
	return s->wifi_addressing == SETTINGS_ADDRESSING_STATIC;
}
#endif
