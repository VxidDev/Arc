#!/bin/bash
# test_leaks.sh — verify allocation-heavy cleanup paths do not leak
# Requires an ASan/UBSan debug build; 'make test-leaks' builds one and runs this

ARC=${ARC:-./arc}
PASS=0
FAIL=0

if ! nm "$ARC" 2>/dev/null | grep -q '__asan_init'; then
  echo "test_leaks.sh needs an ASan build; use 'make test-leaks'." >&2
  exit 2
fi

run_case() {
  local label="$1"
  local expected="$2"
  local code="$3"
  local allow_nonzero="${4:-0}"
  local tmpfile output rc

  tmpfile=$(mktemp /tmp/test_leak_XXXXXX.arc)
  printf '%s\n' "$code" > "$tmpfile"

  output=$(ASAN_OPTIONS=detect_leaks=1 "$ARC" -n -C "$tmpfile" 2>&1)
  rc=$?
  rm -f "$tmpfile"

  if printf '%s\n' "$output" | grep -qE 'ERROR: (AddressSanitizer|LeakSanitizer)|SUMMARY: (AddressSanitizer|LeakSanitizer)'; then
    printf "  \033[31mFAIL\033[0m  %s (sanitizer report)\n" "$label"
    printf '%s\n' "$output" | sed 's/^/        /'
    FAIL=$((FAIL+1))
    return
  fi

  if [ "$rc" -ne 0 ] && [ "$allow_nonzero" != "1" ]; then
    printf "  \033[31mFAIL\033[0m  %s (exit %d)\n" "$label" "$rc"
    printf '%s\n' "$output" | sed 's/^/        /'
    FAIL=$((FAIL+1))
    return
  fi

  if ! printf '%s\n' "$output" | grep -qF "$expected"; then
    printf "  \033[31mFAIL\033[0m  %s (missing '%s')\n" "$label" "$expected"
    printf '%s\n' "$output" | sed 's/^/        /'
    FAIL=$((FAIL+1))
    return
  fi

  printf "  \033[32mPASS\033[0m  %s\n" "$label"
  PASS=$((PASS+1))
}

echo "Testing leak cleanup paths:"
echo ""

run_case \
  "caught exception frees discarded operand-stack list" \
  "ok" \
  'TRY
  [1, 2, 3] + (1 / 0)
CATCH e THEN
END
print("ok")'

run_case \
  "caught CONSTVAL assignment frees rejected RHS list" \
  "ok" \
  'CONSTVAL mylist = [10, 20]
TRY
  mylist = [99]
CATCH e THEN
END
print("ok")'

run_case \
  "caught property assignment frees target instance reference" \
  "ok" \
  'CLASS Box
  VAR value = 0
END
FN fail() THEN
  RuntimeError("boom")
END
VAR box = Box()
TRY
  box.value = fail()
CATCH e THEN
END
print("ok")'

run_case \
  "caught error unwinds nested function frame locals" \
  "ok" \
  'FN inner() THEN
  VAR temp = [1, 2, 3]
  RuntimeError("boom")
END
FN outer() THEN
  VAR holder = [[4, 5], [6, 7]]
  RETURN inner()
END
TRY
  outer()
CATCH e THEN
END
print("ok")'

run_case \
  "uncaught class error releases owned instance frame" \
  "Runtime Error: boom" \
  'CLASS Boom
  VAR data = [1, 2, 3]
  RuntimeError("boom")
END
VAR b = Boom()' \
  1

run_case \
  "pool slab overflow and fallback objects are reclaimed" \
  "ok" \
  'CLASS Node
  VAR value = 0
END
FN make_nodes() THEN
  VAR nodes = []
  VAR i = 0
  WHILE i < 1100 THEN
    append_list(nodes, Node())
    i = i + 1
  END
  RETURN len_of(nodes)
END
VAR n = make_nodes()
IF n != 1100 THEN
  RuntimeError("bad node count")
END
print("ok")'

run_case \
  "file objects are reference counted" \
  "ok" \
  'FN f() THEN
  VAR a = open_file("/dev/null", "r")
  VAR b = a
  close_file(a)
  close_file(b)
  VAR never_closed = open_file("/dev/null", "r")
  RETURN 1
END
f()
f()
print("ok")'

run_case \
  "exit() from nested frames releases everything" \
  "leaving" \
  'IMPORT "__sys"
CLASS C
  VAR data = [1, [2, 3]]
  FN go(self, l) THEN
    TRY
      print("leaving")
      exit(3)
    CATCH e THEN
    END
  END
END
VAR c = C()
c.go(c, [1, 2])' \
  1

run_case \
  "BREAK and CONTINUE out of TRY do not leak" \
  "ok" \
  'FN f() THEN
  FOR x IN [[1], [2], [3], [4]] THEN
    TRY
      VAR held = [x]
      IF x[0] == 2 THEN CONTINUE END
      IF x[0] == 3 THEN BREAK END
    CATCH e THEN
    END
  END
  RETURN 1
END
f()
print("ok")'

run_case \
  "deeply nested lists are freed without recursion" \
  "ok" \
  'VAR l = []
VAR i = 0
WHILE i < 100000 THEN
  l = [l]
  i = i + 1
END
l = 0
print("ok")'

echo ""
printf "  %d passed, %d failed\n" "$PASS" "$FAIL"
echo ""

if [ $FAIL -ne 0 ]; then
  exit 1
fi
