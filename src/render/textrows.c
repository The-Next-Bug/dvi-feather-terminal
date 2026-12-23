#include "textrows.h"

#include <stdbool.h>

#include "font.h"
#include "screen.h"

uint16_t text_active_width = TEXT_WIDTH_800, text_active_height = TEXT_MAX_HEIGHT;
uint8_t text_active_row_height = TEXT_MAX_HEIGHT / SCREEN_ROWS, text_active_size = TEXT_SIZE_800;

void text_set_size(unsigned w, unsigned h) {
	bool small = (w == 640 || w == 720) && h >= SCREEN_ROWS * FONT_8X16_HEIGHT && h <= TEXT_MAX_HEIGHT;
	if (!small) {
		w = w == TEXT_WIDTH_1024 && h == TEXT_MAX_HEIGHT ? TEXT_WIDTH_1024 : TEXT_WIDTH_800;
		h = TEXT_MAX_HEIGHT;
	}
	text_active_width = (uint16_t)w;
	text_active_height = (uint16_t)h;
	text_active_row_height = (uint8_t)(h / SCREEN_ROWS);
	text_active_size = (uint8_t)(w == TEXT_WIDTH_1024 ? TEXT_SIZE_1024
		: w == 640 ? TEXT_SIZE_640 : w == 720 ? TEXT_SIZE_720 : TEXT_SIZE_800);
}
