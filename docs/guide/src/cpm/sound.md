# The sound chip

The Z80 machine has a General Instrument AY-3-8910: three square-wave
tones, noise and an envelope, emulated, clocked at 1.8432 MHz, on RC2014's
ports. A tone of f Hz has period 115200 / f. Programs written for RC2014's
YM2149 sound board use the same ports; see
[Z80 I/O ports](reference/ports.md#the-ay-3-8910-d8h-d0h).

Its level (**Sound chip**, off or 1-10), where its channels are heard
(**Stereo**) and whether there is a DAC at all are in SET-UP's Clock and
sound panel ([Bell and sound](../terminal/sound.md#settings)); with no DAC
fitted the chip's ports read FFh, as with no chip.

A program can pick the stereo layout itself through register 10h, which the
firmware adds (a real AY ignores it): see
[Z80 I/O ports](reference/ports.md#the-ay-3-8910-d8h-d0h).

## Programs

- [AYTEST](tools/aytest.md): a menu of the chip's parts.
- [AYPLAY](tools/ayplay.md): plays PSG files; three tunes come with it.
- [AYTRACK](tools/aytrack.md): a tracker to write tunes with.
- [F83 Forth](f83.md): `AY.BLK` has words for the chip.
- set-up's demo (Exit tab, Show the demo screen) plays Korobeiniki on it.
