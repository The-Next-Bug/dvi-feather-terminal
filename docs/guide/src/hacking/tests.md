# Tests and lint

## Host tests

`scripts/test.sh` builds the portable libraries for the host with gcc and
AddressSanitizer/UndefinedBehaviorSanitizer and runs the unit tests in
`test/` with CTest:

| Test | Covers |
|---|---|
| `board` | `board.h`'s checks on every board header and on broken variants |
| `screen`, `palette` | the cell buffer, saved rows, the palettes |
| `vtparse`, `term` | the escape sequence parser and the terminal personalities |
| `raster`, `splash` | lines to pixels at both widths (every pixel of the demo checked), the logo |
| `hidkeys`, `vtkeys`, `blank`, `keyname` | key events from keyboard reports, the key codes sent, screen blanking, key names |
| `settings`, `setup` | the settings records, SET-UP and its panels |
| `clock`, `rtc` | dates, the wall clock, the RTC chip drivers on a fake bus |
| `ay` | the AY-3-8910: tones, noise, envelopes, levels, stereo, tunes |
| `xonxoff` | XON/XOFF decisions |
| `sdformat`, `xfer`, `usbvol` | card formats, port 0Ah's files, which stick is `USB:` |
| `runner` | the machine runner: set speeds, events, HALT, with a CPU and a clock of its own |
| `record` | the settings record every firmware uses |
| `uf2`, `lz` | firmware update checks, the image decompressor |
| `machine` | boots CP/M 2.2 and 3 from a RAM volume and runs the tools (TERMTEST, ALTSCR, HWINFO, MEM, XLS/XPIP/XERA, AYTEST, AYPLAY, AYTRACK; CP/M's own built from DRI's sources: ED, STAT, SUBMIT, XSUB, DDT, SYSGEN, CP/M 3's COPYSYS; z80pack's CPU, MEMMAP, SURVEY), F83 and WordStar (temporary files on H:, saves back to the document's drive) |

`CPU_TESTS=1 scripts/test.sh` also runs the Z80 exercisers (EXZ80DOC,
EXZ80ALL, CPUTEST under CP/M; about 3 minutes, optimized, no sanitizers).

Code only the tests use lives in `test/`: helpers built on a library's
public API go in `test/test_helpers.h` (included after the libraries'
headers). One that needs a library's internals stays in the library
under `#if DVT_TESTING`, in its header too; only the test build defines
`DVT_TESTING`, so firmware calling it does not compile.

## Lint

`scripts/lint.sh` runs clang-tidy (`.clang-tidy`: braces around every
`if`/`else`/`for`/`while`/`do` body) over the sources as `build/test` and
`build/<target>` compile them, so run the tests and a build first.

## Style

C11, tabs, K&R braces, American spelling; comments explain why. Portable
libraries must not include pico-sdk headers: the host build fails if one
does. A new source goes into its library's `CMakeLists.txt`, a new library
into `src/CMakeLists.txt`.
