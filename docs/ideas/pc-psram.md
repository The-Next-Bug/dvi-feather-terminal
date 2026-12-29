# letni-pc: the PSRAM, the XIP cache and the VGA's memory

Status: the VGA's memory is in the PSRAM (bd adn.30.8, 2026-12-24), after the
trials below, and the whole 386 core in SRAM (adn.30.9, same day). Written as an
analysis at c65d0a5: figures marked *est.* are arithmetic. Background:
[pc-vga-sram.md](pc-vga-sram.md) ("The PSRAM instead" is where this
starts), [x86.md](x86.md).

The questions: is the 386 faster if its RAM is reached around the XIP
cache, and can the picture's memory be in the PSRAM, with DMA staging it
through a small SRAM buffer to the HSTX?

## In short

- **The guest's RAM stays cached.** Around the cache the 386 is 1.7 times
  slower (measured, below).
- **The VGA's 256 KB are in the PSRAM, around the cache,** staged by DMA. The
  frankless had 252 KB of SRAM free with that, against 33 before.
- **A finished RGB565 picture cannot be there:** too much bandwidth.
- **Fonts and palettes stay in SRAM** (user).
- **The SRAM goes first to the whole 386 core** (user), then perhaps to the
  guest's lowest 128 KB.

## The hardware

From the RP2350 datasheet (4.4, 12.14) and the SDK's `hardware_psram`:

- The cache: 16 KB, two ways, lines of 8 bytes, 1 cycle a hit, random
  eviction, write-back, and a write that misses reads the line first. Flash
  and PSRAM share it.
- The PSRAM at 0x11000000 is seen uncached at 0x15000000. The hardware does
  not keep the two in step.
- The PSRAM runs at 128 MHz (384 / 3), four bits a clock: 64 MB/s at most.
  A read is 14 clocks of command, address and wait before its data.
- So, in clk_sys cycles (*est.*): an uncached byte about 60, a 32-bit word
  80, a line fill 105, and some 80 more when a dirty line goes out first.
