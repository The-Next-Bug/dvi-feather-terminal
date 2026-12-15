#ifndef BIOS_WIDGETS_H
#define BIOS_WIDGETS_H

// The platform's widgets (bd o62.1, o62.2; docs/ideas/bios-setup.md section
// 2): one for each piece of the board's hardware, which a firmware lists in
// its bios_config_t or leaves out, and never makes a copy of its own.

#include "bios.h"

// Main: the firmware running, its version and board (bios_board_t's
// firmware). Nothing to change.
extern const bios_widget_t bios_main_widget;

// Firmware, on the Exit tab: the update (fwflow.h) as a sub-pane. Shown
// where the board has one (bios_board_t's update).
extern const bios_widget_t bios_firmware_widget;

#endif
