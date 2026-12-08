#include <string.h>

#include "hidkeys.h"
#include "test.h"

#define LCTRL 0x01
#define LSHIFT 0x02
#define RSHIFT 0x20

// The events as text: "+04" down, "-04" up, each followed by "/mm" when
// the modifiers after it are not 0, separated by spaces.
static char out[512];
static uint32_t last_time;

static void on_event(void *ctx, const key_event_t *ev) {
	(void)ctx;
	size_t n = strlen(out);
	snprintf(out + n, sizeof out - n, "%s%c%02x", n ? " " : "", ev->down ? '+' : '-', ev->usage);
	if (ev->modifiers) {
		n = strlen(out);
		snprintf(out + n, sizeof out - n, "/%02x", ev->modifiers);
	}
	last_time = ev->time_ms;
}

static const char *report(hidkeys_t *h, uint8_t modifiers, uint8_t k1, uint8_t k2, uint8_t k3) {
	uint8_t r[8] = {modifiers, 0, k1, k2, k3, 0, 0, 0};
	out[0] = 0;
	hidkeys_report(h, r, 1234, on_event, NULL);
	return out;
}

#define EXPECT(got, want) do { \
	const char *g_ = (got); \
	if (strcmp(g_, (want))) { \
		fprintf(stderr, "%s:%d: got \"%s\", want \"%s\"\n", __FILE__, __LINE__, g_, (want)); \
		++test_failures; \
	} \
} while (0)

static void test_down_and_up(void) {
	hidkeys_t h;
	hidkeys_init(&h);
	EXPECT(report(&h, 0, 0x04, 0, 0), "+04");
	CHECK_EQ(last_time, 1234);
	EXPECT(report(&h, 0, 0x04, 0, 0), "");     // still held: nothing
	EXPECT(report(&h, 0, 0x04, 0x05, 0), "+05");
	EXPECT(report(&h, 0, 0x05, 0, 0), "-04"); // slots move: b stays held
	EXPECT(report(&h, 0, 0, 0, 0), "-05");
}

static void test_modifiers(void) {
	hidkeys_t h;
	hidkeys_init(&h);
	// Shift and a in one report: Shift first, so a comes with it.
	EXPECT(report(&h, LSHIFT, 0x04, 0, 0), "+e1/02 +04/02");
	// Shift released and b pressed: Shift's up, then the keys.
	EXPECT(report(&h, 0, 0x05, 0, 0), "-e1 -04 +05");
	EXPECT(report(&h, LCTRL | RSHIFT, 0x05, 0, 0), "+e0/01 +e5/21");
	EXPECT(report(&h, 0x80, 0, 0, 0), "-e0/20 -e5 +e7/80 -05/80");
	EXPECT(report(&h, 0, 0, 0, 0), "-e7");
}

static void test_ignored_slots(void) {
	hidkeys_t h;
	hidkeys_init(&h);
	// ErrorUndefined, POSTFail, a modifier usage in a key slot, a key
	// twice: only the key, once.
	EXPECT(report(&h, 0, 0x02, 0xe0, 0x06), "+06");
	EXPECT(report(&h, 0, 0x06, 0x06, 0x03), "");
	EXPECT(report(&h, 0, 0, 0, 0), "-06");
}

static void test_rollover(void) {
	hidkeys_t h;
	hidkeys_init(&h);
	EXPECT(report(&h, LSHIFT, 0x04, 0x05, 0), "+e1/02 +04/02 +05/02");
	// ErrorRollOver in every slot: everything stands as it was.
	uint8_t rollover[8] = {0, 0, 1, 1, 1, 1, 1, 1};
	out[0] = 0;
	hidkeys_report(&h, rollover, 1300, on_event, NULL);
	EXPECT(out, "");
	EXPECT(report(&h, LSHIFT, 0x05, 0, 0), "-04/02");
	// Six keys at once.
	EXPECT(report(&h, 0, 0, 0, 0), "-e1 -05");
	uint8_t six[8] = {0, 0, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09};
	out[0] = 0;
	hidkeys_report(&h, six, 1400, on_event, NULL);
	EXPECT(out, "+04 +05 +06 +07 +08 +09");
	CHECK_EQ(last_time, 1400);
}

// Two keyboards keep their own state: one's report says nothing about
// the other's keys.
static void test_two_keyboards(void) {
	hidkeys_t a, b;
	hidkeys_init(&a);
	hidkeys_init(&b);
	EXPECT(report(&a, LSHIFT, 0x04, 0, 0), "+e1/02 +04/02");
	EXPECT(report(&b, 0, 0x05, 0, 0), "+05");
	EXPECT(report(&a, LSHIFT, 0x04, 0, 0), "");
	EXPECT(report(&b, 0, 0, 0, 0), "-05");
	EXPECT(report(&a, 0, 0, 0, 0), "-e1 -04");
}

static void test_release(void) {
	hidkeys_t h;
	hidkeys_init(&h);
	report(&h, LCTRL | LSHIFT, 0x04, 0x05, 0);
	out[0] = 0;
	hidkeys_release(&h, 2000, on_event, NULL);
	EXPECT(out, "-e0/02 -e1 -04 -05");
	CHECK_EQ(last_time, 2000);
	out[0] = 0;
	hidkeys_release(&h, 2001, on_event, NULL); // nothing held: nothing
	EXPECT(out, "");
	EXPECT(report(&h, 0, 0x04, 0, 0), "+04"); // pressed again after
}

int main(void) {
	RUN(test_down_and_up);
	RUN(test_modifiers);
	RUN(test_ignored_slots);
	RUN(test_rollover);
	RUN(test_two_keyboards);
	RUN(test_release);
	return tests_done();
}
