// The serial chip, an 85C30: its port A, the Mac's modem port, asynchronous on
// the platform's line (mac_serial_t, bd isx.7); port B, the printer's, with
// nothing plugged in: what is sent there is gone at once. Local loopback on both
// (the ROM's test).
//
// By bytes, not bits. What is sent waits only for the line to have room. What
// comes is taken from the line no faster than the rate the program has set,
// though the line may have it sooner (the managed modem's is at 921600): with an
// interrupt a byte, more than that leaves the Mac no time for anything else, not
// even the mouse. The line's own flow control holds the rest back.

#include <string.h>

#include "mac_internal.h"

#define POLL_NS 1000000u
#define FIFO 128u // a power of 2: 11 KB/s for more than 10 ms

// WR0's commands
enum { CMD_HIGH = 1, CMD_RESET_EXT = 2, CMD_RESET_TX = 5 };
#define WR1_EXT 0x01u
#define WR1_TX 0x02u
#define WR1_RX 0x18u
#define WR3_RX 0x01u
#define WR5_TX 0x08u
#define WR5_DTR 0x80u
#define WR9_STATUS_HIGH 0x10u
#define WR9_ENABLE 0x08u
#define WR14_LOOPBACK 0x10u
#define RR0_RX 0x01u
#define RR0_TX_EMPTY 0x04u
#define RR0_DCD 0x08u
#define RR0_SYNC 0x10u
#define RR0_CTS 0x20u
#define RR0_UNDERRUN 0x40u

typedef struct {
	uint8_t bytes[FIFO];
	unsigned in, out; // counts
} fifo_t;

typedef struct {
	uint8_t wr[16], pointer, last;
	fifo_t rx, tx;
	bool tx_pending, ext_pending;
	uint8_t lines; // DCD and CTS as they are; as RR0 shows them while a change waits
	uint8_t latched;
} channel_t;
static channel_t channels[2]; // B, A

static runner_event_t poll_event;

// What the platform's line was told last.
static struct {
	unsigned baud, data_bits, stop_bits;
	char parity;
	bool dtr;
	uint32_t registers; // as they were at the last poll
} told;
static uint32_t rx_credit; // bits a second x ms: what may come in still
#define RX_BYTE (9u * 1000u) // of those, a byte's: not 10, so that a line at the same rate never backs up

static unsigned count(const fifo_t *f) {
	return f->in - f->out;
}

static void push(fifo_t *f, uint8_t v) {
	f->bytes[f->in++ % FIFO] = v;
}

static uint8_t pop(fifo_t *f) {
	return f->bytes[f->out++ % FIFO];
}

static const mac_serial_t *line_of(const channel_t *c) {
	return c == &channels[1] ? mac_config->serial : NULL;
}

// ---- interrupts: a bit each, as in RR3 (for port B, bits 0 to 2)

static unsigned pending_of(const channel_t *c) {
	return (c->ext_pending ? 1u : 0) | (c->tx_pending ? 2u : 0) | (c->wr[1] & WR1_RX && count(&c->rx) ? 4u : 0);
}

static unsigned pending(void) {
	return pending_of(&channels[1]) << 3 | pending_of(&channels[0]);
}

static void update_irq(void) {
	mac_irq(MAC_IRQ_SCC, channels[1].wr[9] & WR9_ENABLE && pending());
}

// The vector as port B reads it: with the most urgent of them in it.
static uint8_t vector(void) {
	static const uint8_t codes[6] = {1, 0, 2, 5, 4, 6}; // by RR3's bits: B's ext, tx, rx, A's
	static const uint8_t order[6] = {5, 4, 3, 2, 1, 0};
	const unsigned p = pending();
	unsigned code = 3; // none
	for (unsigned i = 0; i < 6; ++i) {
		if (p >> order[i] & 1u) {
			code = codes[order[i]];
			break;
		}
	}
	const uint8_t v = channels[0].wr[2];
	if (channels[1].wr[9] & WR9_STATUS_HIGH) {
		return (uint8_t)((v & 0x8fu) | (code & 1u) << 6 | (code & 2u) << 4 | (code & 4u) << 2);
	}
	return (uint8_t)((v & 0xf1u) | code << 1);
}

