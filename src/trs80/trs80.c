// The TRS-80 around its Z80: z80pack's core (lib/z80pack, Copyright (C)
// 1987-2025 by Udo Munk and others, MIT license) run by the runner, its
// ports and its interrupts. The ports are in docs/ideas/trs80.md, section 1.
//
// What the interrupt and NMI latches and their masks do follows xtrs's
// trs_interrupt.c (Copyright (c) 1996-2020, Timothy P. Mann, MIT-style), the
// cassette output's levels its trs_cassette.c (the same copyright) and
// trs_io.c (Copyright (C) 1992 Clarendon Hill Software, permissive; portions
// copyright (c) 1996-2018, Timothy P. Mann). The licenses:
// docs/licenses/xtrs.txt.

#include "trs80_internal.h"

#include <string.h>

#include "datetime.h"
#include "runner.h"
#include "sim.h"
#include "simdefs.h"
#include "simglb.h"
#include "simcore.h"
#include "simio.h"
#include "simmem.h"
#include "simport.h"
#include "speaker.h"
#include "trs80_frehd.h"
#include "trs80_hard.h"
#include "wd1793.h"

static uint32_t set_khz; // the user's, TRS80_SPEED_OWN: the program's
static const trs80_printer_t *printer; // NULL: none
static speaker_t *speaker; // NULL: none

#define FRAME_NS 16666667u // 60 Hz, as the American machines

static uint32_t own_khz(void);

static struct {
	runner_t runner;
	// The run from the runner under way (cpu_run): the T-states it began
	// and is to end at.
	Tstates_t run_T, end_T;
	bool running;
	bool halted;            // in HALT (PC past it)
	runner_event_t frame;   // the picture's, the timer's source
	runner_event_t speed;   // a new speed, as it cannot change within a run
	runner_event_t disk;    // the disk controller's next step
	// The disk controller's clock (disk_ns): the machine's time, at the
	// user's speed faster or slower by as much as the CPU, from the base on.
	uint64_t disk_base, disk_base_ns;
	uint32_t disk_num, disk_den;
	bool odd_frame;
	uint8_t int_latch, int_mask; // port E0h
	uint8_t nmi_latch, nmi_mask; // port E4h
	bool nmi_line;
	uint8_t options; // port 84h's last write
	uint8_t mode;    // port ECh's
	bool speaker_up; // port 90h's bit
	int8_t cassette; // the cassette output heard: 1 high, 0 the middle, -1 low
	uint8_t crtc_reg, crtc[32]; // ports 88h, 89h
} m;

// ---- running: the runner (runner.h) and z80pack's hooks (simport.h)

// The CPU stops after the instruction it is in.
static void end_run(void) {
	if (m.running && cpu_state == ST_CONTIN_RUN) {
		cpu_state = ST_STOPPED;
	}
}

void trs80_check_end(void) {
	if (T >= m.end_T) {
		end_run();
	}
}

void trs80_halt_wait(void) {
	m.halted = true;
	cpu_state = ST_STOPPED;
}

// What ends a HALT. With interrupts off only an NMI does.
static bool wakes(void) {
	return int_nmi || (int_int && IFF == 3);
}

// The runner's CPU. It never stops for good.
static runner_cpu_state_t cpu_run(uint32_t cycles, uint32_t *done) {
	if (m.halted) {
		if (!wakes()) {
			return RUNNER_CPU_WAITING;
		}
		m.halted = false;
	}
	m.run_T = T;
	m.end_T = T + cycles;
	tmax = (int)cycles;
	m.running = true;
	run_cpu();
	m.running = false;
	if (cpu_error != NONE) {
		T += 8; // an opcode there is none of, which a Z80 passes over
	}
	*done = (uint32_t)(T - m.run_T);
	return m.halted && !wakes() ? RUNNER_CPU_WAITING : RUNNER_CPU_RAN;
}

static runner_cpu_t runner_cpu = {.run = cpu_run};

// ---- interrupts

static void update_int(void) {
	int_int = (m.int_latch & m.int_mask) != 0;
}

void trs80_int(uint8_t bit, bool up) {
	m.int_latch = up ? m.int_latch | bit : m.int_latch & (uint8_t)~bit;
	update_int();
}

static void update_nmi(void) {
	bool line = (m.nmi_latch & m.nmi_mask) != 0;
	if (line && !m.nmi_line) {
		int_nmi = true;
	}
	m.nmi_line = line;
}

