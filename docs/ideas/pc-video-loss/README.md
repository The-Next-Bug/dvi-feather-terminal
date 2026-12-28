# letni-pc video loss (adn.30.13)

## User's board, 2026-12-28
- The earlier results by image (`upd-c1`, `upd-c0`, `boot-c0`, ...) are not reliable: a test image that installs nothing stays in place when the next is "installed" from set-up. `told` was never run.
- `tnew` (the DMA fix below): no video loss in any update, 0 late reloads.
- `tnew` then loses the video after some seconds at the PC's command line, until a power cycle. Not explained yet.

## 1. In an update: the DMA reloaded too late (fixed in f789057, probable)
`dma_irq` (`src/video/hstx_dvi.c`) must reload a DMA channel before the other one ends. After a line of pixels the next list (7 to 9 words) fitted the FIFO (8 words) at once: 0.27 to 0.48 us, by mode, some 100 to 180 cycles. Too late at the first blanking line after the picture, the channel sends a line's worth of memory as HSTX commands, and the HSTX stays out of step while core 1 and the DMA go on: no crash, no report.

The fix: the lists are 14 and 15 words, their last part in 5 repeats, so their end waits for the sync pulse: 2.2 to 5.1 us, by calculation. Every program has it.

## 2. At the command line: core 1's stack pointer (suspected)
The faults of 2026-12-25 were no bad copy: two different builds had the same one. `core1_main` runs with sp 20080fd0; `compose()` came back with 20080fe0, 16 bytes too high, so its return address was a saved register, d0000000. 16 bytes are 4 registers: as if `pop {r3-r9, pc}`, interrupted after 4, began again rather than went on. No published erratum found; the 384 MHz clock is far over the chip's rating, so a marginal core is possible too.

## The test (images in `build/`, not in git)
- `build/testA`: f789057 that reports. `build/testB`: the same, and core 1 sets ACTLR.DISMCYCINT (no interrupt inside a push or pop of many registers). Both install updates as usual; the start screen's title says which one runs.
- A fault of core 1, 3 s without a frame, or a late blanking reload restarts the board, and the start screen shows the report until a key. Scroll Lock does the same by hand, for a dark screen that nothing noticed.
- `CORE 1 FAULT` with A and none with B: suspicion 2 holds. `LATE BLANK`: the first fix is not enough. `SCROLL LOCK` with f60 or so and late 0: the signal goes on, look at the monitor and the HSTX.
- `self-report.patch`: testB's changes, on f789057. Never commit it applied.
