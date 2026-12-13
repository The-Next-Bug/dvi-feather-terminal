#ifndef TRS80_INTERNAL_H
#define TRS80_INTERNAL_H

// Between trs80.c and the machine's other parts.

#include "trs80.h"

#define TRS80_PRINTER_READY 0x30 // selected, with paper, not busy, no fault

extern uint8_t trs80_video_ram[TRS80_VIDEO_SIZE];

// Use config's memory; trs80_memory_reset before the CPU runs.
void trs80_memory_init(const trs80_config_t *config);

// Port 84h at 0.
void trs80_memory_reset(void);

// Port 84h: the map, the bank and the video page in value; a write that
// changes none of them costs nothing.
void trs80_memory_map(uint8_t value);

// Clear the RAM, the video's too.
void trs80_memory_clear(void);

// The interrupt latch (port E0h), a device's bit of it: the CPU is
// interrupted as long as one is up that the program lets through.
#define TRS80_INT_TIMER 0x04
void trs80_int(uint8_t bit, bool up);

// The same for the NMI (port E4h). The CPU takes one when the first bit let
// through comes up, and no other until all were down.
#define TRS80_NMI_INTRQ 0x80     // the disk controller is done
#define TRS80_NMI_MOTOR_OFF 0x40 // the drives' motor stopped
void trs80_nmi(uint8_t bit, bool up);

// The machine's time, also within a run.
uint64_t trs80_time_ns(void);

// The cycles it ran, likewise, those it stood waiting too at a set speed.
uint64_t trs80_cycles(void);

// The keyboard: no key down; the keys of these rows (a bit each) ORed
// together, as the CPU reads them; a timer interrupt went by.
void trs80_keyboard_init(void);
uint8_t trs80_keyboard_read(uint8_t rows);
void trs80_keyboard_tick(void);
// Whether the program sees a key down, Shift and Ctrl apart.
bool trs80_keyboard_down(void);

// The speed is to be another now, also within a run.
void trs80_speed_changed(void);
// The matrix itself, for the tests: row 0-7 has these keys down at once.
void trs80_key_row(unsigned row, uint8_t down);

#endif
