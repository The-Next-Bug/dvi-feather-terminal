#ifndef ROMFILE_H
#define ROMFILE_H

// ROM files the user supplies on the card (bd c0e.8.4): an emulated machine
// whose ROMs may not be shipped (the TRS-80's) has them in its own directory
// (drives_dir). Which file is used is the user's explicit choice
// (romslots.h), never found by its contents; the size and CRC-32 only tell
// which known ROM it is, for the user to see. Portable C over FatFs,
// host-tested.

#include <stdint.h>

// A ROM the machine knows.
typedef struct {
	const char *name; // "Level II 1.3"
	uint32_t size;    // bytes
	uint32_t crc;     // CRC-32 (crc32.h), as ROM lists give it
} rom_t;

typedef enum {
	ROM_OK,
	ROM_NONE,     // no file chosen (romslots.h)
	ROM_MISSING,  // the file is not on the card
	ROM_NO_ROOM,  // it runs past the machine's address space (romslots.h)
	ROM_NO_CARD,  // no card, or no FAT file system on it
	ROM_IO_ERROR, // the card failed
} rom_result_t;

#define ROM_FILE_MAX 12 // an 8.3 name
typedef struct {
	const rom_t *rom; // which known ROM it is, NULL: none
	char file[ROM_FILE_MAX + 1]; // "" if there is none
	uint32_t size;    // the file's
	uint32_t crc;
} rom_report_t;

// File in dir: its size and checksum, and which of the known ROMs it is.
// ROM_OK also if it is none.
rom_result_t rom_identify(const char *dir, const char *file, const rom_t *known, unsigned n, rom_report_t *report);

// The first size bytes of it into buf.
rom_result_t rom_read(const char *dir, const char *file, uint8_t *buf, uint32_t size);

typedef struct {
	char name[ROM_FILE_MAX + 1];
	uint32_t size;
} rom_file_t;

// The files in dir that may be ROMs, by name: those of 1 to max_size bytes,
// but not the disk images (with the extension ext) nor *.CFG. Up to max.
unsigned rom_files(const char *dir, const char *ext, uint32_t max_size, rom_file_t *files, unsigned max);

#endif
