#!/usr/bin/env bash
# Build and run the host unit tests (portable terminal code, no pico-sdk).
#
# Environment overrides:
#   TEST_BUILD_DIR  build directory (default: build/test)
#   TOOLCHAIN_DIR   toolchain location (default: <repo>/.toolchain)
#   CMAKE           cmake binary    (default: $TOOLCHAIN_DIR/cmake/bin/cmake, else cmake on PATH)
#   CPU_TESTS=1     also run the Z80 instruction exercisers (test_cpu: minutes)
#   SST_TESTS=1     also run the whole SingleStepTests suites on letni-pc's
#                   CPU against their baselines (scripts/sst.sh; the suites
#                   cloned first by scripts/setup-toolchain.sh sst; about
#                   two minutes). test_sst's subset always runs.
#   ALONE_TESTS=1   also run every test on its own (test/test_alone.sh, bd
#                   55t: none may need another's state; minutes; CI does);
#                   ALONE_TESTS=only runs them only so
#   JOBS            how many tests run at a time (default: a core each)
#   DISKIMG_DIR     the CP/M disk images made by scripts/disks.sh (its
#                   generated/): used instead of made here (CI)
#   VERBOSE, LOG_DIR  the output (scripts/lib/output.sh): quiet under
#                   Claude Code, the steps' logs in build/logs/test-*.log
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
source scripts/lib/output.sh

TEST_BUILD_DIR="${TEST_BUILD_DIR:-build/test}"
JOBS="${JOBS:-$(nproc)}"
if [[ -z "${CMAKE:-}" ]]; then
  CMAKE="${TOOLCHAIN_DIR:-$ROOT/.toolchain}/cmake/bin/cmake"
  [[ -x "$CMAKE" ]] || CMAKE=cmake
fi
CTEST="$(dirname "$(command -v "$CMAKE")")/ctest"
[[ -f lib/test386/src/test386.asm ]] || {
  echo "error: lib/test386 missing; run: git submodule update --init" >&2
  exit 1
}
[[ -f lib/trs80-diagnosticrom/trs80m4pdiag.bin ]] || {
  echo "error: lib/trs80-diagnosticrom missing; run: git submodule update --init" >&2
  exit 1
}

"$CMAKE" -S test -B "$TEST_BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug \
  -DCPU_TESTS="$([[ "${CPU_TESTS:-}" == 1 ]] && echo ON || echo OFF)" \
  -DDISKIMG_DIR="${DISKIMG_DIR:+$(cd "$DISKIMG_DIR" && pwd)}" >/dev/null
run_step "tests: build" build test-build.log \
  "$CMAKE" --build "$TEST_BUILD_DIR" --parallel "$JOBS"
if [[ "${ALONE_TESTS:-}" != only ]]; then
  run_step "tests: run" tests test-run.log \
    "$CTEST" --test-dir "$TEST_BUILD_DIR" --parallel "$JOBS" --output-on-failure --output-junit junit.xml
fi
if [[ "${SST_TESTS:-}" == 1 ]]; then
  run_step "tests: SingleStepTests" tail test-sst.log \
    env TEST_BUILD_DIR="$TEST_BUILD_DIR" CMAKE="$CMAKE" scripts/sst.sh run
fi
if [[ "${ALONE_TESTS:-}" == 1 || "${ALONE_TESTS:-}" == only ]]; then
  run_step "tests: each alone" tests test-alone.log \
    env CTEST="$CTEST" JOBS="$JOBS" test/test_alone.sh "$TEST_BUILD_DIR"
fi
