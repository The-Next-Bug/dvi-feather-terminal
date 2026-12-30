#ifndef MACLC_H
#define MACLC_H

// The mac program around the machine (src/mac, bd isx.4): its ROM slot
// (MACLC.ROM, from /MAC on the card), its seven SCSI disks, its parameter RAM
// in a file, its set-up and its picture. Portable C (the harness has it too);
// main.c is the board's side.

#include <stdint.h>

#include "bios.h"
#include "drives.h"
#include "gfx.h"
#include "hidkeys.h"
#include "hidmouse.h"
#include "keyroute.h"
#include "mac.h"
#include "shell.h"

#define MACLC_RAM_MIN (4u << 20)
#define MACLC_RAM_MAX (6u << 20) // the LC's own next size is 10 MB

extern const drives_config_t maclc_disks;   // for drives_init
extern const shell_machine_t maclc_machine; // for shell_config_t
extern const bios_config_t maclc_bios;      // its set-up
// What opens set-up while the Mac runs: Ctrl+Alt+F12, as letni-pc's.
extern const keyroute_escape_t maclc_escape;

// Its own settings, on set-up's Machine tab: the settings store's MAC section.
// Keys are never reused.
typedef struct {
	uint8_t ram_mb;      // 2, 4 or 6: at most what there is
	uint8_t speed;       // MACLC_SPEED_*
	uint8_t mouse_speed; // eighths of the USB mouse's motion
} maclc_settings_t;
#define MACLC_KEY_RAM 0x01
#define MACLC_KEY_SPEED 0x02
#define MACLC_KEY_MOUSE_SPEED 0x03
#define MACLC_KEY_LINE_USE 0x04 // the Line widget's Use row: MACLC_USE_*
#define MACLC_USE_MODEM 0   // the modem port
#define MACLC_USE_PRINTER 1 // the printer port: AppleTalk
#define MACLC_SPEED_FULL 0 // as fast as it goes
#define MACLC_SPEED_LC 1   // the LC's 16 MHz at most
extern maclc_settings_t maclc_settings; // in use

// The memory, before drives_init's users and shell_init: ram_size bytes of RAM,
// the ROM's MAC_ROM_SIZE (romslots load there) and the picture's MAC_VRAM_SIZE,
// on a board at its address around the cache (stage.h).
void maclc_memory(uint8_t *ram, uint32_t ram_size, uint8_t *rom, uint8_t *vram);

// What is on its modem port, before maclc_start; NULL: nothing.
void maclc_serial(const mac_serial_t *serial);
// The same for its printer port.
void maclc_localtalk(const mac_localtalk_t *localtalk);
// Whether set-up has the line, a WiFi modem's, for that.
bool maclc_appletalk(void);

// Switch it on: once its ROM is loaded (romslots_load).
void maclc_start(uint64_t (*clock_us)(void), uint32_t (*wall_secs)(void));

// Run what is due; never waits. Disks are read and written in here.
void maclc_run(uint32_t max_us);

void maclc_key(void *ctx, const key_event_t *ev);
void maclc_mouse(void *ctx, const mouse_event_t *ev);

// Its picture for an output of w x h pixels, over the bottom lines left for a
// status line where it fits; its own last lines are lost where not.
gfx_vga_t *maclc_video(unsigned w, unsigned h, unsigned bottom);

// The RAM it runs with, for the status line.
uint32_t maclc_ram_size(void);

#endif
