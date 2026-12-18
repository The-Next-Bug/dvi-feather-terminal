# The Model 4 ROM set's reference data (from trs-80.com)

The bytes the TRS-80 app's new ROM images are built from and gated on (bd
epic dvi-feather-terminal-v0z): the Gen 1 and Gen 2 standard ROMs, Frank
Durda's XDROM and XROM v3.33, and the XDROM Diagnostic 1.1. These images
are the reference — the assembly sources in `src/trs80/roms/` (bd v0z.3+)
have to match them byte for byte, and the app ships the builds (bd v0z.6)
beside the vendored `lib/trs80-roms/model4.rom` and `MODEL3.ROM`.

| File | Size | CRC-32 | Sums A/B/C | What |
|---|---|---|---|---|
| `m4v10.rom` | 14336 | 1a92d54d | 9639 407C 178F | Model 4 Standard Gen 1 60 Hz; equals the vendored `lib/trs80-roms/model4.rom` byte for byte |
| `m4v20.rom` | 14336 | 667d8bf8 | 8F46 407C 4ABA | Model 4 Standard Gen 2 60 Hz |
| `xdrom333.rom` | 14336 | ed6fc8a0 | 8F46 407C 5C1A | XDROM v3.33 (15 May 1990): Gen 2's A and B, M.A.D. Software's C |
| `xrom333.rom` | 14336 | 4b49b8e5 | 8F46 407C 5C1D | XROM v3.33: the same, differing from the XDROM in the three padding spots (31A4H-31A5H, 3527H-3528H, 37E7H) |
| `xdromdiag.rom` | 2048 | f17f01c7 | — | XDROM Diagnostic 1.1, at its run addresses 3000H-37FFH |
| `xdromdiag-full.rom` | 14336 | dd751444 | — | Gen 2's A and B with the Diagnostic in ROM C: what the app's `XDROMDIAG.ROM` has to match |

The 16-bit sums are per region (A 0000H-1FFFH, B 2000H-2FFFH, C
3000H-37FFH), as the m134 page publishes them. The published C sums of the
standard ROMs exclude the printer pass-through bytes at 37E8H-37E9H (FF FF
there; the emulator overwrites them with the printer status at reset); the
XDROM's and XROM's published sums are the raw sums — 00 00 on the chip at
37E8H-37E9H. The plan (`docs/ideas/xdrom-from-source.md`) carries the
table.

## The rows and the extractor

`rows-m4v10.txt`, `rows-m4v20.txt`, `rows-xdrom333.txt`, `rows-xrom333.txt`
and `rows-xdromdiag.txt` are the site's disassembly trimmed to address +
bytes + disassembly text — the site's comments are not carried — one version
each, in the order the reconstruction applies them: the shared rows
first-wins, then the version-specific ones (the page's rows whose version
mask is exactly that version's bit) override. The images are pure bytes —
the gates forbid anything else inside — so the credit lives in `NOTICE.txt`
beside them.

`extract.py` does both directions:

- `check` (the default, what the test runs): rebuilds every image from the
  checked-in rows and verifies it against the checked-in image, the sums
  above, the Gen 1 cross-check against the vendored `model4.rom`, the
  XDROM/XROM diff bytes and the Diagnostic's facts (the stamp at 3000H, the
  entries at 3015H and 3039H, the FF tail from 376FH). `--out DIR` also
  writes the rebuilt images.
- `from-html M134.HTML XDROM.HTML`: regenerates the rows and the images
  from the pages. The pages are not checked in (the m134 one is 3.3 MB);
  fetch them again and run this to refresh the reference.

## Provenance

- Source: trs-80.com, the TRS-80 Revived Site — Ira Goldklang's archive:
  - https://www.trs-80.com/sub-disassem-rom-m134.htm — the disassembly of
    every Model ROM version, embedded as a JavaScript array
    (`disassemblyDataRaw`), one row per line with a bitmask of the versions
    it belongs to. The four versions here: m4v10 (Gen 1), m4v20 (Gen 2),
    m4vXDROM333 and m4vXROM333. Fetched 2026-12-18.
  - https://www.trs-80.com/sub-disassem-rom-xdrom.htm — the XDROM
    Diagnostic 1.1, as an HTML disassembly at its run addresses. Fetched
    2026-12-18.
- Original code: the Gen 1 and Gen 2 ROMs are Tandy's and Microsoft's (the
  same vintage as the vendored `model4.rom`); XDROM and XROM v3.33 (15 May
  1990) and the XDROM Diagnostic 1.1 ((c) 1989 M.A.D. Software, version
  1(1) of 1 April 1989) are Frank Durda's, M.A.D. Software.
- Checked in: 2026-12-18 (bd v0z.2).
- License: none, as with the rest of the vintage software here (see
  `lib/trs80-roms/UPSTREAM.md`): 40 years on it is abandoned and so widely
  distributed as to be public knowledge. That is no license: if you hold
  the rights and want them removed, open an issue
  (https://github.com/The-Next-Bug/dvi-feather-terminal/issues), as the
  guide's license page says for the vintage software. The rows carry facts
  about the bytes — addresses, bytes, disassembly text — not the site's
  writing.