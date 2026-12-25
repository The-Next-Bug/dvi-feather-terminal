# letni-pc video loss: suspicions and test plan (adn.30.13, paused 2026-12-25)

## Where it stands
- `f3339ab` (pushed, `build/good`): no crash in use; `late` climbs slowly at 640x480x16; the video dies during a firmware update.
- `a24f39e` (local only, `build/frankless`): the `late` fix; loses video at boot. Don't push it as it is.
- With a few extra cycles in the video interrupt, `a24f39e` ran without a crash and `late` stayed 0. That hides the bug; it doesn't fix it.
- The board stopped working during the last round of updates; cause unknown. A damaged download is possible: UF2 has no checksum of its data, and the final copy into place isn't verified.

## Suspicions
1. **Boot crash:** core 1 returns through a stack pointer that seems 16 bytes too high, at the end of `compose()`. Perhaps the video interrupt lands inside that last `pop`. Unproven; I found no matching chip erratum.
2. **Update video loss:** tied to the FM chip on core 1. One update run by `fm-core0` kept its video. No crash report was seen, so it may be a stalled output or lost monitor lock, not a crash.
3. **One bug or two:** unknown. Both could be core 1 timing.
4. **Ruled out:** core 0's stack overflowing (1964 of 4096 bytes used), core 0 writing into core 1's stack, and a direct flash or PSRAM reference in the FM code.

## Before you're back at the desk (me, on your word)
1. Start from the patch below (it is already saved here).
2. Build both update-test images so they stop after staging and restart without the final copy. That covers the part being tested and can't overwrite the running firmware.
3. Keep the `UPD` line on screen until a key is pressed, so it can't be missed.

## At the desk (you)
1. Reflash over direct USB with a fresh copy of `build/good/frankless/letni-pc.uf2`; check its checksum after copying. Confirm that it boots.
2. Load the new FM-on-core-1 image over USB and run an update from it 3 times. Note the percentage if the video dies, and the `UPD` line.
3. Do the same with the FM-on-core-0 image.
4. Load `build/frankless` over USB to confirm that the boot crash still happens, then the same code with FM on core 0 (I'll build it).

## What the results decide
- `UPD DEAD`: the output stopped; its state shows where. `UPD OK` with a dark screen: the monitor lost lock. `HARD FAULT` or `d0000000`: core 1 crashed.
- Dies only with FM on core 1: fix how the FM shares core 1, or pause it during flash writes.
- FM on core 0 also cures the boot crash: probably one bug. If not, record the interrupted address without changing the timing.
- Then: a fix, the usual tests, builds and lint, and your check of Windows, JEMM386, VIDTEST 12h and `late`. Merge only on your word.

## Files here
- `update-watch.patch`: every temporary diagnostic, on top of `a24f39e` (`git apply`; never commit it applied). Core 1's fault line with its stack pointer and the last interrupted address, the guard on core 1's stack, the stopped-video watch, and the `UPD` line.
- `stack-depth.py`: estimates core 0's deepest stack use from a build's disassembly.
- FM on core 0: the same patch, with `LETNIPC_FM_CORE1` set to 0 in `apps/letni-pc/main.c` (not by `CMAKE_C_FLAGS`, which replaces the board's flags).
- Images: `build/{good,video-watch,fm-core0}/frankless/letni-pc.uf2`, not in git. Last fault line: `d0000000 3a299 sp80fe0 u1964 0000022f 20003129 e000ed00 20001ff1 10000005`.
