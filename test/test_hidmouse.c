#include <string.h>

#include "hidmouse.h"
#include "test.h"

// The events as text: "b=bb c=cc x y w p" each, separated by " | ".
static char out[512];
static uint32_t last_time;

static void on_event(void *ctx, const mouse_event_t *ev) {
	(void)ctx;
	size_t n = strlen(out);
	snprintf(out + n, sizeof out - n, "%sb=%02x c=%02x %d %d %d %d", n ? " | " : "", ev->buttons, ev->changed, ev->dx,
		ev->dy, ev->wheel, ev->pan);
	last_time = ev->time_ms;
}

static const char *report(hidmouse_t *m, const uint8_t *r, uint16_t len) {
	out[0] = 0;
	hidmouse_report(m, r, len, 1234, on_event, NULL);
	return out;
}

#define EXPECT(got, want) do { \
	const char *g_ = (got); \
	if (strcmp(g_, (want))) { \
		fprintf(stderr, "%s:%d: got \"%s\", want \"%s\"\n", __FILE__, __LINE__, g_, (want)); \
		++test_failures; \
	} \
} while (0)

// A wheel mouse as most describe themselves (TinyUSB's own example): five
// buttons, padding, X, Y and the wheel in a byte each, then AC Pan.
static const uint8_t wheel_mouse[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x03, 0x81, 0x01,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
	0x05, 0x0c, 0x0a, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
	0xc0, 0xc0,
};

// A receiver's: a keyboard (report 1) before the mouse (report 2), which
// has sixteen buttons and 12-bit X and Y.
static const uint8_t receiver[] = {
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xff, 0x00, 0x19, 0x00,
	0x2a, 0xff, 0x00, 0x81, 0x00, 0xc0,
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xa1, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x95, 0x10, 0x75, 0x01, 0x81, 0x02,
	0x05, 0x01, 0x16, 0x01, 0xf8, 0x26, 0xff, 0x07, 0x75, 0x0c, 0x95, 0x02, 0x09, 0x30, 0x09, 0x31, 0x81, 0x06,
	0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x01, 0x09, 0x38, 0x81, 0x06,
	0x05, 0x0c, 0x0a, 0x38, 0x02, 0x95, 0x01, 0x81, 0x06,
	0xc0, 0xc0,
};

// A four-button trackball: no wheel, the buttons' usages one by one.
static const uint8_t trackball[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00,
	0x05, 0x09, 0x09, 0x01, 0x09, 0x02, 0x09, 0x03, 0x09, 0x04, 0x15, 0x00, 0x25, 0x01, 0x95, 0x04, 0x75, 0x01,
	0x81, 0x02,
	0x95, 0x01, 0x75, 0x04, 0x81, 0x03,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x02, 0x81, 0x06,
	0xc0, 0xc0,
};

// A tablet's pen: absolute X and Y.
static const uint8_t tablet[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x00, 0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02,
	0xc0, 0xc0,
};

static void test_parse_wheel_mouse(void) {
	hidmouse_layout_t l;
	CHECK(hidmouse_parse(&l, wheel_mouse, sizeof wheel_mouse));
	CHECK_EQ(l.report_id, 0);
	CHECK_EQ(l.buttons, 5);
	CHECK_EQ(l.button_offset, 0);
	CHECK_EQ(l.x.offset, 8);
	CHECK_EQ(l.x.size, 8);
	CHECK(l.x.is_signed);
	CHECK_EQ(l.y.offset, 16);
	CHECK_EQ(l.wheel.offset, 24);
	CHECK_EQ(l.pan.offset, 32);
	CHECK_EQ(l.pan.size, 8);

	hidmouse_t m;
	hidmouse_init(&m, &l);
	EXPECT(report(&m, (const uint8_t[]){0x01, 0x05, 0xfd, 0x01, 0xff}, 5), "b=01 c=01 5 -3 1 -1");
	CHECK_EQ(last_time, 1234);
	EXPECT(report(&m, (const uint8_t[]){0x01, 0, 0, 0, 0}, 5), ""); // nothing new
	EXPECT(report(&m, (const uint8_t[]){0x11, 0, 0, 0, 0}, 5), "b=11 c=10 0 0 0 0"); // button 5 too
	EXPECT(report(&m, (const uint8_t[]){0x00, 0, 0, 0, 0}, 5), "b=00 c=11 0 0 0 0");
}

