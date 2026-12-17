#include <stddef.h>
#include <string.h>

#include "crc32.h"
#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "test.h"

// CRC-32 (IEEE) of header bytes 0-11 and len payload bytes, as settings.c
// computes it; written out again here so the test checks the format.
static uint32_t crc_of(const uint8_t *rec, unsigned len) {
	uint32_t crc = 0xffffffff;
	for (unsigned i = 0; i < 12 + len; ++i) {
		crc ^= rec[i < 12 ? i : i + 4];
		for (int b = 0; b < 8; ++b) {
			crc = crc >> 1 ^ (0xedb88320u & -(crc & 1));
		}
	}
	return ~crc;
}

static uint8_t slot_a[SETTINGS_RECORD_SIZE], slot_b[SETTINGS_RECORD_SIZE];
static const uint8_t *const slots[SETTINGS_SLOTS] = {slot_a, slot_b};

static void erase_all(void) {
	memset(slot_a, 0xff, sizeof slot_a);
	memset(slot_b, 0xff, sizeof slot_b);
}

static void test_round_trip(void) {
	settings_t in = {.columns = 132, .backspace = 0x08, .local_echo = 1, .baud = 4, .framing = 4,
		.newline = 1, .colors = 2, .palette = 1, .mode = SETTINGS_MODE_CPM, .blank_after = 30}, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq = 0;
	settings_encode(&in, 0x12345678, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.columns, 132);
	CHECK_EQ(out.backspace, 0x08);
	CHECK_EQ(out.local_echo, 1);
	CHECK_EQ(out.baud, 4);
	CHECK_EQ(out.framing, 4);
	CHECK_EQ(out.newline, 1);
	CHECK_EQ(out.colors, 2);
	CHECK_EQ(out.palette, 1);
	CHECK_EQ(out.mode, SETTINGS_MODE_CPM);
	CHECK_EQ(out.status_line, 0); // hidden
	CHECK_EQ(out.blank_after, 30);
	CHECK_EQ(seq, 0x12345678);
#if WIFI_MODEM
	CHECK_EQ(rec[SETTINGS_ADDR_OFFSET - 1], 0xff); // unused bytes stay erased (the address block ends page 1)
#else
	CHECK_EQ(rec[SETTINGS_RECORD_SIZE - 1], 0xff); // unused bytes stay erased
#endif
}

static void test_erased_flash_gives_defaults(void) {
	erase_all();
	settings_t s = {.columns = 0};
	settings_target_t next;
	CHECK(!settings_load(slots, &s, &next));
	CHECK_EQ(s.columns, 80);
	CHECK_EQ(next.slot, 0);
	CHECK_EQ(next.seq, 1);
}

static void test_corruption_is_rejected(void) {
	settings_t in = {.columns = 132}, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_encode(&in, 5, rec);
	for (unsigned i = 0; i < 17; ++i) { // header and the payload byte
		uint8_t bad[SETTINGS_RECORD_SIZE];
		memcpy(bad, rec, sizeof bad);
		bad[i] ^= 0x01;
		CHECK(!settings_decode(bad, &out, &seq));
	}
	// A torn program: the page only partly written.
	uint8_t torn[SETTINGS_RECORD_SIZE];
	memset(torn, 0xff, sizeof torn);
	memcpy(torn, rec, 12);
	CHECK(!settings_decode(torn, &out, &seq));
}

static void test_newest_wins_and_next_alternates(void) {
	erase_all();
	settings_t s = {.columns = 80};
	settings_encode(&s, 7, slot_a);
	s.columns = 132;
	settings_encode(&s, 8, slot_b);
	settings_target_t next;
	CHECK(settings_load(slots, &s, &next));
	CHECK_EQ(s.columns, 132);
	CHECK_EQ(next.slot, 0); // the older record's sector
	CHECK_EQ(next.seq, 9);

	// A save interrupted in slot 0 (erased, nothing written): slot 1 stands.
	memset(slot_a, 0xff, sizeof slot_a);
	CHECK(settings_load(slots, &s, &next));
	CHECK_EQ(s.columns, 132);
	CHECK_EQ(next.slot, 0);
}

static void test_sequence_wraps(void) {
	erase_all();
	settings_t s = {.columns = 80};
	settings_encode(&s, 0xffffffff, slot_a);
	s.columns = 132;
	settings_encode(&s, 0, slot_b); // one after 0xffffffff
	settings_target_t next;
	CHECK(settings_load(slots, &s, &next));
	CHECK_EQ(s.columns, 132);
	CHECK_EQ(next.slot, 0);
	CHECK_EQ(next.seq, 1);
}

