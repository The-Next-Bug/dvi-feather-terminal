// The VGA's memory in the PSRAM, and the picture from it (stage.h).

#include "stage.h"

#include <stdio.h>
#include <string.h>

#include "gfx_stage.h"
#include "hardware/dma.h"
#include "hardware/regs/m33.h"
#include "hardware/structs/mpu.h"
#include "hardware/structs/sio.h"
#include "hardware/structs/xip_aux.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "hardware/xip_cache.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#include "nvflash.h"

static void stop(void);
static void start(gfx_vga_t *g);
static void stage_quiet(bool on);

static gfx_stage_t stage;
static unsigned channel;
static uint32_t planes_at; // the memory's address for the streamer
static gfx_vga_t *volatile shown; // NULL: off
static gfx_vga_t *paused;         // what was shown before a write to the flash
static volatile bool pumping;     // core 1 is in stage_idle or stage_line

// Lines ready: fewer than HOLD_BELOW hold the 386, until there are HOLD_UNTIL,
// or HOLD_US have gone by (no picture that needs lines, or a fault).
#define HOLD_BELOW 6u
#define HOLD_UNTIL 12u
#define HOLD_US 300u
static uint32_t bell; // its doorbell's bit
static volatile uint32_t held_us;
static uint32_t frame_seen, frame_at; // core 1's: the frame being fetched, since when (us)
static struct {
	uint32_t ring, late, missed, held;
} worst; // of the half seconds since stage_on

// Core 0, below every other interrupt. Nothing here may touch the flash or the
// PSRAM: that is the point.
static void __not_in_flash_func(stage_hold)(void) {
	const uint32_t since = timer_hw->timerawl;
	sio_hw->doorbell_in_clr = bell;
	uint32_t took;
	do {
		took = timer_hw->timerawl - since;
	} while (shown && stage.ready < HOLD_UNTIL && took < HOLD_US);
	held_us += took;
}

// Core 1: hold the 386 if lines run short: while they are drawn, and between
// the frames only if the ring has not filled after a while.
static void __not_in_flash_func(ask_hold)(void) {
	const uint32_t now = timer_hw->timerawl;
	if (stage.frame != frame_seen) {
		frame_seen = stage.frame;
		frame_at = now;
	}
	if (stage.ready < HOLD_BELOW && (stage.last_line >= 0 || now - frame_at > HOLD_US)) {
		sio_hw->doorbell_out_set = bell;
	}
}

static bool __not_in_flash_func(copy_busy)(void) {
	return dma_hw->ch[channel].al1_ctrl & DMA_CH0_CTRL_TRIG_BUSY_BITS;
}

static void __not_in_flash_func(copy_fetch)(uint32_t *to, uint32_t from, unsigned n) {
	// The last copy took every word of its stream, so the FIFO is empty.
	xip_ctrl_hw->stream_addr = planes_at + from * 4u;
	xip_ctrl_hw->stream_ctr = n;
	dma_hw->ch[channel].write_addr = (uintptr_t)to;
	dma_hw->ch[channel].al1_transfer_count_trig = n;
}

#define GUARD_REGION 7u // the SDK's stack guards, if on, take 0

// No line of the memory is in the cache after stage_init. A cached write would
// bring one in, and lose pixels when it goes out again; the MPU cannot forbid
// the reads.
static void guard(size_t size) {
	mpu_hw->ctrl = 0;
	mpu_hw->mair[0] = 0x44; // normal memory; the XIP cache is no part of it
	mpu_hw->rnr = GUARD_REGION;
	mpu_hw->rbar = planes_at | 2u << M33_MPU_RBAR_AP_LSB | M33_MPU_RBAR_XN_BITS; // privileged code reads only
	mpu_hw->rlar = ((planes_at + size - 1u) & M33_MPU_RLAR_LIMIT_BITS) | M33_MPU_RLAR_EN_BITS;
	__dmb();
	mpu_hw->ctrl = M33_MPU_CTRL_PRIVDEFENA_BITS | M33_MPU_CTRL_ENABLE_BITS;
	__dsb();
	__isb();
}

