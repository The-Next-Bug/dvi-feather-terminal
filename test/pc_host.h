#ifndef PC_HOST_H
#define PC_HOST_H

// letni-pc's machine (src/pc) for the host tests (test_pc, test_pcvideo):
// SeaBIOS from PC_BIOS_DIR, a hard disk image on a RAM card, keys, the
// screen's text, and a model of a VGA's text picture. The clock is the
// tests' own: it moves on with every look at it, and by half a millisecond
// each pass the CPU waits in HLT.

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"
#include "pc.h"

#define PC_HOST_VRAM_MAX (256u * 1024u)

extern uint64_t pc_now_us;
// What each look at the clock adds to it: the more, the fewer instructions a
// second of the machine's time has (2: some 100 million).
extern unsigned pc_clock_step_us;
// Before pc_start: with A: and B: (drives 2 and 3), booting from A: first;
// the second hard disk (drive 1), -1 for none.
extern bool pc_floppies;
extern int pc_second;
extern uint8_t pc_sound_card; // PC_SOUND_*: pc_start's
void pc_pick_sound(uint8_t card); // from the next reset, as set-up's setting
extern uint8_t pc_vram[PC_HOST_VRAM_MAX]; // the VGA's planes: address a's byte of plane p at a * 4 + p
extern char pc_text[PC_ROWS * (PC_COLS + 1) + 1]; // pc_run_until's last screen

// Its memory and ROMs, before anything else; false: a ROM is missing.
bool pc_host_begin(void);
void pc_host_end(void);

// A RAM card with one image, mounted as drive 0: sectors sectors, the first
// one boot; or the file at path, as name.
void pc_card(const uint8_t *boot, uint32_t sectors);
bool pc_card_image(const char *path, const char *name);

// The same with an image of many sectors, zeros but for the first; its card
// takes memory only where it is written.
void pc_card_large(const uint8_t *boot, uint32_t sectors);

// Another image on the card, into a drive (0, 1: C:, D:; 2, 3: A:, B:).
void pc_add_image(unsigned drive, const char *name, const uint8_t *data, uint32_t size);

// Switch the machine on with drive (0; -1: none), its picture 800x600;
// with vram_size bytes of video memory, or 160 KB.
void pc_start_vram(int drive, uint32_t vram_size);
void pc_start(int drive);

// The guest's memory from address a (up to 4 MB), between pc_run's.
uint8_t *pc_ram_at(uint32_t a);

// The screen's text, rows joined by newlines (pc_text's size).
void pc_screen(char *out);

// Run until the screen shows what, at most seconds of the machine's time.
bool pc_run_until(const char *what, unsigned seconds);

// A key (its HID usage) down and up.
void pc_press(uint8_t usage);

// Lines of t's picture (pc_video's) as core 1 draws them that differ from
// what a VGA would show with the planes as they are, and glyphs' rows shown
// that are not plane 2's.
unsigned pc_text_diffs(gfx_vga_text_t *t);
// The lines alone, for a t with fonts of the test's own.
unsigned pc_line_diffs(gfx_vga_text_t *t);

#endif
