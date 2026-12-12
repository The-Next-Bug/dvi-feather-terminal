#ifndef MONITOR_H
#define MONITOR_H

// The Z80 machine's monitor: the menu shown in CP/M mode before booting and
// when the CPU stops. It mounts the SD card and the drives as saved
// (/DISKS80/DRIVES.CFG), boots and runs the speed test. The work on disks
// and the card is the Drives panel's (bd c0e.10.5), with the hooks here.
// Portable C (FatFs, machine.h), host-tested; the terminal
// (apps/terminal/cpm_glue.c) feeds it keys and runs the CPU when it says
// so.
//
// Keys are the bytes a VT100 keyboard sends; escape sequences are ignored.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "drivepanel.h"
#include "ff.h"

#define MONITOR_AUTOBOOT_MS 3000

typedef struct {
	void (*write)(const char *text); // to the console (\r\n line ends)
	// The card found by the last mount, e.g. "SDHC, 7.4 GB"; NULL: no card.
	const char *(*card_info)(void);
	// The card's pins, shown when none is found (NULL: not shown).
	const char *card_pins;
	// What the USB host sees, shown under the card (NULL: no USB host).
	const char *(*usb_info)(void);
} monitor_platform_t;

typedef enum {
	MONITOR_NONE,
	MONITOR_RUN, // run the CPU (booted or resumed) until it stops
} monitor_action_t;

// Mount the card, read the drive assignments and show the menu. With
// autoboot, boot from drive A after MONITOR_AUTOBOOT_MS unless a key is
// pressed first (now_ms: a millisecond clock).
void monitor_start(const monitor_platform_t *platform, bool autoboot, uint32_t now_ms);

// The CPU stopped (reason from machine_stop_reason) or was interrupted
// (reason NULL, from SET-UP): show the menu, with resume offered if the CPU
// can carry on.
void monitor_enter(const char *reason, bool can_resume);

// SET-UP closed over the monitor, or stops the CPU, after its Drives panel
// changed the drives: show the menu again as they are now. restart: disks
// were replaced or are gone, so there is nothing to resume.
void monitor_drives_changed(bool restart);

monitor_action_t monitor_key(uint8_t c, uint32_t now_ms);

// The Drives panel for the CP/M machine (drivepanel_open), once
// monitor_start ran.
extern const drivepanel_program_t monitor_drivepanel;

// The SD card's file system object (FatFs volume 0), mounted by the
// monitor. Terminal mode has no monitor, so SET-UP's firmware panel mounts
// the card with it while open: one FATFS (~560 bytes of SRAM) for both.
FATFS *monitor_card_fs(void);
monitor_action_t monitor_tick(uint32_t now_ms);

#endif
