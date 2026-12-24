// The Sound Blaster 16's digital half (bd adn.6.3): the DSP and the mixer
// at 220h, IRQ 5, DMA channels 1 (8 bits) and 5 (16 bits), as Creative's
// "Sound Blaster Series Hardware Programming Guide" has them. Ours.
//
// Samples are taken from the guest's memory at the time each is due, by the
// machine's clock, and an interrupt comes when its block has played, with
// or without a DAC on the board. Each sample is a level from its time on
// (pc_sound.c).
//
// And its MIDI port, an MPU-401 at 330h that only knows reset and UART mode,
// as the card's: nothing is connected, so what is sent is dropped. It is
// there for the programs that check for it (Creative's DIAGNOSE, bd adn.6.5).
//
// Not there: recording (it gives silence), ADPCM (played as silence, its
// interrupts in time), MIDI out, the ASP, other IRQs and DMA channels.
// Cold code: some tens of instructions a sample.

#include <string.h>

#include "i8257.h"
#include "pc_internal.h"

#define IRQ 5
#define VERSION 0x0405
#define IRQ_8 1  // the mixer's register 82h
#define IRQ_16 2
#define LATE_NS 20000000u // samples due longer ago are dropped (set-up was open)
#define NEVER UINT64_MAX
#define MIDI_RESET 0xff // the MPU-401's commands and its answer
#define MIDI_UART 0x3f
#define MIDI_ACK 0xfe

static struct {
	I8257State *dma[2];
	// Commands.
	uint8_t cmd, want, have, in[3];
	uint8_t out[48], out_n, out_at, last;
	bool resetting;
	uint8_t test, id_add, id_xor;
	bool id_pending; // E2h: a byte by DMA
	// What plays.
	bool playing, paused, wide, stereo, is_signed, again, record, mute;
	uint32_t block;  // transfers of a block: 8 or 16 bits each
	int32_t left;    // of this one
	uint32_t length; // command 48h's
	uint32_t rate;   // samples a second
	uint32_t step_ns, step_rem, rest;
	uint64_t at;     // the next sample's time
	uint64_t quiet;  // command 80h's end
	bool speaker;
	uint8_t irqs;
	uint8_t index, mixer[0x48];
	uint16_t gain[2]; // of 256
	bool midi_ack;    // the MPU-401's FEh waits at 330h
} sb;

// 2 dB a step, of 256.
static const uint16_t gains[32] = {
	0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 3, 3, 4, 5, 6, 8, 10, 13, 16, 20, 26, 32, 41, 51, 64, 81, 102, 128, 162, 203, 256,
};

static void irq(uint8_t which) {
	sb.irqs |= which;
	pc_set_irq(IRQ, 1);
}

static void irq_taken(uint8_t which) {
	sb.irqs &= (uint8_t)~which;
	pc_set_irq(IRQ, sb.irqs != 0);
}

static void put(uint8_t value) {
	if (sb.out_n < sizeof sb.out) {
		sb.out[(sb.out_at + sb.out_n++) % sizeof sb.out] = value;
	}
}

// ---- the DMA

// The channel asks for service while something plays (pc_isa_poll).
static void request(void) {
	const bool on = sb.playing && !sb.paused;
	if (on && sb.wide) {
		i8257_dma_hold_DREQ(sb.dma[1], 5);
	} else {
		i8257_dma_release_DREQ(sb.dma[1], 5);
	}
	if ((on && !sb.wide) || sb.id_pending) {
		i8257_dma_hold_DREQ(sb.dma[0], 1);
	} else {
		i8257_dma_release_DREQ(sb.dma[0], 1);
	}
}

static int sample(const uint8_t *p) {
	const int v = sb.wide ? (int16_t)(p[0] | p[1] << 8) : (int16_t)(p[0] << 8);
	return sb.is_signed ? v : v ^ -0x8000;
}

static void voice(uint64_t t, int left, int right) {
	// Half the output's range at the most: the FM and the speaker play too.
	pc_sound_voice(t, (int16_t)left * sb.gain[0] / 512, (int16_t)right * sb.gain[1] / 512);
}

