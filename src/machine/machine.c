// The Z80 machine (machine.h): z80pack's CPU core with picosim's memory,
// ports and boot ROM. The port handlers follow picosim's simio.c (z80pack,
// Copyright (C) 2024-2025 by Udo Munk & Thomas Eberhardt, MIT license).
//
// z80pack keeps the CPU in globals (A, B, PC, T, ...), so only this file
// includes its headers.

#include "machine.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "datetime.h"
#include "runner.h"
#include "sim.h"
#include "simdefs.h"
#include "simglb.h"
#include "simmem.h"
#include "simcore.h"
#include "simio.h"
#include "simport.h"
#include "sd-fdc.h"

#define TIMER_PERIOD_NS 16666667u // 60 Hz
#define KEY_QUEUE 64          // a power of two
#define HWCTL_UNLOCK 0xaa

BYTE __attribute__((aligned(4))) bnk0[65536];
#if NUMSEG > 0
static BYTE __attribute__((aligned(4))) sram_banks[NUMSEG][SEGSIZ];
#endif
BYTE *mem_bank[MEM_PAGES] = {bnk0, bnk0, bnk0, bnk0};
static BYTE selbnk; // the bank selected (select_bank)
static_assert(SEGSIZ == MACHINE_BANK_SIZE, "a bank replaces 0000H-BFFFH");
static_assert(SEGSIZ == (MEM_PAGES - 1) << MEM_PAGE_BITS, "and is whole pages, all but the last");
// Bank n at banks[n - 1]: the SRAM ones, then machine_extra_banks's.
static BYTE *banks[MACHINE_MAX_BANKS];
static unsigned nbanks;

static const machine_platform_t *plat;

static struct {
	runner_t runner;
	// The run from the runner under way (cpu_run): the T-states it began
	// and is to end at, and whether it ended so.
	Tstates_t run_T, end_T;
	bool running, run_over;
	bool halted;         // in HALT with interrupts on (PC past it): waiting for one
	runner_event_t tick; // the 60 Hz timer (port 67), queued while it is on
	BYTE hwctl_lock;
	BYTE sio1_last, sio2_last;
	BYTE aux_held;       // SIO2's received byte
	bool aux_have;
	uint8_t keys[KEY_QUEUE];
	unsigned key_head, key_tail;
	Tstates_t speed_T;   // machine_speed_khz's last sample
	uint64_t speed_time;
	uint64_t speed_cycles, speed_wall; // likewise, at a set speed
	char reason[48];
	BYTE clk_cmd, clk_fmt; // clock: register selected, 1 = decimal (else BCD)
	BYTE clk_days_low;     // register 3's write, for register 4's
	BYTE dinfo_drive;      // port 8: the drive asked about
	bool dinfo_format_read; // its format read: the next IN is the mount count
	uint8_t dinfo_asked;   // drives (bit n) asked about since the reset
	// Port 10: 0 waiting for a command, 1/2 for the DMA address's low/high
	// byte; the address and the last command's status.
	BYTE xfer_state, xfer_status;
	WORD xfer_dma;
	// Port 12: the selected item's bytes and the next to read.
	uint8_t hwinfo[HWINFO_MAX];
	uint8_t hwinfo_len, hwinfo_pos;
	BYTE ay_select; // the AY's selected register
	BYTE tick_high; // port 69: the tick's high byte, latched by IN 68
} m;

// picosim's boot ROM (picosim/roms/bootrom.asm): read drive A track 0
// sector 1 to 0000H and jump there; HALT on a disk error other than "no
// disk".
static const BYTE boot_rom[] = {
	0xf3, 0xaf, 0x32, 0x00, 0xf0, 0x32, 0x02, 0xf0, 0x32, 0x03, 0xf0, 0x3e,
	0x01, 0x32, 0x01, 0xf0, 0x3e, 0x10, 0xd3, 0x04, 0x3e, 0x00, 0xd3, 0x04,
	0x3e, 0xf0, 0xd3, 0x04, 0x3e, 0x20, 0xd3, 0x04, 0xdb, 0x04, 0xb7, 0xca,
	0x00, 0x00, 0xfe, 0x02, 0xca, 0x00, 0x00, 0x76,
};

// ---- time: the runner (runner.h) and z80pack's hooks ----

