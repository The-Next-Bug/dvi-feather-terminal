// pc_bench IMAGE [SECONDS]: letni-pc's machine (src/pc) booting a disk
// image on a RAM card, built optimized and without the sanitizers: it
// prints the instructions run and the host's time for them, a measure of
// the CPU's speed to compare before and after a change to it (and to
// profile, with perf record). The machine's clock is the bench's own, as
// in test_pc: the same image runs the same instructions on every host.
// With test/pcbench's BENCH.IMG (built into build/test/pcbench) it times
// each of its phases between their POST codes, B1-B2 (16-bit real mode)
// and B3-B4 (32-bit protected mode), then B5-B6 (its memory test), and stops
// at BF. With PC_BENCH_PPM
// set, the picture at the end goes to that file (800x600, as core 1 draws
// it; docs/guide/gen/ppm2png.py makes a PNG of it). With PC_BENCH_SCRIPT
// naming a file, its lines drive the machine in order, one at a time, for
// looking into a program by hand: "wait MS" (the machine's time), "type
// TEXT" (letters, digits, space and . : \\ / - =), "key NAME" (enter, esc,
// tab, space, backspace, up, down, left, right, f1-f10, with s- for Shift
// or a- for Alt in front) and "shot FILE.ppm" (the picture now).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "pc.h"

#define RAM_SIZE (4u << 20)

static const drives_geometry_t geometry[] = {
	{.name = "hard disk", .short_name = "HD", .tracks = 1, .sides = 1, .sectors = 1, .sector_size = 512,
		.size = 512, .any_size = true},
};
static const drives_slot_t slots[] = {{"C", DRIVES_TAKES(1), .unit = 0x80, .fixed = true}};
static const drives_config_t disks = {.dir = "/LETNIPC", .ext = "IMG", .drives = 1, .formats = 1,
	.geometry = geometry, .slots = slots};

static uint64_t now_us;
static FATFS fs;
static uint8_t scratch[1 << 16];

static uint64_t clock_us(void) {
	return now_us += 2;
}

static uint8_t *load(const char *name, uint32_t *size) {
	char path[512];
	snprintf(path, sizeof path, "%s/%s", PC_BIOS_DIR, name);
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "%s: missing\n", path);
		return NULL;
	}
	uint8_t *buf = malloc(256 * 1024);
	*size = (uint32_t)fread(buf, 1, 256 * 1024, f);
	fclose(f);
	return buf;
}

