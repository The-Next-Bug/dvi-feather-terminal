#ifndef DEMOBOX_H
#define DEMOBOX_H

// The demo machine (bd c0e.10.3): made up, with what a program around a
// real one needs from the platform and nothing more. Its disks (a floppy
// drive and a fixed disk, drives.h), a ROM the user has to put on the card
// and an option ROM that may be there (romslots.h), a text screen of its
// own (gfx_cells), keys as events, a timer interrupt through the runner, and
// a one-bit speaker (speaker.h). It has no CPU: it only waits for
// interrupts, and what they do is C.
//
// The fixed disk counts how often the machine was started from it, the
// floppy keeps notes typed on the keyboard, the last NOTES of them. So a
// disk changed, a reset, a cold boot and the machine standing still under
// set-up all show. A key typed clicks, a note written plays a short tune.
//
// Portable C, host-tested (test_demobox); main.c is the board's side.

#include <stdint.h>

#include "bios.h"
#include "drives.h"
#include "gfx.h"
#include "hidkeys.h"
#include "shell.h"
#include "speaker.h"

#define DEMOBOX_COLS 80
#define DEMOBOX_ROWS 24
#define DEMOBOX_NOTES 8

// Its formats and drives' unit numbers, in demobox_disks.
enum { DEMOBOX_FLOPPY = 1, DEMOBOX_HARD };
enum { DEMOBOX_UNIT_FLOPPY = 0, DEMOBOX_UNIT_HARD = 0x80 };

extern const drives_config_t demobox_disks;   // for drives_init
extern const shell_machine_t demobox_machine; // for shell_config_t
// Its set-up (shell_config_t's bios, bd o62.12.1): the platform's widgets,
// the Storage tab (its drives and ROMs) and the Machine tab (reset, cold
// boot). Nothing of its own is saved: the store gets the platform's sections.
extern const bios_config_t demobox_bios;

// Switch it on: once its ROMs are loaded (romslots_load). clock_us: the platform's clock.
void demobox_start(uint64_t (*clock_us)(void));

// Run what is due; never waits. Disks are read and written in here.
void demobox_run(uint32_t max_us);

// A key event (a key_event_fn): only queued, for the next demobox_run.
void demobox_key(void *ctx, const key_event_t *ev);

// Its picture for an output of w x h pixels, centered over the bottom rows
// lines left free for a status line. For gfx_cells_line, until the next call
// (core 1 off it then); demobox_run keeps it up to date.
gfx_cells_t *demobox_video(unsigned w, unsigned h, unsigned bottom);

// Its speaker, for the audio (audio_attach_speaker, mixer_t); after
// demobox_start.
speaker_t *demobox_speaker(void);

// The screen's character at a cell, for the tests.
char demobox_char(unsigned col, unsigned row);

#endif
