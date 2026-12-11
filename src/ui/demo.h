#ifndef DEMO_H
#define DEMO_H

// Color and layout test screen for 80 and 132 columns. Portable C.

#include "screen.h"

// Re-initialize the screen at `cols` (80 or 132) and draw the demo, naming
// `mode` (the video mode, e.g. "800x600p60") at the title's end and `font`
// as the one shown; `status` goes on the last row.
// switches: the mode has both widths, and the demo alternates them.
void demo_draw(screen_t *s, unsigned cols, const char *mode, const char *font, bool switches,
	const char *status);

#endif
