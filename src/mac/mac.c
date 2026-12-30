// The Macintosh LC: its memory map, interrupts and time (mac.h).

#include "mac.h"

#include <string.h>

#include "m68k.h"
#include "mac_internal.h"

#define ROM_AT 0xa00000u // to AFFFFFh, twice
#define VRAM_AT 0xf40000u
#define MB (1024u * 1024u)
#define SLICE 2000 // cycles between looks at the clock

const mac_config_t *mac_config;
runner_t mac_runner;
static bool in_cpu;
static bool overlay; // the ROM at 0, until it is read at its own place
static bool bits24;
static unsigned irqs;
static uint8_t ram_config;
static uint64_t instructions; // up to counted
static uint32_t counted;      // Musashi's count then

// ---- time

uint64_t mac_now(void) {
	return runner_time(&mac_runner, in_cpu ? (uint32_t)m68k_cycles_run() : 0);
}

// The CPU stops after this instruction.
static void cut_short(void) {
	if (in_cpu && m68k_cycles_remaining() > 0) {
		m68k_modify_timeslice(-m68k_cycles_remaining());
	}
}

void mac_after(runner_event_t *e, uint32_t ns) {
	runner_at(&mac_runner, e, mac_now() + ns, 0);
	cut_short();
}

static runner_cpu_state_t run(uint32_t cycles, uint32_t *done) {
	if (m68k_halted()) {
		return RUNNER_CPU_STOPPED;
	}
	in_cpu = true;
	const int n = m68k_execute((int)(cycles < SLICE ? cycles : SLICE));
	in_cpu = false;
	*done = (uint32_t)(n > 0 ? n : 0);
	instructions += (uint32_t)(m68ki_instructions - counted);
	counted = m68ki_instructions;
	return m68k_stopped() ? RUNNER_CPU_WAITING : RUNNER_CPU_RAN;
}

static runner_cpu_t cpu = {.run = run};

// ---- interrupts

void mac_irq(unsigned bit, bool on) {
	const unsigned was = irqs;
	irqs = on ? irqs | bit : irqs & ~bit;
	if (irqs == was) {
		return;
	}
	m68k_set_irq(irqs & MAC_IRQ_SCC ? 4 : irqs & MAC_IRQ_VIA2 ? 2 : irqs & MAC_IRQ_VIA1 ? 1 : 0);
	if (on) {
		cut_short(); // Musashi looks for them as it starts
	}
}

// ---- the memory map

// Pages from address `at`, writable or not, of memory (NULL: none).
static void map(uint32_t at, uint8_t *memory, uint32_t size, bool writable) {
	for (uint32_t i = 0; i < size; i += M68K_PAGE_SIZE) {
		const unsigned page = (at + i) >> M68K_PAGE_BITS;
		m68k_read_page[page] = memory ? memory + i : NULL;
		m68k_write_page[page] = memory && writable ? memory + i : NULL;
	}
}

// With 24 bits, A31 is not the CPU's to use.
static void map_high(void) {
	for (unsigned i = 0; i < 256; ++i) {
		m68k_read_page[256 + i] = bits24 ? m68k_read_page[i] : NULL;
		m68k_write_page[256 + i] = bits24 ? m68k_write_page[i] : NULL;
	}
}

static void map_rom(uint32_t at, uint32_t size) {
	for (uint32_t i = 0; i < size; i += M68K_PAGE_SIZE) {
		m68k_read_page[(at + i) >> M68K_PAGE_BITS] = mac_config->rom + i % MAC_ROM_SIZE;
		m68k_write_page[(at + i) >> M68K_PAGE_BITS] = NULL;
	}
}

// The V8's configuration register: bits 6-7 the SIMMs' size (0, 2, 4, 8 MB),
// which are at 0; bit 5, 2 MB of the board's memory above them. That is at
// 800000h too. With 10 MB, all the SIMMs' 8 are at 0.
void mac_map_ram(uint8_t config) {
	static const uint8_t simm_mb[4] = {0, 2, 4, 8};
	ram_config = config;
	if (overlay) {
		return;
	}
	const uint32_t simm = mac_config->ram_size - 2u * MB;
	uint8_t *const board = mac_config->ram;
	map(0, NULL, ROM_AT, false);
	map(8u * MB, board, 2u * MB, true);
	uint32_t at = 0;
	if (simm && config >> 6) {
		map(0, board + 2u * MB, simm, true);
		at = simm_mb[config >> 6] * MB;
	}
	if (at < 8u * MB) {
		map(at, board, 2u * MB, true);
	}
	map_high();
}

void mac_set_24bit(bool on) {
	if (on != bits24) {
		bits24 = on;
		map_high();
	}
}

static void overlay_off(void) {
	overlay = false;
	map_rom(ROM_AT, MB);
	mac_map_ram(0xc0);
}

// ---- what is no plain memory. The devices are bytes wide; most are on the
// upper byte lanes and repeat.

static uint8_t io_read(uint32_t a) {
	const uint32_t at = a & 0xfffffu;
	switch (at >> 13) {
	case 0x00: // F00000: VIA1
		return mac_via_read(a >> 9 & 15u);
	case 0x04000 >> 13:
		return mac_scc_read(a & 4u, a & 2u);
	case 0x06000 >> 13:
	case 0x12000 >> 13:
		return mac_scsi_dma_read();
	case 0x10000 >> 13:
		return (a & 0x1ff0u) == 0x0260u ? mac_scsi_dma_read() : mac_scsi_read(a >> 4 & 7u);
	case 0x14000 >> 13:
		return mac_asc_read(a & 0xfffu);
	case 0x16000 >> 13:
		return mac_swim_read(a >> 9 & 15u);
	case 0x24000 >> 13:
		return mac_ariel_read(a & 3u);
	case 0x26000 >> 13:
		return mac_via2_read(a & 0x1fffu);
	default:
		TRACE("read %06x (PC %06x)\n", (unsigned)a, m68k_get_reg(NULL, M68K_REG_PPC));
		return 0;
	}
}

