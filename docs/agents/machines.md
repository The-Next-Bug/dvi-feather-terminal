# Machines, disks and sound

Moved from `CLAUDE.md`, which says when to read this.

## Subsystems

- **Runner** (`src/runner`, bd c0e.7; knows no CPU, SRAM code): runs a
  machine's CPU free or at a set kHz, with timed events on the machine's
  own time (ns). It never waits: ahead of its speed or in HALT it returns
  at once, so `machine_run(us)` may return early (tests wait by time:
  `run_ms`). Behind, it catches up 20 ms at most. A port handler that may
  take long or adds an event calls `check_run` (machine.c). z80pack's own
  limiter (`f_value`) stays off.
- **Z80 machine** (`src/machine/machine.c`): z80pack's CPU state is
  globals, so only machine.c includes its headers. picosim's port map
  plus ours (drive formats 8, file transfer 10, HWINFO 12, serial rate
  14, millisecond tick 68/69, the AY on D8h/D0h); protocols are in
  `machine.h` and the guide's `cpm/reference/ports.md`. FDC I/O to a hard disk
  image is refused until the BIOS asked port 8 about that drive, so
  picosim's BIOSes cannot write over an HD as a floppy. Memory is a table
  of four 16 KB pages (`z80pack/simmem.h`), set only by `select_bank`.
