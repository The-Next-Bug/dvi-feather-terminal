// The serial chip, an 85C30: its port A, the Mac's modem port, asynchronous on
// the platform's line (mac_serial_t, bd isx.7); port B, the printer's, with
// LocalTalk on it (mac_localtalk_t, bd isx.19) or nothing: what is sent there is
// gone at once. Local loopback on both (the ROM's test).
//
// Port A goes by bytes, not bits. What is sent waits only for the line to have room. What
// comes is taken from the line no faster than the rate the program has set,
// though the line may have it sooner (the managed modem's is at 921600): with an
// interrupt a byte, more than that leaves the Mac no time for anything else, not
// even the mouse. The line's own flow control holds the rest back.
//
// Port B's SDLC goes by frames, whole ones: a byte is there, and there is room for
// one, whenever Apple's driver looks, which reads and writes a frame in one go with
// the interrupts off. The answers LocalTalk wants within 200 us cannot come from a
// network: a CTS is given here for every RTS to a single node, and neither is
// passed on; and as the driver asks many times whether a node number is taken,
// the first is passed on, and once somebody was heard with it the next is
// answered here. The CTS, and when a frame can start and where it ends, are as in
// Snow's scc.rs and localtalk_bridge.rs (Thomas W., MIT); the code is ours.

#include <string.h>

#include "mac_internal.h"

#define POLL_NS 1000000u
#define FIFO 128u // a power of 2: 11 KB/s for more than 10 ms

// WR0's commands
enum { CMD_HIGH = 1, CMD_RESET_EXT = 2, CMD_ABORT = 3, CMD_NEXT_RX = 4, CMD_RESET_TX = 5, CMD_RESET_ERROR = 6 };
#define WR0_CRC 0xc0u
#define WR0_CRC_TX 0x80u       // a frame starts
#define WR0_CRC_UNDERRUN 0xc0u // running out of bytes ends it
#define WR1_EXT 0x01u
#define WR1_TX 0x02u
#define WR1_RX 0x18u
#define WR1_RX_FIRST 0x08u // an interrupt at a frame's first byte
#define WR3_RX 0x01u
#define WR3_ADDRESS 0x04u // only frames to WR6's node, or to all
#define WR3_HUNT 0x10u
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
#define RR1_SENT 0x01u
#define RR1_RESIDUE 0x06u // whole bytes
#define RR1_END 0x80u     // of a frame

// LLAP (Inside AppleTalk, chapter 1)
#define LLAP_ALL 0xffu
#define LLAP_ENQ 0x81u // is this node number taken?
#define LLAP_ACK 0x82u // it is
#define LLAP_RTS 0x84u
#define LLAP_CTS 0x85u
#define LLAP_CHECK 2u // its check bytes
#define GAP_POLLS 2u  // between frames, as between LLAP's dialogs (400 us or more)
#define HEARD_POLLS 30000u // a node is remembered for this long, up to twice
#define ENQ_POLLS 16u // the driver asks hundreds of times in a row: once in so many ms is passed on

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

// Port B's frames.
static struct {
	uint8_t tx[MAC_LLAP_MAX], net[MAC_LLAP_MAX], reply[3];
	unsigned tx_n;
	bool underrun; // RR0's latch
	bool starved;  // looked at once since the last byte: at the next look the frame is over
	const uint8_t *rx; // what is being received, NULL: nothing
	unsigned rx_n, rx_at;
	bool first, end;      // the first byte's interrupt; RR1's end of frame
	unsigned net_n;       // one that came and waits, 0: none
	unsigned reply_polls; // the CTS or ACK that is due, for so long
	unsigned gap;
	uint8_t enq;
	unsigned enq_polls;
	uint8_t heard[2][32]; // a bit a node: lately, and before
	unsigned heard_polls;
} lt;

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

static bool sdlc(const channel_t *c) {
	return c == &channels[0] && (c->wr[4] & 0x3cu) == 0x20u;
}

