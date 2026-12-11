// HSTX DVI bring-up test (bd dmt.8.1): a static test pattern from
// hstx_dvi.c, to check on hardware that the HSTX drives the board's DVI
// pins, and which modes a monitor or a capture device takes (bd c0e.5.1).
//
// It starts in the build's HSTX_TEST_MODE. A key on the board's UART picks
// another mode, 1 to 6 in video_mode_t's order, and restarts the board in
// it; a reset or a power cycle comes back to the build's.
//
// The pattern, W x H in the mode's size (the line numbers at 600 lines):
//   - a 1-pixel white border: every edge pixel should be visible;
//   - from line 1: the 64 RGB222 colors, 8 x 8 tiles W / 8 wide (index =
//     row * 8 + col, 0bRRGGBB), with black gaps;
//   - from line 401: a 1-pixel checkerboard (the most TMDS transitions),
//     with a white line moving down through it once per frame: if it moves
//     smoothly, frames are not being dropped;
//   - from line 500: the four levels of red, green, blue and gray, left to
//     right in blocks W / 16 wide. A device that takes the signal for
//     limited-range RGB shows the two brightest alike, or the darkest black.
//
// The board's UART (its TX pin, 115200 8N1) prints the mode, the clocks and
// the frame count every second; the LED blinks (1 s on, 1 s off) while
// frames are being sent. Only the video is brought up (no settings, card,
// USB or dvt_system), so it is the first program to try on a new board; the
// board's early pins (early_pins.h: the USB/HDMI 5 V switch, an unused
// PSRAM's select) are set first, as the terminal sets them.

#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"

#include "early_pins.h"
#include "hstx_dvi.h"
#include "screen.h"

#ifndef HSTX_TEST_MODE
#define HSTX_TEST_MODE VIDEO_MODE_1024X600
#endif

#define WHITE RGB222(3, 3, 3)
#define BLACK RGB222(0, 0, 0)

#define TILE_TOP 1
#define TILE_ROWS 8

enum { ROW_WHITE, ROW_GAP, ROW_CHECK0, ROW_CHECK1, ROW_LEVELS, ROW_TILES, ROW_COUNT = ROW_TILES + TILE_ROWS };

// Not const and not in flash: the DMA interrupt reads them.
static uint32_t rows[ROW_COUNT][HSTX_MAX_WIDTH / 2];
// The mode's size, and where the parts of the pattern start.
static unsigned W, H;
static unsigned tile_pitch, check_top, levels_top; // a row of tiles: 2 lines of it the gap

// The mode a key picked, kept over the restart (the watchdog's scratch
// registers survive it, not a power cycle).
#define MODE_MAGIC 0x6d6f6465u // "mode"
#define MODE_SCRATCH 0

static video_mode_t start_mode(void) {
	uint32_t mode = watchdog_hw->scratch[MODE_SCRATCH + 1];
	bool picked = watchdog_hw->scratch[MODE_SCRATCH] == MODE_MAGIC && mode < VIDEO_MODES;
	watchdog_hw->scratch[MODE_SCRATCH] = 0;
	return picked ? (video_mode_t)mode : HSTX_TEST_MODE;
}

static void restart_in(unsigned mode) {
	watchdog_hw->scratch[MODE_SCRATCH + 1] = mode;
	watchdog_hw->scratch[MODE_SCRATCH] = MODE_MAGIC;
	watchdog_reboot(0, 0, 0);
	for (;;) {
		tight_loop_contents();
	}
}

static void put(uint32_t *row, unsigned x, uint8_t rgb222) {
	uint16_t *px = (uint16_t *)row;
	px[x] = hstx_rgb565(rgb222);
}

