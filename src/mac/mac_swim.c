// The floppy controller without a drive (bd isx.13): the registers an IWM
// shows when nothing is attached.

#include "mac_internal.h"

static uint8_t lines, mode;

static void touch(unsigned reg) {
	const uint8_t bit = (uint8_t)(1u << (reg >> 1));
	lines = reg & 1u ? lines | bit : (uint8_t)(lines & ~bit);
}

uint8_t mac_swim_read(unsigned reg) {
	touch(reg);
	switch (lines >> 6) {
	case 0:
		return 0xff; // data
	case 1:
		return (uint8_t)(0x80u | (mode & 0x1fu)); // status: the drive's sense line high
	default:
		return 0xff; // handshake
	}
}

void mac_swim_write(unsigned reg, uint8_t v) {
	touch(reg);
	if (lines >> 6 == 3 && !(lines & 0x10u)) {
		mode = v;
	}
}

void mac_swim_reset(void) {
	lines = mode = 0;
}
