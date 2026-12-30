#ifndef DISKSTATS_H
#define DISKSTATS_H

// How long core 0 waits for the card, for measuring (LETNIPC_DISK_STATS, bd
// adn.24): FatFs's disk_read, disk_write and disk_ioctl are wrapped by the
// linker. Everything that uses the card counts, floppies and set-up too.

#include <stddef.h>
#include <stdint.h>

// Since the last call, ms ago: for reads, writes and syncs the KB a second,
// the time core 0 stood still for them in percent, and the longest single
// call in ms; then the longest of all since the start.
void diskstats_text(char *text, size_t n, uint32_t ms);

#endif
