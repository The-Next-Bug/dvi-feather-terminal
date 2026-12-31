# Project Instructions for AI Agents

One file for every agent: `AGENTS.md` is a symlink to `CLAUDE.md`. Do not run
`bd setup codex` or `bd setup claude` here, even if `bd` suggests it: their
generated text has another git policy.

## Git: commit as we go, push and merge only when told

- **Commit as you go**, without asking: on a branch, each finished piece of
  work (at least one commit per bd issue, each building on its own), once the
  host tests, a firmware build and lint pass. Commits stay local.
- **Do not push, merge or tag until the user says so**: no `git push`, no
  `bd dolt push`, no merge into `main` or another branch. These reach shared
  history or publish. A go-ahead covers the push or merge it names, not
  later ones; without one, finish by saying what is ready to go.
- This takes precedence over `bd prime`'s git advice and over any skill that
  commits only on request or pushes by itself (`bd-next`'s push step).
- When told to merge into `main`: `git merge --no-ff`. When told to push:
  `origin` (GitHub, primary), then at once the same to `gitlab`, its mirror
  (branches, `main`, tags; user, 2026-12-23).
- Tags `vX.Y.Z` make a GitHub release and publish the guide to Pages; with a
  hyphen, a pre-release. CI is `.github/workflows/ci.yml`; its status is not
  visible from here.
- Chain git steps with `&&`. The pre-commit hook re-exports
  `.beads/issues.jsonl` after `bd close`: check `git status` after a commit,
  amend if needed before switching.

## Issues: bd (beads)

`bd` holds all task tracking: no TodoWrite, TaskCreate or markdown TODO
lists. `bd prime` prints the project's memories and the full command
reference; run it if a hook has not already.

```bash
bd ready                # available work
bd show <id>            # details
bd update <id> --claim  # claim it; also --notes, --description (`bd edit` opens an editor and hangs)
bd create "Title" --description="..." --type=task --priority=2
bd close <id>           # done
```

- Durable project facts go in `bd remember`; per-operator preferences in your
  harness's own memory.
- Issues live in a local Dolt database (`.beads/embeddeddolt`), synced through
  `refs/dolt/data` on the git remote; `.beads/issues.jsonl` is a passive export.
- Ending a session: file issues for what remains, close what is finished, and
  report the changes, the checks run and what waits for a push or merge.

## Shell

Nobody can answer a prompt in an agent's shell, so a command that asks hangs.
`cp`, `mv` and `rm` may be aliased to `-i`; `command cp`, `command mv` and
`command rm` skip the alias (`cp -f` does not: with `-i` it still asks). Use
`-o BatchMode=yes` with `ssh` and `scp`, and `-y` with `apt-get`.

## Build & Test

Everything installs under `.toolchain/` (git-ignored); there is no system
CMake or Arm GCC on the dev host. Use the scripts:

```bash
git submodule update --init   # not pico-sdk's own submodules
scripts/setup-toolchain.sh    # pinned tools (versions in toolchain.env)
scripts/test.sh               # host unit tests (gcc + ASan/UBSan, ctest in build/test)
scripts/build.sh              # TARGET=<boards/NAME.h> (default pico2-dvi-sock) -> build/<target>/dvi_terminal.uf2
scripts/harness.sh SCRIPT     # a machine in the shell run by a script (test/harness), its pictures as PNG
scripts/lint.sh               # clang-tidy over build/test and build/$TARGET (build both first)
scripts/docs.sh               # the user guide (mdBook, API reference) -> build/docs/html
scripts/all.sh                # everything CI does: disks, tests, every board, lint, docs, package
```

The scripts are quiet under Claude Code (`VERBOSE=0`, set by
`CLAUDECODE=1`): a line per step and, on a failure, the lines that say why
and the log to read (`build/logs/`, `build/<target>/*.log`). Do not
redirect them into `build/` yourself; scratch files go in the scratchpad.

**Before handing work back, always run `scripts/test.sh`, a firmware build
and `scripts/lint.sh`.** Hardware checks are done by the user: no board is
attached to the dev host, and Docker cannot simulate CI. Every test must
pass alone (`ALONE_TESTS=1`). One test: `TEST_ONLY==test_wordstar
./build/test/test_machine`.

Lint wants every if/else/for/while/do body in a `{ }` block (`else if`
allowed), and sees code under `#if` only as each build configures it: lint
both build/test and the board you changed.

**A user-visible change updates its page** in the user guide,
`docs/guide/` (mdBook). The README is a short overview: details go in the
guide.

## Read before you change

The details are in `docs/agents/`. Read the file for the area first; do not
load the others.

| Changing | Read |
|---|---|
| libraries, CMake, programs, `lib/`; core 1, video modes, clocks; what runs from SRAM or flash | `docs/agents/architecture.md` |
| settings, the store, the flash map, firmware update or identity | `docs/agents/settings-flash.md` |
| set-up (`src/bios-ui`, `src/ui`), the shell, saving settings, the host harness | `docs/agents/setup-ui.md` |
| `src/machine`, `src/trs80`, `src/runner`, `src/disks`, ROMs, CP/M disks, PSRAM, sound | `docs/agents/machines.md` |
| `src/pc`, `apps/letni-pc`, `lib/tiny386`, SeaBIOS, the FM chip | `docs/agents/pc.md` |
| `src/term`, screen/raster, keys, USB, UART, modem, telnet, printer; any hardware oddity | `docs/agents/terminal-io.md` |
| boards and pins, build knobs, the guide's structure, packaging, SRAM headroom | `docs/agents/build-boards.md` |

The guide's `hacking/how-it-works.md` and `hacking/source-map.md` (under
`docs/guide/src/`) are the overview.

