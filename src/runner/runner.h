#ifndef RUNNER_H
#define RUNNER_H

// Runs an emulated CPU between the main loop's other work (bd c0e.7), at
// a real machine's speed or as fast as it goes, with timed events. Portable
// C, host-tested; it knows no CPU: the machine gives it one (runner_cpu_t).
//
// The machine has a time of its own, in ns since runner_init, which follows
// the platform's clock:
// - at a set speed it is the cycles run at that speed. runner_run runs the
//   cycles due since the last call and returns: it never waits, so what the
//   CPU does not need goes to the main loop, and the shorter that loop's
//   pass, the finer the steps;
// - free running (speed 0) it is the platform's clock itself: the CPU runs
//   flat out for runner_run's time, and events keep their real rate.
// Where the machine falls behind (a slow disk, a speed the host cannot
// reach, not being run at all: SET-UP open), it catches up RUNNER_LAG_NS at
// most; the rest is dropped, so the machine's time stands still rather than
// race afterwards. Free running, time the CPU itself ran for always
// counts, however long one run took: its devices have seen it.
//
// Events (a timer interrupt, a timer chip's output) are called between
// instructions once the machine's time reaches them: at a set speed on the
// cycle (give or take the instruction it is in), free running within
// RUNNER_SPAN cycles.

#include <stdbool.h>
#include <stdint.h>

#define RUNNER_LAG_NS 20000000u // the most the machine catches up
#define RUNNER_SPAN 20000u      // cycles at most between looks at the clock

typedef enum {
	RUNNER_CPU_RAN,     // the cycles ran (or it stopped early: runner_yield)
	RUNNER_CPU_WAITING, // waits for an interrupt (HALT): nothing to run until an event
	RUNNER_CPU_STOPPED, // stopped for good
} runner_cpu_state_t;

typedef struct {
	uint64_t (*clock_us)(void); // the platform's clock
	// Run for `cycles` (1 .. RUNNER_SPAN), ending with the instruction that
	// reaches them, or earlier; *done: the cycles run.
	runner_cpu_state_t (*run)(uint32_t cycles, uint32_t *done);
} runner_cpu_t;

// An event, the owner's memory; zeroed before its first use.
typedef struct runner_event {
	uint64_t at;        // the machine's time, ns
	uint32_t period_ns; // again this long after at (0: once); those missed are dropped
	void (*fn)(void);   // may add and cancel events, this one too
	struct runner_event *next;
	bool queued;
} runner_event_t;

typedef struct {
	const runner_cpu_t *cpu;
	uint32_t khz;           // 0: free running
	uint64_t cycles;        // since runner_init, those waited through at a set speed too
	uint64_t time_ns;       // the machine's time
	uint64_t base_cycles;   // at a set speed: time_ns is base_ns + the cycles since
	uint64_t base_ns;
	uint64_t skew_ns;       // the platform's clock less the machine's time, caught up
	uint64_t end_us;        // runner_run's end
	runner_event_t *events; // by time
	bool cut;               // an event was added while the CPU runs
} runner_t;

typedef enum {
	RUNNER_BUSY,    // the time given is over, and there is more to run
	RUNNER_WAITING, // nothing to run until some time passes
	RUNNER_STOPPED, // the CPU stopped
} runner_state_t;

// Free running, no events, the machine's time 0.
void runner_init(runner_t *r, const runner_cpu_t *cpu);

// The speed in kHz, 0: free running. Between runs, at any time.
void runner_set_speed(runner_t *r, uint32_t khz);

// Run what is due, for at most about max_us.
runner_state_t runner_run(runner_t *r, uint32_t max_us);

// For the CPU's run: whether to stop after this instruction (the time given
// is over, or an event was added that may come first). To be asked after
// anything that may have taken long or added an event.
bool runner_yield(const runner_t *r);

// The machine's time now; from inside the CPU's run, `into` is the cycles
// run in it so far (0 elsewhere). For events and for timestamps (sound).
uint64_t runner_time(const runner_t *r, uint32_t into);

// Call e->fn at `at` (and every period_ns after it, if not 0).
void runner_at(runner_t *r, runner_event_t *e, uint64_t at, uint32_t period_ns);
void runner_cancel(runner_t *r, runner_event_t *e);

#endif
