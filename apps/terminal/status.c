// The status line, row 24 (terminal.h), the platform's (statusline.h) with
// these fields: the terminal's (type, width, line settings, keyboard, stick,
// echo), CP/M mode's (drive letters lit while accessed, the stick, the Z80's
// speed) or the debug choices' (timing, the USB host's events, the serial
// line's counts and the last key); blank when hidden. The first two end in the
// clock once the time is real.

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "audio.h"
#include "bell.h"
#include "datetime.h"
#include "keyname.h"
#include "palette.h"
#include "rtc.h"
#include "serial.h"
#include "statusfields.h"
#include "term_build.h"
#include "terminal.h"
#include "usbkbd.h"
#include "video.h"

// Set-up's demo has the whole screen, the status line too.
static bool demo_shown(void) {
	return setupflow.active && setupflow.panel == SETUPFLOW_DEMO;
}

bool status_shown(void) {
	return settings.status_line != 0;
}

// The clock (bd 1ls.6.3), as the Status line clock, Seconds and Date settings
// choose (set-up's Clock & Sound tab, bd 1ls.6.5): shown once the time is real
// (the RTC's, or set since start-up), the colons on for the first half of each
// second, in step with the RTC's 1 Hz output while it ticks.
#define CLOCK_COLON_US 500000u

static unsigned clock_text(char text[DATETIME_CLOCK_MAX + 1]) {
	text[0] = '\0';
	if (!rtc_valid() || settings.clock == SETTINGS_CLOCK_OFF || debug_status_on()) {
		return 0;
	}
	const datetime_clock_t format = {settings.clock == SETTINGS_CLOCK_12H, settings.clock_seconds != 0,
		settings.clock_date};
	return datetime_clock_text(text, rtc_now(), rtc_fraction_us() < CLOCK_COLON_US, &format);
}

// The flow control field (bd xir.3): "RTS/CTS" or "XON/XOFF", its left
// name lit while the terminal holds the host off (RTS down, or XOFF sent),
// its right name while the host holds the terminal (CTS down, or the
// host's XOFF). A hold lights its name at least FLOW_LIGHT_MS, so a short
// one (a CTS change between two polls) still shows.
#define FLOW_LIGHT_MS 250
#define FLOW_LEFT 1u
#define FLOW_RIGHT 2u

static struct {
	unsigned lit;                       // FLOW_LEFT, FLOW_RIGHT
	uint32_t holding_count, held_count; // serial_flow_state's at the last poll
	uint32_t left_until, right_until;   // lit until (ms since boot)
} flow_light;

static unsigned flow_lights(uint32_t now) {
	serial_flow_state_t s = serial_flow_state();
	if (s.holding || s.holding_count != flow_light.holding_count) {
		flow_light.left_until = now + FLOW_LIGHT_MS;
	}
	if (s.held || s.held_count != flow_light.held_count) {
		flow_light.right_until = now + FLOW_LIGHT_MS;
	}
	flow_light.holding_count = s.holding_count;
	flow_light.held_count = s.held_count;
	flow_light.lit = ((int32_t)(flow_light.left_until - now) > 0 ? FLOW_LEFT : 0u) |
		((int32_t)(flow_light.right_until - now) > 0 ? FLOW_RIGHT : 0u);
	return flow_light.lit;
}

// before, then the flow control's names; nothing for no flow control.
static void put_flow(const char *before) {
	const serial_flow_t f = serial_flow();
	if (f != SERIAL_FLOW_RTSCTS && f != SERIAL_FLOW_XONXOFF) {
		return;
	}
	statusline_put(before, false);
	statusline_put(f == SERIAL_FLOW_RTSCTS ? "RTS" : "XON", flow_light.lit & FLOW_LEFT);
	statusline_put("/", false);
	statusline_put(f == SERIAL_FLOW_RTSCTS ? "CTS" : "XOFF", flow_light.lit & FLOW_RIGHT);
}

// The WiFi modem once started (bd xir.17.6): "wifi" on a network, lit
// while the modem has a connection open (DCD); "no wifi" without one;
// "modem?" when it did not answer. NULL for the serial line, and while it
// starts (the notice at the line's start says more).
static const char *wifi_label(uint8_t status) {
	switch (status) {
	case MODEM_STATUS_WIFI:
		return "wifi";
	case MODEM_STATUS_NO_WIFI:
		return "no wifi";
	case MODEM_STATUS_FAILED:
		return "modem?";
	default:
		return NULL;
	}
}

