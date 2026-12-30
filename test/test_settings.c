#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "test.h"

// The settings every firmware reads (settings.h): their defaults, their
// choices and names, and the rules between them. Nothing stores settings_t
// as it is (the settings store keeps the widgets' values: test_settings_store,
// test_bios_store).

// The defaults a new board starts from (each a choice of its field:
// test_line_and_colors).
static void test_defaults(void) {
	settings_t s;
	settings_defaults(&s);
	CHECK_EQ(s.columns, 80);
	CHECK_EQ(s.backspace, 0x08);
	CHECK_EQ(s.term_type, SETTINGS_TERM_VT100);
	CHECK_EQ(s.mode, SETTINGS_MODE_TERMINAL);
	CHECK_EQ(s.status_line, 1);
	CHECK_EQ(s.clock, SETTINGS_CLOCK_24H);
	CHECK_EQ(s.bell, SETTINGS_BELL_DEFAULT);
	CHECK_EQ(s.usb_log, SETTINGS_USB_LOG_OFF);
	CHECK_EQ(s.sound_level, SETTINGS_SOUND_DEFAULT);
	CHECK_EQ(s.sound_dac, 1);
	CHECK_EQ(s.sound_stereo, SETTINGS_STEREO_MONO);
	CHECK_EQ(s.flow, SETTINGS_FLOW_NONE);
	CHECK_EQ(s.display, SETTINGS_DISPLAY_800); // the build's default on the host
	CHECK_EQ(s.printer, SETTINGS_PRINTER_OFF);
	CHECK_EQ(s.printer_text, 1);
	CHECK_EQ(s.printer_idle, SETTINGS_PRINTER_IDLE_DEFAULT);
	CHECK_EQ(s.telnet, SETTINGS_TELNET_OFF);
	CHECK_EQ(s.port, SETTINGS_PORT_SERIAL);
	CHECK_EQ(s.charset, SETTINGS_CHARSET_UTF8);
	CHECK_EQ(s.cpu_speed, SETTINGS_SPEED_FREE);
	CHECK(!s.printer_target[0] && !s.telnet_type[0] && !s.telnet_host[0]);
	CHECK(!s.wifi_ssid[0] && !s.wifi_password[0] && !s.ssh_user[0] && !s.ssh_password[0]);
	CHECK(!settings_static_ip(&s));
	CHECK_EQ(s.line_mode, SETTINGS_LINE_SERIAL);
}

// The texts: printable ASCII only, spaces where they may be, cut at their
// longest, NUL-padded so settings compare with memcmp.
static void test_texts(void) {
	settings_t s;
	settings_defaults(&s);
	settings_set_telnet_type(&s, "vt 102\x01");
	CHECK(strcmp(s.telnet_type, "vt102") == 0);
	settings_set_telnet_host(&s, "bbs.example.org:2323");
	CHECK(strcmp(s.telnet_host, "bbs.example.org:2323") == 0);
	settings_set_target(&s, "printer:631/ipp print");
	CHECK(strcmp(s.printer_target, "printer:631/ipp print") == 0);
	char long_text[200];
	memset(long_text, 'x', sizeof long_text - 1);
	long_text[sizeof long_text - 1] = '\0';
	settings_set_target(&s, long_text);
	CHECK_EQ(strlen(s.printer_target), SETTINGS_TARGET_MAX);
	settings_set_telnet_type(&s, long_text);
	CHECK_EQ(strlen(s.telnet_type), SETTINGS_TYPE_MAX);
	settings_set_telnet_host(&s, long_text);
	CHECK_EQ(strlen(s.telnet_host), SETTINGS_HOST_MAX);
	settings_set_wifi_ssid(&s, "My Home Net");
	settings_set_wifi_password(&s, "p@ss word 123");
	settings_set_ssh_user(&s, "jo e");
	settings_set_ssh_password(&s, "pass: word");
	CHECK(strcmp(s.wifi_ssid, "My Home Net") == 0);
	CHECK(strcmp(s.wifi_password, "p@ss word 123") == 0);
	CHECK(strcmp(s.ssh_user, "joe") == 0); // no spaces in a user
	CHECK(strcmp(s.ssh_password, "pass: word") == 0);
	settings_set_wifi_ssid(&s, long_text);
	CHECK_EQ(strlen(s.wifi_ssid), SETTINGS_SSID_MAX);
	// Shorter again: the rest NUL, so two settings_t compare equal.
	settings_t a = s, b = s;
	settings_set_telnet_host(&a, "a");
	settings_set_telnet_host(&b, "x");
	settings_set_telnet_host(&b, "a");
	CHECK(memcmp(&a, &b, sizeof a) == 0);
	s.wifi_addressing = SETTINGS_ADDRESSING_STATIC;
	CHECK(settings_static_ip(&s));
}

