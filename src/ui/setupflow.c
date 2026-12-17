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

static_assert(PRINTPANEL_ROWS <= SETUP_ROWS, "the Printer panel fits SET-UP's rows");
static_assert(TELNETPANEL_ROWS <= SETUP_ROWS, "the Telnet panel fits SET-UP's rows");
static_assert(DRIVEPANEL_ROWS <= SETUP_ROWS, "the Drives panel fits SET-UP's rows");
static_assert(BIOS_ROWS == SCREEN_ROWS - 1, "the frame covers every row but the status line");

static_assert(SETUP_NONE == 0 && SETUP_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(PRINTPANEL_NONE == 0 && PRINTPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(TELNETPANEL_NONE == 0 && TELNETPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(DRIVEPANEL_NONE == 0 && DRIVEPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");

#define LATER(action) (1u << (action))
#define ALL_LATER 0xffffffffu
static_assert(SETUP_HOST < 32 && DRIVEPANEL_LOOK_AGAIN < 32, "the actions fit setupflow_panel_t's later");

static const setupflow_panel_t *panel_of(setupflow_id_t id);

static const setupflow_panel_t *open_panel(void) {
	return panel_of(setupflow.panel);
}

void setupflow_draw(void) {
	const setupflow_panel_t *p = open_panel();
	screen_t *s = setupflow.config->screen;
	for (unsigned r = p->rows; p->rows && r < SETUP_ROWS; ++r) {
		screen_clear_line(s, SETUPFLOW_TOP + r - p->rows, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	p->draw(s, SETUPFLOW_TOP + SETUP_ROWS - p->rows, PALETTE_TEXT, PALETTE_BACKGROUND,
		settings_colors(setupflow.config->settings).status_bg);
}

static void show_panel(setupflow_id_t panel) {
	setupflow.panel = panel;
	setupflow.work = 0;
	setupflow_draw();
}

// Draw it and show it before work that holds up the main loop.
static void draw_now(void) {
	setupflow_draw();
	setupflow.config->show();
}

// Back to SET-UP's page, saying message (NULL: nothing).
void setupflow_main(const char *message) {
	setupflow.ui.rows.message = message;
	setupflow.ui.asking = false;
	show_panel(SETUPFLOW_MAIN);
}

// The panel's choices into the edited settings: their page's one-byte
// fields.
static void keep(const settings_t *from, uint8_t page) {
	for (unsigned f = 0; f < SETTINGS_FIELDS; ++f) {
		if (settings_fields[f].page == page) {
			*settings_field(&setupflow.ui.values, f) = settings_value(from, f);
		}
	}
}

// ---- the demo's tune. The Z80 is stopped while SET-UP is open, so it
// borrows its chip, attached meanwhile in terminal mode, its stereo off (the
// program's AY_STEREO_REG set aside); its registers are put back when the
// demo ends or SET-UP closes.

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

// Save the rows under SET-UP and draw it there.
static void cover(void) {
	cover_rows(SETUPFLOW_TOP, SETUP_ROWS);
	show_panel(SETUPFLOW_MAIN);
}

void setupflow_init(const setupflow_config_t *config, const setupflow_machine_t *machine) {
	setupflow = (setupflow_t){.config = config, .machine = machine};
	chip_borrowed = false;
}

void setupflow_open(bool from_host) {
	const setupflow_config_t *c = setupflow.config;
	const term_t *t = c->term;
	settings_t current = *c->settings;
	// The terminal's modes are the set-up frame's (terminal_bios.c), not on
	// this page; as the host switched them (DECBKM, DECANM, LNM) they stay
	// in use when the page's save applies the settings, until a reset. The
	// width the host set stands likewise.
	current.backspace = t->backspace_bs ? 0x08 : 0x7f;
	current.term_type = t->personality == TERM_ADM3A ? SETTINGS_TERM_ADM3A
		: t->vt100.vt52 ? SETTINGS_TERM_VT52 : SETTINGS_TERM_VT100;
	// CP/M mode keeps LNM off (apply): the saved choice stands.
	if (!setupflow.machine) {
		current.newline = t->newline_mode;
	}
	setup_open(&setupflow.ui, &current);
	setupflow.cols = c->screen->cols;
	setupflow.ui.with_machine = setupflow.machine != NULL;
	setupflow.ui.no_rtscts = c->no_rtscts;
	setupflow.active = true;
	setupflow.from_host = from_host;
	setupflow.leave = false;
	setupflow.drives_changed = setupflow.drives_restart = false;
	setupflow.saved_cursor = c->screen->cursor_visible;
	cover();
}

// Close it: the rows put back; with apply, the edited settings in use from
// now, and the width if the page changed it (a terminal type that is 80
// columns only; it clears the screen, as DECCOLM does). reset: the machine
// starts again.
static void leave(bool apply, bool reset) {
	const setupflow_config_t *c = setupflow.config;
	screen_t *s = c->screen;
	uncover();
	s->cursor_visible = setupflow.saved_cursor;
	give_chip_back(); // the demo's tune still sounding
	setupflow.active = setupflow.leave = false;
	setupflow.panel = SETUPFLOW_MAIN;
	setupflow.work = 0;
	if (apply) {
		c->apply(&setupflow.ui.values);
		const unsigned cols = settings_columns(&setupflow.ui.values);
		if (cols != settings_columns(&setupflow.ui.opened) && cols != c->screen->cols) {
			term_set_columns(c->term, cols);
		}
	}
	if (setupflow.machine) {
		setupflow.machine->closed(reset, setupflow.drives_changed, setupflow.drives_restart);
	}
}

// Restart the board from power-on (boot logo, settings read again): say so,
// write back the drives' buffers.
static void restart(void) {
	if (setupflow.panel == SETUPFLOW_BIOS) {
		bios_message(&setupflow_bios, "Restarting...");
		bios_draw(&setupflow_bios);
	} else {
		setupflow_main("Restarting...");
	}
	setupflow.config->show();
	if (setupflow.machine) {
		drives_flush();
	}
	setupflow.config->restart();
}

static void main_run(int action);

// On SET-UP's page, from wherever this was: do what its way out (setup_leave,
// setup_dial) came to, which may be to ask.
static void way_out(setup_action_t action) {
	setupflow.work = 0;
	setupflow.panel = SETUPFLOW_MAIN;
	if (action == SETUP_REDRAW) {
		setupflow.ui.rows.message = NULL;
		setupflow_draw();
	} else {
		main_run(action);
	}
}

// The SET-UP key: what the open panel changed is dropped, as with its Escape.
static void setup_key_leaves(void) {
	setupflow.leave = false;
	way_out(setup_leave(&setupflow.ui));
}

// Save the edited settings and leave, using them; or restart, where they
// need it. False if SET-UP is still open: the flash write failed (or the
// restart is under way, on the host).
static bool save_and_leave(void) {
	const setupflow_config_t *c = setupflow.config;
	settings_t *v = &setupflow.ui.values;
	const bool restarts = setup_restarts(&setupflow.ui); // from a clean power-on (the WiFi modem: bd xir.17.3)
	const bool reset = setupflow.ui.leaving == SETUP_RESET;
	setupflow.ui.leaving = SETUP_CANCEL;
	// The erase holds core 0 for tens of ms: say so first.
	setupflow_main("Saving...");
	c->show();
	v->display_was = SETTINGS_DISPLAY_NONE;
	if (!c->store(v)) {
		setupflow_main("Saving to flash failed");
		return false;
	}
	if (restarts) {
		restart();
		return false;
	}
	leave(true, reset);
	return true;
}

// ---- the Printer panel

static void print_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	setupflow.config->printer_last(setupflow.print_last, sizeof setupflow.print_last);
	setupflow.print.last_job = setupflow.print_last;
	printpanel_draw(&setupflow.print, s, top, fg, bg, border);
}

static int print_input(uint8_t c, uint32_t now_ms) {
	return printpanel_input(&setupflow.print, c, now_ms);
}

static int print_tick(uint32_t now_ms) {
	return printpanel_tick(&setupflow.print, now_ms);
}

static void print_run(int action) {
	if (action == PRINTPANEL_APPLY) {
		const settings_t *v = &setupflow.print.values;
		keep(v, SETTINGS_PAGE_PRINTER);
		settings_set_target(&setupflow.ui.values, v->printer_target);
	}
	setupflow_main(NULL);
}

// ---- the Telnet panel

static void telnet_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	setupflow.telnet.call = setupflow.config->telnet->call();
	setupflow.telnet.type_default = setupflow.config->telnet->type();
	telnetpanel_draw(&setupflow.telnet, s, top, fg, bg, border);
}

static int telnet_input(uint8_t c, uint32_t now_ms) {
	return telnetpanel_input(&setupflow.telnet, c, now_ms);
}

static int telnet_tick(uint32_t now_ms) {
	return telnetpanel_tick(&setupflow.telnet, now_ms);
}

// At that row, or a call that is up. direct: straight from the terminal, and
// back to it.
static void open_telnet(bool direct, unsigned line) {
	telnetpanel_open(&setupflow.telnet, &setupflow.ui.values,
		setupflow.config->telnet->call() ? TELNETPANEL_CALL : line);
	setupflow.telnet_direct = direct;
	show_panel(SETUPFLOW_TELNET);
}

// Back from it, to SET-UP's page or the terminal.
static void leave_telnet(const char *message) {
	if (setupflow.telnet_direct) {
		way_out(setup_leave(&setupflow.ui));
	} else {
		setupflow_main(message);
	}
}

// SET-UP is left to show the call, which is made by the settings as edited,
// saved or not. Where it cannot be: back at the host as typed.
static void dial(void) {
	const char *why = setupflow.config->telnet->dial(&setupflow.ui.values);
	if (why) {
		setupflow_open(false);
		setupflow.telnet.rows.message = why; // still as it was left
		setupflow.telnet_direct = true;
		show_panel(SETUPFLOW_TELNET);
	}
}

// Its choices go into SET-UP's edited settings; then, to dial or opened
// directly, it is SET-UP's way out, which asks about what is not saved.
static void telnet_run(int action) {
	if (action == TELNETPANEL_CANCEL) {
		leave_telnet(NULL);
		return;
	}
	if (action == TELNETPANEL_HANGUP) {
		leave_telnet(setupflow.config->telnet->hang_up());
		return;
	}
	const settings_t *v = &setupflow.telnet.values;
	settings_t *u = &setupflow.ui.values;
	keep(v, SETTINGS_PAGE_TELNET);
	settings_set_telnet_type(u, v->telnet_type);
	settings_set_telnet_host(u, v->telnet_host);
#if TELNETPANEL_SSH
	settings_set_ssh_user(u, v->ssh_user);
	settings_set_ssh_password(u, v->ssh_password);
#endif
	if (action == TELNETPANEL_DIAL) {
		way_out(setup_dial(&setupflow.ui));
	} else {
		leave_telnet(NULL);
	}
}

// ---- the Drives panel

static void drives_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	drivepanel_draw(&setupflow.drives, s, top, fg, bg, border);
}

static int drives_input(uint8_t c, uint32_t now_ms) {
	return drivepanel_input(&setupflow.drives, c, now_ms);
}

static int drives_tick(uint32_t now_ms) {
	return drivepanel_tick(&setupflow.drives, now_ms);
}

// A new disk being written holds up the main loop: the panel shown as it
// goes.
static void drives_show(const drivepanel_t *p) {
	(void)p;
	draw_now();
}

static void drives_run(int action) {
	if (action == DRIVEPANEL_CANCEL) {
		setupflow_main(NULL);
		return;
	}
	const drivepanel_progress_t progress = {.busy = setupflow.config->busy, .show = drives_show};
	setupflow.drives_changed |= drivepanel_run(&setupflow.drives, (drivepanel_action_t)action, &progress);
	setupflow.drives_restart |= setupflow.drives.restart;
	setupflow_draw();
}

// ---- the demo, alternating widths until a key. The
// terminal's screen is not kept (a copy would cost 13 KB of SRAM): it comes
// back cleared, at its width, as after DECCOLM, under SET-UP again.

#define DEMO_OVER 2 // its only action

static void demo_draw_screen(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	(void)s;
	(void)top;
	(void)fg;
	(void)bg;
	(void)border;
	setupflow.config->demo(setupflow.demo_cols, "any key: back to SET-UP");
}

static int demo_input(uint8_t c, uint32_t now_ms) {
	(void)c;
	(void)now_ms;
	return DEMO_OVER; // the rest of the key is dropped
}

static int demo_tick(uint32_t now_ms) {
	if ((int32_t)(now_ms - setupflow.demo_switch) < 0) {
		return 0;
	}
	setupflow.demo_switch = now_ms + SETUPFLOW_DEMO_MS;
	setupflow.demo_cols = setupflow.demo_cols == 80 ? 132 : 80;
	return SETUPFLOW_REDRAW;
}

static void demo_run(int action) {
	(void)action;
	give_chip_back();
	term_set_columns(setupflow.config->term, setupflow.cols); // clears; the status line follows
	cover();
}

static void open_demo(void) {
	screen_stash_drop(setupflow.config->stash, STASH_TAG); // saved again over the cleared screen
	setupflow.demo_cols = setupflow.config->screen->cols;
	setupflow.demo_switch = setupflow.config->now() + SETUPFLOW_DEMO_MS;
	show_panel(SETUPFLOW_DEMO);
	if (setupflow.config->settings->sound_level != 0) {
		play(TUNE_KOROBEINIKI);
	}
}

// ---- the set-up frame (bios.h), over every row but the status line. Its
// bytes wait in a queue for the main loop (setupflow_poll), where it runs:
// its saves write flash, its widgets touch the card.

// The firmware update's show (bios_board_t.update's, the widget draws).
void setupflow_show_firmware(const fwpanel_t *p) {
	(void)p;
	draw_now();
}

static void bios_show(void) {
	setupflow.config->show();
}

static void open_bios(const char *message) {
	const setupflow_config_t *c = setupflow.config;
	if (!c->bios) {
		return;
	}
	// The page's rows back first: the frame saves the screen as the
	// terminal has it.
	uncover();
	cover_rows(0, BIOS_ROWS);
	setupflow.bios_head = setupflow.bios_tail = 0;
	setupflow.panel = SETUPFLOW_BIOS;
	setupflow.work = 0;
	if (c->hardware_look) {
		c->hardware_look();
	}
	bios_board_info = c->bios_board ? *c->bios_board : (bios_board_t){0};
	bios_board_info.firmware = c->firmware ? c->firmware->running : NULL;
	bios_board_info.update = c->firmware;
	bios_board_info.show = bios_show;
	bios_board_info.hardware = c->hardware;
	bios_board_info.keyboards = c->keyboards;
	bios_board_info.stick = c->stick;
	const settings_colors_t colors = settings_colors(c->settings);
	bios_open(&setupflow_bios, c->bios, &(bios_host_t){.screen = c->screen, .fg = PALETTE_TEXT,
		.bg = PALETTE_BACKGROUND, .dim = PALETTE_DIM, .bar_fg = colors.status_fg, .bar_bg = colors.status_bg,
		.board = &bios_board_info});
	if (message) {
		bios_message(&setupflow_bios, message);
		bios_draw(&setupflow_bios);
	}
}

void setupflow_open_bios(const char *message) {
	if (!setupflow.active) {
		setupflow_open(false);
	}
	open_bios(message);
}

static void bios_draw_panel(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	(void)s;
	(void)top;
	(void)fg;
	(void)bg;
	(void)border;
	bios_draw(&setupflow_bios);
}

// Queued: the frame runs from the main loop.
static int bios_queue_input(uint8_t c, uint32_t now_ms) {
	(void)now_ms;
	if (setupflow.bios_head - setupflow.bios_tail < SETUPFLOW_BIOS_QUEUE) {
		setupflow.bios_queue[setupflow.bios_head++ % SETUPFLOW_BIOS_QUEUE] = c;
	}
	return 0;
}

// The frame closed, the rows back and the program's settings up to date: the
// width the settings give (Columns, the display mode, the terminal type)
// against the one they gave when SET-UP opened. Where it changed and differs
// from the width shown then, it is set, clearing the screen as DECCOLM does
// (from 640x480 back to 1024x600, 132 columns again); otherwise the width the
// host set stands.
static void bios_width(void) {
	const setupflow_config_t *c = setupflow.config;
	const settings_t *s = c->settings;
	term_set_max_columns(c->term, settings_display_only_80(s->display) ? 80 : 132);
	const unsigned cols = settings_columns(s);
	if (cols != settings_columns(&setupflow.ui.opened) && cols != setupflow.cols) {
		term_set_columns(c->term, cols);
	}
}

// What the frame's event asks for: closed (the machine reset or not), or
// the board restarted.
static void bios_event(bios_event_t e) {
	const setupflow_config_t *c = setupflow.config;
	switch (e) {
	case BIOS_EVENT_CLOSE:
	case BIOS_EVENT_RESET:
	case BIOS_EVENT_COLD_BOOT:
		leave(false, e != BIOS_EVENT_CLOSE);
		if (c->bios_closed) {
			c->bios_closed();
		}
		bios_width();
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

// Each main-loop pass: the bytes waiting, the time, the widgets' slow work.
static int bios_tick_panel(uint32_t now_ms) {
	while (setupflow.active && setupflow.panel == SETUPFLOW_BIOS && setupflow.bios_tail != setupflow.bios_head) {
		const uint8_t c = setupflow.bios_queue[setupflow.bios_tail++ % SETUPFLOW_BIOS_QUEUE];
		bios_event(bios_input(&setupflow_bios, c, now_ms));
	}
	if (setupflow.active && setupflow.panel == SETUPFLOW_BIOS) {
		bios_event(bios_tick(&setupflow_bios, now_ms));
	}
	if (setupflow.active && setupflow.panel == SETUPFLOW_BIOS) {
		bios_event(bios_poll(&setupflow_bios));
	}
	return 0;
}

static void bios_run(int action) {
	(void)action;
}

// ---- SET-UP's own page

static void main_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	setup_draw(&setupflow.ui, s, top, setupflow.config->title, fg, bg, border);
}

static int main_input(uint8_t c, uint32_t now_ms) {
	return setup_input(&setupflow.ui, c, now_ms);
}

static int main_tick(uint32_t now_ms) {
	return setup_tick(&setupflow.ui, now_ms);
}

// Left without saving: a network the Modem panel joined is not kept.
static void modem_unsaved(void) {
	if (setupflow.config->modem_unsaved) {
		setupflow.config->modem_unsaved();
	}
}

static void main_run(int action) {
	const setupflow_config_t *c = setupflow.config;
	const settings_t *v = &setupflow.ui.values;
	switch (action) {
	case SETUP_SAVE: {
		const bool dialing = setupflow.ui.leaving == SETUP_DIAL;
		if (save_and_leave() && dialing) {
			dial();
		}
		break;
	}
	case SETUP_DIAL:
		leave(false, false);
		dial();
		break;
	case SETUP_HOST:
		open_telnet(false, TELNETPANEL_HOST);
		break;
	case SETUP_CANCEL:
		leave(false, false);
		modem_unsaved();
		break;
	case SETUP_RESET:
		leave(false, true);
		modem_unsaved();
		break;
	case SETUP_DEMO:
		open_demo();
		break;
	case SETUP_BIOS:
		open_bios(NULL);
		break;
	case SETUP_PRINTER:
		printpanel_open(&setupflow.print, v);
		show_panel(SETUPFLOW_PRINTER);
		break;
	case SETUP_TELNET:
		open_telnet(false, TELNETPANEL_MODE);
		break;
	case SETUP_MODEM:
		if (c->modem) {
			c->modem_open(v);
			show_panel(SETUPFLOW_MODEM);
		}
		break;
	case SETUP_DRIVES:
		drivepanel_open(&setupflow.drives, setupflow.machine->drives);
		show_panel(SETUPFLOW_DRIVES);
		break;
	default:
		break;
	}
}

// ---- the panels, and the keys and passes for the open one

static const setupflow_panel_t panels[SETUPFLOW_PANELS] = {
	[SETUPFLOW_MAIN] = {SETUP_ROWS, ALL_LATER, main_draw, main_input, main_tick, main_run},
	[SETUPFLOW_PRINTER] = {PRINTPANEL_ROWS, 0, print_draw, print_input, print_tick, print_run},
	[SETUPFLOW_TELNET] = {TELNETPANEL_ROWS, ALL_LATER, telnet_draw, telnet_input, telnet_tick, telnet_run},
	[SETUPFLOW_DRIVES] = {DRIVEPANEL_ROWS, ALL_LATER & ~LATER(DRIVEPANEL_CANCEL), drives_draw, drives_input,
		drives_tick, drives_run},
	[SETUPFLOW_DEMO] = {0, ALL_LATER, demo_draw_screen, demo_input, demo_tick, demo_run},
	[SETUPFLOW_BIOS] = {0, 0, bios_draw_panel, bios_queue_input, bios_tick_panel, bios_run},
};

static const setupflow_panel_t *panel_of(setupflow_id_t id) {
	return id == SETUPFLOW_MODEM ? setupflow.config->modem : &panels[id];
}

void setupflow_feed(const uint8_t *data, size_t len) {
	const uint32_t now = setupflow.config->now();
	for (size_t i = 0; i < len && !setupflow.work && !setupflow.leave; ++i) {
		const setupflow_panel_t *p = open_panel(); // a key may have changed it
		const int action = p->input(data[i], now);
		if (action == SETUPFLOW_REDRAW) {
			setupflow_draw();
		} else if (action && p->later & LATER(action)) {
			setupflow.work = action;
		} else if (action) {
			p->run(action);
		}
	}
}

void setupflow_setup_key(void) {
	if (!setupflow.active) {
		setupflow.request = SETUPFLOW_OPEN;
	} else if (setupflow.panel == SETUPFLOW_DEMO) {
		setupflow.work = DEMO_OVER; // back to SET-UP, like any key
	} else {
		setupflow.leave = true;
	}
}

void setupflow_dial_key(void) {
	if (!setupflow.active) {
		setupflow.request = SETUPFLOW_DIAL;
	}
}

void setupflow_poll(void) {
	if (setupflow.request != SETUPFLOW_NO_REQUEST && !setupflow.active) {
		if (setupflow.request == SETUPFLOW_DIAL) {
			setupflow_open(false);
			open_telnet(true, TELNETPANEL_HOST);
		} else {
			setupflow_open(false);
		}
	}
	setupflow.request = SETUPFLOW_NO_REQUEST;
	if (!setupflow.active) {
		return;
	}
	tune_poll_end();
	if (setupflow.leave && setupflow.panel == SETUPFLOW_BIOS) {
		setupflow.leave = false;
		bios_event(bios_escape(&setupflow_bios)); // the SET-UP key: as Esc there
		return;
	}
	if (setupflow.leave) {
		setup_key_leaves();
		return;
	}
	const setupflow_panel_t *p = open_panel();
	int action = setupflow.work;
	setupflow.work = 0;
	if (!action) {
		action = p->tick(setupflow.config->now());
	}
	if (action == SETUPFLOW_REDRAW) {
		setupflow_draw();
	} else if (action) {
		p->run(action);
	}
}
