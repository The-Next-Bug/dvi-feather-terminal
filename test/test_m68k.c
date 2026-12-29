// Musashi's CPU (lib/musashi) by its own test programs (its test/, bd
// isx.1): each checks one instruction and writes a word to 100004h for a
// pass, to 100000h for a failure. The 68000's run on both CPUs, those of the
// 68020's instructions (upstream's mc68040) on the 68020. The machine is
// upstream's test_driver.c's (MIT): vectors and stack at 0, the program at
// 10000h, RAM at 300000h, the test registers at 100000h.
#include "test.h"

#include <dirent.h>

#include "dvt_macros.h"
#include "m68k.h"

#define PAGE M68K_PAGE_SIZE
#define ROM_PAGES 4u

static uint8_t low[PAGE], rom[ROM_PAGES * PAGE], extra[PAGE];
static unsigned passed, failed, stray;

static void test_register(unsigned address, unsigned value) {
	switch (address) {
	case 0x100000:
		++failed;
		break;
	case 0x100004:
		++passed;
		break;
	case 0x10000c:
		m68k_set_irq(value & 7);
		m68k_end_timeslice();
		break;
	default:
		break;
	}
}

// What no page answers: the test registers, and accesses over a page's end.
static bool registers(unsigned a) {
	return (a & 0xff0000) == 0x100000;
}

unsigned int m68k_slow_read_8(unsigned int a) {
	stray += !registers(a);
	return 0;
}

unsigned int m68k_slow_read_16(unsigned int a) {
	if (m68k_read_page[M68K_PAGE_OF(a)]) {
		return m68k_fast_read_8(a) << 8 | m68k_fast_read_8(a + 1);
	}
	stray += !registers(a);
	return 0;
}

unsigned int m68k_slow_read_32(unsigned int a) {
	if (m68k_read_page[M68K_PAGE_OF(a)]) {
		return m68k_fast_read_16(a) << 16 | m68k_fast_read_16(a + 2);
	}
	stray += !registers(a);
	return 0;
}

void m68k_slow_write_8(unsigned int a, unsigned int v) {
	(void)v;
	stray += !registers(a);
}

void m68k_slow_write_16(unsigned int a, unsigned int v) {
	if (m68k_write_page[M68K_PAGE_OF(a)]) {
		m68k_fast_write_8(a, v >> 8);
		m68k_fast_write_8(a + 1, v);
		return;
	}
	stray += !registers(a);
}

void m68k_slow_write_32(unsigned int a, unsigned int v) {
	if (m68k_write_page[M68K_PAGE_OF(a)]) {
		m68k_fast_write_16(a, v >> 16);
		m68k_fast_write_16(a + 2, v);
	} else if (registers(a)) {
		test_register(a, v);
	} else {
		++stray;
	}
}

static void machine(unsigned cpu) {
	memset(m68k_read_page, 0, sizeof m68k_read_page);
	memset(m68k_write_page, 0, sizeof m68k_write_page);
	memset(low, 0, sizeof low);
	memset(extra, 0, sizeof extra);
	m68k_read_page[0] = m68k_write_page[0] = low;
	m68k_read_page[0x30] = m68k_write_page[0x30] = extra;
	for (unsigned i = 0; i < ROM_PAGES; ++i) {
		m68k_read_page[1 + i] = rom + i * PAGE;
	}
	for (unsigned i = 0; i < 64; ++i) {
		m68k_fast_write_32(i * 4, 0xdeadbeef);
	}
	m68k_fast_write_32(0, 0x3f0);
	m68k_fast_write_32(4, 0x10000);
	passed = failed = stray = 0;
	m68k_init();
	m68k_set_cpu_type(cpu);
	m68k_pulse_reset();
}

// Every program of the directory; how many there were.
static unsigned run_all(const char *dir, unsigned cpu) {
	char path[600];
	snprintf(path, sizeof path, "%s/%s", M68K_TESTS, dir);
	DIR *d = opendir(path);
	CHECK(d);
	unsigned n = 0;
	for (struct dirent *e; d && (e = readdir(d));) {
		const char *dot = strrchr(e->d_name, '.');
		if (!dot || strcmp(dot, ".bin")) {
			continue;
		}
		// It compares with a PC-relative operand, which the 68000 refuses.
		if (cpu == M68K_CPU_TYPE_68000 && !strcmp(e->d_name, "move.bin")) {
			continue;
		}
		snprintf(path, sizeof path, "%s/%s/%s", M68K_TESTS, dir, e->d_name);
		FILE *f = fopen(path, "rb");
		CHECK(f);
		memset(rom, 0, sizeof rom);
		CHECK(f && fread(rom, 1, sizeof rom, f) > 0);
		if (f) {
			fclose(f);
		}
		machine(cpu);
		for (unsigned i = 0; i < 50 && !passed && !failed; ++i) {
			m68k_execute(1000000);
		}
		if (failed || !passed) {
			fprintf(stderr, "%s on cpu %u: %u passed, %u failed, PC %06x\n", e->d_name, cpu, passed, failed,
				m68k_get_reg(NULL, M68K_REG_PC));
		}
		CHECK(!failed && passed);
		++n;
	}
	if (d) {
		closedir(d);
	}
	return n;
}

static void test_68000(void) {
	CHECK_EQ(run_all("mc68000", M68K_CPU_TYPE_68000), 59);
}

static void test_68000_on_68020(void) {
	CHECK_EQ(run_all("mc68000", M68K_CPU_TYPE_68020), 60);
}

static void test_68020(void) {
	CHECK_EQ(run_all("mc68040", M68K_CPU_TYPE_68020), 18);
}

int main(void) {
	RUN(test_68000);
	RUN(test_68000_on_68020);
	RUN(test_68020);
	return tests_done();
}
