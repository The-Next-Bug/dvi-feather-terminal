#ifndef VIDEO_MODE_H
#define VIDEO_MODE_H

// The DVI modes the HSTX driver can send (hstx_dvi.c has their timings).
// By name, not by width: three are 720 pixels wide (bd c0e.5.1).
//
// The terminal's Display setting offers the first two. The others are what
// PCs (and emulated ones) and video capture devices use:
//   640x480  60 Hz  VGA graphics (25.2 MHz; VGA's 25.175 is not reachable)
//   720x400  70 Hz  VGA text, 9x16 cells (28.32 MHz)
//   720x480  59.94  CEA-861 480p (27 MHz), as capture devices take
//   720x576  50 Hz  CEA-861 576p (27 MHz)
typedef enum {
	VIDEO_MODE_800X600,
	VIDEO_MODE_1024X600,
	VIDEO_MODE_640X480,
	VIDEO_MODE_720X400,
	VIDEO_MODE_720X480,
	VIDEO_MODE_720X576,
	VIDEO_MODES
} video_mode_t;

#endif
