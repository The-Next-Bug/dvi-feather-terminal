#ifndef KEYVIEW_STORAGE_H
#define KEYVIEW_STORAGE_H

// keyview's demo storage (bd o62.4): drives and ROM slots modelled on the
// TRS-80's, for the set-up frame's Storage widget (w_storage.h), in a
// directory of its own on the card, /KEYVIEW, so the TRS-80's are never
// touched. keyview has no machine: a reset or cold boot only says so in its
// event list. Portable, so the harness runs the same.
//
// Drives 0-3 take DMK images, as the TRS-80's; 3 is "fixed" (a disk changed
// there resets the machine), to show that. ROM slots: the Model 4's ROM
// (MODEL4.ROM, not needed, so keyview starts without it) and a second, off.
// Install (the built-in disks) copies LDOS.DMK, LSDOS.DMK and MODEL4.ROM from
// the TRS-80's /TRS80, where they are on the card, and writes the default
// sets: LDOS and LSDOS, each its DOS in drive 0 with the Model 4's ROM.

#include "drives.h"
#include "romslots.h"
#include "shell.h"

#define KEYVIEW_DIR "/KEYVIEW"
#define KEYVIEW_FROM "/TRS80" // where Install copies from

extern const drives_config_t keyview_disks;
extern const shell_machine_t keyview_machine;

// Where keyview says that its machine was reset or booted cold (its event
// list); NULL: nowhere.
extern void (*keyview_machine_said)(const char *what);

#endif
