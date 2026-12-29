// HSTX DVI output. The HSTX setup, the command lists and the DMA ping-pong
// follow Raspberry Pi's pico-examples hstx/dvi_out_hstx_encoder
// (BSD-3-Clause, Copyright (c) 2024 Raspberry Pi (Trading) Ltd.).

#include "hstx_dvi.h"

#include "board.h"

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pll.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/structs/pads_bank0.h"
#include "hardware/vreg.h"

// The modes (hstx_dvi_select). In SRAM, as hstx_timing: chosen before the
// clock change, when check_sram_only.py allows no flash reads. Every
// pll_khz must come out of the 12 MHz crystal exactly (hstx_clock).
static hstx_timing_t modes[VIDEO_MODES] = {
	// What libdvi's dvi_timing_800x600p_60hz sends (and monitors took from
	// PicoDVI): VESA's except a 44-pixel front porch and negative syncs.
	[VIDEO_MODE_800X600] = { 44, 128, 88, 800, 1, 4, 23, 600, false, false, 400000, BOARD_SYS_KHZ },
	// CVT reduced blanking 1024x600 60 Hz (+hsync, -vsync; 10 lines of
	// vsync: no standard aspect ratio): 1184 x 619 at 44 MHz, 60.03 Hz.
	// The panels' own 1344 x 635 at 51.2 MHz (clk_hstx 256 MHz) gave a
	// desktop monitor static, and at clk_sys 512 MHz the Frankless showed
	// nothing at 1.30 V (bd cpx.4). clk_sys 432 MHz needed 1.35 V and then
	// went without a picture after waking (cpx.5); with qur.22's compose
	// core 1 took 42% of a 132-column line at 432, 49% at 384.
	[VIDEO_MODE_1024X600] = { 48, 32, 80, 1024, 3, 10, 6, 600, true, false, 440000, BOARD_SYS_KHZ },
	// VGA's (VESA DMT): 800 x 525, -hsync -vsync. Its 25.175 MHz is out of
	// the PLL's reach; 25.2 MHz is 0.1% fast, 60.00 Hz.
	[VIDEO_MODE_640X480] = { 16, 96, 48, 640, 10, 2, 33, 480, false, false, 252000, BOARD_SYS_KHZ },
	// VGA's text timing: 900 x 449, -hsync +vsync (the polarity told old
	// monitors 400 lines from 480); 28.32 MHz for 28.322, 70.08 Hz.
	[VIDEO_MODE_720X400] = { 18, 108, 54, 720, 12, 2, 35, 400, false, true, 283200, BOARD_SYS_KHZ },
	// CEA-861 480p (VIC 2, 3): 858 x 525 at 27 MHz, 59.94 Hz, both syncs
	// negative, as 576p (VIC 17, 18): 864 x 625, 50 Hz.
	[VIDEO_MODE_720X480] = { 16, 62, 60, 720, 9, 6, 30, 480, false, false, 270000, BOARD_SYS_KHZ },
	[VIDEO_MODE_720X576] = { 12, 64, 68, 720, 5, 5, 39, 576, false, false, 270000, BOARD_SYS_KHZ },
};

hstx_timing_t hstx_timing =
	{ 44, 128, 88, 800, 1, 4, 23, 600, false, false, 400000, BOARD_SYS_KHZ }; // until selected

void hstx_dvi_select(video_mode_t mode) {
	hstx_timing = modes[(unsigned)mode < VIDEO_MODES ? mode : VIDEO_MODE_800X600];
}

volatile uint32_t hstx_dvi_frames;

// TMDS control symbols for C1 C0 = 00, 01, 10, 11. Lane 0 carries vsync
// (C1) and hsync (C0); the other lanes send 00.
static uint16_t tmds_ctrl[4] = { 0x354, 0x0ab, 0x154, 0x2ab };

#define HSTX_CMD_RAW_REPEAT (0x1u << 12)
#define HSTX_CMD_TMDS (0x2u << 12)

