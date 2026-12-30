// letni-pc's disk of other people's DOS video tests (test/dostests, bd
// adn.18.10), run here through FreeDOS: VGATEST's screens in the modes the
// renderer draws, and that the CGA Compatibility Tester starts. Text: the
// size each of VGATEST's modes should have, and the picture against the
// model of a VGA (pc_text_diffs). Graphics: points of its palette and test
// card screens. Its Split & Pan screens (bd adn.5.14), moved by its keys: text
// against the model, graphics against their own unmoved lines. Our FMTEST,
// listened to. Our tools' floppy (src/pc/tools) used on that disk. And its
// FORMAT, SYS and EDIT: a floppy made that starts the PC.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drives.h"
#include "fm.h"
#include "gfx.h"
#include "pc.h"
#include "pc_host.h"
#include "test.h"

enum { KEY_ENTER = 0x28, KEY_ESC = 0x29, KEY_PAGE_DOWN = 0x4e, KEY_RIGHT = 0x4f, KEY_LEFT = 0x50, KEY_UP = 0x52 };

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

// To the prompt, and a program's name typed (in small letters), without Enter.
static bool type_program(const char *name) {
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
	}
	CHECK(ok);
	return ok;
}

static bool run_program(const char *name, const char *title) {
	if (!type_program(name)) {
		return false;
	}
	press(KEY_ENTER);
	const bool ok = pc_run_until(title, 20);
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
		// 8 and 14 lines a character, and 43 rows.
		{"01", 40, 25, 8}, {"a1", 40, 25, 14}, {"b1", 40, 25, 16}, {"c1", 40, 25, 16}, {"03", 80, 25, 8},
		{"a3", 80, 25, 14}, {"b3", 80, 25, 16}, {"c3", 80, 25, 16}, {"07", 80, 25, 14}, {"a7", 80, 25, 16},
		{"11", 40, 30, 8}, {"1a", 80, 43, 8}, {"1b", 80, 50, 8}, {"1c", 80, 28, 14}, {"1d", 80, 30, 16},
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
// The text picture's next image, against the model.
static unsigned moved_text_diffs(void) {
	unsigned diffs = 0;
	for (unsigned i = 0; i < 2; ++i) {
		gfx_vga_t *v = i ? pc_video(640, 480, 19) : pc_video(800, 600, 24);
		gfx_vga_begin(v);
		diffs += pc_text_diffs(&v->text);
	}
	return diffs;
}

static void test_text_split(void) {
	static const struct {
		const char *keys;
		uint16_t lines; // shown
	} modes[] = {{"c3", 400}, {"07", 350}, {"1a", 350}, {"c1", 400}};
	if (!start("ts", "TEXT modes")) {
		return;
	}
	for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
		const int before = test_failures;
		type(modes[i].keys);
		CHECK(pc_run_until("scanline=", 10));
		run_ms(200);
		const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
		const bool nine = t->cell_w == 9;
		CHECK_EQ(moved_text_diffs(), 0);
		CHECK_EQ(t->view.split, modes[i].lines / 2 + 1);
		CHECK_EQ(t->view.pan, 0);
		press(KEY_PAGE_DOWN);
		for (unsigned k = 0; k < 3; ++k) {
			press(KEY_UP);
		}
		for (unsigned k = 0; k < 4; ++k) { // 9 dots: from 8, none, to 4, five of them
			press(nine ? KEY_LEFT : KEY_RIGHT);
		}
		press(0x57); // keypad +: the start address
		CHECK_EQ(moved_text_diffs(), 0);
		gfx_vga_begin(pc_video(800, 600, 24));
		CHECK_EQ(t->view.split, modes[i].lines / 2 + 2);
		CHECK_EQ(t->view.row, 3);
		CHECK_EQ(t->view.pan, nine ? 5 : 4);
		CHECK_EQ(t->start, 1);
		if (test_failures != before) {
			fprintf(stderr, "  ^ VGATEST's text split in mode %s\n", modes[i].keys);
		}
		press(KEY_ESC);
		CHECK(pc_run_until("TEXT modes", 10));
	}
}

// Guest pixels of a graphics picture's next image.
static uint16_t guest[480][640];

