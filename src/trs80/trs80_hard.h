#ifndef TRS80_HARD_H
#define TRS80_HARD_H

// The TRS-80's hard disk controller (bd k3o.20.2): a WD1010 as Tandy's drives
// have it, at ports C0h, C1h and C8h-CFh, on the hard disk images mounted
// (src/disks, units TRS80_HARD_UNIT on). Any driver for Tandy's hard disks
// works on it. Without a hard disk nothing is there: its ports read FFh.
//
// A command is done within the OUT that starts it, or that brings the last
// byte to write, so a program that waits for the busy bit never does.
//
// Portable C, host-tested (test_trs80_hard).

#include <stdbool.h>
#include <stdint.h>

#define TRS80_HARD_DRIVES 4

// The registers, as offsets from port C0h.
enum {
	HARD_PROTECT = 0x0, // read: bit 7 drive 0 to bit 4 drive 3, bit 1 any
	HARD_CONTROL = 0x1, // 10 reset, 08 enable, 04 wait
	HARD_DATA = 0x8,
	HARD_ERROR = 0x9,   // write: precompensation, which is for nothing here
	HARD_COUNT = 0xa,
	HARD_SECTOR = 0xb,
	HARD_CYLINDER = 0xc, // 2 bytes
	HARD_SDH = 0xe,      // bits 0-2 head, 3-4 drive, 5-6 sector size (0: 256 bytes)
	HARD_STATUS = 0xf,   // write: the command
};

#define HARD_ST_BUSY 0x80
#define HARD_ST_READY 0x40
#define HARD_ST_SEEK_DONE 0x10
#define HARD_ST_DRQ 0x08
#define HARD_ST_ERROR 0x01

#define HARD_ERR_DATA 0x40
#define HARD_ERR_NOT_FOUND 0x10
#define HARD_ERR_ABORTED 0x04

// Power-on, and the machine's reset.
void trs80_hard_reset(void);

uint8_t trs80_hard_in(unsigned reg);
// True if it took the card's time: the CPU's run is to end then.
bool trs80_hard_out(unsigned reg, uint8_t data);

// The image of hard disk n: its drive (drives.h), DRIVES if there is none.
unsigned trs80_hard_drive(unsigned n);

// For FreHD's commands (trs80_frehd.h): their status, which the status register
// then has without a hard disk too, until the next reset; the disk the
// registers select; and mounting hard disk n read only, until another image
// is mounted there.
void trs80_hard_status(uint8_t status);
unsigned trs80_hard_selected(void);
void trs80_hard_protect(unsigned n, bool on);
bool trs80_hard_protected(unsigned n);
// Another number after each sector written.
uint8_t trs80_hard_writes(void);

#endif