uint8_t *stage_init(uint8_t *memory, size_t size) {
	uint8_t *around = memory + (XIP_NOCACHE_NOALLOC_BASE - XIP_BASE);
	// What the cache holds of it goes out before the first write around it
	// (docs/ideas/pc-psram.md, "Keeping the two views apart").
	const uint32_t irq = save_and_disable_interrupts();
	xip_cache_clean_all();
	restore_interrupts(irq);
	memset(around, 0, size);
	planes_at = (uint32_t)(uintptr_t)memory;
	guard(size);

	channel = (unsigned)dma_claim_unused_channel(true);
	dma_channel_config c = dma_channel_get_default_config(channel);
	channel_config_set_read_increment(&c, false);
	channel_config_set_write_increment(&c, true);
	channel_config_set_dreq(&c, DREQ_XIP_STREAM);
	dma_channel_configure(channel, &c, stage.slots, &xip_aux_hw->stream, 0, false);
	while (!(xip_ctrl_hw->stat & XIP_STAT_FIFO_EMPTY_BITS)) {
		(void)xip_ctrl_hw->stream_fifo;
	}
	nvflash_set_quiet(stage_quiet);

	const int n = multicore_doorbell_claim_unused(1u << 0, true);
	bell = 1u << n;
	const uint irq_bell = multicore_doorbell_irq_num((uint)n);
	irq_set_exclusive_handler(irq_bell, stage_hold);
	irq_set_priority(irq_bell, PICO_LOWEST_IRQ_PRIORITY);
	irq_set_enabled(irq_bell, true);
	return around;
}

void __not_in_flash_func(stage_idle)(void) {
	pumping = true;
	__dmb(); // stop looks at it after clearing shown
	if (shown) {
		gfx_stage_pump(&stage, timer_hw->timerawl);
		ask_hold();
	}
	pumping = false;
}

void __not_in_flash_func(stage_line)(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_vga_t *g = ctx;
	pumping = true;
	__dmb();
	if (shown) {
		gfx_stage_line(&stage, px, prev, y, timer_hw->timerawl);
		ask_hold();
	} else {
		for (unsigned i = 0; i < g->text.place.out_w / 2u; ++i) {
			px[i] = 0;
		}
	}
	pumping = false;
}

static void __not_in_flash_func(stop)(void) {
	shown = NULL;
	__dmb();
	while (pumping || copy_busy()) {
		tight_loop_contents();
	}
}

static void __not_in_flash_func(start)(gfx_vga_t *g) {
	const uint32_t late = stage.late, missed = stage.missed;
	gfx_stage_start(&stage, g, copy_busy, copy_fetch);
	stage.late = late;
	stage.missed = missed;
	__dmb();
	shown = g;
}

// nvflash.h: core 0, its interrupts off.
static void __not_in_flash_func(stage_quiet)(bool on) {
	if (on) {
		paused = shown;
		stop();
	} else if (paused) {
		start(paused);
	}
}

void stage_on(gfx_vga_t *g) {
	stop();
	stage.late = stage.missed = 0;
	memset(&worst, 0, sizeof worst);
	worst.ring = GFX_STAGE_SLOTS;
	start(g);
}

void stage_off(void) {
	stop();
}

uint32_t stage_late(void) {
	return stage.late;
}

#if LETNIPC_STAGE_STATS
// The count since the last call: a stage_on begins them at 0 again.
static uint32_t since(uint32_t now, uint32_t *last, uint32_t *most) {
	const uint32_t n = now >= *last ? now - *last : now;
	*last = now;
	*most = n > *most ? n : *most;
	return n;
}

void stage_text(char *text, size_t n) {
	static uint32_t late, missed, held;
	const uint32_t least = stage.least;
	stage.least = GFX_STAGE_SLOTS;
	worst.ring = least < worst.ring ? least : worst.ring;
	const uint32_t l = since(stage.late, &late, &worst.late), m = since(stage.missed, &missed, &worst.missed);
	const uint32_t h = since(held_us, &held, &worst.held);
	snprintf(text, n, "ring %lu/%lu late %lu/%lu miss %lu/%lu hold %lu/%lu", (unsigned long)least,
		(unsigned long)worst.ring, (unsigned long)l, (unsigned long)worst.late, (unsigned long)m,
		(unsigned long)worst.missed, (unsigned long)h, (unsigned long)worst.held);
}
#endif