- **TRS-80** (`src/trs80`, bd k3o; design in `docs/ideas/trs80.md`; the
  program is `apps/trs80`): a Model 4 on a second build of z80pack's core with its own
  `sim*.h`. The core's state is globals: a program or test uses dvt_trs80
  or dvt_machine, never both (dvt_ui and dvt_disks bring dvt_machine along:
  name dvt_trs80 first). Memory is a table of 1 KB pages
  (`trs80_memory.c`; LS-DOS writes port 84h for every look at the screen:
  keep that cheap). Interrupt sources go through `trs80_int`/`trs80_nmi`
  (`trs80_internal.h`), never `int_int` itself, which is a level here. The
  real ROMs are in `lib/trs80-roms` (user, 2026-12-15: abandoned and
  widely distributed, taken down on request as the vintage disks): the
  tests use them, and the program installs them with its disks, but loads
  them from the card as any ROM (a 4P's boot ROM perhaps later). LDOS and
  LS-DOS are its built-in disks
  (`lib/misosys`, with the build's changes: `*.fix`, dates to 2079 and the
  board's clock by ports B8h-BBh, `trs80_set_clock`, an `AUTO` that loads the hard disks'
  driver, `HD/DCT` (`src/trs80/dos/hd.asm`, added by `trs80disk.py convert --add`), and the RS-232 one; MODELA/III too), with GAMES, an LDOS data
  disk `tools/trs80disk.py ldos` makes of Misosys's games (Model III mode),
  and LSGAMES, seven of their BASIC ones turned into text for LS-DOS's BASIC
  (`tools/trs80basic.py`; lines changed by hand in
  `lib/misosys/basic6-fixes.txt`; bd k3o.33: a program in the Model III's
  tokens loads there as garbage or hangs it);
  the ROMs are installed beside them: also the Gen 2, XDROM, XROM and XDROM
  Diagnostic ones, assembled from `src/trs80/roms` (bd v0z; byte for byte
  checked against its `reference/`: an edit there must not change a byte)
  and the GPL-2.0 Model 4P diagnostic (`lib/trs80-diagnosticrom`). The sets
  Install writes name `MODEL4G2.ROM`; the slot's default stays `MODEL4.ROM`,
  as a card of an earlier version may have no other. The disk
  controller is `wd1793.c`: portable, driven by one timer the machine gives
  it, on `drives_dmk_*` (src/disks); LS-DOS writes port F4h for every byte of
  a transfer: keep that cheap too. No test uses free running for now: it is
  known not to work correctly (user, 2026-12-14; bd k3o.24).
- **TRS-80 hard disks** (bd k3o.20; the findings are in `docs/ideas/trs80.md`):
  `trs80_hard.c` is the WD1010 on `.HDV` images, `trs80_frehd.c` FreHD's
  commands (GPL-3: a reference for behavior only, never its code),
  `trs80_format.c` the directory a new image has, `dos/hddrv.asm` the driver.
  With drive 0 empty the floppy controller shows the ROM a one-sector disk
  (`boot_track`), which starts `dos/hdboot.asm`. One image is one drive, 13 MB
  at most: no partitions (user, 2027-01-01). Tests: `harness_trs80_hard-*` and
  `boot-*`; the harness's `disk 4 NAME blank` is an image without a format.
- **TRS-80 file commands** (bd k3o.39; the guide's `trs80/moving-files.md`):
  `src/trs80/dos/` has `xdir`, `xcopy`, `xbackup`, `xremove` (XKILL on LDOS) and
  `worms`, one program each for both systems (`xlib.asm`: `CALL DOS`, the LS-DOS
  service's number and the LDOS address after it), on FreHD's file commands and
  an erase of ours (40h). They are on the disks LSUTIL and LDUTIL: the system disks
  have 3 and 9 KB free. Tests: `harness_trs80_utils-*`.
- **Disk images** (`src/disks`, bd c0e.8): a firmware describes its disks
  to `drives_init` (`cpmdisks.c` is the CP/M machine's: `/DISKS80`, port
  8's format numbers), with its drives as slots: label (the key in
  DRIVES.CFG and the sets), formats taken, the machine's unit number,
  fixed or not; `diskcard` is the card they are on (one FATFS; the CP/M machine's
  and the shell's); `drivepanel` is the drives' logic under the Storage tab
  (no screen of its own since bd o62.12.2),
  with hooks (`drivepanel_program_t`) for its built-in disks and formatting
  the card. Callers ask for sectors by track, side, number and
  attributes, never file offsets (a richer image may come behind them).
  drives.c (sector I/O) is SRAM code, drivemount.c and drivecfg.c cold.
  Mounted files use FatFs's fast seek (a 16-word cluster map each): they
  must not grow or be rewritten while mounted.
- **ROM slots** (`src/disks/romslots.c`, bd c0e.10.6; cold): a machine's
  ROMs by slot (default file and address, size, needed), the user's
  choices in ROMS.CFG on the card, never in flash; set-up's Storage tab
  (`w_storage.c`) changes them and copies ROM files from a USB stick
  (never disk images).
  A short file is padded (FFh), a long one runs on into later addresses,
  later slots win; a slot has a named file or none, never one found by
  its checksum (user, 2026-12-13).
- **CP/M disks**: built at build time from source where possible (DRI's
  CP/M 2.2 and 3 sources run under `cpmrun`, our BIOSes, our tools in
  `src/machine/cpm/*.asm`), packed by `diskimg_gen.py` as raw deflate into
  flash and installed to the card by the Storage tab's "The card" (`cpminstall.c`; the built-in disks there
  are replaced, asked first, sets and ROM files kept: user, 2026-12-18; starter sets CPM22,
  CPM3, MPM, WS4). Details: `src/machine/cpm/README.md` and the guide's
  `hacking/building.md#the-cpm-disks`. CP/M 3's BIOS common part must
  stay <= 0300H or GENCPM takes a page off the TPA. MP/M II's XIOS common
  part must be >= C000H.
- **letni-pc's ROMs** (`apps/letni-pc/letnipc_install.c`, `dvt_pc_disks`,
  bd adn.19): SeaBIOS's two files, BENCH, VIDTEST, DOSTEST and the floppy TOOLS (`src/pc/tools`) are in the firmware;
  the same Install writes them, the ROMs over those of other versions (the
  TRS-80's only where missing). The slots' known ROM is the firmware's CRC,
  so `seabios/build.sh` must make the same bytes each time (no date, no
  host name).
- **PSRAM boards** (`PSRAM_BANKS`): Z80 bank 1 is in SRAM (CP/M 3's
  programs run there, bd jey.26), banks 2-15 (48 KB each) then the
  RAM disk (largest format that fits) are taken from `extram`, after the
  statics marked `DVT_PSRAM_BSS` (set-up's cold data); a new PSRAM user
  goes between them. Core 1 never touches the PSRAM. A PSRAM build stops
  at start-up without the chip (`system_need_psram`, called by every
  program before `drives_init`).
- **Sound**: `src/platform/audio.c` builds a 9-instruction I2S PIO
  program at runtime (no pioasm), 32 kHz, two DMA channels each reading a
  1 KB block as a ring (so interrupts off repeat a block rather than run
  through SRAM); `src/sound/` mixes the bell and the AY-3-8910 emulation
  in the refill IRQ (SRAM, non-const tables). `tune.c` and `chiptune.c`
  (set-up's chime, the demo's tune, on the stopped machine's borrowed chip
  through `bios_board_t.chip`) run from the main loop, cold.
- **Speaker** (`src/sound/speaker.c`, bd c0e.9; SRAM code): a machine's
  output level with its time, as samples in a 32 ms ring between the main
  loop and that IRQ (same core, no locks); about 20 ms are kept, corrected
  by a sample now and then. Feed `speaker_advance` the runner's `time_ns`
  after each `runner_run`, not `runner_time` (free running that is ahead of
  the events still to come). Its users: demobox, letni-pc, the Macintosh, and the TRS-80's port 90h
  (bd k3o.7) with its cassette output, port FFh (bd k3o.34; sound only, user,
  2026-12-20): two bits that add up, with the motor (EC bit 1) on only if set-up's
  Tape sound says so (`trs80_set_tape_sound`, bd k3o.35; the default).
- **The Macintosh LC** (`src/mac`, `apps/mac/maclc.c`, bd isx): its seven
  drives are SCSI IDs 0-6, all `fixed` (a change restarts the Mac), but for a
  CD in a CD drive the Mac has not locked (`drives_config_t.changeable`;
  `poll_discs` tells the machine, and takes a CD the Mac ejects out of its
  drive, back at the next bus reset). ID 3 is the CD drive, for CDs only, also when empty: Mac
  OS's CD driver only looks for drives at start, and takes them by mode page
  30h. Its CD
  and floppy images have extensions of their own (`drives_config_t.more`, each of
  the formats of one `kind`), one name space for all; `read_only` formats
  (CDs, Disk Copy images, whose header is `before`) are never made.
  The floppy drive (`mac_swim.c`) works by bytes, not by time: the next one is
  there when the Mac looks, and while it writes MFM the index pulse comes by the
  bytes written. GCR sectors must be interleaved 2:1 (the ROM looks for sector 0
  right after a formatted track). It is `fixed` but `changeable` while empty:
  only the Mac puts a floppy out (`poll_floppy`). New
  disks are blank (`rough`): Mac OS's disk set-up writes driver and volume.
  The modem port (`mac_scc.c`, `mac_serial_t`) is by bytes too: the line's flow
  control paces what is sent; what comes is taken at the rate the program set, as
  the managed modem's 921600 left the Mac time for nothing but its interrupts; `apps/mac/line_glue.c` puts it on the UART
  or the WiFi modem.
  The printer port is LocalTalk by whole LLAP frames (`mac_localtalk_t`, bd isx.19):
  `mac_scc.c` gives the CTS and repeated ENQs' ACKs itself, as a network is too slow
  for them; `src/modem/ltlink.c` carries the frames to Zimodem's `AT+LOCALTALK`
  (LToUDP). The Line tab's Use gives the line to one port or the other
  (`MACLC_USE_*`, `maclc_appletalk`). `tools/ltoudp.py` watches the network's
  transactions, or relays its multicasts to the modem alone (bd isx.25). WiFi loses
  multicasts, at 2 s each for the Mac: `tools/router` is a port for TashRouter that the
  modem finds by broadcast, all else unicast (bd 4ps). TashRouter is GPL-3.0: fetched by
  `run.sh`, never vendored, none of its code in ours.
  Its sound (`mac_asc.c`, `mac_set_sound`, bd isx.6) goes to a speaker, each sample
  from its own time on: those due while the Mac ran late are caught up. Mac OS's volume
  and Mute are only in the volume register's bits 5-7, which MAME's V8 leaves out.
  The parameter RAM is `/MAC/PRAM.BIN`, not the settings store. Apple's ROM is
  never in git, CI or a release.
