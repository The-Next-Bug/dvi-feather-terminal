# The TRS-80 Model 4's ROM (vendored)

The real ROMs of the machine `apps/trs80` emulates. The tests use them
(`test_trs80`, the harness's `trs80-*` scripts), and the program carries
them compressed and installs them with its built-in disks (the Drives
panel's I, `src/trs80/CMakeLists.txt`) as `/TRS80/MODEL4.ROM` and
`MODEL3.ROM`; it loads its ROM from the card as any other (romslots).

| File | CRC-32 | What | From |
|---|---|---|---|
| `model4.rom` | 1a92d54d | The Model 4's ROM, first generation, 60 Hz (chip sums 9639 407C 1591), 14 KB | `var/rom/model4.rom` in https://github.com/apuder/TRS-80 |
| `model3.rom` | bddbf843 | The Model III's ROM (sum 2EF8), 14 KB | Lawrence Kesteloot's https://github.com/lkesteloot/trs80 |

- Vendored: 2026-12-15 (they were in an ignored `roms/trs80/` before)
- License: none. The code is Tandy's and Microsoft's (the BASIC in them is
  Microsoft's); no license comes with these files. They are
  included because, 40 years on, they are abandoned and so widely
  distributed (emulators' repositories, ROM archives) as to be public
  knowledge (user, 2026-12-15). That is no license: if you hold the rights
  and want them removed, open an issue
  (https://github.com/The-Next-Bug/dvi-feather-terminal/issues), as the
  guide's license page says for the vintage software.
