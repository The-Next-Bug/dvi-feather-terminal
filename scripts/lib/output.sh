# Output of the scripts, sourced by them (bd qtu): the whole of a step's
# output for a person and CI, a line per step for an agent.
#
#   VERBOSE=1  every step's output on the terminal (and in its log). The
#              default, but under Claude Code (CLAUDECODE=1).
#   VERBOSE=0  each step's output in its log only; a line per step, and on
#              a failure the lines that tell why and the log's path. Whoever
#              runs a script through an LLM reads less, and reads the log
#              when the lines are not enough.
#   LOG_DIR    the logs (default: build/logs, from the repository's root);
#              a log is overwritten by the step's next run.
#
# Needs ROOT (the repository) set and the current directory anywhere.

if [[ -z "${VERBOSE:-}" ]]; then
  if [[ "${CLAUDECODE:-}" == 1 ]]; then
    VERBOSE=0
  else
    VERBOSE=1
  fi
fi
export VERBOSE
LOG_DIR="${LOG_DIR:-$ROOT/build/logs}"
# At most this many lines of a failure's excerpt.
OUTPUT_EXCERPT_LINES="${OUTPUT_EXCERPT_LINES:-40}"

# The lines of a log that tell why a step failed, by its kind:
#   build  compiler, linker, CMake and ninja errors (with the source line
#          and caret gcc prints after an error)
#   tests  the tests' failed checks, sanitizer reports and ctest's list
#   lint   clang-tidy's diagnostics, one line each, without repeats
#   tail   the log's end
output_excerpt() {
  local kind="$1" log="$2" lines
  case "$kind" in
    build)
      # The errors with gcc's source line and caret (CMake's with its
      # message), then make's or ninja's first word of the failure.
      lines="$(grep -E -A2 ': (fatal )?error:|CMake Error' "$log" | grep -v -E '^--$|make\[[0-9]+\]: ' || true)"
      lines+="${lines:+$'\n'}$(grep -E 'undefined reference|multiple definition|region .* overflowed' "$log" || true)"
      lines+="${lines:+$'\n'}$(grep -m1 -E 'make(\[[0-9]+\])?: \*\*\*|^FAILED: ' "$log" || true)"
      lines="$(sed '/^$/d' <<<"$lines")" ;;
    tests)
      lines="$(grep -E ': CHECK(_EQ)? failed|^FAIL |check\(s\) failed|ERROR: [A-Za-z]+Sanitizer|runtime error:|^SUMMARY: |\*\*\*(Failed|Exception|Timeout)| Failed |tests FAILED|^[[:space:]]+[0-9]+ - |: (fatal )?error:' "$log" || true)" ;;
    lint)
      lines="$(grep -E ': (warning|error): ' "$log" | sort -u || true)" ;;
    *) lines="" ;;
  esac
  [[ -n "$lines" ]] || lines="$(tail -n 30 "$log")"
  local count
  count="$(printf '%s\n' "$lines" | wc -l)"
  printf '%s\n' "$lines" | head -n "$OUTPUT_EXCERPT_LINES"
  if ((count > OUTPUT_EXCERPT_LINES)); then
    echo "... $((count - OUTPUT_EXCERPT_LINES)) more lines"
  fi
}

# run_step LABEL KIND LOG COMMAND...: runs COMMAND, its output (stdout and
# stderr) in LOG (relative to LOG_DIR unless absolute or ./-led) and, with
# VERBOSE=1, on the terminal. Returns COMMAND's status; with VERBOSE=0,
# prints "ok LABEL" or "FAIL LABEL", the excerpt of KIND and the log.
run_step() {
  local label="$1" kind="$2" log="$3"
  shift 3
  [[ "$log" == /* || "$log" == ./* ]] || log="$LOG_DIR/$log"
  mkdir -p "$(dirname "$log")"
  local start=$SECONDS status=0
  if [[ "$VERBOSE" == 1 ]]; then
    # The command's status, not tee's (errexit is off in an || list).
    { "$@" 2>&1 | tee "$log"; status=${PIPESTATUS[0]}; } || true
    return "$status"
  fi
  "$@" >"$log" 2>&1 || status=$?
  local took="$((SECONDS - start)) s"
  if ((status == 0)); then
    echo "ok   $label ($took)"
  else
    echo "FAIL $label (exit $status, $took)"
    output_excerpt "$kind" "$log" | sed 's/^/  /'
    echo "  full log: ${log#"$ROOT/"}"
  fi
  return "$status"
}
