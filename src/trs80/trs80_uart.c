// The RS-232 port (bd k3o.17): the Model 4's TR1865 UART at ports E8-EB, on
// the board's serial line (trs80_serial_t). Its ports and bits follow xtrs's
// trs_uart.c and trs_uart.h (Copyright (c) 2000-2020, Timothy P. Mann,
// MIT-style; docs/licenses/xtrs.txt), its interrupts trs_interrupt.c's.
//
// The UART holds a byte each way. Once the program has used the port, a tick
// at its rate (a character's bits at the baud rate it set) hands the byte it
// was given to the line and takes the next one that arrived, so a program sees
// bytes come and go at the rate it asked for, never faster. A byte the
// program has not read yet stays in the line's buffer, whose flow control
// holds the other side off: nothing is lost to an overrun.

#include <string.h>

#include "trs80_internal.h"

#define PORT_UNUSED 0xff // what a port that is not there reads

#define STATUS_RCVD 0x80 // port EAh: a byte is there to read
#define STATUS_SENT 0x40 // the byte given has gone: room for another

#define MODEM_LINES 0xe0 // port E8h: CTS, DSR and carrier, as xtrs has them

#define CONTROL_EVEN 0x80
#define CONTROL_WORD 0x60
#define CONTROL_STOP2 0x10
#define CONTROL_NO_PARITY 0x08
#define CONTROL_DEFAULT 0x6f // 8 bits, no parity, not a break, DTR and RTS
#define BAUD_DEFAULT 0xee    // 9600 each way

static const trs80_serial_t *line; // NULL: no RS-232 board

static struct {
	runner_event_t tick;
	bool ticking;
	uint8_t status, control, baud;
	uint8_t rx, tx;
	bool tx_full;
	uint32_t char_ns;
} u;

// The rates of port E9h's nibbles, in baud (134.5 as 134).
static const uint16_t rates[16] = {50, 75, 110, 134, 150, 300, 600, 1200, 1800, 2000, 2400, 3600, 4800, 7200,
	9600, 19200};
static const uint8_t word_bits[4] = {5, 7, 6, 8}; // bits 5-6 of port EAh

static unsigned send_rate(void) {
	return rates[u.baud >> 4];
}

static unsigned data_bits(void) {
	return word_bits[(u.control & CONTROL_WORD) >> 5];
}

static char parity(void) {
	return u.control & CONTROL_NO_PARITY ? 'N' : u.control & CONTROL_EVEN ? 'E' : 'O';
}

static unsigned stop_bits(void) {
	return u.control & CONTROL_STOP2 ? 2 : 1;
}

static void on_tick(void) {
	if (u.tx_full && line->put(u.tx)) {
		u.tx_full = false;
		u.status |= STATUS_SENT;
		trs80_int(TRS80_INT_SERIAL_SENT, true);
	}
	if (!(u.status & STATUS_RCVD) && line->get(&u.rx)) {
		u.status |= STATUS_RCVD;
		trs80_int(TRS80_INT_SERIAL_RCVD, true);
	}
}

static void tick_from_now(void) {
	trs80_event_cancel(&u.tick);
	trs80_event_at(&u.tick, trs80_time_ns() + u.char_ns, u.char_ns);
	u.ticking = true;
}

// A character's time: its start bit, data, parity and stop bits.
static void set_line(void) {
	const unsigned bits = 1 + data_bits() + (parity() != 'N') + stop_bits();
	u.char_ns = (uint32_t)(bits * 1000000000ull / send_rate());
	if (u.ticking) {
		tick_from_now();
	}
	if (line->line) {
		line->line(send_rate(), data_bits(), parity(), stop_bits());
	}
}

// The program uses the port: the tick runs from now on.
static void used(void) {
	if (!u.ticking) {
		tick_from_now();
	}
}

void trs80_uart_init(void) {
	memset(&u, 0, sizeof u);
	u.tick.fn = on_tick;
}

void trs80_uart_reset(void) {
	trs80_event_cancel(&u.tick);
	u.ticking = false;
	u.tx_full = false;
	u.status = STATUS_SENT;
	u.control = CONTROL_DEFAULT;
	u.baud = BAUD_DEFAULT;
	const unsigned bits = 1 + 8 + 1;
	u.char_ns = (uint32_t)(bits * 1000000000ull / 9600);
	trs80_int(TRS80_INT_SERIAL_RCVD, false);
	trs80_int(TRS80_INT_SERIAL_ERROR, false);
	trs80_int(TRS80_INT_SERIAL_SENT, line != NULL); // the transmitter is empty
	if (line && line->line) {
		line->line(0, 8, 'N', 1); // the board's own line again
	}
}

void trs80_set_serial(const trs80_serial_t *serial) {
	if (serial != line) {
		line = serial;
		trs80_uart_reset();
	}
}

uint8_t trs80_uart_modem_in(void) {
	return line ? MODEM_LINES : PORT_UNUSED;
}

uint8_t trs80_uart_switches_in(void) {
	return PORT_UNUSED; // the Model I's; not on a Model 4
}

uint8_t trs80_uart_status_in(void) {
	if (!line) {
		return PORT_UNUSED;
	}
	used();
	return u.status;
}

uint8_t trs80_uart_data_in(void) {
	if (!line) {
		return PORT_UNUSED;
	}
	used();
	u.status &= (uint8_t)~STATUS_RCVD;
	trs80_int(TRS80_INT_SERIAL_RCVD, false);
	return u.rx;
}

// The UART's master reset: what it held is gone.
void trs80_uart_reset_out(uint8_t data) {
	(void)data;
	if (line) {
		u.status = STATUS_SENT;
		u.tx_full = false;
		trs80_int(TRS80_INT_SERIAL_RCVD, false);
		trs80_int(TRS80_INT_SERIAL_SENT, true);
	}
}

void trs80_uart_baud_out(uint8_t data) {
	if (line && data != u.baud) {
		u.baud = data;
		set_line();
	}
}

void trs80_uart_control_out(uint8_t data) {
	if (line && data != u.control) {
		u.control = data;
		set_line();
	}
}

void trs80_uart_data_out(uint8_t data) {
	if (!line) {
		return;
	}
	used();
	u.tx = data; // over one not gone yet, as the UART's register
	u.tx_full = true;
	u.status &= (uint8_t)~STATUS_SENT;
	trs80_int(TRS80_INT_SERIAL_SENT, false);
}