// The samples due by now, from (or, recorded, to) the guest's memory.
static int transfer(void *opaque, int channel, int pos, int len) {
	(void)opaque;
	I8257State *dma = sb.dma[channel >> 2];
	if (channel == 1 && sb.id_pending) {
		sb.id_pending = false;
		request();
		i8257_dma_write_memory(dma, channel, &sb.id_add, pos, 1);
		return pos + 1;
	}
	if (!sb.playing || sb.paused || channel != (sb.wide ? 5 : 1)) {
		return pos;
	}
	const uint64_t now = pc_time_ns();
	if (now > sb.at && now - sb.at > LATE_NS) {
		sb.at = now;
	}
	const int one = sb.wide ? 2 : 1, frame = one << sb.stereo;
	while (sb.at <= now) {
		uint8_t s[4];
		if (pos + frame > len) {
			pos = 0; // around, as an auto-initialized channel
		}
		if (sb.record) {
			memset(s, sb.is_signed ? 0 : 0x80, sizeof s);
			if (sb.wide && !sb.is_signed) {
				s[0] = s[2] = 0;
			}
			i8257_dma_write_memory(dma, channel, s, pos, frame);
		} else {
			i8257_dma_read_memory(dma, channel, s, pos, frame);
			if (!sb.mute) {
				voice(sb.at, sample(s), sample(sb.stereo ? s + one : s));
			}
		}
		pos += frame;
		sb.at += sb.step_ns;
		sb.rest += sb.step_rem;
		if (sb.rest >= sb.rate) {
			sb.rest -= sb.rate;
			++sb.at;
		}
		sb.left -= 1 << sb.stereo;
		if (sb.left <= 0) {
			irq(sb.wide ? IRQ_16 : IRQ_8);
			if (!sb.again) {
				sb.playing = false;
				request();
				break;
			}
			sb.left += (int32_t)sb.block;
		}
	}
	return pos >= len ? 0 : pos;
}

static void start(uint32_t transfers, uint32_t rate) {
	rate = rate < 2000 ? 2000 : rate > 50000 ? 50000 : rate;
	sb.block = transfers;
	sb.left = (int32_t)transfers;
	sb.rate = rate;
	sb.step_ns = 1000000000u / rate;
	sb.step_rem = 1000000000u % rate;
	sb.rest = 0;
	const uint64_t now = pc_time_ns();
	if (sb.at < now && now - sb.at > 2000000u) { // a block right after the last one goes on in time
		sb.at = now;
	}
	sb.at = sb.at > now + sb.step_ns ? now : sb.at;
	sb.playing = true;
	sb.paused = false;
	request();
}

static uint32_t rate_set; // by 40h-42h

// The older commands: 8 bits, unsigned, stereo by the mixer (the rate is
// both sides' then).
static void start_old(uint32_t transfers, bool again, bool record, bool mute) {
	sb.wide = sb.is_signed = false;
	sb.stereo = sb.mixer[0x0e] & 2 && !record && !mute;
	sb.again = again;
	sb.record = record;
	sb.mute = mute;
	start(transfers, rate_set >> sb.stereo);
}

// ---- commands

static uint8_t wants(uint8_t cmd) {
	if (cmd >= 0xb0 && cmd <= 0xcf) {
		return 3;
	}
	switch (cmd) {
	case 0x05: case 0x0e: case 0x14: case 0x15: case 0x16: case 0x17: case 0x24:
	case 0x41: case 0x42: case 0x48: case 0x74: case 0x75: case 0x76: case 0x77: case 0x80:
		return 2;
	case 0x04: case 0x0f: case 0x10: case 0x38: case 0x40: case 0xe0: case 0xe2: case 0xe4: case 0xf9:
		return 1;
	default:
		return 0;
	}
}

static void say(const char *text) {
	do {
		put((uint8_t)*text);
	} while (*text++);
}

