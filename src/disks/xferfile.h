#ifndef XFERFILE_H
#define XFERFILE_H

// The files that a machine's file commands see: one folder, /XFER, of a FatFs
// volume (0 the SD card, 1 a USB stick), 8.3 names. What CP/M's XLS and XPIP
// (xfer.h) and the TRS-80's FreHD commands (src/trs80/trs80_frehd.h) share;
// how names, records and errors cross to the machine is theirs.
// Portable C over FatFs.
//
// One file is open at a time, and one listing, which keeps its place while a
// file is open.

#include <stdint.h>

#include "ff.h"

// Open NAME.EXT in the folder (mode: FatFs's FA_*), closing the one that was;
// a mode that may create it makes the folder too.
FRESULT xferfile_open(uint8_t volume, const char *name, uint8_t mode);
FIL *xferfile_file(void); // the open one, to read, write and seek in; NULL: none
FRESULT xferfile_close(void);
// Delete it, closed first if it is the open one.
FRESULT xferfile_remove(uint8_t volume, const char *name);

// List the folder, or another one (NULL: /XFER; else "/NAME"). Next: the files
// that are not hidden; an empty name, then FR_NO_PATH, after the last.
FRESULT xferfile_list(uint8_t volume, const char *folder);
FRESULT xferfile_next(FILINFO *info);
void xferfile_list_close(void);

// Close the open file and listing: before the volume is unmounted, and when
// the machine is reset.
void xfer_reset(void);

// Drop the file and listing open on volume (the USB stick went): before it
// is unmounted. What is open on the other volume stays.
void xfer_volume_gone(uint8_t volume);

#endif