void trs80_nmi(uint8_t bit, bool up) {
	m.nmi_latch = up ? m.nmi_latch | bit : m.nmi_latch & (uint8_t)~bit;
	update_nmi();
}

#define MODE_FAST 0x40      // port ECh: 4 MHz
#define MODE_SPECIAL 0x08   // C0-FF: the special characters, else the alternate ones
#define MODE_WIDE 0x04
#define MODE_MOTOR 0x02     // the cassette's
#define MODE_READ 0x7e      // its bits read back at port FFh

// The timer is the picture's vertical sync, halved at 2 MHz.
static void on_frame(void) {
	wd1793_tick();
	m.odd_frame = !m.odd_frame;
	if (m.odd_frame || (m.mode & MODE_FAST)) {
		trs80_int(TRS80_INT_TIMER, true);
		trs80_keyboard_tick();
	}
}

static BYTE int_in(void) {
	return (BYTE)~m.int_latch; // all of it, let through or not
}

static void int_out(BYTE data) {
	m.int_mask = data;
	update_int();
}

// Only bits 5 to 7 are there, and 0, which is always 0 (xtrs: the Model
// III's schematic).
static BYTE nmi_in(void) {
	return (BYTE)~(m.nmi_latch | 0x01);
}

static void nmi_out(BYTE data) {
	m.nmi_mask = data & (TRS80_NMI_INTRQ | TRS80_NMI_MOTOR_OFF);
	update_nmi();
}

static BYTE timer_in(void) {
	trs80_int(TRS80_INT_TIMER, false);
	return IO_DATA_UNUSED;
}

// ---- ports

uint32_t trs80_khz(void) {
	if (set_khz == TRS80_SPEED_FREE) {
		return 0;
	}
	return set_khz != TRS80_SPEED_OWN ? set_khz : own_khz();
}

uint64_t trs80_time_ns(void) {
	return runner_time(&m.runner, m.running ? (uint32_t)(T - m.run_T) : 0);
}

uint64_t trs80_cycles(void) {
	return m.runner.cycles + (m.running ? (uint32_t)(T - m.run_T) : 0);
}

// The disk's time. At a speed of the user's, the drives turn faster or slower
// by as much as the CPU: the systems count Z80 cycles for what a disk takes
// (LS-DOS's @CKDRV waits 0900h passes for an index hole: a turn at 4 MHz,
// and says "Illegal drive number" at 8), so a disk turns, steps and transfers
// in the cycles it would at the program's own speed. The CPU's speed is not
// touched, nor the 60 Hz timer.
static uint64_t disk_ns(void) {
	const uint64_t ns = trs80_time_ns() - m.disk_base;
	return m.disk_base_ns + (m.disk_den ? ns * m.disk_num / m.disk_den : ns);
}

// The program's own speed (port ECh's), which its timing loops count on.
static uint32_t own_khz(void) {
	return m.mode & MODE_FAST ? TRS80_FAST_KHZ : TRS80_SLOW_KHZ;
}

static void on_speed(void) {
	m.disk_base_ns = disk_ns();
	m.disk_base = trs80_time_ns();
	const uint32_t khz = trs80_khz();
	const bool scaled = set_khz != TRS80_SPEED_OWN && set_khz != TRS80_SPEED_FREE;
	m.disk_num = scaled ? khz : 1;
	m.disk_den = scaled ? own_khz() : 1;
	runner_set_speed(&m.runner, khz);
}

void trs80_set_speed(uint32_t khz) {
	set_khz = khz;
	if (m.runner.cpu) { // else the start's reset takes it
		on_speed();
	}
}

static void mode_out(BYTE data) {
	uint8_t changed = data ^ m.mode;
	m.mode = data;
	if (changed & MODE_FAST) {
		// What ran so far ran at the old speed: the run ends here.
		runner_at(&m.runner, &m.speed, runner_time(&m.runner, (uint32_t)(T - m.run_T)), 0);
		end_run();
	}
}

static void crtc_address_out(BYTE data) {
	m.crtc_reg = data % sizeof m.crtc;
}

static void crtc_data_out(BYTE data) {
	m.crtc[m.crtc_reg] = data;
}

void trs80_event_at(runner_event_t *e, uint64_t at, uint32_t period_ns) {
	runner_at(&m.runner, e, at, period_ns);
	end_run(); // it may come before the run's end
}

void trs80_event_cancel(runner_event_t *e) {
	runner_cancel(&m.runner, e);
}

// ---- the disk controller (wd1793.h)

_Static_assert(WD1793_TICK_HZ == 60, "on_frame is its tick");

