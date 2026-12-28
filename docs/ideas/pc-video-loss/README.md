# letni-pc video loss (adn.30.13)

## User's board, 2026-12-28
- The earlier results by image (`upd-c1`, `upd-c0`, `boot-c0`, ...) are not reliable: a test image that installs nothing stays in place when the next is "installed" from set-up. `told` was never run.
- `tnew` (the DMA fix below): no video loss in any update, 0 late reloads.
- `tnew` then loses the video after some seconds at the PC's command line, until a power cycle. Not explained yet.

## 1. In an update: the DMA reloaded too late (fixed in f789057, probable)
`dma_irq` (`src/video/hstx_dvi.c`) must reload a DMA channel before the other one ends. After a line of pixels the next list (7 to 9 words) fitted the FIFO (8 words) at once: 0.27 to 0.48 us, by mode, some 100 to 180 cycles. Too late at the first blanking line after the picture, the channel sends a line's worth of memory as HSTX commands, and the HSTX stays out of step while core 1 and the DMA go on: no crash, no report.

The fix: the lists are 14 and 15 words, their last part in 5 repeats, so their end waits for the sync pulse: 2.2 to 5.1 us, by calculation. Every program has it.

## 2. At the command line: core 1's stack pointer
User's board, 2026-12-28, `testA` after 39 s: `CORE 1 FAULT pc d0000000 lr 2003a409 sp 80fe0 psr 88000000 cfsr 1 late 0/0`. `testB` (ACTLR.DISMCYCINT on core 1) the same, sooner. So it is a fault of core 1 (the boot crash of 2026-12-25 too: no bad ssh copy), the DMA is on time, and an interrupted `pop {r3-r9, pc}` begun again is not it.

- `core1_main` runs with sp 20080fd0. `compose()` came back with 20080fe0, 16 too high, so its return address was `core1_main`'s saved r4, d0000000. The same 16 in every build.
- lr is after `stage_line`'s last call (`gfx_stage_short`): `stage_line` had returned. The pushes and pops in `stage_line`, `gfx_stage_line` and `compose` balance.
- Either `stage_line`'s `pop {r4-r6, pc}` (16 bytes) moved sp twice, or `compose`'s push of 8 registers moved it by 16, not 32. The stack tells: `stage_line`'s saved lr is at 20080fac in the first case, at 20080fbc in the second.

- User's board, 2026-12-28: `testC` (`testA` with the stack's words in its report) does not fault. The user has seen no such loss with the other firmwares (384 MHz too).
- What differs is where the code is. In every image that faulted (`testA`, `testB`, `tnew`, `video-watch`) `stage_line`, `compose` and `dma_irq` have the same place in their 16 bytes; in `testC` and `boot-c0`, which did not, another. The SRAM's banks go by address bits 2 and 3, so the place decides which bank each fetch waits for. A few images only: a lead, no proof.
- So an image that does not fault may just have a lucky layout, and `testD` (`testC` at 336 MHz) says nothing.

- User's board, 2026-12-28: `testE` (`testC` moved by 8 bytes, into `testA`'s layout) faults after 15 s: the layout does decide. Its stack:

```
r4-11 00019c2d 2004c844 2003bc43 5eebedc4 20046900 7fe4f900 00000000 2003d180
80fa0 2003d180 2003a681 00ea8eec 00000010 2004c1b4 2003a661 2004c1f4 2003b957
```

- `stage_line`'s return address (2003b957, in `compose`) is at 80fbc: `compose` called it with sp 80fc0, and should have had 80fb0. So sp was wrong before the call, and `stage_line` is not to blame.
- On that path (line 378, not a frame's first) nothing in `compose` touches sp before the call but its first instruction, `stmdb sp!, {r3-r9, lr}`. What `compose` popped shows that the push wrote its upper half to the right place (`compose`'s return address at 80fcc): sp went down by 16, not by 32.
- User's board, 2026-12-28: `testG` (`testE` with core 1's interrupts off from before the call until after the push) faults the same after 22 s: `stage_line`'s return address (2003b959) again at 80fbc, `compose`'s (2003bc45) again in its right place, line 123. So no interrupt inside the push is needed. One taken as they come back on, just after it, is not excluded.
- No interrupt either between the push and the fault's cause in `testG`'s photo, so `dma_irq` is not entered again there: 80fac still has 400b0000, which `gfx_stage_pump` pushed before `compose` began; an exception's frame would have replaced it.
- The user, 2026-12-28: a further run crashes the same way ("testE"; whether `testF`, or `testE` on another board, is to be asked), and doubts the speed.
- Suspected then: `compose`'s first instruction changed in SRAM (e92d 4380 in place of e92d 43f8 gives exactly this). Disproved by `testH`:
- User's board, 2026-12-28: `testH` (`testE` with the code read-only by the MPU on both cores, and compared with flash at the fault) faults the same after 12 s, line 375: `stage_line`'s return address (2003bb37) at 80fbc, `compose`'s (2003be23) in its right place. No write trapped, and `code 0 bad`: the code in SRAM is whole.
- So the instruction in SRAM is right, and core 1 does not do what it says. Left: the core (or its fetch) has no margin at this clock and voltage, in this layout; or a fault of the chip's design that no list we found names. Neither shown. The bad fetch, if it is one, leaves no trace in SRAM.

- User's board, 2026-12-28: `testI` (`testH` at 1.35 V, nothing else changed) runs: Windows 3.11 and a whole game of solitaire, where `testH` lasted 12 s. So the core's margin at 384 MHz and 1.30 V, in this layout. One board, one run.

The cure: `BOARD_CORE_MV 1350` for the frankless and, by the user's decision, the Feathers with PSRAM (where nothing was seen), every program. The boards without PSRAM, which have no letni-pc, stay at 1.30 V: they run the same `compose`, and a layout can be unlucky there too.

## Still to check on the board
- `build/frankless/letni-pc.uf2` (the real build; on the user's board since 2026-12-28, stable so far, FM on core 1): a long run, Windows, and an update from set-up. Its layout is not `testI`'s, so that it runs proves the cure less than `testI` does.
- The picture coming back after the monitor sleeps: at 432 MHz and 1.35 V it did not (bd cpx.5).
- How warm the chip gets.
- The Feathers with PSRAM at 1.35 V: not run yet.
- The test images named here are deleted; `self-report.patch` makes them again. Not run: `testJ` (288 MHz, 1.30 V); `testF` (336 MHz) unclear. Only needed to choose a lower clock instead.
- `self-report.patch`: `testH`'s changes, on f789057, for a next fault. Never commit it applied.