// ---- the line

static void set_lines(channel_t *c, uint8_t lines) {
	const uint8_t changed = (c->lines ^ lines) & c->wr[15];
	c->lines = lines;
	if (changed && c->wr[1] & WR1_EXT && !c->ext_pending) {
		c->ext_pending = true;
		c->latched = lines;
	}
}

static unsigned rate(const channel_t *c) {
	static const uint8_t divisors[4] = {1, 16, 32, 64};
	const unsigned baud = 3686400u / divisors[c->wr[4] >> 6];
	if ((c->wr[11] & 0x18u) == 0x10u) { // by the baud rate generator
		return baud / (2u * ((c->wr[13] << 8 | c->wr[12]) + 2u));
	}
	return baud;
}

// Its rate and form, once a program has set them all.
static void tell_line(const channel_t *c, const mac_serial_t *s) {
	static const uint8_t bits[4] = {5, 7, 6, 8};
	const bool dtr = c->wr[5] & WR5_DTR;
	if (s->dtr && dtr != told.dtr) {
		s->dtr(dtr);
	}
	told.dtr = dtr;
	// Not while a program is still setting them.
	const uint32_t registers = (uint32_t)c->wr[4] << 24 | (uint32_t)(c->wr[11] ^ c->wr[5]) << 16 |
		(uint32_t)c->wr[13] << 8 | c->wr[12];
	const bool still = registers == told.registers;
	told.registers = registers;
	if (!still || !s->line || !(c->wr[5] & WR5_TX) || !(c->wr[4] & 0x0cu)) {
		return; // not sending, or synchronous
	}
	const unsigned baud = rate(c);
	const unsigned data_bits = bits[c->wr[5] >> 5 & 3u];
	const unsigned stop_bits = (c->wr[4] & 0x0cu) == 0x04u ? 1 : 2;
	const char parity = !(c->wr[4] & 1u) ? 'N' : c->wr[4] & 2u ? 'E' : 'O';
	if (baud != told.baud || data_bits != told.data_bits || stop_bits != told.stop_bits || parity != told.parity) {
		told.baud = baud;
		told.data_bits = data_bits;
		told.stop_bits = stop_bits;
		told.parity = parity;
		s->line(baud, data_bits, parity, stop_bits);
	}
}

static void send(channel_t *c) {
	const mac_serial_t *s = line_of(c);
	const bool full = count(&c->tx) == FIFO;
	while (s && count(&c->tx) && s->put(c->tx.bytes[c->tx.out % FIFO])) {
		++c->tx.out;
	}
	if (full && count(&c->tx) < FIFO && c->wr[1] & WR1_TX) {
		c->tx_pending = true;
	}
}

static void poll(void) {
	channel_t *c = &channels[1];
	const mac_serial_t *s = mac_config->serial;
	if (!s) {
		return;
	}
	tell_line(c, s);
	send(c);
	uint8_t v;
	const uint32_t credit = rx_credit + rate(c) * (POLL_NS / 1000000u);
	const uint32_t most = FIFO * RX_BYTE;
	rx_credit = credit < most ? credit : most;
	while (rx_credit >= RX_BYTE && count(&c->rx) < FIFO) {
		if (!s->get(&v)) {
			rx_credit %= RX_BYTE; // a quiet line saves nothing up
			break;
		}
		rx_credit -= RX_BYTE;
		if (c->wr[3] & WR3_RX && !(c->wr[14] & WR14_LOOPBACK)) {
			push(&c->rx, v); // else nobody listens
		}
	}
	set_lines(c, RR0_CTS | (!s->carrier || s->carrier() ? RR0_DCD : 0));
	update_irq();
}

