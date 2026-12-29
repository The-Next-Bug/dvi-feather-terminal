#!/usr/bin/env bash
# Every test of every test_* binary alone (bd 55t): TEST_LIST=1 names them,
# TEST_ONLY==<name> runs just that one. A test that needs another's state
# fails here though the full run passes. JOBS at a time (default: a core each).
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
  # A slow program is several of ctest's tests, <name>.<i>of<n>: once here.
  for t in $("$ctest" --test-dir "$dir" -N | sed -n 's/^ *Test *#[0-9]*: *//p' |
    sed 's/\.[0-9]*of[0-9]*$//' | awk '!seen[$0]++'); do
    [[ "$t" != cpu && -x "$dir/test_$t" ]] && bins+=("test_$t")
  done
fi

export dir
# One test: "ok" or FAIL and why. (The jobs' output comes whole: one echo.)
one() {
  local out
  if ! out=$(cd "$dir" && TEST_ONLY="=$2" "./$1" 2>&1); then
    echo "FAIL $1 $2"$'\n'"$(tail -5 <<<"$out" | sed 's/^/    /')"
  elif ! grep -q "^ok   $2\$" <<<"$out"; then
    echo "FAIL $1 $2: did not run"
  else
    echo "ok"
  fi
}
export -f one

list=""
for bin in "${bins[@]}"; do
  listing=$(cd "$dir" && TEST_LIST=1 "./$bin")
  status=$?
  if [[ $status -eq 77 ]]; then # as ctest's SKIP_RETURN_CODE: no Mac ROM, as in CI
    echo "$bin: $listing"
    continue
  fi
  [[ $status -eq 0 ]] || { echo "FAIL $bin: listing"; exit 1; }
  list+=$(sed -n "s/^test: /$bin /p" <<<"$listing" | awk '!seen[$0]++')$'\n'
done
results=$(printf '%s' "$list" | sed '/^$/d' | xargs -P "${JOBS:-$(nproc)}" -L 1 bash -c 'one "$1" "$2"' one)
grep -v '^ok$' <<<"$results"
total=$(grep -c . <<<"$list")
passed=$(grep -c '^ok$' <<<"$results")
echo "$passed/$total tests pass alone"
[[ $passed -eq $total ]]