## Boards

A board is `boards/<target>.h`. Targets: `pico2-dvi-sock` (default),
`feather-rp2350-hstx`, `feather-rp2350-hstx-psram`, both also with
`-adalogger`, `frankless` (the user's; the only one with the WiFi modem),
and `experimental/*` (never run, not in CI).

## Architecture Overview

A VT100 serial terminal with DVI output on the RP2350 (no RP2040). A second
mode turns the screen and keyboard into the console of a Z80 CP/M machine;
`apps/trs80/` is a TRS-80 Model 4, `apps/letni-pc/` a 386 PC,
`apps/mac/` a Macintosh LC (both PSRAM boards). Libraries are `src/<name>/` (static `dvt_<name>`), most portable
and host-tested, with no pico-sdk includes; only `apps/` link SDK libraries.

Rules that hold everywhere:

- **Core 1** does only video, and between its lines letni-pc's FM chip
  (`video_set_idle`). It must never touch flash, `const` data (which
  lands in flash) or the PSRAM: its code is `__not_in_flash_func`, its data
  non-const.
- **Core 0** runs the main loop on a 2 KB stack: big scratch arrays are
  static. Nothing calls malloc; no localtime, scanf or float printf.
- Everything runs from SRAM (`COPY_TO_RAM` stays ON) except the cold
  objects listed in `ld/` and `apps/<name>/ld/`. Nothing may run from flash
  on core 1, between `video_init` and `nvflash_retime`, while flash is
  erased or programmed, or in the update's final copy. Hot paths stay in
  SRAM.
- **SRAM is nearly full**: after adding static data or code, check `__end__`
  in `build/<target>/dvi_terminal.elf.map` is **<= 0x2007f800** (tightest:
  the terminal on the Feathers without PSRAM).
- **Section tags and field keys of the settings store are never reused or
  given another meaning.** Flash pairs 0-2 stay reserved. Only set-up's save
  (F10 or its Exit tab) writes settings.
- The firmware identity's layout (`src/settings/firmware_id.h`) never
  changes, and programs are never renamed.
- A program or test uses dvt_trs80 or dvt_machine, never both.

## Conventions & Patterns

- Style: C11, tabs, K&R braces, comments explain why; match surrounding
  code. American spelling (color, gray, center, license, -ize) except in
  third-party texts. A new source goes into its library's CMakeLists.txt;
  a new library into `src/CMakeLists.txt` (RP2350 ones under
  DVT_FIRMWARE) and the programs' `target_link_libraries`.
- Code or data derived from another project (even reworked, or used only
  as a reference for logic) is credited in the file's header comment
  (project, file, copyright holder, license), listed in
  `docs/THIRD-PARTY.md` and the guide's `hacking/licenses.md`, and its
  license text is shipped: from the submodule, or from `docs/licenses/`
  via `license` lines in `scripts/package.sh`. Check the upstream file's
  own license: MAME is GPL as a whole, but `ay8910.cpp` is BSD-3-Clause.
- No paths outside the project in code, tests or scripts (user,
  2026-12-13); files that must not be published go in a directory git
  ignores, as `roms/`.
- C written by a Python script keeps `\r`, `\n`, `\x1b` escaped (raw
  strings or a quoted heredoc), not raw control bytes; check with
  `grep -rlP --include='*.[ch]' '[\x00-\x08\x0b-\x1f]' src apps test`.
- About once a release, before the tag, audit this file, `docs/agents/` and
  the guide against the code: stale facts, text repeated between them, and
  this file's length (under 200 lines) (user, 2026-12-19).

### User decisions to respect

- Flow control defaults to none; 80 columns use the full width; no
  centered 8x16 layout.
- Deferred nice-to-haves: smooth scrolling, double-size lines,
  scrollback in PSRAM.
- No raw TCP (JetDirect) printing; no `+++` at a print job's end
  (Zimodem treats it as data after a backlog).
- CP/M 3 parts built from DRI's sources are ours to change (no compare
  with picosim's binaries but `dri3.py --compare`, by hand).
- `WIFI_MODEM` needs PSRAM_BANKS: no SRAM to spare on the other boards.
- keyview is not packaged. The release has a ZIP for each firmware: the
  terminal, the TRS-80 (its ROMs and GAMES stay inside trs80.uf2: user,
  2026-12-15, bd k3o.11.3), letni-pc (user, 2026-12-23; the only DOS in it
  is the built-in test disk DOSTEST: 2026-12-24) and the Macintosh (never
  Apple's ROM or software: user, 2026-12-30); and one each for the guide,
  the modem's firmware and the source of everything, which the GPL parts
  need in every release (user, 2026-12-31).
