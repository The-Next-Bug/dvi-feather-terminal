// The host harness (test/harness, bd c0e.10.4): what its scripts can do, how
// they fail, and its pictures. The demo machine's whole tour is a script of
// its own, test/harness/demobox.txt (ctest harness_demobox).

#include <stdio.h>
#include <string.h>

#include "harness.h"
#include "picture.h"
#include "raster.h"
#include "test.h"

static bool start(const char *script) {
	return harness_run(script, &(harness_options_t){.name = "s", .out = "."});
}

// It works; if not, why and what was on the screen.
static bool run(const char *script) {
	bool ok = start(script);
	if (!ok) {
		fprintf(stderr, "%s\n", harness_error());
		harness_print(stderr);
	}
	return ok;
}

// It fails in that line, saying that.
static bool fails(const char *script, const char *error) {
	if (start(script)) {
		fprintf(stderr, "did not fail: %s\n", error);
		return false;
	}
	if (strcmp(harness_error(), error) != 0) {
		fprintf(stderr, "failed with: %s\n", harness_error());
		return false;
	}
	return true;
}

// A new board opens set-up first (nothing saved): Esc leaves it.
#define ON "machine demobox\ncard BOX11.ROM\nkey return\nkey esc\n"
#define ON_DISK "machine demobox\ncard BOX11.ROM\ndisk A ONE 160\nkey return\nkey esc\n" // notes can be written

static void test_script(void) {
	CHECK(run(""));
	CHECK(run("# nothing\n\n   \t# here\r\n"));
	CHECK(fails("card\n", "s:1: the script starts with machine NAME"));
	CHECK(fails("\nmachine pdp11\n", "s:2: there is no machine pdp11"));
	CHECK(fails("machine demobox\nmachine demobox", "s:2: the machine is demobox already"));
	CHECK(fails("machine demobox\nfly\n", "s:2: there is no command fly"));
	CHECK(fails("machine demobox\nrun\n", "s:2: run: the wrong number of words after it"));
	CHECK(fails("machine demobox\nrun 5 6\n", "s:2: run: the wrong number of words after it"));
	CHECK(fails("machine demobox\nrun -5\n", "s:2: -5 is not a number up to 3600000"));
	CHECK(fails("machine demobox\nrun 5s\n", "s:2: 5s is not a number up to 3600000"));
	CHECK(fails("machine demobox\nexpect \"one\n", "s:2: a \" is missing"));
	CHECK(fails("machine demobox\nmode 1920x1080\n", "s:2: there is no mode 1920x1080"));
	CHECK(fails(ON "mode 800x600\n", "s:5: mode: only before the machine is switched on"));
	CHECK(fails(ON "shot ../x\n", "s:5: shot: a name, not a path: ../x"));
	CHECK(fails(ON "expect nonsense\nexpect more\n", "s:5: \"nonsense\" does not show"));
	CHECK(fails(ON "absent DEMOBOX\n", "s:5: \"DEMOBOX\" shows"));
	CHECK(fails(ON "wait nonsense 50\n", "s:5: \"nonsense\" did not show in 50 ms"));
}

static void test_card(void) {
	CHECK(fails("machine demobox\ncard NO.ROM\n", "s:2: " DEMOBOX_ROMS "/NO.ROM: No such file or directory"));
	CHECK(fails("machine demobox\ndisk A ONE 160\n", "s:2: disk: there is no card"));
	CHECK(fails("machine demobox\ncard\ndisk B ONE 160\n", "s:3: there is no drive B"));
	CHECK(fails("machine demobox\ncard\ndisk A ONE 360\n", "s:3: there is no format 360"));
	CHECK(fails("machine demobox\ncard\ndisk A ONE 5MB\n", "s:3: ONE: not a disk for that drive"));
	CHECK(fails("machine demobox\ncard\ndisk A ONE 160\ndisk A ONE 160\n", "s:4: ONE: there already"));
	CHECK(fails(ON "card\n", "s:5: the card in is in use"));
	CHECK(fails(ON "nocard\n", "s:5: the card in is in use"));
	// Nothing of the last machine's is left.
	CHECK(run("machine demobox\nkey return\nexpect \"SD card: none found\"\n"
		"card BOX10.ROM=BOX11.ROM\nkey c\nkey esc\nexpect \"version 1.0.\"\n"));
	CHECK(run("machine demobox\ncard BOX10.ROM=BOX11.ROM\ndisk A ONE 160\ndisk HD0 TWO 5MB\nkey return\nkey esc\n"
		"expect \"A: ONE\"\nexpect \"HD0: TWO\"\n"));
}

