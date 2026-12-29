# letni-pc: a faster 386 at the same clock (bd adn.30.14)

Status: done and merged, 2026-12-29. BENCH went from F8/D0 to B7/9D ticks, 36% and 32% faster (some 3.3 and 3.8 MIPS), and CheckIt under EMM386 from 2560 to 2986 Dhrystones (first taken after findings 1 and 3). Findings 1, 2, 3 and 5 are in, 4 was slower and is out, 6 was not tried, nor core 1's code in other SRAM banks (3 to 5% at most). How the code works now is in `lib/tiny386/UPSTREAM.md`; below is how it was found.

A review of `lib/tiny386/i386.c` as main's frankless build compiles it, 2026-12-28 (-O3, all in SRAM). By reading the disassembly; nothing here is measured but the baseline. Estimates are guesses until the board says otherwise.

## Baseline (user's frankless, 384 MHz, 1.35 V, 2026-12-28)
BENCH F8/D0 (248/208 ticks), memory fill 35 copy 69 read 2E. Some 2.44 and 2.88 MIPS by adn.13's scale: 158 and 134 cycles a guest instruction. Still to take: CheckIt, MIPS in DOS, JEMM386, Windows.

## Where an instruction goes
PUSH of a 16-bit register, no paging, counted by hand along the usual path:

| Part | Our instructions, about |
|---|---|
| Next opcode: fetch, prefix state, cycle count, dispatch | 28 |
| The handler up to the address check | 14 |
| `translate` (segment limit, paging off?) | 22 |
| SP, is it video memory?, is it past the RAM?, the store | 19 |
| **All** | **some 84** |

The average guest instruction takes 134 to 158 cycles. If PUSH is typical, that is nearly 2 cycles an instruction: the count is one half of the problem, and waits (taken branches, code and data on the same SRAM, core 1) the other.

Already there: dispatch by computed goto, lazy flags (`cc`), CMP/TEST joined with a following JZ/JNZ (`try_jcc8`).

## Findings, best first

1. **One position, not two.** Every byte fetched updates both `next_ip` and `ifetch.paddr` in memory, and loads `phys_mem` to add it. A host pointer to the next byte, with `next_ip` worked out from it when wanted (jumps, calls, faults, IP-relative reads), saves 4 to 6 instructions a byte fetched, and most instructions fetch 1 to 4. SRAM: less than now. Risk: every reader of `next_ip` must be found; the SingleStepTests check it well. Guess: 8 to 15%.
2. **RAM reached in one step.** An access is checked by `translate` (limit, limit of 0, paging), written to an `OptAddr` in memory, read back, then compared with the video window twice, the end of the RAM and the split flag. For a flat address below A0000h with paging off, one helper can check the limit and return a host pointer; the rest takes today's path. Stack pushes and pops first: always SS, always a word or two. pico-286 gained by the same. Risk: low. SRAM: some KB. Guess: 10 to 15%.
3. **Dispatch.** The opcode goes through a byte on the stack (a store and a load); `cycle` is counted in memory for each instruction, though `stepcount` says the same at the end; `code16` and `sp_mask` are loaded for each instruction, though few change them; every handler jumps back to one loop end, then to its top. Risk: low, but `cycle` is read inside a run (RDTSC, devices): check. Guess: 5 to 10%.
4. **`ea_translate` saves nine registers** and takes five of its arguments on the stack or in high registers, for the common [reg] and [reg+disp8]. A short path for those with few registers. Guess: 3 to 6%.
5. **Paging** (Windows, JEMM386; nothing for BENCH). Any access with CR0.PG set goes through `translate_slow`, `translate_laddr` and `translate_lpgno`, and a write marks the page dirty in the guest's table in the PSRAM each time. A TLB hit tested in `translate` itself, and the dirty mark made once for each entry. Guess: large there, 20% or more. Risk: middling; protected mode has no tests (adn.15 first).
6. **Decoded instructions kept** in a small cache (handler, length, operands). The largest gain in theory, and the largest change: writes to code must be seen, and some 100 KB of SRAM is what there is. Only if 1 to 4 leave it wanted.

Not worth it now: assembly by hand (after 1 to 4, for what is left).

## What only the board can tell
How the waits divide: DWT's counters (cycles, and if the RP2350's M33 has them, the extra cycles of loads and branches) over a BENCH run, with the video on and off. If core 1's share is large, the core's state, TLB and stack in another bank than its code come before item 3.