static void disk_after(uint32_t ns) {
	const uint64_t machine_ns = m.disk_num ? ((uint64_t)ns * m.disk_den + m.disk_num - 1) / m.disk_num : ns;
	runner_at(&m.runner, &m.disk, trs80_time_ns() + machine_ns, 0);
	end_run(); // it may come before the run's end
}

static void disk_cancel(void) {
	runner_cancel(&m.runner, &m.disk);
}

static void disk_intrq(bool up) {
	trs80_nmi(TRS80_NMI_INTRQ, up);
}

static void disk_motor(bool on) {
	trs80_nmi(TRS80_NMI_MOTOR_OFF, !on);
}

// Only the ROM's own code sees the disk that starts the system on the hard
// disk: to that, drive 0 is empty.
static const uint8_t *disk_boot_track(unsigned *len) {
	return trs80_memory_rom() && PC < TRS80_ROM_SIZE ? trs80_frehd_boot_track(len) : NULL;
}

static const wd1793_board_t disk_board = {.now_ns = disk_ns, .after = disk_after, .cancel = disk_cancel,
	.intrq = disk_intrq, .motor = disk_motor, .boot_track = disk_boot_track};

static BYTE disk_status_in(void) {
	return wd1793_read(0);
}

static BYTE disk_track_in(void) {
	return wd1793_read(1);
}

static BYTE disk_sector_in(void) {
	return wd1793_read(2);
}

static BYTE disk_data_in(void) {
	return wd1793_read(3);
}

static void disk_command_out(BYTE data) {
	wd1793_write(0, data);
}

static void disk_track_out(BYTE data) {
	wd1793_write(1, data);
}

static void disk_sector_out(BYTE data) {
	wd1793_write(2, data);
}

static void disk_data_out(BYTE data) {
	wd1793_write(3, data);
}

// The systems write it before every byte of a transfer, with the wait: what
// the controller does next happens now then, and the CPU has waited for it.
// Free running, where the time is not the cycles', nothing is waited for.
static void disk_select_out(BYTE data) {
	wd1793_select(data);
	while (wd1793_waits()) {
		const uint64_t now = trs80_time_ns();
		if (m.runner.khz && m.disk.at > now) {
			T += (m.disk.at - now) * m.runner.khz / 1000000u + 1;
		}
		disk_cancel();
		wd1793_due();
	}
}

// ---- the hard disk controller (trs80_hard.h)

// Where the card took its time the run ends: the runner is to see it.
#define HARD_PORT(name, device, reg) \
	static BYTE hard_##name##_in(void) { \
		return trs80_##device##_in(reg); \
	} \
	static void hard_##name##_out(BYTE data) { \
		if (trs80_##device##_out(reg, data)) { \
			end_run(); \
		} \
	}
HARD_PORT(protect, hard, HARD_PROTECT)
HARD_PORT(control, hard, HARD_CONTROL)
HARD_PORT(data, hard, HARD_DATA)
HARD_PORT(error, hard, HARD_ERROR)
HARD_PORT(count, hard, HARD_COUNT)
HARD_PORT(sector, hard, HARD_SECTOR)
HARD_PORT(cyllo, hard, HARD_CYLINDER)
HARD_PORT(cylhi, hard, HARD_CYLINDER + 1)
HARD_PORT(sdh, hard, HARD_SDH)
HARD_PORT(status, hard, HARD_STATUS)
// FreHD's (trs80_frehd.h)
HARD_PORT(data2, frehd, FREHD_DATA)
HARD_PORT(size2, frehd, FREHD_SIZE)
HARD_PORT(command2, frehd, FREHD_COMMAND)
HARD_PORT(error2, frehd, FREHD_ERROR)

void trs80_set_printer(const trs80_printer_t *p) {
	printer = p;
}

static BYTE printer_in(void) {
	return !printer || printer->ready() ? TRS80_PRINTER_READY : TRS80_PRINTER_BUSY;
}

// A byte sent while it is busy is lost, as the programs wait for it.
static void printer_out(BYTE data) {
	if (printer && printer->ready()) {
		printer->put(data);
	}
}

void trs80_set_speaker(speaker_t *s) {
	speaker = s;
}

static bool tape_heard; // trs80_set_tape_sound's

void trs80_set_tape_sound(bool heard) {
	tape_heard = heard;
}

