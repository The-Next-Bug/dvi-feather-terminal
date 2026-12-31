#!/usr/bin/env bash
# Build the user guide (docs/guide, bd 1ay) as a static HTML site:
# build/docs/html/index.html. scripts/package.sh makes the release's dvi-guide ZIP of it.
#
# Steps: build docgen and the machine harness with the host tests' build
# (test/CMakeLists.txt) and run them (screenshots from the firmware's own
# portable code, of the demo machine, the TRS-80 (its keyboard page, trs80-guide.txt)
# letni-pc's set-up (letni-pc-guide.txt), the Macintosh's (mac-guide.txt) and letni-pc's video tests
# (docs/guide/gen/vidtest.txt, by pc_bench)),
# turn its PPMs into PNGs, write the tables from headers
# (gen_tables.py: HWINFO items, board pins), the firmware's size and free
# SRAM from the boards' builds (gen_memory.py) and the version, stage them
# with docs/guide/src, run mdBook, then Doxygen for the platform's API
# reference (docs/api, bd t1s: api/ beside the guide's pages), then check every internal link.
#
# Environment overrides:
#   DOCS_BUILD_DIR  output root (default: build/docs)
#   REQUIRE_BUILDS=1  fail when a board is not built at this commit (CI);
#                   otherwise the guide says so in place of its figures
#   TEST_BUILD_DIR  the host build docgen is built in (default: build/test)
#   TOOLCHAIN_DIR   toolchain location (default: <repo>/.toolchain)
#   VERBOSE, LOG_DIR  the output (scripts/lib/output.sh): quiet under
#                   Claude Code, the logs in build/logs/docs-*.log
#   CMAKE           cmake binary (default: $TOOLCHAIN_DIR/cmake/bin/cmake, else cmake on PATH)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
source scripts/lib/output.sh

DOCS_BUILD_DIR="${DOCS_BUILD_DIR:-build/docs}"
TEST_BUILD_DIR="${TEST_BUILD_DIR:-build/test}"
TOOLCHAIN_DIR="${TOOLCHAIN_DIR:-$ROOT/.toolchain}"
if [[ -z "${CMAKE:-}" ]]; then
  CMAKE="$TOOLCHAIN_DIR/cmake/bin/cmake"
  [[ -x "$CMAKE" ]] || CMAKE=cmake
fi
MDBOOK="$TOOLCHAIN_DIR/mdbook/mdbook"
[[ -x "$MDBOOK" ]] || { echo "error: $MDBOOK missing; run scripts/setup-toolchain.sh mdbook" >&2; exit 1; }
DOXYGEN="$TOOLCHAIN_DIR/doxygen/doxygen"
[[ -x "$DOXYGEN" ]] || { echo "error: $DOXYGEN missing; run scripts/setup-toolchain.sh doxygen" >&2; exit 1; }

# docgen, configured as scripts/test.sh configures the tests.
"$CMAKE" -S test -B "$TEST_BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug \
  -DCPU_TESTS="$([[ "${CPU_TESTS:-}" == 1 ]] && echo ON || echo OFF)" >/dev/null
"$CMAKE" --build "$TEST_BUILD_DIR" --parallel "$(nproc)" --target docgen harness pc_bench pc_video_image >/dev/null

book="$DOCS_BUILD_DIR/book"
gen="$DOCS_BUILD_DIR/gen"
rm -rf "$book" "$gen" "$DOCS_BUILD_DIR/html"
mkdir -p "$book" "$gen"
cp docs/guide/book.toml docs/guide/version.js "$book/"
cp -r docs/guide/src "$book/src"

# Generated parts, under src/generated (Markdown, included by the pages)
# and src/images/generated (PNG).
generated="$book/src/generated"
mkdir -p "$generated" "$book/src/images/generated"
"$TEST_BUILD_DIR/docgen" "$gen"
"$TEST_BUILD_DIR/harness" test/harness/demobox.txt "$gen"
"$TEST_BUILD_DIR/harness" test/harness/trs80-keyboard.txt "$gen" lib/trs80-roms
"$TEST_BUILD_DIR/harness" test/harness/trs80-guide.txt "$gen" lib/trs80-roms
"$TEST_BUILD_DIR/harness" test/harness/letni-pc-guide.txt "$gen"
"$TEST_BUILD_DIR/harness" test/harness/mac-guide.txt "$gen" test/harness/files
# Its "shot" lines name files in the current directory.
test_build="$(realpath "$TEST_BUILD_DIR")"
(cd "$gen" && PC_BENCH_SCRIPT="$ROOT/docs/guide/gen/vidtest.txt" \
  "$test_build/pc_bench" "$test_build/pcvideo/VIDTEST.IMG" 0 >/dev/null)
python3 -I docs/guide/gen/ppm2png.py "$gen"/*.ppm "$book/src/images/generated"
python3 -I docs/guide/gen/gen_tables.py "$ROOT" "$generated" "${CC:-cc}"
memory_args=()
[[ "${REQUIRE_BUILDS:-}" == 1 ]] && memory_args=(--require)
python3 -I docs/guide/gen/gen_memory.py "${memory_args[@]}" "$generated/memory.md"
version="$(git describe --always --dirty 2>/dev/null || echo unknown)"
printf '%s\n' "$version" > "$generated/version.md"

run_step "user guide (mdBook)" tail docs-mdbook.log \
  "$MDBOOK" build "$book" --dest-dir "$ROOT/$DOCS_BUILD_DIR/html"
printf '%s\n' "$version" > "$DOCS_BUILD_DIR/html/version.txt" # for gen/pages_site.py
mkdir "$DOCS_BUILD_DIR/html/api"
doxygen() {
  { cat docs/api/Doxyfile; echo "PROJECT_NUMBER = $version"; echo "OUTPUT_DIRECTORY = $DOCS_BUILD_DIR/html/api"; } | "$DOXYGEN" -
}
run_step "API reference (Doxygen)" tail docs-doxygen.log doxygen
python3 -I docs/guide/gen/checklinks.py "$DOCS_BUILD_DIR/html"
echo "guide $version: $DOCS_BUILD_DIR/html/index.html"