static uint32_t speed_khz; // machine_set_speed's, kept over machine_init

// The 60 Hz timer's interrupt.
static void timer_tick(void) {
	int_data = 0xff; // RST 38H in IM 0, the vector byte in IM 2
	int_int = true;
}

static void end_run(void) {
	if (m.running && cpu_state == ST_CONTIN_RUN) {
		cpu_state = ST_STOPPED;
		m.run_over = true;
	}
}

// After a port that may take long or add an event: end the run there if
// the time given is over, or the event may be due before the run's end.
static void __attribute__((noinline)) check_run(void) {
	if (m.running && runner_yield(&m.runner)) {
		end_run();
	}
}

// The end of an output that may take long, begun at `start`: its time is not
// the CPU's (cpu_time, for machine_speed_khz). z80pack would read the clock
// around every IN and OUT for that (sim.h: IO_TIMES_ITSELF, bd jey.7); the
// other ports take less than the reads did.
static void slow_out_done(uint64_t start) {
	io_time += plat->clock_us() - start;
	check_run();
}

// z80pack reads the clock every tmax T-states (the run's length, so at its
// end) and at a HALT, for its accounting of the CPU's time: end the run
// there (the CPU loop stops after the current instruction).
uint64_t machine_clock_us(void) {
	if (T >= m.end_T) {
		end_run();
	}
	return plat->clock_us();
}

// HALT with interrupts on: the run ends, and cpu_run goes on only once
// there is an interrupt. PC is past the HALT, as a Z80 pushes it.
void machine_halt_wait(void) {
	m.halted = true;
	cpu_state = ST_STOPPED;
}

// The runner's CPU.
static runner_cpu_state_t cpu_run(uint32_t cycles, uint32_t *done) {
	if (m.halted) {
		if (!int_int) {
			return RUNNER_CPU_WAITING;
		}
		m.halted = false;
	}
	m.run_T = T;
	m.end_T = T + cycles;
	tmax = (int)cycles;
	m.run_over = false;
	m.running = true;
	run_cpu();
	m.running = false;
	*done = (uint32_t)(T - m.run_T);
	if (cpu_error != NONE) {
		return RUNNER_CPU_STOPPED;
	}
	return m.halted ? RUNNER_CPU_WAITING : m.run_over ? RUNNER_CPU_RAN : RUNNER_CPU_STOPPED;
}

static uint64_t cpu_clock_us(void) {
	return plat->clock_us();
}

// Not const: the machine's constants are in flash, and this is read often.
static runner_cpu_t runner_cpu = {.clock_us = cpu_clock_us, .run = cpu_run};

// ---- ports ----

static BYTE sio1s_in(void) {
	BYTE stat = 0x01; // bit 0 = 0: input ready; bit 7 = 0: output ready
	if (m.key_head != m.key_tail) {
		stat &= (BYTE)~0x01;
	}
	return stat;
}

static BYTE sio1d_in(void) {
	if (m.key_head != m.key_tail) {
		m.sio1_last = m.keys[m.key_tail++ % KEY_QUEUE];
	}
	return m.sio1_last;
}

static void sio1d_out(BYTE data) {
	uint64_t start = plat->clock_us();
	plat->console_out(data & 0x7f); // strip parity, some software won't
	slow_out_done(start);
}

// SIO2: one byte held from the platform until the CPU reads it. Bit 0 = 0:
// a byte is there; bit 7 = 1: the platform cannot take one (its transmit
// queue is full), so a BIOS waits instead of losing it.
static BYTE sio2s_in(void) {
	if (!m.aux_have && plat->aux_in(&m.aux_held)) {
		m.aux_have = true;
	}
	BYTE stat = m.aux_have ? 0x00 : 0x01;
	if (plat->aux_out_ready && !plat->aux_out_ready()) {
		stat |= 0x80;
	}
	return stat;
}

static BYTE sio2d_in(void) {
	if (!m.aux_have && plat->aux_in(&m.aux_held)) {
		m.aux_have = true;
	}
	if (m.aux_have) {
		m.sio2_last = m.aux_held;
		m.aux_have = false;
	}
	return m.sio2_last;
}

static void sio2s_out(BYTE data) {
	UNUSED(data);
}

static void sio2d_out(BYTE data) {
	uint64_t start = plat->clock_us();
	plat->aux_out(data);
	slow_out_done(start);
}

