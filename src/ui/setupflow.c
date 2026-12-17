#include "setupflow.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "ay8910.h"
#include "drives.h"
#include "palette.h"
#include "tune.h"

#define STASH_TAG 'S'

setupflow_t setupflow;
bios_t setupflow_bios;
static bios_board_t bios_board_info;

static_assert(BIOS_ROWS == SCREEN_ROWS - 1, "the frame covers every row but the status line");

// ---- the demo's tune. The Z80 is stopped while set-up is open, so it
// borrows its chip, attached meanwhile in terminal mode, its stereo off (the
// program's AY_STEREO_REG set aside); its registers are put back when the
// demo ends or set-up closes.

static tune_t tune;
static uint8_t chip_saved[AY_STEREO_REG + 1];
static bool chip_borrowed;

static void play(uint8_t piece) {
	const setupflow_config_t *c = setupflow.config;
	if (!c->sound_present()) {
		return;
	}
	if (!chip_borrowed) {
		for (uint8_t r = 0; r <= AY_STEREO_REG; ++r) {
			chip_saved[r] = c->sound_read(r);
		}
		c->sound_write(AY_STEREO_REG, 0);
		c->sound_attach(true);
		chip_borrowed = true;
	}
	tune_start(&tune, piece, c->sound_write, c->now());
}

static void give_chip_back(void) {
	if (!chip_borrowed) {
		return;
	}
	chip_borrowed = false;
	for (uint8_t r = 0; r <= AY_STEREO_REG; ++r) {
		setupflow.config->sound_write(r, chip_saved[r]);
	}
	setupflow.config->sound_attach(setupflow.machine != NULL);
}

// The tune over: the chip given back.
static void tune_poll_end(void) {
	if (chip_borrowed && !tune_poll(&tune, setupflow.config->now())) {
		give_chip_back();
	}
}

// ---- opening and closing

// Save rows top .. top + rows - 1 (none saved before) and take their
// reversal off.
static void cover_rows(unsigned top, unsigned rows) {
	screen_t *s = setupflow.config->screen;
	setupflow.cover_top = (uint8_t)top;
	setupflow.cover_rows = (uint8_t)rows;
	screen_stash_push(setupflow.config->stash, s, STASH_TAG, top, rows);
	setupflow.saved_reverse = s->reverse_rows;
	screen_set_reverse_rows(s, s->reverse_rows & ~(((1u << rows) - 1) << top));
	s->cursor_visible = false;
}

// The rows saved put back (or, where there was no room, cleared), and their
// reversal.
static void uncover(void) {
	screen_t *s = setupflow.config->screen;
	if (!screen_stash_pop(setupflow.config->stash, s, STASH_TAG, PALETTE_TEXT, PALETTE_BACKGROUND)) {
		for (unsigned r = 0; r < setupflow.cover_rows; ++r) { // not saved: no room
			screen_clear_line(s, setupflow.cover_top + r, PALETTE_TEXT, PALETTE_BACKGROUND);
		}
	}
	screen_set_reverse_rows(s, setupflow.saved_reverse);
}

void setupflow_init(const setupflow_config_t *config, const setupflow_machine_t *machine) {
	setupflow = (setupflow_t){.config = config, .machine = machine};
	chip_borrowed = false;
}

// Open over the terminal as it is now: the rows above the status line saved.
static void open_over(bool from_host, setupflow_id_t panel) {
	const setupflow_config_t *c = setupflow.config;
	setupflow.cols = c->screen->cols;
	setupflow.opened_cols = settings_columns(c->settings);
	setupflow.active = true;
	setupflow.from_host = from_host;
	setupflow.leave = setupflow.demo_over = setupflow.demo_asked = setupflow.redraw = false;
	setupflow.saved_cursor = c->screen->cursor_visible;
	setupflow.bios_head = setupflow.bios_tail = 0;
	setupflow.panel = panel;
	cover_rows(0, BIOS_ROWS);
}

static bios_host_t bios_host(void) {
	const setupflow_config_t *c = setupflow.config;
	const settings_colors_t colors = settings_colors(c->settings);
	return (bios_host_t){.screen = c->screen, .fg = PALETTE_TEXT, .bg = PALETTE_BACKGROUND, .dim = PALETTE_DIM,
		.bar_fg = colors.status_fg, .bar_bg = colors.status_bg, .board = &bios_board_info};
}