static void test_bad_value_keeps_default(void) {
	settings_t s = {.columns = 100, .backspace = 'x', .local_echo = 2}, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_encode(&s, 1, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.columns, 80);
	CHECK_EQ(out.backspace, 0x08);
	CHECK_EQ(out.local_echo, 0);
}

// A record from the first build (columns only): the later settings keep
// their defaults.
static void test_older_record(void) {
	static const uint8_t v1[17] = {'D', 'V', 'T', 'S', 1, 1, 0, 0, 3, 0, 0, 0,
		0x00, 0x00, 0x00, 0x00, 132};
	uint8_t rec[SETTINGS_RECORD_SIZE];
	memset(rec, 0xff, sizeof rec);
	memcpy(rec, v1, sizeof v1);
	settings_t probe;
	uint32_t seq;
	CHECK(!settings_decode(rec, &probe, &seq)); // CRC still zero
	uint32_t crc = crc_of(rec, 1);
	rec[12] = (uint8_t)crc;
	rec[13] = (uint8_t)(crc >> 8);
	rec[14] = (uint8_t)(crc >> 16);
	rec[15] = (uint8_t)(crc >> 24);
	CHECK(settings_decode(rec, &probe, &seq));
	CHECK_EQ(probe.columns, 132);
	CHECK_EQ(probe.backspace, 0x08);
	CHECK_EQ(probe.local_echo, 0);
	CHECK_EQ(settings_baud_rate(&probe), 115200);
	CHECK_EQ(probe.status_line, 1); // records before it: shown
	CHECK_EQ(probe.blank_after, 0);  // never
	CHECK_EQ(seq, 3);
}

// Records saved with the retired 80 columns setting in byte 11, where
// term_type is now: 0 (centered) and 1 (full width) both come back as
// VT100, the rest stand.
static void test_retired_wide80(void) {
	for (uint8_t old = 0; old <= 1; ++old) {
		settings_t in;
		settings_defaults(&in);
		in.columns = 132;
		in.blank_after = 5;
		uint8_t rec[SETTINGS_RECORD_SIZE];
		settings_encode(&in, 7, rec);
		CHECK_EQ(rec[5], SETTINGS_FIELDS);
		rec[16 + 11] = old;
		uint32_t crc = crc_of(rec, SETTINGS_FIELDS);
		for (unsigned i = 0; i < 4; ++i) {
			rec[12 + i] = (uint8_t)(crc >> 8 * i);
		}
		settings_t out;
		uint32_t seq;
		CHECK(settings_decode(rec, &out, &seq));
		CHECK_EQ(out.columns, 132);
		CHECK_EQ(out.blank_after, 5);
		CHECK_EQ(out.term_type, SETTINGS_TERM_VT100);
		CHECK_EQ(seq, 7);
	}
}