static void transmit(channel_t *c, uint8_t v) {
	c->tx_pending = false;
	if (c->wr[14] & WR14_LOOPBACK) {
		if (count(&c->rx) < FIFO) {
			push(&c->rx, v);
		}
	} else if (line_of(c) && c->wr[5] & WR5_TX && count(&c->tx) < FIFO) {
		push(&c->tx, v);
		send(c);
	}
	// Room for the next already.
	if (count(&c->tx) < FIFO && c->wr[1] & WR1_TX) {
		c->tx_pending = true;
	}
}

// ---- its registers

static uint8_t status(const channel_t *c) {
	const uint8_t lines = c->ext_pending ? c->latched : c->lines;
	// Hunting for a flag: nobody is talking on LocalTalk.
	return (uint8_t)(RR0_UNDERRUN | RR0_SYNC | lines | (count(&c->tx) < FIFO ? RR0_TX_EMPTY : 0) |
		(count(&c->rx) ? RR0_RX : 0));
}

static uint8_t read_data(channel_t *c) {
	if (count(&c->rx)) {
		c->last = pop(&c->rx);
		update_irq();
	}
	return c->last;
}

uint8_t mac_scc_read(bool data, bool channel_a) {
	channel_t *c = &channels[channel_a];
	if (data) {
		return read_data(c);
	}
	const unsigned reg = c->pointer;
	c->pointer = 0;
	switch (reg) {
	case 0:
	case 4:
		return status(c);
	case 1:
	case 5:
		return count(&c->tx) ? 0x06 : 0x07; // all sent
	case 2:
	case 6:
		return channel_a ? channels[0].wr[2] : vector();
	case 3:
	case 7:
		return channel_a ? (uint8_t)pending() : 0;
	case 8:
		return read_data(c);
	case 12:
	case 13:
	case 15:
		return c->wr[reg];
	default:
		return 0;
	}
}

static void reset_channel(channel_t *c) {
	c->wr[1] = c->wr[3] = c->wr[5] = c->wr[14] = 0;
	c->wr[15] = 0xf8;
	c->rx.out = c->rx.in;
	c->tx.out = c->tx.in;
	c->tx_pending = c->ext_pending = false;
	c->pointer = 0;
}

static void command(channel_t *c, uint8_t v) {
	c->pointer = v & 7u;
	switch (v >> 3 & 7u) {
	case CMD_HIGH:
		c->pointer |= 8u;
		break;
	case CMD_RESET_EXT:
		c->ext_pending = false;
		break;
	case CMD_RESET_TX:
		c->tx_pending = false;
		break;
	default:
		break;
	}
}

void mac_scc_write(bool data, bool channel_a, uint8_t v) {
	channel_t *c = &channels[channel_a];
	const unsigned reg = c->pointer;
	if (data || reg == 8) {
		if (!data) {
			c->pointer = 0;
		}
		transmit(c, v);
	} else if (!reg) {
		command(c, v);
	} else {
		c->pointer = 0;
		c->wr[reg] = v;
		if (reg == 1) {
			c->tx_pending = c->tx_pending && v & WR1_TX;
			c->ext_pending = c->ext_pending && v & WR1_EXT;
		} else if (reg == 2 || reg == 9) { // one for both
			channels[!channel_a].wr[reg] = v;
		}
		if (reg == 9) {
			if (v & 0x40u) {
				reset_channel(&channels[0]);
			}
			if (v & 0x80u) {
				reset_channel(&channels[1]);
			}
		}
	}
	update_irq();
}

void mac_scc_reset(void) {
	memset(channels, 0, sizeof channels);
	memset(&told, 0, sizeof told);
	rx_credit = 0;
	told.dtr = true; // so that the line hears of it
	runner_at(&mac_runner, &poll_event, POLL_NS, POLL_NS);
}

void mac_scc_init(void) {
	poll_event = (runner_event_t){.fn = poll};
}
