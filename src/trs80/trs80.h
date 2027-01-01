#ifndef TRS80_H
#define TRS80_H

// A TRS-80 Model 4 (bd k3o; docs/ideas/trs80.md), which starts in its Model
// III mode: z80pack's Z80 core, run by the runner. One machine, as the
// core's state is globals; a program links this library or dvt_machine,
// never both.
//
// Portable C, host-tested (test_trs80).

#include <stdbool.h>
#include <stdint.h>

#include "hidkeys.h"

#define TRS80_ROM_SIZE 0x3800u
#define TRS80_HARD_UNIT 0x10u  // drives.h's unit of hard disk 0; those of the floppies are 0 to 3
#define TRS80_VIDEO_SIZE 2048u // two pages of 64x16, or 80x24

typedef struct {
	uint64_t (*clock_us)(void); // the platform's clock
	uint8_t *rom;    // TRS80_ROM_SIZE bytes; the printer's status is put in it
	uint8_t *ram;    // ram_kb KB
	unsigned ram_kb; // 64 or 128; with 64 port 84h's banks do nothing
} trs80_config_t;

// Switch it on: the ROM is loaded. The memory stays the machine's.
void trs80_start(const trs80_config_t *config);

// The reset button: the RAM stays. Between runs, as all of these.
void trs80_reset(void);

// As from power-on: the RAM cleared.
void trs80_cold_boot(void);

// Run what is due, for at most about max_us; never waits.
void trs80_run(uint32_t max_us);

// A USB key goes down or up (hidkeys.h's key_event_fn). Between runs. Keys go
// by what they type on a US keyboard; Esc is Break, Home, Num Lock and Alt
// Clear, Backspace left (the guide's trs80/keyboard.md has them all). The program sees the changes one after the other,
// each when it has had time to see the last (trs80_keyboard.c).
void trs80_key(void *ctx, const key_event_t *ev);

// The keys as they are, as the matrix's 8 rows (a bit set: down), which the
// program sees once it has had time to: for a page showing them.
void trs80_keyboard_keys(uint8_t rows[8]);

// Every key let go and the changes the program has not seen forgotten: after
// such a page, which had the keys while the machine stood still.
void trs80_keyboard_clear(void);

// The picture, as the program set it last.
typedef struct {
	const uint8_t *mem; // TRS80_VIDEO_SIZE bytes, written as the machine runs
	bool cols80;        // 80x24, not 64x16
	uint16_t start;     // where in mem it starts; it wraps around
	bool inverse;       // codes 80-FF are 00-7F inverted
	bool wide;          // every other cell, twice as wide
	bool alternate;     // C0-FF are the alternate set
} trs80_video_t;
trs80_video_t trs80_video(void);

// The RS-232 port (ports E8h-EBh, bd k3o.17) on the board's serial line.
// Without one its ports read FFh, as on a Model 4 without the board.
typedef struct {
	bool (*get)(uint8_t *c); // a byte that arrived, if one has
	bool (*put)(uint8_t c);  // send one; false: no room now (asked again later)
	// The line the program set: baud, data bits 5-8, parity 'N', 'E' or 'O',
	// stop bits 1 or 2; baud 0: the board's own again (a reset). NULL: the
	// line stays as it is.
	void (*line)(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits);
} trs80_serial_t;

// The printer (port F8h, bd k3o.18). Without one it is always ready, and
// what it is sent is lost.
typedef struct {
	bool (*ready)(void);    // it would take a byte now
	void (*put)(uint8_t c); // only when ready
} trs80_printer_t;

// The serial port and the printer, or none (NULL). They stay through a reset
// and trs80_start; another serial port is a new UART, as after a reset.
// Between runs, at any time.
void trs80_set_serial(const trs80_serial_t *serial);
void trs80_set_printer(const trs80_printer_t *printer);

// The board's clock (datetime.h's seconds) for LDOS and LS-DOS at their start,
// false while its time is not known: they ask then. Ours, not a Model 4's (bd
// 9cf.4): where the built-in disks' start-up looked whether to ask for the
// date, and for the time, it reads a port of these instead (lib/misosys/
// clock-*.fix), and the machine puts the clock's into the system's memory. It
// stays through a reset and trs80_start; NULL: none.
#define TRS80_PORT_CLOCK 0xb8 // LS-DOS's date and time, LDOS's date and time
void trs80_set_clock(bool (*clock)(uint32_t *secs));
bool trs80_wall_clock(uint32_t *secs); // that clock's; false also without one

// The one-bit speaker (port 90h, bd k3o.7) and the cassette output, which
// games play through (port FFh, bd k3o.34): s
// (speaker.h, initialized) gets their level together, silent after a reset.
// NULL: none. It stays, as the printer.
struct speaker;
void trs80_set_speaker(struct speaker *s);
// Whether the cassette output is heard with the cassette's motor on too, as
// CSAVE has it (bd k3o.35); not, until set. With the motor off it always is.
void trs80_set_tape_sound(bool heard);

// The CPU's speed: the program's choice, 2.03 or 4.06 MHz (0, the default), or
// khz whatever it chooses, or as fast as it goes. The clock's interrupts and
// the picture's keep their rate. It stays through a reset and trs80_start.
#define TRS80_SPEED_OWN 0u
#define TRS80_SPEED_FREE UINT32_MAX
#define TRS80_SLOW_KHZ 2028u // 2.02752 MHz
#define TRS80_FAST_KHZ 4055u // 4.05504 MHz
void trs80_set_speed(uint32_t khz);

// The speed in use, 0: as fast as it goes.
uint32_t trs80_khz(void);

#endif