// The frame (bios.h), over every row but the status line. Its bytes wait in
// a queue for the main loop (setupflow_poll), where it runs: its saves write
// flash, its widgets touch the card.
static void open_bios(bool from_host, const char *message) {
	const setupflow_config_t *c = setupflow.config;
	if (!c->bios) {
		return;
	}
	open_over(from_host, SETUPFLOW_BIOS);
	if (c->hardware_look) {
		c->hardware_look();
	}
	if (c->bios_opening) {
		c->bios_opening();
	}
	bios_board_info = c->bios_board ? *c->bios_board : (bios_board_t){0};
	bios_board_info.firmware = c->firmware ? c->firmware->running : NULL;
	bios_board_info.update = c->firmware;
	bios_board_info.show = setupflow.config->show;
	bios_board_info.hardware = c->hardware;
	bios_board_info.keyboards = c->keyboards;
	bios_board_info.stick = c->stick;
	const bios_host_t host = bios_host();
	bios_open(&setupflow_bios, c->bios, &host);
	if (message) {
		bios_message(&setupflow_bios, message);
		bios_draw(&setupflow_bios);
	}
}

void setupflow_open(bool from_host) {
	open_bios(from_host, NULL);
}

void setupflow_open_bios(const char *message) {
	if (!setupflow.active) {
		open_bios(false, message);
	}
}

// The call window: a dialog over the terminal, which shows around it.
static void open_call(void) {
	const setupflow_config_t *c = setupflow.config;
	if (!c->call) {
		return;
	}
	open_over(false, SETUPFLOW_CALL);
	bios_board_info = c->bios_board ? *c->bios_board : (bios_board_t){0};
	bios_board_info.show = setupflow.config->show;
	const bios_host_t host = bios_host();
	bios_dialog_open(&setupflow_bios, c->call, &host);
}

// Close it: the rows put back. reset: the machine starts again.
static void leave(bool reset) {
	const setupflow_config_t *c = setupflow.config;
	screen_t *s = c->screen;
	uncover();
	s->cursor_visible = setupflow.saved_cursor;
	give_chip_back(); // the demo's tune still sounding
	setupflow.active = setupflow.leave = false;
	if (setupflow.machine) {
		setupflow.machine->closed(reset);
	}
}

// Restart the board from power-on (boot logo, settings read again): say so,
// write back the drives' buffers.
static void restart(void) {
	bios_message(&setupflow_bios, "Restarting...");
	bios_draw(&setupflow_bios);
	setupflow.config->show();
	if (setupflow.machine) {
		drives_flush();
	}
	setupflow.config->restart();
}

// ---- the demo, alternating widths until a key. The terminal's screen is
// not kept (a copy would cost 13 KB of SRAM): it comes back cleared, at its
// width, as after DECCOLM, under the frame again.

static void demo_draw(void) {
	setupflow.config->demo(setupflow.demo_cols, "any key: back to set-up");
}

void setupflow_demo(void) {
	setupflow.demo_asked = true;
}

static void open_demo(void) {
	screen_stash_drop(setupflow.config->stash, STASH_TAG); // saved again over the cleared screen
	setupflow.demo_cols = setupflow.config->screen->cols;
	setupflow.demo_switch = setupflow.config->now() + SETUPFLOW_DEMO_MS;
	setupflow.panel = SETUPFLOW_DEMO;
	setupflow.demo_over = false;
	demo_draw();
	if (setupflow.config->settings->sound_level != 0) {
		play(TUNE_KOROBEINIKI);
	}
}

// Back to the frame as it was left.
static void demo_end(void) {
	give_chip_back();
	setupflow.demo_over = false;
	term_set_columns(setupflow.config->term, setupflow.cols); // clears; the status line follows
	cover_rows(0, BIOS_ROWS);
	setupflow.panel = SETUPFLOW_BIOS;
	bios_draw(&setupflow_bios);
}

static void demo_tick(uint32_t now_ms) {
	if ((int32_t)(now_ms - setupflow.demo_switch) < 0) {
		return;
	}
	setupflow.demo_switch = now_ms + SETUPFLOW_DEMO_MS;
	setupflow.demo_cols = setupflow.demo_cols == 80 ? 132 : 80;
	demo_draw();
}

// ---- the frame and the call window, from the main loop

// The firmware update's show (bios_board_t.update's, the widget draws).
void setupflow_show_firmware(const fwpanel_t *p) {
	(void)p;
	bios_draw(&setupflow_bios);
	setupflow.config->show();
}

unsigned setupflow_columns(const settings_t *s) {
	const unsigned max = settings_display_only_80(s->display) ? 80 : 132;
	unsigned cols = settings_columns(s);
	if (cols == setupflow.opened_cols) {
		cols = setupflow.cols; // the host's
	}
	return cols < max ? cols : max;
}

void setupflow_width(const settings_t *s) {
	const setupflow_config_t *c = setupflow.config;
	term_set_max_columns(c->term, settings_display_only_80(s->display) ? 80 : 132);
	const unsigned cols = setupflow_columns(s);
	if (cols == c->screen->cols) {
		return;
	}
	term_set_columns(c->term, cols); // clears, as DECCOLM
	if (setupflow.active) {
		c->screen->cursor_visible = false;
		// What was under set-up is gone with it: cleared when it closes.
		screen_stash_drop(c->stash, STASH_TAG);
		// Drawn by the next pass, not here: this runs inside a key's
		// handling (the Columns row's apply), and the whole frame's
		// drawing on top of it took core 0's stack into core 1's (a black
		// screen on the board).
		setupflow.redraw = setupflow.panel == SETUPFLOW_BIOS;
	}
}