### The measuring build
`TARGET=frankless BUILD_DIR=build/pc-cycles PROGRAMS=letni-pc CMAKE_ARGS=-DLETNIPC_CYCLE_STATS=1 scripts/build.sh` (`apps/letni-pc/cycles.h`). Without the option the 386's code is at the same addresses as before. BENCH runs with the picture on and off, two seconds each in turn, so its ticks are not a speed; after it a table has a row for each phase and picture:

- `158.2/i`: cycles a guest instruction, whole slices, interrupts included.
- `our`, `cpi`, `lsu`, `fold`: our instructions for one of the guest's, and the extra cycles: long instructions and waits for code; loads and stores; instructions that took none. From samples of one and two guest instructions, so REPs longer than 2000 cycles are left out. `no profiling counters`: the chip has only the cycle counter (the last row's DWT_CTRL, bit 24).
- `lo`, `hi`: the SRAM's lower half (the core's code) and upper (its state, the TLB, the video's lines): accesses to one bank in 100 cycles, and how many in 100 of those met another's.
- The last row times known instructions: a plain one, a load of the address just loaded, a taken branch.

Off, core 1 sleeps between lines; the signal's DMA goes on.

### What it said (user's frankless, 2026-12-28)
Cycles a guest instruction; the ticks stayed F8/D0, so the build measures true.

| | all | our instructions | cpi | lsu | fold | lower SRAM: used, met another |
|---|---|---|---|---|---|---|
| BENCH 16-bit | 158.0 | 115.3 | 30.9 | 13.9 | 4.1 | 39%, 12% |
| picture off | 148.9 | 114.5 | 28.0 | 8.4 | 4.1 | 24%, 5% |
| BENCH 32-bit | 134.3 | 97.4 | 25.3 | 12.7 | 4.1 | 38%, 12% |
| picture off | 128.0 | 97.1 | 23.0 | 8.4 | 4.1 | 24%, 6% |
| MS-DOS prompt, 2.03 MIPS | 186.1 | 137.0 | 35.0 | 20.0 | 5.8 | 36%, 10% |

- The RP2350 has all the counters (DWT_CTRL 40000000). A load after a load is 2 cycles, a taken branch 2.
- Three quarters of the time are our own instructions: findings 1 to 4 first.
- The picture costs 5 to 6%, in the lower half, where core 1's code is too; the upper half is idle (4%). Core 1's code in the scratch banks is worth a try, later.
- FreeDOS with JEMMEX sat halted at its prompt (0.01 MIPS): no figure for paging yet, it needs a program that runs.

### Findings 1 and 3: one fetch position (user's frankless, 2026-12-28)
BENCH C5/AD (197/173 ticks): 26% and 20% faster than F8/D0. Memory fill 33 copy 68 read 28. Kept.

| | all | our instructions | cpi | lsu | fold | lower SRAM: used, met another |
|---|---|---|---|---|---|---|
| BENCH 16-bit | 123.2 | 85.4 | 26.9 | 11.9 | 2.9 | 40%, 17% |
| picture off | 121.1 | 88.7 | 25.8 | 8.6 | 3.2 | 25%, 14% |
| BENCH 32-bit | 112.4 | 77.0 | 23.6 | 11.2 | 3.0 | 38%, 16% |
| picture off | 104.3 | 76.2 | 21.5 | 7.5 | 3.0 | 24%, 13% |
| CheckIt's main benchmark, 1.85 MIPS | 202.9 | 132.8 | 24.2 | 21.8 | 6.8 | 35%, 12% |
| Windows' starfield, 1.61 MIPS | 234.2 | not known | | | | |

- CheckIt: 2560 Dhrystones, "80386, 83.08 MHz"; none was taken before.
- Windows' samples said 0 instructions of ours: the one and the two were always taken at the same places of a loop. They now take turns.
- `late` stood at 188 in Windows and 194 in CheckIt. Not from this work: it climbs in Windows with the core from before it too, in the normal build, and without EMM386 (bd adn.30.15).

### Finding 2: RAM in one step (user's frankless, 2026-12-29)
BENCH B8/9B (184/155 ticks): 7% and 12% faster than C5/AD, 35% and 34% than F8/D0. Memory fill 34 copy 67 read 28. Kept.

| | all | our instructions | cpi | lsu | fold | lower SRAM: used, met another | upper |
|---|---|---|---|---|---|---|---|
| BENCH 16-bit | 114.9 | 83.4 | 25.7 | 6.1 | 2.6 | 33%, 7% | 12%, 3% |
| picture off | 111.7 | 83.9 | 23.2 | 5.7 | 2.6 | 18%, 0% | 9%, 0% |
| BENCH 32-bit | 99.8 | 73.0 | 21.2 | 6.1 | 2.6 | 32%, 7% | 12%, 3% |
| picture off | 95.3 | 73.3 | 18.7 | 5.5 | 2.6 | 17%, 0% | 8%, 0% |

Each segment keeps the length of its part that is plain RAM, and where that is in the host (`seg_fast`), so an access there is one compare and one add. Not only below A0000h: a segment that begins above the video memory too. For the stack's pushes, pops, near calls and returns, and the operands of the common instructions; string instructions still go by `translate`. SRAM: 6 KB. On the host 3 to 8% faster in BENCH's two CPU phases.

### Finding 4: the operand's address (user's frankless, 2026-12-29): slower, taken out
`ea_host` looked the form up by ModRM in a 2 KB table in place of three switches, with four arguments in registers and five registers saved (commit e3053ee). BENCH BE/A3 (190/163 ticks), 3% and 5% slower than B8/9B; memory read 2D, was 28.

| | all | our instructions | cpi | lsu | fold | lower SRAM: used, met another | upper |
|---|---|---|---|---|---|---|---|
| BENCH 16-bit | 119.5 | 87.7 | 25.7 | 7.6 | 3.4 | 33%, 7% | 5%, 1% |
| picture off | 114.8 | 86.6 | 22.5 | 6.8 | 3.3 | 18%, 0% | 3%, 0% |
| BENCH 32-bit | 103.4 | 76.7 | 21.5 | 7.1 | 3.4 | 33%, 7% | 5%, 1% |
| picture off | 100.4 | 76.0 | 18.7 | 6.7 | 3.4 | 18%, 0% | 3%, 0% |
| CheckIt, EMM386, 1.61 MIPS | 234.0 | 135.8 | 33.7 | 23.6 | 5.5 | 32%, 6% | 6%, 1% |
| Windows' starfield, 1.65 MIPS | 228.9 | 126.5 | 38.9 | 20.7 | 7.5 | 31%, 6% | 8%, 2% |

- Some 4 more of our instructions for each of the guest's. Probably the packed arguments and the tests on them; not looked into.
- CheckIt: 2492 Dhrystones, 77.20 MHz (step 2: 2560, 83.08 MHz). Its MIPS and Windows' are of the moment, not of the same instructions, so they do not compare with step 2's.
- With paging on, steps 3 and 4 gave nothing to speak of: every access still goes by `translate_slow`. That is finding 5.

### Finding 5: paging (user's frankless, 2026-12-29)
The board with adn.15's core: BENCH B7/9D, fill 33, copy 67, read 29; CheckIt under EMM386 about 2100 Dhrystones, from 2492 to 2560 before it. The cause: the compiler had folded the table walk into the path of every paged access, and byte reads had lost a shortcut. BENCH has a paged phase now, on its tenth row, so this shows.

The shortcut (`host_paged`, `lib/tiny386/UPSTREAM.md`): a page used lately is reached in one call of 28 instructions. On the host, best of six, 32-bit work with paging: step 3 58 MIPS, adn.15 56, now 70; without paging no change beyond the noise.

On the board, CheckIt under EMM386: 2986 Dhrystones, in the measuring build and the plain one: 42% over adn.15's core, 17% over step 2's 2560, the best before. Windows starts and is stable. Kept. BENCH B7/9D, fill 35, copy 68, read 2B, and with paging B0 (176 ticks, 12% more than the same work without, 157); nothing to compare that row with from before the shortcut. Late lines: 0.

| | all | our instructions | cpi | lsu | fold | lower SRAM: used, met another | upper |
|---|---|---|---|---|---|---|---|
| BENCH 16-bit | 115.6 | 83.4 | 24.9 | 7.9 | 2.2 | 34%, 10% | 12%, 2% |
| picture off | 111.7 | 82.8 | 21.9 | 6.4 | 2.2 | 19%, 5% | 9%, 0% |
| BENCH 32-bit | 100.8 | 73.8 | 21.1 | 7.5 | 2.3 | 34%, 10% | 11%, 2% |
| picture off | 96.2 | 72.2 | 18.3 | 6.1 | 2.2 | 19%, 6% | 8%, 0% |

## Order
A build that reports the counters; then 1 with 3 (the same code), 2, 4, each measured on the board alone; adn.15 and 5 after them.