static const gfx_vga_packed_t *guest_image(void) {
	static uint32_t line[2][512];
	gfx_vga_t *v = pc_video(800, 600, 24);
	const gfx_place_t *p = &v->packed.place;
	CHECK(v->packed_shown);
	for (unsigned y = 0; y < 600; ++y) {
		gfx_vga_line(v, line[y & 1], y ? line[~y & 1] : NULL, y);
		const uint16_t *got = (const uint16_t *)(const void *)line[y & 1];
		if (y < p->y0 || (y - p->y0) / p->ys >= p->h) {
			continue;
		}
		for (unsigned x = 0; x < p->w && x < 640; ++x) {
			guest[(y - p->y0) / p->ys][x] = got[p->x0 + x * p->xs];
		}
	}
	return &v->packed;
}

// Lines from `from` on that do not show those from the memory's start on,
// `pan` pixels to the left.
static unsigned lines_moved(unsigned from, unsigned count, unsigned w, unsigned pan, uint16_t unmoved[][640]) {
	unsigned diffs = 0;
	for (unsigned y = 0; y < count; ++y) {
		diffs += memcmp(guest[from + y], &unmoved[y][pan], (w - pan) * sizeof guest[0][0]) != 0;
	}
	return diffs;
}

static void test_graphics_split(void) {
	static uint16_t unmoved[480][640];
	static const char *const modes[] = {"0d", "10", "12", "13", "18"};
	if (!start("gs", "GRAPHICS modes")) {
		return;
	}
	for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
		const int before = test_failures;
		type(modes[i]);
		run_ms(4000); // drawn
		const gfx_vga_packed_t *k = guest_image();
		const unsigned w = k->place.w, h = k->place.h, split = k->view.split, step = k->bpp == 8 ? 2 : 1;
		CHECK_EQ(split, h / 2); // the line before it is compared
		memcpy(unmoved, guest, sizeof unmoved);
		CHECK_EQ(lines_moved(split, h - split, w, 0, unmoved), 0);
		// The numbers on the screen change with each key: the lines below them
		// are looked at (256 colors: each line is two).
		const unsigned from = k->bpp == 8 ? 180 : 90, count = h - split > from ? h - split - from : 0;
		for (unsigned p = 0; p < 4; ++p) {
			press(KEY_RIGHT);
		}
		run_ms(500);
		guest_image();
		CHECK_EQ(k->view.pan, 4 / step);
		CHECK_EQ(lines_moved(from, split > from ? split - from : 0, w, 4 / step, unmoved + from), 0);
		CHECK_EQ(lines_moved(split + from, count, w, 4 / step, unmoved + from), 0);
		press(0x10); // m: the split stands still
		run_ms(500);
		guest_image();
		CHECK(!k->view.split_pans);
		CHECK_EQ(lines_moved(split + from, count, w, 0, unmoved + from), 0);
		if (test_failures != before) {
			fprintf(stderr, "  ^ VGATEST's split in graphics mode %s\n", modes[i]);
		}
		press(KEY_ESC);
		CHECK(pc_run_until("GRAPHICS modes", 10));
	}
}

// VGATEST's Scrolling, drawn a line at a time as the machine runs: the picture
// moves by a pixel at most each frame, and all of it. It sets the start address
// as the display begins, for the image after, and the pan in the retrace.
static void test_scrolling(void) {
	static const char *const modes[] = {"0d", "12", "13", "19", "1b"};
	enum { W = 640, H = 480, LINES = 525, FRAMES = 30, LINE_NS = 31746 };
	static uint32_t px[2][W / 2];
	if (!start("gr", "GRAPHICS modes")) {
		return;
	}
	const unsigned step_us = pc_clock_step_us;
	for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
		type(modes[i]);
		run_ms(3000); // drawn
		pc_clock_step_us = 2;
		gfx_vga_t *v = pc_video(W, H, 0);
		const gfx_place_t *p = &v->packed.place;
		const uint64_t from = pc_now_us;
		unsigned last = 0, jumps = 0, torn = 0, moved = 0;
		for (unsigned line = 0; line < FRAMES * LINES; ++line) {
			const unsigned f = line / LINES, y = line % LINES;
			if (y < H) {
				gfx_vga_line(v, px[y & 1], y ? px[~y & 1] : NULL, y);
			}
			if (f > 2 && y >= p->y0 && y < p->y0 + (unsigned)p->h * p->ys) {
				const unsigned at = v->packed.start * (v->packed.bpp == 8 ? 4 : 8) + v->packed.view.pan;
				if (y > p->y0) {
					torn += at != last;
				} else if (f > 3) {
					jumps += at < last || at > last + 1;
					moved += at != last;
				}
				last = at;
			}
			while (pc_now_us < from + (uint64_t)(line + 1) * LINE_NS / 1000) {
				pc_run(20);
			}
		}
		pc_clock_step_us = step_us;
		CHECK_EQ(jumps, 0);
		CHECK_EQ(torn, 0);
		CHECK(moved >= 10);
		if (jumps || torn || moved < 10) {
			fprintf(stderr, "  ^ VGATEST's scrolling in mode %s: moved %u times\n", modes[i], moved);
		}
		press(KEY_ESC);
		CHECK(pc_run_until("GRAPHICS modes", 10));
	}
}