// Command lists, built for the timing by hstx_dvi_init. A blanking line is
// raw control symbols; an active line is its blanking then a TMDS command
// for the pixels, which follow as the next DMA transfer.
//
// A list's transfer ends once its last word is in the FIFO (8 words), and the
// other channel starts at once: dma_irq must have reloaded it by then. After
// a line of pixels the FIFO holds 16 of them, 0.4 us: a list of 7 to 9 words
// was all in by then, some 140 cycles. The blanking line after the picture
// reloaded too late sends a line's worth of whatever follows the buffer as
// commands, and the HSTX does not find its place again (bd adn.30.13). So each
// list ends in one blanking part sent as PIECES repeats, which makes it too
// long for the FIFO: its end waits for the sync pulse, 2 us or more.
#define PIECES 5
#define BLANK_WORDS (4 + 2 * PIECES)
#define ACTIVE_WORDS (BLANK_WORDS + 1)
// Vsync changes with the hsync pulse's leading edge, as CEA-861 and VESA have it,
// not at the line's start, the front porch: an mClassic scaler rolled the picture
// then (bd 7oa). So a line's front porch still has the line before's level.
static uint32_t blank_list[4][BLANK_WORDS]; // blank_of
static uint32_t active_list[ACTIVE_WORDS];

// Interrupt state; everything it reads is in SRAM.
static uint dma_ch[2];
static uint next_ch;     // index into dma_ch of the channel to reload next
static uint line;        // line of the frame the next reload is for
static bool pixels_next; // within an active line: its pixels are next
static uint v_sync_start, v_sync_end, v_active_start, v_total, pixel_words;
static hstx_line_fn line_fn;
static uint32_t csr_on; // the HSTX's CSR while it runs (hstx_dvi_init)

static uint32_t sync_symbols(bool vsync, bool hsync) {
	return tmds_ctrl[vsync << 1 | hsync] | (uint32_t)tmds_ctrl[0] << 10 | (uint32_t)tmds_ctrl[0] << 20;
}

// The part of a line after its sync pulse, n pixels of a symbol: the last
// words of a list. Returns where they end.
static uint32_t *put_pieces(uint32_t *l, uint n, uint32_t symbols) {
	for (uint left = PIECES; left; --left) {
		const uint piece = n / left;
		*l++ = HSTX_CMD_RAW_REPEAT | piece;
		*l++ = symbols;
		n -= piece;
	}
	return l;
}

// A line's front porch, sync pulse and the n pixels after it; before: the front
// porch's vsync.
static uint32_t *put_blanking(uint32_t *l, const hstx_timing_t *t, bool before, bool vsync, uint n) {
	const bool h_idle = !t->h_positive; // the level outside the pulse
	*l++ = HSTX_CMD_RAW_REPEAT | t->h_front;
	*l++ = sync_symbols(before, h_idle);
	*l++ = HSTX_CMD_RAW_REPEAT | t->h_sync;
	*l++ = sync_symbols(vsync, !h_idle);
	return put_pieces(l, n, sync_symbols(vsync, h_idle));
}

static void build_lists(const hstx_timing_t *t) {
	const bool v_idle = !t->v_positive;
	for (uint i = 0; i < 4; ++i) {
		put_blanking(blank_list[i], t, v_idle ^ (i >> 1), v_idle ^ (i & 1u), t->h_back + t->h_active);
	}
	*put_blanking(active_list, t, v_idle, v_idle, t->h_back) = HSTX_CMD_TMDS | t->h_active;
}

// Blanking line l's list: bit 0 for one in the vsync pulse, bit 1 for one after
// such a line.
static inline __attribute__((always_inline)) const uint32_t *blank_of(uint l) {
	return blank_list[(l >= v_sync_start && l < v_sync_end) | (l > v_sync_start && l <= v_sync_end) << 1];
}

// Reload the channel that just finished with what follows the one now
// running. A frame is front porch, vsync, back porch, then active lines.
static void __not_in_flash_func(dma_irq)(void) {
	uint ch = dma_ch[next_ch];
	dma_hw->intr = 1u << ch;
	next_ch ^= 1;
	dma_channel_hw_t *c = &dma_hw->ch[ch];
	if (line < v_active_start) {
		c->read_addr = (uintptr_t)blank_of(line);
		c->transfer_count = BLANK_WORDS;
	} else if (!pixels_next) {
		c->read_addr = (uintptr_t)active_list;
		c->transfer_count = ACTIVE_WORDS;
		pixels_next = true;
		return;
	} else {
		uint y = line - v_active_start;
		if (y == 0) {
			++hstx_dvi_frames;
		}
		c->read_addr = (uintptr_t)line_fn(y);
		c->transfer_count = pixel_words;
		pixels_next = false;
	}
	if (++line == v_total) {
		line = 0;
	}
}

