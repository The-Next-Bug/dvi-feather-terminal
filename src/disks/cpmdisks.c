#include "cpmdisks.h"

static const drives_geometry_t geometry[] = {
	[DRIVES_FLOPPY - 1] = DRIVES_GEOMETRY("8\" floppy", "FD", 77, 1, 26, DRIVES_SECTOR, 1, false),
	[DRIVES_HD4 - 1] = DRIVES_GEOMETRY("4 MB disk", "4MB", 255, 1, 128, DRIVES_SECTOR, 1, false),
	[DRIVES_HD8 - 1] = DRIVES_GEOMETRY("8 MB disk", "8MB", 256, 1, 255, DRIVES_SECTOR, 1, false),
};

const drives_config_t cpm_disks = {
	.dir = "/DISKS80",
	.ext = "DSK",
	.drives = 8,
	.formats = sizeof geometry / sizeof geometry[0],
	.blank = 0xe5, // an erased CP/M directory and data
	.geometry = geometry,
	.defaults = {"CPM22", "Z80TESTS"},
};