static void test_keys(void) {
	CHECK(fails(ON "key f13\n", "s:5: there is no key f13"));
	CHECK(fails(ON "key ctrl+f0\n", "s:5: there is no key f0"));
	CHECK(fails(ON "key A\n", "s:5: there is no key A"));
	CHECK(fails(ON "key +\n", "s:5: there is no key +"));
	CHECK(fails(ON "key a 5000\n", "s:5: 5000 is not a number up to 1000"));
	CHECK(fails(ON "type \"\x7f\"\n", "s:5: there is no key for '\x7f'"));
	CHECK(run(ON "key a 3\nkey b\nkey backspace\ntype \"c 1,2.\"\nexpect \"> AAAC 1,2.\"\n"));
	// Too short a hold is the machine's; set-up's Escape at once.
	CHECK(run(ON "hold ctrl+alt+del 1900\nabsent \"demobox set-up\"\nhold ctrl+alt+del 2100\n"
		"expect \"demobox set-up\"\nkey esc\nabsent \"demobox set-up\"\n"));
}

// The terminal, its host, and what it has not.
static void test_terminal(void) {
	CHECK(fails("machine terminal\nsend \"a\\x\"\n", "s:2: send: \\ is followed by one of erna\\"));
	CHECK(fails(ON "send x\n", "s:5: send: demobox has no host"));
	CHECK(fails("machine terminal\ncard\ndisk A ONE 160\n", "s:3: disk: terminal has no drives"));
	// A new board each time, nothing saved: set-up opens first, Esc leaves it.
	CHECK(run("machine terminal\nmode 800x600\nexpect \"No settings saved yet\"\nkey esc\n"
		"send \"a\\\\b\\e[2Cc\"\nexpect \"a\\b  c\"\nexpect \"800x600\"\n"));
	CHECK(run("machine terminal\nexpect \"on the host\"\n"));
	CHECK(run("machine terminal\nkey shift+tab 3\nkey down 5\nkey right\nkey f10\n"
		"type \"x\"\nexpect \"xx\"\n")); // Local echo on
	CHECK(run("machine terminal\nkey esc\ntype \"x\"\nabsent \"xx\"\n"));
}

// The demo machine's speaker: tones, silence, and the file.
static void test_sound(void) {
	CHECK(fails(ON "tone 440\n", "s:5: tone: the wrong number of words after it"));
	CHECK(fails(ON "tone 440 100\n", "s:5: no tone of 440 Hz in 100 ms"));
	CHECK(fails(ON "record ../x\n", "s:5: record: a name, not a path: ../x"));
	CHECK(fails(ON_DISK "key a\nkey return\nsilence 100\n", "s:8: a sound after 10 ms"));
	CHECK(run(ON_DISK "silence 300\nkey a\nrun 100\nsilence 300\nkey return\ntone 523 100\ntone 1047 400\nrun 300\n"
		"silence 1000\n"));
	// Only the tone itself will do.
	CHECK(fails(ON_DISK "key a\nkey return\ntone 554 500\n", "s:8: no tone of 554 Hz in 500 ms"));
	CHECK(fails(ON_DISK "key a\nkey return\ntone 262 500\n", "s:8: no tone of 262 Hz in 500 ms"));
	// Cut short by a reset (set-up's Machine tab).
	CHECK(run(ON_DISK "key a\nkey return\nhold ctrl+alt+del 2100\nkey tab 4\nkey return\nkey esc\nsilence 500\n"));

	// A second of it: a file of so many frames, silent or not.
	CHECK(run(ON_DISK "record one\nkey a\nkey return\nrun 880\nrecord two\nrun 1000\n"));
	static uint8_t wav[2][44 + 4 * 40000];
	static const char *const names[] = {"one.wav", "two.wav"};
	for (unsigned i = 0; i < 2; ++i) {
		FILE *f = fopen(names[i], "rb");
		CHECK(f != NULL);
		if (!f) {
			return;
		}
		size_t n = fread(wav[i], 1, sizeof wav[i], f);
		fclose(f);
		remove(names[i]);
		CHECK(n >= 44 + 4 * 32000 - 4 * 256 && n <= 44 + 4 * 32000 + 4 * 256);
		CHECK(memcmp(wav[i], "RIFF", 4) == 0 && memcmp(wav[i] + 8, "WAVEfmt ", 8) == 0);
		CHECK_EQ(wav[i][40] | wav[i][41] << 8 | wav[i][42] << 16, n - 44);
		CHECK_EQ(wav[i][4] | wav[i][5] << 8 | wav[i][6] << 16, n - 8);
		unsigned loud = 0;
		for (size_t b = 44; b + 4 <= n; b += 4) {
			loud += abs((int16_t)(wav[i][b] | wav[i][b + 1] << 8)) > 2000;
		}
		CHECK(i ? loud == 0 : loud > 5000);
	}
}

