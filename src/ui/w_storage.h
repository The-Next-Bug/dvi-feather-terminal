#ifndef W_STORAGE_H
#define W_STORAGE_H

// The Storage widget (bd o62.4; docs/agents/setup-ui.md): a machine's
// drives and ROMs as one widget on the set-up frame's Storage tab, as the
// Drives and ROM panels have them, over their logic (drivepanel.h,
// romslots.h, romfile.h). It is here, not in bios-ui, as bios-ui stays apart
// from the disks library.
//
//   Set               the sets on the card (SETS/<SET>.SET): a set picks the
//                     drives' disks and, where it has ROM lines, the ROMs
//   Drive <label>     the disks the drive takes, or none
//   <a ROM slot>      off, none, its default file, the ROM files on the card
//   Save as new set   a name typed, then Return saves the set
//   Remove the set    the set shown (a changed set: modified, Return saves over it)
//   Disks on the card >  a disk: rename (name, Return), delete, write protection;
//                     a blank one made (name, Return)
//   ROMs from a USB stick >  ROM files copied to the card (a folder opened)
//   The card >        install the built-in disks, format it, look at it again
//
// Left/Right pick, as any choice; Return (or F10) mounts the drives picked
// and writes ROMS.CFG; Esc asks, and leaving without saving puts the picks
// back. Everything else is written to the card at once, as it was, and Esc
// does not undo it. Closing after a fixed drive's disk changed (drives_restarts)
// resets the machine (BIOS_EVENT_RESET); after its ROMs changed, it boots cold with them
// (BIOS_EVENT_COLD_BOOT). Nothing is in the settings store: DRIVES.CFG,
// ROMS.CFG and the sets are on the card.
//
// Shown where the shell has a machine with drives (shell_machine_t): the
// shell owns the card, and gives the widget its mount panel's program.
// Portable, host-tested through the harness (keyview's demo storage).

#include "bios.h"
#include "drivepanel.h"

extern const bios_widget_t bios_storage_widget;

// The machine's mount program (its built-in disks, the card's formatting),
// from the shell once it has the card; NULL: none, and the widget is left
// out.
// busy (may be NULL) is called through long work (the hang check).
void bios_storage_init(const drivepanel_program_t *program, void (*busy)(void));

#endif