static double host_seconds(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static bool copy_image(const char *path) {
	FILE *in = fopen(path, "rb");
	if (!in) {
		perror(path);
		return false;
	}
	diskio_ram_init(0x30000); // 96 MB, FAT32
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	FIL f;
	if (f_mkfs("", &opt, scratch, sizeof scratch) != FR_OK || f_mount(&fs, "", 1) != FR_OK) {
		fclose(in);
		return false;
	}
	drives_init(&disks);
	if (!drives_make_dir() || f_open(&f, "/LETNIPC/BENCH.IMG", FA_WRITE | FA_CREATE_NEW) != FR_OK) {
		fclose(in);
		return false;
	}
	size_t got;
	bool ok = true;
	while (ok && (got = fread(scratch, 1, sizeof scratch, in)) > 0) {
		UINT n;
		ok = f_write(&f, scratch, (UINT)got, &n) == FR_OK && n == got;
	}
	fclose(in);
	return f_close(&f) == FR_OK && ok && drives_mount(0, "BENCH") == DRIVES_OK;
}

// The picture as core 1 draws it, line by line, into a binary PPM.
static void write_picture(gfx_vga_t *picture, const char *path) {
	enum { W = 800, H = 600 };
	FILE *f = fopen(path, "wb");
	if (!f) {
		perror(path);
		return;
	}
	fprintf(f, "P6\n%d %d\n255\n", W, H);
	static uint32_t px[W / 2];
	for (unsigned y = 0; y < H; ++y) {
		gfx_vga_line(picture, px, NULL, y);
		for (unsigned x = 0; x < W; ++x) {
			uint16_t c = (uint16_t)(px[x / 2] >> (x & 1 ? 16 : 0));
			uint8_t rgb[3] = {(uint8_t)((c >> 11) * 255 / 31), (uint8_t)((c >> 5 & 63) * 255 / 63),
				(uint8_t)((c & 31) * 255 / 31)};
			fwrite(rgb, 1, 3, f);
		}
	}
	fclose(f);
}

// ---- PC_BENCH_SCRIPT

static void run_ms(unsigned ms) {
	uint64_t end = now_us + ms * 1000ull;
	while (now_us < end) {
		pc_run(1000);
		if (pc_halted()) {
			now_us += 500;
		}
	}
}

static void usage_event(uint8_t usage, bool down) {
	pc_key(NULL, &(key_event_t){.usage = usage, .down = down});
	run_ms(30);
}

// A key with Shift (0xE1) or Alt (0xE2) held, or neither (0).
static void press(uint8_t usage, uint8_t modifier) {
	if (modifier) {
		usage_event(modifier, true);
	}
	usage_event(usage, true);
	usage_event(usage, false);
	if (modifier) {
		usage_event(modifier, false);
	}
}

static void type_char(char c) {
	static const char plain[] = " -=\\;./";
	static const uint8_t plain_usage[] = {0x2c, 0x2d, 0x2e, 0x31, 0x33, 0x37, 0x38};
	if (c >= 'a' && c <= 'z') {
		press((uint8_t)(0x04 + c - 'a'), 0);
	} else if (c >= 'A' && c <= 'Z') {
		press((uint8_t)(0x04 + c - 'A'), 0xe1);
	} else if (c >= '1' && c <= '9') {
		press((uint8_t)(0x1e + c - '1'), 0);
	} else if (c == '0') {
		press(0x27, 0);
	} else if (c == ':') {
		press(0x33, 0xe1);
	} else {
		const char *at = strchr(plain, c);
		if (at && c) {
			press(plain_usage[at - plain], 0);
		}
	}
}

static bool key_named(const char *name) {
	static const struct {
		const char *name;
		uint8_t usage;
	} keys[] = {
		{"enter", 0x28}, {"esc", 0x29}, {"backspace", 0x2a}, {"tab", 0x2b}, {"space", 0x2c},
		{"right", 0x4f}, {"left", 0x50}, {"down", 0x51}, {"up", 0x52},
	};
	uint8_t modifier = 0;
	if (!strncmp(name, "s-", 2) || !strncmp(name, "a-", 2)) {
		modifier = name[0] == 's' ? 0xe1 : 0xe2;
		name += 2;
	}
	for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
		if (!strcmp(name, keys[i].name)) {
			press(keys[i].usage, modifier);
			return true;
		}
	}
	if ((name[0] == 'f' || name[0] == 'F') && name[1]) {
		int n = atoi(name + 1);
		if (n >= 1 && n <= 10) {
			press((uint8_t)(0x3a + n - 1), modifier);
			return true;
		}
	}
	if (name[0] && !name[1]) {
		type_char(name[0]); // one letter: with Alt, a menu's hot key
		return true;
	}
	return false;
}

