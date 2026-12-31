#include "ltlink.h"

#include <string.h>

#define END 0xc0u
#define ESC 0xdbu
#define ESC_END 0xdcu
#define ESC_ESC 0xddu

#define RING 8192u // a power of 2: ATP's burst of eight frames and more; six, if all their bytes take two

typedef struct {
	uint8_t bytes[RING];
	unsigned in, out; // counts
} ring_t;

typedef enum { STEP_OFF, STEP_HANGUP, STEP_QUIET, STEP_ASKED, STEP_ON, STEP_RETRY } step_t;

static const ltlink_io_t *line;
static step_t step;
static uint32_t since;
static bool silent; // why it is asked again
static char reply[16]; // the end of the modem's line
static ring_t tx;      // as on the line
static ring_t rx;      // frames, each after its length (2 bytes)
static uint8_t coming[LTLINK_FRAME_MAX];
static size_t coming_n;
static bool escaped, spoiled;
static unsigned damaged;

static unsigned used(const ring_t *r) {
	return r->in - r->out;
}

static void put(ring_t *r, uint8_t v) {
	r->bytes[r->in++ % RING] = v;
}

static uint8_t take(ring_t *r) {
	return r->bytes[r->out++ % RING];
}

static void queue(const void *data, size_t n) {
	const uint8_t *p = data;
	for (size_t i = 0; i < n; ++i) {
		put(&tx, p[i]);
	}
}

static void go(step_t to, uint32_t now_ms) {
	step = to;
	since = now_ms;
}

void ltlink_start(const ltlink_io_t *io, uint32_t now_ms) {
	line = io;
	damaged = 0;
	tx.in = tx.out = rx.in = rx.out = 0;
	if (line->dtr) {
		line->dtr(false);
	}
	go(STEP_HANGUP, now_ms);
}

// Out of the mode, if it is in it; to a modem that takes commands an odd line.
static void leave(void) {
	static const uint8_t frame[] = {END, 0, END};
	queue(frame, sizeof frame);
}

void ltlink_stop(void) {
	if (step == STEP_OFF) {
		return;
	}
	if (line->dtr) {
		line->dtr(true);
	}
	tx.out = tx.in;
	leave();
	uint8_t last[3];
	for (unsigned i = 0; i < sizeof last; ++i) {
		last[i] = take(&tx);
	}
	line->write(last, sizeof last);
	step = STEP_OFF;
}

ltlink_state_t ltlink_state(void) {
	switch (step) {
	case STEP_OFF:
		return LTLINK_OFF;
	case STEP_ON:
		return LTLINK_ON;
	case STEP_RETRY:
		return silent ? LTLINK_SILENT : LTLINK_REFUSED;
	default:
		return LTLINK_STARTING;
	}
}

// A DDP packet's own length (10 bits after LLAP's three bytes) is not the frame's.
static bool wrong_length(void) {
	return coming_n >= 3 && (coming[2] == 1 || coming[2] == 2) &&
		(coming_n < 5 || ((coming[3] & 3u) << 8 | coming[4]) != coming_n - 3);
}

static void frame_byte(uint8_t c) {
	if (c == END) {
		damaged += spoiled || escaped || wrong_length();
		if (coming_n >= 3 && !spoiled && !escaped) {
			put(&rx, (uint8_t)(coming_n >> 8));
			put(&rx, (uint8_t)coming_n);
			for (size_t i = 0; i < coming_n; ++i) {
				put(&rx, coming[i]);
			}
		}
		coming_n = 0;
		escaped = spoiled = false;
		return;
	}
	if (c == ESC) {
		escaped = true;
		return;
	}
	if (escaped) {
		c = c == ESC_END ? END : c == ESC_ESC ? ESC : c;
		escaped = false;
	}
	if (coming_n == sizeof coming) {
		spoiled = true;
	} else {
		coming[coming_n++] = c;
	}
}

// The modem's answer, among its echo and what else it says.
static void reply_byte(uint8_t c, uint32_t now_ms) {
	size_t n = strlen(reply);
	if (c != '\r' && c != '\n') {
		if (n < sizeof reply - 1) {
			reply[n] = (char)c;
			reply[n + 1] = '\0';
		}
		return;
	}
	if (strcmp(reply, "OK") == 0) {
		coming_n = 0;
		escaped = spoiled = false;
		go(STEP_ON, now_ms);
	} else if (strcmp(reply, "ERROR") == 0) {
		silent = false;
		go(STEP_RETRY, now_ms);
	}
	reply[0] = '\0';
}

static void receive(uint32_t now_ms) {
	uint8_t buf[64];
	// Room for a frame more, and the short ones that may follow it in buf; else it
	// waits on the line, whose flow control holds the modem.
	while (RING - used(&rx) >= sizeof coming + 2 + 2 * sizeof buf) {
		const size_t n = line->read(buf, sizeof buf);
		if (!n) {
			return;
		}
		for (size_t i = 0; i < n; ++i) {
			if (step == STEP_ON) {
				frame_byte(buf[i]);
			} else if (step == STEP_ASKED) {
				reply_byte(buf[i], now_ms);
			}
		}
	}
}

static void transmit(void) {
	size_t room = line->room();
	uint8_t buf[64];
	while (room && used(&tx)) {
		size_t n = 0;
		while (n < sizeof buf && n < room && used(&tx)) {
			buf[n++] = take(&tx);
		}
		line->write(buf, n);
		room -= n;
	}
}

unsigned ltlink_damaged(void) {
	return damaged;
}

void ltlink_poll(uint32_t now_ms) {
	if (step == STEP_OFF) {
		return;
	}
	receive(now_ms);
	const uint32_t held = now_ms - since;
	switch (step) {
	case STEP_HANGUP:
		if (held >= LTLINK_HANGUP_MS) {
			if (line->dtr) {
				line->dtr(true);
			}
			leave();
			queue("\r", 1);
			go(STEP_QUIET, now_ms);
		}
		break;
	case STEP_QUIET:
		if (held >= LTLINK_QUIET_MS) {
			reply[0] = '\0';
			queue("AT+LOCALTALK\r", 13);
			go(STEP_ASKED, now_ms);
		}
		break;
	case STEP_ASKED:
		if (held >= LTLINK_REPLY_MS) {
			silent = true;
			go(STEP_RETRY, now_ms);
		}
		break;
	case STEP_RETRY:
		if (held >= LTLINK_RETRY_MS) {
			go(STEP_HANGUP, now_ms);
		}
		break;
	default:
		break;
	}
	transmit();
}

void ltlink_send(const uint8_t *frame, size_t n) {
	if (step != STEP_ON || n < 3 || n > LTLINK_FRAME_MAX || RING - used(&tx) < 2 * n + 2) {
		return;
	}
	put(&tx, END);
	for (size_t i = 0; i < n; ++i) {
		if (frame[i] == END || frame[i] == ESC) {
			put(&tx, ESC);
			put(&tx, frame[i] == END ? ESC_END : ESC_ESC);
		} else {
			put(&tx, frame[i]);
		}
	}
	put(&tx, END);
	transmit();
}

size_t ltlink_get(uint8_t *frame) {
	if (!used(&rx)) {
		return 0;
	}
	size_t n = (size_t)take(&rx) << 8;
	n |= take(&rx);
	for (size_t i = 0; i < n; ++i) {
		frame[i] = take(&rx);
	}
	return n;
}