static void execute(void) {
	const uint8_t *in = sb.in, cmd = sb.cmd;
	const uint32_t count = (uint32_t)(in[0] | in[1] << 8) + 1; // most have
	if (cmd >= 0xb0 && cmd <= 0xcf) { // the 16's own: Bx 16 bits, Cx 8
		sb.wide = cmd < 0xc0;
		sb.again = cmd & 4;
		sb.record = cmd & 8;
		sb.mute = false;
		sb.is_signed = in[0] & 0x10;
		sb.stereo = in[0] & 0x20;
		start((uint32_t)(in[1] | in[2] << 8) + 1, rate_set);
		return;
	}
	switch (cmd) {
	case 0x10: { // a sample now
		const int v = (int16_t)((in[0] ^ 0x80) << 8);
		voice(pc_time_ns(), v, v);
		break;
	}
	case 0x14:
	case 0x15:
		start_old(count, false, false, false);
		break;
	case 0x91:
		start_old(sb.length, false, false, false);
		break;
	case 0x1c:
	case 0x90:
		start_old(sb.length, true, false, false);
		break;
	case 0x16: case 0x17: case 0x74: case 0x75: case 0x76: case 0x77: // ADPCM
		start_old(count, false, false, true);
		break;
	case 0x1f: case 0x7d: case 0x7f:
		start_old(sb.length, true, false, true);
		break;
	case 0x20:
		put(0x80);
		break;
	case 0x24:
		start_old(count, false, true, false);
		break;
	case 0x99:
		start_old(sb.length, false, true, false);
		break;
	case 0x2c:
	case 0x98:
		start_old(sb.length, true, true, false);
		break;
	case 0x40:
		rate_set = 1000000u / (256u - in[0]);
		break;
	case 0x41:
	case 0x42:
		rate_set = (uint32_t)(in[0] << 8 | in[1]);
		break;
	case 0x45:
	case 0x47:
		sb.again = true;
		break;
	case 0x48:
		sb.length = count;
		break;
	case 0x80: // silence, then an interrupt
		sb.quiet = pc_time_ns() + (uint64_t)count * 1000000000u / (rate_set ? rate_set : 11025);
		break;
	case 0xd0:
	case 0xd5:
		sb.paused = true;
		request();
		break;
	case 0xd4:
	case 0xd6:
		if (sb.paused) {
			sb.paused = false;
			sb.at = pc_time_ns();
			request();
		}
		break;
	case 0xd1: // the speaker: on a 16 only what D8h says
	case 0xd3:
		sb.speaker = cmd == 0xd1;
		break;
	case 0xd8:
		put(sb.speaker ? 0xff : 0);
		break;
	case 0xd9:
	case 0xda:
		sb.again = false; // after this block
		break;
	case 0xe0:
		put((uint8_t)~in[0]);
		break;
	case 0xe1:
		put(VERSION >> 8);
		put(VERSION & 0xff);
		break;
	case 0xe2: // a check of the DMA some drivers make
		sb.id_add = (uint8_t)(sb.id_add + (in[0] ^ sb.id_xor));
		sb.id_xor = (uint8_t)(sb.id_xor >> 2 | sb.id_xor << 6);
		sb.id_pending = true;
		request();
		break;
	case 0xe3:
		say("COPYRIGHT (C) CREATIVE TECHNOLOGY LTD, 1992.");
		break;
	case 0xe4:
		sb.test = in[0];
		break;
	case 0xe8:
		put(sb.test);
		break;
	case 0xf2:
		irq(IRQ_8);
		break;
	case 0xf3:
		irq(IRQ_16);
		break;
	case 0x0f: // the ASP's registers: none
	case 0xf8:
	case 0xf9:
	case 0xfa:
		put(0);
		break;
	default:
		break;
	}
}

static void dsp_write(uint8_t value) {
	if (!sb.want) {
		sb.cmd = value;
		sb.have = 0;
		sb.want = wants(value);
	} else {
		sb.in[sb.have++] = value;
		--sb.want;
	}
	if (!sb.want) {
		execute();
	}
}

static void dsp_reset(void) {
	sb.want = sb.have = sb.out_n = 0;
	sb.playing = sb.paused = sb.again = sb.id_pending = sb.speaker = false;
	sb.id_add = 0xaa;
	sb.id_xor = 0x96;
	sb.quiet = NEVER;
	sb.length = 2048;
	rate_set = 11025;
	request();
	irq_taken(IRQ_8 | IRQ_16);
	put(0xaa);
}

// ---- the mixer

static void mixer_gains(void) {
	for (unsigned side = 0; side < 2; ++side) {
		sb.gain[side] = (uint16_t)(gains[sb.mixer[0x30 + side] >> 3] * gains[sb.mixer[0x32 + side] >> 3] >> 8);
	}
	pc_opl_gain((uint16_t)(gains[sb.mixer[0x30] >> 3] * gains[sb.mixer[0x34] >> 3] >> 8),
		(uint16_t)(gains[sb.mixer[0x31] >> 3] * gains[sb.mixer[0x35] >> 3] >> 8));
}