// Port 14: SIO2's rate as a CP/M 3 baud code (machine.h).
static const unsigned baud_codes[16] = {0, 50, 75, 110, 134, 150, 300, 600, 1200, 1800, 2400, 3600, 4800, 7200,
	9600, 19200};

static BYTE rate_in(void) {
	if (!plat->aux_rate) {
		return 0xff;
	}
	unsigned rate = plat->aux_rate();
	for (BYTE code = 1; code < 16; ++code) {
		if (baud_codes[code] == rate) {
			return code;
		}
	}
	return 0;
}

static void rate_out(BYTE data) {
	if (plat->aux_set_rate && data < 16) {
		plat->aux_set_rate(baud_codes[data]);
	}
}

static BYTE prts_in(void) {
	return !plat->printer_ready || plat->printer_ready() ? MACHINE_PRINTER_READY : MACHINE_PRINTER_BUSY;
}

static BYTE prtd_in(void) {
	return 0x1a; // CP/M EOF
}

static void prts_out(BYTE data) {
	if (data == MACHINE_PRINTER_END && plat->printer_end) {
		plat->printer_end();
	}
}

static void prtd_out(BYTE data) {
	if (plat->printer_out) {
		uint64_t start = plat->clock_us();
		plat->printer_out(data);
		slow_out_done(start);
	}
}

static void led_out(BYTE data) {
	UNUSED(data); // picosim's RGB LED
}

// Banks available in the high nibble, the selected one in the low.
static void select_bank(BYTE bank) {
	selbnk = bank;
	BYTE *memory = bank ? banks[bank - 1] : bnk0;
	for (unsigned i = 0; i < MEM_PAGES - 1; ++i) {
		mem_bank[i] = memory;
	}
}

static BYTE mmu_in(void) {
	return (BYTE)(nbanks << 4 | selbnk);
}

static void mmu_out(BYTE data) {
	if (data > nbanks) {
		snprintf(m.reason, sizeof m.reason, "MMU: no bank %u (%u fitted) at 0x%04x", data, nbanks, PC);
		cpu_error = IOERROR;
		cpu_state = ST_STOPPED;
		return;
	}
	select_bank(data);
}

static BYTE timer_in(void) {
	return m.tick.queued ? 1 : 0;
}

static void __attribute__((cold)) timer_out(BYTE data) {
	if (data != 1) {
		runner_cancel(&m.runner, &m.tick);
	} else if (!m.tick.queued) {
		m.tick.fn = timer_tick;
		uint64_t now = runner_time(&m.runner, m.running ? (uint32_t)(T - m.run_T) : 0);
		runner_at(&m.runner, &m.tick, now + TIMER_PERIOD_NS, TIMER_PERIOD_NS);
		check_run();
	}
}

// The millisecond tick: the low byte, the high one latched with it.
static BYTE tick_low_in(void) {
	uint64_t ms = plat->clock_us() / 1000u;
	m.tick_high = (BYTE)(ms >> 8);
	return (BYTE)ms;
}

static BYTE tick_high_in(void) {
	return m.tick_high;
}

// ---- the AY-3-8910 ----

static void ay_select_out(BYTE data) {
	m.ay_select = data;
}

static void ay_write_out(BYTE data) {
	if (plat->sound_write) {
		plat->sound_write(m.ay_select, data);
	}
}

static BYTE ay_read_in(void) {
	return plat->sound_read ? plat->sound_read(m.ay_select) : IO_DATA_UNUSED;
}

static BYTE hwctl_in(void) {
	return m.hwctl_lock;
}

// Locked until 0xAA is written; then one command: bit 7 halts the machine
// (BYE.COM), bit 6 resets it (RESET.COM). The CPU switches (bits 5, 4) do
// nothing: there is no 8080.
static void hwctl_out(BYTE data) {
	if (m.hwctl_lock) {
		if (data == HWCTL_UNLOCK) {
			m.hwctl_lock = 0;
		}
		return;
	}
	m.hwctl_lock = 0xff;
	if (data & 0x80) {
		cpu_error = IOHALT;
		cpu_state = ST_STOPPED;
	} else if (data & 0x40) {
		machine_reset();
	}
}

