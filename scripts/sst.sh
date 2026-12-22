#!/usr/bin/env bash
# SingleStepTests on letni-pc's CPU, Tiny386's core (bd adn.2): the whole
# suites, too large for the repository (3.6 GB), cloned into lib/sst (git
# ignores it) and run against their baselines. test_sst (scripts/test.sh)
# runs the committed subset, test/sst/data, without them.
#
#   scripts/sst.sh fetch     clone the suites into lib/sst, at the commits
#                            below (scripts/setup-toolchain.sh sst does)
#   scripts/sst.sh [run]     run them (sst_run) and set each file's passes
#                            against test/sst/baseline-SUITE.txt: fewer is a
#                            regression (exit 1), more is reported
#                            (SST_TESTS=1 scripts/test.sh runs this)
#   scripts/sst.sh baseline  run, then write the baselines
#   scripts/sst.sh subset    run, then make test/sst/data/SUITE.sstp from
#                            the tests that passed (8 a file, the 386's 4;
#                            PER_FILE overrides)
#
# The suites: SingleStepTests' 8086 (v2/full/core), 80286 (v1_real_mode)
# and 80386 (v1_ex_real_mode), sparse clones of only those directories.
# run, baseline and subset need them fetched, and zlib's headers (sst_run
# reads the gzipped files).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
source scripts/lib/output.sh

DIR=lib/sst
OUT=build/sst # results and passes
URL=https://github.com/SingleStepTests
TEST_BUILD_DIR="${TEST_BUILD_DIR:-build/test}"
if [[ -z "${CMAKE:-}" ]]; then
  CMAKE="${TOOLCHAIN_DIR:-$ROOT/.toolchain}/cmake/bin/cmake"
  [[ -x "$CMAKE" ]] || CMAKE=cmake
fi

# name repository commit directory csv subset-tests-a-file (the 386's
# files come in operand and address size variants: fewer from each)
SUITES=(
  "8086 8086 b5cf1e37482db4f185964bca7804ef3c9d7a4c1f v2/full/core - 8"
  "286 80286 9cfe9fa10a10738dc41c9c3f7c3402ec052d6642 v1_real_mode - 8"
  "386 80386 96d4dca7dca4111928391204e0bec7b15ebae757 v1_ex_real_mode 80386.csv 4"
)

fetch_one() {
  local repo="$1" commit="$2" sub="$3" d="$DIR/$1"
  if [[ ! -d "$d/.git" ]]; then
    rm -rf "$d"
    git clone -q --filter=blob:none --no-checkout "$URL/$repo" "$d"
    git -C "$d" sparse-checkout set "$sub"
  fi
  git -C "$d" cat-file -e "$commit^{commit}" 2>/dev/null || git -C "$d" fetch -q origin
  # Forced: a fresh clone's HEAD may already be the commit, with nothing
  # checked out; lib/sst holds nothing of ours to lose.
  git -C "$d" checkout -q -f "$commit"
}

fetch() {
  mkdir -p "$DIR"
  local s
  for s in "${SUITES[@]}"; do
    read -r name repo commit sub csv per <<<"$s"
    run_step "sst: fetch $repo" tail "sst-fetch-$name.log" fetch_one "$repo" "$commit" "$sub"
  done
}

# Every file of a suite through sst_run, 16 files a process, a process per
# CPU; the lines sorted into $OUT/results-NAME.txt, the passes into
# $OUT/passes-NAME.txt.
run_files() {
  local name="$1" repo="$2" sub="$3" csv="$4"
  local args=() tmp="$OUT/tmp-$name"
  [[ "$csv" == - ]] || args=(-c "$DIR/$repo/$csv")
  rm -rf "$tmp" && mkdir -p "$tmp" "$OUT"
  export SST_RUN="$TEST_BUILD_DIR/sst_run" SST_TMP="$tmp"
  find "$DIR/$repo/$sub" -name '*.MOO.gz' | sort |
    xargs -P "$(nproc)" -n 16 bash -c \
      'out="$SST_TMP/$(basename "$1")"; "$SST_RUN" '"${args[*]:-}"' -p "$out.passes" "$@" >"$out.results"' _
  cat "$tmp"/*.results | sort >"$OUT/results-$name.txt"
  cat "$tmp"/*.passes | sort >"$OUT/passes-$name.txt"
  rm -rf "$tmp"
}

# NAME's results against its baseline; the regressions' count.
compare() {
  local name="$1" base="test/sst/baseline-$name.txt" res="$OUT/results-$name.txt"
  awk -v name="$name" '
    NR == FNR { want[$1] = $2; next }
    { pass += $2; run += $3
      if (!($1 in want)) { new++ }
      else if ($2 < want[$1]) { printf "regression: %s %s: %d passed, %d before\n", name, $1, $2, want[$1]; bad++ }
      else if ($2 > want[$1]) { better++ } }
    END { printf "%s: %d of %d passed (%.2f%%); %d files better, %d new, %d worse\n",
            name, pass, run, run ? 100 * pass / run : 0, better, new, bad
          exit bad ? 1 : 0 }' "$base" "$res"
}

cmd="${1:-run}"
if [[ "$cmd" == fetch ]]; then
  fetch
  exit 0
fi
for s in "${SUITES[@]}"; do
  read -r name repo commit sub csv per <<<"$s"
  [[ "$(git -C "$DIR/$repo" rev-parse HEAD 2>/dev/null)" == "$commit" && -d "$DIR/$repo/$sub" ]] || {
    echo "error: $DIR/$repo is not the suite at $commit; run: scripts/setup-toolchain.sh sst" >&2
    exit 1
  }
done
"$CMAKE" -S test -B "$TEST_BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug >/dev/null
run_step "sst: build sst_run" build sst-build.log "$CMAKE" --build "$TEST_BUILD_DIR" --target sst_run
status=0
for s in "${SUITES[@]}"; do
  read -r name repo commit sub csv per <<<"$s"
  run_step "sst: run $repo" tail "sst-run-$name.log" run_files "$name" "$repo" "$sub" "$csv"
  case "$cmd" in
    baseline)
      cut -d' ' -f1-3 "$OUT/results-$name.txt" >"test/sst/baseline-$name.txt"
      echo "     test/sst/baseline-$name.txt written" ;;
    subset)
      mkdir -p test/sst/data
      python3 -I test/sst/sst_subset.py "$DIR/$repo/$sub" "$OUT/passes-$name.txt" \
        "$([[ "$csv" == - ]] && echo - || echo "$DIR/$repo/$csv")" "${PER_FILE:-$per}" "test/sst/data/$name.sstp" ;;
    run)
      if [[ -f "test/sst/baseline-$name.txt" ]]; then
        compare "$name" || status=1
      else
        echo "     no test/sst/baseline-$name.txt: scripts/sst.sh baseline"
      fi ;;
    *) echo "usage: scripts/sst.sh [run|baseline|subset|fetch]" >&2; exit 2 ;;
  esac
done
exit "$status"
