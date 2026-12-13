#include "setupflow.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ay8910.h"
#include "drives.h"
#include "palette.h"
#include "tune.h"

#define STASH_TAG 'S'
#define ASK_NO_KEY "No key came: back in the display mode before"

setupflow_t setupflow;

static_assert(VIDEOPANEL_ROWS <= SETUP_ROWS, "the Video panel fits SET-UP's rows");
static_assert(CLOCKPANEL_ROWS <= SETUP_ROWS, "the Clock panel fits SET-UP's rows");
static_assert(PRINTPANEL_ROWS <= SETUP_ROWS, "the Printer panel fits SET-UP's rows");
static_assert(TELNETPANEL_ROWS <= SETUP_ROWS, "the Telnet panel fits SET-UP's rows");
static_assert(DRIVEPANEL_ROWS <= SETUP_ROWS, "the Drives panel fits SET-UP's rows");
static_assert(FWPANEL_ROWS <= SETUP_ROWS, "the firmware panel fits SET-UP's rows");
static_assert(DISPLAYASK_TOP >= SETUPFLOW_TOP, "the display mode's question is over SET-UP's rows");

static_assert(SETUP_NONE == 0 && SETUP_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(VIDEOPANEL_NONE == 0 && VIDEOPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(CLOCKPANEL_NONE == 0 && CLOCKPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(PRINTPANEL_NONE == 0 && PRINTPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(TELNETPANEL_NONE == 0 && TELNETPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(DRIVEPANEL_NONE == 0 && DRIVEPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(FWPANEL_NONE == 0 && FWPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");
static_assert(DISPLAYASK_NONE == 0 && DISPLAYASK_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");

#define LATER(action) (1u << (action))
#define ALL_LATER 0xffffu
static_assert(SETUP_MODEM < 16 && DRIVEPANEL_FORMAT < 16, "the actions fit setupflow_panel_t's later");

static const setupflow_panel_t *panel_of(setupflow_id_t id);

static const setupflow_panel_t *open_panel(void) {
	return panel_of(setupflow.panel);
}

// What drawing it needs: the box in the status line's color of the edited
// settings, as setupflow_poll shows their palette.
static const settings_t *edited(void) {
	const setupflow_id_t panel = setupflow.panel == SETUPFLOW_ASK ? setupflow.ask_panel : setupflow.panel;
	return panel == SETUPFLOW_VIDEO ? &setupflow.video.values : &setupflow.ui.values;
}

void setupflow_draw(void) {
	const setupflow_panel_t *p = open_panel();
	screen_t *s = setupflow.config->screen;
	for (unsigned r = p->rows; p->rows && r < SETUP_ROWS; ++r) {
		screen_clear_line(s, SETUPFLOW_TOP + r - p->rows, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	p->draw(s, SETUPFLOW_TOP + SETUP_ROWS - p->rows, PALETTE_TEXT, PALETTE_BACKGROUND,
		settings_colors(edited()).status_bg);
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
	setupflow.ui.message = message;
	show_panel(SETUPFLOW_MAIN);
}

// The panel's choices into the edited settings: their page's one-byte
// fields. Whether any changed.
static bool keep(const settings_t *from, uint8_t page) {
	bool changed = false;
	for (unsigned f = 0; f < SETTINGS_FIELDS; ++f) {
		uint8_t *to = settings_field(&setupflow.ui.values, f), value = settings_value(from, f);
		if (settings_fields[f].page == page && *to != value) {
			*to = value;
			changed = true;
		}
	}
	return changed;
}

// ---- the sounds: the demo's tune, and the chime for a new Sound chip level
// or Stereo. The Z80 is stopped while SET-UP is open, so they borrow its
// chip, attached meanwhile in terminal mode, in the edited Stereo (the
// program's AY_STEREO_REG set aside); its registers are put back when the
// piece ends (the chime), the demo ends or SET-UP closes.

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

// The edited Colors and Palette seen, and the sound levels heard (in the
// Clock and sound panel while it is open): a new Bell at once, the chip's
// level on whatever it plays. Back from the panel without them: quietly.
static void preview(void) {
	const setupflow_config_t *c = setupflow.config;
	c->palette(edited());
	const bool in_panel = setupflow.panel == SETUPFLOW_CLOCK;
	const settings_t *v = in_panel ? &setupflow.clock.values : &setupflow.ui.values;
	if (v->bell != setupflow.bell_heard) {
		setupflow.bell_heard = v->bell;
		c->bell_level(v->bell);
		if (in_panel) {
			c->bell();
		}
	}
	if (v->sound_level != setupflow.sound_heard) {
		setupflow.sound_heard = v->sound_level;
		c->sound_level(v->sound_level);
		if (in_panel && v->sound_level != 0) {
			play(TUNE_CHIME); // heard at the new level
		}
	}
	if (v->sound_stereo != setupflow.stereo_heard) {
		setupflow.stereo_heard = v->sound_stereo;
		c->sound_stereo(v->sound_stereo);
		if (in_panel && v->sound_level != 0) {
			play(TUNE_CHIME); // on A: from the left in ABC and ACB
		}
	}
	if (chip_borrowed && !tune_poll(&tune, c->now())) {
		give_chip_back();
	}
}

// ---- the display mode, and the question whether to keep it

static void set_display(uint8_t display) {
	const setupflow_config_t *c = setupflow.config;
	const bool only_80 = settings_display_only_80(display);
	setupflow.display = setupflow.ui.display = display;
	c->set_display(display);
	term_set_max_columns(c->term, only_80 ? 80 : 132);
	term_show_columns(c->term, only_80 ? 80 : setupflow.cols);
}

// Before action of the open panel keeps or saves display: false if it is the
// mode in use. Else that mode is shown and the question asked, after which
// the action is run again, or not.
static bool ask_display(uint8_t display, int action) {
	if (display == setupflow.display) {
		return false;
	}
	setupflow.ask_previous = setupflow.display;
	setupflow.ask_panel = setupflow.panel;
	setupflow.ask_action = action;
	set_display(display);
	displayask_open(&setupflow.ask, settings_display_name(display), settings_display_name(setupflow.ask_previous),
		setupflow.config->now());
	displayask_poll(&setupflow.ask, false, setupflow.config->now()); // the seconds
	setupflow.ui.keys = (panel_keys_t){0};
	show_panel(SETUPFLOW_ASK);
	return true;
}

static void ask_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	(void)top;
	for (unsigned r = 0; r < SETUP_ROWS; ++r) {
		screen_clear_line(s, SETUPFLOW_TOP + r, fg, bg);
	}
	displayask_draw(&setupflow.ask, s, fg, bg, border);
}

// Any key, once it is whole: none of its bytes are left for the panel.
static int ask_input(uint8_t c, uint32_t now_ms) {
	return panel_keys_input(&setupflow.ui.keys, c, now_ms) == PANEL_KEY_NONE ? DISPLAYASK_NONE : DISPLAYASK_KEEP;
}

static int ask_tick(uint32_t now_ms) {
	return displayask_poll(&setupflow.ask, panel_keys_tick(&setupflow.ui.keys, now_ms), now_ms);
}

static void ask_run(int action) {
	const setupflow_id_t panel = setupflow.ask_panel;
	if (action == DISPLAYASK_KEEP) {
		setupflow.panel = panel;
		panel_of(panel)->run(setupflow.ask_action);
		return;
	}
	set_display(setupflow.ask_previous);
	if (panel == SETUPFLOW_VIDEO) {
		setupflow.video.values.display = setupflow.display;
		setupflow.video.rows.message = ASK_NO_KEY;
		show_panel(panel);
	} else {
		setupflow.ui.values.display = setupflow.display;
		setupflow_main(ASK_NO_KEY);
	}
}

// ---- opening and closing

// Save the rows under SET-UP and draw it there.
static void cover(void) {
	screen_t *s = setupflow.config->screen;
	screen_stash_push(setupflow.config->stash, s, STASH_TAG, SETUPFLOW_TOP, SETUP_ROWS);
	setupflow.saved_reverse = s->reverse_rows;
	screen_set_reverse_rows(s, s->reverse_rows & ~(((1u << SETUP_ROWS) - 1) << SETUPFLOW_TOP));
	s->cursor_visible = false;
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
	current.backspace = t->backspace_bs ? 0x08 : 0x7f;
	current.term_type = t->personality == TERM_ADM3A ? SETTINGS_TERM_ADM3A
		: t->vt100.vt52 ? SETTINGS_TERM_VT52 : SETTINGS_TERM_VT100;
	// Where something else makes it 80, the saved choice stands.
	if (!settings_field_fixed(&current, offsetof(settings_t, columns))) {
		current.columns = c->screen->cols;
	}
	// CP/M mode keeps LNM off (apply): the saved choice stands.
	if (!setupflow.machine) {
		current.newline = t->newline_mode;
	}
	setup_open(&setupflow.ui, &current);
	setupflow.display = current.display;
	setupflow.cols = c->screen->cols;
	setupflow.ui.machine_menu = setupflow.machine != NULL;
	setupflow.ui.no_rtscts = c->no_rtscts;
	setupflow.bell_heard = current.bell;
	setupflow.sound_heard = current.sound_level;
	setupflow.stereo_heard = current.sound_stereo;
	setupflow.active = true;
	setupflow.from_host = from_host;
	setupflow.leave = false;
	setupflow.drives_changed = setupflow.drives_restart = false;
	setupflow.saved_cursor = c->screen->cursor_visible;
	cover();
}

static void close_firmware(void) {
	if (setupflow.panel == SETUPFLOW_FIRMWARE) {
		fwpanel_close(&setupflow.fw, setupflow.config->firmware);
	}
}

// Close it: the rows put back; with apply, the edited settings in use from
// now, and the width if it differs (which clears the screen, as DECCOLM
// does); without, the saved display mode. menu: for the machine's menu.
static void leave(bool apply, bool menu) {
	const setupflow_config_t *c = setupflow.config;
	screen_t *s = c->screen;
	if (!apply && setupflow.display != c->settings->display) {
		set_display(c->settings->display);
	}
	if (!screen_stash_pop(c->stash, s, STASH_TAG, PALETTE_TEXT, PALETTE_BACKGROUND)) {
		for (unsigned r = 0; r < SETUP_ROWS; ++r) { // not saved: no room
			screen_clear_line(s, SETUPFLOW_TOP + r, PALETTE_TEXT, PALETTE_BACKGROUND);
		}
	}
	screen_set_reverse_rows(s, setupflow.saved_reverse);
	s->cursor_visible = setupflow.saved_cursor;
	close_firmware();
	give_chip_back(); // a chime still sounding
	setupflow.active = setupflow.leave = false;
	setupflow.panel = SETUPFLOW_MAIN;
	setupflow.work = 0;
	if (apply) {
		c->apply(&setupflow.ui.values);
		const unsigned cols = settings_columns(&setupflow.ui.values);
		if (cols != setupflow.cols) {
			term_set_columns(c->term, cols);
		}
	} else { // back from the preview
		c->palette(c->settings);
		c->bell_level(c->settings->bell);
		c->sound_level(c->settings->sound_level);
		c->sound_stereo(c->settings->sound_stereo);
	}
	if (setupflow.machine) {
		setupflow.machine->closed(menu, setupflow.drives_changed, setupflow.drives_restart);
	}
}

// Restart the board from power-on (boot logo, settings read again): say so,
// write back the drives' buffers.
static void restart(void) {
	setupflow_main("Restarting...");
	setupflow.config->show();
	if (setupflow.machine) {
		drives_flush();
	}
	setupflow.config->restart();
}

// Save the edited settings and leave, using them; or restart, where they
// need it. action: the open panel's, for after the question about a new
// Display. False if SET-UP is still open: that is asked first, the flash
// write failed (or the restart is under way, on the host).
static bool save_and_leave(int action) {
	const setupflow_config_t *c = setupflow.config;
	settings_t *v = &setupflow.ui.values;
	if (ask_display(v->display, action)) {
		return false;
	}
	// The erase holds core 0 for tens of ms: say so first.
	setupflow_main("Saving...");
	c->show();
	v->display_was = SETTINGS_DISPLAY_NONE;
	if (!c->store(v)) {
		setupflow_main("Saving to flash failed");
		return false;
	}
	if (v->mode != (setupflow.machine ? SETTINGS_MODE_CPM : SETTINGS_MODE_TERMINAL) // from a clean power-on
		|| v->port != setupflow.ui.saved_port) { // the WiFi modem, or not, from power-on (bd xir.17.3)
		restart();
		return false;
	}
	leave(true, false);
	return true;
}

// ---- the Video panel

static void video_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	videopanel_draw(&setupflow.video, s, top, fg, bg, border);
}

static int video_input(uint8_t c, uint32_t now_ms) {
	return videopanel_input(&setupflow.video, c, now_ms);
}

static int video_tick(uint32_t now_ms) {
	return videopanel_tick(&setupflow.video, now_ms);
}

static void video_run(int action) {
	const char *message = NULL;
	if (action == VIDEOPANEL_APPLY && ask_display(setupflow.video.values.display, action)) {
		return;
	}
	if (action == VIDEOPANEL_APPLY && videopanel_keep(&setupflow.video, &setupflow.ui.values)) {
		message = "Return here saves the video settings";
		// Where that Return saves: not on Display.
		setup_select(&setupflow.ui, offsetof(settings_t, mode));
	}
	setupflow_main(message);
}

// ---- the Clock and sound panel

static void clock_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	clockpanel_draw(&setupflow.clock, s, top, fg, bg, border);
}

static int clock_input(uint8_t c, uint32_t now_ms) {
	return clockpanel_input(&setupflow.clock, c, now_ms);
}

static int clock_tick(uint32_t now_ms) {
	return clockpanel_tick(&setupflow.clock, now_ms, setupflow.config->time());
}

static void clock_run(int action) {
	if (action == CLOCKPANEL_CANCEL) {
		setupflow_main(NULL);
		return;
	}
	uint32_t secs;
	const bool set = clockpanel_time(&setupflow.clock, &secs);
	if (set) {
		setupflow.config->set_time(secs);
	}
	const bool changed = keep(&setupflow.clock.values, SETTINGS_PAGE_CLOCK);
	setupflow_main(set && changed ? "Clock set; Return here saves the clock and sound settings"
		: set ? "Clock set"
		: changed ? "Return here saves the clock and sound settings"
		: NULL);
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
	bool changed = false;
	if (action == PRINTPANEL_APPLY) {
		const settings_t *v = &setupflow.print.values;
		changed = strcmp(v->printer_target, setupflow.ui.values.printer_target) != 0;
		changed |= keep(v, SETTINGS_PAGE_PRINTER);
		settings_set_target(&setupflow.ui.values, v->printer_target);
	}
	setupflow_main(changed ? "Return here saves the printer settings" : NULL);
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

// direct: straight from the terminal, at the host (why: what went wrong
// there), and back to it.
static void open_telnet(bool direct, const char *why) {
	if (!setupflow.active) {
		setupflow_open(false);
	}
	telnetpanel_open(&setupflow.telnet, &setupflow.ui.values,
		setupflow.config->telnet->call() ? TELNETPANEL_CALL : direct ? TELNETPANEL_HOST : TELNETPANEL_MODE);
	setupflow.telnet.message = why;
	setupflow.telnet_direct = direct;
	show_panel(SETUPFLOW_TELNET);
}

// Back from it, to SET-UP's page or the terminal.
static void leave_telnet(const char *message) {
	if (setupflow.telnet_direct) {
		leave(false, false);
	} else {
		setupflow_main(message);
	}
}

// Its choices go into SET-UP's edited settings; Dial saves them (as SET-UP's
// Return does, with any other changes made there) and leaves SET-UP to show
// the call. Opened directly, Return saves too.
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
	bool changed = strcmp(v->telnet_type, u->telnet_type) != 0 || strcmp(v->telnet_host, u->telnet_host) != 0;
	changed |= keep(v, SETTINGS_PAGE_TELNET);
	settings_set_telnet_type(u, v->telnet_type);
	settings_set_telnet_host(u, v->telnet_host);
#if TELNETPANEL_SSH
	changed |= strcmp(v->ssh_user, u->ssh_user) != 0 || strcmp(v->ssh_password, u->ssh_password) != 0;
	settings_set_ssh_user(u, v->ssh_user);
	settings_set_ssh_password(u, v->ssh_password);
#endif
	if (action != TELNETPANEL_DIAL && !setupflow.telnet_direct) {
		setupflow_main(changed ? "Return here saves the telnet settings" : NULL);
		return;
	}
	if (save_and_leave(action) && action == TELNETPANEL_DIAL) {
		const char *why = setupflow.config->telnet->dial(setupflow.config->settings->telnet_host);
		if (why) {
			open_telnet(true, why); // back at the host
		}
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

// ---- the firmware update

static void fw_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	fwpanel_draw(&setupflow.fw, s, top, fg, bg, border);
}

static int fw_input(uint8_t c, uint32_t now_ms) {
	(void)now_ms;
	return fwpanel_input(&setupflow.fw, c);
}

static int fw_tick(uint32_t now_ms) {
	(void)now_ms;
	return FWPANEL_NONE;
}

// The long steps hold up the main loop. The commit leaves the screen as this
// last drew it: core 1 keeps showing it from RAM while the flash is
// rewritten.
void setupflow_show_firmware(const fwpanel_t *p) {
	(void)p;
	draw_now();
}

static void fw_run(int action) {
	if (action == FWPANEL_CANCEL) {
		close_firmware();
		setupflow_main(NULL);
		return;
	}
	fwpanel_run(&setupflow.fw, setupflow.config->firmware); // staging ends in the restart
	setupflow_draw();
}

// ---- the demo, in the edited palette, alternating widths until a key. The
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
	if (setupflow.ui.values.sound_level != 0) {
		play(TUNE_KOROBEINIKI);
	}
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

static void main_run(int action) {
	const setupflow_config_t *c = setupflow.config;
	const settings_t *v = &setupflow.ui.values;
	switch (action) {
	case SETUP_SAVE:
		save_and_leave(action);
		break;
	case SETUP_CANCEL:
		leave(false, false);
		break;
	case SETUP_MACHINE:
		leave(false, true);
		break;
	case SETUP_REBOOT:
		restart(); // the last resort when the terminal is stuck
		break;
	case SETUP_DEMO:
		open_demo();
		break;
	case SETUP_VIDEO:
		videopanel_open(&setupflow.video, v, setupflow.display);
		show_panel(SETUPFLOW_VIDEO);
		break;
	case SETUP_CLOCK:
		clockpanel_open(&setupflow.clock, v, c->time(), c->time_kept(), c->has_dac);
		show_panel(SETUPFLOW_CLOCK);
		break;
	case SETUP_PRINTER:
		printpanel_open(&setupflow.print, v);
		show_panel(SETUPFLOW_PRINTER);
		break;
	case SETUP_TELNET:
		open_telnet(false, NULL);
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
	case SETUP_FIRMWARE:
		fwpanel_open(&setupflow.fw);
		show_panel(SETUPFLOW_FIRMWARE);
		setupflow.work = FWPANEL_WORK; // the search
		break;
	default:
		break;
	}
}

// ---- the panels, and the keys and passes for the open one

static const setupflow_panel_t panels[SETUPFLOW_PANELS] = {
	[SETUPFLOW_MAIN] = {SETUP_ROWS, ALL_LATER, main_draw, main_input, main_tick, main_run},
	[SETUPFLOW_VIDEO] = {VIDEOPANEL_ROWS, LATER(VIDEOPANEL_APPLY), video_draw, video_input, video_tick, video_run},
	[SETUPFLOW_CLOCK] = {CLOCKPANEL_ROWS, LATER(CLOCKPANEL_APPLY), clock_draw, clock_input, clock_tick, clock_run},
	[SETUPFLOW_PRINTER] = {PRINTPANEL_ROWS, 0, print_draw, print_input, print_tick, print_run},
	[SETUPFLOW_TELNET] = {TELNETPANEL_ROWS, ALL_LATER, telnet_draw, telnet_input, telnet_tick, telnet_run},
	[SETUPFLOW_DRIVES] = {DRIVEPANEL_ROWS, ALL_LATER & ~LATER(DRIVEPANEL_CANCEL), drives_draw, drives_input,
		drives_tick, drives_run},
	[SETUPFLOW_FIRMWARE] = {FWPANEL_ROWS, ALL_LATER, fw_draw, fw_input, fw_tick, fw_run},
	[SETUPFLOW_DEMO] = {0, ALL_LATER, demo_draw_screen, demo_input, demo_tick, demo_run},
	[SETUPFLOW_ASK] = {0, ALL_LATER, ask_draw, ask_input, ask_tick, ask_run},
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
	} else if (setupflow.panel == SETUPFLOW_ASK) {
		setupflow.work = DISPLAYASK_KEEP; // likewise
	} else {
		setupflow.leave = true;
	}
}

void setupflow_dial_key(void) {
	if (!setupflow.active) {
		setupflow.request = SETUPFLOW_DIAL;
	} else if (setupflow.panel == SETUPFLOW_ASK) {
		setupflow.work = DISPLAYASK_KEEP;
	}
}

void setupflow_poll(void) {
	if (setupflow.request != SETUPFLOW_NO_REQUEST && !setupflow.active) {
		if (setupflow.request == SETUPFLOW_DIAL) {
			open_telnet(true, NULL);
		} else {
			setupflow_open(false);
		}
	}
	setupflow.request = SETUPFLOW_NO_REQUEST;
	if (!setupflow.active) {
		return;
	}
	preview();
	if (setupflow.leave) {
		leave(false, false);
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