// Channel i starts on blanking line i (0 or 1) and chains to the other; the
// interrupt continues with line 2: the start of a frame.
static void __not_in_flash_func(setup_dma)(void) {
	for (uint i = 0; i < 2; ++i) {
		dma_channel_config c = dma_channel_get_default_config(dma_ch[i]);
		channel_config_set_chain_to(&c, dma_ch[i ^ 1]);
		channel_config_set_dreq(&c, DREQ_HSTX);
		dma_channel_configure(dma_ch[i], &c, &hstx_fifo_hw->fifo,
			blank_of(i), BLANK_WORDS, false);
	}
	next_ch = 0;
	line = 2;
	pixels_next = false;
}

// PLL_SYS at t->pll_khz and clk_hstx, half of it; nothing else runs from
// either once split_clocks is done.
static void hstx_clock(const hstx_timing_t *t) {
	uint vco, pd1, pd2;
	if (!check_sys_clock_khz(t->pll_khz, &vco, &pd1, &pd2)) {
		panic("PLL_SYS %lu kHz", (unsigned long)t->pll_khz);
	}
	// clk_hstx off while its PLL changes, then half of it.
	clock_stop(clk_hstx);
	pll_init(pll_sys, 1, vco, pd1, pd2);
	clock_configure_int_divider(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS,
		t->pll_khz * 1000u, 2);
}

// clk_sys from PLL_USB at t->sys_khz, PLL_SYS at t->pll_khz for clk_hstx
// alone (bd cpx.1, cpx.4). clk_usb and clk_adc stay at 48 MHz, divided from
// PLL_USB. clk_peri's divider has only 2 bits (1-3; an 8 wrote 0, which
// is 4: clk_peri ran at twice what the SDK computed the UART's and SPI's
// dividers from, and no card read worked), so it gets PLL_USB / 3 at most,
// up to PERI_MAX_HZ; the UART and SPI divide from what clock_get_hz says.
#define PERI_MAX_HZ 150000000u
static void split_clocks(const hstx_timing_t *t) {
	uint vco, pd1, pd2;
	uint32_t sys_hz = t->sys_khz * 1000u;
	if (sys_hz % USB_CLK_HZ || !check_sys_clock_khz(t->sys_khz, &vco, &pd1, &pd2)) {
		panic("clk_sys %lu kHz", (unsigned long)t->sys_khz);
	}
	// On the crystal while both PLLs change.
	clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLK_REF, 0, XOSC_HZ);
	pll_init(pll_usb, 1, vco, pd1, pd2);
	uint div = sys_hz / USB_CLK_HZ;
	clock_configure_int_divider(clk_usb, 0, CLOCKS_CLK_USB_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, sys_hz, div);
	clock_configure_int_divider(clk_adc, 0, CLOCKS_CLK_ADC_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, sys_hz, div);
	uint peri_div = (sys_hz + PERI_MAX_HZ - 1) / PERI_MAX_HZ;
	if (peri_div > CLOCKS_CLK_PERI_DIV_INT_BITS >> CLOCKS_CLK_PERI_DIV_INT_LSB) {
		panic("clk_peri from %lu kHz", (unsigned long)t->sys_khz);
	}
	clock_configure_int_divider(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, sys_hz, peri_div);
	hstx_clock(t);
	clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
		CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, sys_hz);
}

// What the interrupt goes by: the command lists and the frame's parts.
static void load_timing(const hstx_timing_t *t) {
	build_lists(t);
	v_sync_start = t->v_front;
	v_sync_end = v_sync_start + t->v_sync;
	v_active_start = v_sync_end + t->v_back;
	v_total = v_active_start + t->v_active;
	pixel_words = t->h_active / 2;
}