// Both outputs on the one speaker, each as loud as the other from end to
// end: -SPEAKER_ONE / 2 to 3 * SPEAKER_ONE / 2, which fits its int16_t.
static void sound_set(bool up, int8_t cassette) {
	m.speaker_up = up;
	m.cassette = cassette;
	if (speaker) {
		speaker_level(speaker, trs80_time_ns(), (int16_t)((up ? SPEAKER_ONE : 0) + cassette * (SPEAKER_ONE / 2)));
	}
}

static void speaker_out(BYTE data) {
	sound_set(data & 1, m.cassette);
}

// The cassette output, which games play through (bd k3o.34): bit 0 pulls it
// up from the middle, bit 1 down, and both leave it there (xtrs: 0.46 V, 0.85,
// 0.00, and again close to 0.46), so each bit can be a voice of its own.
// With the motor on it is a recording (CSAVE), heard if the user likes
// (bd k3o.35): else the level stays as it was, which is silence without a
// click.
static void cassette_out(BYTE data) {
	const int8_t level = (int8_t)((data & 1) - (data >> 1 & 1));
	if ((tape_heard || !(m.mode & MODE_MOTOR)) && level != m.cassette) { // players write the same one again and again
		sound_set(m.speaker_up, level);
	}
}

// The cassette's bits, 7 and 0: nothing on it.
static BYTE cassette_in(void) {
	return m.mode & MODE_READ;
}

#define OPT_80 0x04      // port 84h: 80x24
#define OPT_INVERSE 0x08 // codes 80-FF are 00-7F inverted

static void options_out(BYTE data) {
	if (data != m.options) {
		m.options = data;
		trs80_memory_map(data);
	}
}

// ---- the date and time for the systems' start (trs80_set_clock)

static bool (*wall_clock)(uint32_t *secs);

void trs80_set_clock(bool (*clock)(uint32_t *secs)) {
	wall_clock = clock;
}

bool trs80_wall_clock(uint32_t *secs) {
	return wall_clock && wall_clock(secs);
}

// Where a system keeps its time (seconds, minutes, hours), its date, and
// whether it is not to ask for them (SYSTEM (DATE=NO), (TIME=NO)).
typedef struct {
	uint16_t time, year, month, day, no_date, no_time;
	uint8_t year_base, month_xor;
} system_clock_t;
static const system_clock_t lsdos_clock = {0x002d, 0x0033, 0x0035, 0x0034, 0x04c2, 0x04c3, 0, 0};
static const system_clock_t ldos_clock = {0x4217, 0x4413, 0x442f, 0x4457, 0x43c2, 0x43c3, 80, 0x50};

static bool clock_read(datetime_t *t) {
	uint32_t secs;
	if (!trs80_wall_clock(&secs)) {
		return false;
	}
	datetime_from_secs(secs, t);
	return t->year >= 1980 && t->year <= 2079; // what the systems take
}

// The start-up goes on as with the flag it looked at before: with a date in
// memory it does not ask, but works out the weekday and the rest.
static BYTE clock_date_in(const system_clock_t *s) {
	datetime_t t;
	if (clock_read(&t)) {
		memwrt(s->year, (BYTE)(t.year - 1900 - s->year_base));
		memwrt(s->month, t.month ^ s->month_xor);
		memwrt(s->day, t.mday);
	}
	return memrdr(s->no_date);
}

static BYTE clock_time_in(const system_clock_t *s) {
	datetime_t t;
	if (!clock_read(&t)) {
		return memrdr(s->no_time);
	}
	memwrt(s->time, t.sec);
	memwrt(s->time + 1, t.min);
	memwrt(s->time + 2, t.hour);
	return 0xff; // not to ask
}

static BYTE lsdos_date_in(void) {
	return clock_date_in(&lsdos_clock);
}

static BYTE lsdos_time_in(void) {
	return clock_time_in(&lsdos_clock);
}

static BYTE ldos_date_in(void) {
	return clock_date_in(&ldos_clock);
}

static BYTE ldos_time_in(void) {
	return clock_time_in(&ldos_clock);
}

// A port's address is not decoded in full: most are there four times.
#define X4(port, fn) [port] = (fn), [(port) + 1] = (fn), [(port) + 2] = (fn), [(port) + 3] = (fn)

