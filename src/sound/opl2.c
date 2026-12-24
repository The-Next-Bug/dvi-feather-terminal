// See opl2.h; its start and tables are opl2_init.c's. Ours, from what is known of the chip: Yamaha's YM3812
// application manual, and the tables and envelope steps read from its die,
// as emu8950 (Mitsutaka Okazaki, MIT; github.com/digital-sound-antiques/
// emu8950) and others have published them. emu8950 was also what it was
// compared with.

#include "opl2.h"

#define ENV_MAX OPL2_ENV_MAX
#define CLOCKS 101817u  // the chip's samples in one of ours: 49716 / 32000, of 2^16
#define STEP 12727u     // of a phase of 2^19 at the chip's rate, for 2^32 at ours
#define SILENT 0x1fff

// ---- what registers change

static uint8_t slot_rate(const opl2_t *o, unsigned n) {
	const opl2_slot_t *s = &o->slot[n];
	const unsigned ch = n >> 1;
	unsigned rate;
	switch (s->state) {
	case OPL2_ATTACK:
		rate = s->r60 >> 4;
		break;
	case OPL2_DECAY:
		rate = s->r60 & 15;
		break;
	case OPL2_SUSTAIN:
		rate = s->r20 & 0x20 ? 0 : s->r80 & 15;
		break;
	case OPL2_RELEASE:
		rate = s->r80 & 15;
		break;
	default:
		rate = 0;
		break;
	}
	if (!rate) {
		return 0;
	}
	const unsigned key = (unsigned)(o->block[ch] << 1) | (o->fnum[ch] >> (o->notesel ? 8 : 9) & 1);
	rate = rate * 4 + (s->r20 & 0x10 ? key : key >> 2);
	return (uint8_t)(rate > 63 ? 63 : rate);
}

static void slot_step(opl2_t *o, unsigned n) {
	opl2_slot_t *s = &o->slot[n];
	const unsigned ch = n >> 1;
	int f = o->fnum[ch];
	if (s->r20 & 0x40) { // vibrato: 0, a half, 1, a half, and the same below
		int range = f >> 7 & 7;
		const unsigned at = o->vibrato_at;
		range = !(at & 3) ? 0 : at & 1 ? range >> 1 : range;
		range >>= !(o->rhythm & 0x40);
		f += at & 4 ? -range : range;
	}
	const uint32_t times = s->r20 & 15;
	// Twice the multiple: 1/2, 1 to 10, 10, 12, 12, 15, 15.
	const uint32_t twice = !times ? 1 : times == 11 ? 20 : times == 13 ? 24 : times >= 14 ? 30 : times * 2;
	s->step = ((((uint32_t)f << o->block[ch]) >> 1) * twice >> 1) * STEP;
}

static void slot_level(opl2_t *o, unsigned n) {
	opl2_slot_t *s = &o->slot[n];
	const unsigned ch = n >> 1, kind = s->r40 >> 6;
	int scale = 0;
	if (kind && o->fnum[ch] >> 6) {
		// 6 dB an octave: 16 log2(f / 64) + 32, in 1/8ths of the env's
		uint32_t f = o->fnum[ch] >> 6;
		uint8_t rom[] = {0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64};
		scale = rom[f] * 4 - (8 - o->block[ch]) * 32;
		scale = scale < 0 ? 0 : kind == 1 ? scale >> 1 : kind == 2 ? scale >> 2 : scale;
	}
	s->level = (uint16_t)((s->r40 & 63) * 4 + scale);
}

static void set_state(opl2_t *o, unsigned n, uint8_t state) {
	o->slot[n].state = state;
	o->slot[n].rate = slot_rate(o, n);
}

static void slot_key(opl2_t *o, unsigned n, bool on) {
	opl2_slot_t *s = &o->slot[n];
	if (on) {
		s->phase = 0;
		set_state(o, n, OPL2_ATTACK);
		if (s->rate >= 60) {
			s->env = 0;
			set_state(o, n, OPL2_DECAY);
		}
	} else if (s->state < OPL2_RELEASE) {
		set_state(o, n, OPL2_RELEASE);
	}
}

// Key-on by the channel's bit or, in the rhythm mode, a drum's.
static void keys(opl2_t *o, unsigned ch, bool channel, uint8_t drums) {
	uint8_t mod = channel, car = channel;
	if (drums & 0x20) {
		if (ch == 6) {
			mod |= drums >> 4 & 1; // the bass drum
			car |= drums >> 4 & 1;
		} else if (ch == 7) {
			mod |= drums & 1;      // the hi-hat
			car |= drums >> 3 & 1; // the snare
		} else if (ch == 8) {
			mod |= drums >> 2 & 1; // the tom
			car |= drums >> 1 & 1; // the cymbal
		}
	}
	const uint8_t now = (uint8_t)(mod | car << 1), was = o->key[ch] >> 1;
	if ((now ^ was) & 1) {
		slot_key(o, ch * 2, mod);
	}
	if ((now ^ was) & 2) {
		slot_key(o, ch * 2 + 1, car);
	}
	o->key[ch] = (uint8_t)(now << 1 | channel);
}