// Records from before the clock's settings (12 bytes): those come back as
// their defaults, the rest as saved; and the clock's choices round-trip.
static void test_clock_settings(void) {
	settings_t in, out;
	settings_defaults(&in);
	CHECK_EQ(in.clock, SETTINGS_CLOCK_24H);
	CHECK_EQ(in.clock_seconds, 0);
	CHECK_EQ(in.clock_date, SETTINGS_DATE_NONE);
	in.baud = 4;
	in.clock = SETTINGS_CLOCK_12H;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	settings_encode(&in, 3, rec);
	rec[5] = 12;
	uint32_t crc = crc_of(rec, 12);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	uint32_t seq;
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.baud, 4);
	CHECK_EQ(out.clock, SETTINGS_CLOCK_24H);

	in.clock_seconds = 1;
	in.clock_date = SETTINGS_DATE_SHORT;
	settings_encode(&in, 4, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.clock, SETTINGS_CLOCK_12H);
	CHECK_EQ(out.clock_seconds, 1);
	CHECK_EQ(out.clock_date, SETTINGS_DATE_SHORT);
	// They are not SET-UP's rows: those are the main page's fields, in
	// order but Flow control after Data/parity/stop, USB log last; the clock's, Bell and the sound's are the
	// Clock and sound panel's.
	unsigned main = 0;
	for (unsigned f = 0; f < SETTINGS_FIELDS; ++f) {
		bool panel = (f >= offsetof(settings_t, clock) && f <= offsetof(settings_t, bell))
			|| (f >= offsetof(settings_t, sound_level) && f <= offsetof(settings_t, sound_stereo));
		bool hidden = f == offsetof(settings_t, display_was);
		bool video = f == offsetof(settings_t, columns) || f == offsetof(settings_t, colors) ||
			f == offsetof(settings_t, palette) || f == offsetof(settings_t, blank_after) ||
			f == offsetof(settings_t, display);
		bool printer = f >= offsetof(settings_t, printer) && f <= offsetof(settings_t, printer_idle);
		bool telnet = f == offsetof(settings_t, telnet) || f == offsetof(settings_t, call_proto);
		CHECK_EQ(settings_fields[f].page, panel ? SETTINGS_PAGE_CLOCK : hidden ? SETTINGS_PAGE_NONE
			: printer ? SETTINGS_PAGE_PRINTER : telnet ? SETTINGS_PAGE_TELNET
			: video ? SETTINGS_PAGE_VIDEO : SETTINGS_PAGE_MAIN);
		// The set-up frame's now (bd o62.5): on no page of SET-UP's.
		bool frame = f == offsetof(settings_t, status_line) || f == offsetof(settings_t, usb_log);
		hidden = hidden || printer || telnet || video || frame; // not on SET-UP's rows
		main += !panel && !hidden;
		// Each main-page field on one row.
		unsigned rows = 0;
		for (unsigned row = 0; row < SETTINGS_MAIN_FIELDS; ++row) {
			rows += settings_main_field(row) == f;
		}
		CHECK_EQ(rows, panel || hidden ? 0u : 1u);
	}
	CHECK_EQ(main, SETTINGS_MAIN_FIELDS);
	// The rows' order: the line's settings together (the Port first in
	// WIFI_MODEM builds, which the tests are), the Z80's speed under Mode.
	static const uint8_t order[] = {offsetof(settings_t, backspace), offsetof(settings_t, local_echo),
#if WIFI_MODEM
		offsetof(settings_t, port),
#endif
		offsetof(settings_t, baud), offsetof(settings_t, framing), offsetof(settings_t, flow),
		offsetof(settings_t, newline), offsetof(settings_t, mode),
		offsetof(settings_t, cpu_speed), offsetof(settings_t, term_type), offsetof(settings_t, charset)};
	CHECK_EQ(sizeof order, SETTINGS_MAIN_FIELDS);
	for (unsigned row = 0; row < sizeof order; ++row) {
		CHECK_EQ(settings_main_field(row), order[row]);
	}
	CHECK_EQ(settings_main_field(SETTINGS_MAIN_FIELDS - 1), offsetof(settings_t, charset));
	CHECK_EQ(settings_main_field(SETTINGS_MAIN_FIELDS), SETTINGS_FIELDS); // past the rows
}

// Display (bd cpx.6): the build's default (1024x600 on the host) unless
// saved; records from before it (21 bytes) get that, as do values out of
// range; on the Video panel. display_was, after it, is not shown.
static void test_display_setting(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.display, SETTINGS_DISPLAY_1024);
	CHECK(strcmp(settings_display_name(in.display), "1024x600") == 0);
	in.display = SETTINGS_DISPLAY_800;
	CHECK(strcmp(settings_display_name(in.display), "800x600") == 0);
	settings_encode(&in, 3, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.display, SETTINGS_DISPLAY_800);
	// An older record, without it, with its own CRC.
	rec[5] = offsetof(settings_t, display);
	uint32_t crc = crc_of(rec, offsetof(settings_t, display));
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.display, SETTINGS_DISPLAY_1024);
	in.display = 9;
	settings_encode(&in, 4, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.display, SETTINGS_DISPLAY_1024);
	const settings_field_t *f = &settings_fields[offsetof(settings_t, display)];
	CHECK(strcmp(f->name, "Display") == 0);
	// Every mode is kept, also as the one before, by the same name, never
	// the "none" value; those after it have 80 columns whatever is saved.
	const settings_field_t *was = &settings_fields[offsetof(settings_t, display_was)];
	CHECK_EQ(was->n_choices, f->n_choices + 1);
	for (unsigned i = 0; i < f->n_choices; ++i) {
		settings_defaults(&in);
		in.columns = 132;
		in.display = in.display_was = f->values[i];
		settings_encode(&in, 5, rec);
		CHECK(settings_decode(rec, &out, &seq));
		CHECK_EQ(out.display, f->values[i]);
		CHECK_EQ(out.display_was, f->values[i]);
		CHECK(f->values[i] != SETTINGS_DISPLAY_NONE);
		CHECK_EQ(was->values[i + 1], f->values[i]);
		CHECK(strcmp(was->labels[i + 1], f->labels[i]) == 0);
		CHECK(strcmp(settings_display_name(f->values[i]), f->labels[i]) == 0);
		CHECK_EQ(settings_columns(&out), i < 2 ? 132 : 80);
		const char *fixed = settings_field_fixed(&out, offsetof(settings_t, columns));
		CHECK(i < 2 ? !fixed : fixed && strcmp(fixed, f->labels[i]) == 0);
		CHECK_EQ(out.columns, 132); // kept for a wider mode
	}
	CHECK_EQ(f->page, SETTINGS_PAGE_VIDEO);
	// The mode before an unconfirmed change: none unless saved, kept
	// through a record, not shown.
	settings_defaults(&in);
	CHECK_EQ(in.display_was, SETTINGS_DISPLAY_NONE);
	in.display_was = SETTINGS_DISPLAY_800;
	settings_encode(&in, 5, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.display_was, SETTINGS_DISPLAY_800);
	in.display_was = 7;
	settings_encode(&in, 6, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.display_was, SETTINGS_DISPLAY_NONE);
	CHECK_EQ(settings_fields[offsetof(settings_t, display_was)].page, SETTINGS_PAGE_NONE);
}

