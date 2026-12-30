#include "serial.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"

#include "led.h"
#include "xonxoff.h"

// Receive: single producer (IRQ) and single consumer (main loop), both on
// core 0.
static uint8_t rx_buffer[SERIAL_RX_BUFFER_SIZE];
static volatile uint32_t rx_head; // written by the IRQ
static volatile uint32_t rx_tail; // written by serial_read
static volatile bool rx_paused;   // RX interrupts off: ring buffer nearly full
static volatile serial_stats_t stats;
static uart_inst_t *serial_uart;
static unsigned serial_rate; // the baud rate asked for last
static int cts_gpio = SERIAL_NO_PIN, rts_gpio = SERIAL_NO_PIN;
static volatile serial_flow_t flow;
static volatile uint32_t holding_count, held_count; // serial_flow_state_t's

// XON/XOFF: changed by the IRQ, and by the main loop with interrupts off.
static xonxoff_t xon;
static volatile uint8_t tx_control; // XON or XOFF to send ahead of the queue; 0: none

// Stop draining the FIFO with less room than this left in the ring buffer
// (more than the FIFO holds, so the bytes read in the same IRQ still fit),
// and resume once half the buffer is free.
#define RX_PAUSE_ROOM 64
#define RX_RESUME_ROOM (SERIAL_RX_BUFFER_SIZE / 2)

// Transmit queue: filled by the main loop, drained by send_queued.
static uint8_t tx_buffer[SERIAL_TX_BUFFER_SIZE];
static volatile uint32_t tx_head; // written by serial_write
static volatile uint32_t tx_tail; // written by send_queued

static void set_rx_irqs(bool on) {
	uart_hw_t *hw = uart_get_hw(serial_uart);
	if (on) {
		hw_set_bits(&hw->imsc, UART_UARTIMSC_RXIM_BITS | UART_UARTIMSC_RTIM_BITS);
	} else {
		hw_clear_bits(&hw->imsc, UART_UARTIMSC_RXIM_BITS | UART_UARTIMSC_RTIM_BITS);
	}
}

// Send tx_control if the UART has room. With interrupts off (or in the IRQ),
// so it never lands between serial_poll's room check and its write.
static void __not_in_flash_func(send_control)(void) {
	if (tx_control && uart_is_writable(serial_uart)) {
		uart_get_hw(serial_uart)->dr = tx_control;
		if (tx_control == XONXOFF_XOFF) {
			++stats.throttled;
		}
		tx_control = 0;
	}
}

// Queued bytes to the FIFO while it has room, and the interrupt on for the
// rest: it comes as the FIFO falls to its watermark, and more than that is in
// it whenever something is left in the queue. With interrupts off (or in the
// IRQ). An XOFF from the host turns it off; its XON comes through the IRQ.
static void __not_in_flash_func(send_queued)(void) {
	uart_hw_t *hw = uart_get_hw(serial_uart);
	send_control();
	bool more = false;
	if (!tx_control && !(flow == SERIAL_FLOW_XONXOFF && xon.stopped)) {
		uint32_t t = tx_tail;
		const uint32_t h = tx_head;
		while (t != h && !(hw->fr & UART_UARTFR_TXFF_BITS)) {
			hw->dr = tx_buffer[t++ % SERIAL_TX_BUFFER_SIZE];
		}
		tx_tail = t;
		more = t != h;
	}
	if (more || tx_control) {
		hw_set_bits(&hw->imsc, UART_UARTIMSC_TXIM_BITS);
	} else {
		hw_clear_bits(&hw->imsc, UART_UARTIMSC_TXIM_BITS);
	}
}

// XON/XOFF: whether the receive buffer's level calls for either.
static void __not_in_flash_func(check_level)(uint32_t level) {
	bool was = xon.held;
	uint8_t c = xonxoff_level(&xon, level);
	if (xon.held && !was) {
		++holding_count;
	}
	if (c) {
		tx_control = c;
	}
	send_control();
}

