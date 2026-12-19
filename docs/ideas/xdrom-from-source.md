# XDROM, XROM and the XDROM Diagnostic — from source

Status: plan, ready to implement (written 2026-12-18 from a research session;
every fact below was verified then; updated the same day with the
diagnostic-boot requirement, decision 4, and the misterblack1 first
addition, decision 5). A clean session can start at the first addition with
no other context. Read `CLAUDE.md` first and run `bd prime`.

## What this is

Recreate, from source, three pieces of TRS-80 Model 4 software the repo does
not yet have as buildable sources:

1. **XDROM v3.33** — Frank Durda, M.A.D. Software, released 1990-05-15. The
   2 KB "ROM C" (3000H-37FFH) replacement for the gate-array Model 4/4D;
   needs the Gen 2 ROM A (sum 8F46).
2. **XROM v3.33** — same author and date; the non-gate-array Model 4
   variant. Differs from XDROM in exactly 3 unreachable padding bytes.
3. **XDROM Diagnostic 1.1** — (c) 1989 M.A.D. Software, version 1(1) of
   1-Apr-89. A 2 KB program assembled to run at 3000H-37FFH, living hidden
   at 3800H-3FFFH on the XDROM chip (a factory-test jumper flips A11 to
   reach it).

Deliverables (per the user's decisions below): full **14 KB machine images**
— `MODEL4G2.ROM` (Gen 2), `XDROM.ROM`, `XROM.ROM`, and `XDROMDIAG.ROM`
(the Diagnostic in ROM C, booting straight into the diagnostic) — built by
the repo's own toolchain, verified byte-exact against checked-in reference
data, and wired into the trs80 app the way `MODEL4.ROM`/`MODEL3.ROM` are;
plus `DIAG4P.ROM`, the vendored GPL diagnostic (the simple first addition,
below). Gen 1 stays the vendored `lib/trs80-roms/model4.rom` (now proven
reproducible from the same data).

## Decisions (user, 2026-12-18)

1. **Image scope**: full 14 KB images; the ROM set includes the Gen 1 and
   Gen 2 images plus the X/XDROM images. (User: "just more work, not work
   that is different in kind.")
2. **Verification**: checked-in reference data plus byte-exact tests, as
   practical; reference Ira Goldklang's site (trs-80.com) in the
   license/third-party docs.
3. **Integration**: wire into the app — build the full 14 KB ROMs and
   include them in the build and app as the other ROM files are loaded.
4. **Diagnostic boot** (user, 2026-12-18, follow-up): "For the x/xd rom we
   should also add a boot diagnostic mode or patch the roms to just
   automatically boot in diagnostic mode." Resolved as the patched-image
   route — and it turns out **no patching is needed**: the stock Gen 2 ROM
   A already routes reset to 3015H and NMI to 3039H (the standard Model 4
   ROM C entry points; see "How boot reaches ROM C" below), and the
   Diagnostic is assembled to run at 3000H-37FFH with its cold start at
   3015H and its NMI entry at 3039H. So `XDROMDIAG.ROM` is Gen 2 ROM A +
   ROM B + the Diagnostic as ROM C, and it boots into the Diagnostic
   as-is. An emulator-side "diagnostic mode" toggle (the factory jumper's
   behaviour) is not needed; it stays a possible follow-up.
5. **First addition** (user, 2026-12-18): "Add
   https://github.com/misterblack1/trs80-diagnosticrom to the mix as a
   simple first addition." → vendor that repo (GPL-2.0, ready-made, no
   disassembly work) as the project's first work item and wire its Model
   4P diagnostic in as a selectable boot ROM. It is a *different* ROM from
   the M.A.D. XDROM Diagnostic 1.1 — both ship, side by side (see "The
   first addition" under The plan).

Defaults taken (not objected to): image file names `MODEL4G2.ROM`,
`XDROM.ROM`, `XROM.ROM`, `XDROMDIAG.ROM`, `DIAG4P.ROM` (8.3, beside
`MODEL4.ROM`/`MODEL3.ROM`); the vendored Gen 1/III files stay untouched;
the 2 KB Diagnostic image stays a build artifact (what a real XDROM chip
carries at offset 1800H-1FFFH) — the installed thing is the 14 KB
`XDROMDIAG.ROM`.

One correction (2026-12-19, bd v0z.6): `XDROMDIAG.ROM` does not fit the
8.3 rule `diskimg_gen.py` enforces (its base is 9 letters), so the
Diagnostic's card name is `XDIAG.ROM` (user's pick; the ROM slot UI shows
"XDROM Diagnostic" from `known[]` either way). The build's output keeps
the name `XDROMDIAG.ROM`; only the name installed to `/TRS80/` (and the
harness's `ROMS.CFG`) is `XDIAG.ROM`.

## Sources and provenance

The disassembly data is from Ira Goldklang's www.trs-80.com; the first
addition's diagnostic ROM comes from its own GitHub repo:

| What | At |
|---|---|
| XDROM Diagnostic 1.1 disassembly | https://www.trs-80.com/sub-disassem-rom-xdrom.htm |
| XROM v3.33 (m134 page, version selector) | https://www.trs-80.com/sub-disassem-rom-m134.htm?v=m4vXROM333 |
| XDROM v3.33 (same page) | https://www.trs-80.com/sub-disassem-rom-m134.htm?v=m4vXDROM333 |
| The misterblack1 diagnostic ROM (the first addition — GPL-2.0 source, not a disassembly) | https://github.com/misterblack1/trs80-diagnosticrom, commit 82f372b (2022-10-10) |

The m134 page embeds the complete disassembly of every Model 4 ROM version
(plus RAM-map rows) as a JavaScript array literal `const disassemblyDataRaw
= [ ... ];` in its HTML — one fetch carries all versions. Original
authorship: XDROM/XROM v3.33 Frank Durda (M.A.D. Software); the Diagnostic
(c) 1989 M.A.D. Software; the Gen 2 ROM A/C and the ROM B portions are
Tandy's and Microsoft's (the same vintage as the vendored `model4.rom`).

## What is established (all verified 2026-12-18)

### The image layout

`TRS80_ROM_SIZE` is 0x3800 (`src/trs80/trs80.h`): a 14 KB image is

- ROM A: 0000H-1FFFH (8 KB)
- ROM B: 2000H-2FFFH (4 KB)
- ROM C: 3000H-37FFH (2 KB)

The trs80 app has one ROM slot at address 0 (`rom_slots` in
`apps/trs80/model4.c`), so each image is a complete 14 KB file.

### The checksums

16-bit sums per region. The published C checksums of the standard ROMs
exclude the printer pass-through bytes at 37E8H-37E9H (FF FF there;
`trs80_memory.c` overwrites them with the printer status at reset — m134
warns that dump/CRC methods need to account for them):

| Image | A (0000-1FFF) | B (2000-2FFF) | C raw (3000-37FF) | C published |
|---|---|---|---|---|
| Gen 1 (m4v10; vendored `model4.rom`) | 9639 | 407C | 178F | 1591 |
| Gen 2 (m4v20) | 8F46 | 407C | 4ABA | 48BC |
| XDROM machine | 8F46 | 407C | 5C1A | 5C1A |
| XROM machine | 8F46 | 407C | 5C1D | 5C1D |
| Model III (vendored `model3.rom`) | 9639 | 407C | 30F6 | 2EF8 |

Published = raw − 0x1FE for the three standard ROMs (the FF FF
pass-through pair); the XDROM's published 5C1A/5C1D are the raw sums (its
37E8H/37E9H are 00 00 on the chip). The A and B sums are raw over the whole
region and match the published values directly.

### The m134 disassembly data

- Extract with the regex `const disassemblyDataRaw = \[(.*?)\n\t\];`
  (`re.S`); every non-empty line inside is a JSON array (strip trailing
  commas).
- Row types (element [0]): `Q` code row, `R` data row (DEFB/DEFW/DEFM/DEFS),
  `A`/`B`/`C`/`E` comment/section rows, `F` EQU row. Only Q/R carry bytes.
- Positional fields (the page's FIELD_ORDER): Q/R are
  `["x01","x02","x04","x05","x06","x07","x08","x11","x12","x13","x14","x15"]`.
  Example R row:
  `["R","4224H","Y","FF","DEFB FFH","","","","<comment>","CNTFLG","DEFB 0FFH","CONTROL KEY FLAG",4032]`
  — [1] address with H suffix, [2] a flag, [3] space-separated hex byte
  tokens (possibly elided with `...`), [4] the mnemonic/DEFB text, [-1] the
  version bitmask.
- The page's VERSION_BIT table: `m1v10:0, m1v11a:1, m1v11b:2, m1v12:3,
  m1v13:4, m3v10:5, m3v20:6, m3v30:7, m3v31:8, m3vGerman:9, m4v10:10,
  m4v20:11, m4vFrench:12, m4vGerman:13, m4vNetwork:14, m4v1AU:15, m4v2AU:17,
  m4vXDROM333:19, m4vXROM333:20`.
- Rows also cover RAM (4000H and up) — filter to 0000H-37FFH.

### The reconstruction algorithm (verified)

For a version bit B over a range:

1. Take the Q/R rows whose mask has bit B set and whose address is in range.
2. Parse row[3]'s hex tokens. Rows elided with `...` were skipped during
   verification and still gave zero gaps in the ROM regions (every ROM row
   is explicit) — but the extractor must expand them (the mnemonic text gives
   the count, e.g. `DEFS 192`) or fail loudly.
3. Rows whose mask equals B exactly are version-specific: collect them and
   apply them last (they override).
4. Other rows: first one wins (skip an address once filled).

Results: zero gaps for all four 14 KB reconstructions, and **the Gen 1
reconstruction is byte-identical to the vendored `lib/trs80-roms/model4.rom`**
(0 differences over 14336 bytes) — proof the data is complete and accurate
across the whole image, so Gen 2, XDROM and XROM are all fully
reconstructable from it.

### XDROM vs XROM

Identical except the 3 unreachable padding spots below, each documented
per-version by a row whose mask is exactly that version's bit:

| Address | XDROM | XROM |
|---|---|---|
| 31A4H-31A5H | 28 0E | 01 27 |
| 3527H-3528H | 54 72 | 7D 5B |
| 37E7H | 04 | 03 |

XDROM-only rows carry mask 524288 (bit 19), XROM-only rows 1048576 (bit 20);
every other X/XD row shares mask 1572864 (both bits).

### The XDROM chip, and the Diagnostic

The XDROM is an 8 KB chip on the XDROM machine:

- Chip 0000H-0FFFH → CPU 2000H-2FFFH: the ROM B code — verified
  byte-identical to `model4.rom[2000:3000]` (0 differences).
- Chip 1000H-17FFH → CPU 3000H-37FFH: the XDROM v3.33 code.
- Chip 1800H-1FFFH → hidden at CPU 3800H-3FFFH: the XDROM Diagnostic,
  reached via the factory-test jumper that flips A11.

The XDROM needs the Gen 2 ROM A (8F46) — hence the full 14 KB XDROM.ROM
image is Gen 2 ROM A + ROM B + the XDROM code.

XDROM Diagnostic 1.1: (c) 1989 M.A.D. Software, version 1(1) of 1-Apr-89;
assembled to run at 3000H-37FFH; two jumps from ROM A (reset `JP 3015H`, NMI
`JP 3039H`); the last 145 bytes, 376FH-37FFH, are unprogrammed FFH; no
published checksum — the xdrom.htm page documents every byte.

### How boot reaches ROM C (the entry mechanism)

Verified in the Gen 1 and Gen 2 reconstructions and in the m134 rows:

- ROM A, both generations: 0000H = `DI / XOR A / JP 3015H` ("Go to the
  Level II BASIC initialization routine" — the standard ROM C bootstrap
  entry) and 0066H = `JP 3039H` ("JUMP to DOSIT at 3039H, the disk NMI
  vector handler"). These are the only ROM A pieces the Diagnostic uses.
- The standard ROM C's: Gen 2 C 3015H = `JP 3426H` ("Jump to 3426H for
  Bootstrap"); 3039H = `IN A,(0E4H) / BIT 5,A / JP ...` (polling the NMI
  latch, port E4H).
- The XDROM code's: 3015H = `JP 309CH` (power-up INIT: interrupt mode 1,
  the system stack from TSTK$ (407DH), the interrupt masks, the CRT
  controller); 3039H = `JP 4049H` — DOSIT **in RAM**, the NMI service
  vector, seeded from the INITR table by the power-up initialization (the
  LDIR at 30D0H). The XDROM's NMI entry jumping into RAM is by design, not
  a data error.
- The Diagnostic's: cold start 3015H, NMI entry 3039H (`JP 3629H`, the FDC
  end-of-sector-read handler). The xdrom page: "With the XDROM 3.33 code in
  place those jumps reach its own 3015H and 3039H; with the Diagnostic in
  place they reach its cold start 3015H and its NMI entry 3039H. Nothing
  else of ROM A is used." Interrupts stay disabled for the whole program
  (no EI); the only NMI it enables is the floppy controller's; it sets its
  stack at 4000H-40FFH (top 4100H) — RAM in the emulator.

Consequence: the Diagnostic as ROM C boots into itself through the stock
Gen 2 ROM A with no patch anywhere. On the real XDROM machine the factory
jumper maps the chip's 1800H-1FFFH into the 3000H-37FFH window to do the
same thing; the image places the Diagnostic there directly. The same image
serves the X and XD machines (it replaces all of ROM C, and both use the
Gen 2 ROM A).

## The plan

### The first addition (do this first): misterblack1's diagnostic ROM

A simple, ready-made addition before the disassembly work (user,
2026-12-18, decision 5): https://github.com/misterblack1/trs80-diagnosticrom
— GPL-2.0, by Dave Giller KI3V, Frank IZ8DWF and Adrian Black (commit
82f372b, 2022-10-10). A modern community diagnostic boot ROM and March
memory test, one image per machine, each within 2 KB (a 2716 EPROM):
Model I/III (`trs80m13diag`, 1317 bytes), Model II (`trs80m2diag`, 2013)
and Model 4P (`trs80m4pdiag`, 1308 — "only tested on a 4P ... expected to
work on the model 4 and 4D as well (all GA and NGA models)"). **It is not
the M.A.D. Software XDROM Diagnostic 1.1** — a different ROM by different
authors; both ship side by side (`DIAG4P.ROM` here, `XDROMDIAG.ROM` from
the work below).

- **Vendor** as `lib/trs80-diagnosticrom/`: the LICENSE (GPL-2.0),
  README.md, Makefile, os.mk, make.bat, spt.md, the three `.asm`/`.bin`/
  `.hex` sets and `inc/`; plus our UPSTREAM.md (repo and commit, GPL-2.0,
  the three authors, and the build note: upstream assembles with George
  Phillips' `zmac`, which we do not vendor, so the upstream `.bin`s ship
  as-is and the `.asm`s are there for reference and rebuilds). Skip
  `documentation/` (17 MB of demo GIFs and board photos); UPSTREAM.md
  links upstream instead.
- **Wrap** the Model 4P image: `DIAG4P.ROM` (14336 bytes) =
  `trs80m4pdiag.bin` (1308 bytes, `.org 0000h` — it is a boot ROM that
  runs with no stack and no RAM at all) padded with FFH to 14 KB, built
  in the CMake chain like the other ROMs (`src/trs80/roms/diag4p_gen.py`,
  `src/trs80/CMakeLists.txt`) and added to the `diskimg_gen.py` entries;
  `known[]` gains `{"Model 4P Diag", TRS80_ROM_SIZE, 0x6818622b}`.
  The M1/III and M2 images stay vendored but unwired (other machines).
  Done 2026-12-18 (bd v0z.1).
- **Test**: `DIAG4P.ROM` equals the vendored bin plus FF padding (and the
  bin matches its `.hex`) — `test/test_diag4p.py` (the `diag4p` test),
  which also checks the CRC against `known[]`. Boot smoke test — the
  harness's `trs80-diag4p` (`test/harness/trs80-diag4p.txt`, with a
  `ROMS.CFG` pointing the ROM slot at `DIAG4P.ROM`): the CPU executes
  from 0000H (DI / IM 1 / the E4H, ECH and F0H writes, then CRTC
  programming through 88H/89H), and the screen shows the diagnostic's own
  text. The text is visible after all, not invisible as first thought:
  the emulator resets to map 0 (`trs80_memory_reset`, xtrs-style), where
  3C00H is the video, and the diagnostic's VBASE is 3C00H; its 84H writes
  (the OPREG) the emulator reads as its own maps, and all of them land on
  map 0 here, so its text stays on screen. The test waits for the banner
  ("M4P TEST ROM"), the two VRAM tests and the DRAM tests, each announcing
  itself and ending `--OK--`. The beeps stay inaudible: they go out the
  cassette port (FFH), which the machine has none of. The real payoff is
  on a bench with a 2716/2732 (the user's side).
- **Docs**: a `docs/THIRD-PARTY.md` row (GPL-2.0; the text is already
  packaged — `scripts/package.sh` copies `docs/licenses/GPL-2.0.txt`),
  the guide's licenses page, and a line on the ROM-set guide page.

### 0. Tracking

Created 2026-12-18: epic **dvi-feather-terminal-v0z** "TRS-80: XDROM, XROM
and the Diagnostic, from source" (P3, sibling of dvi-feather-terminal-9cf
"LS-DOS built from source, and patched" and the TRS-80 machine epic k3o),
with the children below —

| Issue | What | Depends on |
|---|---|---|
| v0z.1 (P2) | the first addition above, misterblack1's diagnostic ROM | — (do first) |
| v0z.2 | step 1, the reference data and the extractor | — |
| v0z.3 | step 2, the assembly sources | v0z.2 |
| v0z.4 | step 3, the build | v0z.3 |
| v0z.5 | step 4, the byte-exact tests | v0z.4 |
| v0z.6 | step 5, the app integration | v0z.5 |
| v0z.7 (P4) | step 6, the docs | v0z.6 |

Conservative git policy: no commits or pushes unless asked.

### 1. Reference data and the extractor (`src/trs80/roms/reference/`)

- Fetch the m134 page and the xdrom.htm page (shortcuts: the research
  session's fetches are cached at
  `/home/jules/.local/share/opencode/tool-output/tool_28a6f379a0015noW4dYfQg1z7l`
  (m134 HTML) and `.../tool_28a6e8e5a001wF7Pd65t3xsJ8J` (the Diagnostic
  page) — they may not persist; the URLs are canonical).
- `extract.py`: parse `disassemblyDataRaw`, filter to the four versions
  (m4v10, m4v20, m4vXDROM333, m4vXROM333), apply the reconstruction
  algorithm, and write the reference images: `m4v10.rom`, `m4v20.rom`,
  `xdrom333.rom`, `xrom333.rom` (14336 bytes each), plus `xdromdiag.rom`
  (2048 bytes) from the xdrom.htm page; the `XDROMDIAG.ROM` reference is
  the Gen 2 image with `xdromdiag.rom` in place of its ROM C (bytes
  3000H-37FFH). That page is a text disassembly,
  not JSON: parse address lines, instruction lines with trailing hex,
  DEFB/DEFM data rows and range rows carefully — an earlier quick parser
  missed some row formats. Verify full coverage of 3000H-37FFH, the FF tail
  at 376FH-37FFH, and the entry jumps at 3015H/3039H.
- Check in the reference rows trimmed to address + bytes only (not the
  site's comments), per version, plus the images; every file's header
  credits trs-80.com / Ira Goldklang and the original authors. Follow the
  `lib/lsdos-src/` precedent (UPSTREAM.md plus a NOTICE-style attribution)
  and record the takedown policy the way `lib/trs80-roms/UPSTREAM.md` does.
- Gate: the m4v10 extraction equals the vendored `model4.rom` byte for byte;
  the four images match the checksum table above.

  Done 2026-12-18 (bd v0z.2), with two deviations from the sketch above:

  - The rows keep the disassembly text (the site's mnemonic for each row)
    beside the address and bytes — the site's comments are not carried.
    "Address + bytes only" would have stranded v0z.3's annotation with no
    checked-in disassembly to work from (the cached fetches may not
    persist); the rows are still the reference, and `extract.py` gates
    them on the checksums either way.
  - The full 14 KB XDROMDIAG reference is checked in as
    `xdromdiag-full.rom` (Gen 2's A and B with `xdromdiag.rom` — the
    2048-byte Diagnostic at its run addresses — in ROM C), so the byte
    test of v0z.5 has an image to compare `XDROMDIAG.ROM` against.

  What landed: `src/trs80/roms/reference/` with `extract.py` (two modes:
  `check` rebuilds the images from the checked-in rows and verifies every
  gate — hermetic, the test runs it; `from-html` regenerates the rows and
  images from the pages, which are not checked in — the m134 one is 3.3
  MB), the five rows files (`rows-m4v10/m4v20/xdrom333/xrom333/xdromdiag.txt`,
  shared rows first-wins then the version-specific ones overriding, in
  page order), the six images, `UPSTREAM.md` and `NOTICE.txt` (the
  Goldklang credit, the authors, the takedown policy per
  `lib/trs80-roms/UPSTREAM.md`). The RAM-map rows elide (`...`, a few, all
  beyond 37FFH); the extractor filters to the ROM range before parsing, so
  they never reach the expansion path, which stays as insurance (expand
  `DEFS n`, else fail loudly). The test is `romref` (`test/test_romref.py`,
  registered beside `diag4p`), and the `docs/THIRD-PARTY.md` and the
  guide's licenses-page entries went in with the data, as v0z.1 did;
  v0z.7 still owes the ROM-set guide page and the `CLAUDE.md` pointer.

  All gates pass. The CRC-32s of the images, for v0z.6's `known[]` (the
  builds have to reproduce them): `m4v20.rom` 667d8bf8, `xdrom333.rom`
  ed6fc8a0, `xrom333.rom` 4b49b8e5, `xdromdiag-full.rom` dd751444
  (`m4v10.rom` 1a92d54d is the vendored `model4.rom`; `xdromdiag.rom`
  f17f01c7 is the 2 KB Diagnostic alone).

### 2. The assembly sources (`src/trs80/roms/`)

Annotated Z80 sources that assemble to the reference bytes, with the
byte-exact test as the gate. Recommended approach: mechanically emit a
baseline `.asm` from the reference rows (guaranteed correct), then
hand-annotate and structure it (labels, routine headers, EQU names from the
disassembly's labels); re-run the byte test after every edit.

- `rom-b.asm` — ROM B (ORG 2000H), shared by every image (407C).
- `rom-a-gen1.asm` — optional but recommended: Gen 1 ROM A (ORG 0000H,
  9639); building it and matching the vendored `model4.rom` end to end
  exercises the whole pipeline. (Gen 1 otherwise stays vendored.)
- `rom-a-gen2.asm` — Gen 2 ROM A (8F46). Differs from Gen 1 in about 100
  rows (recheck when transcribing).
- `rom-c-gen2.asm` — Gen 2 ROM C (raw 4ABA / published 48BC).
- `xrom.asm` — the XDROM/XROM code (ORG 3000H); the 3 differing padding
  spots behind an `IF XDROM` conditional; two wrappers define the symbol
  (`-DXDROM=1` — z80asm supports `-d<symbol>[=<expr>]`; verify IF/ELSE/ENDIF
  with `-d`/SET symbols early; fallback: two small wrapper `.asm` files that
  INCLUDE the common part).
- `xdrom-diag.asm` — the Diagnostic 1.1 (ORG 3000H, the run address; the
  header documents chip offset 1800H-1FFFH and the jumper).
- Image sources that INCLUDE the parts at their ORGs (14 KB each: A+B+C
  contiguous, no gaps): `image-model4g2.asm` (Gen 2 A + B + C),
  `image-xdrom.asm` (Gen 2 A + B + XDROM code), `image-xrom.asm` (Gen 2
  A + B + XROM code), and `image-xdromdiag.asm` (Gen 2 A + B + the
  Diagnostic — boots straight into the diagnostic; no patching, the stock
  ROM A entries deliver the CPU to its cold start, see above).
- Every file header: provenance (the three URLs, the authors, the dates, the
  checksums), derivation notes, and a pointer to `docs/THIRD-PARTY.md`.

  Done 2026-12-18 (bd v0z.3). What landed: the six parts and the four image
  sources above, in `src/trs80/roms/`, mechanically emitted from the
  reference rows by a one-shot tool (`/tmp/opencode/emit_asm.py` — ephemeral,
  not checked in; the rows are the source of truth and the sources are the
  checked-in product). Deviations and findings from the sketch:

  - The sources are emitted as-is, not hand-annotated: every code row keeps
    the site's disassembly text, normalised for z80asm (a letter-leading hex
    gets a leading zero, `F0H` -> `0F0H`, or it assembles as a symbol and
    yields 00; the redundant `A,` of CP/OR/XOR/SUB/AND is dropped; the
    site's `JP HL` becomes `JP (HL)`), and every data row is emitted from
    the row's bytes, never its text — byte-exactness by construction.
    Labels/EQU names were not added; the site's text is the annotation, and
    hand-annotation stays a possible follow-up gated by the byte test.
  - The site splits one instruction across two rows in every A-region
    version (`LD BC,043EH` as 0AEE: 01 + 0AEF: 3E 04). The emitter runs a
    z80asm oracle over every code row (each row assembled on its own, under
    its own ORG, and compared to the row's bytes); those two rows per part
    go out as DEFB with the site's text as a comment. That is the only
    fragment case in the whole set — the B, C, XDROM/XROM and Diagnostic
    regions are all clean.
  - `rom-b.asm` ORGs at 2001H: byte 2000H (2D) is the second byte of the
    `CP 2DH` at 1FFFH, which lives in the ROM A source — the only straddle
    in the set (the B|C boundary at 2FFF/3000 is clean).
  - The `IF XDROM` conditional works with `-dXDROM=1`/`-dXDROM=0` (verified
    on a toy source before transcribing, as the risks section asks); the
    three padding spots are the only version-specific rows, and they are
    plain DEFB data rows.
  - `rom-a-gen1.asm` assembles to the vendored `model4.rom`'s first 8 KB
    plus the straddling byte at 2000H — the pipeline cross-check the sketch
    asks for. (The rows-m4v10 data covers the full 14 KB and equals the
    vendored ROM — v0z.2's gate; Gen 1 itself stays vendored, so no
    Gen 1 image source is emitted.)

  Verification (ad hoc here; the formal test is v0z.5): every part
  assembles with 0 errors, and all four images — `image-model4g2.asm`,
  `image-xdrom.asm` (`-dXDROM=1`), `image-xrom.asm` (`-dXDROM=0`),
  `image-xdromdiag.asm` — are byte-identical to their references
  (`reference/m4v20.rom`, `xdrom333.rom`, `xrom333.rom`,
  `xdromdiag-full.rom`). v0z.4's build assembles them the same way:
  `z80asm -fb -sn -p0 [-dXDROM=n] -o<bin> image-*.asm` (no `-8`, no `-x`),
  run from `src/trs80/roms/` — INCLUDE names are relative to the working
  directory.

### 3. The build (`src/trs80/roms/build.sh`)

Model on `src/machine/cpm/build.sh`: build `lib/z80pack/z80asm` with the host
CC (`"${CC:-cc}" -O2 -w -o ... lib/z80pack/z80asm/*.c`), assemble each image
with a listing, check for `^0 error(s)`, and **fail unless the checksums come
out exact** (gate on the table above, documenting the pass-through-byte
convention). Notes:

- Do not pass z80asm's `-8` flag: it selects the 8080 instruction set
  (`instrset(INSTR_8080)`); these are Z80 sources. The cpm build.sh defaults
  to `-8 -x` for its 8080-mnemonic BIOS sources.
- Check the flag set against the assembler's usage output (cpm uses
  `-fb -sn -p0 -l<lis> -o<bin>`; confirm what `-x` does).
- z80asm supports ORG, DEFB, DEFW, DEFM, DEFS, EQU, SET, IF/ELSE/ENDIF,
  INCLUDE, MACRO/ENDM, REPT, IRP/IRPC, .PHASE/.DEPHASE.
- Wire into CMake the way cpm's build.sh is wired (`src/disks/diskimg.cmake`
  runs it — read that file for the pattern); outputs land in the build dir.

  Done 2026-12-18 (bd v0z.4). What landed: `src/trs80/roms/build.sh`,
  modelled on cpm's: it builds z80pack's z80asm from `lib/z80pack/z80asm`
  with the host CC (`"${CC:-cc}" -O2 -w`), assembles the four images from
  `src/trs80/roms/` (it cds there — INCLUDE names are relative to the
  working directory), each with a listing, checks `^0 error(s)`, and fails
  unless every image comes out at 14336 bytes and the published checksums
  — the table above, with the pass-through convention documented in the
  script: the standard ROMs' published C sums exclude the printer
  pass-through pair at 37E8H-37E9H (FF FF in the image,
  `trs80_memory.c` overwrites them at reset), published = raw − 0x1FE; the
  XDROM chip's 37E8H/37E9H are 00 00, so its published sums are the raw
  ones (the script checks the bytes both ways). The Diagnostic has no
  published C sum: the script gates its A and B sums, its entries (3015H =
  31 00 41, the cold start; 3039H = C3 29 36, the NMI entry — where the
  stock Gen 2 ROM A's jumps land) and its FFH tail (376FH-37FFH) instead.
  No `-8` (Z80 sources); `-dXDROM=1`/`-dXDROM=0` for the XDROM/XROM
  images. Wired into `src/trs80/CMakeLists.txt` the way cpm's build.sh is
  wired in `src/disks/diskimg.cmake`: a custom command running it with
  `CC=${HOST_CC}`, the four `.ROM`s in the build dir
  (`build/<cfg>/src/trs80/roms/`), behind the `trs80_romset` target —
  nothing depends on it until v0z.6 wires the diskimg entries, so the
  firmware build is untouched meanwhile. The four images come out
  byte-identical to the references both standalone and through CMake.

  The 2 KB Diagnostic is not a separate build output: `xdrom-diag.asm`
  assembles to exactly `reference/xdromdiag.rom` (ORG 3000H; z80asm's `-p0`
  writes from the first ORG, verified byte-identical), the reference is
  checked in, and the `romref` test gates its facts — a build would only
  duplicate it, and a second output differing from `XDROMDIAG.ROM` only in
  case would collide on a case-insensitive filesystem.

### 4. Tests

Extend `test/` (`scripts/test.sh` = cmake -S test + ctest) with a test that:

- runs the extraction and checks the reference images against the checksum
  table and the Gen 1 vendored cross-check;
- byte-compares every built image against its reference;
- checks the 3 diff bytes per variant, the sizes (14336 / 2048), and the
  Diagnostic facts (FF tail at 376FH-37FFH, entries at 3015H/3039H).

Follow the existing test style (`test/test_trs80.c`, `test/test_romfile.c`;
`test/trs80_rom.py` is a Python ROM-builder example).

  Done 2026-12-18 (bd v0z.5). The first bullet is the `romref` test (bd
  v0z.2, `test/test_romref.py`): it runs `extract.py` in its hermetic mode
  — the checked-in rows rebuild the checked-in images, and the published
  checksums, the Gen 1 cross-check against the vendored `model4.rom`, the
  XDROM/XROM diff bytes and the Diagnostic's facts all pass. The second
  and third bullets are the new `romset` test (`test/test_romset.py`): it
  byte-compares the four images the build made (the build's
  `src/trs80/roms/`, from v0z.4's build.sh) against the references — every
  image 14336 bytes; `MODEL4G2.ROM` == `m4v20.rom`, `XDROM.ROM` ==
  `xdrom333.rom`, `XROM.ROM` == `xrom333.rom`, `XDROMDIAG.ROM` ==
  `xdromdiag-full.rom` — and keeps the invariants honest: all four share
  the Gen 2's ROM A and B (the first 12 KB), XDROM and XROM differ at
  exactly the three padding spots with the table's values, and
  `XDROMDIAG.ROM`'s ROM C is the 2 KB Diagnostic (`reference/xdromdiag.rom`,
  2048 bytes) at its run addresses, with its cold start (3015H), NMI entry
  (3039H) and FF tail (from 376FH). Wired into `test/CMakeLists.txt`
  beside `romref`; the harness depends on the src build's `trs80_romset`
  target, so the default build makes the images (the v0z.6 smoke tests
  boot them). Full suite: 81/81.

### 5. App integration

- `src/trs80/CMakeLists.txt`: add `MODEL4G2.ROM=`, `XDROM.ROM=`,
  `XROM.ROM=`, `XDROMDIAG.ROM=` to the `diskimg_gen.py` command (beside the
  `MODEL4.ROM=`/`MODEL3.ROM=` entries, ~line 67) and to DEPENDS; they ride
  compressed in `trs80.uf2` and install to `/TRS80/` with the disks (the
  Drives panel's I), loadable from the card through the existing single ROM
  slot.
- `apps/trs80/model4.c`: add `known[]` entries — `{"Model 4 Gen 2",
  TRS80_ROM_SIZE, <crc32>}`, `{"XDROM 3.33", ...}`, `{"XROM 3.33", ...}`,
  `{"XDROM Diagnostic", ...}` (CRC-32 of the built images, computed after
  the build, test-verified). Keep `write_sets()` writing MODEL4.ROM (the
  Gen 1 default); the new ROMs are chosen through the ROM slot UI.
- Boot-smoke-test each new image in the emulator: `XDROMDIAG.ROM` must come
  up in the Diagnostic itself (its cold start at 3015H, then its menu); if
  XDROM misbehaves, investigate before assuming the bytes are wrong — they
  are proven exact against the reference. (What the XDROM changes
  functionally is not yet studied; hardware checks are the user's.)

  Done 2026-12-19 (bd v0z.6). What landed: the four `diskimg_gen.py`
  entries — `MODEL4G2.ROM`, `XDROM.ROM`, `XROM.ROM` and `XDIAG.ROM` (see
  the naming correction above) — beside the `MODEL4.ROM=`/`MODEL3.ROM=`/
  `DIAG4P.ROM=` entries and in DEPENDS, so they ride compressed in
  `trs80.uf2` and install to `/TRS80/` with the disks (the install's
  "disks written" count is unchanged: only disk images count). `known[]`
  gains the four entries with the CRC-32s of the built images (Model 4 Gen
  2 667d8bf8, XDROM 3.33 ed6fc8a0, XROM 3.33 4b49b8e5, XDROM Diagnostic
  dd751444 — verified against the builds); `write_sets()` still writes
  MODEL4.ROM, the new ROMs are chosen through the ROM slot UI. The smoke
  tests (`test/harness/trs80-model4g2/xdrom/xrom/xdiag.txt`, with the
  `trs80_romset_files` target copying the built images and their ROMS.CFGs
  into the harness's directory): the Diagnostic boots into its own menu —
  the banner and Select line over the top four lines of the screen, the
  rows the XDROM Diagnostic keeps at 30A0H, 30E0H, 3120H and 3160H —
  through the stock Gen 2 ROM A's entries, no patching; `MODEL4G2.ROM`,
  `XDROM.ROM` and `XROM.ROM` all boot Level II BASIC — the same "Cass ?" /
  "Memory Size?" / READY flow and banner as the vendored Gen 1 ROM (the
  XDROM's power-up initialization reaches BASIC as the standard ROM C's
  does; nothing misbehaved). Full suite 85/85. What the XDROM changes
  functionally is still not studied; hardware checks are the user's.

### 6. Docs

- `docs/THIRD-PARTY.md`: a new entry — the reference disassembly data and
  the derived sources, from trs-80.com (Ira Goldklang), original authors
  Durda/M.A.D. Software and Tandy/Microsoft; the "Vintage software"
  takedown policy applies (the issue link), following the `lib/lsdos-src` /
  `lib/misosys` precedent.
- `docs/guide/src/hacking/licenses.md`: the matching entry.
- A guide page under `docs/guide/src/trs80/` for the ROM set (what each
  image is, how to load it); mention it in the storage/settings guide if
  user-visible.
- `CLAUDE.md`'s TRS-80 section: a pointer to the new sources dir and images.

## Acceptance criteria

1. `scripts/test.sh` passes, including the new byte-exact tests.
2. The built `MODEL4G2.ROM`/`XDROM.ROM`/`XROM.ROM` are byte-identical to
   the reference extractions; checksums: Gen 2 8F46/407C/48BC (published
   convention), XDROM 8F46/407C/5C1A, XROM 8F46/407C/5C1D.
3. Gen 1 cross-check: the m4v10 extraction equals the vendored
   `model4.rom` (and, if built, the Gen 1 source build equals it too).
4. `XDROMDIAG.ROM`: 14336 bytes, byte-identical to the Gen 2 A + B +
   Diagnostic reference; the 2 KB Diagnostic artifact has the FF tail at
   376FH-37FFH and its entries at 3015H/3039H; booting `XDROMDIAG.ROM`
   lands in the Diagnostic's cold start and shows its menu.
5. App: the new ROMs appear in the built-in set, install to `/TRS80/`, are
   selectable, and boot (smoke test).
6. `scripts/build.sh` (TARGET=pico2-dvi-sock) and `scripts/lint.sh` pass.
7. Docs updated with the Goldklang attribution; bd issues closed; no
   commit/push unless asked.
8. First addition (done first): `lib/trs80-diagnosticrom/` vendored with
   its UPSTREAM.md; `DIAG4P.ROM` builds (the 1308-byte bin + FF padding,
   14336 bytes), is listed in `known[]`, installs and is selectable; the
   boot smoke test shows the CPU executing the diagnostic; the
   THIRD-PARTY.md row carries the GPL-2.0 attribution.

## Risks, and things to check first

- z80asm's flag set and `-d` symbol behaviour with IF — verify on a toy
  source before transcribing 14 KB.
- The Diagnostic page's text formats (the earlier quick parser had gaps).
- Elided `...` byte rows: none in the ROM regions (verified), but fail
  loudly if one appears.
- Whether the emulator runs XDROM correctly (not yet studied; the bytes are
  proven).
- The reference data is copyrighted disassembly from trs-80.com — checked in
  per the user's decision, with attribution and the takedown policy; trimmed
  to address + bytes to limit the surface.
- Transcribing Gen 2's ROM A (~8 KB) is the biggest chunk; mechanical
  emission first, annotation after.
- The Diagnostic running cleanly in the emulator is untested: it keeps
  interrupts off (no EI), uses the FDC's NMI (0066H → 3039H → 3629H, port
  E4H) and its stack at 4000H-40FFH (RAM here); check the xdrom page's
  memory map for what else it touches (the screen?) when wiring the smoke
  test.
- The Diagnostic image is the same for the X and XD machines (one image);
  smoke-test it on both.
- The 4P diagnostic in the emulator: its VBASE (3C00H) is where the reset
  map (map 0) puts video, so its text shows (the harness's `trs80-diag4p`
  waits for it); only the beeps are inaudible (they go out the cassette
  port FFH, which the machine has none of). Upstream tested it on a 4P
  only. Resolved 2026-12-18 (bd v0z.1).

## Pointers

- Saved fetches (may not persist), under
  `/home/jules/.local/share/opencode/tool-output/`:
  `tool_28a6f379a0015noW4dYfQg1z7l` (the m134 HTML, ~16.4k lines),
  `tool_28a6e8e5a001wF7Pd65t3xsJ8J` (the Diagnostic page).
- Precedents: bd epic dvi-feather-terminal-9cf and `lib/lsdos-src/`
  (sources, NOTICE, UPSTREAM.md); `src/machine/cpm/build.sh` and
  `src/disks/diskimg.cmake`; `lib/trs80-roms/UPSTREAM.md`.
- Key files: `src/trs80/trs80.h` (TRS80_ROM_SIZE), `apps/trs80/model4.c`
  (rom_slots, known[], write_sets), `src/trs80/CMakeLists.txt`
  (diskimg_gen.py), `src/trs80/trs80_memory.c` (the 37E8H-37E9H printer
  bytes, VIDEO_III 3C00H / VIDEO_4 F800H), `test/` and `scripts/test.sh`.
- The first addition's upstream: https://github.com/misterblack1/trs80-diagnosticrom
  (commit 82f372b, 2022-10-10; cloned at /tmp/opencode/trs80-diagnosticrom
  during planning — ephemeral, re-clone it).