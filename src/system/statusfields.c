// The board's part of the status line (statusfields.h).

#include "statusfields.h"

#include <stdio.h>

#include "stackwatch.h"
#include "usbmsc.h"
#include "video.h"
#include "wifimodem.h"

static unsigned percent;
static unsigned long late_lines;

void system_status_usb(statusline_usb_t *usb) {
	const usbmsc_status_t u = usbmsc_status();
	*usb = (statusline_usb_t){u.mounted, u.waiting, u.unusable, usbmsc_activity()};
}

void system_status_measure(unsigned long late) {
	const video_stats_t st = video_stats();
	percent = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	late_lines = (unsigned long)st.late + late;
}

void system_status_video(void) {
	char text[60];
	snprintf(text, sizeof text, "core 1 %u%%  late %lu  stack %u/%u", percent, late_lines, stackwatch_used(),
		stackwatch_size());
	statusline_put(text, false);
}

void system_status_modem(void) {
	const char *notice = wifimodem_notice();
	statusline_put(notice ? notice : "", false);
}
