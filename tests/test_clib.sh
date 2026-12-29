#!/bin/bash
# test_clib.sh — native modules that can be tested without a window or network.
# Run through 'make test-clib', which builds them first.

ARC=${ARC:-./arc}
CC=${CC:-gcc}
status=0
dir=$(mktemp -d /tmp/arc_clib_XXXXXX)
trap 'rm -r -- "${dir:?}"' EXIT

echo "Testing native modules:"
echo ""

axio=stdlib/clib/net/axionetd
if ! "$CC" -g -fsanitize=address,undefined -fno-sanitize-recover=undefined tests/test_http.c \
     $axio/src/http.c $axio/src/memory-pool.c -lyyjson -o "$dir/test_http" ||
   ! ASAN_OPTIONS=detect_leaks=0 timeout 20 "$dir/test_http"; then
  echo "  test_http FAILED"
  status=1
fi

cat > "$dir/clib.arc" <<'ARCCODE'
IMPORT "__c_tools"
IMPORT "__lib_tools"
IMPORT "@stdlib/assert.arc"

VAR netlib = dl_open(stdlib_path() + "/clib/libarcnet.so")
dl_close(netlib)

VAR lib = dl_open(stdlib_path() + "/clib/libarcjson.so")
VAR loads = dl_sym(lib, "arcJson_loads", 1, false)

FN rejected(text) THEN
  TRY
    loads(text)
  CATCH e THEN
    RETURN 1
  END
  RETURN 0
END

assert_eq(to_string(loads("{\"a\": {\"b\": 1}, \"c\": \"x\"}")), "[[a, [[b, 1]]], [c, x]]", "nested object")
assert_eq(to_string(loads("  {}  ")), "[]", "empty object")

VAR many = "{\"k\": 1"
VAR i = 0
WHILE i < 40 THEN
  many = many + ", \"k\": 1"
  i = i + 1
END
assert_eq(len_of(loads(many + "}")), 41, "more entries than the initial capacity")

FOR text IN ["{\"a", "{\"a\": \"b", "{\"a\": 1", "{\"a\"", "{", "", "   ", "{1: 2}", "{\"a\": }", "{\"a\": 1, \"b\": \"x"] THEN
  assert_eq(rejected(text), 1, "rejects " + text)
END
assert_eq(rejected("{\"a\":" * 50000), 1, "rejects very deep nesting")

print("  native modules passed")
ARCCODE

output=$(timeout 20 "$ARC" -n "$dir/clib.arc" 2>&1)
rc=$?
printf '%s\n' "$output"
if [ $rc -ne 0 ] || ! grep -q passed <<< "$output"; then
  echo "  native modules FAILED (exit $rc)"
  status=1
fi

echo ""
exit $status