// The clock (ports 65/66), as z80pack's rtc80.c reads it but without the C
// library's localtime: the platform's wall clock (time_get), or without
// one 1.1.2026 plus the time since power-on. Register 3/4: days since
// 1.1.1978 (CP/M 3's day number); 6: the month 0-11 and 7: the year - 1900,
// as rtc80.c gives them. Writes (ours, machine.h) set it through time_set.
static BYTE to_bcd(unsigned v) {
	return (BYTE)((v / 10 % 10) << 4 | v % 10);
}

static uint32_t clock_now(void) {
	if (plat->time_get) {
		return plat->time_get();
	}
	return DATETIME_DEFAULT_DAYS * DATETIME_DAY + (uint32_t)(plat->clock_us() / 1000000u);
}

static BYTE clkc_in(void) {
	return m.clk_fmt;
}

static void clkc_out(BYTE data) {
	m.clk_cmd = data;
	if (data == 255) {
		m.clk_fmt ^= 1;
	}
}

static BYTE clkd_in(void) {
	uint32_t secs = clock_now(), days = secs / DATETIME_DAY;
	datetime_t t;
	datetime_from_secs(secs, &t);
	unsigned v;
	switch (m.clk_cmd) {
	case 0:
		v = t.sec;
		break;
	case 1:
		v = t.min;
		break;
	case 2:
		v = t.hour;
		break;
	case 3:
		return (BYTE)days;
	case 4:
		return (BYTE)(days >> 8);
	case 5:
		v = t.mday;
		break;
	case 6:
		v = t.month - 1u;
		break;
	case 7:
		v = t.year - 1900u;
		break;
	default:
		return 0;
	}
	return m.clk_fmt ? (BYTE)v : to_bcd(v);
}

static void clkd_out(BYTE data) {
	if (!plat->time_set) {
		return;
	}
	uint32_t secs = clock_now(), days = secs / DATETIME_DAY, day_secs = secs % DATETIME_DAY;
	unsigned v = data, hour = day_secs / 3600, min = day_secs / 60 % 60, sec = day_secs % 60;
	if (m.clk_cmd <= 2 && !m.clk_fmt) {
		if ((data & 0x0f) > 9 || data >> 4 > 9) {
			return;
		}
		v = (data >> 4) * 10u + (data & 0x0fu);
	}
	switch (m.clk_cmd) {
	case 0:
		sec = v;
		break;
	case 1:
		min = v;
		break;
	case 2:
		hour = v;
		break;
	case 3:
		m.clk_days_low = data;
		return;
	case 4:
		days = (uint32_t)data << 8 | m.clk_days_low;
		break;
	default:
		return;
	}
	// The last whole day of the count is 49710 (datetime.h).
	if (sec > 59 || min > 59 || hour > 23 || days < 1 || days > 49710) {
		return;
	}
	plat->time_set(days * DATETIME_DAY + hour * 3600u + min * 60u + sec);
}

// Port 8: the format of the disk in the drive last written, then (IN
// again) how many images have been mounted on it.
static void dinfo_out(BYTE data) {
	m.dinfo_drive = data;
	m.dinfo_format_read = false;
}

static BYTE dinfo_in(void) {
	if (m.dinfo_format_read) {
		return plat->disk_mounts ? plat->disk_mounts(m.dinfo_drive) : 0;
	}
	m.dinfo_format_read = true;
	if (m.dinfo_drive < 8) {
		m.dinfo_asked |= (uint8_t)(1u << m.dinfo_drive);
	}
	return plat->disk_format ? plat->disk_format(m.dinfo_drive) : 0;
}

// A hard-disk image is only read or written for a system that asked port 8
// for its format (bd f8w.7): a BIOS that does not ask (picosim's CP/M 3 and
// MP/M) takes every drive for an 8" floppy, whose tracks and sectors fit
// inside a hard disk's, so it would read garbage and write over the image.
static bool disk_refused(int drive) {
	if (drive < 0 || drive >= 8 || (m.dinfo_asked & (1u << drive)) || !plat->disk_format) {
		return false;
	}
	return plat->disk_format((unsigned)drive) >= 2;
}

