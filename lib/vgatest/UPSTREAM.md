# VGATEST, vendored

[VGATEST](https://github.com/barotto/VGATEST) by Marco Bortolin, version
1.5 (commit 905460440c23cf033eaf078b779236fcb70182aa, 2026-09-05), a DOS
program that shows what a VGA does in its text and graphics modes. GPL-3.0
or later (`COPYING`); parts by Robert C. Pendleton, public domain.

For letni-pc's test disk (`test/dostests`, bd adn.18.10): it runs on the
emulated PC and is in no firmware.

- The source is the tag v1.5's, unchanged, without `.gitignore` and
  `data/compute_sin_acos`, a compiled helper (its source is there).
- `VGATEST0.EXE` is the 16-bit program from the author's release,
  `VGATEST-1.5-DOS.zip`
  (<https://github.com/barotto/VGATEST/releases/tag/v1.5>, SHA-256
  `fd5a229310a05e18008864642b510e6033999df17111f4ce66fa408a50ac9681`),
  built with Open Watcom by `build-linux.sh`.
- Not here: the release's `VGATEST.EXE`, the same program in 32 bits, as
  it needs the release's `dos4gw.exe`, which is not free software.
