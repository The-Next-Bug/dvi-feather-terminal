#ifndef STAGE_H
#define STAGE_H

// The VGA's memory in the PSRAM (bd adn.30.8): the picture's lines come from
// it into a ring in SRAM (gfx_stage.h), by the XIP streamer and a DMA channel,
// ahead of core 1, which itself never touches the PSRAM. The guest reaches it
// around the XIP cache, as the streamer does: nothing keeps the two in step
// (docs/ideas/pc-psram.md, "Keeping the two views apart").
//
// The streamer and not plain DMA: the DMA has one read port, and a read that
// waits for the PSRAM would hold up the HSTX's channels with it. The
// streamer's FIFO asks for the DMA when a word is there.
//
// The streamer gives way to the 386, which can starve it (Windows' start did:
// user, 2026-12-24). So with few lines ready core 1 rings a doorbell, and core
// 0 holds the 386 in an interrupt, from the SRAM, until enough are there again.

#include <stddef.h>
#include <stdint.h>

#include "gfx.h"

// memory: size bytes of the PSRAM (cached address), on a 4 KB boundary.
// Returns its address around the cache, zeroed: the only one to use from
// here on. A write by core 0 to the cached one is a crash report.
uint8_t *stage_init(uint8_t *memory, size_t size);

// Core 1, for the picture g (letnipc_video's): as gfx_vga_line, and between
// the lines.
void stage_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);
void stage_idle(void);

// On with the picture on the screen, just before video_set_guest shows it; off
// (with video_set_guest(NULL) before) while set-up is open. stage_off returns
// once no copy is running. Around a write to the flash it stops by itself, and
// the picture is black.
void stage_on(gfx_vga_t *g);
void stage_off(void);

// Lines shown late since the picture came on: the one above in their place.
uint32_t stage_late(void);

// For the status line of a LETNIPC_STAGE_STATS build: the counts since the last
// call, each after a / with the worst since the picture came on. ring: the
// fewest lines ready ahead; late, at: the last one's guest line; miss: lines
// dropped as the mode changed; hold: how long the 386 was held, in us.
void stage_text(char *text, size_t n);

#endif
