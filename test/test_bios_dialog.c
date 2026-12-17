// bios-ui's dialog (bios_dialog_open, bd o62.5.3): a widget's rows in a box
// like F1's over whatever is on the screen, with the frame's row keys and
// none of its tabs, saving or questions; Esc or the widget's bios_close
// closes it.
#include "test.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bios.h"
#include "dvt_macros.h"
#include "palette.h"
#include "screen.h"
#include "bios_test.h"

typedef struct {
	char host[17];
	uint8_t proto;
	uint8_t many; // the rows past the box's
} call_t;

static call_t call, call_opened;
static unsigned connects, opens;
static bool fail_it;

static const bios_choice_t protos = {2, {0, 1}, {"telnet", "SSH"}};

enum { ID_CONNECT = 1, ID_WHY };

static const bios_field_t call_fields[] = {
	{.kind = BIOS_FIELD_TEXT, .name = "Host", .offset = offsetof(call_t, host), .max = 16, .flags = BIOS_ENTER,
		.id = ID_CONNECT, .help = "Where to call."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Protocol", .offset = offsetof(call_t, proto), .choice = &protos},
	{.kind = BIOS_FIELD_ACTION, .name = "Connect", .id = ID_CONNECT},
	{.kind = BIOS_FIELD_INFO, .name = "Why", .id = ID_WHY},
};

static void call_open(bios_t *bios, const bios_widget_t *w) {
	(void)bios;
	(void)w;
	++opens;
	call = (call_t){.host = "bbs"};
}

static void call_action(bios_t *bios, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id != ID_CONNECT) {
		return;
	}
	if (fail_it) {
		bios_message(bios, "Not that host.");
		return;
	}
	++connects;
	bios_close(bios);
}

static void call_info(const bios_t *bios, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)bios;
	(void)w;
	(void)id;
	snprintf(text, n, "no call");
}

static const bios_widget_t call_widget = {
	.title = "Call",
	.tab = BIOS_TAB_LINE,
	.pane = {.fields = call_fields, .n = COUNT(call_fields)},
	.work = &call,
	.opened = &call_opened,
	.size = sizeof call,
	.open = call_open,
	.action = call_action,
	.info = call_info,
};

static const bios_widget_t *const widgets[] = {&call_widget};
static const bios_config_t dialog = {.title = "Call a host", .widgets = widgets, .n = 1, .foot = "Return connects"};

// Whether a row of the box is drawn selected (the bar's colors at its name).
static bool marked(const char *name) {
	char text[SCREEN_MAX_COLS + 1];
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		row_text(r, text);
		const char *at = strstr(text, name);
		if (at) {
			return screen_line(&screen, r)->bg[at - text] == 4;
		}
	}
	return false;
}

// The terminal's text under it.
static void open_it(void) {
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, 0, "TOP OF THE TERMINAL", PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, 22, "BOTTOM OF THE TERMINAL", PALETTE_TEXT, PALETTE_BACKGROUND);
	connects = opens = 0;
	fail_it = false;
	bios_dialog_open(&b, &dialog, &(bios_host_t){.screen = &screen, .fg = PALETTE_TEXT, .bg = PALETTE_BACKGROUND,
		.dim = PALETTE_DIM, .bar_fg = 1, .bar_bg = 4});
}

// Its box, its rows and foot; the terminal around it; no tabs or frame keys.
static void test_dialog_draws(void) {
	open_it();
	CHECK_EQ(opens, 1);
	CHECK(b.dialog);
	CHECK(shows("Call a host") && shows("[bbs_]") && shows("[telnet]") && shows("Connect"));
	CHECK(shows("no call") && shows("Return connects"));
	CHECK(shows("TOP OF THE TERMINAL") && shows("BOTTOM OF THE TERMINAL"));
	CHECK(!shows("Display") && !shows("F10") && !shows("Line")); // no tabs, no frame keys
	CHECK(marked("Host"));
	const int box = row_of("Call a host"), host = row_of("Host");
	CHECK(box > 0 && host == box + 2);
	char text[SCREEN_MAX_COLS + 1];
	row_text((unsigned)host, text);
	CHECK(strncmp(text, "    ", 4) == 0); // off the screen's edge
	// The help box over it, F1, and gone with any key.
	keys("\x1bOP");
	CHECK(shows("Where to call."));
	keys(DOWN); // taken by the help box
	CHECK(!shows("Where to call."));
	keys(DOWN);
	CHECK(marked("Protocol"));
}

// The rows change as the frame's: typed text, Left/Right; Tab, Shift+Tab, F9
// and F10 do nothing; it never counts as changed, so Esc closes at once.
static void test_dialog_keys(void) {
	open_it();
	keys("x");
	CHECK(shows("[bbsx_]"));
	CHECK_EQ(keys(TAB), BIOS_EVENT_NONE);
	CHECK_EQ(keys(BACKTAB), BIOS_EVENT_NONE);
	CHECK_EQ(keys(F9), BIOS_EVENT_NONE);
	CHECK(!strcmp(call.host, "bbsx"));
	CHECK_EQ(keys(F10), BIOS_EVENT_NONE);
	keys(DOWN RIGHT);
	CHECK(shows("[SSH]"));
	CHECK_EQ(call.proto, 1);
	CHECK(!bios_changed(&b));
	CHECK(!shows("Changed"));
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);
	CHECK_EQ(connects, 0);
}

// Return on a BIOS_ENTER row or the action is the widget's: a message keeps
// it open; bios_close closes it, the key's event BIOS_EVENT_CLOSE.
static void test_dialog_action(void) {
	open_it();
	fail_it = true;
	CHECK_EQ(keys("\r"), BIOS_EVENT_NONE);
	CHECK(shows("Not that host."));
	keys("1");
	CHECK(!shows("Not that host."));
	fail_it = false;
	keys(DOWN DOWN);
	CHECK(marked("Connect"));
	CHECK_EQ(keys("\r"), BIOS_EVENT_CLOSE);
	CHECK_EQ(connects, 1);
	// Opened again it starts as its widget's open makes it.
	open_it();
	CHECK(shows("[bbs_]"));
	CHECK_EQ(keys("\r"), BIOS_EVENT_CLOSE);
	CHECK_EQ(connects, 1);
}

// The frame's bios_close does nothing: only a dialog closes by it.
static void test_close_frame(void) {
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	call = (call_t){.host = "bbs"}; // as its open hook makes it: no change to ask about
	bios_open(&b, &dialog, &(bios_host_t){.screen = &screen, .fg = PALETTE_TEXT, .bg = PALETTE_BACKGROUND,
		.dim = PALETTE_DIM, .bar_fg = 1, .bar_bg = 4});
	CHECK(!b.dialog);
	CHECK(shows("Line") && shows("Exit")); // the frame's tabs
	CHECK_EQ(bios_tab(&b), BIOS_TAB_LINE);
	select_row("Connect");
	CHECK_EQ(keys("\r"), BIOS_EVENT_NONE);
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);
}

int main(void) {
	RUN(test_dialog_draws);
	RUN(test_dialog_keys);
	RUN(test_dialog_action);
	RUN(test_close_frame);
	return tests_done();
}
