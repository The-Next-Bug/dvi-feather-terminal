// The PC's sound on its way to the mixer (bd adn.6): the speaker's level and
// the sound card's two, summed, for a left and a right speaker_t
// (src/sound/speaker.h), which make samples of them over the machine's
// time. The card's samples come in the runs its DMA is served in, so one of
// the two sources may be a fraction of a millisecond late when both play.

#include "pc_internal.h"
#include "speaker.h"

static struct {
	speaker_t *left, *right; // NULL: none
	int32_t speaker, voice[2];
} snd;

void pc_set_sound(speaker_t *left, speaker_t *right) {
	snd.left = left;
	snd.right = right;
}

static int16_t sum(unsigned side) {
	const int32_t v = snd.speaker + snd.voice[side];
	return (int16_t)(v > INT16_MAX ? INT16_MAX : v < INT16_MIN ? INT16_MIN : v);
}

static void levels(uint64_t t) {
	if (snd.left) {
		speaker_level(snd.left, t, sum(0));
		speaker_level(snd.right, t, sum(1));
	}
}

void pc_sound_speaker(uint64_t t, unsigned halves) {
	snd.speaker = (int32_t)halves * (SPEAKER_ONE / 2);
	levels(t);
}

void pc_sound_voice(uint64_t t, int left, int right) {
	snd.voice[0] = left;
	snd.voice[1] = right;
	levels(t);
}

void pc_sound_advance(uint64_t t) {
	pc_speaker_advance(t);
	if (snd.left) {
		speaker_advance(snd.left, t);
		speaker_advance(snd.right, t);
	}
}
