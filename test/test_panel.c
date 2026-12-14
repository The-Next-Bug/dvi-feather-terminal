// The panels' shared key decoder and text editing (src/ui/panel.c, bd
// 3fc.3). The panels' own tests (test_setup, test_machine's Drives panel
// and monitor) run them through every panel.
#include <string.h>

#include "panel.h"
#include "test.h"

// The keys a string of bytes decodes to, all at time 0, as letters: b a
// byte, e Escape, u d r l the arrows, h Home, f End, i Insert, x Delete, p
// Page Up, n Page Down, t F10, o another sequence; nothing for PANEL_KEY_NONE.
static const char *keys(panel_keys_t *k, const char *bytes) {
	static char out[64];
	static const char letter[] = {
		[PANEL_KEY_BYTE] = 'b', [PANEL_KEY_ESCAPE] = 'e', [PANEL_KEY_UP] = 'u', [PANEL_KEY_DOWN] = 'd',
		[PANEL_KEY_RIGHT] = 'r', [PANEL_KEY_LEFT] = 'l', [PANEL_KEY_HOME] = 'h', [PANEL_KEY_END] = 'f',
		[PANEL_KEY_INSERT] = 'i', [PANEL_KEY_DELETE] = 'x', [PANEL_KEY_PAGE_UP] = 'p',
		[PANEL_KEY_PAGE_DOWN] = 'n', [PANEL_KEY_F10] = 't', [PANEL_KEY_OTHER] = 'o',
	};
	size_t n = 0;
	for (const char *c = bytes; *c && n < sizeof out - 1; ++c) {
		panel_key_t key = panel_keys_input(k, (uint8_t)*c, 0);
		if (key != PANEL_KEY_NONE) {
			out[n++] = letter[key];
		}
	}
	out[n] = '\0';
	return out;
}

#define EXPECT(got, want) do { \
	const char *g_ = (got); \
	if (strcmp(g_, (want))) { \
		fprintf(stderr, "%s:%d: got \"%s\", want \"%s\"\n", __FILE__, __LINE__, g_, (want)); \
		++test_failures; \
	} \
} while (0)

static void test_cursor_keys(void) {
	panel_keys_t k = {0};
	EXPECT(keys(&k, "\x1b[A\x1b[B\x1b[C\x1b[D"), "udrl");
	EXPECT(keys(&k, "\x1bOA\x1bOD"), "ul"); // DECCKM's form
	EXPECT(keys(&k, "\x1b[1;5A"), "u");     // with a modifier parameter
	EXPECT(keys(&k, "x\r\x7f"), "bbb");
}

static void test_editing_keys(void) {
	panel_keys_t k = {0};
	EXPECT(keys(&k, "\x1b[1~\x1b[7~\x1b[H\x1bOH"), "hhhh");
	EXPECT(keys(&k, "\x1b[4~\x1b[8~\x1b[F\x1bOF"), "ffff");
	EXPECT(keys(&k, "\x1b[2~\x1b[3~\x1b[5~\x1b[6~"), "ixpn");
	EXPECT(keys(&k, "\x1b[3;5~"), "x"); // Ctrl+Delete: only the first parameter counts
	// Function keys are other sequences: F5's 15 is not Home, F1 not Page Up.
	EXPECT(keys(&k, "\x1b[15~\x1bOP\x1b[23~"), "ooo");
	EXPECT(keys(&k, "\x1b[21~\x1b[20~"), "to");
	EXPECT(keys(&k, "\x1b[999~"), "o"); // a parameter past 255 stays 255
}

static void test_escape(void) {
	panel_keys_t k = {0};
	// ESC and a byte that starts no sequence: Escape, the byte dropped
	// (Alt+x).
	EXPECT(keys(&k, "\x1bx"), "e");
	EXPECT(keys(&k, "\x1b\x1b"), "e");
	// A lone ESC waits for the timeout.
	CHECK_EQ(panel_keys_input(&k, 0x1b, 1000), PANEL_KEY_NONE);
	CHECK(!panel_keys_tick(&k, 1000 + PANEL_ESC_TIMEOUT_MS - 1));
	CHECK(panel_keys_tick(&k, 1000 + PANEL_ESC_TIMEOUT_MS));
	CHECK(!panel_keys_tick(&k, 5000)); // once
	// Inside a sequence the timeout does nothing.
	CHECK_EQ(panel_keys_input(&k, 0x1b, 0), PANEL_KEY_NONE);
	CHECK_EQ(panel_keys_input(&k, '[', 0), PANEL_KEY_NONE);
	CHECK(!panel_keys_tick(&k, 1000));
	CHECK_EQ(panel_keys_input(&k, 'A', 1000), PANEL_KEY_UP);
	// A reset forgets a sequence begun.
	keys(&k, "\x1b[");
	panel_keys_reset(&k);
	EXPECT(keys(&k, "A"), "b");
}

static void test_escape_at_once(void) {
	panel_keys_t k = {.escape_at_once = true};
	// The monitor's: ESC is Escape at once, its sequence still swallowed,
	// and another byte after it is itself.
	EXPECT(keys(&k, "\x1b"), "e");
	EXPECT(keys(&k, "[A"), "u");
	EXPECT(keys(&k, "\x1bx"), "eb");
	EXPECT(keys(&k, "\x1b\x1b"), "ee");
	CHECK(!panel_keys_tick(&k, 10000)); // no timeout
	panel_keys_reset(&k);
	CHECK(k.escape_at_once);
}

static void test_text_key(void) {
	char t[5] = "";
	CHECK_EQ(panel_text_key(t, 4, 0x7f, true), PANEL_TEXT_IGNORED); // nothing to take off
	CHECK_EQ(panel_text_key(t, 4, 'a', true), PANEL_TEXT_CHANGED);
	CHECK_EQ(panel_text_key(t, 4, '!', false), PANEL_TEXT_IGNORED);
	CHECK_EQ(panel_text_key(t, 4, 'b', true), PANEL_TEXT_CHANGED);
	CHECK_EQ(panel_text_key(t, 4, 'c', true), PANEL_TEXT_CHANGED);
	CHECK_EQ(panel_text_key(t, 4, 'd', true), PANEL_TEXT_CHANGED);
	CHECK_EQ(panel_text_key(t, 4, 'e', true), PANEL_TEXT_FULL);
	EXPECT(t, "abcd");
	CHECK_EQ(panel_text_key(t, 4, 0x08, false), PANEL_TEXT_CHANGED); // BS, whatever accept says
	EXPECT(t, "abc");
}

static void test_step_choice(void) {
	settings_t v;
	settings_defaults(&v);
	unsigned f = offsetof(settings_t, colors);
	const settings_field_t *it = &settings_fields[f];
	v.colors = it->values[0];
	panel_step_value(it, &v.colors, -1);
	CHECK_EQ(v.colors, it->values[it->n_choices - 1]); // round
	panel_step_value(it, &v.colors, 1);
	CHECK_EQ(v.colors, it->values[0]);
	v.colors = 0xEE; // none of them
	panel_step_value(it, &v.colors, 1);
	CHECK_EQ(v.colors, it->values[0]);
}

int main(void) {
	RUN(test_cursor_keys);
	RUN(test_editing_keys);
	RUN(test_escape);
	RUN(test_escape_at_once);
	RUN(test_text_key);
	RUN(test_step_choice);
	return tests_done();
}