static void __not_in_flash_func(serial_irq)(void) {
	uart_hw_t *hw = uart_get_hw(serial_uart);
	if (hw->mis & UART_UARTMIS_CTSMMIS_BITS) { // RTS/CTS only: the host's RTS changed
		hw->icr = UART_UARTICR_CTSMIC_BITS;
		++held_count;
	}
	uint32_t h = rx_head;
	while (!(hw->fr & UART_UARTFR_RXFE_BITS)) {
		if (SERIAL_RX_BUFFER_SIZE - (h - rx_tail) < RX_PAUSE_ROOM) {
			// Leave the rest in the FIFO: it fills, RTS drops, the host waits.
			set_rx_irqs(false);
			rx_paused = true;
			++stats.throttled;
			++holding_count;
			break;
		}
		uint32_t dr = hw->dr;
		// An overrun flags the byte after the ones that were lost; that byte
		// itself is good.
		if (dr & UART_UARTDR_OE_BITS) {
			++stats.overruns;
		}
		if (dr & (UART_UARTDR_BE_BITS | UART_UARTDR_PE_BITS | UART_UARTDR_FE_BITS)) {
			++stats.errors;
			continue;
		}
		if (flow == SERIAL_FLOW_XONXOFF) {
			bool was = xon.stopped;
			if (xonxoff_received(&xon, (uint8_t)dr)) {
				if (xon.stopped && !was) {
					++held_count;
				}
				continue; // the host stops or restarts what we send
			}
		}
		++stats.received;
		rx_buffer[h % SERIAL_RX_BUFFER_SIZE] = (uint8_t)dr;
		++h;
	}
	rx_head = h;
	if (h - rx_tail > stats.rx_peak) {
		stats.rx_peak = h - rx_tail;
	}
	if (flow == SERIAL_FLOW_XONXOFF) {
		check_level(h - rx_tail);
	}
	if (tx_head != tx_tail || tx_control || hw->mis & UART_UARTMIS_TXMIS_BITS) {
		send_queued();
	}
}

void serial_init(uart_inst_t *uart, unsigned baud, unsigned tx_pin, unsigned rx_pin, int cts_pin,
		int rts_pin) {
	serial_uart = uart;
	cts_gpio = cts_pin;
	rts_gpio = rts_pin;
	uart_init(uart, baud);
	serial_rate = baud;
	uart_set_format(uart, 8, 1, UART_PARITY_NONE);
	uart_set_fifo_enabled(uart, true);
	gpio_set_function(tx_pin, UART_FUNCSEL_NUM(uart, tx_pin));
	gpio_set_function(rx_pin, UART_FUNCSEL_NUM(uart, rx_pin));
	uart_set_hw_flow(uart, false, false);

	unsigned irq = UART_IRQ_NUM(uart);
	irq_set_exclusive_handler(irq, serial_irq);
	irq_set_enabled(irq, true);
	uart_set_irqs_enabled(uart, true, false);
	// RX interrupt (and RTS watermark) at half the 32-byte FIFO: the RX
	// timeout interrupt still delivers stragglers promptly, and after RTS
	// drops there are 16 bytes of room for what the host already sent. TX at
	// half too: 40 us to refill it at 4000000 baud.
	hw_write_masked(&uart_get_hw(uart)->ifls,
		2u << UART_UARTIFLS_RXIFLSEL_LSB | 2u << UART_UARTIFLS_TXIFLSEL_LSB,
		UART_UARTIFLS_RXIFLSEL_BITS | UART_UARTIFLS_TXIFLSEL_BITS);
}

void serial_set_flow(serial_flow_t f) {
	if (f == SERIAL_FLOW_RTSCTS && cts_gpio == SERIAL_NO_PIN && rts_gpio == SERIAL_NO_PIN) {
		f = SERIAL_FLOW_NONE;
	}
	uint32_t saved = save_and_disable_interrupts();
	// A host we held off would wait for good.
	bool release = flow == SERIAL_FLOW_XONXOFF && f != SERIAL_FLOW_XONXOFF && xon.held;
	flow = f;
	xonxoff_init(&xon, SERIAL_RX_BUFFER_SIZE);
	tx_control = release ? XONXOFF_XON : 0;
	restore_interrupts(saved);

	// CTS/RTS are the plain UART function. (UART_FUNCSEL_NUM is for TX/RX:
	// on RP2350 it picks the auxiliary function, UART TX/RX, for GPIOs 2
	// and 3.) Without RTS/CTS they have no function, as at power-on, so an
	// unwired CTS cannot hold the transmitter.
	bool hw = f == SERIAL_FLOW_RTSCTS;
	uart_set_hw_flow(serial_uart, hw && cts_gpio != SERIAL_NO_PIN, hw && rts_gpio != SERIAL_NO_PIN);
	if (cts_gpio != SERIAL_NO_PIN) {
		gpio_set_function((unsigned)cts_gpio, hw ? GPIO_FUNC_UART : GPIO_FUNC_NULL);
	}
	if (rts_gpio != SERIAL_NO_PIN) {
		gpio_set_function((unsigned)rts_gpio, hw ? GPIO_FUNC_UART : GPIO_FUNC_NULL);
	}
	// CTS changes interrupt, for serial_flow_state's count; cleared first,
	// as the pin's change of function may have flagged one.
	uart_hw_t *u = uart_get_hw(serial_uart);
	u->icr = UART_UARTICR_CTSMIC_BITS;
	if (hw && cts_gpio != SERIAL_NO_PIN) {
		hw_set_bits(&u->imsc, UART_UARTIMSC_CTSMIM_BITS);
	} else {
		hw_clear_bits(&u->imsc, UART_UARTIMSC_CTSMIM_BITS);
	}
	serial_poll();
}

