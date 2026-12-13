# CI and releases

GitHub Actions (`.github/workflows/ci.yml`) runs the same scripts as a
local build. Its runners install the pinned toolchain with
`scripts/setup-toolchain.sh` and cache it.

| Job | What it does |
|---|---|
| `disks` | the built-in CP/M disk images, once (`scripts/disks.sh`): `test` and `build` wait for it and compile its output in (`DISKIMG_DIR`) instead of each making them |
| `test` | the host tests (JUnit report) and lint over them |
| `build` | the firmware programs for each target (a matrix of the six boards), lint; keeps each program's UF2, BIN, ELF, disassembly and map, and build-info. The extras (keyview, gfxtest, demobox) are not built: `PROGRAMS=keyview` locally |
| `docs` | this guide (`scripts/docs.sh`) |
| `package` | the release ZIP (the terminal only) |
| `release` | `v*` tags only: a GitHub Release with the ZIP, the guide's ZIP and `CHANGES.md` as its notes; a tag with a hyphen (`v0.11.3-rc1`) makes a pre-release |
| `pages` | release tags without a hyphen only: publishes this guide to GitHub Pages |

## The release ZIP

`scripts/package.sh` collects every built target, one folder per board
(`<target>/`: the terminal's UF2 once, as `FIRMWARE.UF2`, its BIN,
`build-info.txt`),
`FLASHING.txt`, `THIRD-PARTY.md` and `licenses/`, `CHANGES.md` (the commits
since the previous tag), this guide as `guide/`, `SHA256SUMS`, and the
source of the built commit.

## Releasing

One tag releases every packaged firmware at the same version (for now the
terminal alone). Push an annotated tag:

```sh
git tag -a vX.Y.Z -m "dvi-feather-terminal X.Y.Z"
git push origin vX.Y.Z
```

Planned work and known issues are tracked with `bd` (beads): `bd ready`,
`bd list`.
