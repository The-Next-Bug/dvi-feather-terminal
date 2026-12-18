// The Sound widget (bios_widgets.h, bd o62.2.3): the bell's and the sound
// chip's levels, whether the board's DAC is fitted and the chip's stereo,
// the board's for every firmware (the store's SOUND section, 8003h). Heard
// at once, as SET-UP's Clock and sound panel has it: a new Bell level rings
// the bell, a new chip level or Stereo plays a few notes on the chip. Left
// out on a board without a DAC (the Sock, the Feathers): nothing sounds
// there, the bell included.
#include "bios_internal.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "settings.h"
#include "tune.h"

bios_sound_t bios_sound;
static bios_sound_t opened;

static const bios_choice_t levels = {11, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
	{"off", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"}};
static const bios_choice_t fitted = {2, {1, 0}, {"fitted", "not fitted"}};
static const bios_choice_t stereos = {3, {SETTINGS_STEREO_MONO, SETTINGS_STEREO_ABC, SETTINGS_STEREO_ACB},
	{"mono", "ABC", "ACB"}};

#define AT(m) BIOS_AT(bios_sound_t, m)

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Bell", .offset = AT(bell), .key = BIOS_SOUND_BELL, .flags = BIOS_LIVE,
		.choice = &levels, .help = "The bell's level, 2 dB a step: a new one rings it. 3 is safe in headphones."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Sound chip", .offset = AT(chip), .key = BIOS_SOUND_CHIP,
		.flags = BIOS_LIVE, .choice = &levels,
		.help = "The AY-3-8910's level, for a machine that has one: a new one plays a few notes on it."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Sound DAC", .offset = AT(dac), .key = BIOS_SOUND_DAC, .flags = BIOS_LIVE,
		.choice = &fitted,
		.help = "Whether the board's I2S DAC is fitted. Not fitted: no sound at all, and no sound chip "
			"for the machine."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Stereo", .offset = AT(stereo), .key = BIOS_SOUND_STEREO,
		.flags = BIOS_LIVE, .choice = &stereos,
		.help = "The chip's three channels left and right: ABC has A left, B in the middle, C right. Mono "
			"is kinder to headphones."},
};

static bios_sound_heard_t snd;

void bios_sound_defaults(bios_sound_t *s) {
	*s = (bios_sound_t){.bell = SETTINGS_BELL_DEFAULT, .chip = SETTINGS_SOUND_DEFAULT, .dac = 1,
		.stereo = SETTINGS_STEREO_MONO};
}

static void defaults(void *work) {
	bios_sound_defaults(work);
}

static bool present(const bios_t *b) {
	const bios_board_t *board = bios_board(b);
	return board && board->dac && board->dac();
}

static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	(void)in_use;
	(void)n;
	return f->offset != AT(dac) && !bios_sound.dac ? "the DAC is not fitted" : NULL;
}

static void opening(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	snd.heard = bios_sound;
	snd.quiet = false;
}

static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	const bios_sound_t *s = &bios_sound;
	const bool quiet = snd.quiet || !s->dac;
	const bool ring = s->bell != snd.heard.bell && s->bell != 0;
	const bool chime = (s->chip != snd.heard.chip || s->stereo != snd.heard.stereo) && s->chip != 0;
	snd.heard = *s;
	snd.quiet = false;
	if (board->levels) {
		board->levels(s->bell, s->chip, s->stereo, s->dac != 0);
	}
	if (!quiet && ring && board->bell) {
		board->bell();
	}
	const chip_io_t *io = !quiet && chime && board->chip ? board->chip() : NULL;
	if (io) {
		chiptune_play(io, TUNE_CHIME); // at the new level and stereo
	}
}

// The chime goes on from pass to pass, whatever tab shows.
static bool poll(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	chiptune_poll();
	return false;
}

static void closing(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	chiptune_stop(); // the machine goes on with its chip as it was
}

static void put_back(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	snd.quiet = true;
}

const bios_widget_t bios_sound_widget = {
	.title = "Sound",
	.tab = BIOS_TAB_CLOCK,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_SOUND,
	.work = &bios_sound,
	.opened = &opened,
	.size = sizeof bios_sound,
	.present = present,
	.defaults = defaults,
	.fixed = fixed,
	.open = opening,
	.apply = apply,
	.poll = poll,
	.close = closing,
	.put_back = put_back,
};
