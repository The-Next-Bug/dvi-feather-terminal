#include "rombrowser.h"

#include <stdio.h>
#include <string.h>

#include "drives.h"
#include "romslots.h"

#define STICK "1:"
#define TEXT_COL (PANEL_LEFT + 3)
#define SIZE_COL 22

// The entries of b->dir, selected named or the first.
static void list(rombrowser_t *b, const char *selected) {
	const rom_result_t r = rom_files(b->dir, drives_ext(), romslots_config()->size, true, b->files, b->max, &b->n);
	b->at = b->top = 0;
	for (unsigned i = 0; i < b->n; ++i) {
		if (strcmp(b->files[i].name, selected) == 0) {
			b->at = i;
		}
	}
	if (r == ROM_NO_CARD) {
		b->message = "No USB stick: plug one in";
	} else if (r != ROM_OK) {
		b->message = "The USB stick cannot be read";
	} else if (b->n == b->max) {
		snprintf(b->message_buf, sizeof b->message_buf, "Only the first %u files here are shown", b->max);
		b->message = b->message_buf;
	} else if (!b->n) {
		b->message = "Nothing here that can be a ROM of this machine";
	}
}

void rombrowser_open(rombrowser_t *b, rom_file_t *files, unsigned max) {
	*b = (rombrowser_t){.files = files, .max = max, .dir = STICK};
	list(b, "");
}

static bool is_dir(const rombrowser_t *b) {
	return b->files[b->at].size == 0;
}

static void enter(rombrowser_t *b) {
	size_t n = strlen(b->dir);
	const char *name = b->files[b->at].name;
	if (n + 1 + strlen(name) > ROMBROWSER_PATH) {
		b->message = "That directory is too deep";
		return;
	}
	snprintf(b->dir + n, sizeof b->dir - n, "/%s", name);
	list(b, "");
}

static void up(rombrowser_t *b) {
	char *slash = strrchr(b->dir, '/');
	if (!slash) {
		return;
	}
	char left[ROM_FILE_MAX + 1];
	snprintf(left, sizeof left, "%s", slash + 1);
	*slash = '\0';
	list(b, left);
}

static rombrowser_action_t copy(rombrowser_t *b) {
	const char *name = b->files[b->at].name;
	rom_copy_t r = drives_make_dir() ? rom_copy(b->dir, name, drives_dir()) : ROM_COPY_WRITE;
	snprintf(b->message_buf, sizeof b->message_buf, r == ROM_COPY_OK ? "Copied %s to %s on the card"
		: r == ROM_COPY_READ ? "Not copied: %s cannot be read from the USB stick"
		: "Not copied: %s cannot be written, is the card full?", name, drives_dir());
	b->message = b->message_buf;
	return r == ROM_COPY_OK ? ROMBROWSER_COPIED : ROMBROWSER_REDRAW;
}

static void delete(rombrowser_t *b) {
	char name[ROM_FILE_MAX + 1], next[ROM_FILE_MAX + 1] = "";
	snprintf(name, sizeof name, "%s", b->files[b->at].name);
	if (b->n > 1) { // the one after it is selected then, or the last
		snprintf(next, sizeof next, "%s", b->files[b->at + 1 < b->n ? b->at + 1 : b->at - 1].name);
	}
	bool ok = rom_delete(b->dir, name);
	if (ok) {
		list(b, next);
	}
	snprintf(b->message_buf, sizeof b->message_buf, ok ? "Deleted %s from the USB stick"
		: "Not deleted: %s, is the USB stick write-protected?", name);
	b->message = b->message_buf;
}

static rombrowser_action_t byte_key(rombrowser_t *b, uint8_t c) {
	if (b->asking) {
		bool replace = b->asking == ROMBROWSER_ASK_REPLACE;
		b->asking = ROMBROWSER_ASK_NOTHING;
		if (c != 'y' && c != 'Y') {
			return ROMBROWSER_REDRAW;
		}
		if (replace) {
			return copy(b);
		}
		delete(b);
		return ROMBROWSER_REDRAW;
	}
	if (c == 'd' || c == 'D') {
		if (b->n && is_dir(b)) {
			b->message = "Only files can be deleted";
		} else if (b->n) {
			b->asking = ROMBROWSER_ASK_DELETE;
		}
		return ROMBROWSER_REDRAW;
	}
	if (panel_is_backspace(c)) {
		up(b);
		return ROMBROWSER_REDRAW;
	}
	if (!panel_is_enter(c)) {
		return ROMBROWSER_NONE;
	}
	if (!b->n) {
		list(b, ""); // plugged in since
	} else if (is_dir(b)) {
		enter(b);
	} else if (rom_there(drives_dir(), b->files[b->at].name)) {
		b->asking = ROMBROWSER_ASK_REPLACE;
	} else {
		return copy(b);
	}
	return ROMBROWSER_REDRAW;
}