static void run_script(const char *path, gfx_vga_t *picture) {
	FILE *f = fopen(path, "r");
	if (!f) {
		perror(path);
		return;
	}
	char line[256];
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "wait ", 5)) {
			run_ms((unsigned)atoi(line + 5));
		} else if (!strncmp(line, "type ", 5)) {
			for (const char *c = line + 5; *c; ++c) {
				type_char(*c);
			}
		} else if (!strncmp(line, "key ", 4)) {
			if (!key_named(line + 4)) {
				fprintf(stderr, "%s: no key %s\n", path, line + 4);
			}
		} else if (!strncmp(line, "shot ", 5)) {
			run_ms(50); // the picture follows at most 60 times a second
			write_picture(picture, line + 5);
		} else if (line[0] && line[0] != '#') {
			fprintf(stderr, "%s: what is \"%s\"?\n", path, line);
		}
	}
	fclose(f);
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: pc_bench IMAGE [SECONDS]\n");
		return 2;
	}
	unsigned seconds = argc > 2 ? (unsigned)atoi(argv[2]) : 60;
	uint32_t bios_size, vgabios_size;
	uint8_t *bios = load("BIOS.BIN", &bios_size);
	uint8_t *vgabios = load("VGABIOS.BIN", &vgabios_size);
	uint8_t *ram = malloc(RAM_SIZE);
	if (!bios || !vgabios || !ram || !copy_image(argv[1])) {
		return 1;
	}
	static uint8_t vram[256u * 1024u]; // as the boards have
	static uint8_t fonts[PC_FONTS_SIZE];
	pc_config_t config = {
		.ram = ram, .ram_size = RAM_SIZE, .bios = bios, .bios_size = bios_size, .vgabios = vgabios,
		.vgabios_size = vgabios_size, .clock_us = clock_us, .ide = {0, -1}, .vram = vram,
		.vram_size = sizeof vram, .fonts = fonts,
	};
	pc_init(&config);
	gfx_vga_t *picture = pc_video(800, 600, 0);
	const char *script = getenv("PC_BENCH_SCRIPT");
	if (script && *script) {
		run_script(script, picture);
	}

	// The machine's time, on the bench's clock; the host's, only while the
	// CPU runs (the waits in HLT are the clock's alone).
	double busy = 0;
	uint64_t end = now_us + seconds * 1000000ull;
	// The benchmark's phases: where each began (instructions, host time).
	static const char *const names[] = {"16-bit real mode", "32-bit protected mode", "memory", "32-bit with paging"};
	uint64_t phase_n[4] = {0}, start_n = 0;
	double phase_t[4] = {0}, start_t = 0;
	uint8_t post = 0;
	int open = -1; // the phase running, as far as the slices show
	while (now_us < end && post != 0xbf) {
		double t0 = host_seconds();
		pc_run(1000);
		busy += host_seconds() - t0;
		if (pc_halted()) {
			now_us += 500;
		}
		uint8_t code = pc_post_code();
		if (code == post) {
			continue;
		}
		post = code;
		// Any other code ends a phase (B4 and BF can fall in one slice).
		if (open >= 0) {
			phase_n[open] = pc_instructions() - start_n;
			phase_t[open] = busy - start_t;
			open = -1;
		}
		if (code == 0xb1 || code == 0xb3 || code == 0xb5 || code == 0xb7) {
			open = (code - 0xb1) / 2;
			start_n = pc_instructions();
			start_t = busy;
		}
	}
	uint64_t n = pc_instructions();
	printf("%llu instructions in %.2f s of the host's time: %.1f MIPS (POST %02x)\n", (unsigned long long)n,
		busy, busy > 0 ? (double)n / busy / 1e6 : 0.0, pc_post_code());
	for (int p = 0; p < 4; ++p) {
		if (phase_n[p]) {
			printf("%s: %llu instructions in %.2f s: %.1f MIPS\n", names[p], (unsigned long long)phase_n[p],
				phase_t[p], phase_t[p] > 0 ? (double)phase_n[p] / phase_t[p] / 1e6 : 0.0);
		}
	}
	for (unsigned r = 0; r < PC_ROWS; ++r) {
		char line[PC_COLS + 1];
		for (unsigned c = 0; c < PC_COLS; ++c) {
			char ch = pc_char(c, r);
			line[c] = ch >= ' ' && ch < 127 ? ch : ' ';
		}
		line[PC_COLS] = 0;
		printf("%s\n", line);
	}
	const char *ppm = getenv("PC_BENCH_PPM");
	if (ppm && *ppm) {
		write_picture(picture, ppm);
	}
	return 0;
}