static void mixer_reset(void) {
	memset(sb.mixer, 0, sizeof sb.mixer);
	memset(sb.mixer + 0x30, 0xf8, 6); // master, voice, FM: loudest, as programs expect that set nothing
	mixer_gains();
}

// The older cards' registers: a side in each half.
static uint8_t both(uint8_t at) {
	return (uint8_t)((sb.mixer[at] & 0xf0) | sb.mixer[at + 1] >> 4);
}

static void set_both(uint8_t at, uint8_t value) {
	sb.mixer[at] = (uint8_t)((value & 0xf0) | 8);
	sb.mixer[at + 1] = (uint8_t)(value << 4 | 8);
}

static uint8_t mixer_read(void) {
	switch (sb.index) {
	case 0x04:
		return both(0x32);
	case 0x22:
		return both(0x30);
	case 0x26:
		return both(0x34);
	case 0x80:
		return 0x02; // IRQ 5
	case 0x81:
		return 0x22; // DMA 1 and 5
	case 0x82:
		return sb.irqs;
	default:
		return sb.index < sizeof sb.mixer ? sb.mixer[sb.index] : 0xff;
	}
}

static void mixer_write(uint8_t value) {
	switch (sb.index) {
	case 0x00:
		mixer_reset();
		return;
	case 0x04:
		set_both(0x32, value);
		break;
	case 0x22:
		set_both(0x30, value);
		break;
	case 0x26:
		set_both(0x34, value);
		break;
	default:
		if (sb.index < sizeof sb.mixer) {
			sb.mixer[sb.index] = value;
		}
		break;
	}
	mixer_gains();
}

// ---- the card

uint8_t pc_sb16_read(unsigned port) {
	switch (port & 15) {
	case 0x4:
		return sb.index;
	case 0x5:
		return mixer_read();
	case 0xa:
		if (sb.out_n) {
			sb.last = sb.out[sb.out_at];
			sb.out_at = (uint8_t)((sb.out_at + 1) % sizeof sb.out);
			--sb.out_n;
		}
		return sb.last;
	case 0xc:
		return 0x7f; // takes a byte
	case 0xe:
		irq_taken(IRQ_8);
		return sb.out_n ? 0xff : 0x7f;
	case 0xf:
		irq_taken(IRQ_16);
		return 0xff;
	default:
		return 0xff;
	}
}

void pc_sb16_write(unsigned port, uint8_t value) {
	switch (port & 15) {
	case 0x4:
		sb.index = value;
		break;
	case 0x5:
		mixer_write(value);
		break;
	case 0x6:
		if (sb.resetting && !(value & 1)) {
			dsp_reset();
		}
		sb.resetting = value & 1;
		break;
	case 0xc:
		dsp_write(value);
		break;
	default:
		break;
	}
}

// The MPU-401: 330h its data, 331h its status (read: bit 7 clear while a byte
// waits, bit 6 clear as it takes one) and commands. Its answers raise no
// interrupt: programs read them from the status, and one left waiting would
// hold the IRQ the samples need.
uint8_t pc_mpu_read(unsigned port) {
	if (port & 1) {
		return sb.midi_ack ? 0x3f : 0xbf;
	}
	sb.midi_ack = false;
	return MIDI_ACK;
}

void pc_mpu_write(unsigned port, uint8_t value) {
	if (port & 1 && (value == MIDI_RESET || value == MIDI_UART)) {
		sb.midi_ack = true;
	}
}

void pc_sb16_poll(void) {
	if (pc_time_ns() >= sb.quiet) {
		sb.quiet = NEVER;
		irq(IRQ_8);
	}
}

void pc_sb16_init(I8257State *dma8, I8257State *dma16) {
	memset(&sb, 0, sizeof sb);
	sb.dma[0] = dma8;
	sb.dma[1] = dma16;
	i8257_dma_register_channel(dma8, 1, transfer, NULL);
	i8257_dma_register_channel(dma16, 5, transfer, NULL);
	mixer_reset();
	dsp_reset();
	sb.out_n = 0; // the AAh is a program's reset's
	pc_sound_voice(pc_time_ns(), 0, 0);
}
