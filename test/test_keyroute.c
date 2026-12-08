// The key router between a guest and the menu (src/input/keyroute.c, bd
// c0e.6.4): whole presses on each side over a switch, the escape chord at
// once or held, passed to the guest or kept from it, a program's own chord,
// none.
#include <string.h>

#include "keyroute.h"
#include "test.h"

#define CTRL 0xe0  // left Ctrl's usage
#define ALT 0xe2   // left Alt's
#define RALT 0xe6  // right Alt's
#define DEL KEYROUTE_USAGE_DELETE
#define A 0x04

// What each side got: "g+04" a down, "m-04" an up, "/mm" after it the
// modifiers when not 0; separated by spaces.
static char out[512];
static int escapes;

static void add(char side, const key_event_t *ev) {
	size_t n = strlen(out);
	snprintf(out + n, sizeof out - n, "%s%c%c%02x", n ? " " : "", side, ev->down ? '+' : '-', ev->usage);
	if (ev->modifiers) {
		n = strlen(out);
		snprintf(out + n, sizeof out - n, "/%02x", ev->modifiers);
	}
}

static void on_guest(void *ctx, const key_event_t *ev) {
	(void)ctx;
	add('g', ev);
}

static void on_menu(void *ctx, const key_event_t *ev) {
	(void)ctx;
	add('m', ev);
}

static void on_escape(void *ctx) {
	keyroute_t *r = ctx;
	CHECK(keyroute_menu_open(r)); // the menu has the keys already
	++escapes;
}

// The keyboard: what is held, so each event carries the modifiers after it
// as hidkeys.c gives them.
static uint8_t mods;

static void key(keyroute_t *r, uint8_t usage, bool down, uint32_t ms) {
	if (usage >= 0xe0 && usage <= 0xe7) {
		uint8_t bit = (uint8_t)(1u << (usage - 0xe0));
		mods = down ? mods | bit : mods & (uint8_t)~bit;
	}
	key_event_t ev = {.usage = usage, .down = down, .modifiers = mods, .time_ms = ms};
	keyroute_event(r, &ev);
}

static keyroute_t *start(keyroute_t *r) {
	out[0] = '\0';
	escapes = 0;
	mods = 0;
	keyroute_init(r, on_guest, NULL, on_menu, NULL);
	return r;
}

#define EXPECT(want) do { \
	if (strcmp(out, (want))) { \
		fprintf(stderr, "%s:%d: got \"%s\", want \"%s\"\n", __FILE__, __LINE__, out, (want)); \
		++test_failures; \
	} \
	out[0] = '\0'; \
} while (0)

static void test_guest_by_default(void) {
	keyroute_t r;
	start(&r);
	key(&r, CTRL, true, 0);
	key(&r, A, true, 0);
	key(&r, A, false, 0);
	key(&r, CTRL, false, 0);
	EXPECT("g+e0/01 g+04/01 g-04/01 g-e0");
	// No escape set: Ctrl+Alt+Del is the guest's, however long.
	key(&r, CTRL, true, 0);
	key(&r, ALT, true, 0);
	key(&r, DEL, true, 0);
	keyroute_tick(&r, 60000);
	key(&r, DEL, false, 60000);
	CHECK(!keyroute_menu_open(&r));
	EXPECT("g+e0/01 g+e2/05 g+4c/05 g-4c/05");
}

static void test_switch_releases(void) {
	keyroute_t r;
	start(&r);
	// The program opens the menu (a port write, say) with Shift and a held:
	// the guest gets their ups, the menu nothing of them.
	key(&r, 0xe1, true, 0);
	key(&r, A, true, 0);
	EXPECT("g+e1/02 g+04/02");
	keyroute_menu(&r, true, 10);
	EXPECT("g-04/02 g-e1");
	key(&r, A, false, 20);  // its down was the guest's: dropped
	key(&r, 0x05, true, 30); // the menu's own key
	EXPECT("m+05");
	key(&r, 0xe1, false, 40);
	EXPECT("");
	// Back to the guest with b still down: the menu gets its up, the guest
	// not b's up later.
	keyroute_menu(&r, false, 50);
	EXPECT("m-05");
	key(&r, 0x05, false, 60);
	EXPECT("");
	keyroute_menu(&r, false, 70); // the guest has them already: nothing
	EXPECT("");
}

static void test_escape_held(void) {
	keyroute_t r;
	start(&r);
	keyroute_escape_t e = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&r, &e, on_escape, &r);
	// A short press is the guest's: the PC's warm boot.
	key(&r, CTRL, true, 0);
	key(&r, ALT, true, 0);
	key(&r, DEL, true, 100);
	keyroute_tick(&r, 100 + KEYROUTE_ESCAPE_HOLD_MS - 1);
	key(&r, DEL, false, 500);
	keyroute_tick(&r, 100 + KEYROUTE_ESCAPE_HOLD_MS);
	CHECK_EQ(escapes, 0);
	EXPECT("g+e0/01 g+e2/05 g+4c/05 g-4c/05");
	// Held: at its time the menu opens and the guest lets go of all three.
	key(&r, DEL, true, 1000);
	keyroute_tick(&r, 1000 + KEYROUTE_ESCAPE_HOLD_MS);
	CHECK_EQ(escapes, 1);
	CHECK(keyroute_menu_open(&r));
	EXPECT("g+4c/05 g-4c/05 g-e0/04 g-e2");
	// Letting go reaches nobody: the menu never saw them go down.
	key(&r, DEL, false, 4000);
	key(&r, ALT, false, 4000);
	key(&r, CTRL, false, 4000);
	EXPECT("");
	// The chord again while the menu is open is the menu's.
	key(&r, CTRL, true, 5000);
	key(&r, ALT, true, 5000);
	key(&r, DEL, true, 5000);
	keyroute_tick(&r, 9000);
	CHECK_EQ(escapes, 1);
	EXPECT("m+e0/01 m+e2/05 m+4c/05");
}