// Port 10: the file transfer device (machine.h). Input and output move
// between memory at the DMA address and the platform's buffer. Cold: built
// for size, as all code takes SRAM.
static void __attribute__((cold)) xfer_out(BYTE data) {
	if (m.xfer_state == 1) {
		m.xfer_dma = data;
		m.xfer_state = 2;
		return;
	}
	if (m.xfer_state == 2) {
		m.xfer_dma |= (WORD)(data << 8);
		m.xfer_state = 0;
		return;
	}
	uint8_t cmd = data & 0xf0, volume = data & 0x0f;
	if (cmd == XFER_SETDMA) {
		m.xfer_state = 1;
		m.xfer_status = XFER_ST_OK;
		return;
	}
	unsigned in = cmd == XFER_WRITE ? XFER_RECORD
		: cmd == XFER_FIND_FIRST || cmd == XFER_OPEN || cmd == XFER_CREATE || cmd == XFER_DELETE ? XFER_NAME
		: 0;
	unsigned out = cmd == XFER_READ ? XFER_RECORD : cmd == XFER_FIND_FIRST || cmd == XFER_FIND_NEXT ? XFER_ENTRY : 0;
	uint64_t start = plat->clock_us();
	uint8_t buf[XFER_RECORD];
	memset(buf, 0, sizeof buf);
	for (unsigned i = 0; i < in; ++i) {
		buf[i] = dma_read((WORD)(m.xfer_dma + i));
	}
	m.xfer_status = plat->xfer ? plat->xfer(cmd, volume, buf) : XFER_ST_NO_VOLUME;
	if (m.xfer_status == XFER_ST_OK) {
		for (unsigned i = 0; i < out; ++i) {
			dma_write((WORD)(m.xfer_dma + i), buf[i]);
		}
	}
	slow_out_done(start);
}

static BYTE xfer_in(void) {
	return m.xfer_status;
}

// Port 12: the hardware information device (machine.h). Cold, as port 10.
static void __attribute__((cold)) hwinfo_out(BYTE data) {
	uint64_t start = plat->clock_us();
	size_t len = 0;
	if (data == HWINFO_ID) {
		static const uint8_t id[] = {'H', 'W', HWINFO_VERSION};
		memcpy(m.hwinfo, id, sizeof id);
		len = sizeof id;
	} else if (plat->hwinfo) {
		len = plat->hwinfo(data, m.hwinfo);
	}
	m.hwinfo_len = (uint8_t)(len < HWINFO_MAX ? len : HWINFO_MAX);
	m.hwinfo_pos = 0;
	slow_out_done(start);
}

static BYTE hwinfo_in(void) {
	if (!plat->hwinfo) {
		return IO_DATA_UNUSED;
	}
	return m.hwinfo_pos < m.hwinfo_len ? m.hwinfo[m.hwinfo_pos++] : 0;
}

// Text and its 0 in room bytes (at least 1), cut to fit; returns the length.
static size_t hwinfo_put(uint8_t *buf, const char *text, size_t room) {
	size_t n = strlen(text);
	if (n > room - 1) {
		n = room - 1;
	}
	memcpy(buf, text, n);
	buf[n] = 0;
	return n + 1;
}

size_t hwinfo_text(uint8_t *buf, const char *text) {
	return hwinfo_put(buf, text, HWINFO_MAX);
}

size_t hwinfo_record(uint8_t *buf, uint8_t status, const char *name, const char *detail) {
	buf[0] = status;
	size_t n = 1 + hwinfo_put(buf + 1, name, HWINFO_MAX - 2); // room for the detail's 0
	return n + hwinfo_put(buf + n, detail, HWINFO_MAX - n);
}

static BYTE fpsw_in(void) {
	return 0;
}

static void fpsw_out(BYTE data) {
	UNUSED(data);
}

// The disk controller: a sector can take milliseconds.
static void disk_out(BYTE data) {
	uint64_t start = plat->clock_us();
	fdc_out(data);
	slow_out_done(start);
}

// Not const: read on every IN and OUT, and this file's constants are in flash
// (ld/section_copy_to_ram_rodata.incl), which a disk access drops from the
// cache (bd jey.5).
in_func_t *port_in[256] = {
	[0] = sio1s_in,
	[1] = sio1d_in,
	[2] = sio2s_in,
	[3] = sio2d_in,
	[4] = fdc_in,
	[MACHINE_PRINTER_STATUS] = prts_in,
	[MACHINE_PRINTER_DATA] = prtd_in,
	[8] = dinfo_in,
	[10] = xfer_in,
	[12] = hwinfo_in,
	[MACHINE_SERIAL_RATE] = rate_in,
	[64] = mmu_in,
	[65] = clkc_in,
	[66] = clkd_in,
	[67] = timer_in,
	[MACHINE_TICK_LOW] = tick_low_in,
	[MACHINE_TICK_HIGH] = tick_high_in,
	[160] = hwctl_in,
	[MACHINE_AY_DATA] = ay_read_in,
	[254] = fpsw_in,
	[255] = fpsw_in,
};