// Bell: level 3 unless saved; records from before it (15 bytes) get that,
// and every level up to SETTINGS_BELL_MAX is kept.
static void test_bell_setting(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.bell, SETTINGS_BELL_DEFAULT);
	in.bell = SETTINGS_BELL_MAX;
	settings_encode(&in, 1, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.bell, SETTINGS_BELL_MAX);
	in.bell = SETTINGS_BELL_OFF;
	settings_encode(&in, 1, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.bell, SETTINGS_BELL_OFF);
	rec[5] = 15;
	uint32_t crc = crc_of(rec, 15);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.bell, SETTINGS_BELL_DEFAULT);
}

// Sound chip 7 and the DAC fitted unless saved; records from before them
// (17 bytes) get that; Sound DAC is 0 or 1.
static void test_sound_settings(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.sound_level, SETTINGS_SOUND_DEFAULT);
	CHECK_EQ(in.sound_dac, 1);
	in.sound_level = SETTINGS_SOUND_MAX;
	in.sound_dac = 0;
	settings_encode(&in, 1, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.sound_level, SETTINGS_SOUND_MAX);
	CHECK_EQ(out.sound_dac, 0);
	rec[5] = 17;
	uint32_t crc = crc_of(rec, 17);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.sound_level, SETTINGS_SOUND_DEFAULT);
	CHECK_EQ(out.sound_dac, 1);
}

// Flow control: none unless saved; records from before it (20 bytes) get
// that; RTS/CTS and XON/XOFF are kept.
static void test_flow_setting(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.flow, SETTINGS_FLOW_NONE);
	for (uint8_t f = SETTINGS_FLOW_RTSCTS; f <= SETTINGS_FLOW_XONXOFF; ++f) {
		in.flow = f;
		settings_encode(&in, 3, rec);
		CHECK(settings_decode(rec, &out, &seq));
		CHECK_EQ(out.flow, f);
	}
	// An older record, one byte shorter, with its own CRC.
	settings_encode(&in, 3, rec);
	rec[5] = 20;
	uint32_t crc = crc_of(rec, 20);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.flow, SETTINGS_FLOW_NONE);
	// Out of range: the default.
	in.flow = 7;
	settings_encode(&in, 4, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.flow, SETTINGS_FLOW_NONE);
}