static void test_cga_comp(void) {
	if (!run_program("cga_comp", "Do you agree to these terms?")) {
		return;
	}
	press(KEY_ENTER);
	CHECK(pc_run_until("Monitor Calibration", 5));
	CHECK_EQ(pc_text_diffs(&pc_video(800, 600, 24)->text), 0);
}

// ---- FMTEST: the FM chip as core 1 plays it, recorded

#define FM_RATE 32000u
static fm_t fm;
static int16_t heard[32 * FM_RATE]; // test_fmtest runs for 30 s at most

// When the player took each note of channel 0 (a voice's scale of 8, then its
// chord) and each stroke of a drum (4 a drum), in ms of what was heard. How
// long the BIOS's waits are depends on the compiler that built it.
enum { VOICES = 5, SCALE = 8, NOTES = SCALE + 1, DRUMS = 5, STROKES = 4 };
static unsigned note_at[VOICES * NOTES], notes, stroke_at[DRUMS * STROKES], strokes;

// The writes the player took since its count was `from`, at ms.
static void note_starts(uint32_t from, unsigned ms) {
	for (; from != fm.tail; ++from) {
		const uint16_t w = fm.queue[from % FM_QUEUE];
		if (w >> 8 == 0xb0 && w & 0x20) { // key on
			if (notes < VOICES * NOTES) {
				note_at[notes] = ms;
			}
			++notes;
		} else if (w >> 8 == 0xbd && w & 0x1f) {
			if (strokes < DRUMS * STROKES) {
				stroke_at[strokes] = ms;
			}
			++strokes;
		}
	}
}

// The loudness of ms from `at` ms on, and its pitch by the rises through 0.
static double loudness(unsigned at, unsigned ms) {
	double sum = 0;
	for (unsigned i = at * 32; i < (at + ms) * 32; ++i) {
		sum += (double)heard[i] * heard[i];
	}
	return sqrt(sum / (ms * 32));
}

static double pitch(unsigned at, unsigned ms) {
	unsigned rises = 0, first = 0, last = 0;
	for (unsigned i = at * 32 + 1; i < (at + ms) * 32; ++i) {
		if (heard[i - 1] < 0 && heard[i] >= 0) {
			first = rises++ ? first : i;
			last = i;
		}
	}
	return rises > 1 ? (rises - 1) * (double)FM_RATE / (last - first) : 0;
}

