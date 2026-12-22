// SingleStepTests on Tiny386's core: see sst_check.h. After the harness of
// the core trial (bd adn.1), reworked.
#include "sst_check.h"

#include <stdlib.h>
#include <string.h>

#include "i386.h"

#define MEM_SIZE (1u << 24)
#define TEST_TOP 0x110000u // FFFF:FFFF + 1, the last real-mode address

static uint8_t *mem;
static CPUI386 *cpu;

// The core's state's order: gpr as x86 encodes them, seg as its SEG_*.
enum { G_EAX, G_ECX, G_EDX, G_EBX, G_ESP, G_EBP, G_ESI, G_EDI };
enum { S_ES, S_CS, S_SS, S_DS, S_FS, S_GS };

// Nothing is on the bus: I/O reads all ones, and no interrupt.
static u8 io_read8(void *o, int a) {
	(void)o;
	(void)a;
	return 0xff;
}

static void io_write8(void *o, int a, u8 v) {
	(void)o;
	(void)a;
	(void)v;
}

static u16 io_read16(void *o, int a) {
	(void)o;
	(void)a;
	return 0xffff;
}

static void io_write16(void *o, int a, u16 v) {
	(void)o;
	(void)a;
	(void)v;
}

static u32 io_read32(void *o, int a) {
	(void)o;
	(void)a;
	return 0xffffffffu;
}

static void io_write32(void *o, int a, u32 v) {
	(void)o;
	(void)a;
	(void)v;
}

static int pic_read_irq(void *o) {
	(void)o;
	return 8;
}

// What the machine supplies in the firmware (src/pc/pc.c).
uint64_t cpui386_nticks(void) {
	return 0;
}

void cpui386_shutdown(CPUI386 *c, int code) {
	(void)c;
	(void)code;
}

void sst_init(void) {
	if (cpu) {
		return;
	}
	mem = calloc(1, MEM_SIZE);
	CPU_CB *cb;
	cpu = cpui386_new(SST_GEN, (char *)mem, MEM_SIZE, &cb);
	cb->io_read8 = io_read8;
	cb->io_write8 = io_write8;
	cb->io_read16 = io_read16;
	cb->io_write16 = io_write16;
	cb->io_read32 = io_read32;
	cb->io_write32 = io_write32;
	cb->pic_read_irq = pic_read_irq;
}

void sst_clear_memory(void) {
	memset(mem, 0, MEM_SIZE);
}

// A MOO register's place in the core's state: a segment (*seg set) or a
// 32-bit word; NULL for registers the core's state lacks.
static uint32_t *slot(CPUI386_State *s, bool is32, int reg, int *seg) {
	*seg = -1;
	if (is32) {
		switch (reg) {
		case MOO_CR0: return &s->cr0;
		case MOO_EAX: return &s->gpr[G_EAX];
		case MOO_EBX: return &s->gpr[G_EBX];
		case MOO_ECX: return &s->gpr[G_ECX];
		case MOO_EDX: return &s->gpr[G_EDX];
		case MOO_ESI: return &s->gpr[G_ESI];
		case MOO_EDI: return &s->gpr[G_EDI];
		case MOO_EBP: return &s->gpr[G_EBP];
		case MOO_ESP: return &s->gpr[G_ESP];
		case MOO_CS32: *seg = S_CS; return &s->seg[S_CS];
		case MOO_DS32: *seg = S_DS; return &s->seg[S_DS];
		case MOO_ES32: *seg = S_ES; return &s->seg[S_ES];
		case MOO_FS32: *seg = S_FS; return &s->seg[S_FS];
		case MOO_GS32: *seg = S_GS; return &s->seg[S_GS];
		case MOO_SS32: *seg = S_SS; return &s->seg[S_SS];
		case MOO_EIP: return &s->ip;
		case MOO_EFLAGS: return &s->flags;
		default: return NULL;
		}
	}
	switch (reg) {
	case MOO_AX: return &s->gpr[G_EAX];
	case MOO_BX: return &s->gpr[G_EBX];
	case MOO_CX: return &s->gpr[G_ECX];
	case MOO_DX: return &s->gpr[G_EDX];
	case MOO_CS: *seg = S_CS; return &s->seg[S_CS];
	case MOO_SS: *seg = S_SS; return &s->seg[S_SS];
	case MOO_DS: *seg = S_DS; return &s->seg[S_DS];
	case MOO_ES: *seg = S_ES; return &s->seg[S_ES];
	case MOO_SP: return &s->gpr[G_ESP];
	case MOO_BP: return &s->gpr[G_EBP];
	case MOO_SI: return &s->gpr[G_ESI];
	case MOO_DI: return &s->gpr[G_EDI];
	case MOO_IP: return &s->ip;
	case MOO_FLAGS: return &s->flags;
	default: return NULL;
	}
}

static uint8_t initial_byte(const moo_test *t, uint32_t addr) {
	for (uint32_t j = 0; j < t->initial.ram_count; ++j) {
		moo_ram_entry e;
		moo_ram_at(&t->initial, j, &e);
		if (e.address == addr) {
			return e.value;
		}
	}
	return 0;
}

static void poke_state(const moo_state *st, bool mirror) {
	for (uint32_t k = 0; k < st->ram_count; ++k) {
		moo_ram_entry e;
		moo_ram_at(st, k, &e);
		if (e.address < MEM_SIZE) {
			mem[e.address] = e.value;
		}
		if (mirror && e.address < 0x10000) {
			mem[e.address + 0x100000] = e.value;
		}
	}
}