// What the frame's or the call window's event asks for: closed (the
// machine reset or not), or the board restarted.
static void bios_event(bios_event_t e) {
	const setupflow_config_t *c = setupflow.config;
	const bool frame = setupflow.panel == SETUPFLOW_BIOS;
	switch (e) {
	case BIOS_EVENT_CLOSE:
	case BIOS_EVENT_RESET:
	case BIOS_EVENT_COLD_BOOT:
		leave(e != BIOS_EVENT_CLOSE);
		if (frame && c->bios_closed) {
			c->bios_closed(); // which sets the width (setupflow_width)
		}
		break;
	case BIOS_EVENT_CLEAR_ALL:
		if (c->clear_settings) {
			c->clear_settings();
		}
		restart();
		break;
	case BIOS_EVENT_RESTART:
		restart();
		break;
	default:
		break;
	}
}

static bool bios_open_now(void) {
	return setupflow.active && (setupflow.panel == SETUPFLOW_BIOS || setupflow.panel == SETUPFLOW_CALL);
}

// Each main-loop pass: the bytes waiting, the time, the widgets' slow work;
// the demo if the frame asked for it.
static void bios_pass(uint32_t now_ms) {
	if (setupflow.redraw) {
		setupflow.redraw = false;
		if (setupflow.active && setupflow.panel == SETUPFLOW_BIOS) {
			bios_draw(&setupflow_bios);
		}
	}
	while (bios_open_now() && !setupflow.demo_asked && setupflow.bios_tail != setupflow.bios_head) {
		const uint8_t c = setupflow.bios_queue[setupflow.bios_tail++ % SETUPFLOW_BIOS_QUEUE];
		bios_event(bios_input(&setupflow_bios, c, now_ms));
		if (setupflow.redraw) { // a new width: the frame at it before the next key
			setupflow.redraw = false;
			if (bios_open_now() && setupflow.panel == SETUPFLOW_BIOS) {
				bios_draw(&setupflow_bios);
			}
		}
	}
	if (bios_open_now() && !setupflow.demo_asked) {
		bios_event(bios_tick(&setupflow_bios, now_ms));
	}
	if (bios_open_now() && !setupflow.demo_asked) {
		bios_event(bios_poll(&setupflow_bios));
	}
	if (setupflow.demo_asked) {
		setupflow.demo_asked = false;
		if (setupflow.active && setupflow.panel == SETUPFLOW_BIOS) {
			open_demo();
		}
	}
}

// ---- the keys and the passes

void setupflow_feed(const uint8_t *data, size_t len) {
	for (size_t i = 0; i < len; ++i) {
		if (setupflow.panel == SETUPFLOW_DEMO) {
			setupflow.demo_over = true; // any key: the rest of it is dropped
			return;
		}
		// Queued: the frame runs from the main loop.
		if (setupflow.bios_head - setupflow.bios_tail < SETUPFLOW_BIOS_QUEUE) {
			setupflow.bios_queue[setupflow.bios_head++ % SETUPFLOW_BIOS_QUEUE] = data[i];
		}
	}
}

void setupflow_setup_key(void) {
	if (!setupflow.active) {
		setupflow.request = SETUPFLOW_OPEN;
	} else if (setupflow.panel == SETUPFLOW_DEMO) {
		setupflow.demo_over = true; // back to the frame, like any key
	} else {
		setupflow.leave = true;
	}
}

void setupflow_dial_key(void) {
	if (!setupflow.active && !setupflow.machine) {
		setupflow.request = SETUPFLOW_DIAL;
	}
}

void setupflow_poll(void) {
	if (setupflow.request != SETUPFLOW_NO_REQUEST && !setupflow.active) {
		if (setupflow.request == SETUPFLOW_DIAL) {
			open_call();
		} else {
			open_bios(false, NULL);
		}
	}
	setupflow.request = SETUPFLOW_NO_REQUEST;
	if (!setupflow.active) {
		return;
	}
	tune_poll_end();
	const uint32_t now = setupflow.config->now();
	if (setupflow.panel == SETUPFLOW_DEMO) {
		if (setupflow.demo_over) {
			demo_end();
		} else {
			demo_tick(now);
		}
		return;
	}
	if (setupflow.leave) {
		setupflow.leave = false;
		bios_event(bios_escape(&setupflow_bios)); // the SET-UP key: as Esc
		return;
	}
	bios_pass(now);
}