// The Status line setting's debug choice: core 1's timing and core 0's
// main-loop time, refreshed every STATUS_INTERVAL_MS in both modes.
static struct {
	char text[SCREEN_MAX_COLS + 1]; // as last drawn: redrawn as is between refreshes
	uint32_t last_ms, frames, late;  // at the last refresh
	uint32_t line_peak;              // compose cycles, since the debug line came on
	uint32_t render_peak_us;         // likewise
	uint32_t pass_start_us, pass_max_us, pass_peak_us; // main-loop passes
	uint32_t audio_us;               // audio_busy_us at the last refresh
} debug_status;

bool debug_status_on(void) {
	return settings.status_line == SETTINGS_STATUS_DEBUG || settings.status_line == SETTINGS_STATUS_DEBUG_USB ||
		settings.status_line == SETTINGS_STATUS_DEBUG_SERIAL;
}

// debug serial (bd xir.4): is this terminal ever the bottleneck? The
// rates over the last whole second; the rest since the line came on.
static struct {
	uint32_t rate_ms;            // the last rate's end
	serial_stats_t rate_at;      // the counts then
	unsigned rx_rate, tx_rate;   // bytes a second
	uint32_t peak;               // the receive buffer's fullest since on
	serial_stats_t base;         // the counts when the line came on
	serial_flow_state_t flow_base;
} debug_serial;

// " rx R/s tx T/s|buf N/P/M|hold H/O|ovr V err E drop D/X|key K": bytes a
// second each way; the receive buffer now / fullest this refresh / since
// on (of 2048: the terminal holds the host at 1984); holds the terminal
// started / the host's (CTS changes, either way, or XOFFs); UART
// overruns, framing/parity/break errors, bytes lost to a full receive
// buffer / transmit queue; the last key sent (only here, not on the
// normal line, where it showed passwords as they were typed). Fits 80
// columns.
static void debug_serial_text(char *t, size_t size, uint32_t now, bool restart) {
	serial_stats_t st = serial_stats();
	serial_flow_state_t fl = serial_flow_state();
	if (restart) {
		debug_serial.base = debug_serial.rate_at = st;
		debug_serial.flow_base = fl;
		debug_serial.rate_ms = now;
		debug_serial.rx_rate = debug_serial.tx_rate = 0;
		debug_serial.peak = 0;
	}
	uint32_t ms = now - debug_serial.rate_ms;
	if (ms >= 1000) {
		debug_serial.rx_rate = (unsigned)((uint64_t)(st.received - debug_serial.rate_at.received) * 1000 / ms);
		debug_serial.tx_rate = (unsigned)((uint64_t)(st.sent - debug_serial.rate_at.sent) * 1000 / ms);
		debug_serial.rate_at = st;
		debug_serial.rate_ms = now;
	}
	if (st.rx_peak > debug_serial.peak) {
		debug_serial.peak = st.rx_peak;
	}
	serial_reset_rx_peak();
	int n = snprintf(t, size, " rx %u/s tx %u/s|buf %lu/%lu/%lu|hold %lu/%lu|ovr %lu err %lu drop %lu/%lu",
		debug_serial.rx_rate, debug_serial.tx_rate, (unsigned long)st.rx_level, (unsigned long)st.rx_peak,
		(unsigned long)debug_serial.peak, (unsigned long)(fl.holding_count - debug_serial.flow_base.holding_count),
		(unsigned long)(fl.held_count - debug_serial.flow_base.held_count),
		(unsigned long)(st.overruns - debug_serial.base.overruns),
		(unsigned long)(st.errors - debug_serial.base.errors),
		(unsigned long)(st.dropped - debug_serial.base.dropped),
		(unsigned long)(st.tx_dropped - debug_serial.base.tx_dropped));
	if (last_key.count && n > 0 && (size_t)n < size) {
		char name[24];
		keyname(last_key.data, last_key.len, name, sizeof name);
		snprintf(t + n, size - (size_t)n, "|key %s", name);
	}
}

// The main loop starts.
void debug_status_start(void) {
	debug_status.pass_start_us = time_us_32();
}

// One main-loop pass ends and the next starts.
void debug_status_pass(void) {
	uint32_t now = time_us_32(), us = now - debug_status.pass_start_us;
	debug_status.pass_start_us = now;
	if (us > debug_status.pass_max_us) {
		debug_status.pass_max_us = us;
	}
}

static unsigned percent(uint32_t part, uint32_t whole) {
	return whole ? (unsigned)((part * 100 + whole / 2) / whole) : 0;
}

