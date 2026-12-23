// letni-pc's disk of other people's DOS video tests (test/dostests, bd
// adn.18.10), run here through FreeDOS: VGATEST's screens in the modes the
// renderer draws, and that the CGA Compatibility Tester starts. Text: the
// size each of VGATEST's modes should have, and the picture against the
// model of a VGA (pc_text_diffs). Graphics: points of its palette and test
// card screens. What the renderer does not do yet (split screen, panning:
// bd adn.5.7) is not looked at.

#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "pc.h"
#include "pc_host.h"
#include "test.h"

enum { KEY_ENTER = 0x28, KEY_ESC = 0x29 };

static void run_ms(unsigned ms) {
	const uint64_t end = pc_now_us + ms * 1000u;
	while (pc_now_us < end) {
		pc_run(1000);
		if (pc_halted()) {
			pc_now_us += 500;
		}
	}
}

static void press(uint8_t usage) {
	pc_press(usage);
	run_ms(60);
}

static void type(const char *s) { // small letters and digits
	for (; *s; ++s) {
		press((uint8_t)(*s >= 'a' ? 0x04 + *s - 'a' : *s == '0' ? 0x27 : 0x1e + *s - '1'));
	}
}

// To the prompt, and from it into a program (its name in small letters).
static bool run_program(const char *name, const char *title) {
	if (!pc_card_image(PC_DOSTEST_IMG, "DOSTEST")) {
		CHECK(!"DOSTEST.IMG");
		return false;
	}
	pc_start(0);
	bool ok = pc_run_until("VGATSRC.ZIP", 20) && pc_run_until("C:\\>", 5);
	if (ok) {
		for (const char *c = name; *c; ++c) {
			if (*c == '_') {
				key_event_t shift = {.usage = 0xe1, .down = true};
				pc_key(NULL, &shift);
				press(0x2d);
				shift.down = false;
				pc_key(NULL, &shift);
			} else {
				type((const char[]){*c, 0});
			}
		}
		press(KEY_ENTER);
		ok = pc_run_until(title, 20);
	}
	CHECK(ok);
	return ok;
}

// To VGATEST's list of modes for a demo: its menu's keys.
static bool start(const char *keys, const char *title) {
	if (!run_program("vgatest0", "VGA modes test")) {
		return false;
	}
	type(keys);
	const bool ok = pc_run_until(title, 5);
	CHECK(ok);
	return ok;
}

static void text_modes(unsigned first, unsigned count) {
	static const struct {
		const char *keys;
		uint8_t cols, rows, char_h;
	} modes[] = {
		// VGATEST asks for 200 lines in 01 and 03, 350 in a1, a3, 07 and 1a:
		// 8 and 14 lines a character, and 43 rows. SeaBIOS's VGA BIOS sets
		// 400 whatever INT 10h AH=12h BL=30h said (bd adn.5.8).
		{"01", 40, 25, 16}, {"a1", 40, 25, 16}, {"b1", 40, 25, 16}, {"c1", 40, 25, 16}, {"03", 80, 25, 16},
		{"a3", 80, 25, 16}, {"b3", 80, 25, 16}, {"c3", 80, 25, 16}, {"07", 80, 25, 16}, {"a7", 80, 25, 16},
		{"11", 40, 30, 8}, {"1a", 80, 50, 8}, {"1b", 80, 50, 8}, {"1c", 80, 28, 14}, {"1d", 80, 30, 16},
		{"1e", 80, 34, 14}, {"1f", 80, 60, 8},
	};
	if (!start("tf", "TEXT modes")) {
		return;
	}
	for (unsigned i = first; i < first + count && i < sizeof modes / sizeof modes[0]; ++i) {
		const int before = test_failures;
		type(modes[i].keys);
		CHECK(pc_run_until("Foreground", 10));
		run_ms(100);
		const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
		CHECK_EQ(t->cols, modes[i].cols);
		CHECK_EQ(t->rows, modes[i].rows);
		CHECK_EQ(t->char_h, modes[i].char_h);
		CHECK_EQ(pc_text_diffs(&pc_video(800, 600, 24)->text), 0);
		CHECK_EQ(pc_text_diffs(&pc_video(640, 480, 19)->text), 0);
		if (test_failures != before) {
			fprintf(stderr, "  ^ VGATEST's text mode %s\n", modes[i].keys);
		}
		press(KEY_ESC);
		CHECK(pc_run_until("TEXT modes", 10));
	}
}