// Display (bd cpx.6, c0e.5.5): every mode by its name; those after 1024x600
// and 800x600 have 80 columns whatever Columns says, which is kept.
static void test_display_setting(void) {
	const settings_field_t *f = &settings_fields[offsetof(settings_t, display)];
	CHECK_EQ(f->n_choices, 6);
	CHECK(strcmp(settings_display_name(SETTINGS_DISPLAY_1024), "1024x600") == 0);
	CHECK(strcmp(settings_display_name(SETTINGS_DISPLAY_800), "800x600") == 0);
	CHECK(strcmp(settings_display_name(2), "") == 0); // never a mode
	for (unsigned i = 0; i < f->n_choices; ++i) {
		settings_t s;
		settings_defaults(&s);
		s.columns = 132;
		s.display = f->values[i];
		CHECK(f->values[i] != 2);
		CHECK(strcmp(settings_display_name(f->values[i]), f->labels[i]) == 0);
		CHECK_EQ(settings_columns(&s), i < 2 ? 132 : 80);
		CHECK_EQ(settings_display_only_80(s.display), i >= 2);
		const char *fixed = settings_field_fixed(&s, offsetof(settings_t, columns));
		CHECK(i < 2 ? !fixed : fixed && strcmp(fixed, f->labels[i]) == 0);
		settings_use(&s);
		CHECK_EQ(s.columns, i < 2 ? 132 : 80);
	}
}

// The ADM-3A has 80 columns whatever the Columns setting says; the VT52
// and the ADM-3A take Latin-1 only (Character set, then the only other
// field fixed by the others).
static void test_columns_in_use(void) {
	const unsigned charset = offsetof(settings_t, charset);
	settings_t s;
	settings_defaults(&s);
	s.columns = 132;
	CHECK_EQ(settings_columns(&s), 132);
	const unsigned speed = offsetof(settings_t, cpu_speed); // terminal mode: fixed
	for (unsigned i = 0; i < SETTINGS_FIELDS; ++i) {
		CHECK(i == speed || settings_field_fixed(&s, i) == NULL);
	}
	s.term_type = SETTINGS_TERM_VT52;
	CHECK_EQ(settings_columns(&s), 132);
	CHECK(strcmp(settings_field_fixed(&s, charset), "VT52") == 0);
	for (unsigned i = 0; i < SETTINGS_FIELDS; ++i) {
		CHECK(i == charset || i == speed || settings_field_fixed(&s, i) == NULL);
	}
	s.term_type = SETTINGS_TERM_ADM3A;
	CHECK_EQ(settings_columns(&s), 80);
	CHECK(strcmp(settings_field_fixed(&s, offsetof(settings_t, columns)), "ADM-3A") == 0);
	CHECK(strcmp(settings_field_fixed(&s, charset), "ADM-3A") == 0);
	for (unsigned i = 1; i < SETTINGS_FIELDS; ++i) {
		CHECK(i == charset || i == speed || settings_field_fixed(&s, i) == NULL);
	}
}

// Character set (bd cvc): UTF-8 by default, for the VT100 in terminal mode
// only; SET-UP shows Latin-1 in use otherwise.
static void test_charset(void) {
	const unsigned charset = offsetof(settings_t, charset);
	settings_t s;
	settings_defaults(&s);
	CHECK_EQ(s.charset, SETTINGS_CHARSET_UTF8);
	CHECK(settings_utf8(&s));
	s.mode = SETTINGS_MODE_CPM;
	CHECK(!settings_utf8(&s));
	CHECK(strcmp(settings_field_fixed(&s, charset), "CP/M") == 0);
	settings_t used = s;
	settings_use(&used);
	CHECK_EQ(used.charset, SETTINGS_CHARSET_LATIN1);
	CHECK_EQ(s.charset, SETTINGS_CHARSET_UTF8); // kept for terminal mode
	s.mode = SETTINGS_MODE_TERMINAL;
	s.charset = SETTINGS_CHARSET_LATIN1;
	CHECK(!settings_utf8(&s));
	CHECK(settings_field_fixed(&s, charset) == NULL);
}

// The Z80's speed (bd c0e.7): free running unless set, for CP/M mode only;
// its values are MHz.
static void test_cpu_speed(void) {
	const unsigned speed = offsetof(settings_t, cpu_speed);
	settings_t s;
	settings_defaults(&s);
	CHECK(settings_field_fixed(&s, speed) != NULL);
	s.mode = SETTINGS_MODE_CPM;
	CHECK(settings_field_fixed(&s, speed) == NULL);
	const settings_field_t *f = &settings_fields[speed];
	CHECK_EQ(f->values[0], SETTINGS_SPEED_FREE);
	for (unsigned i = 1; i < f->n_choices; ++i) {
		CHECK_EQ(atoi(f->labels[i]), f->values[i]);
	}
}

