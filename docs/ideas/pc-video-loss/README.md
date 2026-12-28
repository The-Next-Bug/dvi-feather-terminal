# letni-pc video loss (adn.30.13)

## User's board, 2026-12-28
- The boot crash of `a24f39e` was probably a bad copy over ssh: it boots now. Not chased further.
- Video lost during an update: `upd-c1` (FM on core 1, diagnostics) at 74, 96, 72%; `upd-c0` (FM on core 0, diagnostics) at 10, 6, 32%; `a24f39e` at 92%. Never with `boot-c0` (`a24f39e`, FM on core 0). The update itself went on. No `UPD` or fault line was seen, reason unknown.
- So FM on core 1 alone is not the cause, and the diagnostics, which made `dma_irq` longer, made it worse.

## Suspected cause (not proven yet)
`dma_irq` (`src/video/hstx_dvi.c`) must reload a DMA channel before the other one ends. After a line of pixels the next list (7 to 9 words) fitted the FIFO (8 words) at once: 0.27 to 0.48 us, by mode, some 100 to 180 cycles. Too late at the first blanking line after the picture, the channel sends a line's worth of memory as HSTX commands, and the HSTX stays out of step while core 1 and the DMA go on: no crash, no report.

The fix: the lists are 14 and 15 words, their last part in 5 repeats, so their end waits for the sync pulse: 2.2 to 5.1 us, by calculation. Every program has it.

## The test (images in `build/`, not in git)
- `build/told`: `a24f39e` that counts late reloads. `build/tnew`: the same with the fix. Both stage an update, then restart without the final copy.
- The start screen's title is the result, and stays until a key: `TEST OLD: update 1 staged 1774K, late blank N (first at NK) active N`. Power-off clears it.
- Expected: OLD loses the video, late blank over 0; NEW has 0 and 0 and keeps it. OLD losing it with late blank 0: the suspicion is wrong.
- `late-reload.patch`: the counting, on `a24f39e`. Never commit it applied. `build.sh`'s SRAM-only check then misses `fwupdate_commit_image`: expected.
