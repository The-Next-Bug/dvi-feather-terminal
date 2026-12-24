#ifndef LETNIPC_H
#define LETNIPC_H

// letni-pc's program around the machine (src/pc, bd adn.4): its ROM slots
// (SeaBIOS's BIOS.BIN and VGABIOS.BIN, from /LETNIPC on the card), its
// drives (floppies A: and B:, hard disks C: and D:), its set-up, and the machine's memory.
// Portable C (the harness has it too); main.c is the board's side.
//
// The name has nothing to do with Lenti, the town in Zala County, Hungary:
// the machine was started in winter by someone who doesn't speak a word of
// Polish ("letni": summer's).

#include <stdint.h>

#include "bios.h"
#include "drives.h"
#include "gfx.h"
#include "hidkeys.h"
#include "hidmouse.h"
#include "keyroute.h"
#include "shell.h"

#define LETNIPC_ROM_BASE 0xc0000u // the ROM space: C0000h-FFFFFh
#define LETNIPC_ROM_SPACE 0x40000u
#define LETNIPC_UNIT_A 0x00 // the BIOS's numbers
#define LETNIPC_UNIT_B 0x01
#define LETNIPC_UNIT_C 0x80
#define LETNIPC_UNIT_D 0x81
#ifndef LETNIPC_VRAM_SIZE // smaller in a trial (LETNIPC_CORE_SRAM)
#define LETNIPC_VRAM_SIZE 0x40000u // the VGA's planes in SRAM, all 256 KB (bd adn.5.6)
#endif

extern const drives_config_t letnipc_disks;   // for drives_init
extern const shell_machine_t letnipc_machine; // for shell_config_t
extern const bios_config_t letnipc_bios;      // its set-up
// What opens set-up while the PC runs: Ctrl+Alt+F12, at once, and F12 is
// kept from the PC (bd adn.12: Ctrl+Alt+Del is DOS's own restart).
extern const keyroute_escape_t letnipc_escape;

// Its own settings, on set-up's Machine tab: the settings store's X86
// section. Keys are never reused.
typedef struct {
	uint8_t mouse_speed; // pc_mouse_speed's eighths
	uint8_t boot;        // LETNIPC_BOOT_*
	uint8_t sound;       // pc.h's PC_SOUND_*
} letnipc_settings_t;
#define LETNIPC_KEY_MOUSE_SPEED 0x01
#define LETNIPC_KEY_BOOT 0x02
#define LETNIPC_KEY_SOUND 0x03
#define LETNIPC_BOOT_A 0 // A:, if it has a disk, then C:
#define LETNIPC_BOOT_C 1
extern letnipc_settings_t letnipc_settings; // in use

// The memory, before drives_init's users and shell_init: ram_size bytes
// (a multiple of 64 KB, 1 MB at least) of guest RAM and the ROM space's
// LETNIPC_ROM_SPACE (romslots load there). The PSRAM on the boards.
void letnipc_memory(uint8_t *ram, uint32_t ram_size, uint8_t *rom_space);

// Switch it on: once its ROMs are loaded (romslots_load). clock_us: the
// platform's clock; wall_secs: the wall clock (datetime.h's seconds), or NULL.
void letnipc_start(uint64_t (*clock_us)(void), uint32_t (*wall_secs)(void));

// Run what is due; never waits. Disks are read and written in here.
void letnipc_run(uint32_t max_us);

// A key event (a key_event_fn).
void letnipc_key(void *ctx, const key_event_t *ev);

// A mouse event (a mouse_event_fn), once it has started.
void letnipc_mouse(void *ctx, const mouse_event_t *ev);

// Its picture for an output of w x h pixels, over the bottom lines left
// for a status line where it fits. For gfx_vga_line.
gfx_vga_t *letnipc_video(unsigned w, unsigned h, unsigned bottom);

// The VGA's memory. Before the guest has started it is free for other uses.
extern uint8_t letnipc_vram[LETNIPC_VRAM_SIZE];

// Its first size bytes for set-up's text while the guest stands still
// (bd adn.30.11), and back as they were. Nobody else may read or write them
// meanwhile, core 1 included.
#define LETNIPC_LEND_MAX (20u * 1024u)
void *letnipc_vram_lend(size_t size); // LETNIPC_LEND_MAX at most
void letnipc_vram_reclaim(void);

// The guest RAM's size, for the status line.
uint32_t letnipc_ram_size(void);

#endif