// " late T+N|line C/P%|Ffps|loop M/Qms|render R/Sus|Z MHz|snd A%": late
// lines in all (+ since the last refresh); the longest scanline compose as
// a share of a line's time, this refresh / the peak; frames a second; the
// longest main-loop pass and the longest line render on core 0 (core 1 can
// show that line half drawn meanwhile), now / peak; in CP/M mode the Z80's
// speed; with a DAC, core 0's time in the audio engine's interrupt since
// the last refresh (bd 1ls.18.8). Tight: it fits 80 columns.
static void debug_status_refresh(void) {
	uint32_t now = to_ms_since_boot(get_absolute_time());
	video_stats_t st = video_stats();
	uint32_t ms = now - debug_status.last_ms;
	bool restart = ms > 4 * STATUS_INTERVAL_MS;
	if (restart) {
		// Just turned on (or the first time): the peaks start again.
		debug_status.line_peak = debug_status.pass_peak_us = debug_status.render_peak_us = 0;
		ms = 0;
	}
	if (st.max_line_cycles > debug_status.line_peak) {
		debug_status.line_peak = st.max_line_cycles;
	}
	uint32_t pass_us = debug_status.pass_max_us;
	debug_status.pass_max_us = 0;
	if (pass_us > debug_status.pass_peak_us) {
		debug_status.pass_peak_us = pass_us;
	}
	if (st.max_render_us > debug_status.render_peak_us) {
		debug_status.render_peak_us = st.max_render_us;
	}
	unsigned fps = ms ? (unsigned)(((st.frames - debug_status.frames) * 1000 + ms / 2) / ms) : 0;
	char *t = debug_status.text;
	size_t size = sizeof debug_status.text;
	int n = snprintf(t, size, " late %lu+%lu|line %u/%u%%|%ufps|loop %lu/%lums|render %lu/%luus",
		(unsigned long)st.late, (unsigned long)(ms ? st.late - debug_status.late : 0),
		percent(st.max_line_cycles, st.cycles_budget), percent(debug_status.line_peak, st.cycles_budget), fps,
		(unsigned long)((pass_us + 500) / 1000), (unsigned long)((debug_status.pass_peak_us + 500) / 1000),
		(unsigned long)st.max_render_us, (unsigned long)debug_status.render_peak_us);
	if (cpm.on && cpm.running && n > 0 && (size_t)n < size) {
		n += snprintf(t + n, size - (size_t)n, "|%lu.%02luMHz", (unsigned long)(cpm.khz / 1000),
			(unsigned long)(cpm.khz % 1000 / 10));
	}
	uint32_t audio_us = audio_busy_us();
	if (bell_present() && ms && n > 0 && (size_t)n < size) {
		uint32_t per_mille = (audio_us - debug_status.audio_us) / ms; // us a ms
		snprintf(t + n, size - (size_t)n, "|snd %lu.%lu%%", (unsigned long)(per_mille / 10),
			(unsigned long)(per_mille % 10));
	}
	debug_status.audio_us = audio_us;
	debug_status.last_ms = now;
	debug_status.frames = st.frames;
	debug_status.late = st.late;
	// debug usb: the USB host's last events instead, after the time, which
	// stops if the main loop (keyboard, USB, CP/M) does.
	if (settings.status_line == SETTINGS_STATUS_DEBUG_USB) {
		n = snprintf(t, size, " %lus | usb:", (unsigned long)(now / 1000));
		if (n > 0 && (size_t)n < size) {
			usbkbd_log_text(t + n, size - (size_t)n);
		}
	} else if (settings.status_line == SETTINGS_STATUS_DEBUG_SERIAL) {
		debug_serial_text(t, size, now, restart);
	}
}

static void field_debug(void) {
	statusline_put(debug_status.text + 1, false); // its space is the line's own
}

// The WiFi modem starting (bd xir.17.2), first: the terminal is not hung.
static void field_modem(void) {
	const char *notice = modem_glue_notice();
	statusline_put(notice ? notice : "", false);
}

static void field_keyboard(void) {
	statusline_put(usbkbd_count() ? "kbd" : "", false);
}

static void field_build(void) {
	statusline_put(TERM_BUILD_ID, false);
}

// ---- CP/M mode

static void field_cpm(void) {
	statusline_put("CP/M", false);
}

// The printer (bd wt6.6): PRN, lit while a job runs, PRN! after one failed.
static void field_printer(void) {
	const printer_status_t prn = printer_status();
	if (prn != PRINTER_STATUS_OFF) {
		statusline_put("PRN", prn == PRINTER_STATUS_BUSY);
		statusline_put(prn == PRINTER_STATUS_FAILED ? "!" : "", false);
	}
}