// A port that is not here reads FFh.
in_func_t *const port_in[256] = {
	[TRS80_PORT_CLOCK] = lsdos_date_in,
	[TRS80_PORT_CLOCK + 1] = lsdos_time_in,
	[TRS80_PORT_CLOCK + 2] = ldos_date_in,
	[TRS80_PORT_CLOCK + 3] = ldos_time_in,
	[0xc0] = hard_protect_in,
	[0xc1] = hard_control_in,
	[0xc2] = hard_data2_in,
	[0xc3] = hard_size2_in,
	[0xc4] = hard_command2_in,
	[0xc5] = hard_error2_in,
	[0xc8] = hard_data_in,
	[0xc9] = hard_error_in,
	[0xca] = hard_count_in,
	[0xcb] = hard_sector_in,
	[0xcc] = hard_cyllo_in,
	[0xcd] = hard_cylhi_in,
	[0xce] = hard_sdh_in,
	[0xcf] = hard_status_in,
	X4(0xe0, int_in),
	X4(0xe4, nmi_in),
	[0xe8] = trs80_uart_modem_in,
	[0xe9] = trs80_uart_switches_in,
	[0xea] = trs80_uart_status_in,
	[0xeb] = trs80_uart_data_in,
	X4(0xec, timer_in),
	[0xf0] = disk_status_in,
	[0xf1] = disk_track_in,
	[0xf2] = disk_sector_in,
	[0xf3] = disk_data_in,
	X4(0xf8, printer_in),
	X4(0xfc, cassette_in),
};
out_func_t *const port_out[256] = {
	X4(0x84, options_out),
	[0x88] = crtc_address_out,
	[0x89] = crtc_data_out,
	[0x8a] = crtc_address_out,
	[0x8b] = crtc_data_out,
	X4(0x90, speaker_out),
	[0xc0] = hard_protect_out,
	[0xc1] = hard_control_out,
	[0xc2] = hard_data2_out,
	[0xc3] = hard_size2_out,
	[0xc4] = hard_command2_out,
	[0xc5] = hard_error2_out,
	[0xc8] = hard_data_out,
	[0xc9] = hard_error_out,
	[0xca] = hard_count_out,
	[0xcb] = hard_sector_out,
	[0xcc] = hard_cyllo_out,
	[0xcd] = hard_cylhi_out,
	[0xce] = hard_sdh_out,
	[0xcf] = hard_status_out,
	X4(0xe0, int_out),
	X4(0xe4, nmi_out),
	[0xe8] = trs80_uart_reset_out,
	[0xe9] = trs80_uart_baud_out,
	[0xea] = trs80_uart_control_out,
	[0xeb] = trs80_uart_data_out,
	X4(0xec, mode_out),
	[0xf0] = disk_command_out,
	[0xf1] = disk_track_out,
	[0xf2] = disk_sector_out,
	[0xf3] = disk_data_out,
	X4(0xf4, disk_select_out),
	X4(0xf8, printer_out),
	X4(0xfc, cassette_out),
};

trs80_video_t trs80_video(void) {
	return (trs80_video_t){
		.mem = trs80_video_ram,
		.cols80 = m.options & OPT_80,
		.start = (uint16_t)((m.crtc[12] << 8 | m.crtc[13]) % TRS80_VIDEO_SIZE),
		.inverse = m.options & OPT_INVERSE,
		.wide = m.mode & MODE_WIDE,
		.alternate = !(m.mode & MODE_SPECIAL),
	};
}

// ---- starting it

void trs80_reset(void) {
	reset_cpu();
	m.halted = false;
	m.int_latch = m.int_mask = m.nmi_latch = m.nmi_mask = 0;
	m.nmi_line = false;
	m.options = m.mode = 0;
	memset(m.crtc, 0, sizeof m.crtc);
	runner_cancel(&m.runner, &m.speed);
	on_speed();
	trs80_memory_reset();
	wd1793_reset(&disk_board);
	trs80_hard_reset();
	trs80_frehd_reset();
	trs80_uart_reset();
	sound_set(false, 0);
}

void trs80_cold_boot(void) {
	trs80_memory_clear();
	trs80_reset();
}

void trs80_start(const trs80_config_t *config) {
	memset(&m, 0, sizeof m);
	runner_cpu.clock_us = config->clock_us;
	runner_init(&m.runner, &runner_cpu);
	m.speed.fn = on_speed;
	m.frame.fn = on_frame;
	m.disk.fn = wd1793_due;
	runner_at(&m.runner, &m.frame, FRAME_NS, FRAME_NS);
	f_value = 0; // z80pack's own speed limit: the runner's is used
	trs80_memory_init(config);
	trs80_keyboard_init();
	trs80_uart_init();
	init_cpu();
	trs80_cold_boot();
}

void trs80_run(uint32_t max_us) {
	(void)runner_run(&m.runner, max_us);
	if (speaker) {
		speaker_advance(speaker, m.runner.time_ns);
	}
}
