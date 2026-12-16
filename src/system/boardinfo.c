#include "boardinfo.h"

#include <stdint.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/structs/sysinfo.h"

#include "hstx_dvi.h"
#include "nvflash.h"

void boardinfo_cpu(char *text, size_t n) {
	// SYSINFO's PACKAGE_SEL: 1 = QFN60 (RP2350A), 0 = QFN80 (RP2350B).
	snprintf(text, n, "RP2350%c at %lu MHz", sysinfo_hw->package_sel & 1 ? 'A' : 'B',
		(unsigned long)(clock_get_hz(clk_sys) / 1000000));
}

void boardinfo_flash(char *text, size_t n) {
	snprintf(text, n, "%lu MB, %s reads %lu MHz", (unsigned long)(PICO_FLASH_SIZE_BYTES >> 20),
		nvflash_quad() ? "quad" : "serial", (unsigned long)(nvflash_read_hz() / 1000000));
}

void boardinfo_video(char *text, size_t n) {
	const uint32_t frame_us = hstx_dvi_frame_us();
	snprintf(text, n, "DVI %ux%u at %u Hz%s", hstx_timing.h_active, hstx_timing.v_active,
		(unsigned)((1000000u + frame_us / 2) / frame_us), hstx_timing.h_active == 1024 ? " (reduced blanking)" : "");
}
