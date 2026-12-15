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
