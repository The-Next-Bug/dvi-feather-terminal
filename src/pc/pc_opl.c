// The AdLib's side of the FM chip (bd adn.6.4): its two ports, at 388h and
// on the Sound Blaster at 220h and 228h, and its two timers, which programs
// use to find it. The chip itself plays elsewhere (src/sound/fm.h): writes
// go into its queue. Ours; cold code.

#include "fm.h"
#include "pc_internal.h"

#define TIMER1_NS 80000u
#define TIMER2_NS 320000u

static struct {
	fm_t *fm; // NULL: none, but the timers run
	void (*gain)(uint16_t left, uint16_t right);
	uint8_t reg, count[2];
	bool running[2], masked[2], over[2];
	uint64_t at[2]; // when it is over next
} opl;

void pc_set_fm(fm_t *fm, void (*gain)(uint16_t left, uint16_t right)) {
	opl.fm = fm;
	opl.gain = gain;
}

static void chip(uint8_t reg, uint8_t value) {
	if (opl.fm) {
		fm_write(opl.fm, reg, value);
	}
}

static uint32_t period(unsigned n) {
	return (256u - opl.count[n]) * (n ? TIMER2_NS : TIMER1_NS);
}

static void timers(uint64_t now) {
	for (unsigned n = 0; n < 2; ++n) {
		if (opl.running[n] && now >= opl.at[n]) {
			opl.over[n] |= !opl.masked[n];
			opl.at[n] = now + period(n) - (now - opl.at[n]) % period(n);
		}
	}
}

static void control(uint8_t value) {
	const uint64_t now = pc_time_ns();
	timers(now);
	if (value & 0x80) { // only that
		opl.over[0] = opl.over[1] = false;
		return;
	}
	for (unsigned n = 0; n < 2; ++n) {
		const bool run = value >> n & 1;
		opl.masked[n] = value & (n ? 0x20 : 0x40);
		if (run && !opl.running[n]) {
			opl.at[n] = now + period(n);
		}
		opl.running[n] = run;
	}
}

// The status: OPL2's low bits are 110.
uint8_t pc_opl_read(void) {
	timers(pc_time_ns());
	return (uint8_t)(0x06 | (opl.over[0] ? 0xc0 : 0) | (opl.over[1] ? 0xa0 : 0));
}

void pc_opl_write(unsigned port, uint8_t value) {
	if (!(port & 1)) {
		opl.reg = value;
		return;
	}
	switch (opl.reg) {
	case 2:
	case 3:
		opl.count[opl.reg - 2] = value;
		break;
	case 4:
		control(value);
		break;
	default:
		chip(opl.reg, value);
		break;
	}
}

void pc_opl_gain(uint16_t left, uint16_t right) {
	if (opl.gain) {
		opl.gain(left, right);
	}
}

void pc_opl_init(void) {
	for (unsigned n = 0; n < 2; ++n) {
		opl.running[n] = opl.masked[n] = opl.over[n] = false;
		opl.count[n] = 0;
	}
	// Silent, whatever played.
	for (uint8_t r = 0xb0; r <= 0xb8; ++r) {
		chip(r, 0);
	}
	chip(0xbd, 0);
	chip(0x01, 0);
	for (uint8_t n = 0; n < 0x16; ++n) {
		chip((uint8_t)(0x40 + n), 0x3f);
		chip((uint8_t)(0x80 + n), 0x0f);
	}
	pc_opl_gain(256, 256);
}
