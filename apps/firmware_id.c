// The program's identity (firmware_id.h, bd c0e.2), compiled into each one
// by dvt_program (cmake/program.cmake), which gives DVT_PROGRAM, DVT_BOARD
// and DVT_PROGRAM_FLAGS and keeps it through --gc-sections. In flash, where
// set-up's firmware update reads it.
#include "firmware_id.h"

#include "pico.h"

#include "term_build.h"

const firmware_id_t __in_flash("firmware_id") firmware_id = {
	.magic = {FIRMWARE_ID_MAGIC0, FIRMWARE_ID_MAGIC1},
	.flags = DVT_PROGRAM_FLAGS,
	.name = DVT_PROGRAM,
	.version = TERM_BUILD_ID,
	.board = DVT_BOARD,
	.end = FIRMWARE_ID_END,
};
_Static_assert(sizeof DVT_PROGRAM <= sizeof firmware_id.name && sizeof TERM_BUILD_ID <= sizeof firmware_id.version &&
	sizeof DVT_BOARD <= sizeof firmware_id.board, "each with its NUL");