static void channel_changed(opl2_t *o, unsigned ch) {
	for (unsigned n = ch * 2; n < ch * 2 + 2; ++n) {
		slot_step(o, n);
		slot_level(o, n);
		o->slot[n].rate = slot_rate(o, n);
	}
}

void opl2_write(opl2_t *o, uint8_t reg, uint8_t value) {
	const unsigned at = reg & 0x1f, ch = reg & 15;
	if ((reg >= 0x20 && reg < 0xa0) || reg >= 0xe0) {
		if ((at & 7) > 5 || at > 0x15) {
			return;
		}
		// 0-2, 8-10, 16-18: modulators; the next three of each, carriers
		const unsigned n = ((at >> 3) * 3 + at % 8 % 3) * 2 + (at % 8 > 2);
		opl2_slot_t *s = &o->slot[n];
		switch (reg >> 5) {
		case 1:
			s->r20 = value;
			s->tremolo = value & 0x80;
			slot_step(o, n);
			break;
		case 2:
			s->r40 = value;
			slot_level(o, n);
			break;
		case 3:
			s->r60 = value;
			break;
		case 4:
			s->r80 = value;
			break;
		default:
			s->wave = o->waves ? value & 3 : 0;
			break;
		}
		s->rate = slot_rate(o, n);
	} else if (reg >= 0xa0 && reg <= 0xa8) {
		o->fnum[ch] = (uint16_t)((o->fnum[ch] & 0x300) | value);
		channel_changed(o, ch);
	} else if (reg >= 0xb0 && reg <= 0xb8) {
		o->fnum[ch] = (uint16_t)((o->fnum[ch] & 0xff) | (value & 3) << 8);
		o->block[ch] = value >> 2 & 7;
		channel_changed(o, ch);
		keys(o, ch, value >> 5 & 1, o->rhythm);
	} else if (reg >= 0xc0 && reg <= 0xc8) {
		o->feedback[ch] = value >> 1 & 7;
		o->add[ch] = value & 1;
	} else if (reg == 0xbd) {
		o->rhythm = value;
		for (unsigned c = 6; c < 9; ++c) {
			keys(o, c, o->key[c] & 1, value);
		}
	} else if (reg == 0x01) {
		o->waves = value & 0x20;
	} else if (reg == 0x08) {
		o->notesel = value & 0x40;
	}
}

// ---- the samples

// One of the chip's clocks for an envelope.
static void envelope(opl2_t *o, unsigned n) {
	opl2_slot_t *s = &o->slot[n];
	const unsigned rate = s->rate;
	if (rate) {
		const unsigned high = rate >> 2, low = rate & 3;
		unsigned by;
		if (high < 12) {
			const unsigned shift = 12 - high;
			if (o->clock & ((1u << shift) - 1)) {
				return; // most of the time
			}
			// 4, 5, 6 or 7 steps in 8
			by = (0xfeeedaaau >> (low * 8) >> (o->clock >> shift & 7)) & 1;
			by = low == 0 ? o->clock >> shift & 1 : by;
		} else {
			const unsigned at = o->clock & 3;
			const unsigned more = low == 0 ? 0 : low == 1 ? at == 3 : low == 2 ? at & 1 : at != 0;
			by = high == 15 ? 8 : (1 + more) << (high == 12 ? 0 : high - 13);
			if (high == 12) { // as below 12, every clock
				const unsigned k = o->clock & 7;
				by = low == 0 ? k & 1 : (0xfeeedaaau >> (low * 8) >> k) & 1;
			}
		}
		if (!by) {
			return;
		}
		if (s->state == OPL2_ATTACK) {
			s->env = (uint16_t)(s->env + ((~(int)s->env * (int)by) >> 3));
			if (s->env == 0 || s->env > ENV_MAX) {
				s->env = 0;
				set_state(o, n, OPL2_DECAY);
			}
			return;
		}
		s->env = (uint16_t)(s->env + by);
	}
	if (s->state == OPL2_DECAY) {
		const unsigned sustain = s->r80 >> 4;
		if (s->env >= (sustain == 15 ? 31u : sustain) * 16) {
			set_state(o, n, OPL2_SUSTAIN);
		}
	} else if (s->env >= ENV_MAX) {
		s->env = ENV_MAX;
		if (s->state == OPL2_RELEASE) {
			set_state(o, n, OPL2_OFF);
		}
	}
}

