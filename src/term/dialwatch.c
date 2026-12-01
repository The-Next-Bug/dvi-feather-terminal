#include "dialwatch.h"

#include <string.h>

// Zimodem's result codes, verbose (ATV1) and numeric (ATV0).
static const struct {
	const char *text;
	const char *number;
	dialwatch_state_t state;
} results[] = {
	{"OK", "0", DIALWATCH_PENDING}, // an answer to a command before the dial
	{"CONNECT", "1", DIALWATCH_CONNECTED},
	{"NO CARRIER", "3", DIALWATCH_FAILED},
	{"ERROR", "4", DIALWATCH_FAILED},
	{"NO DIALTONE", "6", DIALWATCH_FAILED},
	{"BUSY", "7", DIALWATCH_FAILED},
	{"NO ANSWER", "8", DIALWATCH_FAILED},
};

void dialwatch_init(dialwatch_t *w, unsigned skip) {
	memset(w, 0, sizeof *w);
	w->state = DIALWATCH_PENDING;
	w->skip = skip;
}

// Whether line starts with prefix (not strncmp: newlib's would be the
// firmware's only use, linked into SRAM).
static const char *after(const char *line, const char *prefix) {
	while (*prefix) {
		if (*line++ != *prefix++) {
			return NULL;
		}
	}
	return line;
}

// The text matches name, or name and more after a space ("CONNECT 115200").
static bool is(const char *line, const char *name) {
	const char *rest = after(line, name);
	return rest && (*rest == '\0' || *rest == ' ');
}

static void line_done(dialwatch_t *w) {
	w->line[w->len] = '\0';
	bool whole = !w->overlong;
	w->len = 0;
	w->overlong = false;
	if (!whole || w->line[0] == '\0' || after(w->line, "AT") || after(w->line, "at")) {
		return; // a blank line, an echoed command, or text
	}
	for (size_t i = 0; i < sizeof results / sizeof results[0]; ++i) {
		if (!is(w->line, results[i].text) && strcmp(w->line, results[i].number) != 0) {
			continue;
		}
		if (w->skip > 0) {
			--w->skip; // OK or ERROR to a command before the dial
			return;
		}
		if (results[i].state == DIALWATCH_FAILED) {
			w->result = results[i].text;
		}
		w->state = results[i].state;
		return;
	}
}

dialwatch_state_t dialwatch_feed(dialwatch_t *w, const uint8_t *data, size_t len) {
	for (size_t i = 0; i < len && w->state == DIALWATCH_PENDING; ++i) {
		uint8_t c = data[i];
		if (c == '\r' || c == '\n') {
			line_done(w);
		} else if (w->len < DIALWATCH_LINE_MAX) {
			w->line[w->len++] = (char)c;
		} else {
			w->overlong = true;
		}
	}
	return w->state;
}
