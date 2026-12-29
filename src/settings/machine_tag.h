#ifndef MACHINE_TAG_H
#define MACHINE_TAG_H

// The settings store's well-known tags (settings_store.h, bd o62.7;
// docs/agents/settings-flash.md). Never reused or given another meaning: a
// record written by one firmware is read by every other.
//
// The record's body holds sections, each a list (SETTINGS_LIST set): the
// platform's, one for each platform widget, read and written by every
// firmware, and the writing machine's own, SETTINGS_SECTION_MACHINE(its
// tag). A firmware skips another machine's section and drops it on save.

// The machines, 1 to 3FFEh.
#define MACHINE_TAG_Z80_CPM 0x0001  // the terminal firmware: the terminal and the CP/M machine
#define MACHINE_TAG_TRS80_M4 0x0002 // the TRS-80 Model 4
#define MACHINE_TAG_KEYVIEW 0x0003
#define MACHINE_TAG_GFXTEST 0x0004
#define MACHINE_TAG_X86 0x0005 // letni-pc
#define MACHINE_TAG_MAC 0x0006 // the Macintosh LC
#define MACHINE_TAG_MAX 0x3ffe

// The platform's sections (8006h-BFFFh for later ones).
#define SETTINGS_SECTION_DISPLAY 0x8001
#define SETTINGS_SECTION_CLOCK 0x8002
#define SETTINGS_SECTION_SOUND 0x8003
#define SETTINGS_SECTION_LINE 0x8004
#define SETTINGS_SECTION_DIAG 0x8005
// A machine's own section.
#define SETTINGS_SECTION_MACHINE(tag) (0xc000u | (tag))

#endif
