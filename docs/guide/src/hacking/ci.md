# CI and releases

GitHub Actions (`.github/workflows/ci.yml`) runs the same scripts as a
local build. Its runners install the pinned toolchain with
`scripts/setup-toolchain.sh` and cache it.

| Job | What it does |
|---|---|
| `disks` | the built-in CP/M disk images, once (`scripts/disks.sh`): `test` and `build` wait for it and compile its output in (`DISKIMG_DIR`) instead of each making them |
| `test` | the host tests (JUnit report) and lint over them |
| `build` | the firmware programs for each target (a matrix of the six boards), lint; keeps each program's UF2, BIN, ELF, disassembly and map, and build-info. keyview too (set-up's test bed); the extras (gfxtest, demobox) are not built: `PROGRAMS=gfxtest` locally |
| `zimodem`, `zimodem-xhc3f` | the WiFi modem's firmware for the ESP-12F and the XH-C3F (`scripts/build-zimodem.sh`), with its own cached toolchain |
| `docs` | this guide (`scripts/docs.sh`), after `build`: the [memory figures](memory.md#each-boards-figures) come from every board's build |
| `package` | the release ZIPs: the terminal's and the TRS-80's |
| `release` | `v*` tags only: a GitHub Release with both ZIPs, the guide's ZIP and `CHANGES.md` as its notes; a tag with a hyphen (`v0.11.3-rc1`) makes a pre-release |
| `pages-upload`, `pages` | release tags without a hyphen only: publish this guide to GitHub Pages, the upload and the deploy apart (a deploy right after its upload may not find it yet) |

## The release ZIPs

`scripts/package.sh` collects every built target into
`dvi-terminal-<version>.zip`, one folder per board
(`<target>/`: the terminal's UF2 once, as `FIRMWARE.UF2`, its BIN,
`build-info.txt`),
`FLASHING.txt`, `THIRD-PARTY.md` and `licenses/`, `modem/` (the WiFi
modem's firmware, its sources and licenses, `modem/xhc3f/` the XH-C3F's),
`CHANGES.md` (the commits
since the previous tag), this guide as `guide/`, `SHA256SUMS`, and the
source of the built commit with its submodules, so that it builds as it is;
this guide also on its own as
`dvi-terminal-<version>-guide.zip`.

The [TRS-80](../trs80/overview.md) is a ZIP of its own,
`dvi-trs80-<version>.zip`: the same board folders with `trs80.uf2` as
`FIRMWARE.UF2`, `trs80.bin` and `build-info.txt`, `README.txt`
(`docs/TRS80.txt`), `THIRD-PARTY.md`, the license texts of what it holds,
`CHANGES.md` and `SHA256SUMS`. Its guide and source are the terminal ZIP's.
`package.sh` fails when a board's build lacks either program.

## Releasing

One tag releases every packaged firmware at the same version: the terminal
and the TRS-80. Push an annotated tag:

```sh
git tag -a vX.Y.Z -m "dvi-feather-terminal X.Y.Z"
git push origin vX.Y.Z
```

Planned work and known issues are tracked with `bd` (beads): `bd ready`,
`bd list`.
