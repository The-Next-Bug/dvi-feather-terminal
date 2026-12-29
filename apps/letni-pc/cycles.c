#include "cycles.h"

#include <stdio.h>
#include <string.h>

#include "hardware/structs/busctrl.h"
#include "hardware/structs/m33.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#include "gfx.h"
#include "i386.h"
#include "palette.h"
#include "pc.h"

// The SDK's m33_hw_t leaves these two out (its description of the DWT is a
// generic one: whether the counters are there, DWT_CTRL itself says).
#define DWT_CPICNT (*(io_rw_32 *)(PPB_BASE + 0x1008u))
#define DWT_SLEEPCNT (*(io_rw_32 *)(PPB_BASE + 0x1010u))
#define DWT_CTRL_CPIEVTENA (1u << 17)

#define PERIOD_MS 2000u   // the picture on, then off, while BENCH runs
#define TOO_LONG 2000u    // cycles: a sample with an interrupt in it, or a long REP
#define TABLE_ROW 18u
#define TABLE_ROWS 6u

// Extra cycles, as the DWT counts them, beyond one an instruction: cpi (long
// instructions, and waiting for code), lsu (loads and stores), exc (going in
// and out of interrupts), sleep; and the instructions that took none (fold).
enum { CPI, LSU, EXC, SLEEP, FOLD, EXTRAS };

typedef struct {
	uint32_t cycles;
	uint8_t extra[EXTRAS];
} counts_t;

typedef struct {
	uint64_t cycles, instructions; // whole slices
	// The samples of one guest instruction [0] and of two [1].
	uint64_t n[2], sample[2], extra[2][EXTRAS];
	uint32_t samples, dropped;
	uint64_t bus[4]; // bus_events'
	uint32_t full;   // slices in which a bus counter reached its end
} sums_t;

// Banks 0-3 are the SRAM's lower half, a word each in turn, 4-7 the upper: one
// bank of each stands for its four. The 386's code is in the lower half, its
// state, the TLB, the stack's scratch bank apart, and the lines in the upper.
static const uint8_t bus_events[4] = {
	arbiter_sram0_perf_event_access, arbiter_sram0_perf_event_access_contested,
	arbiter_sram4_perf_event_access, arbiter_sram4_perf_event_access_contested,
};
#define BUS_FULL 0xffffffu

enum { REAL_ON, REAL_OFF, PROT_ON, PROT_OFF, OTHER, TABLES };
static sums_t sums[TABLES];
static sums_t shown; // sums' total at the last cycles_text
static unsigned now_in = OTHER;
static volatile bool off;
static uint32_t dwt_ctrl; // as read: which counters there are
static unsigned long known[3]; // cycles, tenths, of the known instructions

void __real_cpui386_step(CPUI386 *cpu, int stepcount);
void __wrap_cpui386_step(CPUI386 *cpu, int stepcount);

static inline counts_t counts(void) {
	counts_t c;
	c.cycles = m33_hw->dwt_cyccnt;
	c.extra[CPI] = (uint8_t)DWT_CPICNT;
	c.extra[LSU] = (uint8_t)m33_hw->dwt_lsucnt;
	c.extra[EXC] = (uint8_t)m33_hw->dwt_exccnt;
	c.extra[SLEEP] = (uint8_t)DWT_SLEEPCNT;
	c.extra[FOLD] = (uint8_t)m33_hw->dwt_foldcnt;
	return c;
}

// One sample of steps guest instructions: how many ran.
static uint32_t sample(CPUI386 *cpu, int steps, counts_t *d) {
	const long before = cpui386_get_cycle(cpu);
	const counts_t from = counts();
	__real_cpui386_step(cpu, steps);
	const counts_t to = counts();
	d->cycles = to.cycles - from.cycles;
	for (unsigned i = 0; i < EXTRAS; ++i) {
		d->extra[i] = (uint8_t)(to.extra[i] - from.extra[i]);
	}
	return (uint32_t)(cpui386_get_cycle(cpu) - before);
}

static void add_samples(sums_t *s, CPUI386 *cpu) {
	counts_t d[2];
	uint32_t n[2];
	// Now the one first, now the two: in a loop of the guest's the same place
	// may come up each time.
	static unsigned turn;
	const unsigned first = ++turn & 1;
	n[first] = sample(cpu, (int)first + 1, &d[first]);
	n[!first] = sample(cpu, (int)!first + 1, &d[!first]);
	if (n[0] != 1 || n[1] != 2 || d[0].cycles > TOO_LONG || d[1].cycles > TOO_LONG) {
		++s->dropped;
		return;
	}
	++s->samples;
	for (unsigned i = 0; i < 2; ++i) {
		s->n[i] += n[i];
		s->sample[i] += d[i].cycles;
		for (unsigned k = 0; k < EXTRAS; ++k) {
			s->extra[i][k] += d[i].extra[k];
		}
	}
}

