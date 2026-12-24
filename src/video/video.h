#ifndef VIDEO_H
#define VIDEO_H

// DVI output in one of video_mode.h's modes through the RP2350 HSTX (hstx_dvi.c).
// Changed screen lines are prepared on core 0 (video_update) by the
// program's text renderer: the raster (video_raster.c) or, for guest
// programs, character cells (video_cells.c, dvt_program's TEXT_CELLS).
// Core 1 composes each scanline into RGB565 from them (with the cursor
// and the startup logo) or from a guest's video (video_set_guest), and
// the HSTX's TMDS encoder does the rest.

#include <stdbool.h>
#include <stdint.h>

#include "palette.h"
#include "screen.h"
#include "splash.h"
#include "video_mode.h"

// Use this mode (the DVI timing and the text rows' size: hstx_dvi_select,
// text_set_size), raise the core
// voltage, set the clocks and set up the HSTX. Call before any peripheral
// that depends on clk_sys/clk_peri (e.g. the UART) is initialized.
void video_init(video_mode_t mode);

// Change the mode (bd c0e.5.3), from core 0's main loop: the signal goes off
// for half a second, as if the cable were pulled, and comes back in the new
// mode, which the monitor may take seconds to show (or not show at all: ask
// for a key, and go back without one, displayask.h); 3 s later it starts a
// second time, as after a wake. Returns as soon as the screen is
// rendered for the new mode, before the signal is back. A guest is taken
// off (its picture was placed for the old size): set it again. Not while
// the splash shows.
void video_set_mode(video_mode_t mode);

// The mode in use.
video_mode_t video_mode(void);

// Show the screen's palette indices in these colors (RGB565; see
// palette_build) from the next frame, without re-rendering anything. Call
// before video_start too (until then nothing is shown in them). From core
// 0's main loop: it may wait up to a frame for core 1 to take the previous
// table.
void video_set_palette(const uint16_t colors[PALETTE_SIZE]);

// Turn the DVI signal off (blank.h), or on again. Off, there is no signal
// at all, so the monitor can power down (backlight included); back on, it
// has to resync, which takes it a few seconds. The screen goes on being
// updated underneath, and core 1 keeps frame time, so video_set_palette and
// video_splash do not wait for good.
void video_set_blank(bool blank);

// Rasterize every dirty line of the screen and clear its dirty flags. Call
// from core 0 after changing the screen; changes are not shown until then.
void video_update(screen_t *screen);

// The output's active size in pixels (the mode's), from video_init on.
unsigned video_width(void);
unsigned video_height(void);

// A guest's picture (bd c0e.4.1): an emulator's video composed by core 1
// line by line from the guest's memory, with text rows of the screen
// (the status line, a menu or panel) over it (bd c0e.4.4), so nothing is
// ever drawn into guest memory. Without one (the terminal) every row is
// the screen's.
//
// Both functions run on core 1, for every frame and line the guest
// shows, so they and everything they reach must be in SRAM: no flash
// code, no const tables, no switch statements compiled to tables, no
// PSRAM. Each must be listed as a root in the program's sram_check.txt:
// scripts/check_sram_only.py cannot follow calls through a pointer.
typedef struct {
	// At the start of each frame, before its first line (may be NULL):
	// latch what must not change within a frame. frame_no counts frames.
	void (*frame)(void *ctx, uint32_t frame_no);
	// Line y (0 to video_height() - 1) into px: video_width() pixels of
	// RGB565, two to a word, the first in the low half; every pixel
	// written. prev, if not NULL, holds line y - 1 as the guest drew it
	// (NULL after a text row or at the top), so a repeated line can be
	// copied rather than drawn again. Must finish well within a line's
	// time (video_stats: cycles_budget), as must the text rows'.
	void (*line)(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);
	void *ctx;
} video_guest_t;

// Every text row: the screen's SCREEN_ROWS rows of text_row_height()
// scanlines each, from the top (24 at 600 lines: row r covers lines r * 24
// to r * 24 + 23). Lines left below the last row (5 at 480) are the
// guest's, or black.
#define VIDEO_ALL_TEXT_ROWS ((1u << SCREEN_ROWS) - 1)

// Show guest (NULL: none) from the next frame; once core 1 is running,
// returns after the last frame that used the previous one. The guest must
// outlive its use; its state may change at any time (the next line it
// composes shows the change).
void video_set_guest(const video_guest_t *guest);

// With a guest, the screen rows shown as text over it, bit r for row r
// (VIDEO_ALL_TEXT_ROWS: all, as at start); the rest are the guest's. From
// the next frame.
void video_set_text_rows(uint32_t rows);

// Programs with TEXT_CELLS only, after video_start: the text renderer's
// memory from now on (textcells.h); or a little of its own, for the last row
// only. On return core 1 has left the memory used before, and the rows are
// drawn again.
struct textcells_memory;
void video_text_memory(struct textcells_memory *memory);
void video_text_last_row(void);

// Diagnostics, collected in every build (the debug status line; VIDEO_DIAG
// prints them on UART0 too).
typedef struct {
	uint32_t frames;           // frames composed by core 1
	uint32_t max_line_cycles;  // longest scanline compose since the last call
	uint32_t late;             // scanlines not composed in time for the DMA
	uint32_t cycles_budget;    // system clock cycles per scanline
	uint32_t core1_stage;      // 1 started, 2 starting HSTX, 3 HSTX started, 4 in frame loop
	uint32_t max_render_us;    // longest row drawn by video_update (core 0) since the last call
} video_stats_t;

// Read the diagnostics and reset max_line_cycles and max_render_us.
video_stats_t video_stats(void);

// Rasterize the whole screen and launch core 1. The screen must outlive the
// program.
void video_start(screen_t *screen);
// Core 1 calls fn, again and again, while it has no line to make (NULL:
// nothing). It must return within some 2000 cycles, and like all of core
// 1's code be in SRAM and touch neither flash nor PSRAM (bd adn.6.2).
void video_set_idle(void (*fn)(void));

// Show img (see splash.h) in place of the text rows until video_splash_end;
// the status line is still the screen's. For startup, after video_start and
// before the text rows scroll (a copy of the image data goes in memory the
// text renderer lends, as core 1 must not read flash: the raster's text
// rows, the status line still in its own, last, slot; or the cells
// renderer's buffer). Returns false, showing the screen as
// before, if img cannot be shown. tint (splash_tint) gives its colors.
bool video_splash(const splash_image_t *img, const splash_tint_t *tint);

// Back to the text rows (all re-rendered).
void video_splash_end(void);

#endif