// Telnet (bd xir.10): off, no type, no host unless saved; the two texts in
// the second block, which older records (erased there) or a bad CRC leave
// empty, without touching the printer's target.
static void test_telnet_settings(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.telnet, SETTINGS_TELNET_OFF);
	CHECK_EQ(in.telnet_type[0], '\0');
	CHECK_EQ(in.telnet_host[0], '\0');
	in.telnet = SETTINGS_TELNET_AUTO;
	settings_set_telnet_type(&in, "vt102");
	settings_set_telnet_host(&in, "bbs.example.org:2323");
	settings_set_target(&in, "printer:631/ipp");
	settings_encode(&in, 3, rec);
	CHECK_EQ(rec[SETTINGS_TEXT2_OFFSET], 'U');
	CHECK_EQ(rec[SETTINGS_TEXT2_OFFSET + 1], 5 + 1 + 20);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	// No type, only a host; then both at their longest.
	settings_set_telnet_type(&in, "");
	settings_encode(&in, 4, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	char long_text[100];
	memset(long_text, 'y', sizeof long_text - 1);
	long_text[sizeof long_text - 1] = '\0';
	long_text[5] = ' '; // no spaces in either
	settings_set_telnet_type(&in, long_text);
	settings_set_telnet_host(&in, long_text);
	CHECK_EQ(strlen(in.telnet_type), SETTINGS_TYPE_MAX);
	CHECK_EQ(strlen(in.telnet_host), SETTINGS_HOST_MAX);
	CHECK(strchr(in.telnet_host, ' ') == NULL);
	settings_set_target(&in, long_text);
	settings_encode(&in, 5, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	// A bad CRC: both empty, the printer's target kept.
	rec[SETTINGS_TEXT2_OFFSET + 8] ^= 1;
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.telnet_type[0], '\0');
	CHECK_EQ(out.telnet_host[0], '\0');
	CHECK(strcmp(out.printer_target, in.printer_target) == 0);
	CHECK_EQ(out.telnet, SETTINGS_TELNET_AUTO);
	// Older firmware's record: 26 fields, erased from the payload's end.
	settings_encode(&in, 6, rec);
	memset(rec + 16 + 26, 0xff, SETTINGS_TEXT_OFFSET - 16 - 26);
	rec[5] = 26;
	uint32_t crc = crc_of(rec, 26);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.telnet, SETTINGS_TELNET_OFF);
	CHECK_EQ(out.telnet_host[0], '\0');
	CHECK(strcmp(out.printer_target, in.printer_target) == 0);
}

// The printer (bd wt6.4): off, text, 30 s and no target unless saved; the
// target in the text block at the page's end, which records without one
// (erased there: older firmware's) or with a bad CRC leave at "".
static void test_printer_settings(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.printer, SETTINGS_PRINTER_OFF);
	CHECK_EQ(in.printer_text, 1);
	CHECK_EQ(in.printer_idle, SETTINGS_PRINTER_IDLE_DEFAULT);
	CHECK_EQ(in.printer_target[0], '\0');
	in.printer = SETTINGS_PRINTER_IPP;
	in.printer_text = 0;
	in.printer_idle = 120;
	settings_set_target(&in, "192.168.1.10:631/ipp/print");
	settings_encode(&in, 9, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	CHECK(strcmp(out.printer_target, "192.168.1.10:631/ipp/print") == 0);
	CHECK_EQ(rec[SETTINGS_TEXT_OFFSET], 'T');
	CHECK_EQ(rec[SETTINGS_TEXT_OFFSET + 1], 26);
	// The longest target fills the page; longer is cut, control bytes dropped.
	char long_target[100];
	memset(long_target, 'x', sizeof long_target - 1);
	long_target[sizeof long_target - 1] = '\0';
	long_target[3] = '\r';
	settings_set_target(&in, long_target);
	CHECK_EQ(strlen(in.printer_target), SETTINGS_TARGET_MAX);
	CHECK(strchr(in.printer_target, '\r') == NULL);
	settings_encode(&in, 10, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(strcmp(in.printer_target, out.printer_target) == 0);
	CHECK_EQ(rec[SETTINGS_PAGE0_SIZE - 1], 'x'); // the text block ends page 0
	// A bad text CRC: the target's default, the rest as saved.
	rec[SETTINGS_TEXT_OFFSET + 10] ^= 1;
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.printer_target[0], '\0');
	CHECK_EQ(out.printer_idle, 120);
	// Older firmware's record: 23 fields, the page's end erased.
	settings_encode(&in, 11, rec);
	memset(rec + 16 + 23, 0xff, SETTINGS_RECORD_SIZE - 16 - 23);
	rec[5] = 23;
	uint32_t crc = crc_of(rec, 23);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.printer, SETTINGS_PRINTER_OFF);
	CHECK_EQ(out.printer_idle, SETTINGS_PRINTER_IDLE_DEFAULT);
	CHECK_EQ(out.printer_target[0], '\0');
	// Out of range (2 was raw TCP, dropped): the default.
	in.printer = 2;
	settings_encode(&in, 13, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.printer, SETTINGS_PRINTER_OFF);
	in.printer = 9;
	in.printer_idle = 7;
	settings_encode(&in, 12, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.printer, SETTINGS_PRINTER_OFF);
	CHECK_EQ(out.printer_idle, SETTINGS_PRINTER_IDLE_DEFAULT);
}

