#ifndef PC_H
#define PC_H

// letni-pc's machine (bd adn.2, docs/ideas/x86.md): an AT-class PC that
// boots SeaBIOS. Its CPU is Tiny386's (lib/tiny386, vendored: a 386 by
// default), with the interrupt controllers, timer, keyboard controller,
// IDE and VGA (its registers and planes) from there too; the rest is ours,
// and as small as what the BIOS and DOS look at: CMOS and its clock, the
// VGA's picture (from the planes and the guest's fonts), the floppy controller, QEMU's firmware configuration ports
// (SeaBIOS takes the VGA BIOS from there), the POST and debug ports, the
// system control ports. The mouse is a PS/2 one with a wheel. No A20 gate
// or FPU. Sound: the speaker, and a card (pc_sb16.c, pc_opl.c).
//
// Its memory is one flat array (PSRAM on the boards): the RAM from 0 up,
// with the BIOS copied below 1 MB at each reset, as RAM (SeaBIOS writes
// there), and seen at the top of 4 GB as ROM. The VGA's planes (the video
// window, A0000-BFFFF) are in SRAM, where core 1 reads them.
//
// Time is the runner's (src/runner), free running; the devices are looked
// at between slices of instructions and every millisecond.
//
// Portable C, host-tested (test_pc); one machine per program.

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"
#include "hidkeys.h"
#include "hidmouse.h"

#define PC_BIOS_MAX 0x20000u // 128 KB: E0000-FFFFF
#define PC_RAM_MIN 0x100000u // 1 MB
#define PC_RAM_MAX 0x1000000u // 16 MB, what the CMOS tells below 16 MB and above it is not needed yet
#define PC_IDE_DRIVES 2      // the primary channel's master and slave
#define PC_SOUND_NONE 0      // the speaker only
#define PC_SOUND_ADLIB 1     // FM: 388h
#define PC_SOUND_SB16 2      // 220h, IRQ 5, DMA 1 and 5, with FM
#define PC_FLOPPIES 2        // A: and B:
#define PC_FONTS_SIZE (2u * GFX_VGA_FONT_SIZE) // pc_config_t's fonts
#define PC_COLS 80
#define PC_ROWS 60           // the text rows shown at most (8 lines each in 640x480)

typedef struct {
	uint8_t *ram;      // the guest's memory
	uint32_t ram_size; // bytes: PC_RAM_MIN .. PC_RAM_MAX, a multiple of 64 KB
	int cpu_gen;       // 3 (386), 4 (486), 5 (586); 0: 3
	// The BIOS (SeaBIOS's bios.bin): its last bytes end at 1 MB (and 4
	// GB); up to PC_BIOS_MAX bytes. Read at each reset.
	const uint8_t *bios;
	uint32_t bios_size;
	// The VGA BIOS (SeaBIOS's vgabios.bin), handed to SeaBIOS as
	// vgaroms/vgabios.bin through the firmware configuration; NULL: none.
	const uint8_t *vgabios;
	uint32_t vgabios_size;
	uint64_t (*clock_us)(void); // the platform's clock
	// The wall clock for the CMOS (datetime.h's seconds), NULL: datetime's default day.
	uint32_t (*wall_secs)(void);
	// SeaBIOS's debug output (port 402h), a character at a time; NULL: none.
	void (*debug_out)(uint8_t c);
	// The IDE drives (drives.h's numbers; -1 none): images of 512-byte
	// sectors, any size. Looked at by pc_init and each reset.
	int ide[PC_IDE_DRIVES];
	// The floppy drives (drives.h's numbers; -1 none, both for a PC without
	// them): images of 360 KB, 720 KB, 1.2 MB and 1.44 MB, changed at any
	// time. Boot from A: before C:, when it has a disk at a reset.
	int floppy[PC_FLOPPIES];
	bool boot_floppy;
	uint8_t sound_card; // PC_SOUND_*, read at a reset
	// The VGA's four planes, interleaved (lib/tiny386/vga.h), in SRAM:
	// vram_size / 4 addresses of each, up to 64 KB of each (256 KB). Less
	// holds less of each plane: what is past it reads FFh (64 KB: text
	// modes with fonts in slots 0 and 1, mode 13h; 160 KB: 640x480x16).
	uint8_t *vram;
	uint32_t vram_size; // a multiple of 4
	// PC_FONTS_SIZE bytes for packed copies of the two fonts a text mode
	// shows (bd adn.30.7), in SRAM: core 1 reads them.
	uint8_t *fonts;
} pc_config_t;

// Switch it on: memory cleared, the BIOS where it goes, the CPU at its
// reset vector. config stays in use.
void pc_init(const pc_config_t *config);

// The reset button: the memory stays. The guest's own resets (the keyboard
// controller's, ports 92h and CF9h) are done in pc_run.
void pc_reset(void);

// Run for about max_us at most; never waits.
void pc_run(uint32_t max_us);

// A key event (a key_event_fn): queued for the next pc_run.
void pc_key(void *ctx, const key_event_t *ev);

// Where the sound goes (src/sound/speaker.h, both initialized), before
// pc_init; NULL for none. The speaker's is the same on both.
struct speaker;
void pc_set_sound(struct speaker *left, struct speaker *right);
// The FM chip (src/sound/fm.h), which someone plays, and what sets its
// volume (of 256); before pc_init, NULL for none.
struct fm;
void pc_set_fm(struct fm *fm, void (*gain)(uint16_t left, uint16_t right));

// A mouse event (a mouse_event_fn): the PS/2 mouse adds up the motion and
// sends it at the rate the guest set, a change of buttons at once. Dropped
// while the guest has not turned the mouse on.
void pc_mouse(void *ctx, const mouse_event_t *ev);

// How far a USB mouse's motion moves the PC's, in eighths (8, as at the
// start: as far); what is left over goes with the next.
void pc_mouse_speed(unsigned eighths);

// The picture (text and graphics) for an output of w x h pixels, centered in
// the lines above the bottom ones (left for a status line; used too if the
// text does not fit otherwise): the guest's VGA, its planes and its fonts.
// For gfx_vga_line; pc_run keeps it up to date.
gfx_vga_t *pc_video(unsigned w, unsigned h, unsigned bottom);

// For the status line: the last POST code (port 80h), the instructions
// run since pc_init, whether the CPU waits in HLT.
uint8_t pc_post_code(void);
uint64_t pc_instructions(void);
bool pc_halted(void);

// The text memory's character at a cell of the screen (start address
// applied), for the tests; 0 outside it.
char pc_char(unsigned col, unsigned row);

// Where in plane 2 the font starts that attribute bit 3 clear (false) or set
// picks, for the tests.
uint32_t pc_font_address(bool b);

#endif
