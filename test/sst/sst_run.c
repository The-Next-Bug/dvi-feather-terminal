// sst_run [-v N] [-c CSV] [-p PASSES] FILE.MOO.gz...: SingleStepTests
// files on Tiny386's core (sst_check.c); a line per file, "NAME PASS RUN",
// for scripts/sst.sh to set against test/sst/baseline-*.txt.
//   -v N    show the first N failures of each file (SST_DUMP=1: with
//           their registers)
//   -c CSV  the 386 suite's 80386.csv: its undefined flags (f_umask)
//   -p F    append "NAME i j ..." to F: the passing tests' places in the
//           file, from which test/sst/sst_subset.py picks the subset
// Needs zlib (the suites are gzipped); not a unit test.
#define MOO_USE_ZLIB
#include "sst_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int verbose;

// 80386.csv: per opcode (column 0) and group extension (column 4), the
// flags the instruction defines (column 39, f_umask; empty, all).
static struct {
	char key[16];
	uint32_t mask;
} umask[2048];
static int umasks;

static void load_umask(const char *csv) {
	FILE *f = fopen(csv, "r");
	if (!f) {
		fprintf(stderr, "%s: cannot open\n", csv);
		exit(2);
	}
	static char line[2048];
	if (!fgets(line, sizeof line, f)) {
		fclose(f);
		return;
	}
	while (fgets(line, sizeof line, f) && umasks < 2048) {
		char *col[48];
		int n = 0;
		col[n++] = line;
		for (char *p = line; *p && n < 48; ++p) {
			if (*p == ',') {
				*p = 0;
				col[n++] = p + 1;
			}
		}
		if (n < 40) {
			continue;
		}
		if (col[4][0]) {
			snprintf(umask[umasks].key, sizeof umask[umasks].key, "%.7s.%.7s", col[0], col[4]);
		} else {
			snprintf(umask[umasks].key, sizeof umask[umasks].key, "%.15s", col[0]);
		}
		umask[umasks].mask = col[39][0] ? (uint32_t)strtoul(col[39], NULL, 16) : 0xffffffffu;
		++umasks;
	}
	fclose(f);
}

// The file's mask: its name up to ".MOO", operand and address size
// prefixes (66, 67) dropped.
static uint32_t file_umask(const char *base) {
	char key[16];
	size_t n = strcspn(base, "M");
	if (n > 0 && base[n - 1] == '.') {
		--n;
	}
	if (n >= sizeof key) {
		return 0xffffffffu;
	}
	memcpy(key, base, n);
	key[n] = 0;
	const char *k = key;
	while ((!strncmp(k, "66", 2) || !strncmp(k, "67", 2)) && strlen(k) > 2) {
		k += 2;
	}
	for (int i = 0; i < umasks; ++i) {
		if (!strcmp(umask[i].key, k)) {
			return umask[i].mask;
		}
	}
	return 0xffffffffu;
}

static int run_file(const char *path, FILE *passes) {
	moo_reader rd;
	if (moo_open_file(&rd, path) != 1) {
		fprintf(stderr, "%s: %s\n", path, rd.error);
		return 1;
	}
	const char *base = strrchr(path, '/');
	base = base ? base + 1 : path;
	sst_clear_memory();
	uint32_t fmask = rd.header.cpu == MOO_386EX ? file_umask(base) : 0xffffffffu;
	if (passes) {
		fprintf(passes, "%s", base);
	}
	long pass = 0, run = 0;
	int shown = 0;
	moo_test t;
	while (moo_next(&rd, &t) == 1) {
		sst_result_t r = sst_run_test(&t, fmask);
		if (r.pass) {
			++pass;
			if (passes) {
				fprintf(passes, " %ld", run);
			}
		} else if (shown < verbose) {
			++shown;
			fprintf(stderr, "  FAIL %s #%ld %.*s [", base, run, (int)t.name.size, (const char *)t.name.data);
			for (size_t b = 0; b < t.bytes.size; ++b) {
				fprintf(stderr, "%02X", t.bytes.data[b]);
			}
			if (getenv("SST_DUMP")) {
				// The test's registers: initial, then final.
				for (unsigned i = 0; i < moo_register_count(rd.header.cpu); ++i) {
					if (moo_has_register(&t.initial.regs, i)) {
						fprintf(stderr, "    %-6s %08X -> %08X\n", sst_reg_name(rd.header.cpu, (int)i),
							(unsigned)t.initial.regs.value[i], (unsigned)moo_final_register(&t, i));
					}
				}
				for (uint32_t k = 0; k < t.initial.ram_count; ++k) {
					moo_ram_entry e;
					moo_ram_at(&t.initial, k, &e);
					fprintf(stderr, "    ram %06X %02X\n", (unsigned)e.address, (unsigned)e.value);
				}
			}
			if (r.reg == SST_RAM_REG) {
				fprintf(stderr, "] ram %06X got %02X want %02X\n", (unsigned)r.addr, (unsigned)r.got, (unsigned)r.want);
			} else {
				fprintf(stderr, "] %s got %08X want %08X\n", sst_reg_name(rd.header.cpu, r.reg), (unsigned)r.got,
					(unsigned)r.want);
			}
		}
		++run;
	}
	if (passes) {
		fputc('\n', passes);
	}
	int bad = rd.error != NULL;
	if (bad) {
		fprintf(stderr, "%s: %s\n", path, rd.error);
	}
	printf("%s %ld %ld\n", base, pass, run);
	fflush(stdout);
	moo_close(&rd);
	return bad;
}

int main(int argc, char **argv) {
	FILE *passes = NULL;
	int a = 1;
	for (; a + 1 < argc && argv[a][0] == '-'; a += 2) {
		if (!strcmp(argv[a], "-v")) {
			verbose = atoi(argv[a + 1]);
		} else if (!strcmp(argv[a], "-c")) {
			load_umask(argv[a + 1]);
		} else if (!strcmp(argv[a], "-p")) {
			passes = fopen(argv[a + 1], "a");
			if (!passes) {
				fprintf(stderr, "%s: cannot open\n", argv[a + 1]);
				return 2;
			}
		} else {
			fprintf(stderr, "usage: sst_run [-v N] [-c CSV] [-p PASSES] FILE.MOO.gz...\n");
			return 2;
		}
	}
	sst_init();
	int bad = 0;
	for (; a < argc; ++a) {
		bad |= run_file(argv[a], passes);
	}
	if (passes) {
		fclose(passes);
	}
	return bad;
}