static void test_parse_receiver(void) {
	hidmouse_layout_t l;
	CHECK(hidmouse_parse(&l, receiver, sizeof receiver));
	CHECK_EQ(l.report_id, 2);
	CHECK_EQ(l.buttons, 8); // of sixteen
	CHECK_EQ(l.x.offset, 16);
	CHECK_EQ(l.x.size, 12);
	CHECK(l.x.is_signed);
	CHECK_EQ(l.y.offset, 28);
	CHECK_EQ(l.wheel.offset, 40);
	CHECK_EQ(l.pan.offset, 48);

	hidmouse_t m;
	hidmouse_init(&m, &l);
	// X -1, Y +2 in 12 bits each: 0x002fff.
	EXPECT(report(&m, (const uint8_t[]){0x02, 0x80, 0x01, 0xff, 0x2f, 0x00, 0x00, 0x00}, 8), "b=80 c=80 -1 2 0 0");
	// The keyboard's report is not the mouse's.
	EXPECT(report(&m, (const uint8_t[]){0x01, 0x02, 0x04, 0, 0, 0, 0, 0}, 8), "");
	// The largest motion: X -2047, Y +2047.
	EXPECT(report(&m, (const uint8_t[]){0x02, 0x00, 0x00, 0x01, 0xf8, 0x7f, 0x00, 0x00}, 8),
		"b=00 c=80 -2047 2047 0 0");
}

static void test_parse_trackball(void) {
	hidmouse_layout_t l;
	CHECK(hidmouse_parse(&l, trackball, sizeof trackball));
	CHECK_EQ(l.buttons, 4);
	CHECK_EQ(l.x.offset, 8);
	CHECK_EQ(l.y.offset, 16);
	CHECK_EQ(l.wheel.size, 0);
	CHECK_EQ(l.pan.size, 0);
	hidmouse_t m;
	hidmouse_init(&m, &l);
	EXPECT(report(&m, (const uint8_t[]){0x0c, 0x00, 0x00}, 3), "b=0c c=0c 0 0 0 0");
	// The padding bits are not buttons.
	EXPECT(report(&m, (const uint8_t[]){0xf8, 0x02, 0x00}, 3), "b=08 c=04 2 0 0 0");
}

static void test_parse_refused(void) {
	hidmouse_layout_t l = {.report_id = 99};
	CHECK(!hidmouse_parse(&l, tablet, sizeof tablet)); // absolute
	CHECK(!hidmouse_parse(&l, receiver, 41)); // its keyboard only
	CHECK(!hidmouse_parse(&l, wheel_mouse, 30)); // cut short
	CHECK(!hidmouse_parse(&l, NULL, 0));
	CHECK_EQ(l.report_id, 99); // left as it was
}

static void test_boot(void) {
	hidmouse_layout_t l;
	hidmouse_boot(&l);
	hidmouse_t m;
	hidmouse_init(&m, &l);
	// Three bytes: no wheel.
	EXPECT(report(&m, (const uint8_t[]){0x02, 0x80, 0x7f}, 3), "b=02 c=02 -128 127 0 0");
	// Four, buttons 4 and 5 beside the three; the bits past them are not.
	EXPECT(report(&m, (const uint8_t[]){0xfa, 0x00, 0x00, 0xfe}, 4), "b=1a c=18 0 0 -2 0");
}

static void test_release(void) {
	hidmouse_layout_t l;
	hidmouse_boot(&l);
	hidmouse_t m;
	hidmouse_init(&m, &l);
	report(&m, (const uint8_t[]){0x05, 0, 0}, 3);
	out[0] = 0;
	hidmouse_release(&m, 2000, on_event, NULL);
	EXPECT(out, "b=00 c=05 0 0 0 0");
	CHECK_EQ(last_time, 2000);
	out[0] = 0;
	hidmouse_release(&m, 2001, on_event, NULL); // nothing held: nothing
	EXPECT(out, "");
	EXPECT(report(&m, (const uint8_t[]){0x01, 0, 0}, 3), "b=01 c=01 0 0 0 0"); // pressed again after
}

int main(void) {
	RUN(test_parse_wheel_mouse);
	RUN(test_parse_receiver);
	RUN(test_parse_trackball);
	RUN(test_parse_refused);
	RUN(test_boot);
	RUN(test_release);
	return tests_done();
}