// Stereo: mono unless saved; records from before it (19 bytes) get mono.
static void test_stereo_setting(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.sound_stereo, SETTINGS_STEREO_MONO);
	in.sound_stereo = SETTINGS_STEREO_ACB;
	settings_encode(&in, 1, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.sound_stereo, SETTINGS_STEREO_ACB);
	rec[5] = 19;
	uint32_t crc = crc_of(rec, 19);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.sound_stereo, SETTINGS_STEREO_MONO);
}

// USB log: off unless saved; records from before it (16 bytes) get off,
// and a value it cannot take too.
static void test_usb_log_setting(void) {
	settings_t in, out;
	settings_defaults(&in);
	CHECK_EQ(in.usb_log, SETTINGS_USB_LOG_OFF);
	in.usb_log = SETTINGS_USB_LOG_SD;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_encode(&in, 1, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.usb_log, SETTINGS_USB_LOG_SD);
	rec[5] = 16;
	uint32_t crc = crc_of(rec, 16);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.usb_log, SETTINGS_USB_LOG_OFF);
	in.usb_log = 7;
	settings_encode(&in, 2, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.usb_log, SETTINGS_USB_LOG_OFF);
}

static void test_term_type(void) {
	settings_t in, out;
	settings_defaults(&in);
	CHECK_EQ(in.term_type, SETTINGS_TERM_VT100);
	in.term_type = SETTINGS_TERM_VT52;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	settings_encode(&in, 1, rec);
	uint32_t seq;
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.term_type, SETTINGS_TERM_VT52);
	in.term_type = SETTINGS_TERM_ADM3A;
	settings_encode(&in, 2, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.term_type, SETTINGS_TERM_ADM3A);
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
	CHECK_EQ(settings_in_use(&s).charset, SETTINGS_CHARSET_LATIN1);
	CHECK_EQ(s.charset, SETTINGS_CHARSET_UTF8); // kept for terminal mode
	s.mode = SETTINGS_MODE_TERMINAL;
	s.charset = SETTINGS_CHARSET_LATIN1;
	CHECK(!settings_utf8(&s));
	CHECK(settings_field_fixed(&s, charset) == NULL);
}

// The Z80's speed (bd c0e.7): free running unless saved, for CP/M mode only;
// records from before it, and values that are no choice, run free.
static void test_cpu_speed(void) {
	const unsigned speed = offsetof(settings_t, cpu_speed);
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.cpu_speed, SETTINGS_SPEED_FREE);
	CHECK(settings_field_fixed(&in, speed) != NULL);
	in.mode = SETTINGS_MODE_CPM;
	CHECK(settings_field_fixed(&in, speed) == NULL);
	const settings_field_t *f = &settings_fields[speed];
	for (unsigned i = 0; i < f->n_choices; ++i) {
		in.cpu_speed = f->values[i];
		settings_encode(&in, 1, rec);
		CHECK(settings_decode(rec, &out, &seq));
		CHECK_EQ(out.cpu_speed, f->values[i]);
		if (i) { // the values are MHz
			CHECK_EQ(atoi(f->labels[i]), f->values[i]);
		}
	}
	rec[5] = (uint8_t)speed; // an older record, with its own CRC
	uint32_t crc = crc_of(rec, speed);
	for (unsigned i = 0; i < 4; ++i) {
		rec[12 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.cpu_speed, SETTINGS_SPEED_FREE);
	in.cpu_speed = 3;
	settings_encode(&in, 2, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.cpu_speed, SETTINGS_SPEED_FREE);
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
	s.baud = 13; // past the list: the default
	CHECK_EQ(settings_baud_rate(&s), 115200);
	// SET-UP lists it by rate, between 57600 and 115200.
	const settings_field_t *f = &settings_fields[offsetof(settings_t, baud)];
	CHECK_EQ(f->n_choices, 13);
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
	// Every field's labels and values line up and the defaults are choices.
	settings_defaults(&s);
	for (unsigned i = 0; i < SETTINGS_FIELDS; ++i) {
		bool found = false;
		for (unsigned c = 0; c < settings_fields[i].n_choices; ++c) {
			CHECK(settings_fields[i].labels[c] != NULL);
			found |= settings_fields[i].values[c] == *settings_field(&s, i);
		}
		CHECK(found);
	}
}