static void test_escape_timed_by_events(void) {
	keyroute_t r;
	start(&r);
	keyroute_escape_t e = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&r, &e, on_escape, &r);
	// Without a tick, the next event's time fires it first; that event is
	// then the menu's.
	key(&r, CTRL, true, 0);
	key(&r, RALT, true, 0); // either Alt
	key(&r, DEL, true, 0);
	EXPECT("g+e0/01 g+e6/41 g+4c/41");
	key(&r, A, true, KEYROUTE_ESCAPE_HOLD_MS);
	CHECK_EQ(escapes, 1);
	EXPECT("g-4c/41 g-e0/40 g-e6 m+04");
}

static void test_escape_needs_modifiers(void) {
	keyroute_t r;
	start(&r);
	keyroute_escape_t e = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&r, &e, on_escape, &r);
	// Del alone, or Ctrl+Del, held: the guest's.
	key(&r, DEL, true, 0);
	keyroute_tick(&r, 10000);
	key(&r, DEL, false, 10000);
	key(&r, CTRL, true, 10000);
	key(&r, DEL, true, 10000);
	keyroute_tick(&r, 20000);
	CHECK_EQ(escapes, 0);
	// Alt let go during the hold: no escape.
	key(&r, DEL, false, 20000);
	key(&r, ALT, true, 20000);
	key(&r, DEL, true, 20000);
	key(&r, ALT, false, 20500);
	keyroute_tick(&r, 30000);
	CHECK_EQ(escapes, 0);
	CHECK(!keyroute_menu_open(&r));
}

static void test_escape_at_once_kept(void) {
	keyroute_t r;
	start(&r);
	// A program's own key: F11 at once, not the guest's (the terminal's
	// reset key, as a guest would have it).
	keyroute_escape_t e = {KEYROUTE_USAGE_F11, 0, 0, false};
	keyroute_set_escape(&r, &e, on_escape, &r);
	key(&r, KEYROUTE_USAGE_F11, true, 0);
	CHECK_EQ(escapes, 1);
	key(&r, KEYROUTE_USAGE_F11, false, 50);
	EXPECT("");
}

static void test_escape_at_once_passed(void) {
	keyroute_t r;
	start(&r);
	keyroute_escape_t e = {KEYROUTE_USAGE_F11, 0, 0, true};
	keyroute_set_escape(&r, &e, on_escape, &r);
	key(&r, KEYROUTE_USAGE_F11, true, 0);
	CHECK_EQ(escapes, 1);
	EXPECT("g+44 g-44"); // seen, then let go of by the switch
}

static void test_escape_held_kept(void) {
	keyroute_t r;
	start(&r);
	keyroute_escape_t e = {DEL, HIDKEYS_MOD_CTRL | HIDKEYS_MOD_ALT, 1000, false};
	keyroute_set_escape(&r, &e, on_escape, &r);
	key(&r, CTRL, true, 0);
	key(&r, ALT, true, 0);
	EXPECT("g+e0/01 g+e2/05");
	// Too short: the guest gets the down it was kept from, then the up.
	key(&r, DEL, true, 0);
	EXPECT("");
	key(&r, DEL, false, 300);
	EXPECT("g+4c/05 g-4c/05");
	// Another key during the hold: the down given first.
	key(&r, DEL, true, 400);
	key(&r, A, true, 500);
	EXPECT("g+4c/05 g+04/05");
	key(&r, A, false, 600);
	key(&r, DEL, false, 700);
	EXPECT("g-04/05 g-4c/05");
	// Held: the guest never sees Del.
	key(&r, DEL, true, 1000);
	keyroute_tick(&r, 2000);
	CHECK_EQ(escapes, 1);
	EXPECT("g-e0/04 g-e2");
}

static void test_escape_none(void) {
	keyroute_t r;
	start(&r);
	keyroute_escape_t e = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&r, &e, on_escape, &r);
	keyroute_set_escape(&r, NULL, NULL, NULL);
	key(&r, CTRL, true, 0);
	key(&r, ALT, true, 0);
	key(&r, DEL, true, 0);
	keyroute_tick(&r, 60000);
	CHECK_EQ(escapes, 0);
	CHECK(!keyroute_menu_open(&r));
}

int main(void) {
	RUN(test_guest_by_default);
	RUN(test_switch_releases);
	RUN(test_escape_held);
	RUN(test_escape_timed_by_events);
	RUN(test_escape_needs_modifiers);
	RUN(test_escape_at_once_kept);
	RUN(test_escape_at_once_passed);
	RUN(test_escape_held_kept);
	RUN(test_escape_none);
	return tests_done();
}
