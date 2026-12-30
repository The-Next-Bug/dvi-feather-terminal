#ifndef MAC_HOST_H
#define MAC_HOST_H

// The Macintosh (src/mac) on the host, for its tests and mac_run: its memory,
// a clock that is as fast as the host, disks in files that are never written:
// what the Mac writes stays in memory.

#include "mac.h"

extern uint8_t mac_host_ram[], mac_host_rom[], mac_host_vram[], mac_host_pram[];
extern mac_config_t mac_host;

// The LC's defaults: 4 MB, a 640x480 monitor, no disks, the PRAM cleared.
void mac_host_defaults(void);
// As on a board: free running, at about this many instructions a us, 0 for the
// LC's own speed. Before mac_init.
void mac_host_free_running(unsigned mips);
bool mac_host_load_rom(const char *path);
// A disk image on SCSI ID id: a CD if its name ends in .iso. False: errno.
bool mac_host_disk(unsigned id, const char *path);
// An empty disk in memory.
void mac_host_blank(unsigned id, uint32_t blocks);
// A disk with what was written to it, to a file.
bool mac_host_save(unsigned id, const char *path);

uint64_t mac_host_us(void);
// What the sound's DAC gets, from now on, as a WAV (32 kHz, mono): until closed
// with NULL. False: errno.
bool mac_host_wav(const char *path);
// The loudest of it since the last call, of 32767.
int mac_host_loudest(void);
void mac_host_run(uint32_t ms);
uint32_t mac_host_pixel(unsigned x, unsigned y); // 00rrggbb
bool mac_host_ppm(const char *path);

void mac_host_key(uint8_t usage, bool down);
void mac_host_type(const char *text); // ASCII, \n Return
// The mouse to a place on the screen, watching where Mac OS has it.
bool mac_host_mouse_to(int x, int y);
void mac_host_button(bool down);

#endif