static unsigned pending_of(const channel_t *c) {
	if (sdlc(c)) {
		const unsigned mode = c->wr[1] & WR1_RX;
		return (c->ext_pending ? 1u : 0) | (c->tx_pending ? 2u : 0) |
			(lt.rx && mode && (mode != WR1_RX_FIRST || lt.first) ? 4u : 0);
	}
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

// ---- LocalTalk

static void lt_reply(uint8_t to, uint8_t from, uint8_t type) {
	lt.reply[0] = to;
	lt.reply[1] = from;
	lt.reply[2] = type;
	lt.reply_polls = GAP_POLLS;
}

static void lt_hear(uint8_t node) {
	lt.heard[0][node / 8] |= (uint8_t)(1u << node % 8);
}

static bool lt_taken(uint8_t node) {
	return (lt.heard[0][node / 8] | lt.heard[1][node / 8]) >> node % 8 & 1u;
}

// Receive what is due, if the Mac listens: the answer, else what came.
static void lt_receive(void) {
	const channel_t *c = &channels[0];
	if (lt.rx || lt.tx_n || !sdlc(c) || !(c->wr[3] & WR3_RX)) {
		return;
	}
	if (lt.reply_polls) {
		lt.reply_polls = 0;
		lt.rx = lt.reply;
		lt.rx_n = sizeof lt.reply;
	} else if (lt.net_n && !lt.gap) {
		lt.rx = lt.net;
		lt.rx_n = lt.net_n;
	} else {
		return;
	}
	lt.rx_at = 0;
	lt.first = true;
	lt.end = false;
	update_irq();
}

static void lt_poll(void) {
	const channel_t *c = &channels[0];
	const mac_localtalk_t *link = mac_config->localtalk;
	lt.enq_polls += lt.enq_polls < ENQ_POLLS;
	lt.reply_polls -= lt.reply_polls > 0;
	if (++lt.heard_polls == HEARD_POLLS) {
		lt.heard_polls = 0;
		memcpy(lt.heard[1], lt.heard[0], sizeof lt.heard[1]);
		memset(lt.heard[0], 0, sizeof lt.heard[0]);
	}
	lt.gap -= lt.gap > 0;
	// The link keeps the rest while the Mac does not listen.
	for (unsigned tries = 0; link && tries < 8 && !lt.net_n && sdlc(c) && c->wr[3] & WR3_RX; ++tries) {
		const unsigned n = link->get(lt.net);
		if (!n) {
			break;
		}
		if (n < 3) {
			continue;
		}
		if (lt.net[2] == LLAP_ACK || lt.net[2] < 0x80) { // an ENQ's sender has no number yet
			lt_hear(lt.net[1]);
		}
		const bool ours = !(c->wr[3] & WR3_ADDRESS) || lt.net[0] == LLAP_ALL || lt.net[0] == c->wr[6];
		if (ours && (lt.net[2] < 0x80 || lt.net[2] == LLAP_ENQ)) { // the others come too late
			lt.net_n = n;
		}
	}
	lt_receive();
}

static uint8_t lt_read(channel_t *c) {
	if (lt.rx && c->wr[3] & WR3_RX) {
		c->last = lt.rx_at < lt.rx_n ? lt.rx[lt.rx_at] : 0; // nobody looks at the check bytes
		lt.first = false;
		if (++lt.rx_at == lt.rx_n + LLAP_CHECK) {
			if (lt.rx == lt.net) {
				lt.net_n = 0;
			}
			lt.rx = NULL;
			lt.end = true;
			lt.gap = GAP_POLLS;
		}
		update_irq();
	}
	return c->last;
}

// The receiver goes off, or looks for the next frame: one it has read none of
// comes again, as its sender would not have had a CTS.
static void lt_stop(void) {
	if (lt.rx == lt.net && lt.rx_at) {
		lt.net_n = 0;
	}
	lt.rx = NULL;
	lt.end = false;
}

static void lt_sent(void) {
	const mac_localtalk_t *link = mac_config->localtalk;
	const uint8_t *f = lt.tx;
	const unsigned n = lt.tx_n;
	lt.tx_n = 0;
	lt.underrun = true;
	if (!link || n < 3 || f[2] == LLAP_CTS) {
		return;
	}
	if (f[2] == LLAP_RTS) {
		lt.gap = GAP_POLLS; // its frame comes next
		if (f[0] != LLAP_ALL) {
			lt_reply(f[1], f[0], LLAP_CTS);
		}
		return;
	}
	if (f[2] == LLAP_ENQ) {
		if (lt_taken(f[0])) {
			lt_reply(f[1], f[0], LLAP_ACK);
			return;
		}
		if (f[0] == lt.enq && lt.enq_polls < ENQ_POLLS) {
			return;
		}
		lt.enq = f[0];
		lt.enq_polls = 0;
	}
	link->send(f, n);
}

static void lt_write(const channel_t *c, uint8_t v) {
	if (c->wr[5] & WR5_TX && lt.tx_n < sizeof lt.tx) {
		lt.tx[lt.tx_n++] = v;
		lt.starved = false;
	}
}

// RR0's latch, as it is looked at.
static bool lt_underrun(void) {
	if (!lt.underrun && lt.tx_n) {
		if (lt.starved) {
			lt_sent();
		}
		lt.starved = true;
	}
	return lt.underrun;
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
	lt_poll();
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
	} else if (sdlc(c)) {
		lt_write(c, v);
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
	if (sdlc(c)) {
		return (uint8_t)((lt_underrun() ? RR0_UNDERRUN : 0) | RR0_SYNC | lines | RR0_TX_EMPTY | (lt.rx ? RR0_RX : 0));
	}
	return (uint8_t)(RR0_UNDERRUN | RR0_SYNC | lines | (count(&c->tx) < FIFO ? RR0_TX_EMPTY : 0) |
		(count(&c->rx) ? RR0_RX : 0));
}

static uint8_t read_data(channel_t *c) {
	if (sdlc(c)) {
		return lt_read(c);
	}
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
		if (sdlc(c)) {
			const bool end = lt.end || (lt.rx && lt.rx_at == lt.rx_n + LLAP_CHECK - 1);
			return (uint8_t)(RR1_SENT | RR1_RESIDUE | (end ? RR1_END : 0));
		}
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
	if (c == &channels[0]) {
		lt_stop();
		lt.tx_n = lt.reply_polls = 0;
		lt.underrun = true;
	}
}

static void command(channel_t *c, uint8_t v) {
	c->pointer = v & 7u;
	if (c == &channels[0]) {
		if ((v & WR0_CRC) == WR0_CRC_TX) {
			lt.tx_n = 0;
		} else if ((v & WR0_CRC) == WR0_CRC_UNDERRUN) {
			lt.underrun = lt.starved = false;
		}
	}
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
	case CMD_ABORT:
		if (c == &channels[0]) {
			lt.tx_n = 0;
		}
		break;
	case CMD_NEXT_RX:
		lt.first |= c == &channels[0];
		break;
	case CMD_RESET_ERROR:
		lt.end &= c != &channels[0];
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
		const uint8_t was = c->wr[reg];
		c->wr[reg] = v;
		if (sdlc(c)) {
			if (reg == 3 && (!(v & WR3_RX) || (v & WR3_HUNT && lt.rx_at))) {
				lt_stop();
			}
			if (reg == 3 && v & WR3_RX) {
				lt_receive();
			}
			if (reg == 5 && was & WR5_TX && !(v & WR5_TX) && lt.tx_n) {
				lt_sent(); // it did not wait for the end
			}
		}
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
	memset(&lt, 0, sizeof lt);
	lt.underrun = true;
	lt.enq_polls = ENQ_POLLS;
	rx_credit = 0;
	told.dtr = true; // so that the line hears of it
	runner_at(&mac_runner, &poll_event, POLL_NS, POLL_NS);
}

void mac_scc_init(void) {
	poll_event = (runner_event_t){.fn = poll};
}
