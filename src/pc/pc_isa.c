// The machine's rarer devices, as the I/O ports the fast ones (pc.c) leave
// (bd adn.3.2): the two DMA controllers and the cards that use them. Cold
// code, called from core 0's main loop.

#include "i8257.h"
#include "pc_internal.h"

static I8257State *dma[2]; // channels 0-3 and 4-7
static uint8_t card;       // PC_SOUND_*

// Channels 0-3 at 00h-0Fh, 4-7 at C0h-DFh (every other port), their pages
// at 81h-83h, 87h and 89h-8Bh, 8Fh.
static bool is_dma(unsigned port) {
	return port < 0x10 || (port >= 0xc0 && port <= 0xdf);
}

static bool is_dma_page(unsigned port) {
	return port > 0x80 && port <= 0x8f && (0x8e8eu >> (port & 15) & 1);
}

static uint8_t dma_read(unsigned port) {
	const unsigned two = port >= 0xc0, at = two ? port - 0xc0 : port, control = 8u << two;
	return (uint8_t)(at < control ? i8257_read_chan(dma[two], at, 1) : i8257_read_cont(dma[two], at - control, 1));
}

static void dma_write(unsigned port, uint8_t value) {
	const unsigned two = port >= 0xc0, at = two ? port - 0xc0 : port, control = 8u << two;
	if (at < control) {
		i8257_write_chan(dma[two], at, value, 1);
	} else {
		i8257_write_cont(dma[two], at - control, value, 1);
	}
}

// 3F0h-3F7h but the IDE's 3F6h.
static bool is_fdc(unsigned port) {
	return port >= 0x3f0 && port <= 0x3f7 && port != 0x3f6;
}

static bool is_sb(unsigned port) {
	return card == PC_SOUND_SB16 && port >= 0x224 && port <= 0x22f && (port & 14) != 8;
}

static bool is_mpu(unsigned port) {
	return card == PC_SOUND_SB16 && (port & ~1u) == 0x330;
}

// The FM: 388h, and on the Sound Blaster 220h and 228h too.
static bool is_opl(unsigned port) {
	return (card != PC_SOUND_NONE && (port & ~1u) == 0x388) || (card == PC_SOUND_SB16 && (port & ~9u) == 0x220);
}

uint8_t pc_isa_read(unsigned port) {
	if (is_opl(port)) {
		return port & 1 ? 0xff : pc_opl_read();
	}
	if (is_sb(port)) {
		return pc_sb16_read(port);
	}
	if (is_mpu(port)) {
		return pc_mpu_read(port);
	}
	if (is_fdc(port)) {
		return pc_fdc_read(port);
	}
	if (is_dma(port)) {
		return dma_read(port);
	}
	if (is_dma_page(port)) {
		return (uint8_t)i8257_read_page(dma[port >> 3 & 1], port);
	}
	return 0xff;
}

void pc_isa_write(unsigned port, uint8_t value) {
	if (is_opl(port)) {
		pc_opl_write(port, value);
	} else if (is_sb(port)) {
		pc_sb16_write(port, value);
	} else if (is_mpu(port)) {
		pc_mpu_write(port, value);
	} else if (is_fdc(port)) {
		pc_fdc_write(port, value);
	} else if (is_dma(port)) {
		dma_write(port, value);
	} else if (is_dma_page(port)) {
		i8257_write_page(dma[port >> 3 & 1], port, value);
	}
}

void pc_isa_poll(void) {
	pc_fdc_poll();
	if (card == PC_SOUND_SB16) {
		pc_sb16_poll();
	}
	for (unsigned i = 0; i < 2; ++i) {
		if (dma[i]->status >> 4 & ~dma[i]->mask & 15) { // a channel asked for, and let
			i8257_dma_run(dma[i]);
		}
	}
}

void pc_isa_init(const pc_config_t *config) {
	for (int i = 0; i < 2; ++i) {
		dma[i] = i8257_init(i, (char *)config->ram, (long)config->ram_size);
	}
	pc_fdc_init(config->floppy, dma[0]);
	card = config->sound_card;
	pc_opl_init();
	if (card == PC_SOUND_SB16) {
		pc_sb16_init(dma[0], dma[1]);
	}
}
