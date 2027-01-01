#ifndef WD1793_H
#define WD1793_H

// The Model 4's floppy disk controller (bd k3o.9; docs/ideas/trs80.md,
// section 2): a WD1793 and its drive select port, with the drives of
// drives.h, four at most, whose images are DMKs. Nothing in it knows the
// Z80: the machine gives it the time and takes its interrupts
// (wd1793_board_t).
//
// The order of things is the chip's, the times are not: a seek takes as
// long wherever it goes, and within a sector the next byte is there as soon
// as the last one is taken. Programs that work with any drive work with it.
// The index hole does pass at 300 turns a minute, and Read Address waits
// for the next sector to come by.
//
// Not there: Force Interrupt on a drive that gets ready or not ready.
//
// Portable C, host-tested (test_wd1793).

#include <stdbool.h>
#include <stdint.h>

#define WD1793_DRIVES 4
#define WD1793_TICK_HZ 60 // wd1793_tick calls a second

typedef struct {
	uint64_t (*now_ns)(void);   // the machine's time
	void (*after)(uint32_t ns); // call wd1793_due once, ns from now: instead of the call still to come
	void (*cancel)(void);       // not any more
	void (*intrq)(bool up);     // the chip's interrupt output
	void (*motor)(bool on);     // the drives' motor
	// A disk of one track, write protected, in drive 0 while there is no
	// other: its DMK track, len bytes; NULL: none. To start a system from
	// elsewhere (trs80_frehd.h). NULL itself: never.
	const uint8_t *(*boot_track)(unsigned *len);
} wd1793_board_t;

// The reset button, and power-on; board stays in use. Without a disk in
// drive 0 there is no controller until the next one (wd1793_present): so the
// ROM goes on to BASIC, and does not wait for a disk.
void wd1793_reset(const wd1793_board_t *board);
bool wd1793_present(void);

// The chip's registers as their ports are: 0 status and command, 1 track, 2
// sector, 3 data.
uint8_t wd1793_read(unsigned reg);
void wd1793_write(unsigned reg, uint8_t value);

// The drive select port: bits 0-3 a drive, which also keeps the motor on for
// two seconds more, 4 the side, 5 the precompensation (nothing here), 6 the CPU waits until the chip has
// a byte or is done, 7 double density.
void wd1793_select(uint8_t value);
// Whether it has to wait: then the time up to the call asked for by after
// passes at once, and wd1793_due comes now. Ask again after it.
bool wd1793_waits(void);

void wd1793_due(void);

// WD1793_TICK_HZ times a second, in the machine's time.
void wd1793_tick(void);

#endif
