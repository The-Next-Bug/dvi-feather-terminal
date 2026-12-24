// The machine runner (src/runner) with a CPU and a clock of the test's own:
// the clock moves only as the CPU runs (host_khz cycles a millisecond) and
// when the test says so.

#include "runner.h"
#include "test.h"

#define MS 1000u     // in us
#define NS_MS 1000000u

static runner_t r;
static uint64_t now_ns;      // the platform's clock
static uint32_t host_khz;    // how fast the host runs the CPU
static uint64_t ran;         // cycles the CPU really ran
static unsigned step;        // an instruction's cycles
static bool halted, irq, stop_cpu;
static void (*port)(uint32_t into); // called once, port_at cycles into a run
static uint32_t port_at;

static uint64_t clock_us(void) {
	return now_ns / 1000u;
}

static runner_cpu_state_t run(uint32_t cycles, uint32_t *done) {
	*done = 0;
	if (halted && !irq) {
		return RUNNER_CPU_WAITING;
	}
	halted = irq = false;
	while (*done < cycles) {
		*done += step;
		ran += step;
		now_ns += step * 1000000ull / host_khz;
		if (stop_cpu) {
			return RUNNER_CPU_STOPPED;
		}
		if (port && *done >= port_at) {
			void (*p)(uint32_t) = port;
			port = NULL;
			p(*done);
			if (runner_yield(&r)) {
				break;
			}
		}
	}
	return RUNNER_CPU_RAN;
}

static const runner_cpu_t cpu = {.clock_us = clock_us, .run = run};

static void start(uint32_t khz, uint32_t host) {
	now_ns = 123456789000ull; // the clock does not begin at 0
	host_khz = host;
	ran = 0;
	step = 1;
	halted = irq = stop_cpu = false;
	port = NULL;
	runner_init(&r, &cpu);
	runner_set_speed(&r, khz);
}

// The main loop: pass_us of other work between the runs, for ms.
static void loop_for(unsigned ms, unsigned pass_us) {
	uint64_t end = now_ns + ms * 1000000ull;
	while (now_ns < end) {
		runner_run(&r, 10 * MS);
		now_ns += pass_us * 1000ull;
	}
}

static unsigned events;
static uint64_t event_times[64];

static void event(void) {
	if (events < 64) {
		event_times[events] = runner_time(&r, 0);
	}
	++events;
	irq = true;
}

// At a set speed the cycles follow the clock, whatever the main loop's
// passes take, over many seconds (no drift), and the rest is given back.
static void test_set_speed(void) {
	static const unsigned khz[] = {1774, 2000, 4000, 4770, 15000};
	for (unsigned i = 0; i < sizeof khz / sizeof khz[0]; ++i) {
		start(khz[i], 45000);
		loop_for(20000, 137);
		uint64_t want = 20000ull * khz[i];
		CHECK(ran >= want - khz[i] && ran <= want + khz[i]); // within a ms
		CHECK_EQ(ran, r.cycles);
		// Ahead: nothing more to run, and it says so at once.
		CHECK_EQ(runner_run(&r, 10 * MS), RUNNER_WAITING);
		uint64_t before = now_ns;
		CHECK_EQ(runner_run(&r, 10 * MS), RUNNER_WAITING);
		CHECK_EQ(now_ns, before);
	}
}

// An instruction that ends past the cycles due is made up for.
static void test_instructions(void) {
	start(2000, 45000);
	step = 23;
	loop_for(5000, 3);
	CHECK(ran >= 10000000 - 2000 && ran <= 10000000 + 2000);
}

// Free running: all of the time given is used.
static void test_free(void) {
	start(0, 40000);
	uint64_t before = now_ns;
	CHECK_EQ(runner_run(&r, 10 * MS), RUNNER_BUSY);
	uint64_t took = now_ns - before;
	CHECK(took >= 10 * NS_MS && took < 11 * NS_MS);
	CHECK(ran >= 400000 && ran < 440000);
}

