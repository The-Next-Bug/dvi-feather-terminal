// The TRS-80's keyboard (src/trs80/trs80_keyboard.c, bd k3o.5): USB keys
// typed at programs that scan the matrix as the machine's do.

#include <stdio.h>
#include <string.h>

#include "test.h"
#include "trs80_internal.h"
#include "trs80_typing.h"

static uint8_t rom[TRS80_ROM_SIZE], ram[64 * 1024];
static uint64_t now_us;

static uint64_t clock_us(void) {
	return now_us;
}

static void boot(void) {
	static const uint8_t code[] = {0x18, 0xfe}; // JR $
	memset(rom, 0xff, sizeof rom);
	memcpy(rom, code, sizeof code);
	trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = 64});
}

static void run_us(unsigned us) {
	for (; us; us -= us < 1000 ? us : 1000) {
		now_us += us < 1000 ? us : 1000;
		trs80_run(1000);
	}
}

// ---- a driver like the ROM's: the rows 0-6 compared with the last look, a
// new key looked at again and then decoded with Shift.

static uint8_t before[7];
static char typed[256];
static unsigned n_typed, doubles;

static char decode(unsigned row, unsigned bit, bool shift) {
	static const char low[] = "@abcdefghijklmnopqrstuvwxyz[\\]^_0123456789:;,-./\n\f\x1b^v\b\t ";
	static const char high[] = "`ABCDEFGHIJKLMNOPQRSTUVWXYZ{|}~?=!\"#$%&'()*+<=>?\n\f\x1b^v\b\t ";
	return (shift ? high : low)[row * 8 + bit];
}

static void scan(void) {
	for (unsigned row = 0; row < 7; ++row) {
		uint8_t now = trs80_keyboard_read((uint8_t)(1u << row));
		uint8_t new = now & (uint8_t)~before[row];
		before[row] = now;
		if (!new) {
			continue;
		}
		run_us(12000); // the debounce: still there?
		if (!(trs80_keyboard_read((uint8_t)(1u << row)) & new)) {
			++doubles;
			continue;
		}
		const bool shift = trs80_keyboard_read(0x80) & 3;
		if (n_typed < sizeof typed - 1) {
			typed[n_typed++] = decode(row, (unsigned)__builtin_ctz(new), shift);
			typed[n_typed] = 0;
		}
		doubles += (new & (new - 1)) != 0;
		return;
	}
}

static void scans(unsigned ms) {
	for (unsigned i = 0; i < ms; i += 10) {
		run_us(10000);
		scan();
	}
}

static void start_typing(void) {
	boot();
	modifiers = 0;
	memset(before, 0, sizeof before);
	typed[0] = 0;
	n_typed = doubles = 0;
}

// Every printable character, Enter, Break, left and right, as typed on a PC.
static void test_characters(void) {
	start_typing();
	char all[128];
	unsigned n = 0;
	for (char c = ' '; c < 127; ++c) {
		all[n++] = c;
	}
	memcpy(all + n, "\n\x1b\b\t", 5);
	for (const char *c = all; *c; ++c) {
		bool shift;
		const uint8_t usage = usage_of(*c, &shift);
		CHECK(usage != 0);
		if (shift) {
			event(SHIFT, true);
			scans(20);
		}
		event(usage, true);
		scans(60);
		event(usage, false);
		if (shift) {
			event(SHIFT, false);
		}
		scans(60);
	}
	CHECK_EQ(strlen(typed), strlen(all));
	CHECK(strcmp(typed, all) == 0);
	CHECK_EQ(doubles, 0);
	CHECK_EQ(trs80_keyboard_read(0xff), 0);
}

// Keys all at once, as a fast typist's or a paste's: none lost, none twice.
static void test_queue(void) {
	start_typing();
	static const char text[] = "10 Print \"A@b\";#1,(2+3)*4'%\n";
	for (const char *c = text; *c; ++c) {
		bool shift;
		const uint8_t usage = usage_of(*c, &shift);
		event(SHIFT, shift);
		event(usage, true);
		event(usage, false);
		if (c - text == 14) {
			scans(2000); // the queue has an end
		}
	}
	event(SHIFT, false);
	scans(3000);
	CHECK(strcmp(typed, text) == 0);
	CHECK_EQ(doubles, 0);
	CHECK_EQ(trs80_keyboard_read(0xff), 0);
}

// One key after the other before the first is up, as people type.
static void test_rolling(void) {
	start_typing();
	event(0x04, true); // a
	scans(50);
	event(0x05, true); // b
	scans(50);
	event(0x04, false);
	event(SHIFT, true);
	event(0x1f, true); // @, while b is still down
	scans(100);
	event(0x05, false);
	event(SHIFT, false);
	event(0x1f, false);
	scans(100);
	CHECK(strcmp(typed, "ab@") == 0);
	CHECK_EQ(trs80_keyboard_read(0xff), 0);
}

// Games: keys held as long as they are, several at once.
static void test_held(void) {
	start_typing();
	event(0x52, true); // up
	event(0x2c, true); // space
	scans(200);
	CHECK_EQ(trs80_keyboard_read(0x40), 0x88);
	scans(2000);
	CHECK_EQ(trs80_keyboard_read(0x40), 0x88);
	event(0x52, false);
	event(0x50, true); // left
	scans(200);
	CHECK_EQ(trs80_keyboard_read(0x40), 0xa0);
	event(0x2a, true); // Backspace, which is left too
	event(0x50, false);
	scans(200);
	CHECK_EQ(trs80_keyboard_read(0x40), 0xa0);
	event(0x2a, false);
	event(0x2c, false);
	scans(200);
	CHECK_EQ(trs80_keyboard_read(0x40), 0);
}

