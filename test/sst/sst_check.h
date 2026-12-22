// One SingleStepTests test (a MOO test: a state, an instruction, the state
// after it) run on Tiny386's core (lib/tiny386) and checked: shared by
// test_sst (the committed subset) and sst_run (the whole suites).
// The comparison follows the suites' READMEs: registers and memory under
// the test's masks of undefined bits, FLAGS bits 12-15 not compared on
// the 8086 and 286, nor EFLAGS bits 18-31 on the 386EX (no AC), and the
// 386's undefined flags taken from its CSV (sst_run reads it; the subset
// carries the mask per file).
#ifndef TEST_SST_CHECK_H
#define TEST_SST_CHECK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mooreader.h"

#define SST_GEN 3        // the core as a 386, the one CPU modeled (Tiny386's gen)
#define SST_RAM_REG 31   // sst_result_t.reg for a memory mismatch

typedef struct {
	bool pass;
	int reg;           // the first register that differs, or SST_RAM_REG
	uint32_t got, want; // its value, or the byte at addr
	uint32_t addr;
} sst_result_t;

// The core and its 16 MB of memory (once).
void sst_init(void);

// All of the memory cleared: before each file, so that a file's results
// do not depend on the files run before it in the same process.
void sst_clear_memory(void);

// Run t (from a file of cpu's tests) with flags_mask over the file's
// FLAGS or EFLAGS (all ones when the file has no extra mask).
sst_result_t sst_run_test(const moo_test *t, uint32_t flags_mask);

// A register's name in cpu's register file.
const char *sst_reg_name(moo_cpu cpu, int reg);

#endif