// A host too slow for the speed runs all it can; a long pause is made up
// for RUNNER_LAG_NS at most, in either mode.
static void test_behind(void) {
	start(15000, 10000);
	loop_for(1000, 1);
	CHECK(ran >= 9900000 && ran <= 10200000);
	start(4000, 45000);
	loop_for(100, 100);
	uint64_t before = ran;
	now_ns += 3000000000ull; // SET-UP open for 3 s
	loop_for(100, 100);
	uint64_t got = ran - before, want = 100 * 4000 + RUNNER_LAG_NS / 1000000u * 4000;
	CHECK(got >= want - 4000 && got <= want + 4000);
	start(0, 45000);
	runner_run(&r, MS);
	uint64_t t = runner_time(&r, 0);
	now_ns += 3000000000ull;
	runner_run(&r, 0);
	CHECK(r.time_ns - t <= 2 * RUNNER_LAG_NS);
}

// A periodic event keeps its rate, at a set speed to the cycle.
static void test_periodic(void) {
	static const unsigned khz[] = {0, 2000, 15000};
	for (unsigned i = 0; i < 3; ++i) {
		static runner_event_t e;
		e = (runner_event_t){.fn = event};
		start(khz[i], 45000);
		events = 0;
		runner_at(&r, &e, 16666667, 16666667);
		loop_for(1000, 50);
		CHECK(events == 59 || events == 60);
		for (unsigned n = 0; n < 59; ++n) {
			uint64_t due = (n + 1) * 16666667ull;
			CHECK(event_times[n] >= due);
			// A cycle late at most; free running a span and a pass.
			CHECK(event_times[n] - due <= (khz[i] ? 1000000u / khz[i] + 1 : 600000u));
		}
		runner_cancel(&r, &e);
		CHECK(!e.queued);
		events = 0;
		loop_for(100, 50);
		CHECK_EQ(events, 0);
	}
}

static runner_event_t one, two, three;
static char order[8];

static void note(char c) {
	size_t n = strlen(order);
	if (n < sizeof order - 1) {
		order[n] = c;
		order[n + 1] = '\0';
	}
}

static void fn_one(void) {
	note('1');
	runner_cancel(&r, &three);
}

static void fn_two(void) {
	note('2');
}

static void fn_three(void) {
	note('3');
}

// Events come in time order, once; one may cancel another; moving one
// leaves it queued once.
static void test_order(void) {
	start(1000, 45000);
	one = (runner_event_t){.fn = fn_one};
	two = (runner_event_t){.fn = fn_two};
	three = (runner_event_t){.fn = fn_three};
	memset(order, 0, sizeof order);
	runner_at(&r, &three, 9 * NS_MS, 0);
	runner_at(&r, &one, 1 * NS_MS, 0);
	runner_at(&r, &two, 3 * NS_MS, 0);
	runner_at(&r, &one, 5 * NS_MS, 0);
	loop_for(20, 100);
	CHECK(strcmp(order, "21") == 0);
	CHECK(!one.queued && !two.queued && !three.queued && !r.events);
}

// Missed ticks are dropped, not caught up in a burst.
static void test_missed(void) {
	static runner_event_t e;
	e = (runner_event_t){.fn = event};
	start(0, 45000);
	events = 0;
	runner_at(&r, &e, NS_MS, NS_MS);
	now_ns += 15 * NS_MS;
	runner_run(&r, 0);
	CHECK_EQ(events, 1);
}

// HALT: the CPU waits for the event, its cycles passing at a set speed, and
// runs on at once when it comes.
static void test_halt(void) {
	static runner_event_t e;
	e = (runner_event_t){.fn = event};
	start(4000, 45000);
	events = 0;
	halted = true;
	runner_at(&r, &e, 10 * NS_MS, 0);
	loop_for(9, 100);
	CHECK_EQ(events, 0);
	CHECK_EQ(ran, 0);
	CHECK(r.cycles >= 34000 && r.cycles <= 36400);
	loop_for(11, 100);
	CHECK_EQ(events, 1);
	CHECK(!halted && ran >= 39000 && ran <= 41000); // 10 ms of it ran
	start(0, 45000);
	halted = true;
	uint64_t before = now_ns;
	CHECK_EQ(runner_run(&r, 10 * MS), RUNNER_WAITING); // back at once
	CHECK_EQ(now_ns, before);
}

