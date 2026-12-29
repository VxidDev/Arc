#!/bin/bash
# run_tests.sh — run every tests/*.arc file, several at a time.
# A test passes only if it exits with 0 AND prints "passed". A timeout is a failure.

export ARC=${ARC:-./arc}
export TEST_TIMEOUT=${TEST_TIMEOUT:-20}
JOBS=${JOBS:-$(( ($(nproc 2>/dev/null || echo 2) + 1) / 2 ))}

results=$(mktemp -d /tmp/arc_tests_XXXXXX)
export results
trap 'rm -r -- "${results:?}"' EXIT

run_one() {
  local name output rc
  name=$(basename "$1")
  output=$(timeout "$TEST_TIMEOUT" "$ARC" -n "$1" 2>&1 </dev/null)
  rc=$?

  if [ "$rc" -eq 124 ]; then
    printf "  \033[31mFAIL\033[0m  %s (timed out after %ss)\n" "$name" "$TEST_TIMEOUT"
  elif [ "$rc" -ne 0 ]; then
    printf "  \033[31mFAIL\033[0m  %s (exit %d)\n" "$name" "$rc"
  elif ! grep -q "passed" <<< "$output"; then
    printf "  \033[31mFAIL\033[0m  %s (did not report 'passed')\n" "$name"
  else
    printf "  \033[32mPASS\033[0m  %s\n" "$name"
    touch "$results/$name.pass"
    return
  fi
  printf '%s\n' "$output" | tail -n 25 | sed 's/^/        /'
}
export -f run_one

files=()
skipped=0
for f in "${@:-tests/*.arc}"; do
  for t in $f; do
    case "$t" in
      # These open a window, play audio or need the network, and wait for the user.
      tests/test_clib_*) printf "  \033[33mSKIP\033[0m  %s (interactive)\n" "$(basename "$t")"
                         skipped=$((skipped+1)) ;;
      *) files+=("$t") ;;
    esac
  done
done

printf '%s\0' "${files[@]}" | xargs -0 -n1 -P "$JOBS" bash -c 'out=$(run_one "$1"); printf "%s\n" "$out"' _

passed=$(find "$results" -name '*.pass' | wc -l)
failed=$(( ${#files[@]} - passed ))
printf "\n  %d passed, %d failed, %d skipped\n\n" "$passed" "$failed" "$skipped"
[ "$failed" -eq 0 ]