// Simulated time: hours of it take no time, and all is the same again.
static void test_time(void) {
	static const char script[] = ON "run 2000\nshot again\n";
	static uint32_t first[TEXT_MAX_HEIGHT][RASTER_LINE_WORDS];
	CHECK(run(ON "run 600000\nexpect \"Running for 600.\"\n"));
	CHECK(run(ON "hold ctrl+alt+del 2100\nrun 60000\nkey esc\nexpect \"Running for 2.\"\n"));
	CHECK(run(script));
	for (unsigned y = 0; y < TEXT_MAX_HEIGHT; ++y) {
		for (unsigned x = 0; x < TEXT_MAX_WIDTH; ++x) {
			first[y][x / 2] |= (uint32_t)picture_pixel(x, y) << 16 * (x & 1);
		}
	}
	CHECK(run(script));
	unsigned other = 0;
	for (unsigned y = 0; y < TEXT_MAX_HEIGHT; ++y) {
		for (unsigned x = 0; x < TEXT_MAX_WIDTH; ++x) {
			other += (uint16_t)(first[y][x / 2] >> 16 * (x & 1)) != picture_pixel(x, y);
		}
	}
	CHECK_EQ(other, 0);
	remove("again.ppm");
}

// The picture's lines: the machine's, with the rows over it the screen's.
static void test_picture(void) {
	static const struct {
		const char *mode;
		unsigned w, h;
	} modes[] = {{"1024x600", 1024, 600}, {"800x600", 800, 600}, {"640x480", 640, 480}, {"720x400", 720, 400},
		{"720x480", 720, 480}, {"720x576", 720, 576}};
	for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
		char script[200], head[20], want[20];
		snprintf(script, sizeof script, "machine demobox\nmode %s\ncard BOX11.ROM\nkey return\nshot size\n",
			modes[i].mode);
		CHECK(run(script));
		CHECK_EQ(text_width(), modes[i].w);
		FILE *f = fopen("size.ppm", "rb");
		CHECK(f != NULL);
		if (!f) {
			return;
		}
		int n = snprintf(want, sizeof want, "P6\n%u %u\n255\n", modes[i].w, modes[i].h);
		CHECK_EQ(fread(head, 1, (size_t)n, f), n);
		CHECK(memcmp(head, want, (size_t)n) == 0);
		fseek(f, 0, SEEK_END);
		CHECK_EQ(ftell(f), n + (long)(3 * modes[i].w * modes[i].h));
		fclose(f);
	}
	// The status line's last row is its background; set-up covers the rest.
	CHECK(run(ON "shot size\n"));
	uint16_t status = picture_pixel(900, 24 * 24 + 1), under = picture_pixel(900, 13 * 24 + 1);
	CHECK(status != 0);
	CHECK(run(ON "hold ctrl+alt+del 2100\nshot size\n"));
	CHECK_EQ(picture_pixel(900, 24 * 24 + 1), status);
	CHECK(picture_pixel(40, 12 * 24 + 1) != under);
	CHECK(run(ON "hold ctrl+alt+del 2100\nkey esc\nshot size\n"));
	CHECK_EQ(picture_pixel(900, 13 * 24 + 1), under);
	remove("size.ppm");
}

// A mode changed in set-up (bd wxr): set-up stays on the screen, and then the
// machine's picture is as when started in that mode. But for the seconds it
// ran, and the status line.
static void test_mode_change(void) {
	static uint16_t direct[480][640];
	CHECK(run("machine demobox\nmode 640x480\ncard BOX11.ROM\nkey return\nkey esc\nshot mode\n"));
	unsigned drawn = 0;
	for (unsigned y = 0; y < 480; ++y) {
		for (unsigned x = 0; x < 640; ++x) {
			direct[y][x] = picture_pixel(x, y);
			drawn += y < 38 && direct[y][x] == direct[0][0]; // the border
		}
	}
	CHECK_EQ(drawn, 38 * 640);
	CHECK(direct[0][0] != 0);
#define CHANGED "machine demobox\nmode 800x600\ncard BOX11.ROM\nkey return\nkey esc\nhold ctrl+alt+del 2100\n" \
	"key tab\nexpect \"Display mode\"\nkey right\nkey return\nrun 1000\nkey space\nexpect \"Kept: F10 saves it.\"\n"
	CHECK(run(CHANGED "expect \"demobox set-up\"\nshot mode\n"));
	CHECK_EQ(text_width(), 640);
	CHECK(picture_pixel(1, 1) != direct[0][0]); // the frame's title bar
	CHECK(run(CHANGED "key f10\nabsent \"demobox set-up\"\nshot mode\n"));
	unsigned other = 0;
	for (unsigned y = 0; y < SHELL_STATUS_ROW * 19u; ++y) {
		for (unsigned x = 0; x < 640 && (y < 102 || y >= 118); ++x) {
			other += picture_pixel(x, y) != direct[y][x];
		}
	}
	CHECK_EQ(other, 0);
	remove("mode.ppm");
}

int main(void) {
	RUN(test_script);
	RUN(test_card);
	RUN(test_keys);
	RUN(test_terminal);
	RUN(test_sound);
	RUN(test_time);
	RUN(test_picture);
	RUN(test_mode_change);
	(void)run("");
	return tests_done();
}
