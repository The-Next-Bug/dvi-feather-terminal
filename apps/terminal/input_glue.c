// Keys from the USB keyboard (terminal.h): usbkbd.c hands key events to
// key_event from inside the USB stack, and vtkeys.c turns them into the
// bytes a VT100 sends, with the modes keyboard_poll keeps. The bytes go to
// the host, set-up or the Z80 machine's queue.

#include <string.h>

#include "pico/stdlib.h"

#include "serial.h"
#include "system.h"
#include "terminal.h"
#include "usbkbd.h"
#include "vtkeys.h"

last_key_t last_key;

static vtkeys_t vtkeys;
// The terminal modes that change what keys send (keyboard_poll), for the
// events of every USB stack run until the next.
static vtkeys_modes_t modes;

// A key while the screen is blanked only wakes it (it is dropped, not
// typed blind); any other key restarts the blanking delay.
static bool key_wakes(void) {
	return term_started && system_wake();
}

// Keystrokes go to the host like replies, through the TX queue (or to
// set-up while it is open). With local echo they are shown too.
static void send_key(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	key_pressed = true;
	if (key_wakes()) {
		return;
	}
	if (setupflow.active) {
		setup_feed(data, len);
		return;
	}
	if (cpm.on) {
		for (size_t i = 0; i < len && cpm.key_head - cpm.key_tail < CPM_KEY_QUEUE; ++i) {
			cpm.keys[cpm.key_head++ % CPM_KEY_QUEUE] = data[i];
		}
	} else {
		telnet_glue_send(data, len); // 0xFF doubled during telnet
	}
	last_key.len = (uint8_t)(len < sizeof last_key.data ? len : sizeof last_key.data);
	memcpy(last_key.data, data, last_key.len);
	++last_key.count;
	// Local echo, but not while a connection is open: the far end echoes.
	if (term_started && settings.local_echo && !cpm.on && !telnet_glue_connected()) {
		term_write(&term, data, len);
	}
}

// The SET-UP key opens set-up, or is its Escape (asking, with changes).
static void setup_key(void *ctx) {
	(void)ctx;
	key_pressed = true;
	if (!term_started || key_wakes()) {
		return;
	}
	setupflow_setup_key();
}

// F11 in CP/M mode: the Z80 machine's reset button (cpm_step acts on it);
// nothing while set-up is open.
void reset_key(void *ctx) {
	(void)ctx;
	key_pressed = true;
	if (!term_started || key_wakes()) {
		return;
	}
	if (!setupflow.active) {
		cpm.reset_requested = true;
	}
}

// F11 in terminal mode: the call window, to dial (the main loop opens it;
// this runs inside the USB stack).
void dial_key(void *ctx) {
	(void)ctx;
	key_pressed = true;
	if (term_started && !key_wakes()) {
		setupflow_dial_key();
	}
}

static void key_event(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (vtkeys_key(&vtkeys, ev, &modes)) {
		usbkbd_set_leds(vtkeys_leds(&vtkeys));
	}
}

void keys_init(void) {
	vtkeys_init(&vtkeys, send_key, NULL);
	vtkeys_set_setup_key(&vtkeys, setup_key);
	usbkbd_init(key_event, NULL);
	usbkbd_set_leds(vtkeys_leds(&vtkeys));
}

// No key held any more, as far as repeating goes.
void keys_release(void) {
	vtkeys.repeat_key = 0;
}

void keys_set_reset_key(void (*reset)(void *ctx)) {
	vtkeys_set_reset_key(&vtkeys, reset);
}

// The terminal modes that change what keys send (none before it starts).
// SET-UP and the CP/M start screen read keys as a VT100 in ANSI mode sends them
// (ESC [ A ...), whatever the host has set: only the host's program gets
// its own modes.
void keyboard_poll(void) {
	crash_heartbeat(); // every loop core 0 waits in comes here
	modes = (vtkeys_modes_t){.backspace_bs = settings.backspace == 0x08};
	if (term_started) {
		modes.newline_mode = term.newline_mode;
		modes.backspace_bs = term.backspace_bs;
		if (setupflow.active || (cpm.on && !cpm.running)) {
			// VT100 keys for set-up or the start screen; Shift+Tab the
			// set-up frame's previous tab
			modes.backtab = setupflow.active;
		} else if (term.personality == TERM_ADM3A) {
			modes.adm3a = true;
		} else {
			modes.cursor_keys_app = term.vt100.cursor_keys_app;
			modes.keypad_app = term.vt100.keypad_app;
			modes.vt52 = term.vt100.vt52;
		}
	}
	usbkbd_poll();
	if (vtkeys.repeat_key) { // vtkeys.c is in flash: only while a key repeats
		vtkeys_tick(&vtkeys, &modes, to_ms_since_boot(get_absolute_time()));
	}
}