static void io_write(uint32_t a, uint8_t v) {
	const uint32_t at = a & 0xfffffu;
	switch (at >> 13) {
	case 0x00:
		mac_via_write(a >> 9 & 15u, v);
		break;
	case 0x04000 >> 13:
		mac_scc_write(a & 4u, a & 2u, v);
		break;
	case 0x06000 >> 13:
	case 0x12000 >> 13:
		mac_scsi_dma_write(v);
		break;
	case 0x10000 >> 13:
		if ((a & 0x1ff0u) == 0x0200u) {
			mac_scsi_dma_write(v);
		} else {
			mac_scsi_write(a >> 4 & 7u, v);
		}
		break;
	case 0x14000 >> 13:
		mac_asc_write(a & 0xfffu, v);
		break;
	case 0x16000 >> 13:
		mac_swim_write(a >> 9 & 15u, v);
		break;
	case 0x24000 >> 13:
		mac_ariel_write(a & 3u, v);
		break;
	case 0x26000 >> 13:
		mac_via2_write(a & 0x1fffu, v);
		break;
	default:
		TRACE("write %06x %02x (PC %06x)\n", (unsigned)a, v, m68k_get_reg(NULL, M68K_REG_PPC));
		break;
	}
}

// Whether the bytes of a word there are apart (the sound's buffer, the
// palette, the pseudo-VIA, SCSI's data); the others' are the same one.
static bool byte_device(uint32_t a) {
	const unsigned at = (a & 0xfffffu) >> 13;
	return at == 0x14000 >> 13 || at == 0x24000 >> 13 || at == 0x26000 >> 13 || at == 0x06000 >> 13 ||
		at == 0x12000 >> 13;
}

static bool is_io(uint32_t a) {
	return (a & 0xf00000u) == 0xf00000u;
}

// No expansion card is there to answer.
static void check(uint32_t a, bool write, int bytes) {
	if (!bits24 && a >> 31) {
		m68k_bus_error(a, write, bytes);
	}
}

unsigned int m68k_slow_read_8(unsigned int a) {
	check(a, false, 1);
	a &= 0xffffffu;
	if (is_io(a)) {
		return io_read(a);
	}
	if (overlay && a - ROM_AT < MB) {
		overlay_off();
	}
	const uint8_t *p = m68k_read_page[a >> M68K_PAGE_BITS];
	return p ? p[M68K_IN_PAGE(a)] : 0;
}

unsigned int m68k_slow_read_16(unsigned int a) {
	check(a, false, 2);
	if (is_io(a) && !m68k_read_page[M68K_PAGE_OF(a)] && !byte_device(a)) {
		return m68k_slow_read_8(a) * 0x101u;
	}
	const unsigned high = m68k_fast_read_8(a);
	return high << 8 | m68k_fast_read_8(a + 1);
}

unsigned int m68k_slow_read_32(unsigned int a) {
	check(a, false, 0);
	const unsigned high = m68k_fast_read_16(a);
	return high << 16 | m68k_fast_read_16(a + 2);
}

void m68k_slow_write_8(unsigned int a, unsigned int v) {
	check(a, true, 1);
	a &= 0xffffffu;
	if (is_io(a)) {
		io_write(a, (uint8_t)v);
	}
}

void m68k_slow_write_16(unsigned int a, unsigned int v) {
	check(a, true, 2);
	if (is_io(a) && !m68k_write_page[M68K_PAGE_OF(a)] && !byte_device(a)) {
		m68k_slow_write_8(a, v >> 8);
		return;
	}
	m68k_fast_write_8(a, v >> 8);
	m68k_fast_write_8(a + 1, v);
}

void m68k_slow_write_32(unsigned int a, unsigned int v) {
	check(a, true, 0);
	m68k_fast_write_16(a, v >> 16);
	m68k_fast_write_16(a + 2, v);
}

// ---- power on and reset

static void start(void) {
	irqs = 0;
	m68k_set_irq(0);
	mac_v8_reset();
	mac_egret_reset();
	mac_scsi_reset();
	mac_asc_reset();
	mac_scc_reset();
	mac_swim_reset();
	overlay = true;
	bits24 = false;
	map(0, NULL, 16u * MB, false);
	map_rom(0, 4u * MB);
	map(VRAM_AT, mac_config->vram, MAC_VRAM_SIZE, true);
	map_high();
	m68k_pulse_reset();
}

void mac_init(const mac_config_t *config) {
	mac_config = config;
	mac_floppy_changed();
	memset(config->ram, 0, config->ram_size);
	memset(config->vram, 0, MAC_VRAM_SIZE);
	m68k_init();
	m68k_set_cpu_type(M68K_CPU_TYPE_68020);
	counted = m68ki_instructions;
	instructions = 0;
	cpu.clock_us = config->clock_us;
	runner_init(&mac_runner, &cpu);
	runner_set_speed(&mac_runner, config->khz);
	mac_v8_init();
	mac_egret_init();
	mac_asc_init();
	mac_scc_init();
	start();
}

void mac_reset(void) {
	start();
}

void mac_run(uint32_t max_us) {
	runner_run(&mac_runner, max_us);
	mac_asc_advance();
}

uint64_t mac_instructions(void) {
	return instructions;
}

uint64_t mac_instructions_now(void) {
	return instructions + (uint32_t)(m68ki_instructions - counted);
}

bool mac_halted(void) {
	return m68k_halted();
}
