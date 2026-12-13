// The TRS-80 around its Z80: z80pack's core (lib/z80pack, Copyright (C)
// 1987-2025 by Udo Munk and others, MIT license) run by the runner.

#include "trs80_internal.h"

#include <string.h>

#include "runner.h"
#include "sim.h"
#include "simdefs.h"
#include "simglb.h"
#include "simcore.h"
#include "simio.h"
#include "simport.h"

#define SLOW_KHZ 2028u // 2.02752 MHz

static struct {
	runner_t runner;
	// The run from the runner under way (cpu_run): the T-states it is to
	// end at.
	Tstates_t end_T;
	bool running;
	bool halted; // in HALT (PC past it)
	uint8_t options; // port 84h's last write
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

// The runner's CPU. It never stops for good.
static runner_cpu_state_t cpu_run(uint32_t cycles, uint32_t *done) {
	if (m.halted) {
		return RUNNER_CPU_WAITING;
	}
	const Tstates_t start = T;
	m.end_T = T + cycles;
	tmax = (int)cycles;
	m.running = true;
	run_cpu();
	m.running = false;
	if (cpu_error == OPHALT) {
		m.halted = true;
	} else if (cpu_error != NONE) {
		T += 8; // an opcode there is none of, which a Z80 passes over
	}
	*done = (uint32_t)(T - start);
	return m.halted ? RUNNER_CPU_WAITING : RUNNER_CPU_RAN;
}

static runner_cpu_t runner_cpu = {.run = cpu_run};

// ---- ports

#define OPT_80 0x04      // port 84h: 80x24
#define OPT_INVERSE 0x08 // codes 80-FF are 00-7F inverted

static void options_out(BYTE data) {
	if (data != m.options) {
		m.options = data;
		trs80_memory_map(data);
	}
}

// A port's address is not decoded in full: most are there four times.
#define X4(port, fn) [port] = (fn), [(port) + 1] = (fn), [(port) + 2] = (fn), [(port) + 3] = (fn)

in_func_t *const port_in[256] = {0};
out_func_t *const port_out[256] = {
	X4(0x84, options_out),
};

trs80_video_t trs80_video(void) {
	return (trs80_video_t){
		.mem = trs80_video_ram,
		.cols80 = m.options & OPT_80,
		.inverse = m.options & OPT_INVERSE,
	};
}

// ---- starting it

void trs80_reset(void) {
	reset_cpu();
	m.halted = false;
	m.options = 0;
	trs80_memory_reset();
}

void trs80_cold_boot(void) {
	trs80_memory_clear();
	trs80_reset();
}

void trs80_start(const trs80_config_t *config) {
	memset(&m, 0, sizeof m);
	runner_cpu.clock_us = config->clock_us;
	runner_init(&m.runner, &runner_cpu);
	runner_set_speed(&m.runner, SLOW_KHZ);
	f_value = 0; // z80pack's own speed limit: the runner's is used
	trs80_memory_init(config);
	init_cpu();
	trs80_cold_boot();
}

void trs80_run(uint32_t max_us) {
	(void)runner_run(&m.runner, max_us);
}
