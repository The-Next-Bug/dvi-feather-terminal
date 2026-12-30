#ifndef PC_DISKS_H
#define PC_DISKS_H

// What letni-pc's firmware carries for the card (diskimg.h, bd adn.19): its
// ROMs, SeaBIOS's BIOS.BIN and VGABIOS.BIN with our patches, and the disks
// BENCH, VIDTEST and DOSTEST (test/pcbench, test/pcvideo, test/dostests) and
// the floppy TOOLS (tools/). Generated (CMakeLists.txt).

#include "diskimg.h"

extern const diskimg_t pc_disks_list[];
extern const unsigned pc_disks_count;

#endif