void __wrap_cpui386_step(CPUI386 *cpu, int stepcount) {
	sums_t *s = &sums[now_in];
	const long before = cpui386_get_cycle(cpu);
	for (unsigned i = 0; i < 4; ++i) {
		busctrl_hw->counter[i].value = 0; // any write clears it
	}
	const uint32_t from = m33_hw->dwt_cyccnt;
	int left = stepcount;
	if (stepcount > 16) {
		// The first takes the interrupt that may be waiting, unmeasured.
		// Not always as many, for the same reason as add_samples' turns.
		static unsigned skip;
		skip = (skip + 3) & 7;
		__real_cpui386_step(cpu, 1 + (int)skip);
		add_samples(s, cpu);
		left -= (int)(cpui386_get_cycle(cpu) - before);
	}
	__real_cpui386_step(cpu, left);
	const uint32_t cycles = m33_hw->dwt_cyccnt - from;
	const long ran = cpui386_get_cycle(cpu) - before;
	if (ran <= 0) {
		return; // halted
	}
	s->cycles += cycles;
	s->instructions += (uint32_t)ran;
	bool full = false;
	for (unsigned i = 0; i < 4; ++i) {
		const uint32_t v = busctrl_hw->counter[i].value;
		full |= v >= BUS_FULL;
		s->bus[i] += v;
	}
	s->full += full;
}

// ---- known instructions, to see that the counters count, and what a load and
// a taken branch cost here (from the SRAM, core 1's picture not yet on).

#define TIMES 64
static uint32_t __not_in_flash_func(nops)(void) {
	const uint32_t from = m33_hw->dwt_cyccnt;
	__asm volatile(".rept 64\n mov.w r8, r8\n .endr");
	return m33_hw->dwt_cyccnt - from;
}

static uint32_t __not_in_flash_func(loads)(void) {
	static uint32_t word;
	uint32_t at = (uint32_t)(uintptr_t)&word, v;
	word = at; // each load's address is the one before's value
	const uint32_t from = m33_hw->dwt_cyccnt;
	__asm volatile(".rept 64\n ldr %0, [%0]\n .endr" : "=l"(v) : "0"(at) : "memory");
	return m33_hw->dwt_cyccnt - from;
}

static uint32_t __not_in_flash_func(branches)(void) {
	const uint32_t from = m33_hw->dwt_cyccnt;
	__asm volatile(".rept 64\n b.n 1f\n nop\n nop\n nop\n 1:\n .endr");
	return m33_hw->dwt_cyccnt - from;
}

void cycles_init(void) {
	m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
	dwt_ctrl = m33_hw->dwt_ctrl;
	m33_hw->dwt_cyccnt = 0;
	m33_hw->dwt_ctrl = dwt_ctrl | M33_DWT_CTRL_CYCCNTENA_BITS | DWT_CTRL_CPIEVTENA | M33_DWT_CTRL_EXCEVTENA_BITS |
		M33_DWT_CTRL_SLEEPEVTENA_BITS | M33_DWT_CTRL_LSUEVTENA_BITS | M33_DWT_CTRL_FOLDEVTENA_BITS;
	for (unsigned i = 0; i < 4; ++i) {
		busctrl_hw->counter[i].sel = bus_events[i];
	}
	busctrl_hw->perfctr_en = BUSCTRL_PERFCTR_EN_BITS;
	const uint32_t irq = save_and_disable_interrupts();
	known[0] = nops() * 10 / TIMES;
	known[1] = loads() * 10 / TIMES;
	known[2] = branches() * 10 / TIMES;
	restore_interrupts(irq);
}

// ---- the text

static unsigned long tenths(uint64_t sum, uint64_t n) {
	return n ? (unsigned long)(sum * 10 / n) : 0;
}

// (two - one) / n in tenths, not below 0.
static unsigned long apart(uint64_t two, uint64_t one, uint64_t n) {
	return two > one ? tenths(two - one, n) : 0;
}

#define T(v) (v) / 10, (v) % 10

// "158.2/i our 84.1 cpi 20.3 lsu 40.2 fold 3.0 lo 91% 3% hi 40% 2%":
// cycles a guest instruction in whole slices; one's instructions of ours and
// extra cycles, by the samples; for the SRAM's halves, the accesses a bank had
// of all the cycles, and how many of them had to wait for another's.
static void sums_text(const sums_t *s, char *text, size_t n) {
	char parts[56] = "no profiling counters";
	if (!(dwt_ctrl & M33_DWT_CTRL_NOPRFCNT_BITS)) {
		const uint64_t more = s->n[1] - s->n[0];
		unsigned long e[EXTRAS];
		for (unsigned i = 0; i < EXTRAS; ++i) {
			e[i] = apart(s->extra[1][i], s->extra[0][i], more);
		}
		const unsigned long all = apart(s->sample[1], s->sample[0], more) + e[FOLD];
		const unsigned long extra = e[CPI] + e[LSU] + e[EXC] + e[SLEEP];
		const unsigned long ours = all > extra ? all - extra : 0;
		snprintf(parts, sizeof parts, "our %lu.%lu cpi %lu.%lu lsu %lu.%lu fold %lu.%lu", T(ours), T(e[CPI]),
			T(e[LSU]), T(e[FOLD]));
	}
	const unsigned long all = tenths(s->cycles, s->instructions);
	snprintf(text, n, "%lu.%lu/i %s lo %lu%% %lu%% hi %lu%% %lu%%%s", T(all), parts,
		tenths(s->bus[0] * 10, s->cycles), tenths(s->bus[1] * 10, s->bus[0]),
		tenths(s->bus[2] * 10, s->cycles), tenths(s->bus[3] * 10, s->bus[2]), s->full ? "!" : "");
}