out_func_t *port_out[256] = {
	[0] = led_out,
	[1] = sio1d_out,
	[2] = sio2s_out,
	[3] = sio2d_out,
	[4] = disk_out,
	[MACHINE_PRINTER_STATUS] = prts_out,
	[MACHINE_PRINTER_DATA] = prtd_out,
	[8] = dinfo_out,
	[10] = xfer_out,
	[12] = hwinfo_out,
	[MACHINE_SERIAL_RATE] = rate_out,
	[64] = mmu_out,
	[65] = clkc_out,
	[66] = clkd_out,
	[67] = timer_out,
	[160] = hwctl_out,
	[MACHINE_AY_DATA] = ay_write_out,
	[MACHINE_AY_SELECT] = ay_select_out,
	[254] = fpsw_out,
	[255] = fpsw_out,
};

// ---- the disk controller's platform functions (sd-fdc.h) ----

BYTE read_sec(int drive, int track, int sector, WORD addr) {
	if (addr > 0x10000 - SEC_SZ) {
		return FDC_STAT_DMAADR;
	}
	if (disk_refused(drive)) {
		return FDC_STAT_NODISK;
	}
	uint8_t buf[SEC_SZ];
	BYTE st = plat->disk_read((unsigned)drive, (unsigned)track, (unsigned)sector, buf);
	if (st == FDC_STAT_OK) {
		for (unsigned i = 0; i < SEC_SZ; ++i) {
			dma_write((WORD)(addr + i), buf[i]);
		}
	}
	return st;
}

BYTE write_sec(int drive, int track, int sector, WORD addr) {
	if (addr > 0x10000 - SEC_SZ) {
		return FDC_STAT_DMAADR;
	}
	if (disk_refused(drive)) {
		return FDC_STAT_NODISK;
	}
	uint8_t buf[SEC_SZ];
	for (unsigned i = 0; i < SEC_SZ; ++i) {
		buf[i] = dma_read((WORD)(addr + i));
	}
	return plat->disk_write((unsigned)drive, (unsigned)track, (unsigned)sector, buf);
}

void get_fdccmd(BYTE *cmd, WORD addr) {
	for (unsigned i = 0; i < 4; ++i) {
		cmd[i] = dma_read((WORD)(addr + i));
	}
}

// ---- the machine ----

void machine_reset(void) {
	runner_cancel(&m.runner, &m.tick);
	m.halted = false;
	m.hwctl_lock = 0xff;
	m.dinfo_asked = 0; // the next system has to ask again
	// No file stays open for a program that is gone.
	m.xfer_state = 0;
	m.xfer_status = XFER_ST_OK;
	if (plat->xfer) {
		uint8_t buf[XFER_RECORD];
		plat->xfer(XFER_RESET, 0, buf);
	}
	if (plat->aux_set_rate) {
		plat->aux_set_rate(0); // SET-UP's rate again
	}
	m.ay_select = 0;
	if (plat->sound_write) {
		for (uint8_t r = 0; r <= MACHINE_AY_STEREO; ++r) {
			plat->sound_write(r, 0);
		}
	}
	reset_cpu();
	select_bank(0);
	PC = ROM_PAGE;
}

unsigned machine_extra_max(void) {
	return MACHINE_MAX_BANKS - NUMSEG;
}

void machine_extra_banks(void *memory, unsigned count) {
	nbanks = 0;
#if NUMSEG > 0
	while (nbanks < NUMSEG) {
		banks[nbanks] = sram_banks[nbanks];
		++nbanks;
	}
#endif
	BYTE *at = memory;
	for (unsigned i = 0; at && i < count && nbanks < MACHINE_MAX_BANKS; ++i) {
		banks[nbanks++] = at + (size_t)i * SEGSIZ;
	}
}

