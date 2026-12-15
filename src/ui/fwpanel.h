#ifndef FWPANEL_H
#define FWPANEL_H

// SET-UP's firmware update panel (U, in either mode) and the shell's (its
// menu's and start screen's U): the keys and the box over bios-ui's flow
// (fwflow.h, which installs /FIRMWARE.UF2 from the SD card or the USB
// stick). Goes with the old screens (bd o62). Portable C, host-tested; the terminal
// (src/ui/setupflow.c) opens it over SET-UP's rows, feeds it keys
// and lets it do the work from its main loop (fwpanel_run), never from
// inside the USB stack.
//
// Opened, it looks for the file on both (with it on both, S or U picks
// one), checks it (fwupdate_check), shows which firmware it is (firmware_id.h:
// it need not be the one running, this is also the way to change to another)
// and asks; Y writes it to the
// staging area with a progress bar, renames it to FIRMWARE.OLD, closes
// everything on the card and installs it (fwupdate_commit restarts the
// board). N or Escape goes back to SET-UP, as does any key after a failure.

#include <stdint.h>

#include "fwflow.h" // the flow itself, shared with bios-ui's Firmware widget
#include "screen.h"

#define FWPANEL_ROWS 10 // in a box: title line, blank, 5 text rows, blank, help, bottom line

// One key byte (an Escape sequence's ESC alone cancels: there is nothing
// else to do with arrows here).
fwpanel_action_t fwpanel_input(fwpanel_t *p, uint8_t c);

void fwpanel_draw(const fwpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);

#endif
