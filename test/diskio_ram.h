#ifndef DISKIO_RAM_H
#define DISKIO_RAM_H

#include <stdbool.h>
#include <stddef.h>

// Blank RAM volumes of 512-byte sectors for FatFs: drive 0 (the SD card's
// place) and drive 1 (a USB stick's).
void diskio_ram_init(size_t sectors);
void diskio_ram_free(void);
void diskio_ram_init_drive(unsigned pdrv, size_t sectors);
void diskio_ram_free_drive(unsigned pdrv);

// A copy of a drive's sectors, and the drive put back to it (the same size
// again; bd 55t: each test starts from the same card).
void diskio_ram_save(unsigned pdrv);
void diskio_ram_restore(unsigned pdrv);

// Reads of any drive fail from now on, as a card's with a bad contact.
void diskio_ram_fail_reads(bool on);

// The same for writes.
void diskio_ram_fail_writes(bool on);

// Drive 0 out of its slot, its sectors kept, or in again.
void diskio_ram_pull(bool out);

// disk_read calls since the last call.
unsigned diskio_ram_reads(void);

// The most sectors one disk_write was given since the last call.
unsigned diskio_ram_max_write(void);

#endif
