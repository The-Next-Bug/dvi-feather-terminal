#ifndef MODEL4_H
#define MODEL4_H

// The TRS-80 Model 4 (src/trs80) as a machine in the platform's shell (bd
// k3o.6): its ROM, which the user puts on the card, its directory there, its
// reset and cold boot. No disks yet (k3o.7).
//
// Portable C; main.c is the board's side, test/harness the host's.

#include <stddef.h>
#include <stdint.h>

#include "drives.h"
#include "shell.h"

extern const drives_config_t model4_disks;   // for drives_init
extern const shell_machine_t model4_machine; // for shell_config_t

// Switch it on, with this RAM (64 or 128 KB), once its ROM is loaded
// (romslots_load). clock_us: the platform's clock.
void model4_start(uint64_t (*clock_us)(void), uint8_t *ram, unsigned ram_kb);

// What it is doing, for a status line: "Model 4 (MODEL4.ROM)  64x16  2 MHz".
void model4_status(char *text, size_t n);

#endif
