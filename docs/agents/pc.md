# letni-pc, the PC

Read this before changing `src/pc`, `apps/letni-pc`, `lib/tiny386`,
SeaBIOS's build or the FM chip. What the user sees is in the guide
(`docs/guide/src/pc/`), how it was decided in `docs/ideas/x86.md`, the
changes to the CPU in `lib/tiny386/UPSTREAM.md`.

## Where things run

- **Core 0**: the CPU (`i386.c`), the devices, and the audio interrupt with
  the final mix. The devices are looked at between slices of instructions
  (`pc_run`), on the machine's own time (`pc_time_ns`), never the board's.
- **Core 1**: the picture (`stage_line`, from a ring of lines in SRAM) and,
  while no line is due (`core1_idle` through `video_set_idle`), the fetching of
  the next lines and the FM chip, a sample a call. The Sound Blaster stays on core 0: its samples are in the
  guest's memory, in PSRAM, which core 1 never touches.
- **PSRAM**: the VGA's 256 KB, the ROMs, the guest's RAM, the disks' and
  floppy controller's buffers, the shell's screen cells (core 1 reads only
  `screen_t` itself). **SRAM**: the picture's ring, packed copies of the
  two fonts shown (16 KB, `load_fonts` in `pc_vga.c`: loaded again after a
  write to plane 2, a change of SR03h or a taller mode), the whole CPU (`-O3`, 512 TLB
  entries).
- **Flash**: what `apps/letni-pc/ld/program_cold.incl` lists: DMA,
  floppies, sound cards, ATAPI's commands, set-up.
  A new device's code goes there unless it runs every few instructions.

## Rules and traps

- **The VGA's memory is reached at its uncached address only** (bd adn.30.8):
  `pc_config_t.vram`, which `stage_init` returns. The guest's RAM beside it is
  cached, and the hardware keeps nothing in step: read "Keeping the two views
  apart" in `docs/ideas/pc-psram.md` before touching either. A cached write
  is a crash report (the MPU); a cached read is a stale pixel nobody reports.
- **The picture's lines** (`src/gfx/gfx_stage.c`, `apps/letni-pc/stage.c`): the
  XIP streamer and a DMA channel copy them into the ring, once the image's start
  address is taken. A line that is late shows the one above it, and counts in
  `late`. With few ready core 1 rings a doorbell and core 0 holds the 386.
  `CMAKE_ARGS=-DLETNIPC_STAGE_STATS=1` has the ring's figures on the status line.
  `-DLETNIPC_CYCLE_STATS=1` has core 0's cycles there and a table after BENCH
  (`apps/letni-pc/cycles.h`; bd adn.30.14).
  Around a write to the flash the fetching stops (`nvflash_set_quiet`).
- **Under set-up the guest stands still and its picture is off** altogether
  (`machine_cover`, `machine_uncover` in `main.c`): flash may be written then.
- **SeaBIOS is on the card, not run from the firmware.** After a change to
  `src/pc/seabios` (configuration or patches) the user has to install the
  built-in disks again: say so when handing over. An old BIOS looks like a
  bug of the new code (floppies: DOS's "unknown command given to driver").
  The same goes for the test disks (`test/pcvideo`, `test/pcbench`,
  `test/dostests`).
- The BIOS must build to the same bytes each time (its CRC tells set-up
  whether the card has this firmware's).
- The CPU is a 386 (`cpu_gen` 3). A change to `i386.c`: compare `pc_bench`
  before and after (its paged phase too), run `SST_TESTS=1 scripts/test.sh`,
  and see UPSTREAM.md for what to look at in the disassembly. The host shows a
  loss of some percent, not the board's gain: a change for speed stays only if
  BENCH on the board is faster (`docs/ideas/pc-cpu-speed.md`).
- **The CPU keeps shortcuts to memory** (`fast[]`, `paged[]`, `deny[]`, `hot[]`):
  after a change of a segment, CR0 or the page tables' base call `seg_fast`,
  `seg_fast_all` or `tlb_clear`, or it goes on with the old ones.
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

- `test_gfx_stage` (the ring, against the same lines drawn from the planes),
  `test_pc` (the machine through SeaBIOS, and FreeDOS; the sound and the FM
  chip, listened to), `test_pcvideo`
  (VIDTEST's screens), `test_dostests` (VGATEST, CGA_COMP, FMTEST), `test_sst`
  (the CPU), `test_test386` (its protected mode, paging and the single-step
  trap; it names the POST code it stopped in); `letni-pc-*.txt` in the harness
  (set-up, the install, the guide's pictures).
- By hand: `pc_bench` with `PC_BENCH_SCRIPT` types keys into any image and
  saves pictures (the guide's `hacking/tests.md`).
- A new VIDTEST screen goes into `test/pcvideo/video.c`, `test_pcvideo.c` and
  the guide's `pc/test-disks.md`.

## Known gaps

Split screens and panning (bd adn.5.7), pages in the VGA BIOS's graphics modes
(adn.5.16), 200 and 350 scan lines in text (adn.5.8), CGA's own ports (adn.5.9),
slow ScanDisk (adn.24), line 0 late in every frame where the status line covers
the picture's end (bgk; host model) and once as the picture becomes as high as
the output (adn.30.15), no double faults (a fault while an exception is
delivered resets the PC) or hardware breakpoints (brp), no FPU, no A20 gate.
