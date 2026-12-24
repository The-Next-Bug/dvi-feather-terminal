#ifndef AUDIO_H
#define AUDIO_H

// The audio engine (bd 1ls.18.2): a continuous stream to the board's I2S
// DAC (BOARD_AUDIO_I2S_*), two DMA channels taking turns over two blocks
// of MIXER_MAX_FRAMES frames (8 ms at 32 kHz), each refilled by mixer.c
// from DMA_IRQ_1 on core 0 while the other plays, so neither the main
// loop nor a Z80 slice can starve it. The bell (bell.h), the AY-3-8910
// (bd 1ls.18.4) and a machine's speaker (bd c0e.9) are its sources. Set up
// by bell_init.

#include <stdbool.h>
#include <stdint.h>

struct speaker; // speaker.h's speaker_t

// The Sound DAC setting: not fitted gives everything back (PIO, DMA, the
// interrupt; the pins left as inputs): the bell is silent, the AY's ports
// read 0xFF. Before bell_init, or any time after (core 0).
void audio_set_fitted(bool on);
bool audio_fitted(void);
// The Sound chip setting: the AY's and the speaker's level, 0 (silent) to
// SETTINGS_SOUND_MAX.
void audio_set_ay_level(uint8_t level);
// The Stereo setting (SETTINGS_STEREO_* = AY_STEREO_*): the AY's layout
// unless the program picks one (MACHINE_AY_STEREO).
void audio_set_stereo(uint8_t layout);
// Microseconds core 0 has spent in the refill interrupt since boot
// (wrapping): the engine's cost, for the debug status line.
uint32_t audio_busy_us(void);
// Zero what the DMA is sending, with interrupts off (nvflash's writes,
// fwupdate's commit): silence until the interrupt refills the blocks.
void audio_silence(void);

// The AY on the Z80's ports: CP/M mode attaches it (rendered from then on;
// detached it costs nothing). No-op without a DAC. Whether it was before.
bool audio_attach_ay(bool on);
// Its registers, for the machine's sound_write/sound_read: without a DAC
// writes are dropped and reads give 0xFF (no chip).
void audio_ay_write(uint8_t reg, uint8_t value);
uint8_t audio_ay_read(uint8_t reg);

// A machine's speaker (speaker_init done), played from then on; NULL: none.
// Without a DAC nothing reads it, which it can take.
void audio_attach_speaker(struct speaker *s);
// The same for one with a left and a right (no AY with it).
void audio_attach_speakers(struct speaker *left, struct speaker *right);
// An FM chip's output (fm.h's; no AY with it), NULL for none, and its volume
// on each side, of 256.
void audio_attach_fm(struct speaker *out);
void audio_set_fm_gain(uint16_t left, uint16_t right);

#endif
