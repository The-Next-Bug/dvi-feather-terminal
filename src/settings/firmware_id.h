#ifndef FIRMWARE_ID_H
#define FIRMWARE_ID_H

// What a firmware image is (bd c0e.2): every program for the RP2350 is the
// same kind of UF2 file, so each carries its name, version and board, which
// uf2.c finds in a file and set-up's firmware update (w_firmware.c) shows before it
// replaces the one running. apps/firmware_id.c defines it, for each program
// (cmake/program.cmake). Images from before it have none.
//
// The layout is read by other versions and other programs: never change it.
// The fields are little-endian words and NUL-padded ASCII; the whole is a
// multiple of 4 bytes at a 4-byte aligned address.

#include <stdbool.h>
#include <stdint.h>

#define FIRMWARE_ID_MAGIC0 0x49465644u // "DVFI"
#define FIRMWARE_ID_MAGIC1 0x31304431u // "1D01"
#define FIRMWARE_ID_END 0x444e4549u    // "IEND"

#define FIRMWARE_ID_UPDATES 1u // flags: it can install another firmware (fwflow.h)

typedef struct {
	uint32_t magic[2];
	uint32_t flags;    // FIRMWARE_ID_UPDATES
	char name[24];     // the program: "dvi_terminal", "gfxtest". Never renamed
	char version[32];  // git describe: "v0.19.0"
	char board[40];    // boards/<board>.h
	uint32_t end;
} firmware_id_t;

_Static_assert(sizeof(firmware_id_t) == 112, "as other versions read it");

// The running program's.
extern const firmware_id_t firmware_id;

#endif