static void field_speed(void) {
	char text[20] = "stopped";
	if (cpm.running) {
		snprintf(text, sizeof text, "%lu.%02lu MHz", (unsigned long)(cpm.khz / 1000),
			(unsigned long)(cpm.khz % 1000 / 10));
	} else if (cpmboot_shown()) {
		snprintf(text, sizeof text, "start");
	}
	statusline_put(text, false);
}

// The WiFi modem, then the flow control on its line, "wifi RTS/CTS": the
// Z80's SIO2 and the printer use it.
static void field_cpm_line(void) {
	const char *wifi = wifi_label((uint8_t)modem_glue_status());
	statusline_put(wifi ? wifi : "", modem_glue_carrier());
	put_flow(wifi ? " " : "");
}

// ---- terminal mode

static void field_type(void) {
	char text[20];
	snprintf(text, sizeof text, "%s %ux24",
		term.personality == TERM_ADM3A ? "ADM-3A" : term.vt100.vt52 ? "VT52" : "VT100", screen.cols);
	statusline_put(text, false);
}

// The baud rate and framing; the WiFi modem's line is fixed (921600 8N1), so
// its state in their place. Then the flow control: "8N1 RTS/CTS".
static void field_line(void) {
	const char *wifi = wifi_label((uint8_t)modem_glue_status());
	if (wifi) {
		statusline_put(wifi, modem_glue_carrier());
	} else {
		unsigned data_bits, stop_bits;
		char parity, text[24];
		settings_framing(&settings, &data_bits, &parity, &stop_bits);
		snprintf(text, sizeof text, "%u %u%c%u", serial_baud(), data_bits, parity, stop_bits);
		statusline_put(text, false);
	}
	put_flow(" ");
}

// Telnet (bd xir.10): "telnet" while on or auto, lit once the server
// negotiated; "ssh" in an SSH call, lit while the modem's carrier is up
// (bd xir.17.12); "hangup" during a hang-up's +++ and ATH.
static void field_telnet(void) {
	const telnet_status_t t = telnet_glue_status();
	if (t == TELNET_STATUS_HANGUP) {
		statusline_put("hangup", false);
	} else if (t == TELNET_STATUS_SSH) {
		statusline_put("ssh", modem_glue_carrier());
	} else if (t != TELNET_STATUS_OFF) {
		statusline_put("telnet", t == TELNET_STATUS_ACTIVE);
	}
}

static void field_echo(void) {
	statusline_put(settings.local_echo && !telnet_glue_connected() ? "echo" : "", false);
}

// ---- the line

static statusline_field_t *const *fields(void) {
	static statusline_field_t *const hidden[] = {NULL};
	static statusline_field_t *const debug[] = {field_debug, NULL};
	static statusline_field_t *const cpm_mode[] = {field_modem, field_cpm, statusline_drives, statusline_usb,
		field_printer, field_speed, field_cpm_line, field_keyboard, field_build, NULL};
	static statusline_field_t *const terminal_mode[] = {field_modem, field_type, field_build, field_line,
		field_telnet, field_keyboard, statusline_usb, field_echo, NULL};
	if (demo_shown()) {
		return NULL; // it has the row; DECCOLM after it redraws
	}
	return !status_shown() ? hidden : debug_status_on() ? debug : cpm.on ? cpm_mode : terminal_mode;
}

// Hidden, the row is left blank (the text area stays 24 rows).
static void line_colors(uint8_t *fg, uint8_t *bg) {
	*fg = status_shown() ? colors.status_fg : PALETTE_TEXT;
	*bg = status_shown() ? colors.status_bg : PALETTE_BACKGROUND;
}

static void measure(uint32_t now) {
	static uint32_t next_speed_ms;
	if (cpm.on && (int32_t)(now - next_speed_ms) >= 0) {
		next_speed_ms = now + 1000;
		cpm.khz = machine_speed_khz();
	}
	if (debug_status_on()) {
		debug_status_refresh();
	}
}

// What shows at once, not at the next refresh.
static uint32_t lights(uint32_t now) {
	return flow_lights(now) | (uint32_t)printer_status() << 4 | (uint32_t)telnet_glue_status() << 8 |
		(uint32_t)modem_glue_carrier() << 12;
}

void status_start(void) {
	static const statusline_config_t config = {
		.screen = &screen, .row = STATUS_ROW, .between = " | ", .refresh_ms = STATUS_INTERVAL_MS,
		.fields = fields, .measure = measure, .lights = lights, .colors = line_colors, .clock = clock_text,
		.usb = system_status_usb,
	};
	statusline_init(&config);
}