static void test_fmtest(void) {
	fm_init(&fm);
	pc_set_fm(&fm, NULL);
	pc_sound_card = PC_SOUND_ADLIB;
	if (!type_program("fmtest")) {
		return;
	}
	while (fm_play(&fm, (uint32_t)pc_now_us) || fm.head != fm.tail) { // the start's writes, unheard
		pc_now_us += 100;
	}
	fm.out.tail = fm.out.head;
	fm.lost = 0;
	pc_press(KEY_ENTER);
	// Each voice and drum by its name on the screen: when it was seen, in ms.
	static const char *const names[] = {"plain sine", "bright", "bell", "organ", "strings", "bass drum", "snare",
		"tom-tom", "cymbal", "hi-hat", "The end."};
	enum { NAMES = sizeof names / sizeof names[0] };
	unsigned at[NAMES] = {0}, next = 1, n = 0;
	bool begun = false;
	const uint64_t end = pc_now_us + 30000000u;
	for (unsigned pass = 0; next < NAMES && pc_now_us < end; ++pass) {
		pc_run(250);
		if (pc_halted()) {
			pc_now_us += 250;
		}
		for (uint32_t from = fm.tail; fm_play(&fm, (uint32_t)pc_now_us); from = fm.tail) {
			note_starts(from, begun ? (n + (fm.out.head - fm.out.tail)) / 32 : 0);
		}
		for (; fm.out.tail != fm.out.head; ++fm.out.tail) {
			const int16_t v = fm.out.ring[fm.out.tail % SPEAKER_RING];
			begun |= abs(v) > 200;
			if (begun && n < sizeof heard / sizeof heard[0]) {
				heard[n++] = v;
			}
		}
		if (pass % 20 == 0) {
			pc_screen(pc_text);
			if (strstr(pc_text, names[next])) {
				at[next++] = n / 32;
			}
		}
	}
	CHECK_EQ(next, NAMES);
	CHECK_EQ(fm.lost, 0);
	CHECK(n > 23 * FM_RATE);
	CHECK_EQ(notes, VOICES * NOTES);
	CHECK_EQ(strokes, DRUMS * STROKES);
	// The plain sine's scale: C4 to C5 and back, 200 ms a note.
	static const double scale[SCALE] = {261.6, 293.7, 329.6, 392.0, 440.0, 523.3, 440.0, 329.6};
	for (unsigned i = 0; i < SCALE; ++i) {
		const double got = pitch(note_at[i] + 40, 140);
		if (fabs(got / scale[i] - 1) >= 0.02) {
			fprintf(stderr, "  note %u at %u ms: %.1f Hz, not %.1f\n", i, note_at[i], got, scale[i]);
		}
		CHECK(fabs(got / scale[i] - 1) < 0.02);
	}
	for (unsigned voice = 0; voice < VOICES; ++voice) { // each one's chord, held for 900 ms
		CHECK(loudness(note_at[voice * NOTES + SCALE] + 200, 600) > 800);
	}
	for (unsigned drum = 0; drum < DRUMS; ++drum) { // 300 ms a stroke, and the waits' excess
		const unsigned *const at_ms = &stroke_at[drum * STROKES];
		CHECK(at_ms[3] - at_ms[0] >= 890 && at_ms[3] - at_ms[0] < 1100);
		CHECK(loudness(at_ms[0], 1100) > 50);
	}
	const char *file = getenv("FM_WAV"); // to listen to: 32 kHz, 16 bits, mono, no header
	FILE *out = file ? fopen(file, "wb") : NULL;
	if (out) {
		for (unsigned i = 0; i < next; ++i) {
			fprintf(stderr, "%s: %u ms, loudness %.0f\n", names[i], at[i],
				i + 1 < next ? loudness(at[i], at[i + 1] - at[i]) : 0);
		}
		fwrite(heard, sizeof heard[0], n, out);
		fclose(out);
	}
	pc_set_fm(NULL, NULL);
	pc_sound_card = PC_SOUND_SB16;
}

// A command line, with its Enter.
static void command(const char *line) {
	for (const char *c = line; *c; ++c) {
		key_event_t shift = {.usage = 0xe1, .down = true};
		if (*c == ':') {
			pc_key(NULL, &shift);
			press(0x33);
			shift.down = false;
			pc_key(NULL, &shift);
		} else if (*c == ' ' || *c == '/') {
			press(*c == ' ' ? 0x2c : 0x38);
		} else {
			type((const char[]){*c, 0});
		}
	}
	press(KEY_ENTER);
}

// n sectors of drive d from lba on.
static void sectors(unsigned d, uint32_t lba, unsigned n, uint8_t *buf, bool write) {
	CHECK_EQ(write ? drives_write_lba(d, lba, n, buf) : drives_read_lba(d, lba, n, buf), DRIVES_ST_OK);
}

