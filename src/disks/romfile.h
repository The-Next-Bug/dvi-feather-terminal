#ifndef ROMFILE_H
#define ROMFILE_H

// ROMs the user supplies on the card (bd c0e.8.4): an emulated machine
// whose ROMs may not be shipped (the TRS-80's) looks for them in its own
// directory (drives_dir) and knows them by size and CRC-32, whatever the
// files are called. Portable C over FatFs, host-tested.

#include <stddef.h>
#include <stdint.h>

// A ROM the machine can use.
typedef struct {
	const char *name; // "Level II 1.3"
	uint32_t size;    // bytes
	uint32_t crc;     // CRC-32 (crc32.h), as ROM lists give it
} rom_t;

typedef enum {
	ROM_LOADED,
	ROM_MISSING,  // no file of a known ROM's size
	ROM_UNKNOWN,  // such files, but none is a known ROM (the report has one)
	ROM_NO_CARD,  // no card, or no FAT file system on it
	ROM_IO_ERROR, // the card failed
} rom_result_t;

typedef struct {
	const rom_t *rom; // what was loaded, NULL if nothing
	char file[13];    // its file, or an unknown one; "" if none
	uint32_t crc;     // that file's
} rom_report_t;

// Load the first of the n known ROMs that is in dir (so list the preferred
// version first) into buf, which has room for the largest of them; what is
// in buf is only good after ROM_LOADED.
rom_result_t rom_load(const char *dir, const rom_t *known, unsigned n, uint8_t *buf, rom_report_t *report);

// The result in a line for the user, what naming the ROM ("Model III ROM"):
// "Model III ROM: none in /TRS80".
void rom_message(char *text, size_t size, const char *what, const char *dir, rom_result_t result,
	const rom_report_t *report);

#endif
