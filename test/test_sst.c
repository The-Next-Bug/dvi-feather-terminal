// SingleStepTests on Tiny386's core (bd adn.2): the committed subset,
// test/sst/data/*.sstp, a few tests of every opcode file of three suites,
// each one the core passed when the subset was made (scripts/sst.sh
// subset). Any failure is a regression; scripts/sst.sh runs the whole
// suites against their baselines.
//
// A .sstp file: "SSTP", a uint32 file count, then per file a uint16 name
// length, the name, the uint32 EFLAGS mask (the 386's undefined flags,
// from its CSV), a uint32 size and that many bytes: a MOO file, its tests
// cut down to the chosen ones (test/sst/sst_subset.py). Little-endian.
#include "test.h"

#include "sst/sst_check.h"

static uint8_t *load(const char *name, size_t *size) {
	char path[512];
	snprintf(path, sizeof path, "%s/%s", SST_DATA_DIR, name);
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "%s: missing\n", path);
		return NULL;
	}
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *buf = malloc((size_t)n);
	*size = fread(buf, 1, (size_t)n, f);
	fclose(f);
	return buf;
}

static uint32_t u32(const uint8_t *p) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// Every test of the pack name; at least min of them.
static void run_pack(const char *name, long min) {
	sst_init();
	size_t size;
	uint8_t *pack = load(name, &size);
	CHECK(pack);
	if (!pack) {
		return;
	}
	CHECK(size >= 8 && !memcmp(pack, "SSTP", 4));
	uint32_t files = size >= 8 ? u32(pack + 4) : 0;
	size_t at = 8;
	long run = 0, failed = 0;
	for (uint32_t i = 0; i < files && at + 2 <= size; ++i) {
		unsigned nlen = pack[at] | pack[at + 1] << 8;
		const char *fname = (const char *)pack + at + 2;
		at += 2 + nlen;
		uint32_t fmask = u32(pack + at);
		uint32_t len = u32(pack + at + 4);
		at += 8;
		CHECK(at + len <= size);
		if (at + len > size) {
			break;
		}
		sst_clear_memory();
		moo_reader rd;
		CHECK_EQ(moo_open_memory(&rd, pack + at, len), 1);
		moo_test t;
		while (moo_next(&rd, &t) == 1) {
			sst_result_t r = sst_run_test(&t, fmask);
			++run;
			if (!r.pass && ++failed <= 20) {
				fprintf(stderr, "%s %.*s: %.*s: %s got %08X want %08X (at %06X)\n", name, (int)nlen, fname,
					(int)t.name.size, (const char *)t.name.data, sst_reg_name(t.cpu, r.reg), (unsigned)r.got,
					(unsigned)r.want, (unsigned)r.addr);
			}
		}
		if (rd.error) {
			fprintf(stderr, "%s %.*s: %s\n", name, (int)nlen, fname, rd.error);
			++failed;
		}
		at += len;
	}
	CHECK_EQ(at, size);
	CHECK_EQ(failed, 0);
	CHECK(run >= min);
	printf("     %s: %ld tests in %u files\n", name, run, (unsigned)files);
	free(pack);
}

static void test_sst_8086(void) {
	run_pack("8086.sstp", 1000);
}

static void test_sst_286(void) {
	run_pack("286.sstp", 1000);
}

static void test_sst_386(void) {
	run_pack("386.sstp", 1000);
}

int main(void) {
	RUN(test_sst_8086);
	RUN(test_sst_286);
	RUN(test_sst_386);
	return tests_done();
}
