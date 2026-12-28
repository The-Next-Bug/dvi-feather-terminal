# letni-pc's lost picture (bd adn.30.13): what it was

Three faults, found together on the user's Frankless, 2026-12-25 to 28.

## 1. One line late in 640x480 (a24f39e)
The 386 was held before a picture's first line only 300 us after the picture began, but it began just 211 to 250 us ahead: nothing protected that line. `gfx_stage_short` asks after 100 us. On the board: `late` stays at 0 in Windows.

## 2. The picture lost in a firmware update (f789057)
`dma_irq` (`src/video/hstx_dvi.c`) must reload a DMA channel before the other one ends. After a line of pixels the next command list (7 to 9 words) fitted the FIFO (8 words) at once, which left 0.27 to 0.48 us. Too late at the first blanking line, the channel sends a line's worth of memory as commands, and the HSTX stays out of step while core 1 and the DMA go on: no crash, no report. The lists are now 14 and 15 words, their end in 5 repeats, so they wait for the sync pulse: 2.2 to 5.1 us (calculated).

On the board: no loss in any update since, 0 late reloads. The old timing was never run with the same counters, so the cause is probable, not shown.

## 3. Core 1's fault at the command line (2b8bfe5)
`CORE 1 FAULT pc d0000000`, 12 to 39 s after the start. `compose()` returned with sp 16 too high, to a saved r4 in place of its return address. The stack in the report shows that its first instruction, `stmdb sp!, {r3-r9, lr}`, wrote its registers in the right place but moved sp by 16, not 32.

What decided it, each in an image with the same layout as one that faulted:

| Change | Result |
|---|---|
| code moved by 8 bytes (in its 16: the SRAM's banks go by address bits 2 and 3) | no fault; moved back, a fault in 15 s |
| ACTLR.DISMCYCINT on core 1 | faults |
| interrupts off over the push | faults |
| code read-only by the MPU on both cores, compared with flash at the fault | faults, nothing written, code whole |
| **1.35 V in place of 1.30, nothing else** | **runs: Windows 3.11, a game of solitaire** |

So core 1 misexecuted a whole instruction for want of margin at 384 MHz, and the layout decided whether it showed. One board. No erratum found that fits, but the full lists were not read. The cure is `BOARD_CORE_MV` 1350 on the PSRAM boards, which run letni-pc. The others stay at 1.30 V: nothing seen there, though they run the same `compose`.

Lessons: an image that does not fault may only have a lucky layout, so compare symbol addresses before believing it; and a test image that installs nothing stays in place when the next one is "installed" from set-up.

## If it comes back
`self-report.patch`, on f789057: on a fault of core 1 the board restarts by itself and shows the registers, the stack and whether the code in SRAM is whole; Scroll Lock does the same by hand. Never commit it applied.

A lower clock instead (`BOARD_SYS_KHZ` 336000 or 288000 at 1.30 V) was not tried to a clear result.
