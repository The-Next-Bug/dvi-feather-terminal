#ifndef STAGE_H
#define STAGE_H

// The trial of the VGA's memory in the PSRAM (bd adn.30.6), built with
// LETNIPC_STAGE=1 or 2 (CMakeLists.txt): each line of the picture is copied
// from the PSRAM ahead of core 1 (gfx_stage.h), by the XIP streamer and a DMA
// channel, and counted if it comes too late, but the picture is still drawn
// from the SRAM. With 2, the guest's writes go to the PSRAM too, around the
// XIP cache, its latches are read there, and core 1 compares what came.
//
// The streamer and not plain DMA: the DMA has one read port, and a read that
// waits for the PSRAM would hold up the HSTX's channels with it. The
// streamer's FIFO asks for the DMA when a word is there.

#include <stddef.h>
#include <stdint.h>

#include "gfx.h"

// memory: size bytes of the PSRAM (cached address), on a 4 KB boundary.
// Returns its address around the cache, zeroed: the only one to use from
// here on; with LETNIPC_STAGE 2 a write by core 0 to the cached one is a crash
// report.
uint8_t *stage_init(uint8_t *memory, size_t size);

// Core 1, for the picture g (letnipc_video's): as gfx_vga_line, and between
// the lines.
void stage_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);
void stage_idle(void);

// On with the picture on the screen; off (with video_set_guest(NULL) before)
// while set-up is open: flash may be written then, and the PSRAM is away.
// Returns once no copy is running.
void stage_on(const gfx_vga_t *g);
void stage_off(void);

// LETNIPC_STAGE 2: where the guest's writes go too (lib/tiny386/vga.h), set
// before the machine starts.
extern uint8_t *vga_mirror; // NOLINT(readability-redundant-declaration): vga.h has it too

// The streamer gives way to the 386, which can starve it (Windows' start did:
// user, 2026-12-24). So with few lines ready core 1 rings a doorbell, and core
// 0 holds the 386 in an interrupt, from the SRAM, until enough are there again.

// For the status line: the counts since the last call, each after a / with the
// worst since the picture came on (set-up closed).
void stage_text(char *text, size_t n);

#endif