static void arm(uint32_t into) {
	one = (runner_event_t){.fn = event};
	runner_at(&r, &one, runner_time(&r, into) + 50000, 0); // 50 us on
}

// An event added by the running CPU (a timer chip written to) comes on its
// cycle, not at the end of the run under way.
static void test_added_while_running(void) {
	start(4000, 45000);
	events = 0;
	port = arm;
	port_at = 1000; // 250 us
	now_ns += 10 * NS_MS;
	runner_run(&r, 10 * MS);
	CHECK_EQ(events, 1);
	CHECK(event_times[0] >= 300000 && event_times[0] <= 300250);
}

static void slow_port(uint32_t into) {
	(void)into;
	now_ns += 30 * NS_MS; // a slow disk
}

// The time given can be over in the middle of a run, after a slow port.
static void test_slow_port(void) {
	start(0, 45000);
	port = slow_port;
	port_at = 100;
	CHECK_EQ(runner_run(&r, 10 * MS), RUNNER_BUSY);
	CHECK_EQ(ran, 100);
}

// The speed changes without the machine's time jumping.
static void test_change_speed(void) {
	start(2000, 45000);
	loop_for(1500, 100);
	uint64_t t = r.time_ns, cycles = r.cycles;
	runner_set_speed(&r, 8000);
	CHECK_EQ(r.time_ns, t);
	loop_for(1000, 100);
	uint64_t got = r.cycles - cycles;
	CHECK(got >= 7990000 && got <= 8010000);
	runner_set_speed(&r, 0);
	t = r.time_ns;
	const uint64_t clock_then = now_ns;
	loop_for(100, 100);
	// Free running, it is the clock's.
	CHECK(r.time_ns - t >= now_ns - clock_then - NS_MS && r.time_ns - t <= now_ns - clock_then);
	runner_set_speed(&r, 2000);
	cycles = r.cycles;
	loop_for(1000, 100);
	got = r.cycles - cycles;
	CHECK(got >= 1990000 && got <= 2020000);
}

static void test_stop(void) {
	start(4000, 45000);
	now_ns += NS_MS;
	stop_cpu = true;
	CHECK_EQ(runner_run(&r, 10 * MS), RUNNER_STOPPED);
}

// Free running, one instruction that holds the CPU up for half a second (a
// long REP, a slow disk): the devices saw that time, so it never goes back.
static uint64_t seen_ns;

static void hold_up(uint32_t into) {
	now_ns += 500ull * NS_MS;
	seen_ns = runner_time(&r, into);
}

static void test_free_long_run(void) {
	start(0, 4000);
	runner_run(&r, 10 * MS);
	const uint64_t before = runner_time(&r, 0);
	port = hold_up;
	port_at = 100;
	runner_run(&r, 10 * MS);
	CHECK(seen_ns >= before + 500ull * NS_MS);
	CHECK(runner_time(&r, 0) >= seen_ns);
	runner_run(&r, 10 * MS);
	CHECK(runner_time(&r, 0) >= seen_ns);
	// Not being run at all is still dropped.
	const uint64_t then = runner_time(&r, 0);
	now_ns += 500ull * NS_MS;
	runner_run(&r, 10 * MS);
	CHECK(runner_time(&r, 0) <= then + 2ull * RUNNER_LAG_NS + 10ull * NS_MS);
}

int main(void) {
	RUN(test_set_speed);
	RUN(test_instructions);
	RUN(test_free);
	RUN(test_behind);
	RUN(test_free_long_run);
	RUN(test_periodic);
	RUN(test_order);
	RUN(test_missed);
	RUN(test_halt);
	RUN(test_added_while_running);
	RUN(test_slow_port);
	RUN(test_change_speed);
	RUN(test_stop);
	return tests_done();
}