- Accesses in sequence are chained into one transfer, which is what makes
  long reads fast. Another project measured 41-43 MB/s by DMA at 100.8 MHz
  ([sgnano](https://hackaday.io/page/400253-wringing-analog-rgb-out-of-a-single-rp2350-inside-sgnanos-display-engine-spec-design-amp-measured-performance));
  about 53 at our clock (*est.*).
- The XIP streamer reads a block in the background for a DMA channel. It
  yields to every other access, and waits 9 cycles after a cache miss.
- `XIP_CTR_HIT` and `XIP_CTR_ACC` count hits and accesses.

## The guest's RAM

The core fetches opcodes a byte at a time, so uncached nearly every
instruction would pay some 60 cycles at least once. BENCH, which fits in
the cache, costs 150-170 cycles an instruction (bd adn.13): there the
interpreter is the cost, not the PSRAM.

The test is one line: 0x04000000 added to the guest's RAM pointer in
`take_memory` (`apps/letni-pc/main.c`), the cache cleaned and invalidated
once before. The CPU and the DMA controllers (`i8257_init`) both take that
pointer, so nothing mixes the two views.

**Dropped (user): only the bulk writes and copies uncached** (REP STOS and
MOVS, disk reads). It might gain, as
[others](https://github.com/tinygo-org/tinygo/pull/6460) measured sequential
writes about three times as fast uncached, but it mixes the views:

- a dirty line makes an uncached read stale: clean first;
- a line left in the cache makes later cached reads stale: invalidate;
- a dirty line evicted later overwrites what was written uncached;
- a range's ends share lines with their neighbors, whose bytes an
  invalidate without a clean loses.

The host tests could not see any of these.

**Measured on the frankless (user, 2026-12-24, v0.24.0-6-g64f6a11):** around the
cache is 1.7 times slower, so the guest's RAM stays cached.

| BENCH, ticks | Cached | Around the cache |
|---|---|---|
| 16-bit real mode | 259 | 430 |
| 32-bit protected mode | 220 | 377 |

The status line had 99% hits of 65.0 million accesses a second cached. (Its
100% of 64.9 million in the other build was not read during BENCH: accesses
around the cache count as misses.) The memory test's ticks of that build
mean nothing: the machine's clock went back after a long REP (fixed since).

## The picture

What each choice needs at 60 Hz:

| In the PSRAM | MB/s | Of about 53 |
|---|---|---|
| 800x600 RGB565 | 57.6 | too much |
| 640x480 RGB565 | 36.9 | 70% |
| The VGA's memory, 640x480 in 16 colors | 9.2 | 17% |
| The VGA's memory, 320x200 in 256 colors | 3.8 | 7% |

So the VGA's own memory, not a finished picture: DMA copies each guest line
(320 to 360 bytes) from the uncached window into a ring in SRAM, and core 1
composes from the ring as it does from the planes now.

- **The streamer, not plain DMA.** The DMA has one read port: a plain read
  that waits for the PSRAM (80 cycles and more) holds up the HSTX's channels
  too, whose FIFO lasts about 150 cycles at 800x600. The streamer's FIFO asks for
  the DMA only when a word is there. Its risk: it yields to the CPU, so a long
  REP MOVS that misses all the time may starve it. To be measured, from a ring
  of 16 lines (about 7 KB).
- **The guest's accesses to the VGA's memory must all be uncached,** or the
  DMA reads stale pixels. A planar write is a read and a write, and the
  latches another read: drawing in the 16-color modes slows most.
- **Flash.** An erase or program stops the QMI: the DMA must pause, and the
  guest's picture freezes or blanks.
- **The rule** "core 1 never touches the PSRAM" stays for core 1, but a DMA
  channel reads it for the video (user, 2026-12-24).

### Keeping the two views apart

The guest's RAM stays cached and the VGA's memory would not be, in the same
chip, and the hardware keeps nothing in step. A mistake shows as stale or
wrong pixels, now and then, on the board only. The rules (user, 2026-12-24):

1. **One pointer.** The VGA's memory is only ever reached at its uncached
   address: `pc_config_t.vram` gets it once, as the trial's RAM did, and vga.c,
   pc_vga.c, a clear at start and any copy of it use that. No code keeps the
   cached address.
2. **Clean before the first use.** What the cache still holds of the region
   (PSRAM tests, `extram_clear`) is written out and dropped once, before the
   first uncached write; a dirty line evicted later would overwrite pixels.
3. **Whole lines.** The region begins and ends on an 8-byte line (take it in
   4 KB): a cached neighbor in a shared line, written back, would take
   the pixels beside it back in time.
4. **No whole-cache maintenance that writes.** After 2 no line of the region is
   ever in the cache, so cleaning all (the SDK around a flash erase or
   program) is harmless. An invalidate without a clean is not: it loses the
   guest's RAM.
5. **Order.** The CPU's write buffer: a barrier (`__dmb`) after the guest's
   writes and before a DMA of the same bytes is started, where it matters
   (a page flip); a line read a moment too early only shows a frame late.
6. **What was read ahead.** An image's lines are fetched only once its start address is
   taken, 8 lines before its first (`gfx_vga_t`'s `begun`). The ring's lines, and the XIP streamer's FIFO, are
   copies too: both are dropped when the mode, the start address or the
   memory's owner changes, or the old picture's bytes come out first.
7. **Flash.** Before an erase or program the DMA stops and the stream is
   drained; it starts again only after the PSRAM's window is back.
8. **Set-up's text**, for a while in the VGA's memory (bd adn.30.11), has 20 KB
   of SRAM of its own again: core 1 reads it.

To catch a mistake: the MPU makes the region's cached addresses read-only for
core 0 (it cannot forbid privileged code to read), so a stray write is a crash
report, not a stale pixel. The trial's build 2 also compared each word
the guest read there with the SRAM's: a wrong latch is written back to both, so
comparing the lines drawn does not show it (user, 2026-12-24: a game
flickered in build 2). The board found neither a wrong word nor a stray write.
It was time: the game changes its page without waiting for the retrace, and
draws in the one shown, once it takes longer than its time for a frame. In a
model of the board at 2 to 2.5 MIPS, 0 to 4 of 181 frames showed it with the
VGA's memory in SRAM, 8 or 9 with build 2's accesses (208 ns a read, 156 a
write, *est.*), and 6 to 8 without the read before each write. So what the 386
core gains in SRAM has to pay for the slower VGA, and drawing is the thing to
measure.

### Fonts

They would be the worst case. A scan line of text needs one byte of each
character's glyph, 128 bytes apart in the interleaved planes: nearly every
different character a miss, 2 bytes of 8 in the line of any use, 64 of the
cache's 1,024 sets for all 256 of them. 80 characters are about 8,400 cycles
(*est.*) of a line's 10,100 at 800x600. Uncached it is still about half
the line.

So the two active fonts get a packed copy in SRAM, 256 glyphs x 32 rows x
2 = 16 KB. The guest's writes to plane 2 in text modes go to the copy too,
and a change of font (SR03h) or mode loads it again. A row's 80 cells are
320 bytes in sequence, read once for each text row. The palettes are in SRAM
already.

## What the SRAM is for

1. **The whole 386 core, about 82 KB** (user; done, bd adn.30.9): the code adn.22 and adn.5.6
   moved to flash (60 KB), `-O3` instead of `-O2` (18 KB), the TLB's 512
   entries instead of 256 (4 KB). BENCH lost 2% to the move (252/213 ticks to
   256/218 on the frankless), but runs almost none of that code. JEMM386 and
   Windows do, through the protected-mode interrupts and calls, and paging
   needs the TLB (refills 4.2% to 0.9% of lookups on the host). How much of
   their slowness this is was never measured (bd adn.27); paging itself got its shortcut later ([pc-cpu-speed.md](pc-cpu-speed.md)). The code would also
   leave the cache to the guest's RAM and the bus to the video.
2. **The guest's lowest 128 KB** (dropped, user, 2026-12-28, bd adn.30.10), if the cache's figures say so: no misses
   there, for an address check on each access.

## The order

Since then (2026-12-24, bd adn.30.11): set-up's text gave back 26.6 KB, so the
frankless has 33.5 KB free. `-O3` and the 512-entry TLB (22 KB) fit beside the
whole 256 KB, and the whole core beside about 192 KB.

The core in SRAM can be tried before any video work: with the VGA's memory
at 160 KB (640x480 in 16 colors still fits) there is room for all of it
today. If JEMM386 and Windows gain clearly, that is the reason for the
large step; if not, it is saved.

1. Measure the cache: a model of it in `pc_bench`, the hit rate on the
   status line, a memory test larger than 16 KB in BENCH.IMG.
2. Two builds for the user's board: everything uncached, and the whole core
   in SRAM.
   Measured (user, 2026-12-24, v0.24.0-9-g57eb44d): the whole core in SRAM took
   BENCH from 259/220 ticks to 251/211, 3-4% for about 85 KB. The user goes on
   with the video all the same: the SRAM is wanted for other features too.
3. The staged video. Not in `gfxtest`: it draws with other composers
   (`gfx_packed`, `gfx_cells`, not `gfx_vga`), and has neither the 386's load on
   the cache nor the FM on core 1. Instead a trial build of letni-pc: DMA copies
   each line's bytes from the PSRAM into the ring in time for core 1, which
   checks they came but still draws from the SRAM. The load is the real one, and
   the picture cannot break. A second build adds the guest's uncached
   writes. Built: `src/gfx/gfx_stage.c` and `apps/letni-pc/stage.c`,
   `CMAKE_ARGS=-DLETNIPC_STAGE=1` (the lines) or `2` (the guest's writes and
   latches too, and what came compared with the SRAM). First figures (user,
   2026-12-24, the lines only): 15 of 16 lines ready at the DOS prompt, none
   late; Windows' start, though, starved the streamer for a second or so, some
   140 late lines each half second. So with fewer than 6 lines ready core 1
   rings a doorbell, and core 0 holds the 386 in an interrupt until 12 are
   (300 us at most); the status line's `hold` is the time it took, in us.
   With it (same day): no late lines in either build, Windows' start included,
   at up to 4 ms of `hold` in half a second; no difference in speed to be
   felt; lines that differ from the SRAM only while the guest writes, none on a
   still screen, so the two views stay in step. To pass: no late lines while the CPU
   copies in the PSRAM, and the CPU slower by less than about 10%.
4. Only then letni-pc: the fonts' copy (adn.30.7), the VGA's memory
   (adn.30.8), and the core (adn.30.9, done) and perhaps the low RAM
   (adn.30.10) in what that frees. Since the trial: a late line shows the one above it; an image with no
   border above it begins between the frames, by the time the last gap took, or
   its first lines would always be late; before an image's first line the 386 is
   held from 100 us after its fetching began (300 at first, longer than the 8
   lines it begins ahead: one line late as Windows drew, adn.30.13); the trial's switches and the copy in
   SRAM are gone.
