# CI and releases

GitHub Actions (`.github/workflows/ci.yml`) runs the same scripts as a
local build. Its runners install the pinned toolchain with
`scripts/setup-toolchain.sh` and cache it.

| Job | What it does |
|---|---|
| `disks` | the built-in CP/M disk images, once (`scripts/disks.sh`): `test` and `build` wait for it and compile its output in (`DISKIMG_DIR`) instead of each making them |
| `test` | the host tests, two jobs at once: `suite`, all of them (JUnit report) and lint; `alone`, each test on its own. Both use every core; nasm (apt) for the PC's guests |
| `pc-card` | letni-pc's card (`scripts/pc-card.sh`): its ROMs, FreeDOS and the test images, as `letni-pc-card` |
| `build` | the firmware programs for each target (a matrix of the six boards), lint; installs nasm too (apt; for letni-pc's built-in disks); keeps each program's UF2, BIN, ELF, disassembly and map, and build-info. keyview too (set-up's test bed); the extras (gfxtest, demobox, mactrial) are not built: `PROGRAMS=gfxtest` locally |
| `zimodem`, `zimodem-xhc3f` | the WiFi modem's firmware for the ESP-12F and the XH-C3F (`scripts/build-zimodem.sh`), with its own cached toolchain |
| `docs` | this guide (`scripts/docs.sh`), after `build`: the [memory figures](memory.md#each-boards-figures) come from every board's build; nasm (apt), as the harness that makes its pictures has letni-pc |
| `package` | the release ZIPs: one for each firmware, the modem's, the guide and the source |
| `release` | `v*` tags only: a GitHub Release with those ZIPs, the guide's ZIP and `CHANGES.md` as its notes; a tag with a hyphen (`v0.11.3-rc1`) makes a pre-release |

## The guide online

`.github/workflows/pages.yml` puts the guide on GitHub Pages, after each CI
run that passed for `main` or a release tag (or by hand: Actions, Pages, Run
workflow):

| Under `https://the-next-bug.github.io/dvi-feather-terminal/` | |
|---|---|
| `latest/` | the newest release's guide |
| `latest-dev/` | `main`'s, as of its last CI run that passed |
| `v0.22.0/` and so on | the last five releases' (from v0.22.0 on), by tag |
| anything else | addresses from before v0.22.0, which go on to `latest/` |

Each guide there has a list of the versions in its menu bar
(`docs/guide/version.js`), and one that is not the latest says so. Nothing
is built again for it: `docs/guide/gen/pages_site.py` puts the site together
from the guides' ZIPs in the releases and the `guide` artifact of `main`'s
run. Older releases keep their guide in their ZIPs. A pre-release has none
on the site.

## The release ZIPs

`scripts/package.sh` makes them all from the finished builds. Each firmware has
one, with a folder for each board (`<target>/`: its UF2 once, as `FIRMWARE.UF2`,
its BIN, `build-info.txt`), a readme, `THIRD-PARTY.md`, the license texts of what
it holds in `licenses/`, `CHANGES.md` (the commits since the previous tag) and
`SHA256SUMS`:

| ZIP | Program | Readme |
|---|---|---|
| `dvi-terminal-<version>.zip` | the terminal | `FLASHING.txt` |
| `dvi-trs80-<version>.zip` | the [TRS-80](../trs80/overview.md) | `docs/TRS80.txt` as `README.txt` |
| `dvi-letni-pc-<version>.zip` | [letni-pc](../pc/overview.md), for the boards with PSRAM | `docs/LETNI-PC.txt` |
| `dvi-mac-<version>.zip` | the [Macintosh LC](../mac/overview.md), for the same boards: nothing of Apple's is in it | `docs/MAC.txt` |

What belongs to all of them has ZIPs of its own:

| ZIP | What is in it |
|---|---|
| `dvi-modem-<version>.zip` | the WiFi modem's firmware and its licenses, `esp12f/` and `xhc3f/` |
| `dvi-guide-<version>.zip` | this guide |
| `dvi-source-<version>.zip` | `source/`, the built commit with its submodules, so that it builds as it is; `modem/`, the sources of the modem's firmware; `freedos/`, those of the FreeDOS programs on letni-pc's test disk |

The GPL and the LGPL ask for some of that source, so `dvi-source` goes out with
every release.
`package.sh` fails when a board's build lacks one of its programs.

## Releasing

One tag releases every packaged firmware at the same version: the terminal,
the TRS-80, letni-pc and the Macintosh. Push an annotated tag:

```sh
git tag -a vX.Y.Z -m "dvi-feather-terminal X.Y.Z"
git push origin vX.Y.Z
```

A tag with a hyphen, such as `vX.Y.Z-alpha1`, makes a pre-release. It has all the
firmwares too, and its guide is in the ZIPs only.

Planned work and known issues are tracked with `bd` (beads): `bd ready`,
`bd list`.
