// The serial chip, an 85C30, with nothing plugged in yet (bd isx.7): its
// registers answer, and what is sent is gone at once, or comes back in local
// loopback (the ROM's test).

#include <string.h>

#include "mac_internal.h"

static struct {
	uint8_t wr[16], pointer, received;
	bool has;
} channels[2];

uint8_t mac_scc_read(bool data, bool channel_a) {
	const unsigned n = channel_a;
	if (data) {
		channels[n].has = false;
		return channels[n].received;
	}
	const unsigned reg = channels[n].pointer;
	channels[n].pointer = 0;
	switch (reg) {
	case 0:
	case 4:
		// Sent, underrun; and hunting for a flag: nobody is talking on LocalTalk.
		return (uint8_t)(0x54u | (channels[n].has ? 1u : 0));
	case 1:
	case 5:
		return 0x07; // all sent
	case 2:
	case 6:
		return channels[0].wr[2];
	case 12:
	case 13:
	case 15:
		return channels[n].wr[reg];
	default:
		return 0;
	}
}

void mac_scc_write(bool data, bool channel_a, uint8_t v) {
	const unsigned n = channel_a;
	const unsigned reg = channels[n].pointer;
	if (data) {
		if (channels[n].wr[14] & 0x10u) {
			channels[n].received = v;
			channels[n].has = true;
		}
		return;
	}
	if (!reg) {
		channels[n].pointer = v & 7u;
		if ((v & 0x38u) == 0x08u) {
			channels[n].pointer |= 8u;
		}
		return;
	}
	channels[n].wr[reg] = v;
	channels[n].pointer = 0;
	if (reg == 2) {
		channels[!n].wr[2] = v;
	}
}

void mac_scc_reset(void) {
	memset(channels, 0, sizeof channels);
}