// Connect the HSTX to the pins, or leave them undriven (pads' output
// disable): to the monitor, as if the cable were pulled.
static void __not_in_flash_func(pins_connect)(bool on) {
	for (uint gpio = BOARD_HSTX_FIRST_PIN; gpio < BOARD_HSTX_FIRST_PIN + 8; ++gpio) {
		if (on) {
			hw_clear_bits(&pads_bank0_hw->io[gpio], PADS_BANK0_GPIO0_OD_BITS);
		} else {
			hw_set_bits(&pads_bank0_hw->io[gpio], PADS_BANK0_GPIO0_OD_BITS);
		}
	}
}

void hstx_dvi_init(void) {
	const hstx_timing_t *t = &hstx_timing;
	// clk_sys at 384 MHz needs more than the default core voltage. The
	// whole program runs from SRAM (COPY_TO_RAM): flash cannot keep up.
#if BOARD_CORE_MV == 1350
	vreg_disable_voltage_limit();
	vreg_set_voltage(VREG_VOLTAGE_1_35);
#else
	vreg_set_voltage(VREG_VOLTAGE_1_30);
#endif
	sleep_ms(10);
	split_clocks(t);
	load_timing(t);

	// RGB565, two pixels per word, the first in the low half. Each lane
	// takes the top NBITS + 1 bits of the rotated pixel: red (lane 2) is
	// bits 15:11, green (lane 1) 10:5, blue (lane 0) 4:0.
	hstx_ctrl_hw->expand_tmds =
		4u << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB | 8u << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB |
		5u << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB | 3u << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB |
		4u << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB | 29u << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB;
	// Pixels: two 16-bit shifts per word; control symbols: the whole word.
	hstx_ctrl_hw->expand_shift =
		2u << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB | 16u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB |
		1u << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB | 0u << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB;
	// A 10-bit symbol per 5 clk_hstx cycles, 2 bits a cycle (DDR); the clock
	// lane's period is the same 5 cycles.
	csr_on = HSTX_CTRL_CSR_EXPAND_EN_BITS | 5u << HSTX_CTRL_CSR_CLKDIV_LSB | 5u << HSTX_CTRL_CSR_N_SHIFTS_LSB |
		2u << HSTX_CTRL_CSR_SHIFT_LSB | HSTX_CTRL_CSR_EN_BITS;
	hstx_ctrl_hw->csr = 0; // on from hstx_dvi_start

	// Pins from the board header (board.h): HSTX bit n drives GPIO 12 + n.
	// The clock pair carries the clock; a data pair its lane's shift
	// register bits, the even one in the first half of each cycle and the odd
	// one in the second. The - pin is the + pin inverted, so a pair routed
	// the other way round only moves the inversion to the other pin.
	hstx_ctrl_hw->bit[BOARD_DVI_CLK_P_PIN - BOARD_HSTX_FIRST_PIN] = HSTX_CTRL_BIT0_CLK_BITS;
	hstx_ctrl_hw->bit[BOARD_DVI_CLK_N_PIN - BOARD_HSTX_FIRST_PIN] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
	static const uint8_t lane_p[3] = { BOARD_DVI_D0_P_PIN, BOARD_DVI_D1_P_PIN, BOARD_DVI_D2_P_PIN };
	static const uint8_t lane_n[3] = { BOARD_DVI_D0_N_PIN, BOARD_DVI_D1_N_PIN, BOARD_DVI_D2_N_PIN };
	for (uint lane = 0; lane < 3; ++lane) {
		uint32_t sel = (lane * 10) << HSTX_CTRL_BIT0_SEL_P_LSB | (lane * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB;
		hstx_ctrl_hw->bit[lane_p[lane] - BOARD_HSTX_FIRST_PIN] = sel;
		hstx_ctrl_hw->bit[lane_n[lane] - BOARD_HSTX_FIRST_PIN] = sel | HSTX_CTRL_BIT0_INV_BITS;
	}
	for (uint gpio = BOARD_HSTX_FIRST_PIN; gpio < BOARD_HSTX_FIRST_PIN + 8; ++gpio) {
		gpio_set_function(gpio, GPIO_FUNC_HSTX);
		// By default as PicoDVI set them: 2 mA, slew limited, input off.
		// Enough at these rates, and the 3V3 regulator stays cool.
		hw_write_masked(&pads_bank0_hw->io[gpio],
			BOARD_DVI_DRIVE << PADS_BANK0_GPIO0_DRIVE_LSB | (BOARD_DVI_SLEW_FAST ? PADS_BANK0_GPIO0_SLEWFAST_BITS : 0u),
			PADS_BANK0_GPIO0_DRIVE_BITS | PADS_BANK0_GPIO0_SLEWFAST_BITS | PADS_BANK0_GPIO0_IE_BITS);
	}

	// Undriven until whole lines go out (hstx_dvi_start): a capture card that
	// saw the clock without a picture from here on showed none at all
	// (bd 7m3). gpio_set_function connected them.
	pins_connect(false);

	for (int i = 0; i < 2; ++i) {
		dma_ch[i] = (uint)dma_claim_unused_channel(true);
	}
}

// Since the reset, which starts the timer at 0.
#define START_AFTER_US 500000u

void hstx_dvi_start(hstx_line_fn fn) {
	line_fn = fn;
	// The DMA feeds the HSTX FIFO; it must not wait behind the cores.
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
	irq_set_exclusive_handler(DMA_IRQ_0, dma_irq);
	irq_set_priority(DMA_IRQ_0, PICO_HIGHEST_IRQ_PRIORITY);
	for (int i = 0; i < 2; ++i) {
		dma_channel_set_irq0_enabled(dma_ch[i], true);
	}
	// After a restart of the board too, the signal was gone for long enough
	// to count as a pulled cable.
	while (time_us_64() < START_AFTER_US) {
		tight_loop_contents();
	}
	hstx_dvi_resume();
}

void __not_in_flash_func(hstx_dvi_stop)(void) {
	uint32_t mask = 1u << dma_ch[0] | 1u << dma_ch[1];
	irq_set_enabled(DMA_IRQ_0, false);
	// Disabled first, so aborting one does not start the other (chain).
	for (int i = 0; i < 2; ++i) {
		hw_clear_bits(&dma_hw->ch[dma_ch[i]].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
	}
	dma_hw->abort = mask;
	while (dma_hw->abort & mask) {
		tight_loop_contents();
	}
	dma_hw->intr = mask;
	// What is in the FIFO goes out (the HSTX does not pop it while off):
	// a few lines' time at most, as one word can repeat a symbol a line long.
	uint64_t until = time_us_64() + 200;
	while (!(hstx_fifo_hw->stat & HSTX_FIFO_STAT_EMPTY_BITS) && time_us_64() < until) {
		tight_loop_contents();
	}
	// No clock on the clock lane, and the pins undriven: the monitor sees
	// no signal, as with the cable pulled, rather than a stopped HSTX's
	// steady levels for as long as the screen sleeps (bd cpx.5).
	hstx_ctrl_hw->csr = 0;
	pins_connect(false);
}

void __not_in_flash_func(hstx_dvi_resume)(void) {
	setup_dma();
	hstx_ctrl_hw->csr = csr_on;
	dma_hw->intr = 1u << dma_ch[0] | 1u << dma_ch[1];
	irq_clear(DMA_IRQ_0);
	irq_set_enabled(DMA_IRQ_0, true);
	dma_channel_start(dma_ch[0]);
	// The pins once the HSTX sends whole lines, so the monitor never sees a
	// signal starting mid-line (as pico_hdmi's resync: bd cpx.5). The
	// interrupt, on this core, moves `line` on as each one is queued (a
	// line is ~32 us; 1 ms at most, so a stalled DMA cannot hang core 1).
	uint64_t until = time_us_64() + 1000;
	while (*(volatile uint *)&line < 4 && time_us_64() < until) {
		tight_loop_contents();
	}
	pins_connect(true);
}

void hstx_dvi_change(video_mode_t mode) {
	hstx_dvi_select(mode);
	hstx_clock(&hstx_timing);
	load_timing(&hstx_timing);
}

uint32_t hstx_dvi_frame_us(void) {
	const hstx_timing_t *t = &hstx_timing;
	uint32_t pixels = (uint32_t)(t->h_front + t->h_sync + t->h_back + t->h_active) *
		(t->v_front + t->v_sync + t->v_back + t->v_active);
	return (uint32_t)(pixels * 10000ull / t->pll_khz); // PLL_SYS is 10 x the pixel clock
}
