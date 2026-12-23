// The startup logo over the text rows (video_splash, video.h): its image
// is copied into memory the text renderer lends (video_internal.h), as
// core 1 must not read flash, and core 1 decodes it a line at a time
// (splash.c). The engine asks at each frame and line whether it covers
// them.
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/sync.h"

#include "hstx_dvi.h"
#include "splash.h"
#include "video.h"
#include "video_internal.h"

// Core 1 shows the splash for the text rows unless SPLASH_OFF: black while
// SPLASH_BLACK (the data is being written), the image while SPLASH_SHOW,
// decoded from splash_start with splash_colors per level.
enum { SPLASH_OFF, SPLASH_BLACK, SPLASH_SHOW };
static volatile uint8_t splash_state;
static splash_decoder_t splash_start;
static uint16_t splash_colors[4];

// What core 1 latched at the start of the frame it is composing.
static struct {
	uint8_t state;
	splash_decoder_t decoder;
	uint16_t colors[4];
} frame;

bool __not_in_flash_func(video_splash_frame)(void) {
	frame.state = splash_state;
	if (frame.state == SPLASH_SHOW) {
		frame.decoder = splash_start;
		for (int i = 0; i < 4; ++i) {
			frame.colors[i] = splash_colors[i];
		}
	}
	return frame.state != SPLASH_OFF;
}

void __not_in_flash_func(video_splash_line)(uint32_t *px, unsigned y) {
	if (frame.state == SPLASH_SHOW) {
		splash_compose((uint16_t *)px, &frame.decoder, y, frame.colors);
	} else {
		video_black_line(px);
	}
}

bool video_splash(const splash_image_t *img, const splash_tint_t *tint) {
	if (!splash_check(img)) {
		return false;
	}
	// Black while the data is copied, so no half-written logo shows.
	splash_state = SPLASH_BLACK;
	video_wait_frame();
	uint8_t *data = video_text_lend(img->size);
	if (!data) {
		splash_state = SPLASH_OFF;
		return false;
	}
	// With LOGO_IN_FLASH this reads flash: after nvflash_retime (main.c).
	memcpy(data, img->data, img->size);
	splash_start = splash_decoder_init(img, data);
	for (unsigned l = 0; l < 4; ++l) {
		splash_colors[l] = hstx_rgb565(splash_tint_color(tint, l));
	}
	__dmb(); // all of that before core 1 can see SPLASH_SHOW
	splash_state = SPLASH_SHOW;
	return true;
}

void video_splash_end(void) {
	// Black again until the text rows are rendered back over the splash.
	splash_state = SPLASH_BLACK;
	video_wait_frame();
	video_text_reclaim();
	__dmb();
	splash_state = SPLASH_OFF;
}