static void test_text_bios(void) {
	text_modes(0, 10);
}

static void test_text_tweaked(void) {
	text_modes(10, 7);
}

// The color shown for the guest's pixel (x, y) of a w x h mode, at 800x600.
static uint16_t shown(unsigned w, unsigned h, unsigned x, unsigned y) {
	static uint32_t line[512];
	const unsigned xs = w == 320 ? 2 : 1, ys = h == 200 ? 2 : 1;
	const unsigned px = (800 - w * xs) / 2 + x * xs, py = (576 - h * ys) / 2 + y * ys;
	gfx_vga_line(pc_video(800, 600, 24), line, NULL, py);
	return (uint16_t)(line[px / 2] >> (px & 1) * 16);
}

typedef struct {
	const char *keys; // the mode
	uint16_t w, h;
	struct {
		uint16_t x, y, color;
	} at[5];
} picture_t;

#define CYAN 0x57ff
#define MAGENTA 0xfabf
#define WHITE 0xffff
#define GRAY 0xad55

static void pictures(const char *keys, const picture_t *p, unsigned n) {
	if (!start(keys, "GRAPHICS modes")) {
		return;
	}
	for (; n; --n, ++p) {
		type(p->keys);
		unsigned bad = 1;
		for (unsigned tries = 0; bad && tries < 40; ++tries) { // drawn within 10 s
			run_ms(250);
			bad = 0;
			for (unsigned i = 0; i < 5; ++i) {
				bad += shown(p->w, p->h, p->at[i].x, p->at[i].y) != p->at[i].color;
			}
		}
		CHECK_EQ(bad, 0);
		for (unsigned i = 0; bad && i < 5; ++i) {
			fprintf(stderr, "  mode %s (%u, %u): %04x, not %04x\n", p->keys, p->at[i].x, p->at[i].y,
				shown(p->w, p->h, p->at[i].x, p->at[i].y), p->at[i].color);
		}
		press(KEY_ESC);
		CHECK(pc_run_until("GRAPHICS modes", 10));
	}
}

static void test_palette(void) {
	static const picture_t p[] = {
		{"04", 320, 200, {{300, 25, 0}, {300, 75, CYAN}, {300, 125, MAGENTA}, {300, 175, WHITE}, {0, 25, WHITE}}},
		{"06", 640, 200, {{600, 50, 0}, {600, 95, 0}, {600, 105, WHITE}, {600, 150, WHITE}, {0, 25, WHITE}}},
	};
	pictures("gp", p, 2);
}

static void test_card(void) {
	static const picture_t p[] = {
		{"04", 320, 200, {{0, 0, WHITE}, {108, 60, 0}, {143, 60, CYAN}, {180, 60, MAGENTA}, {213, 60, WHITE}}},
		{"06", 640, 200, {{0, 0, WHITE}, {285, 45, 0}, {355, 45, WHITE}, {285, 80, WHITE}, {355, 80, 0}}},
		{"0f", 640, 350, {{0, 0, GRAY}, {225, 110, 0}, {290, 110, GRAY}, {350, 110, 0}, {412, 110, GRAY}}},
	};
	pictures("gt", p, 3);
}

// The CGA Compatibility Tester: past its terms to its menu.
static void test_cga_comp(void) {
	if (!run_program("cga_comp", "Do you agree to these terms?")) {
		return;
	}
	press(KEY_ENTER);
	CHECK(pc_run_until("Monitor Calibration", 5));
	CHECK_EQ(pc_text_diffs(&pc_video(800, 600, 24)->text), 0);
}

int main(void) {
	if (!pc_host_begin()) {
		return 1;
	}
	// DOS programs wait for keys and time without halting: some 5 million
	// instructions a second, still more than a board's.
	pc_clock_step_us = 40;
	RUN(test_text_bios);
	RUN(test_text_tweaked);
	RUN(test_palette);
	RUN(test_card);
	RUN(test_cga_comp);
	pc_host_end();
	return tests_done();
}