// CLRBAD of the tools' floppy (bd adn.34), which stays in A: while the PC
// starts from C:. It counts the clusters marked bad, clears them in both
// copies of the FAT with /W and changes nothing else; and nothing at all
// when a file leads into one. FAT16, and the floppy's own FAT12.
static void test_clrbad(void) {
	enum { A = 2, FAT_AT = 64, SIZE = 512 * 64 };
	static uint8_t floppy[1474560], was[SIZE], now[SIZE], fat[SIZE], small[9 * 512];
	FILE *f = fopen(PC_TOOLS_IMG, "rb");
	CHECK(f != NULL);
	if (!f) {
		return;
	}
	CHECK_EQ(fread(floppy, 1, sizeof floppy, f), sizeof floppy);
	fclose(f);
	CHECK(pc_card_image(PC_DOSTEST_IMG, "DOSTEST"));
	pc_add_image(A, "TOOLS", floppy, sizeof floppy);

	uint8_t boot[512];
	sectors(0, FAT_AT - 1, 1, boot, false);
	const unsigned each = boot[22] | boot[23] << 8; // sectors a FAT
	CHECK(each && each * 2 <= SIZE / 512 && each * 256 > 4000);
	sectors(0, FAT_AT, each * 2, was, false);
	memcpy(fat, was, sizeof fat);
	static const uint16_t marks[] = {3000, 3001, 3002, 3599, 3900};
	for (unsigned i = 0; i < sizeof marks / sizeof marks[0]; ++i) {
		CHECK(!was[marks[i] * 2] && !was[marks[i] * 2 + 1]);
		for (unsigned k = 0; k < 2; ++k) {
			fat[k * each * 512 + marks[i] * 2] = 0xf7;
			fat[k * each * 512 + marks[i] * 2 + 1] = 0xff;
		}
	}
	sectors(0, FAT_AT, each * 2, fat, true);
	// The floppy's: clusters 1001 (odd) and 2000 (even).
	memcpy(small, floppy + 512, sizeof small);
	small[1501] |= 0x70;
	small[1502] = 0xff;
	small[3000] = 0xf7;
	small[3001] |= 0x0f;
	sectors(A, 1, 9, small, true);
	sectors(A, 10, 9, small, true);

	pc_floppies = true;
	pc_start(0);
	pc_floppies = false;
	CHECK(pc_run_until("VGATSRC.ZIP", 20) && pc_run_until("C:\\>", 5));
	command("a:clrbad c:");
	CHECK(pc_run_until("5 clusters are marked bad.", 10) && pc_run_until("Nothing changed.", 5));
	sectors(0, FAT_AT, each * 2, now, false);
	CHECK(memcmp(now, fat, each * 1024) == 0);
	command("a:clrbad c: /w");
	CHECK(pc_run_until("Cleared.", 10));
	sectors(0, FAT_AT, each * 2, now, false);
	CHECK(memcmp(now, was, each * 1024) == 0);
	command("a:clrbad a: /w");
	CHECK(pc_run_until("2 clusters are marked bad.", 10));
	run_ms(3000);
	for (unsigned k = 0; k < 2; ++k) {
		sectors(A, 1 + k * 9, 9, small, false);
		CHECK(memcmp(small, floppy + 512, sizeof small) == 0);
	}

	// Cluster 3100 leads to 3000.
	fat[3100 * 2] = 3000 & 0xff;
	fat[3100 * 2 + 1] = 3000 >> 8;
	sectors(0, FAT_AT, each * 2, fat, true);
	pc_floppies = true;
	pc_start(0);
	pc_floppies = false;
	CHECK(pc_run_until("VGATSRC.ZIP", 20) && pc_run_until("C:\\>", 5));
	command("a:clrbad c: /w");
	CHECK(pc_run_until("run SCANDISK first", 10));
	sectors(0, FAT_AT, each * 2, now, false);
	CHECK(memcmp(now, fat, each * 1024) == 0);
}

// FreeDOS's FORMAT and SYS make a floppy that starts the PC, and EDIT runs
// (bd adn.10).
static void test_format_sys_edit(void) {
	enum { A = 2 };
	static uint8_t floppy[1474560];
	FILE *f = fopen(PC_TOOLS_IMG, "rb"); // used, and the PC starts from C: with it in A:
	CHECK(f && fread(floppy, 1, sizeof floppy, f) == sizeof floppy);
	if (f) {
		fclose(f);
	}
	CHECK(pc_card_image(PC_DOSTEST_IMG, "DOSTEST"));
	pc_add_image(A, "NEW", floppy, sizeof floppy);
	pc_floppies = true;
	pc_start(0);
	pc_floppies = false;
	CHECK(pc_run_until("VGATSRC.ZIP", 20) && pc_run_until("C:\\>", 5));
	command("format a:");
	CHECK(pc_run_until("Press ENTER when", 10));
	press(KEY_ENTER);
	CHECK(pc_run_until("volume label", 20));
	press(KEY_ENTER);
	CHECK(pc_run_until("QuickFormat complete", 60) && pc_run_until("Format another floppy", 10));
	command("n");
	run_ms(500);
	command("sys a:");
	CHECK(pc_run_until("System transferred", 60));
	run_ms(1000);
	pc_floppies = true; // off and on, the floppy still in: the PC starts from A:
	pc_start(0);
	pc_floppies = false;
	CHECK(pc_run_until("new date", 30));
	press(KEY_ENTER);
	press(KEY_ENTER);
	CHECK(pc_run_until("A:\\>", 10));
	command("c:edit new");
	CHECK(pc_run_until("FreeDOS Edit 0.7d", 20));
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
	RUN(test_text_split);
	RUN(test_graphics_split);
	RUN(test_scrolling);
	RUN(test_cga_comp);
	RUN(test_fmtest);
	RUN(test_clrbad);
	RUN(test_format_sys_edit);
	pc_host_end();
	return tests_done();
}
