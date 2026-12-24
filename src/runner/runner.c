#include "runner.h"

#include <stddef.h>

#define NS_PER_S 1000000000u

void runner_init(runner_t *r, const runner_cpu_t *cpu) {
	*r = (runner_t){.cpu = cpu};
	r->skew_ns = cpu->clock_us() * 1000u;
}

// The machine's time `cycles` after base_cycles, at a set speed.
static uint64_t time_of(const runner_t *r, uint64_t cycles) {
	return r->base_ns + cycles * 1000000u / r->khz;
}

// Where the platform's clock puts the machine's time (never back).
static uint64_t wall_time(const runner_t *r) {
	uint64_t now = r->cpu->clock_us() * 1000u;
	return now > r->skew_ns + r->time_ns ? now - r->skew_ns : r->time_ns;
}

uint64_t runner_time(const runner_t *r, uint32_t into) {
	return r->khz ? time_of(r, r->cycles + into - r->base_cycles) : wall_time(r);
}

void runner_set_speed(runner_t *r, uint32_t khz) {
	r->khz = khz;
	r->base_cycles = r->cycles;
	r->base_ns = r->time_ns;
}

// Count cycles run (or waited through).
static void advance(runner_t *r, uint32_t cycles) {
	r->cycles += cycles;
	if (!r->khz) {
		return;
	}
	// The base moves on in whole seconds: exact, and the product stays small.
	while (r->cycles - r->base_cycles >= r->khz * 1000ull) {
		r->base_cycles += r->khz * 1000ull;
		r->base_ns += NS_PER_S;
	}
	r->time_ns = time_of(r, r->cycles - r->base_cycles);
}

// The cycles until the machine's time is `at` or just past it.
static uint32_t cycles_until(const runner_t *r, uint64_t at) {
	uint64_t total = ((at - r->base_ns) * r->khz + 999999u) / 1000000u;
	uint64_t left = total - (r->cycles - r->base_cycles);
	return left < RUNNER_SPAN ? (uint32_t)left : RUNNER_SPAN;
}

void runner_cancel(runner_t *r, runner_event_t *e) {
	for (runner_event_t **p = &r->events; *p; p = &(*p)->next) {
		if (*p == e) {
			*p = e->next;
			break;
		}
	}
	e->queued = false;
}

static void insert(runner_t *r, runner_event_t *e) {
	runner_event_t **p = &r->events;
	while (*p && (*p)->at <= e->at) {
		p = &(*p)->next;
	}
	e->next = *p;
	e->queued = true;
	*p = e;
}

void runner_at(runner_t *r, runner_event_t *e, uint64_t at, uint32_t period_ns) {
	if (e->queued) {
		runner_cancel(r, e);
	}
	e->at = at;
	e->period_ns = period_ns;
	insert(r, e);
	r->cut = true;
}

// Call the events due.
static void fire(runner_t *r) {
	while (r->events && r->events->at <= r->time_ns) {
		runner_event_t *e = r->events;
		r->events = e->next;
		e->queued = false;
		if (e->period_ns) {
			e->at += e->period_ns;
			if (e->at <= r->time_ns) { // missed more than one: no burst
				e->at = r->time_ns + e->period_ns;
			}
			insert(r, e); // before the call, which may cancel it
		}
		e->fn();
	}
}

bool runner_yield(const runner_t *r) {
	return r->cut || r->cpu->clock_us() >= r->end_us;
}

runner_state_t runner_run(runner_t *r, uint32_t max_us) {
	r->end_us = r->cpu->clock_us() + max_us;
	do {
		uint64_t target = wall_time(r);
		if (target - r->time_ns > RUNNER_LAG_NS) {
			r->skew_ns += target - r->time_ns - RUNNER_LAG_NS;
			target = r->time_ns + RUNNER_LAG_NS;
		}
		if (!r->khz) {
			r->time_ns = target;
		}
		fire(r);
		uint32_t cycles = RUNNER_SPAN;
		if (r->khz) {
			if (r->time_ns >= target) {
				return RUNNER_WAITING;
			}
			bool event = r->events && r->events->at < target;
			cycles = cycles_until(r, event ? r->events->at : target);
		}
		r->cut = false;
		uint32_t done = 0;
		runner_cpu_state_t state = r->cpu->run(cycles, &done);
		if (state == RUNNER_CPU_WAITING) {
			if (!r->khz) {
				advance(r, done);
				return RUNNER_WAITING;
			}
			if (done < cycles) {
				done = cycles; // it waits until then
			}
		}
		advance(r, done);
		if (!r->khz) {
			// The time the CPU ran for, however long: its devices have seen
			// it (runner_time). Left to the next call, RUNNER_LAG_NS would take
			// it back, and a timer that has counted it stand still (bd
			// adn.30.3: letni-pc's clock after a long REP or a slow disk).
			r->time_ns = wall_time(r);
		}
		if (state == RUNNER_CPU_STOPPED) {
			return RUNNER_STOPPED;
		}
	} while (r->cpu->clock_us() < r->end_us);
	return RUNNER_BUSY;
}
