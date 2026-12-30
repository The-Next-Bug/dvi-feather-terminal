// The Macintosh LC with Apple's ROM (512 KB, CRC-32 71681726), which is not
// ours to publish: where the user has put it as roms/mac/MACLC.ROM (from
// https://archive.org/details/mac_rom_archive_-_as_of_8-19-2011, 350EACF0).
// Skipped (exit code 77) without it. MAC_DISK, a System 7 disk image (.iso: a
// CD), is started from if set; it is only read.
#include "test.h"

#include "mac_host.h"

// Of the screen without its corners, how much is the gray pattern: thousandths.
static unsigned gray(void) {
	unsigned n = 0, all = 0;
	for (unsigned y = 40; y < 440; ++y) {
		for (unsigned x = 40; x < 600; ++x, ++all) {
			n += mac_host_pixel(x, y) == ((x + y) & 1 ? 0xffffffu : 0u) || mac_host_pixel(x, y) == ((x + y) & 1 ? 0u : 0xffffffu);
		}
	}
	// Black and white, a pixel each in turn.
	unsigned turns = 0;
	for (unsigned y = 40; y < 440; ++y) {
		for (unsigned x = 40; x < 600; ++x) {
			turns += mac_host_pixel(x, y) != mac_host_pixel(x + 1, y);
		}
	}
	return n == all ? (unsigned)((unsigned long long)turns * 1000u / all) : 0;
}

static void test_gray_screen(void) {
	mac_host_defaults();
	CHECK(mac_host_load_rom(MAC_ROM));
	mac_init(&mac_host);
	mac_host_run(6500);
	CHECK(!mac_halted());
	CHECK(mac_host_loudest() > 1000); // the start-up chime
	CHECK(gray() > 950);
	CHECK(!memcmp(mac_host_pram + 0x0c, "NuMc", 4)); // it set the PRAM up
}

static void test_system_7(void) {
	const char *disk = getenv("MAC_DISK");
	if (!disk) {
		return;
	}
	mac_host_defaults();
	CHECK(mac_host_load_rom(MAC_ROM));
	CHECK(mac_host_disk(3, disk));
	mac_init(&mac_host);
	mac_host_run(55000);
	CHECK(!mac_halted());
	// The menu bar is white, and the pointer follows the mouse.
	unsigned white = 0;
	for (unsigned x = 300; x < 500; ++x) {
		white += mac_host_pixel(x, 3) == 0xffffff;
	}
	CHECK_EQ(white, 200);
	CHECK(mac_host_mouse_to(320, 200));
}

int main(void) {
	FILE *f = fopen(MAC_ROM, "rb");
	if (!f) {
		printf("skipped: no roms/mac/MACLC.ROM\n");
		return 77;
	}
	fclose(f);
	RUN(test_gray_screen);
	RUN(test_system_7);
	return tests_done();
}