static void build_rows(void) {
	const unsigned tile_w = W / 8, level_w = W / 16;
	for (unsigned x = 0; x < W; ++x) {
		bool edge = x == 0 || x == W - 1;
		put(rows[ROW_WHITE], x, WHITE);
		put(rows[ROW_GAP], x, edge ? WHITE : BLACK);
		put(rows[ROW_CHECK0], x, edge || x & 1 ? WHITE : BLACK);
		put(rows[ROW_CHECK1], x, edge || !(x & 1) ? WHITE : BLACK);
		// 16 blocks: red 0-3, green 0-3, blue 0-3, gray 0-3.
		unsigned block = x / level_w, level = block & 3, plane = block / 4;
		uint8_t c = plane == 0 ? RGB222(level, 0, 0) : plane == 1 ? RGB222(0, level, 0)
			: plane == 2 ? RGB222(0, 0, level) : RGB222(level, level, level);
		put(rows[ROW_LEVELS], x, edge ? WHITE : c);
		// 8 tiles with a 4-px black gap on the left.
		for (unsigned r = 0; r < TILE_ROWS; ++r) {
			put(rows[ROW_TILES + r], x, edge ? WHITE : x % tile_w < 4 ? BLACK : (uint8_t)(r * 8 + x / tile_w));
		}
	}
}

static unsigned marker_y;

static const uint32_t *__not_in_flash_func(line)(unsigned y) {
	if (y == 0) {
		marker_y = check_top + hstx_dvi_frames % (levels_top - check_top);
		return rows[ROW_WHITE];
	}
	if (y == H - 1) {
		return rows[ROW_WHITE];
	}
	if (y < check_top) {
		unsigned t = y - TILE_TOP;
		return t % tile_pitch < tile_pitch - 2 ? rows[ROW_TILES + t / tile_pitch] : rows[ROW_GAP];
	}
	if (y < levels_top) {
		return y == marker_y ? rows[ROW_WHITE] : rows[y & 1 ? ROW_CHECK1 : ROW_CHECK0];
	}
	return rows[ROW_LEVELS];
}

int main(void) {
	early_pins_init();
	hstx_dvi_select(start_mode());
	hstx_dvi_init();
	// After the clock change: the UART's divisor depends on clk_peri.
	stdio_init_all();
#ifdef PICO_DEFAULT_LED_PIN
	gpio_init(PICO_DEFAULT_LED_PIN);
	gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
#endif

	const hstx_timing_t *t = &hstx_timing;
	W = t->h_active;
	H = t->v_active;
	tile_pitch = H / 12;
	check_top = TILE_TOP + TILE_ROWS * tile_pitch;
	levels_top = H - H / 6;
	build_rows();
	hstx_dvi_start(line);

	unsigned h_total = t->h_front + t->h_sync + t->h_back + t->h_active;
	unsigned v_total = t->v_front + t->v_sync + t->v_back + t->v_active;
	uint32_t last = 0;
	for (unsigned s = 0;; ++s) {
		if (s % 10 == 0) {
			printf("hstx_test: keys 1 800x600, 2 1024x600, 3 640x480, 4 720x400, 5 720x480, 6 720x576\n");
		}
		absolute_time_t next = make_timeout_time_ms(1000);
		while (!time_reached(next)) {
			int key = getchar_timeout_us(10000);
			if (key >= '1' && key < '1' + VIDEO_MODES) {
				printf("hstx_test: restarting in mode %c\n", key);
				stdio_flush();
				uart_default_tx_wait_blocking();
				restart_in((unsigned)key - '1');
			}
		}
		uint32_t frames = hstx_dvi_frames;
		printf("hstx_test: %ux%u, total %ux%u, clk_sys %lu kHz, clk_hstx %lu kHz, clk_peri %lu kHz "
			"(measured), %lu frames/s, %lu frames\n",
			W, H, h_total, v_total,
			(unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_SYS),
			(unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_HSTX),
			(unsigned long)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_PERI),
			(unsigned long)(frames - last), (unsigned long)frames);
#ifdef PICO_DEFAULT_LED_PIN
		gpio_put(PICO_DEFAULT_LED_PIN, frames != last && (s & 1));
#endif
		last = frames;
	}
}
