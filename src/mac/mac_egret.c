// Egret, the LC's microcontroller: the ADB, the clock and the parameter RAM,
// over VIA1's shift register (mac.h). Not its 68HC05 with Apple's program,
// but its side of the packets, as the LC's ROM expects them; the wiring is
// from MAME's egret.cpp (R. Belmont, BSD-3-Clause).
//
// Three lines go with the shift register: SYS_SESSION and VIA_FULL from the
// Mac, high when on, and Egret's XCVR_SESSION, low when on. A packet from the
// Mac: SYS_SESSION on, then for each byte VIA_FULL on, Egret takes the byte
// (the VIA's shift interrupt), VIA_FULL off; SYS_SESSION off ends it. One to
// the Mac: XCVR_SESSION on and a byte that only gets attention; the Mac puts
// SYS_SESSION on, and each byte comes, the next one once the Mac has had
// VIA_FULL on and off. XCVR_SESSION goes off with the last byte.

#include <string.h>

#include "mac_adb.h"
#include "mac_internal.h"

#define BYTE_NS 120000u    // a byte's shift
#define REPLY_NS 400000u   // from a packet's end to its answer
#define POLL_NS 11000000u  // the ADB's polling
#define SECOND_NS 1000000000u
#define MAC_EPOCH 2335219200u // from 1904 to datetime.h's 31.12.1977, seconds

enum { TYPE_ADB = 0, TYPE_EGRET = 1, TYPE_ERROR = 2, TYPE_TICK = 3 };
#define FLAG_POLLED 0x40u  // an ADB packet nobody asked for
#define FLAG_TIMEOUT 0x02u // no device answered

enum {
	CMD_POLL_ADB = 0x01,
	CMD_READ_MEMORY = 0x02,
	CMD_READ_TIME = 0x03,
	CMD_READ_PRAM = 0x07,
	CMD_WRITE_MEMORY = 0x08,
	CMD_WRITE_TIME = 0x09,
	CMD_POWER_OFF = 0x0a,
	CMD_WRITE_PRAM = 0x0c,
	CMD_RESET = 0x11,
	CMD_TICKS = 0x1b,
};

static enum { IDLE, TAKING, ATTENTION, SENDING, SENT } state;
static bool sys_session, via_full, xcvr;
static uint8_t in[300], out[16];
static unsigned in_n, out_n, out_at;
static const uint8_t *tail; // after out: memory, read for as long as the Mac likes
static unsigned tail_at;
static bool reply_due;
static uint8_t kept[sizeof out]; // to be said again
static unsigned kept_n;
static bool polls, ticks_on, tick_due;
static uint32_t clock_base; // seconds since 1904 less the machine's time
static runner_event_t shift_event, poll_event, second_event;

static uint32_t seconds(void) {
	return clock_base + (uint32_t)(mac_now() / SECOND_NS);
}

static bool more(void) {
	return out_at < out_n || tail;
}

// ---- packets

static void answer(uint8_t type, uint8_t flags, uint8_t command) {
	out[0] = type;
	out[1] = flags;
	out[2] = command;
	out_n = 3;
	out_at = 0;
	tail = NULL;
	reply_due = true;
}

static void egret_command(void) {
	const uint8_t command = in[1];
	const unsigned at = in_n > 3 ? in[2] << 8 | in[3] : 0;
	answer(TYPE_EGRET, 0, command);
	switch (command) {
	case CMD_POLL_ADB:
		polls = in_n > 2 && in[2];
		break;
	case CMD_READ_MEMORY: // the PRAM is at 100h of its memory
	case CMD_READ_PRAM:
		tail = mac_config->pram;
		tail_at = at;
		break;
	case CMD_WRITE_MEMORY:
	case CMD_WRITE_PRAM:
		for (unsigned i = 4; i < in_n; ++i) {
			mac_config->pram[(at + i - 4u) % MAC_PRAM_SIZE] = in[i];
		}
		break;
	case CMD_READ_TIME: {
		const uint32_t s = seconds();
		for (unsigned i = 0; i < 4; ++i) {
			out[out_n++] = (uint8_t)(s >> (24u - 8u * i));
		}
		break;
	}
	case CMD_WRITE_TIME:
		if (in_n >= 6) {
			const uint32_t s = (uint32_t)in[2] << 24 | (uint32_t)in[3] << 16 | (uint32_t)in[4] << 8 | in[5];
			clock_base += s - seconds();
		}
		break;
	case CMD_TICKS:
		ticks_on = in_n > 2 && in[2];
		break;
	default:
		break;
	}
}