// All of them together, less the last total.
static const sums_t *since_shown(void) {
	static sums_t all, d; // the main loop's stack is small
	memset(&all, 0, sizeof all);
	for (unsigned t = 0; t < TABLES; ++t) {
		const sums_t *s = &sums[t];
		all.cycles += s->cycles;
		all.instructions += s->instructions;
		all.full += s->full;
		for (unsigned i = 0; i < 4; ++i) {
			all.bus[i] += s->bus[i];
		}
		for (unsigned i = 0; i < 2; ++i) {
			all.n[i] += s->n[i];
			all.sample[i] += s->sample[i];
			for (unsigned k = 0; k < EXTRAS; ++k) {
				all.extra[i][k] += s->extra[i][k];
			}
		}
	}
	d = all;
	d.cycles -= shown.cycles;
	d.instructions -= shown.instructions;
	d.full -= shown.full;
	for (unsigned i = 0; i < 4; ++i) {
		d.bus[i] -= shown.bus[i];
	}
	for (unsigned i = 0; i < 2; ++i) {
		d.n[i] -= shown.n[i];
		d.sample[i] -= shown.sample[i];
		for (unsigned k = 0; k < EXTRAS; ++k) {
			d.extra[i][k] -= shown.extra[i][k];
		}
	}
	shown = all;
	return &d;
}

void cycles_text(char *text, size_t n) {
	sums_text(since_shown(), text, n);
}

// ---- BENCH

static uint8_t phase; // the POST code of the one running, or done
static uint32_t phase_at;

bool cycles_picture_off(uint32_t now_ms) {
	const uint8_t post = pc_post_code();
	const bool real = post == 0xb1, runs = real || post == 0xb3;
	if (post != phase) {
		phase = post;
		phase_at = now_ms;
		if (real) {
			memset(sums, 0, sizeof sums); // a new run
			memset(&shown, 0, sizeof shown);
		}
	}
	off = runs && (now_ms - phase_at) / PERIOD_MS % 2;
	now_in = runs ? (real ? REAL_ON : PROT_ON) + off : OTHER;
	return off;
}

uint32_t cycles_table_rows(void) {
	const bool done = (phase == 0xb6 || phase == 0xbf) && sums[PROT_ON].instructions;
	return done ? ((1u << TABLE_ROWS) - 1) << TABLE_ROW : 0;
}

void cycles_table(screen_t *s) {
	static const char *const names[] = {"16 on ", "16 off", "32 on ", "32 off"};
	static char text[120];
	char line[81];
	for (unsigned r = 0; r < TABLE_ROWS; ++r) {
		if (r < 4) {
			sums_text(&sums[r], text, sizeof text);
			snprintf(line, sizeof line, "%s %.73s", names[r], text);
		} else if (r == 4) {
			snprintf(line, sizeof line, "samples %lu %lu %lu %lu  left out %lu %lu %lu %lu",
				(unsigned long)sums[0].samples, (unsigned long)sums[1].samples,
				(unsigned long)sums[2].samples, (unsigned long)sums[3].samples,
				(unsigned long)sums[0].dropped, (unsigned long)sums[1].dropped,
				(unsigned long)sums[2].dropped, (unsigned long)sums[3].dropped);
		} else {
			snprintf(line, sizeof line, "DWT %08lX  mov %lu.%lu  load after load %lu.%lu  branch %lu.%lu",
				(unsigned long)dwt_ctrl, T(known[0]), T(known[1]), T(known[2]));
		}
		screen_clear_line(s, TABLE_ROW + r, PALETTE_BACKGROUND, PALETTE_TEXT);
		screen_puts(s, 0, TABLE_ROW + r, line, PALETTE_BACKGROUND, PALETTE_TEXT);
	}
}

// ---- core 1

void __not_in_flash_func(cycles_no_line)(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_vga_t *g = ctx;
	(void)prev;
	if (y < 8) { // more than video.c has buffers: black, then left alone
		for (unsigned i = 0; i < g->text.place.out_w / 2u; ++i) {
			px[i] = 0;
		}
	}
}

bool __not_in_flash_func(cycles_no_idle)(void) {
	if (off) {
		__wfe(); // an interrupt, the DMA's for the next line, sets the event
		return true;
	}
	return false;
}
