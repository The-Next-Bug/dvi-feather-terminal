#ifndef CPMBOOT_H
#define CPMBOOT_H

// How the CP/M machine starts and stops (bd c0e.12.7, c0e.12.8): the start
// screen, which mounts the SD card and the drives as saved
// (/DISKS80/DRIVES.CFG), lists the hardware found as a PC BIOS does
// (hwlist.h) and boots from drive A after CPMBOOT_WAIT_MS or at any key but
// P, which holds the time for reading, and starts it again; with
// nothing to boot it says what to do and waits until there is a disk. And
// the notice on the console when the CPU stopped. There is no menu: the disks
// and the card are set-up's Storage tab's, with the hooks here, the reset F11
// or its Machine tab's.
// Portable C (FatFs, machine.h), host-tested; the terminal
// (apps/terminal/cpm_glue.c) runs the CPU.

#include <stdbool.h>
#include <stdint.h>

#include "drivepanel.h"
#include "hwlist.h"
#include "screen.h"

#define CPMBOOT_WAIT_MS 3000
#define CPMBOOT_ROWS (SCREEN_ROWS - 1) // all but the status line

typedef struct {
	screen_t *screen;
	const char *title; // the first line
	const char *crash; // what the last run ended with, or NULL
	hwlist_fn hardware; // with the card and the drives
	const char *(*card_info)(void); // the card the last mount found, "SDHC, 7.4 GB"; NULL: none
	const char *card_pins;          // said when there is none
	void (*write)(const char *text); // to the console (\r\n line ends)
} cpmboot_config_t;

// The machine's card (diskcard.h) set up, nothing mounted: for set-up's
// Storage tab in terminal mode, where the machine does not run. config stays
// in use.
void cpmboot_card(const cpmboot_config_t *config);

// Mount the card and the drives, and show the start screen. config stays in
// use; now_ms: a millisecond clock.
void cpmboot_init(const cpmboot_config_t *config, uint32_t now_ms);

// The start screen, its time from the top: at start, after a reset with
// nothing in drive A, and when SET-UP closes over it.
void cpmboot_show(uint32_t now_ms);

// Whether it is up; it ends when the caller boots (cpmboot_boots, or a reset).
bool cpmboot_shown(void);
void cpmboot_end(void);

// Each main-loop pass while it is up and SET-UP is not; key: the first byte of
// one that came, or CPMBOOT_NO_KEY. True: boot now.
#define CPMBOOT_NO_KEY (-1)
bool cpmboot_poll(int key, uint32_t now_ms);

// The CPU stopped: why, and what can be done now, on the console.
void cpmboot_stopped(const char *reason);

// The drives' logic for the CP/M machine (drivepanel_open), once cpmboot_init
// or cpmboot_card ran.
extern const drivepanel_program_t cpm_drivepanel;

#endif
