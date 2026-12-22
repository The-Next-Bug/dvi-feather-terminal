// pc_bench IMAGE [SECONDS]: letni-pc's machine (src/pc) booting a disk
// image on a RAM card, built optimized and without the sanitizers: it
// prints the instructions run and the host's time for them, a measure of
// the CPU's speed to compare before and after a change to it (and to
// profile, with perf record). The machine's clock is the bench's own, as
// in test_pc: the same image runs the same instructions on every host.
// With test/pcbench's BENCH.IMG (built into build/test/pcbench) it times
// each of its phases between their POST codes, B1-B2 (16-bit real mode)
// and B3-B4 (32-bit protected mode), and stops at BF.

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
	pc_config_t config = {
		.ram = ram, .ram_size = RAM_SIZE, .bios = bios, .bios_size = bios_size, .vgabios = vgabios,
		.vgabios_size = vgabios_size, .clock_us = clock_us, .ide = {0, -1},
	};
	pc_init(&config);
	pc_video(800, 600, 0);

	// The machine's time, on the bench's clock; the host's, only while the
	// CPU runs (the waits in HLT are the clock's alone).
	double busy = 0;
	uint64_t end = now_us + seconds * 1000000ull;
	// The benchmark's phases: where each began (instructions, host time).
	static const char *const names[] = {"16-bit real mode", "32-bit protected mode"};
	uint64_t phase_n[2] = {0}, start_n = 0;
	double phase_t[2] = {0}, start_t = 0;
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
		if (code == 0xb1 || code == 0xb3) {
			open = code == 0xb1 ? 0 : 1;
			start_n = pc_instructions();
			start_t = busy;
		}
	}
	uint64_t n = pc_instructions();
	printf("%llu instructions in %.2f s of the host's time: %.1f MIPS (POST %02x)\n", (unsigned long long)n,
		busy, busy > 0 ? (double)n / busy / 1e6 : 0.0, pc_post_code());
	for (int p = 0; p < 2; ++p) {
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
	return 0;
}
