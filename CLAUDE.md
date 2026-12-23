# Project Instructions for AI Agents

<!-- BEGIN BEADS INTEGRATION v:1 profile:minimal hash:6ffdf896 -->
## Beads Issue Tracker

This project uses **bd (beads)** for issue tracking. Run `bd prime` to see full workflow context and commands.

### Quick Reference

```bash
bd ready              # Find available work
bd show <id>          # View issue details
bd update <id> --claim  # Claim work
bd close <id>         # Complete work
```

### Rules

- Use `bd` for ALL task tracking — do NOT use TodoWrite, TaskCreate, or markdown TODO lists
- Run `bd prime` for detailed command reference and session close protocol
- Use `bd remember` for durable project facts — not per-tool memory files, which fragment across accounts; keep per-operator preferences in your harness's own memory

**Architecture in one line:** issues live in a local Dolt DB; sync uses `refs/dolt/data` on your git remote; `.beads/issues.jsonl` is a passive export. See https://github.com/gastownhall/beads/blob/main/docs/core-concepts/sync-concepts.md for details and anti-patterns.

## Agent Context Profiles

The managed Beads block is task-tracking guidance, not permission to override repository, user, or orchestrator instructions.

- **Conservative (default)**: Use `bd` for task tracking. Do not run git commits, git pushes, or Dolt remote sync unless explicitly asked. At handoff, report changed files, validation, and suggested next commands.
- **Minimal**: Keep tool instruction files as pointers to `bd prime`; use the same conservative git policy unless active instructions say otherwise.
- **Team-maintainer**: Only when the repository explicitly opts in, agents may close beads, run quality gates, commit, and push as part of session close. A current "do not commit" or "do not push" instruction still wins.

## Session Completion

This protocol applies when ending a Beads implementation workflow. It is subordinate to explicit user, repository, and orchestrator instructions.

1. **File issues for remaining work** - Create beads for anything that needs follow-up
2. **Run quality gates** (if code changed) - Tests, linters, builds
3. **Update issue status** - Close finished work, update in-progress items
4. **Handle git/sync by active profile**:
   ```bash
   # Conservative/minimal/default: report status and proposed commands; wait for approval.
   git status

   # Team-maintainer opt-in only, unless current instructions forbid it:
   git pull --rebase
   bd dolt push
   git push
   git status
   ```
5. **Hand off** - Summarize changes, validation, issue status, and any blocked sync/commit/push step

**Critical rules:**
- Explicit user or orchestrator instructions override this Beads block.
- Do not commit or push without clear authority from the active profile or the current user request.
- If a required sync or push is blocked, stop and report the exact command and error.
<!-- END BEADS INTEGRATION -->

**Git here (user, 2026-12-22), over the block above:** commit freely on a
branch, push only when asked ("Git" below).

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
| `src/pc`, `apps/letni-pc`, `lib/tiny386`, SeaBIOS | `docs/guide/src/pc/overview.md` (no `docs/agents/` file yet) |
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
`apps/trs80/` is a TRS-80 Model 4, `apps/letni-pc/` a 386 PC (PSRAM boards,
unreleased). Libraries are `src/<name>/` (static `dvt_<name>`), most portable
and host-tested, with no pico-sdk includes; only `apps/` link SDK libraries.

Rules that hold everywhere:

- **Core 1** does only video. It must never touch flash, `const` data (which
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
  feather-rp2350-hstx-adalogger; for `trs80`, the frankless).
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
- Git: work on a branch; commit there regularly, unasked, once tests, a
  build and lint pass (commits stay local). Push (`git push`, `bd dolt
  push`), merge to `main` (`git merge --no-ff`) and tag only when asked.
  Chain git steps with `&&`. Remotes: `origin` (GitHub, primary) and
  `gitlab`, a mirror: every push to `origin` (branches, `main`, tags) is
  pushed to `gitlab` too, at once (user, 2026-12-23). Tags `vX.Y.Z` make a GitHub release and
  publish the guide to Pages; with a hyphen, a pre-release. CI is
  `.github/workflows/ci.yml`; its status is not visible from here.
- About once a release, before the tag, audit this file, `docs/agents/` and
  the guide against the code: stale facts, text repeated between them, and
  this file's length (under 200 lines) (user, 2026-12-19).
- bd: the pre-commit hook re-exports `.beads/issues.jsonl` after `bd close`;
  check `git status` after a commit, amend if needed before switching.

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
- keyview is not packaged; the release has the terminal's ZIP (with the
  guide and the source of everything) and the TRS-80's (its UF2s only; its
  ROMs and GAMES stay inside trs80.uf2: user, 2026-12-15, bd k3o.11.3).
