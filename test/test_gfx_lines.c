// gfx_lines.c: lines drawn scanline by scanline (bd c0e.5.6).
#include <string.h>

#include "gfx_lines.h"
#include "test.h"

#define W 720
#define H 576

static uint16_t image[H][W];
static gfx_line_list_t list;

static gfx_lines_t drawing(void) {
	gfx_lines_t g = {.w = W, .h = H};
	gfx_lines_show(&g, &list);
	gfx_lines_frame(&g, 0);
	return g;
}

// Compose the whole picture; a guard word after the line catches writes past it.
static void compose(gfx_lines_t *g) {
	static uint32_t line[W / 2 + 1];
	for (unsigned y = 0; y < H; ++y) {
		memset(line, 0xa5, sizeof line);
		gfx_lines_line(g, line, NULL, y);
		CHECK_EQ(line[W / 2], 0xa5a5a5a5);
		memcpy(image[y], line, sizeof image[y]);
	}
}

static unsigned lit(void) {
	unsigned n = 0;
	for (unsigned y = 0; y < H; ++y) {
		for (unsigned x = 0; x < W; ++x) {
			n += image[y][x] != 0;
		}
	}
	return n;
}

static unsigned span_of(unsigned a, unsigned b) {
	return a < b ? b - a : a - b;
}

// One line, alone: its ends where they were asked for (give or take one
// pixel for the slopes that come out uneven), as many pixels as its longer
// side (give or take one again), nothing outside its box, and in one piece: each scanline's pixels
// meet the one above's.
static void check_line(unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
	list.n = 1;
	gfx_line_set(&list.line[0], x0, y0, x1, y1, 0x1234);
	gfx_lines_t g = drawing();
	compose(&g);
	unsigned wide = span_of(x0, x1), high = span_of(y0, y1), longer = wide > high ? wide : high;
	unsigned n = lit();
	CHECK(n >= longer && n <= longer + 2); // longer + 1 is exact
	unsigned left = x0 < x1 ? x0 : x1, top = y0 < y1 ? y0 : y1;
	int was_first = -1, was_last = -1;
	for (unsigned y = top; y <= top + high; ++y) {
		int first = -1, last = -1;
		for (unsigned x = 0; x < W; ++x) {
			if (image[y][x]) {
				CHECK_EQ(image[y][x], 0x1234);
				CHECK(x >= left && x <= left + wide);
				CHECK(last < 0 || last == (int)x - 1); // no gap in the scanline
				first = first < 0 ? (int)x : first;
				last = (int)x;
			}
		}
		CHECK(first >= 0);
		if (was_first >= 0) {
			CHECK(first <= was_last + 1 && last >= was_first - 1);
		}
		was_first = first;
		was_last = last;
	}
}

static void test_lines_every_slope(void) {
	// From the middle to points all round the edge, both directions.
	for (unsigned x = 0; x < W; x += 59) {
		check_line(W / 2, H / 2, x, 0);
		check_line(x, H - 1, W / 2, H / 2);
	}
	for (unsigned y = 0; y < H; y += 47) {
		check_line(W / 2, H / 2, 0, y);
		check_line(W - 1, y, W / 2, H / 2);
	}
	check_line(0, 0, W - 1, H - 1);
	check_line(W - 1, 0, 0, H - 1);
	check_line(0, 10, W - 1, 11); // two scanlines, half the width each
	check_line(100, 100, 400, 400); // 45 degrees
}

static void test_lines_straight(void) {
	check_line(0, 0, W - 1, 0);
	CHECK_EQ(lit(), W);
	check_line(W - 1, H - 1, 1, H - 1); // an odd start
	CHECK_EQ(lit(), W - 1);
	check_line(W - 1, 0, W - 1, H - 1);
	CHECK_EQ(lit(), H);
	check_line(7, 9, 7, 9); // a point
	CHECK_EQ(lit(), 1);
	CHECK_EQ(image[9][7], 0x1234);
}

static void test_lines_order(void) {
	list.n = 2;
	gfx_line_set(&list.line[0], 50, 0, 50, 99, 2);
	gfx_line_set(&list.line[1], 0, 50, 99, 50, 1);
	gfx_lines_t g = drawing();
	compose(&g);
	CHECK_EQ(image[50][50], 1); // the last on top
	CHECK_EQ(image[49][50], 2);
	CHECK_EQ(image[50][49], 1);
}

static void test_lines_limit(void) {
	// Three flat lines on one scanline, room for two: the rest of the
	// list left out there, and drawn elsewhere.
	list.n = 4;
	gfx_line_set(&list.line[0], 0, 5, 99, 5, 1);
	gfx_line_set(&list.line[1], 100, 5, 199, 5, 2);
	gfx_line_set(&list.line[2], 200, 5, 299, 5, 3);
	gfx_line_set(&list.line[3], 300, 0, 300, 9, 4);
	gfx_lines_t g = drawing();
	g.max_pixels = 250;
	compose(&g);
	CHECK_EQ(image[5][50], 1);
	CHECK_EQ(image[5][150], 2);
	CHECK_EQ(image[5][250], 0);
	CHECK_EQ(image[5][300], 0);
	CHECK_EQ(image[4][300], 4);
	g.max_pixels = 0;
	compose(&g);
	CHECK_EQ(image[5][250], 3);
	CHECK_EQ(image[5][300], 4);
}

static void test_lines_handover(void) {
	static gfx_line_list_t other;
	list.n = 1;
	gfx_line_set(&list.line[0], 0, 0, 9, 0, 1);
	other.n = 1;
	gfx_line_set(&other.line[0], 0, 0, 9, 0, 2);
	gfx_lines_t g = {.w = W, .h = H};
	compose(&g); // nothing shown yet: black
	CHECK_EQ(lit(), 0);
	gfx_lines_show(&g, &list);
	CHECK(!gfx_lines_free(&g));
	gfx_lines_frame(&g, 1);
	CHECK(gfx_lines_free(&g));
	gfx_lines_show(&g, &other);
	compose(&g); // still the frame's own
	CHECK_EQ(image[0][0], 1);
	gfx_lines_frame(&g, 2);
	compose(&g);
	CHECK_EQ(image[0][0], 2);
}

int main(void) {
	RUN(test_lines_every_slope);
	RUN(test_lines_straight);
	RUN(test_lines_order);
	RUN(test_lines_limit);
	RUN(test_lines_handover);
	return tests_done();
}