// The WiFi modem's port fixes the line's rate, framing and flow control.
static void test_wifi_port(void) {
	settings_t s;
	settings_defaults(&s);
	s.baud = 4;
	s.framing = 4;
	s.flow = SETTINGS_FLOW_XONXOFF;
	s.port = SETTINGS_PORT_WIFI;
	CHECK(settings_wifi(&s));
	CHECK_EQ(settings_baud_rate(&s), SETTINGS_MODEM_BAUD);
	s.modem_baud = 15;
	CHECK_EQ(settings_baud_rate(&s), 2000000);
	s.modem_baud = 8; // never slower than 921600
	CHECK_EQ(settings_baud_rate(&s), SETTINGS_MODEM_BAUD);
	CHECK_EQ(settings_flow(&s), SETTINGS_FLOW_RTSCTS);
	unsigned bits, stop;
	char parity;
	settings_framing(&s, &bits, &parity, &stop);
	CHECK(bits == 8 && parity == 'N' && stop == 1);
}

static void test_line_and_colors(void) {
	settings_t s;
	settings_defaults(&s);
	unsigned bits, stop;
	char parity;
	CHECK_EQ(settings_baud_rate(&s), 115200);
	settings_framing(&s, &bits, &parity, &stop);
	CHECK(bits == 8 && parity == 'N' && stop == 1);
	s.baud = 11;
	CHECK_EQ(settings_baud_rate(&s), 921600);
	s.baud = 12; // 74880 (bd ubc): appended, so stored values keep their rates
	CHECK_EQ(settings_baud_rate(&s), 74880);
	static const unsigned fast[] = {1000000, 1500000, 2000000, 3000000, 4000000}; // appended too (bd 878)
	for (unsigned i = 0; i < 5; ++i) {
		s.baud = (uint8_t)(13 + i);
		CHECK_EQ(settings_baud_rate(&s), fast[i]);
	}
	s.baud = 18; // past the list: the default
	CHECK_EQ(settings_baud_rate(&s), 115200);
	// Set-up lists it by rate, between 57600 and 115200, each its stored
	// value's.
	static const settings_field_t list = {SETTINGS_CHOICES_BAUD}, *f = &list;
	CHECK_EQ(f->n_choices, 18);
	for (unsigned i = 0; i < f->n_choices; ++i) {
		s.baud = f->values[i];
		CHECK_EQ(settings_baud_rate(&s), atoi(f->labels[i]));
	}
	CHECK(strcmp(f->labels[7], "57600") == 0 && strcmp(f->labels[8], "74880") == 0 &&
		strcmp(f->labels[9], "115200") == 0);
	CHECK_EQ(f->values[8], 12);
	s.baud = 4;
	s.framing = 4;
	CHECK_EQ(settings_baud_rate(&s), 9600);
	settings_framing(&s, &bits, &parity, &stop);
	CHECK(bits == 7 && parity == 'E' && stop == 1);
	settings_colors_t c = settings_colors(&s);
	CHECK_EQ(c.status_fg, PALETTE_BOLD_TEXT); // white: bright white on blue, as before
	CHECK_EQ(c.status_bg, PALETTE_BLUE);
	CHECK_EQ(c.logo_fg, RGB222(2, 2, 2));
	s.colors = 2; // amber: bold amber on a dark amber from the color cube
	c = settings_colors(&s);
	CHECK_EQ(c.status_fg, PALETTE_BOLD_TEXT);
	CHECK_EQ(c.status_bg, 94);
	CHECK_EQ(c.logo_fg, RGB222(2, 1, 0));
	s.colors = 1;
	CHECK_EQ(settings_colors(&s).status_bg, 22);
	s.colors = 3;
	CHECK_EQ(settings_colors(&s).status_bg, 18);
	// Mono: the text colors reversed, white's too.
	s.palette = 1;
	for (s.colors = 0; s.colors < 4; ++s.colors) {
		c = settings_colors(&s);
		CHECK(c.status_fg == PALETTE_BACKGROUND && c.status_bg == PALETTE_TEXT);
	}
	s.colors = 9; // out of range: white
	s.palette = 0;
	CHECK_EQ(settings_colors(&s).status_bg, PALETTE_BLUE);
	// The labels and values of the fields shown by name line up and the
	// defaults are choices.
	settings_defaults(&s);
	for (unsigned i = 0; i < SETTINGS_FIELDS; ++i) {
		bool found = !settings_fields[i].n_choices;
		for (unsigned c = 0; c < settings_fields[i].n_choices; ++c) {
			CHECK(settings_fields[i].labels[c] != NULL);
			found |= settings_fields[i].values[c] == *settings_field(&s, i);
		}
		CHECK(found);
	}
}

int main(void) {
	RUN(test_defaults);
	RUN(test_texts);
	RUN(test_display_setting);
	RUN(test_columns_in_use);
	RUN(test_charset);
	RUN(test_cpu_speed);
	RUN(test_wifi_port);
	RUN(test_line_and_colors);
	return tests_done();
}