uint8_t *machine_bank(unsigned bank) {
	return bank >= 1 && bank <= nbanks ? banks[bank - 1] : NULL;
}

unsigned machine_banks(void) {
	return nbanks;
}

void machine_init(const machine_platform_t *platform) {
	plat = platform;
	memset(&m, 0, sizeof m);
	runner_init(&m.runner, &runner_cpu);
	machine_set_speed(speed_khz);
	if (!nbanks) {
		machine_extra_banks(NULL, 0);
	}
	// Noise, as in a real machine after power on.
	for (size_t i = 0; i < ROM_PAGE; ++i) {
		bnk0[i] = (BYTE)rand();
	}
	for (unsigned b = 0; b < nbanks; ++b) {
		for (size_t i = 0; i < SEGSIZ; ++i) {
			banks[b][i] = (BYTE)rand();
		}
	}
	memset(bnk0 + ROM_PAGE, 0xff, 0x10000 - ROM_PAGE);
	memcpy(bnk0 + ROM_PAGE, boot_rom, sizeof boot_rom);
	init_cpu();
	f_value = 0; // z80pack's own speed limit: the runner's is used
	machine_reset();
	m.speed_T = T;
	m.speed_time = cpu_time;
}

machine_state_t machine_run(uint32_t us) {
	return runner_run(&m.runner, us) == RUNNER_STOPPED ? MACHINE_STOPPED : MACHINE_RUNNING;
}

const char *machine_stop_reason(void) {
	switch (cpu_error) {
	case NONE:
		snprintf(m.reason, sizeof m.reason, "Stopped at 0x%04x", PC);
		break;
	case OPHALT:
		snprintf(m.reason, sizeof m.reason, "HALT with interrupts off at 0x%04x", (WORD)(PC - 1));
		break;
	case IOHALT:
		snprintf(m.reason, sizeof m.reason, "System halted");
		break;
	case IOERROR:
		break; // set by the port handler
	case OPTRAP1:
	case OPTRAP2:
	case OPTRAP4: {
		// PC is past the opcode's bytes (prefixes, a DD CB / FD CB
		// displacement): show them.
		unsigned n = cpu_error == OPTRAP1 ? 1 : cpu_error == OPTRAP2 ? 2 : 4;
		WORD at = (WORD)(PC - n);
		int len = snprintf(m.reason, sizeof m.reason, "Unknown instruction");
		for (unsigned i = 0; i < n; ++i) {
			len += snprintf(m.reason + len, sizeof m.reason - (size_t)len, " %02X", getmem((WORD)(at + i)));
		}
		snprintf(m.reason + len, sizeof m.reason - (size_t)len, " at 0x%04x", at);
		break;
	}
	case USERINT:
		snprintf(m.reason, sizeof m.reason, "Interrupted at 0x%04x", PC);
		break;
	case INTERROR:
		snprintf(m.reason, sizeof m.reason, "Bad interrupt data 0x%02x", int_data & 0xff);
		break;
	default:
		snprintf(m.reason, sizeof m.reason, "CPU error %d at 0x%04x", cpu_error, PC);
		break;
	}
	return m.reason;
}

bool machine_key(uint8_t c) {
	if (m.key_head - m.key_tail >= KEY_QUEUE) {
		return false;
	}
	m.keys[m.key_head++ % KEY_QUEUE] = c;
	return true;
}

void machine_set_speed(uint32_t khz) {
	speed_khz = khz;
	if (plat) {
		runner_set_speed(&m.runner, khz);
		machine_speed_khz(); // measured from here
	}
}

uint32_t __attribute__((cold)) machine_speed_khz(void) {
	if (!plat) {
		return 0; // before machine_init: the status line is drawn first
	}
	Tstates_t dt = T - m.speed_T;
	uint64_t us = cpu_time - m.speed_time;
	m.speed_T = T;
	m.speed_time = cpu_time;
	uint64_t cycles = m.runner.cycles - m.speed_cycles, now = plat->clock_us();
	uint64_t wall = now - m.speed_wall;
	m.speed_cycles = m.runner.cycles;
	m.speed_wall = now;
	if (speed_khz) { // what came of it: less where the CPU cannot keep up
		dt = cycles;
		us = wall;
	}
	return us ? (uint32_t)(dt * 1000 / us) : 0;
}