sst_result_t sst_run_test(const moo_test *t, uint32_t flags_mask) {
	sst_result_t r = {.pass = true, .reg = -1};
	const bool is32 = t->cpu == MOO_386EX;
	// The 8086 wraps at 1 MB; the core has no A20 gate, so the low 64 KB
	// is mirrored above 1 MB.
	const bool wrap = moo_is_808x(t->cpu);
	const int nreg = (int)moo_register_count(t->cpu);

	cpui386_reset(cpu);
	CPUI386_State s;
	cpui386_get_state(cpu, &s);
	for (int i = 0; i < nreg; ++i) {
		int seg;
		uint32_t *p = slot(&s, is32, i, &seg);
		if (p && moo_has_register(&t->initial.regs, (unsigned)i)) {
			*p = t->initial.regs.value[i];
		}
	}
	// The 386EX's states show EFLAGS bits 18-31 set; a 386 has none of
	// them (PUSHFD pushes them clear), so they are not loaded.
	if (is32) {
		s.flags &= 0x0003ffff;
	}
	poke_state(&t->initial, wrap);
	cpui386_set_state(cpu, &s);
	// Real-mode segments: base selector x 16, CS 16-bit code, SS 16-bit.
	static const int segs[] = {S_ES, S_CS, S_SS, S_DS, S_FS, S_GS};
	for (unsigned i = 0; i < sizeof segs / sizeof segs[0]; ++i) {
		cpui386_load_seg(cpu, segs[i], (int)s.seg[segs[i]]);
	}

	// The 286 and 386 suites end in a HLT, executed; the 8086's stop after
	// the instruction.
	for (int i = 0; i < (wrap ? 1 : 2) && !cpui386_waiting(cpu); ++i) {
		cpui386_step(cpu, 1);
	}
	cpui386_get_state(cpu, &s);
	if (wrap) {
		s.ip &= 0xffff;
		// A write above 1 MB is the 8086's write to the low 64 KB.
		for (uint32_t k = 0; k < t->final.ram_count; ++k) {
			moo_ram_entry e;
			moo_ram_at(&t->final, k, &e);
			if (e.address < 0x10000 && mem[e.address + 0x100000] != initial_byte(t, e.address)) {
				mem[e.address] = mem[e.address + 0x100000];
			}
		}
	}

	for (int i = 0; i < nreg && r.pass; ++i) {
		if (is32 && (i == MOO_CR3 || i == MOO_DR6 || i == MOO_DR7)) {
			continue;
		}
		if (!moo_has_register(&t->initial.regs, (unsigned)i) && !moo_has_register(&t->final.regs, (unsigned)i)) {
			continue;
		}
		int seg;
		uint32_t *p = slot(&s, is32, i, &seg);
		uint32_t got = p ? *p : 0;
		uint32_t m = moo_register_mask(t, (unsigned)i);
		if (!is32 && i == MOO_FLAGS) {
			m &= 0x0fff;
		}
		if (is32 && i == MOO_EFLAGS) {
			m &= flags_mask & 0x0003ffff;
		}
		uint32_t want = moo_final_register(t, (unsigned)i);
		if ((got ^ want) & m) {
			r = (sst_result_t){.pass = false, .reg = i, .got = got, .want = want};
		}
	}
	for (uint32_t k = 0; k < t->final.ram_count && r.pass; ++k) {
		moo_ram_entry e;
		moo_ram_at(&t->final, k, &e);
		uint8_t v = e.address < MEM_SIZE ? mem[e.address] : 0;
		// The flags an exception pushed: compared under the flags' mask.
		if (t->has_exception && (e.address == t->flags_address || e.address == t->flags_address + 1)) {
			unsigned fi = is32 ? MOO_EFLAGS : MOO_FLAGS;
			uint32_t m = moo_register_mask(t, fi) & (is32 ? (0xffff & flags_mask) : 0x0fff);
			uint8_t mb = (uint8_t)(e.address == t->flags_address ? m : m >> 8);
			if (((v ^ e.value) & mb) == 0) {
				continue;
			}
		}
		if (v != e.value) {
			r = (sst_result_t){.pass = false, .reg = SST_RAM_REG, .got = v, .want = e.value, .addr = e.address};
		}
	}

	// What the test may have touched: every address the suites use is below
	// TEST_TOP; a stray write (no segment limits in real mode) left above it
	// stays until sst_clear_memory.
	memset(mem, 0, TEST_TOP);
	return r;
}

const char *sst_reg_name(moo_cpu c, int reg) {
	static const char *const n16[] = {"AX", "BX", "CX", "DX", "CS", "SS", "DS", "ES", "SP", "BP", "SI", "DI", "IP",
		"FLAGS"};
	static const char *const n32[] = {"CR0", "CR3", "EAX", "EBX", "ECX", "EDX", "ESI", "EDI", "EBP", "ESP", "CS",
		"DS", "ES", "FS", "GS", "SS", "EIP", "EFLAGS", "DR6", "DR7"};
	if (reg == SST_RAM_REG) {
		return "ram";
	}
	if (c == MOO_386EX) {
		return reg >= 0 && reg < 20 ? n32[reg] : "?";
	}
	return reg >= 0 && reg < 14 ? n16[reg] : "?";
}
