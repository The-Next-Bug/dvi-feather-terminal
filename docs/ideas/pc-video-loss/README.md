# letni-pc video loss: suspicions and test plan (adn.30.13, resumed 2026-12-28)

## Where it stands
- `f3339ab` (pushed, `build/good`): no crash in use; `late` climbs slowly at 640x480x16; the video dies during a firmware update.
- `a24f39e` (local only, `build/frankless`): the `late` fix; loses video at boot. Don't push it as it is.
- With a few extra cycles in the video interrupt, `a24f39e` ran without a crash and `late` stayed 0. That hides the bug; it doesn't fix it.
- 2026-12-28: the board was reflashed over USB and works again. It had stopped working during the last round of updates; cause unknown. A damaged download is possible: UF2 has no checksum of its data, and the final copy into place isn't verified.

## Suspicions
1. **Boot crash:** core 1 returns through a stack pointer that seems 16 bytes too high, at the end of `compose()`. Perhaps the video interrupt lands inside that last `pop`. Unproven; I found no matching chip erratum.
2. **Update video loss:** tied to the FM chip on core 1. One update run by `fm-core0` kept its video. No crash report was seen, so it may be a stalled output or lost monitor lock, not a crash.
3. **One bug or two:** unknown. Both could be core 1 timing.
4. **Ruled out:** core 0's stack overflowing (1964 of 4096 bytes used), core 0 writing into core 1's stack, and a direct flash or PSRAM reference in the FM code.

## The test images (built 2026-12-28)
All for the frankless, over USB. An `upd` image stages the file, then restarts
without the final copy: whatever FIRMWARE.UF2 is, the running image stays. Its
`UPD` line stays on the start screen until a key is pressed.

1. `build/upd-c1`: FM on core 1. Run set-up's update 3 times. Note whether the video dies, at what percentage, and the `UPD` line.
2. `build/upd-c0`: the same with FM on core 0.
3. `build/frankless` (`a24f39e`): does the boot crash still happen?
4. `build/boot-c0`: `a24f39e` with FM on core 0 and no diagnostics. Does it boot? Don't run an update from 3 or 4: they do the final copy.

The line: `UPD OK|DEAD C1|C0 <KB>K w<longest frame>/<normal frame, us> l<line> n<channel> <DMA state> pc<core 1, last interrupted>`.

## What the results decide
- `UPD DEAD`: the output stopped; its state shows where. `UPD OK` with a dark screen: the monitor lost lock; `w` well over the normal frame means the signal stalled. `HARD FAULT` or `d0000000`: core 1 crashed.
- Dies only with FM on core 1: fix how the FM shares core 1, or pause it during flash writes.
- FM on core 0 also cures the boot crash: probably one bug. If not, record the interrupted address without changing the timing.
- Then: a fix, the usual tests, builds and lint, and your check of Windows, JEMM386, VIDTEST 12h and `late`. Merge only on your word.

## Files here
- `update-watch.patch`: every temporary diagnostic, on top of `a24f39e` (`git apply`; never commit it applied). Core 1's fault line with its stack pointer and the last interrupted address, the guard on core 1's stack, the stopped-video watch, the `UPD` line, and no final copy.
- `stack-depth.py`: estimates core 0's deepest stack use from a build's disassembly.
- FM on core 0: the patch has a CMake option, `CMAKE_ARGS=-DLETNIPC_FM_CORE1=OFF`.
- `scripts/build.sh` ends in an error with the patch: the SRAM-only check misses `fwupdate_commit_image`, which the compiler drops as the copy is never reached. Expected; the rest of the check must pass.
- Images: `build/{good,upd-c1,upd-c0,boot-c0}/frankless/letni-pc.uf2`, not in git. Last fault line: `d0000000 3a299 sp80fe0 u1964 0000022f 20003129 e000ed00 20001ff1 10000005`.
