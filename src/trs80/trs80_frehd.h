#ifndef TRS80_FREHD_H
#define TRS80_FREHD_H

// The commands FreHD has beside the hard disk controller's (bd k3o.20.4),
// ports C2h-C5h, so its programs (VHDUTL, IMPORT2, EXPORT2) run: the time, the
// hard disks' images and files. What they reach is ours: files are those in
// /XFER (src/disks/xferfile.h), images the drives' (src/disks/drives.h). A
// listing of the card's root has the hard disk images, then /XFER; "1:"
// before a name is the USB stick's /XFER.
//
// A command's status is the controller's (port CFh), which answers after one
// without a hard disk too. All of it is done within the OUT.

#include <stdbool.h>
#include <stdint.h>

// The registers, as offsets from port C0h, as trs80_hard.h's.
enum {
	FREHD_DATA = 0x2,
	FREHD_SIZE = 0x3,    // bytes to or from data, 0: 256
	FREHD_COMMAND = 0x4,
	FREHD_ERROR = 0x5,   // read: FatFs's FRESULT, or 20, the card is full
};

// The machine's reset: what is open is closed.
void trs80_frehd_reset(void);
uint8_t trs80_frehd_in(unsigned reg);
// True if it took the card's time, as trs80_hard_out.
bool trs80_frehd_out(unsigned reg, uint8_t data);

#endif
