# Bell and sound

Sources: `src/platform/audio.c` (the DAC), `src/sound/` (the bell and the
AY's mixing), `src/bios-ui/w_sound.c` (set-up's rows).

Sound needs a DAC on the board (`BOARD_AUDIO_I2S_*` in its header: the
Frankless's TDA1387). The firmware plays a continuous 32 kHz stereo
stream to it. Other boards stay silent, and their sound settings show
`off (no DAC on this board)`.

## The bell

BEL (Ctrl-G) from the host or a CP/M program sounds a short beep: 100 ms
of 1 kHz; a new BEL while one sounds adds nothing. Ctrl-G at a CP/M prompt
is no test (CP/M echoes it as `^G`); F83's `7 EMIT` or a host's
`printf '\a'` sends a real BEL.

## The sound chip

The Z80 CP/M machine has an emulated AY-3-8910 sound chip: see
[The sound chip](../cpm/sound.md). Its level, its stereo layout and the DAC
itself are set-up's settings, below.

## Settings

On the Clock & Sound tab of [set-up](../platform/setup.md),
shown on boards with a DAC:

| Setting | Choices | |
|---|---|---|
| Bell | off, 1-10 | how loud BEL beeps, 2 dB a step (default 3, safe in headphones); a beep sounds at each new level |
| Sound chip | off, 1-10 | the AY's level, 2 dB a step (default 7; at 10, three channels at full volume just reach the DAC's full scale); a short chime plays at each new level |
| Stereo | mono, ABC, ACB | where the AY's channels are heard: all in both ears; A left, B center, C right (as on the ZX Spectrum 128 and Amstrad CPC); or A left, C center, B right. Mono by default: a channel in one ear only tires on headphones. The chime plays here too, on channel A |
| Sound DAC | fitted, not fitted | not fitted: no sound at all (the DAC's pins, PIO and DMA are given back), and the AY's ports read FFh as with no chip |
