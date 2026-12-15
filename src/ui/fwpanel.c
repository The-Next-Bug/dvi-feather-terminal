#include "fwpanel.h"

#include <stdio.h>
#include <string.h>

#include "panel.h"

#define BAR_WIDTH FWPANEL_BAR_WIDTH

fwpanel_action_t fwpanel_input(fwpanel_t *p, uint8_t c) {
	switch (p->state) {
	case FWPANEL_PICK:
		if (c == 's' || c == 'S' || c == 'u' || c == 'U') {
			return fwpanel_pick(p, c == 's' || c == 'S' ? FWPANEL_SD : FWPANEL_USB);
		}
		return c == 'n' || c == 'N' || c == 0x1b ? FWPANEL_CANCEL : FWPANEL_NONE;
	case FWPANEL_ASK:
		if (c == 'y' || c == 'Y') {
			return fwpanel_confirm(p);
		}
		return c == 'n' || c == 'N' || c == 0x1b ? FWPANEL_CANCEL : FWPANEL_NONE;
	case FWPANEL_FAILED:
		return FWPANEL_CANCEL;
	default:
		return FWPANEL_NONE; // busy: keys are dropped
	}
}

// The question's rows: the file's firmware, the one running, and what to
// know before a Y.
static void draw_ids(const fwpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg) {
	char text[80];
	const firmware_id_t *id = &p->found;
	if (id->name[0]) {
		snprintf(text, sizeof text, "The file: %s %s", id->name, id->version);
	} else {
		snprintf(text, sizeof text, "The file: an older build, without its name and version in it");
	}
	screen_puts(s, PANEL_LEFT + 2, top, text, fg, bg);
	snprintf(text, sizeof text, "Running:  %s %s", p->running->name, p->running->version);
	screen_puts(s, PANEL_LEFT + 2, top + 1, text, fg, bg);
	screen_puts(s, PANEL_LEFT + 2, top + 2, fwpanel_warning(p), fg, bg);
}

void fwpanel_draw(const fwpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, FWPANEL_ROWS, "SET-UP  Firmware update", fg, bg, border);
	if (p->step) {
		screen_puts(s, PANEL_LEFT + 2, top + 2, p->step, fg, bg);
	}
	if (p->state != FWPANEL_SEARCH && p->state != FWPANEL_CHECK) {
		screen_puts(s, PANEL_LEFT + 2, top + 3, p->info, fg, bg);
	}
	if (p->state == FWPANEL_ASK) {
		draw_ids(p, s, top + 4, fg, bg);
	} else if (p->state == FWPANEL_STAGE && p->note) {
		screen_puts(s, PANEL_LEFT + 2, top + 4, p->note, fg, bg);
	} else if (p->state == FWPANEL_STAGE && p->total) {
		char bar[BAR_WIDTH + 16];
		unsigned n = (unsigned)((uint64_t)p->done * BAR_WIDTH / p->total);
		bar[0] = '[';
		for (unsigned i = 0; i < BAR_WIDTH; ++i) {
			bar[1 + i] = i < n ? '#' : '.';
		}
		snprintf(bar + 1 + BAR_WIDTH, sizeof bar - 1 - BAR_WIDTH, "] %3u%%",
			(unsigned)((uint64_t)p->done * 100 / p->total));
		screen_puts(s, PANEL_LEFT + 2, top + 4, bar, fg, bg);
	}
	const char *help = p->state == FWPANEL_ASK ? " Y install and restart   N or Esc back to SET-UP"
		: p->state == FWPANEL_PICK ? " S SD card   U USB stick   N or Esc back to SET-UP"
		: p->state == FWPANEL_FAILED ? " Any key: back to SET-UP"
		: " Please wait";
	screen_puts(s, PANEL_LEFT, top + FWPANEL_ROWS - 2, help, fg, bg);
}