static rombrowser_action_t cursor_key(rombrowser_t *b, panel_key_t key) {
	const unsigned last = b->n ? b->n - 1 : 0;
	switch (key) {
	case PANEL_KEY_UP:
		b->at -= b->at > 0;
		break;
	case PANEL_KEY_DOWN:
		b->at += b->at < last;
		break;
	case PANEL_KEY_PAGE_UP:
		b->at = b->at > ROMBROWSER_LINES ? b->at - ROMBROWSER_LINES : 0;
		break;
	case PANEL_KEY_PAGE_DOWN:
		b->at = b->at + ROMBROWSER_LINES < last ? b->at + ROMBROWSER_LINES : last;
		break;
	case PANEL_KEY_LEFT:
		up(b);
		break;
	default:
		return ROMBROWSER_NONE;
	}
	return ROMBROWSER_REDRAW;
}

rombrowser_action_t rombrowser_key(rombrowser_t *b, panel_key_t key, uint8_t c) {
	bool had_message = b->message != NULL;
	b->message = NULL;
	rombrowser_action_t a = ROMBROWSER_NONE;
	if (key == PANEL_KEY_ESCAPE) {
		a = b->asking ? ROMBROWSER_REDRAW : ROMBROWSER_CLOSE;
		b->asking = ROMBROWSER_ASK_NOTHING;
	} else if (key == PANEL_KEY_BYTE) {
		a = byte_key(b, c);
	} else if (!b->asking) {
		a = cursor_key(b, key);
	}
	if (b->at < b->top) {
		b->top = b->at;
	} else if (b->at >= b->top + ROMBROWSER_LINES) {
		b->top = b->at - ROMBROWSER_LINES + 1;
	}
	return a == ROMBROWSER_NONE && had_message ? ROMBROWSER_REDRAW : a;
}

void rombrowser_draw(const rombrowser_t *b, screen_t *s, unsigned top, unsigned rows, uint8_t fg, uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, "USB stick: %.60s", b->dir[sizeof STICK - 1] ? b->dir + sizeof STICK - 1 : "/");
	screen_puts(s, TEXT_COL, top, text, fg, bg);
	for (unsigned i = b->top; i < b->n && i < b->top + ROMBROWSER_LINES; ++i) {
		unsigned row = top + 1 + i - b->top;
		panel_draw_name(s, row, b->files[i].name, i == b->at, fg, bg);
		if (b->files[i].size) {
			snprintf(text, sizeof text, "%7lu bytes", (unsigned long)b->files[i].size);
		} else {
			snprintf(text, sizeof text, "directory");
		}
		screen_puts(s, SIZE_COL, row, text, fg, bg);
	}
	if (b->asking) {
		if (b->asking == ROMBROWSER_ASK_REPLACE) {
			snprintf(text, sizeof text, "Replace %s in %s on the card? (Y/N)", b->files[b->at].name, drives_dir());
		} else {
			snprintf(text, sizeof text, "Delete %s from the USB stick? (Y/N)", b->files[b->at].name);
		}
		screen_puts(s, TEXT_COL, top + rows - 3, text, fg, bg);
	} else if (b->message) {
		screen_puts(s, TEXT_COL, top + rows - 3, b->message, fg, bg);
	}
	screen_puts(s, PANEL_LEFT, top + rows - 2,
		" Up/Down/PgUp/PgDn file   Return copy it to the card, or open the directory", fg, bg);
	screen_puts(s, PANEL_LEFT, top + rows - 1, " D delete the file   Left/Backspace up a directory   Esc back to the ROMs", fg, bg);
}
