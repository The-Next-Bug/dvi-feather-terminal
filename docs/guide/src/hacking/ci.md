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
| `package` | the release ZIPs: the terminal's, the TRS-80's, letni-pc's and the Macintosh's |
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
[letni-pc](../pc/overview.md) is another, `dvi-letni-pc-<version>.zip`, with
the boards that have PSRAM and `docs/LETNI-PC.txt` as its `README.txt`, and the
[Macintosh LC](../mac/overview.md) one more, `dvi-mac-<version>.zip`, for the
same boards with `docs/MAC.txt`: nothing of Apple's is in it.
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
