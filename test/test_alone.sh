#!/usr/bin/env bash
# Every test of every test_* binary alone (bd 55t): TEST_LIST=1 names them,
# TEST_ONLY==<name> runs just that one. A test that needs another's state
# fails here though the full run passes.
#   test/test_alone.sh [build/test] [binary ...]   (default: every test
#   ctest has but test_cpu, the exercisers, and the board script)
set -uo pipefail

dir="${1:-build/test}"
shift || true
if [[ $# -gt 0 ]]; then
  bins=("$@")
else
  # The tests ctest knows (not stale binaries); test_cpu (the exercisers)
  # and the scripts (board) left out.
  ctest="${CTEST:-}"
  if [[ -z "$ctest" ]]; then
    ctest="$(dirname "${BASH_SOURCE[0]}")/../.toolchain/cmake/bin/ctest"
    [[ -x "$ctest" ]] || ctest=ctest
  fi
  bins=()
  for t in $("$ctest" --test-dir "$dir" -N | sed -n 's/^ *Test *#[0-9]*: *//p'); do
    [[ "$t" != cpu && -x "$dir/test_$t" ]] && bins+=("test_$t")
  done
fi

failed=0
total=0
for bin in "${bins[@]}"; do
  listing=$(cd "$dir" && TEST_LIST=1 "./$bin") || { echo "FAIL $bin: listing"; failed=$((failed + 1)); continue; }
  names=$(sed -n 's/^test: //p' <<<"$listing" | awk '!seen[$0]++')
  for name in $names; do
    total=$((total + 1))
    if ! out=$(cd "$dir" && TEST_ONLY="=$name" "./$bin" 2>&1); then
      echo "FAIL $bin $name"
      printf '%s\n' "$out" | tail -5 | sed 's/^/    /'
      failed=$((failed + 1))
    elif ! grep -q "^ok   $name\$" <<<"$out"; then
      echo "FAIL $bin $name: did not run"
      failed=$((failed + 1))
    fi
  done
done
echo "$((total - failed))/$total tests pass alone"
[[ $failed -eq 0 ]]