// A key by itself is there at the next look.
static void test_at_once(void) {
	start_typing();
	scans(100);
	event(0x52, true);
	CHECK_EQ(trs80_keyboard_read(0x40), 0x08);
	run_us(60000);
	event(0x52, false);
	CHECK_EQ(trs80_keyboard_read(0x40), 0);
	run_us(15000);
	event(SHIFT, true);
	CHECK_EQ(trs80_keyboard_read(0x80), 1);
	run_us(11000); // Shift is not waited for
	event(0x50, true);
	CHECK_EQ(trs80_keyboard_read(0x40), 0x20);
}

// A press stays 100,000 cycles after the program has looked at its row.
static void test_hold(void) {
	start_typing();
	event(0x04, true);
	event(0x04, false);
	CHECK_EQ(trs80_keyboard_read(0x40), 0); // the Break key only
	run_us(40000);
	CHECK_EQ(trs80_keyboard_read(0x01), 0x02);
	run_us(48000);
	CHECK_EQ(trs80_keyboard_read(0x01), 0x02);
	run_us(3000);
	CHECK_EQ(trs80_keyboard_read(0x01), 0);
}

// A program that looks at one row only, then one that does not look.
static void test_not_seen(void) {
	start_typing();
	event(0x04, true);
	event(0x2c, true);
	for (unsigned i = 0; i < 15; ++i) {
		run_us(10000);
		(void)trs80_keyboard_read(0x40);
	}
	CHECK_EQ(trs80_keyboard_read(0x40), 0x80);

	start_typing();
	for (uint8_t usage = 0x04; usage < 0x1e; ++usage) {
		event(usage, true);
		event(usage, false);
	}
	event(0x52, true);
	(void)trs80_keyboard_read(0x40);
	run_us(300000);
	CHECK_EQ(trs80_keyboard_read(0xff), 0x08); // as they are
	// More than the queue holds.
	for (unsigned i = 0; i < 1000; ++i) {
		event(0x04, true);
		event(0x04, false);
	}
	event(0x52, false);
	scans(8000);
	CHECK_EQ(trs80_keyboard_read(0xff), 0);
}

// Ctrl, Caps Lock and the function keys, and Shift on the keypad, which is
// left alone there.
static void test_row_7(void) {
	start_typing();
	static const struct { uint8_t usage, want; } keys[] = {
		{0xe0, 0x04}, {0xe4, 0x04}, {0xe1, 0x01}, {0xe5, 0x02}, {0x39, 0x08}, {0x3a, 0x10}, {0x3b, 0x20}, {0x3c, 0x40},
	};
	for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
		event(keys[i].usage, true);
		CHECK_EQ(trs80_keyboard_read(0x80), keys[i].want);
		run_us(60000);
		event(keys[i].usage, false);
		CHECK_EQ(trs80_keyboard_read(0x80), 0);
		run_us(60000);
	}
	event(0xe5, true);
	event(0x62, true); // keypad 0
	scans(300);
	CHECK_EQ(trs80_keyboard_read(0x80), 0x02);
	CHECK_EQ(trs80_keyboard_read(0x10), 0x01);
	event(0x62, false);
	event(0x27, true); // ), the machine's Shift+9: the right one will do
	scans(300);
	CHECK_EQ(trs80_keyboard_read(0x80), 0x02);
	CHECK_EQ(trs80_keyboard_read(0x20), 0x02);
	event(0x27, false);
	event(0x1f, true); // @
	scans(300);
	CHECK_EQ(trs80_keyboard_read(0x80), 0);
	event(0x1f, false);
	scans(300);
	CHECK_EQ(trs80_keyboard_read(0x80), 0x02);
	event(0xe7, true); // right GUI and F12: nothing
	event(0x45, true);
	scans(300);
	CHECK_EQ(trs80_keyboard_read(0xff), 0x02);
}

// Either Alt is CLEAR, held as long as it is, with Home's as well: on a
// keyboard whose Home is on another layer, CLEAR+= (TED's exit) is Alt
// held and = typed, which is the machine's Shift and minus.
static void test_alt_is_clear(void) {
	start_typing();
	for (unsigned alt = 0xe2; alt <= 0xe6; alt += 4) {
		event((uint8_t)alt, true);
		scans(100);
		CHECK_EQ(trs80_keyboard_read(0x40), 0x02);
		event(0x2e, true); // =
		scans(300);
		CHECK_EQ(trs80_keyboard_read(0x40), 0x02);
		CHECK_EQ(trs80_keyboard_read(0x20), 0x20); // minus
		CHECK_EQ(trs80_keyboard_read(0x80) & 3, 0x01); // with Shift
		event(0x2e, false);
		event((uint8_t)alt, false);
		scans(300);
		CHECK_EQ(trs80_keyboard_read(0x40), 0);
		CHECK_EQ(trs80_keyboard_read(0x80), 0);
	}
	// Home and Alt together: CLEAR until both are up.
	event(0x4a, true);
	event(0xe2, true);
	scans(100);
	event(0x4a, false);
	scans(100);
	CHECK_EQ(trs80_keyboard_read(0x40), 0x02);
	event(0x4a, true);
	event(0xe2, false);
	scans(100);
	CHECK_EQ(trs80_keyboard_read(0x40), 0x02);
	event(0x4a, false);
	scans(100);
	CHECK_EQ(trs80_keyboard_read(0x40), 0);
}

int main(void) {
	RUN(test_characters);
	RUN(test_queue);
	RUN(test_rolling);
	RUN(test_held);
	RUN(test_at_once);
	RUN(test_hold);
	RUN(test_not_seen);
	RUN(test_row_7);
	RUN(test_alt_is_clear);
	return tests_done();
}