static void taken(void) {
#if MAC_TRACE
	TRACE("egret <");
	for (unsigned i = 0; i < in_n; ++i) {
		TRACE(" %02x", in[i]);
	}
	TRACE("  (%lu ms)\n", (unsigned long)(mac_now() / NS_MS));
#endif
	if (in_n < 2) {
		return;
	}
	if (in[0] == TYPE_ADB) {
		uint8_t data[8];
		bool there;
		const unsigned n = mac_adb_command(in[1], in + 2, in_n - 2u, data, &there);
		answer(TYPE_ADB, there ? 0 : FLAG_TIMEOUT, in[1]);
		memcpy(out + out_n, data, n);
		out_n += n;
	} else if (in[0] == TYPE_EGRET) {
		egret_command();
	} else {
		answer(TYPE_ERROR, 0, in[1]);
	}
}

// ---- the lines

static void shift_in(uint32_t ns) {
	mac_after(&shift_event, ns);
}

static void begin_sending(void) {
	reply_due = false;
	state = ATTENTION;
	xcvr = true;
#if MAC_TRACE
	TRACE("egret >");
	for (unsigned i = 0; i < out_n; ++i) {
		TRACE(" %02x", out[i]);
	}
	TRACE("%s\n", tail ? " ..." : "");
#endif
	shift_in(BYTE_NS);
}

static void shifted(void) {
	switch (state) {
	case IDLE:
		if (reply_due && !sys_session) {
			begin_sending();
		}
		break;
	case TAKING:
		if (sys_session && via_full && mac_via_shifts_out()) {
			const uint8_t v = mac_via_shift_out();
			if (in_n < sizeof in) {
				in[in_n++] = v;
			}
		}
		break;
	case ATTENTION:
		mac_via_shift_in(0);
		if (sys_session) { // as when it was quicker
			state = SENDING;
			shift_in(BYTE_NS);
		}
		break;
	case SENDING:
		if (out_at < out_n) {
			mac_via_shift_in(out[out_at++]);
		} else if (tail) {
			mac_via_shift_in(tail[tail_at++ % MAC_PRAM_SIZE]);
		}
		if (!more()) {
			xcvr = false;
			state = SENT;
		}
		break;
	default:
		break;
	}
}

void mac_egret_lines(bool sys, bool full) {
	const bool sys_was = sys_session, full_was = via_full;
	sys_session = sys;
	via_full = full;
	if (sys && !sys_was) {
		if (state == IDLE) {
			state = TAKING;
			in_n = 0;
		} else if (state == ATTENTION) {
			state = SENDING;
			shift_in(BYTE_NS);
		}
	}
	if (state == TAKING && sys && full && !full_was) {
		shift_in(BYTE_NS);
	}
	if (state == SENDING && sys && !full && full_was) {
		shift_in(BYTE_NS);
	}
	if (!sys && sys_was) {
		runner_cancel(&mac_runner, &shift_event);
		const bool took = state == TAKING;
		xcvr = false;
		state = IDLE;
		tail = NULL;
		if (took) {
			taken();
		}
		if (reply_due) {
			shift_in(REPLY_NS);
		}
	}
}

// Both began at once: the Mac's goes first, and Egret's again after it.
void mac_egret_written(void) {
	if (sys_session && mac_via_shifts_out() && (state == ATTENTION || state == SENDING) && !out_at) {
		runner_cancel(&mac_runner, &shift_event);
		memcpy(kept, out, out_n);
		kept_n = tail ? 0 : out_n;
		tail = NULL;
		xcvr = false;
		state = TAKING;
		in_n = 0;
	}
}

bool mac_egret_xcvr(void) {
	return !xcvr;
}

// What Egret says by itself: keys and the mouse, and the second's tick.
static void poll(void) {
	if (state != IDLE || reply_due || sys_session) {
		return;
	}
	if (kept_n) {
		memcpy(out, kept, kept_n);
		out_n = kept_n;
		out_at = kept_n = 0;
		tail = NULL;
		begin_sending();
		return;
	}
	if (tick_due) {
		tick_due = false;
		answer(TYPE_TICK, 0, 0);
		out_n = 1;
		begin_sending();
		return;
	}
	uint8_t data[8], command;
	const unsigned n = polls ? mac_adb_poll(&command, data) : 0;
	if (n) {
		answer(TYPE_ADB, FLAG_POLLED, command);
		memcpy(out + out_n, data, n);
		out_n += n;
		begin_sending();
	}
}

static void second(void) {
	tick_due = ticks_on;
}

void mac_egret_init(void) {
	memset(&shift_event, 0, sizeof shift_event);
	memset(&poll_event, 0, sizeof poll_event);
	memset(&second_event, 0, sizeof second_event);
	shift_event.fn = shifted;
	poll_event.fn = poll;
	second_event.fn = second;
	clock_base = mac_config->wall_secs() + MAC_EPOCH;
	runner_at(&mac_runner, &poll_event, POLL_NS, POLL_NS);
	runner_at(&mac_runner, &second_event, SECOND_NS, SECOND_NS);
}

void mac_egret_reset(void) {
	runner_cancel(&mac_runner, &shift_event);
	state = IDLE;
	sys_session = via_full = xcvr = reply_due = false;
	polls = ticks_on = tick_due = false;
	kept_n = 0;
	tail = NULL;
	mac_adb_reset();
}
