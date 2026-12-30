// What card there is, as text (sdcard.h): apart from sdcard.c, which runs
// from SRAM, as this is cold code in flash (ld/).

#include <stdio.h>

#include "sdcard.h"

const char *sdcard_info(void) {
	static char text[48];
	sdcard_type_t type = sdcard_type();
	if (type == SDCARD_NONE) {
		return NULL;
	}
	uint32_t mb = sdcard_blocks() / 2048;
	snprintf(text, sizeof text, "%s, %lu.%lu GB, %lu MHz", type == SDCARD_SDHC ? "SDHC/SDXC" : "SDSC",
		(unsigned long)(mb / 1024), (unsigned long)(mb % 1024 * 10 / 1024),
		(unsigned long)((sdcard_hz() + 500000) / 1000000));
	return text;
}
