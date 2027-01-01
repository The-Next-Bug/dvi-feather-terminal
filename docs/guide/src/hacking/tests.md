# Tests and lint

## Host tests

`scripts/test.sh` builds the portable libraries for the host with gcc and
AddressSanitizer/UndefinedBehaviorSanitizer and runs the unit tests in
`test/` with CTest:

| Test | Covers |
|---|---|
| `board` | `board.h`'s checks on every board header and on broken variants |
| `screen`, `palette` | the cell buffer, saved rows, the palettes |
| `vtparse`, `term` | the escape sequence parser and the terminal personalities |
| `telnet` | telnet's negotiation and the dial's result |
| `raster`, `splash`, `textcells` | lines to pixels at both widths (every pixel of the demo checked), the logo; the rows as cells drawn as the raster draws them, every pixel at every size (bold emboldened) |
| `hidkeys`, `vtkeys`, `blank`, `keyname` | key events from keyboard reports, the key codes sent, screen blanking, key names |
| `keyroute`, `bios_keys` | keys split between a guest and its set-up, the escape chord; set-up's key decoder |
| `gfx`, `gfx_lines` | a machine's picture: the guest composers, lines drawn scanline by scanline |
| `settings`, `setupflow`, `displayask` | the settings' defaults, choices and rules, how the terminal's set-up, call window and demo run over the terminal and the CP/M machine, the question after a new display mode |
| `clock`, `rtc` | dates, the wall clock, the RTC chip drivers on a fake bus |
| `ay` | the AY-3-8910: tones, noise, envelopes, levels, stereo, tunes |
| `speaker` | a machine's speaker: tones and pulse widths as samples, pauses, two clocks that differ |
| `xonxoff` | XON/XOFF decisions |
| `printjob` | print jobs through a fake Zimodem |
| `lineshare` | the same modem shared by print jobs and a connection |
| `modem`, `zmi`, `espflash` | the WiFi modem's start-up, its firmware container, flashing it through the ESP's boot loader, each against a fake |
| `sdformat`, `xfer`, `usbvol` | card formats, port 0Ah's files, which stick is `USB:` |
| `drives` | disk images described otherwise than CP/M's: other directories, sector sizes, two sides |
| `m68k`, `m68kbench` | the Macintosh's CPU: Musashi's own test programs, the speed trial's |
| `mac` | the Macintosh LC with small programs of our own for its ROM: memory, bus errors, interrupts and timers, the picture, Egret's packets, SCSI disks and CDs, floppies in GCR and MFM, the modem port, sound |
| `maclc` | the mac program's SCSI drives: after a change in set-up the Mac has the new images' sizes and kinds; CDs changed, put out and locked while it runs, floppies too |
| `harness_mac_storage` | its set-up in the harness: seven SCSI drives and a floppy drive, a CD image beside the disks, new blank disks, its settings kept |
| `mac_rom` | the same with Apple's ROM, [if it is there](#the-macintosh) |
| `runner` | the machine runner: set speeds, events, HALT, with a CPU and a clock of its own |
| `settings_store` | the tagged DVTB record (bd o62.7): the bytes written, unknown and bad items skipped, another machine's section dropped, damaged and old records, torn saves, the sequence's wrap |
| `uf2`, `lz` | firmware update checks, the image decompressor |
| `bios_store` | the widgets bound to the settings store (`src/bios-ui/bios_store.c`): the tables a config makes and their checks, keyview's whole set-up saved and read back, sections shared by widgets |
| `bios_dialog`, `terminal_bios` | a widget's rows as a dialog over the screen (`bios_dialog_open`); the terminal's set-up config: its line's uses in each mode, CP/M mode's printer as TTY2's use, the call window opened with the defaults and never changing them |
| `bios` | the set-up frame (`src/bios-ui`): tabs, rows, texts and addresses, sub-panes, saving, the Exit tab, a widget's slow work and questions, lists a widget keeps and what the machine needs when set-up closes (reset, cold boot), F1's help box; the Display widget (live colors, a mode shown at once and kept or put back, Left and Right stepping through modes while it asks, modes a machine cannot use) |
| `bios_widgets` | the platform's other widgets in the frame over a made-up board, each also on a board without the part: the Clock (the time set at once, the status line's clock), the Sound (levels heard at once and put back quietly, the DAC not fitted, none on the Sock), Diagnostics (the USB log), Display's Status line with the debug lines the board has, Hardware (the list, its long texts and scrolling, Main's summary) |
| `sdcard` | the SD card driver (`sdcard.c`) against a simulated card in SPI mode (`test/sdstub`), with FatFs on it: what it sends, refused blocks, a restart in the middle of a write |
| `shell`, `drivepanel`, `romfile`, `demobox` | the shell around a guest program, its card and ROMs, the drives' logic, ROM files, the demo machine |
| `harness`, `harness_demobox`, `harness_trs80`, `harness_terminal`, `harness_terminal_tour`, `harness_terminal_line`, `harness_trs80_line`, `harness_trs80_update`, `harness_keyview`, `harness_keyview_sock`, `harness_keyview_frankless`, `harness_keyview_tour`, `harness_keyview_storage` | the [harness](#a-machine-run-by-a-script), and the demo machine's, the TRS-80's, the terminal's and keyview's (its set-up frame, saved and read back after a restart) scripts, `harness_terminal_line` (the terminal's Line tab on the serial port and the WiFi modem, the call window: its defaults, a call dialed and hung up, nothing it was given kept), `harness_keyview_sock` and `_frankless` (keyview's set-up on what those boards have fitted, and a firmware update made for the frankless on each), `_tour` (a picture of every tab and sub-pane, as `harness_terminal_tour` and `harness_trs80_tour` for those machines: the map of the rows is `docs/agents/setup-ui.md`), `_storage` (the Storage tab: Install from `/TRS80`, the LDOS and LSDOS sets with the Model 4's ROM, drives and ROMs picked and put in, sets saved and removed, disks renamed, made and deleted, a ROM copied from a stick, and the reset and cold boot when set-up closes); `harness_trs80_basic`, `_ldos`, `_lsdos`, `_lsdos-64k` and `_lsdos-12mhz` (a backup at the user's speed) (the systems booted from the built-in disks, disks formatted and copied) with the TRS-80's ROM from `lib/trs80-roms`, `_install` (a new card: the ROMs installed with the disks), `harness_trs80_line` (the Line tab on the frankless: the RS-232 use on the serial port, the printer and its rows on the WiFi modem, put back unsaved, kept across the restart a saved mode makes), `harness_trs80_update` (set-up's firmware update at 640x480 and 1024x600: a file's long name, version and board whole, under their rows' names), `_model4g2`, `_xdrom`, `_xrom`, `_xdiag` and `_diag4p` (the [other ROMs](../trs80/roms.md): to BASIC, or to the diagnostic's own screen), `_roms` (their names on the Storage tab), `_keyboard` (the keyboard page), `_games` (the GAMES disk under LDOS), `_lsgames` and `_lsplot` (the LSGAMES disk under LS-DOS: each program run), `_utils-lsdos` and `_utils-ldos` (the LSUTIL and LDUTIL disks: files to the card and a USB stick and back, the same byte for byte, and the worms), `_print` (LLIST to a text printer: every line ended by CR LF), `_tape` (CSAVE's sound, and silent by set-up's Tape sound), `_sound` (the speaker, port 90h; `_games` hears Frogger through the cassette output) and `_guide` (the TRS-80 part's pictures, also made by `scripts/docs.sh`) |
| `romref`, `romset`, `diag4p` | the TRS-80's ROMs: the reference images rebuilt from their rows and their published sums, the assembled ROMs byte for byte against them, and the Model 4P diagnostic's padding and checksum |
| `trs80`, `trs80_picture`, `trs80_keyboard`, `model4_bios` | the TRS-80: its memory, ports and interrupts, its screen, its keys; its set-up's line uses, kept in its own section (a store another firmware saved, or one saved before the Line, leaves them at their defaults) |
| `wd1793` | its disk controller by itself, on DMK images: every command, both densities, formatting, write protection, a disk changed in the middle |
| `doxyfilter` | the [API reference's](building.md#the-api-reference) filter: which declaration a comment goes to, and no header losing a line |
| `pages_site` | the [guide's versions online](ci.md#the-guide-online): where each goes, the old addresses |
| `gen_memory` | the guide's [memory figures](memory.md#each-boards-figures) (`docs/guide/gen/gen_memory.py`): right out of a build, none out of a missing or old one |
| `lsdos` | LS-DOS from its source is the disk Misosys published, byte for byte; the assembler's instructions, expressions and errors |
| `trs80disk` | `tools/trs80disk.py`: JV1, JV3 and DMK images into each other, and what they cannot keep; `tools/trs80basic.py`: each change it makes, and what it refuses |
| `pc` | letni-pc's machine with SeaBIOS: its POST, a boot sector from a hard disk image of any size, keys echoed, 50 text rows, mode 07h, a bell with the cursor hidden below the screen, Ctrl+Alt+Del's reboot; the CGA, EGA and VGA modes through the VGA BIOS, their pictures compared with a model of a VGA; the speaker, the Sound Blaster, its MIDI port and the AdLib, listened to; floppies (the controller, booting, a disk changed under DOS) and new images; the mouse; FreeDOS from a small boot disk to its prompt and `DIR` (`test/freedos/mkboot.py` makes the disk at build time from the LiteUSB zip's kernel and shell); the whole LiteUSB image when `PC_FREEDOS_IMG` names it |
| `harness_pc_install`, `harness_pc_update` | letni-pc in the harness: its BIOS files and test disks installed from the firmware on a new card, and over another version's (asked first), then SeaBIOS booting from them |
| `sst` | letni-pc's CPU (Tiny386's core) on a subset of the [SingleStepTests](#the-singlesteptests): 8,732 tests from every opcode file of the 8086, 286 and 386 suites, each one the core passed when the subset was made |
| `test386` | letni-pc's CPU in protected mode: [test386.asm](https://github.com/barotto/test386.asm) (`lib/test386`) as the ROM of a bare machine, which checks segments, gates, paging, faults, V86 mode and task switches, then 44,926 lines of arithmetic against a real 386's; and the single-step trap. A failure names the POST code it stopped in (its README lists them) and the address (`nasm -l` makes a listing) |
| `machine` | boots CP/M 2.2 and 3 from a RAM volume and runs the tools (TERMTEST, ALTSCR, HWINFO, MEM, XLS/XPIP/XERA, AYTEST, AYPLAY, AYTRACK; CP/M's own built from DRI's sources: ED, STAT, SUBMIT, XSUB, DDT, SYSGEN, CP/M 3's COPYSYS; z80pack's CPU, MEMMAP, SURVEY), F83 and WordStar (temporary files on H:, saves back to the document's drive) |

`CPU_TESTS=1 scripts/test.sh` also runs the Z80 exercisers (EXZ80DOC,
EXZ80ALL, CPUTEST under CP/M; about 3 minutes, optimized, no sanitizers).
`SST_TESTS=1` also runs the [SingleStepTests](#the-singlesteptests) when
they are cloned. `ALONE_TESTS=1` also runs every test on its own (`test/test_alone.sh`,
some minutes; CI does; `ALONE_TESTS=only`: nothing else): a test must not lean on what another left behind.
Inside one test program, `TEST_ONLY=mpm ./build/test/test_machine` runs the
tests whose names contain a word (a comma list), `TEST_ONLY==test_wordstar`
exactly one, and `TEST_LIST=1` lists them.

As many tests run at once as there are cores (`JOBS=2` for fewer). The slow
programs are several of ctest's tests each, `machine.1of12` and so on
(`SPLIT_machine` in `test/CMakeLists.txt`): `TEST_SHARD=1/12` runs every
12th of a program's tests from the first. So tests must not share files.

### The SingleStepTests

The [SingleStepTests](https://github.com/SingleStepTests) record what a
real 8086, 286 and 386 do for millions of single instructions: the
registers and memory before, the instruction, and everything after.
letni-pc's CPU runs three suites, the 8086's (`v2/full/core`, 1.36
million tests), the 286's in real mode (1.48 million) and the 386EX's in
real mode (1.76 million):

They are too large for the repository (3.6 GB), so they are optional:

```sh
scripts/setup-toolchain.sh sst   # clone them into lib/sst (git ignores it)
SST_TESTS=1 scripts/test.sh      # the tests, and the suites against their baselines
scripts/sst.sh baseline          # write test/sst/baseline-*.txt
scripts/sst.sh subset            # remake test_sst's subset, test/sst/data
```

`scripts/sst.sh` pins the suites' commits and clones only their tests'
directories; `sst_run` runs them (it needs zlib's headers; about a minute
and a half). Each file's passes are set against
`test/sst/baseline-SUITE.txt`: fewer is a regression and fails, more is
reported, and `scripts/sst.sh baseline` then takes the new counts. The
CPU is a 386, and the 386's suite is the one that counts: it passes 99.98%
of it (`lib/tiny386/UPSTREAM.md` says what it still fails). The 8086's
(85.6%) and the 286's (97.5%) are a rough guide only: where a 386 does
otherwise (#GP for a word at offset FFFF, #UD for a LOCK it refuses) the
baselines take the 386's way, until there are other CPU models.
`SST_DUMP=1 build/test/sst_run -v N FILE` shows the first N failures of a
file with each test's registers and memory. Without the suites, `test_sst` still runs a few of the passing tests
of each file, from the repository, with every `scripts/test.sh`, in
seconds. Remake the subset after a change to the core that the baselines
take.

### The CPU's speed

`pc_bench` boots a disk image on letni-pc's machine, optimized and without
the sanitizers, and prints the instructions run and the host's time for
them. The machine's clock is its own, so the same image runs the same
instructions on every host: compare the MIPS before and after a change to
the CPU, the best of a few runs (they differ by several percent).

Its image is the benchmark in `test/pcbench` (`build.sh`, built into
`build/test/pcbench/BENCH.IMG` with `pc_bench`; nasm and the host's gcc):
`work.c`, a mix of a CRC, block moves, string search, a sort, a byte-code
interpreter and arithmetic, built as 16-bit real-mode code and as 32-bit
protected-mode code, about 33 million instructions each. `pc_bench` times
the two phases (between POST codes B1-B2 and B3-B4) and the memory test after
them (B5-B6), then the 32-bit work with paging on (B7-B8), and stops at the
end; all three checksums must be `9D6783E3`, which
also checks the CPU's arithmetic, and the memory test's `16F16AA0`.
The firmware puts the same image on the card, for the board's speed.

```sh
build/test/pc_bench build/test/pcbench/BENCH.IMG 300
```

FreeDOS's boot is not a measure of the CPU: most of it waits on a port.

The host is not the board: its speed is a guide to a change's cost, and the
board's status line gives the real one.

`pc_bench` is also a way to look into a DOS program by hand on the host.
`PC_BENCH_PPM=FILE.ppm` saves the picture at the end, as core 1 draws it.
`PC_BENCH_SCRIPT=FILE` drives the machine first, a line at a time:
`wait MS` (the machine's time), `type TEXT`, `key NAME` (`enter`, `esc`,
`tab`, `space`, `backspace`, the arrows, `f1` to `f10`, with `s-` for
Shift or `a-` for Alt in front) and `shot FILE.ppm`.
`docs/guide/gen/ppm2png.py` turns the pictures into PNGs.

### The PC's video tests

`test/pcvideo` is a guest of our own that boots by itself and shows a known
screen for each thing a VGA does: `video.c` (`build.sh` makes
`VIDTEST.IMG` of it, with nasm and the host's gcc). It has two users:

- A person, on a board: set-up puts the image on the card (the firmware has
  it), and [the test disks' page](../pc/test-disks.md) says how to use it, with
  pictures of its screens. Run it (`A`) before a release.
- `test_pcvideo`, with every `scripts/test.sh`. It types the keys, and as
  each screen comes up (its number goes to the POST port) compares the
  VGA's memory with what the screen should hold, and the picture core 1
  draws with that memory, at three output sizes.

A new screen goes into `screens[]` in both files, in the same place, and
on the test disks' page. That page's pictures are taken by
`scripts/docs.sh`: `pc_bench` runs the image with the keys in
`docs/guide/gen/vidtest.txt`.

`test_dostests` does the same with a program not ours: it boots
`DOSTEST.IMG` (`test/dostests`: FreeDOS, VGATEST in `lib/vgatest`, the CGA
Compatibility Tester in `lib/cga_comp`), types
VGATEST's menu keys, and checks its fonts screen in all 17 text modes and
its palettes and test cards in the graphics modes; the CGA
tester only up to its menu. It also listens to our `FMTEST`
(`test/dostests/fmtest.asm`): the scale's pitches, and every voice and drum
heard.

`test_pc` boots a small FreeDOS disk (`test/freedos`) for the mouse too:
`test_mouse` with CuteMouse, and `test_mouse_packets` with a guest of our
own that takes each byte at interrupt 12, slowly, as Windows does, and
checks that no motion, click or turn of the wheel is lost.

Code only the tests use lives in `test/`: helpers built on a library's
public API go in `test/test_helpers.h` (included after the libraries'
headers). One that needs a library's internals stays in the library
under `#if DVT_TESTING`, in its header too; only the test build defines
`DVT_TESTING`, so firmware calling it does not compile.

### The Macintosh

The [Macintosh LC](../mac/overview.md) (`src/mac`) is tested without Apple's ROM,
which is not ours to publish. `mac_rom` also starts the real one, and is
skipped unless it is there: `roms/mac/MACLC.ROM`, 512 KB, CRC-32 `71681726`
(git ignores `roms/`). It is the LC's `350EACF0` of the
[ROM archive on archive.org](https://archive.org/details/mac_rom_archive_-_as_of_8-19-2011).
With `MAC_DISK` naming a System 7 disk image (`.iso`: a CD), it also starts
Mac OS from it and tries the mouse, which takes most of a minute.

`mac_run` is the same machine by hand, told what to do by its arguments:

```sh
build/test/mac_run roms/mac/MACLC.ROM disk 3 System-7.5.3.iso blank 0 80 \
  run 45 to 206 140 double run 4 shot tools.ppm
```

`disk ID FILE` and `blank ID MB` give it disks, `ram MB` and `small` (the
512x384 monitor) change it, `free MIPS` runs it as a board does; then `run
SECONDS`, `to X Y`, `click`, `double`, `down`, `up`, `type TEXT`, `command KEY`,
`shot FILE.ppm` and `wav FILE.wav`, which records the sound from there on. Disk images are only read; `save ID FILE` writes a new
file with what the Mac has changed. A build with `-DMAC_TRACE=ON` prints
Egret's packets and the SCSI commands.

### A machine run by a script

The harness (`test/harness`) runs a machine in [the
shell](building.md#a-machine-in-the-shell) on the host, with a simulated
SD card, USB stick, keyboard and clock, as a script says, and writes the
picture the DVI output would show and the sound the DAC would get:

```sh
scripts/harness.sh test/harness/demobox.txt
```

puts its pictures in `build/harness` as PNGs, its recordings as WAVs. When something in the script
fails it stops, says in which line, and prints the screen as text. The same
script always does the same: time passes only as it says, and minutes take
no time.

```
machine demobox
card BOX11.ROM          # a card with that ROM
disk A ONE 160          # a new 160 KB floppy on it, in drive A
key return              # past the start screen
type "hello"
key return
expect "HELLO"          # or the script fails
run 2000                # 2 s of the machine's time
shot hello              # hello.png
hold ctrl+alt+del 2100  # set-up
shot setup
```

| Command | Does |
|---|---|
| `machine NAME` | which machine; always first |
| `mode WxH` | the video mode, `1024x600` if not given; before the machine is on |
| `board NAME` | what the set-up frame's widgets find fitted: `host` (everything, the default), `sock` (no RTC chip, no DAC) or `frankless` (a DS3231, a DAC); the running firmware is made for that board. Before the machine is on |
| `card [FILE...]` | puts in an SD card with these files in the machine's directory (`NAME=OTHER` under another name, `NAME=/PATH` there from the root); later on too, while none is mounted |
| `nocard` | no SD card, as at the start |
| `disk DRIVE NAME [FORMAT]` | puts this disk of the card's in the drive; with a format, by its short name, makes it first. Before the machine is on |
| `stick [FILE...]`, `unplug` | plugs in a USB stick with these files, pulls it out |
| `key CHORD [N]` | presses a key, N times: `a`, `return`, `f1`, `kp7` (the keypad's), `shift+1`, `ctrl+alt+del` |
| `hold CHORD MS` | holds it for MS milliseconds |
| `down CHORD`, `up CHORD` | its keys go down and stay down, or go up |
| `type "text"` | types the text |
| `send "text"` | the terminal's host sends the text; `\e` in it is Escape, `\r`, `\n`, `\a` and `\\` as in C |
| `run MS` | lets MS milliseconds pass |
| `wait "text" MS` | the same until the text shows; fails if it does not in that time |
| `expect "text"`, `absent "text"` | fails if the text does not show, or if it does |
| `lit "A" MS`, `dark "A" MS` | goes on until that name on the status line is lit (a drive being read or written), or is not; fails after MS |
| `shot NAME` | writes the picture |
| `cellshot NAME` | writes the picture with the screen's rows drawn as cells, as letni-pc draws them (bold emboldened, 80 columns) |
| `save PATH` | copies a file of the card's, e.g. `/TRS80/COPY.DMK`, to the output directory |
| `same PATH PATH` | fails unless two files on the card are the same |
| `text` | prints the screen as text |
| `tone HZ MS` | lets time pass until a tone of HZ sounds; fails if none does in MS milliseconds |
| `printed "text"` | the TRS-80's printer (the Line tab's use) got exactly this since the last `printed`; its escapes are those of `send` |
| `sound MS` | waits at most MS milliseconds for any sound |
| `silence MS` | lets MS milliseconds pass; fails if anything sounds |
| `record [NAME]` | records the sound from now on to `NAME.wav`, until the next `record` or the script's end |

The machine is switched on by the first command that needs it. A `FILE` is
one of the machine's (the demo machine's ROMs; another directory can be
given after the script), and `FILE=PATH` puts it under another name or in a
directory. `expect` looks at the machine's whole screen, also under
set-up, and at the shell's rows that show. `tone` wants a tone that makes up
most of the sound for 48 ms, right to about 10 Hz. The sound is as loud as
the machine makes it, whatever the board's settings.

`machine terminal` is the terminal itself, in terminal mode, with its own
set-up and call window (`test/harness/terminal.c`) and a made-up host that
sends back what is typed (and a dial as the `ATD` sent). It starts without the logo, and has no drives: files named by
`card` go in the card's root.

A machine is an entry in `test/harness/machines.c`: what its `main.c` on a
board gives the shell. A script run by `scripts/test.sh` is an `add_test`
in `test/CMakeLists.txt`.

Not simulated: the monitor's signal, USB itself, the stack and how fast
the board is. The harness has its own status line.

## Lint

`scripts/lint.sh` runs clang-tidy (`.clang-tidy`: braces around every
`if`/`else`/`for`/`while`/`do` body) over the sources as `build/test` and
`build/<target>` compile them, so run the tests and a build first.

## Style

C11, tabs, K&R braces, American spelling; comments explain why. Portable
libraries must not include pico-sdk headers: the host build fails if one
does. A new source goes into its library's `CMakeLists.txt`, a new library
into `src/CMakeLists.txt`.