serial_flow_t serial_flow(void) {
	return flow;
}

serial_flow_state_t serial_flow_state(void) {
	uart_hw_t *hw = uart_get_hw(serial_uart);
	uint32_t saved = save_and_disable_interrupts();
	serial_flow_state_t s = {false, false, holding_count, held_count};
	if (flow == SERIAL_FLOW_RTSCTS) {
		s.holding = rx_paused;
		// UARTFR's CTS is the host's RTS, set while it lets us send.
		s.held = cts_gpio != SERIAL_NO_PIN && !(hw->fr & UART_UARTFR_CTS_BITS);
	} else if (flow == SERIAL_FLOW_XONXOFF) {
		s.holding = xon.held;
		s.held = xon.stopped;
	}
	restore_interrupts(saved);
	return s;
}

void serial_configure(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits) {
	uart_parity_t p = parity == 'E' ? UART_PARITY_EVEN : parity == 'O' ? UART_PARITY_ODD : UART_PARITY_NONE;
	uart_set_baudrate(serial_uart, baud);
	uart_set_format(serial_uart, data_bits, stop_bits, p);
	serial_rate = baud;
}

unsigned serial_baud(void) {
	return serial_rate;
}

// The UART divides clk_peri by 16 x a 16-bit integer part (plus a 6-bit
// fraction); uart_set_baudrate quietly takes the largest for slower rates,
// and 1 for faster ones.
bool serial_baud_possible(unsigned baud) {
	const uint32_t fastest = clock_get_hz(clk_peri) / 16;
	return baud && baud <= fastest && fastest / baud < 65535;
}

size_t serial_read(uint8_t *buf, size_t max) {
	uint32_t t = rx_tail, available = rx_head - t;
	size_t n = available < max ? available : max;
	for (size_t i = 0; i < n; ++i) {
		buf[i] = rx_buffer[(t + i) % SERIAL_RX_BUFFER_SIZE];
	}
	// Make sure the copy is done before the IRQ may reuse the space.
	__compiler_memory_barrier();
	rx_tail = t + (uint32_t)n;
	if (n) {
		led_activity();
	}
	if (flow == SERIAL_FLOW_XONXOFF) {
		uint32_t saved = save_and_disable_interrupts();
		check_level(rx_head - rx_tail);
		restore_interrupts(saved);
	}
	if (rx_paused && SERIAL_RX_BUFFER_SIZE - (rx_head - rx_tail) >= RX_RESUME_ROOM) {
		rx_paused = false;
		set_rx_irqs(true); // fires at once if the FIFO has data
	}
	return n;
}

size_t serial_write(const uint8_t *data, size_t len) {
	size_t n = 0;
	for (; n < len && tx_head - tx_tail < SERIAL_TX_BUFFER_SIZE; ++n) {
		tx_buffer[tx_head % SERIAL_TX_BUFFER_SIZE] = data[n];
		__compiler_memory_barrier(); // there before the IRQ may send it
		tx_head = tx_head + 1;
	}
	if (n) {
		led_activity();
	}
	if (n < len) {
		uint32_t saved = save_and_disable_interrupts();
		stats.tx_dropped += (uint32_t)(len - n);
		restore_interrupts(saved);
	}
	serial_poll();
	return n;
}

size_t serial_tx_room(void) {
	serial_poll();
	return SERIAL_TX_BUFFER_SIZE - (tx_head - tx_tail);
}

bool serial_tx_drained(void) {
	serial_poll();
	return tx_head == tx_tail && !(uart_get_hw(serial_uart)->fr & UART_UARTFR_BUSY_BITS);
}

void serial_poll(void) {
	// Interrupts off: the IRQ sends into the same FIFO. At most 32 register
	// writes.
	uint32_t saved = save_and_disable_interrupts();
	send_queued();
	restore_interrupts(saved);
}

serial_stats_t serial_stats(void) {
	uint32_t saved = save_and_disable_interrupts();
	serial_stats_t s = stats;
	s.rx_level = rx_head - rx_tail;
	s.sent = tx_tail; // counts up for good, as a free-running index
	restore_interrupts(saved);
	return s;
}

void serial_reset_rx_peak(void) {
	uint32_t saved = save_and_disable_interrupts();
	stats.rx_peak = rx_head - rx_tail;
	restore_interrupts(saved);
}
