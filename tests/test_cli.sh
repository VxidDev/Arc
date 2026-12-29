#!/bin/bash
# test_cli.sh — exit codes, error locations, interactive mode and very large inputs

ARC=${ARC:-./arc}
PASS=0
FAIL=0
dir=$(mktemp -d /tmp/arc_cli_XXXXXX)
trap 'rm -r -- "${dir:?}"' EXIT

# check <label> <expected exit code> <expected text> <actual code> <output>
check() {
  if [ "$4" -eq "$2" ] && grep -qF -- "$3" <<< "$5"; then
    printf "  \033[32mPASS\033[0m  %s\n" "$1"
    PASS=$((PASS+1))
  else
    printf "  \033[31mFAIL\033[0m  %s\n" "$1"
    printf '    expected exit %s and "%s", got exit %s:\n' "$2" "$3" "$4"
    printf '%s\n' "$5" | cut -c1-200 | head -n 12 | sed 's/^/        /'
    FAIL=$((FAIL+1))
  fi
}

# script <label> <expected exit code> <expected text> <code>
script() {
  local output rc
  printf '%s\n' "$4" > "$dir/t.arc"
  output=$(timeout 20 "$ARC" -n "$dir/t.arc" 2>&1 </dev/null)
  rc=$?
  check "$1" "$2" "$3" "$rc" "$output"
}

# repl <label> <expected exit code> <expected text> <input>
repl() {
  local output rc
  output=$(printf '%s' "$4" | timeout 10 "$ARC" -n 2>&1)
  rc=$?
  check "$1" "$2" "$3" "$rc" "$output"
}

echo "Testing exit codes and command line behaviour:"
echo ""

script "success exits with 0" 0 "hi" 'print("hi")'
script "runtime error exits with 1" 1 "boom" 'RuntimeError("boom")'
script "syntax error exits with 1" 1 "Syntax Error" 'VAR = 3'
script "exit() sets the exit code" 7 "" $'IMPORT "__sys"\nexit(7)'
script "exit() cannot be caught" 3 "" $'IMPORT "__sys"\nTRY\n  exit(3)\nCATCH e THEN\n  print("caught")\nEND'
script "messages starting with @ are shown" 1 "Runtime Error: @bob not found" 'RuntimeError("@bob not found")'
script "error on the last line has the right line" 1 "line 3, column" $'print("one")\nprint("two")\nRuntimeError("three")'
script "handler is gone after BREAK in TRY" 1 "Runtime Error: unrelated" \
  $'WHILE 1 THEN\n  TRY\n    BREAK\n  CATCH e THEN\n    print("wrong handler")\n  END\nEND\nRuntimeError("unrelated")'
script "missing comma between arguments" 1 "Expected ',' or ')'" 'print(1 2)'
script "constant cannot be redeclared" 1 'Cannot redeclare constant "k"' $'CONSTVAL k = 1\nVAR k = 2'
script "constant cannot be redeclared in a function" 1 'Cannot redeclare constant "k"' \
  $'FN f() THEN\n  CONSTVAL k = 1\n  VAR k = 2\nEND'

printf 'CONSTVAL SHARED = 5\n' > "$dir/shared.arc"
script "module with constants can be imported twice" 0 "5" \
  $'IMPORT "./shared.arc"\nIMPORT "./shared.arc"\nprint(SHARED)'

script "300 nested lists are fine" 0 "ok" "VAR l = $(printf '[%.0s' {1..300})$(printf ']%.0s' {1..300})
print(\"ok\")"
script "sum of 1000 terms is fine" 0 "1001" "print(1$(printf '+1%.0s' {1..1000}))"
script "50000 minus signs are an error, not a crash" 1 "too deeply nested" "print($(printf -- '-%.0s' {1..50000})1)"
script "sum of 50000 terms is an error, not a crash" 1 "too deeply nested" "print(1$(printf '+1%.0s' {1..50000}))"

repl "interactive mode ends with its input" 0 "" ""
repl "interactive mode runs an unterminated last line" 0 "41" 'print(40 + 1)'
repl "functions outlive the line that defined them" 1 "from f" \
  $'FN f() THEN RuntimeError("from f") END\nf()\n'
repl "exit() works interactively" 5 "" $'IMPORT "__sys"\nexit(5)\n'

echo ""
printf "  %d passed, %d failed\n" "$PASS" "$FAIL"
echo ""

[ "$FAIL" -eq 0 ]
