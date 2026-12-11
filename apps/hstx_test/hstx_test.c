// HSTX DVI bring-up test (bd dmt.8.1): a static test pattern from
// hstx_dvi.c, to check on hardware that the HSTX drives the board's DVI
// pins at the build's mode (DVI_MODE: 800x600 or 1024x600, bd cpx.4), at
// the mode's width W.
//
// The pattern (W x 600):
//   - a 1-pixel white border: every edge pixel should be visible;
//   - rows 1-400: the 64 RGB222 colors, 8 x 8 tiles W / 8 wide (index =
//     row * 8 + col, 0bRRGGBB), with black gaps;
//   - rows 401-499: a 1-pixel checkerboard (the most TMDS transitions),
//     with a white line moving down through it once per frame: if it moves
//     smoothly, frames are not being dropped;
//   - rows 500-598: the four levels of red, green, blue and gray, left to
//     right in blocks W / 16 wide, to compare brightness with the PicoDVI
//     build.
//
// The board's UART (its TX pin, 115200 8N1) prints the clocks and the
// frame count every second; the LED blinks (1 s on, 1 s off) while frames
// are being sent. Only the video is brought up (no settings, card, USB or
// dvt_system), so it is the first program to try on a new board; the
// board's early pins (early_pins.h: the USB/HDMI 5 V switch, an unused
// PSRAM's select) are set first, as the terminal sets them.

#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/clocks.h"

#include "early_pins.h"
#include "hstx_dvi.h"
#include "screen.h"

#define W DVI_DEFAULT_WIDTH
#define H HSTX_ACTIVE_HEIGHT
#define TILE_W (W / 8)
#define LEVEL_W (W / 16)
#define WORDS (W / 2)

#define WHITE RGB222(3, 3, 3)
#define BLACK RGB222(0, 0, 0)

#define TILE_TOP 1
#define TILE_ROWS 8
#define TILE_PITCH 50 // 48 lines of color, 2 of gap
#define CHECK_TOP (TILE_TOP + TILE_ROWS * TILE_PITCH)
#define LEVELS_TOP 500

enum { ROW_WHITE, ROW_GAP, ROW_CHECK0, ROW_CHECK1, ROW_LEVELS, ROW_TILES, ROW_COUNT = ROW_TILES + TILE_ROWS };

// Not const and not in flash: the DMA interrupt reads them.
static uint32_t rows[ROW_COUNT][WORDS];

static void put(uint32_t *row, unsigned x, uint8_t rgb222) {
	uint16_t *px = (uint16_t *)row;
	px[x] = hstx_rgb565(rgb222);
}

static void build_rows(void) {
	for (unsigned x = 0; x < W; ++x) {
		bool edge = x == 0 || x == W - 1;
		put(rows[ROW_WHITE], x, WHITE);
		put(rows[ROW_GAP], x, edge ? WHITE : BLACK);
		put(rows[ROW_CHECK0], x, edge || x & 1 ? WHITE : BLACK);
		put(rows[ROW_CHECK1], x, edge || !(x & 1) ? WHITE : BLACK);
		// 16 blocks: red 0-3, green 0-3, blue 0-3, gray 0-3.
		unsigned block = x / LEVEL_W, level = block & 3, plane = block / 4;
		uint8_t c = plane == 0 ? RGB222(level, 0, 0) : plane == 1 ? RGB222(0, level, 0)
			: plane == 2 ? RGB222(0, 0, level) : RGB222(level, level, level);
		put(rows[ROW_LEVELS], x, edge ? WHITE : c);
		// 8 tiles with a 4-px black gap on the left.
		for (unsigned r = 0; r < TILE_ROWS; ++r) {
			put(rows[ROW_TILES + r], x, edge ? WHITE : x % TILE_W < 4 ? BLACK : (uint8_t)(r * 8 + x / TILE_W));
		}
	}
}

static unsigned marker_y;

static const uint32_t *__not_in_flash_func(line)(unsigned y) {
	if (y == 0) {
		marker_y = CHECK_TOP + hstx_dvi_frames % (LEVELS_TOP - CHECK_TOP);
		return rows[ROW_WHITE];
	}
	if (y == H - 1) {
		return rows[ROW_WHITE];
	}
	if (y < CHECK_TOP) {
		unsigned t = y - TILE_TOP;
		return t % TILE_PITCH < TILE_PITCH - 2 ? rows[ROW_TILES + t / TILE_PITCH] : rows[ROW_GAP];
	}
	if (y < LEVELS_TOP) {
		return y == marker_y ? rows[ROW_WHITE] : rows[y & 1 ? ROW_CHECK1 : ROW_CHECK0];
	}
	return rows[ROW_LEVELS];
}

int main(void) {
	early_pins_init();
	hstx_dvi_select(W);
	hstx_dvi_init();
	// After the clock change: the UART's divisor depends on clk_peri.
	stdio_init_all();
#ifdef PICO_DEFAULT_LED_PIN
	gpio_init(PICO_DEFAULT_LED_PIN);
	gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
#endif

	build_rows();
	hstx_dvi_start(line);

	const hstx_timing_t *t = &hstx_timing;
	unsigned h_total = t->h_front + t->h_sync + t->h_back + t->h_active;
	unsigned v_total = t->v_front + t->v_sync + t->v_back + t->v_active;
	uint32_t last = 0;
	for (unsigned s = 0;; ++s) {
		sleep_ms(1000);
		uint32_t frames = hstx_dvi_frames;
		printf("hstx_test: %ux%u, total %ux%u, clk_sys %lu kHz, clk_hstx %lu kHz, clk_peri %lu kHz "
			"(measured), %lu frames/s, %lu frames\n",
			t->h_active, t->v_active, h_total, v_total,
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
