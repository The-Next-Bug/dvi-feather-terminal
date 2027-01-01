#ifndef TRS80_FREHD_H
#define TRS80_FREHD_H

// The commands FreHD has beside the hard disk controller's (bd k3o.20.4),
// ports C2h-C5h, so its programs (VHDUTL, IMPORT2, EXPORT2) run: the time, the
// hard disks' images and files. What they reach is ours: files are those in
// /XFER (src/disks/xferfile.h), images the drives' (src/disks/drives.h). A
// listing of the card's root has the hard disk images, then /XFER; "1:"
// before a name is the USB stick's /XFER, and command 40h, ours, deletes a
// file, for XCOPY, XBACKUP and XREMOVE (dos/, bd k3o.39).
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

// Starting from the hard disk (bd k3o.20.5). With an LDOS or LS-DOS system on
// hard disk 0 and no floppy disk in drive 0, a byte written to FREHD_ERROR,
// as by a ROM patched for FreHD (the machine's model), has FREHD_COMMAND read
// FEh and then a sector of code to run; TRS80_BOOT_LOADER, which that sector
// writes, the loader (trs80_boot.h). Else FFh.
#define TRS80_BOOT_LOADER 0x80

// Any ROM starts that sector if a disk in drive 0 has it: the track for
// wd1793.h's board. NULL if there is nothing to start.
const uint8_t *trs80_frehd_boot_track(unsigned *len);

// The machine's reset: what is open is closed.
void trs80_frehd_reset(void);
uint8_t trs80_frehd_in(unsigned reg);
// True if it took the card's time, as trs80_hard_out.
bool trs80_frehd_out(unsigned reg, uint8_t data);

#endif
