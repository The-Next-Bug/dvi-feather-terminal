# Sound

The board needs its I2S DAC (**Clock & Sound** in set-up has it and the
volumes: the **Sound chip** level is the PC's, speaker and card). Of the
PC's boards only the Frankless has one. The others run the same programs, unheard.

- **The PC speaker** always works, also for programs that play samples on it.
- **The sound card** is picked on set-up's **Machine** tab, **Sound card**,
  from the PC's next restart (**Reset the machine** there, or
  Ctrl+Alt+Del). FM plays with either card, as a Sound Blaster has the
  AdLib's chip too; samples only with the Sound Blaster:

| Sound card | What programs find |
|---|---|
| `Sound Blaster 16` | At 220h, IRQ 5, DMA 1 (8 bits) and 5 (16 bits): samples up to 48 kHz, mono and stereo; its mixer; FM as the AdLib's; its MIDI port (MPU-401) at 330h, with nothing connected |
| `AdLib` | FM music at 388h (an OPL2: nine voices, or six and drums) |
| `none` | The speaker only |

DOS programs that ask want those numbers, or read them from a line in
`AUTOEXEC.BAT` (`FDAUTO.BAT` in FreeDOS):

```
SET BLASTER=A220 I5 D1 H5 P330 T6
```

## Drivers

No driver is needed in DOS. Windows 3.1 has one for the older Sound Blasters,
with FM (`Creative Labs Sound Blaster 1.5`: port 220, interrupt 5).

Creative's own drivers for the Sound Blaster 16 and AWE work too: the basic set,
`SBBASIC.EXE`, from [Phil's Computer
Lab](https://www.philscomputerlab.com/creative-labs-drivers.html). Its
`DIAGNOSE` finds everything at the numbers above, which it offers itself
(MIDI port 330H, IRQ 5, DMA channels 1 and 5).

## What is not there

Recording (programs get silence), compressed (ADPCM) samples,
General MIDI (what is sent to the MIDI port is dropped, so pick AdLib or
Sound Blaster for a game's music), the 16's OPL3 (stereo FM; programs find
an OPL2).

The FM is made by core 1, between the lines of the picture; `FMTEST` on
[DOSTEST](test-disks.md#dostest-other-peoples-tests) plays a test piece on it.
