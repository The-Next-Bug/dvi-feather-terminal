# letni-pc, the PC

Read this before changing `src/pc`, `apps/letni-pc`, `lib/tiny386`,
SeaBIOS's build or the FM chip. What the user sees is in the guide
(`docs/guide/src/pc/`), how it was decided in `docs/ideas/x86.md`, the
changes to the CPU in `lib/tiny386/UPSTREAM.md`.

## Where things run

- **Core 0**: the CPU (`i386.c`), the devices, and the audio interrupt with
  the final mix. The devices are looked at between slices of instructions
  (`pc_run`), on the machine's own time (`pc_time_ns`), never the board's.
- **Core 1**: the picture (`gfx_vga_line`, from the VGA's planes in SRAM) and,
  while no line is due, the FM chip (`fm_idle` through `video_set_idle`,
  a sample a call). The Sound Blaster stays on core 0: its samples are in the
  guest's memory, in PSRAM, which core 1 never touches.
- **PSRAM**: the ROMs, the guest's RAM, the disks' and floppy controller's
  buffers, the shell's screen cells (core 1 reads only `screen_t` itself). **SRAM**: the VGA's 256 KB, packed copies of the
  two fonts shown (16 KB, `load_fonts` in `pc_vga.c`: loaded again after a
  write to plane 2, a change of SR03h or a taller mode), the CPU's hot code.
- **Flash**: what `apps/letni-pc/ld/program_cold.incl` lists: the rare
  instructions (`COLD` in `i386ins.def`), DMA, floppies, sound cards, set-up.
  A new device's code goes there unless it runs every few instructions.
  letni-pc on the frankless is the tightest build: check `__end__`.

## Rules and traps

- **Set-up's font and rows lie in the VGA's memory** (bd adn.30.11), before the
  guest starts and while set-up covers it: `machine_cover` in `main.c` takes the
  guest off core 1 and saves those 20 KB in the PSRAM, `machine_uncover` puts
  them back. Nothing may run the guest, reset it or show its picture in
  between. The shell uncovers before a reset or cold boot.
- **SeaBIOS is on the card, not run from the firmware.** After a change to
  `src/pc/seabios` (configuration or patches) the user has to install the
  built-in disks again: say so when handing over. An old BIOS looks like a
  bug of the new code (floppies: DOS's "unknown command given to driver").
  The same goes for the test disks (`test/pcvideo`, `test/pcbench`,
  `test/dostests`).
- The BIOS must build to the same bytes each time (its CRC tells set-up
  whether the card has this firmware's).
- The CPU is a 386 (`cpu_gen` 3). A change to `i386.c`: compare `pc_bench`
  before and after, run `SST_TESTS=1 scripts/test.sh`, and see UPSTREAM.md
  for what to look at in the disassembly.
- Ports: the fast ones are in `pc.c`, all others in `pc_isa.c`, which has the
  sound card's by the card picked. A port with nothing there reads FFh.
- An interrupt line left up blocks the next interrupt: IRQ 5 is the DSP's
  only, so the MPU-401 raises none.
- The sound card and "Boot from" count from the PC's next reset.
- **DOSTEST has GPL programs** (FreeDOS's kernel and FreeCOM, VGATEST):
  `scripts/package.sh` puts their sources and licenses in letni-pc's ZIP
  (`test/freedos/packages.py`). Another program on it needs the same.
- `core 1 %` on the status line is the picture's lines only, not the FM:
  `late` shows whether the two fit.

## Tests

- `test_pc` (the machine through SeaBIOS, and FreeDOS; the sound and the FM
  chip, listened to), `test_pcvideo`
  (VIDTEST's screens), `test_dostests` (VGATEST, CGA_COMP, FMTEST), `test_sst`
  (the CPU); `letni-pc-*.txt` in the harness (set-up, the
  install, the guide's pictures).
- By hand: `pc_bench` with `PC_BENCH_SCRIPT` types keys into any image and
  saves pictures (the guide's `hacking/tests.md`).
- A new VIDTEST screen goes into `test/pcvideo/video.c`, `test_pcvideo.c` and
  the guide's `pc/test-disks.md`.

## Known gaps

Split screens and panning (bd adn.5.7), pages in the VGA BIOS's graphics modes
(adn.5.16), 200 and 350 scan lines in text (adn.5.8), CGA's own ports
(adn.5.9), slow ScanDisk (adn.24), paging and V86 mode slow (adn.27), no tests
of protected mode (adn.15), no A20 gate.
