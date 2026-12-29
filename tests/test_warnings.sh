#!/bin/bash
# test_warnings.sh — verify compiler diagnostics and the exit code that goes with them

ARC=${ARC:-./arc}
PASS=0
FAIL=0

# check_diagnostic <label> <code> <expected text> <expected exit code>
check_diagnostic() {
  local label="$1"
  local code="$2"
  local expected="$3"
  local expected_rc="$4"

  tmpfile=$(mktemp /tmp/test_warn_XXXXXX.arc)
  printf '%s\n' "$code" > "$tmpfile"
  output=$(timeout 20 "$ARC" "$tmpfile" 2>&1)
  rc=$?
  rm -f "$tmpfile"

  if [ "$rc" -ne "$expected_rc" ]; then
    printf "  \033[31mFAIL\033[0m  %s\n" "$label"
    echo "    expected exit code $expected_rc, got $rc"
    echo "    output: $output"
    FAIL=$((FAIL+1))
  elif echo "$output" | grep -q "$expected"; then
    printf "  \033[32mPASS\033[0m  %s\n" "$label"
    PASS=$((PASS+1))
  else
    printf "  \033[31mFAIL\033[0m  %s\n" "$label"
    echo "    expected message containing: $expected"
    echo "    got: $output"
    FAIL=$((FAIL+1))
  fi
}

check_no_warning() {
  local label="$1"
  local code="$2"
  local not_expected="$3"

  tmpfile=$(mktemp /tmp/test_warn_XXXXXX.arc)
  printf '%s\n' "$code" > "$tmpfile"
  output=$(timeout 20 "$ARC" "$tmpfile" 2>&1)
  rc=$?
  rm -f "$tmpfile"

  if echo "$output" | grep -q "$not_expected"; then
    printf "  \033[31mFAIL\033[0m  %s\n" "$label"
    echo "    unexpected warning: $not_expected"
    echo "    got: $output"
    FAIL=$((FAIL+1))
  elif [ $rc -ne 0 ]; then
    printf "  \033[31mFAIL\033[0m  %s\n" "$label"
    echo "    program failed with exit $rc"
    echo "    output: $output"
    FAIL=$((FAIL+1))
  else
    printf "  \033[32mPASS\033[0m  %s\n" "$label"
    PASS=$((PASS+1))
  fi
}

echo "Testing compiler diagnostics:"
echo ""

# compile errors
check_diagnostic \
  "BREAK outside loop is an error" \
  "BREAK" \
  "'BREAK' used outside of a loop" \
  1

check_diagnostic \
  "CONTINUE outside loop is an error" \
  "CONTINUE" \
  "'CONTINUE' used outside of a loop" \
  1

check_diagnostic \
  "BREAK in a function called from a loop is an error" \
  'WHILE 1 THEN
  FN f() THEN
    BREAK
  END
  f()
END' \
  "'BREAK' used outside of a loop" \
  1

# warnings that should fire
check_diagnostic \
  "RETURN outside function warns" \
  "RETURN 42" \
  "'RETURN' used outside of a function" \
  0

# warnings that should NOT fire
check_no_warning \
  "BREAK inside loop: no warning" \
  'VAR i = 0
WHILE i < 5 THEN
  BREAK
  i = i + 1
END
print("ok")
' \
  "used outside"

check_no_warning \
  "CONTINUE inside loop: no warning" \
  'VAR i = 0
WHILE i < 5 THEN
  i = i + 1
  IF i == 3 THEN
    CONTINUE
  END
END
print("ok")
' \
  "used outside"

check_no_warning \
  "RETURN inside function: no warning" \
  'FN foo() THEN
  RETURN 1
END
print(foo())
' \
  "used outside"

echo ""
printf "  %d passed, %d failed\n" "$PASS" "$FAIL"
echo ""

if [ $FAIL -ne 0 ]; then
  exit 1
fi