// The WiFi network (bd xir.17.1): in page 1 of the two-page record, which
// leaves page 0 as the one-page record was; records from before it (page 1
// erased) or with a bad block there decode with no network, the rest kept.
static void test_wifi_settings(void) {
	settings_t in, out, plain;
	uint8_t rec[SETTINGS_RECORD_SIZE], rec_plain[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.wifi_ssid[0], '\0');
	CHECK_EQ(in.wifi_password[0], '\0');
	settings_set_telnet_host(&in, "bbs.example.org");
	settings_set_target(&in, "printer:631/ipp");
	plain = in;
	settings_set_wifi_ssid(&in, "My Home Net");
	settings_set_wifi_password(&in, "p@ss word 123");
	settings_encode(&in, 7, rec);
	CHECK_EQ(rec[SETTINGS_NET_OFFSET], 'N');
	CHECK_EQ(rec[SETTINGS_NET_OFFSET + 1], 11 + 1 + 13 + 2); // two empty SSH parts
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	// The SSH login after the network (bd xir.17.12).
	settings_set_ssh_user(&in, "jo e");
	settings_set_ssh_password(&in, "pass: word");
	CHECK(strcmp(in.ssh_user, "joe") == 0); // no spaces in a user
	in.call_proto = SETTINGS_PROTO_SSH;
	settings_encode(&in, 7, rec);
	CHECK_EQ(rec[SETTINGS_NET_OFFSET + 1], 11 + 1 + 13 + 1 + 3 + 1 + 10);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	CHECK_EQ(out.call_proto, SETTINGS_PROTO_SSH);
	settings_set_ssh_user(&in, "");
	settings_set_ssh_password(&in, "");
	in.call_proto = SETTINGS_PROTO_TELNET;
	settings_encode(&in, 7, rec);
	// Page 0 does not depend on the network.
	settings_encode(&plain, 7, rec_plain);
	CHECK(memcmp(rec, rec_plain, SETTINGS_PAGE0_SIZE) == 0);
	CHECK_EQ(SETTINGS_NET_OFFSET, SETTINGS_PAGE0_SIZE);
	// Older firmware's record: page 1 erased.
	memset(rec + SETTINGS_PAGE0_SIZE, 0xff, SETTINGS_RECORD_SIZE - SETTINGS_PAGE0_SIZE);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(out.wifi_ssid[0], '\0');
	CHECK_EQ(out.wifi_password[0], '\0');
	CHECK(strcmp(out.telnet_host, "bbs.example.org") == 0);
	CHECK(strcmp(out.printer_target, "printer:631/ipp") == 0);
	// A torn page 1 (bad CRC): no network, the rest kept.
	settings_encode(&in, 8, rec);
	rec[SETTINGS_NET_OFFSET + 7] ^= 1;
	CHECK(settings_decode(rec, &out, &seq));
	CHECK_EQ(seq, 8);
	CHECK_EQ(out.wifi_ssid[0], '\0');
	CHECK(strcmp(out.telnet_host, "bbs.example.org") == 0);
	// Cut at their limits; control bytes dropped.
	char long_text[100];
	memset(long_text, 'w', sizeof long_text - 1);
	long_text[sizeof long_text - 1] = '\0';
	long_text[3] = ' ';
	long_text[4] = '\t';
	settings_set_wifi_ssid(&in, long_text);
	settings_set_wifi_password(&in, long_text);
	CHECK_EQ(strlen(in.wifi_ssid), SETTINGS_SSID_MAX);
	CHECK_EQ(strlen(in.wifi_password), SETTINGS_PASSWORD_MAX);
	CHECK(strchr(in.wifi_ssid, '\t') == NULL);
	CHECK_EQ(in.wifi_ssid[3], ' ');
	settings_encode(&in, 9, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	CHECK_EQ(rec[SETTINGS_ADDR_OFFSET - 1], 0xff); // the longest network block stops short of the addresses
	// A later firmware's block with more parts: the first four are read.
	static const char later[] = "lab\0secret12\0" "me\0" "pw\0" "10.0.0.5";
	uint8_t *n = rec + SETTINGS_NET_OFFSET;
	memset(n, 0xff, SETTINGS_RECORD_SIZE - SETTINGS_NET_OFFSET);
	n[0] = 'N';
	n[1] = sizeof later - 1;
	memcpy(n + 6, later, sizeof later - 1);
	uint32_t crc = crc32_update(0, n + 6, sizeof later - 1);
	for (unsigned i = 0; i < 4; ++i) {
		n[2 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(strcmp(out.wifi_ssid, "lab") == 0);
	CHECK(strcmp(out.wifi_password, "secret12") == 0);
	CHECK(strcmp(out.ssh_user, "me") == 0);
	CHECK(strcmp(out.ssh_password, "pw") == 0);
	// No NUL at all: the SSID only.
	n[1] = 3;
	crc = crc32_update(0, n + 6, 3);
	for (unsigned i = 0; i < 4; ++i) {
		n[2 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(strcmp(out.wifi_ssid, "lab") == 0);
	CHECK_EQ(out.wifi_password[0], '\0');
	CHECK_EQ(out.ssh_user[0], '\0');
	// An older block: the SSID and password only, no SSH login.
	n[1] = 12;
	crc = crc32_update(0, n + 6, 12);
	for (unsigned i = 0; i < 4; ++i) {
		n[2 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(strcmp(out.wifi_password, "secret12") == 0);
	CHECK_EQ(out.ssh_user[0], '\0');
	CHECK_EQ(out.ssh_password[0], '\0');
}

static bool ipv4_zero_all(const uint8_t a[SETTINGS_ADDRESSES][4]) {
	for (unsigned i = 0; i < SETTINGS_ADDRESSES; ++i) {
		for (unsigned j = 0; j < 4; ++j) {
			if (a[i][j]) {
				return false;
			}
		}
	}
	return true;
}

// Static addressing (bd xir.17.8): the address block at page 1's end;
// without one (older firmware's records, a torn block), DHCP.
static void test_wifi_address(void) {
	settings_t in, out;
	uint8_t rec[SETTINGS_RECORD_SIZE];
	uint32_t seq;
	settings_defaults(&in);
	CHECK_EQ(in.wifi_addressing, SETTINGS_ADDRESSING_DHCP);
	CHECK(!settings_static_ip(&in));
	settings_set_wifi_ssid(&in, "Home Net");
	in.wifi_addressing = SETTINGS_ADDRESSING_STATIC;
	static const uint8_t addr[SETTINGS_ADDRESSES][4] = {{192, 168, 1, 77}, {255, 255, 255, 0}, {192, 168, 1, 1},
		{1, 1, 1, 1}};
	memcpy(in.wifi_address, addr, sizeof addr);
	settings_encode(&in, 3, rec);
	CHECK_EQ(rec[SETTINGS_ADDR_OFFSET], 'A');
	CHECK_EQ(rec[SETTINGS_RECORD_SIZE - 1], 1); // the DNS server's last byte
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(&in, &out, sizeof in) == 0);
	CHECK(settings_static_ip(&out));
	CHECK_EQ(out.wifi_address[SETTINGS_ADDR_GATEWAY][3], 1);
	// A torn block: DHCP, the network kept.
	rec[SETTINGS_ADDR_OFFSET + 8] ^= 1;
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(!settings_static_ip(&out));
	CHECK(ipv4_zero_all(out.wifi_address));
	CHECK(strcmp(out.wifi_ssid, "Home Net") == 0);
	// Erased (a record from before it): DHCP.
	memset(rec + SETTINGS_ADDR_OFFSET, 0xff, SETTINGS_ADDR_SIZE);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(!settings_static_ip(&out));
	// An addressing value we do not know: DHCP.
	settings_encode(&in, 4, rec);
	uint8_t *a = rec + SETTINGS_ADDR_OFFSET;
	a[5] = 7;
	uint32_t crc = crc32_update(0, a + 5, SETTINGS_ADDR_SIZE - 5);
	for (unsigned i = 0; i < 4; ++i) {
		a[1 + i] = (uint8_t)(crc >> 8 * i);
	}
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(!settings_static_ip(&out));
	// DHCP keeps the static addresses for the next time.
	in.wifi_addressing = SETTINGS_ADDRESSING_DHCP;
	settings_encode(&in, 5, rec);
	CHECK(settings_decode(rec, &out, &seq));
	CHECK(memcmp(out.wifi_address, addr, sizeof addr) == 0);
}

int main(void) {
	RUN(test_round_trip);
	RUN(test_erased_flash_gives_defaults);
	RUN(test_corruption_is_rejected);
	RUN(test_newest_wins_and_next_alternates);
	RUN(test_sequence_wraps);
	RUN(test_bad_value_keeps_default);
	RUN(test_clock_settings);
	RUN(test_bell_setting);
	RUN(test_sound_settings);
	RUN(test_stereo_setting);
	RUN(test_flow_setting);
	RUN(test_printer_settings);
	RUN(test_display_setting);
	RUN(test_usb_log_setting);
	RUN(test_older_record);
	RUN(test_retired_wide80);
	RUN(test_telnet_settings);
	RUN(test_wifi_settings);
	RUN(test_wifi_address);
	RUN(test_term_type);
	RUN(test_columns_in_use);
	RUN(test_charset);
	RUN(test_cpu_speed);
	RUN(test_line_and_colors);
	return tests_done();
}