// An operator's output at a phase of 0-1023.
static int32_t wave(const opl2_t *o, const opl2_slot_t *s, uint32_t at) {
	uint32_t level = s->env + s->level + (s->tremolo ? o->tremolo : 0);
	if (level >= ENV_MAX) {
		return 0;
	}
	const uint32_t quarter = at & 0x100 ? ~at & 0xff : at & 0xff;
	bool negative = at & 0x200;
	if (s->wave) {
		if ((s->wave == 1 && negative) || (s->wave == 3 && at & 0x100)) {
			return 0;
		}
		negative = false;
	}
	level = o->sine[quarter] + (level << 3);
	if (level > SILENT) {
		return 0;
	}
	const int32_t v = (int32_t)(((o->power[~level & 0xff] | 0x400u) << 1) >> (level >> 8));
	return negative ? -v : v;
}

static int32_t channel(opl2_t *o, unsigned ch) {
	opl2_slot_t *m = &o->slot[ch * 2], *c = m + 1;
	if (m->state == OPL2_OFF && c->state == OPL2_OFF) {
		return 0;
	}
	const unsigned fb = o->feedback[ch];
	const int32_t back = fb ? (m->out + m->before) >> (9 - fb) : 0;
	m->before = m->out;
	m->out = wave(o, m, ((m->phase >> 22) + (uint32_t)back) & 0x3ff);
	m->phase += m->step;
	const int32_t v = wave(o, c, ((c->phase >> 22) + (uint32_t)(o->add[ch] ? 0 : m->out)) & 0x3ff);
	c->phase += c->step;
	return o->add[ch] ? v + m->out : v;
}

// Channels 7 and 8 as the hi-hat, snare, tom and cymbal, whose phases are
// made of each other's and noise.
static int32_t drums(opl2_t *o) {
	opl2_slot_t *hat = &o->slot[14], *snare = hat + 1, *tom = hat + 2, *cymbal = hat + 3;
	const uint32_t h = hat->phase >> 22, y = cymbal->phase >> 22, noise = o->noise & 1;
	const uint32_t mix = ((h >> 2 ^ h >> 7) | (h >> 3 ^ y >> 5) | (y >> 3 ^ y >> 5)) & 1;
	const uint32_t h8 = h >> 8 & 1;
	int32_t v = wave(o, hat, mix << 9 | (mix ^ noise ? 0xd0u : 0x34u));
	v += wave(o, snare, h8 << 9 | (h8 ^ noise) << 8);
	v += wave(o, tom, tom->phase >> 22);
	v += wave(o, cymbal, mix << 9 | 0x100);
	for (unsigned i = 0; i < 4; ++i) {
		hat[i].phase += hat[i].step;
	}
	return v * 2;
}

static void clock_chip(opl2_t *o) {
	++o->clock;
	if (!(o->clock & 63)) {
		o->tremolo_at = o->tremolo_at == 209 ? 0 : (uint8_t)(o->tremolo_at + 1);
		const unsigned t = o->tremolo_at < 105 ? o->tremolo_at : 210u - o->tremolo_at;
		o->tremolo = (uint8_t)(t >> (o->rhythm & 0x80 ? 2 : 4));
		if (!(o->clock & 1023)) {
			o->vibrato_at = (o->vibrato_at + 1) & 7;
			for (unsigned n = 0; n < 18; ++n) {
				if (o->slot[n].r20 & 0x40) {
					slot_step(o, n);
				}
			}
		}
	}
	o->noise = o->noise >> 1 | ((o->noise ^ o->noise >> 14) & 1) << 22;
	for (unsigned n = 0; n < 18; ++n) {
		if (o->slot[n].state != OPL2_OFF) {
			envelope(o, n);
		}
	}
}

int32_t opl2_sample(opl2_t *o) {
	for (o->part += CLOCKS; o->part >= 0x10000; o->part -= 0x10000) {
		clock_chip(o);
	}
	int32_t sum = 0;
	const bool rhythm = o->rhythm & 0x20;
	for (unsigned ch = 0; ch < (rhythm ? 6u : 9u); ++ch) {
		sum += channel(o, ch);
	}
	if (rhythm) {
		const bool add = o->add[6]; // the bass drum's modulator is not heard by itself
		int32_t bass = channel(o, 6);
		sum += (add ? bass - o->slot[12].out : bass) * 2;
		sum += drums(o);
	}
	return sum;
}
