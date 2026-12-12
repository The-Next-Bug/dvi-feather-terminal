#include "cpmdisks.h"

static const drives_geometry_t geometry[] = {
	[DRIVES_FLOPPY - 1] = DRIVES_GEOMETRY("8\" floppy", "FD", 77, 1, 26, DRIVES_SECTOR, 1, false),
	[DRIVES_HD4 - 1] = DRIVES_GEOMETRY("4 MB disk", "4MB", 255, 1, 128, DRIVES_SECTOR, 1, false),
	[DRIVES_HD8 - 1] = DRIVES_GEOMETRY("8 MB disk", "8MB", 256, 1, 255, DRIVES_SECTOR, 1, false),
};

// Any disk in any drive: the BIOSes ask for the format after each mount.
static const drives_slot_t slots[] = {
	{"A", DRIVES_TAKES_ANY, .unit = 0, .image = "CPM22"},
	{"B", DRIVES_TAKES_ANY, .unit = 1, .image = "Z80TESTS"},
	{"C", DRIVES_TAKES_ANY, .unit = 2},
	{"D", DRIVES_TAKES_ANY, .unit = 3},
	{"E", DRIVES_TAKES_ANY, .unit = 4},
	{"F", DRIVES_TAKES_ANY, .unit = 5},
	{"G", DRIVES_TAKES_ANY, .unit = 6},
	{"H", DRIVES_TAKES_ANY, .unit = 7},
};

const drives_config_t cpm_disks = {
	.dir = "/DISKS80",
	.ext = "DSK",
	.drives = sizeof slots / sizeof slots[0],
	.formats = sizeof geometry / sizeof geometry[0],
	.blank = 0xe5, // an erased CP/M directory and data
	.geometry = geometry,
	.slots = slots,
};
