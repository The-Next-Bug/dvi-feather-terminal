#ifndef TEST_HELPERS_H
#define TEST_HELPERS_H

// Helpers only the tests use, built on the libraries' public API (bd
// 3fc.2: test-only code lives in the test tree). Include it after the
// libraries' headers: each part is there when its library's header is.
// Helpers that need a library's internals stay in the library under
// #if DVT_TESTING (raster_glyph_row, raster_has_bold_face, fwpanel_path).

#ifdef DISKIMG_H
#include <ctype.h>

// The built-in image named name (case-insensitive), or NULL.
static inline const diskimg_t *diskimg_find(const char *name) {
	for (unsigned i = 0; i < diskimg_count; ++i) {
		const char *a = diskimg_list[i].name, *b = name;
		while (*a && toupper((unsigned char)*b) == *a) {
			++a, ++b;
		}
		if (!*a && !*b) {
			return &diskimg_list[i];
		}
	}
	return NULL;
}
#endif

#ifdef USBVOL_H
#include <string.h>

// A volume as at power-on (the firmware's is static, so zero already).
static inline void usbvol_init(usbvol_t *v) {
	memset(v, 0, sizeof *v);
}
#endif

#ifdef TERM_H
static inline void term_putc(term_t *t, uint8_t c) {
	term_write(t, &c, 1);
}
#endif

#ifdef SCREEN_H
// A cell's glyph, colors and attributes; out-of-range cells read as 0.
static inline uint8_t screen_glyph(const screen_t *s, unsigned col, unsigned row) {
	if (col >= s->cols || row >= SCREEN_ROWS) {
		return 0;
	}
	return screen_line(s, row)->glyph[col];
}

static inline void screen_colors(const screen_t *s, unsigned col, unsigned row, uint8_t *fg, uint8_t *bg) {
	*fg = *bg = 0;
	if (col >= s->cols || row >= SCREEN_ROWS) {
		return;
	}
	const screen_line_t *line = screen_line(s, row);
	*fg = line->fg[col];
	*bg = line->bg[col];
}

static inline uint8_t screen_attr(const screen_t *s, unsigned col, unsigned row) {
	if (col >= s->cols || row >= SCREEN_ROWS) {
		return 0;
	}
	return screen_line(s, row)->attr[col];
}
#endif

#endif
