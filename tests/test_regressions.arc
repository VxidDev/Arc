IMPORT "@stdlib/assert.arc"
IMPORT "@stdlib/list/tools.arc"
IMPORT "@stdlib/json/json.arc"

# raised(f) is 1 if calling f raises an error
FN raised(f) THEN
  TRY
    f()
  CATCH e THEN
    RETURN 1
  END
  RETURN 0
END

# --- exactly 64 entries: used to overwrite the first one ---
VAR l64 = ["s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15",
  "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23", "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31",
  "s32", "s33", "s34", "s35", "s36", "s37", "s38", "s39", "s40", "s41", "s42", "s43", "s44", "s45", "s46", "s47",
  "s48", "s49", "s50", "s51", "s52", "s53", "s54", "s55", "s56", "s57", "s58", "s59", "s60", "s61", "s62", "s63"]
assert_eq(len_of(l64), 64, "64 items")
assert_eq(l64[0], "s0", "first of 64 items")
assert_eq(l64[63], "s63", "last of 64 items")

# --- files ---
VAR f = open_file("tests/test_regressions.arc", "r")
VAR same_file = f
close_file(f)
close_file(f)
close_file(same_file)
FN read_closed() THEN read_file(same_file) END
assert_eq(raised(read_closed), 1, "reading a closed file is an error")

# --- shrinking a list while looping over it ---
VAR shrinking = [1, 2, 3, 4]
VAR seen = 0
FOR x IN shrinking THEN
  seen = seen + 1
  pop_list(shrinking)
END
assert_eq(seen, 2, "loop stops at the live length")

# --- BREAK and CONTINUE leave their TRY blocks ---
VAR n = 0
WHILE n < 1000 THEN
  n = n + 1
  TRY
    TRY
      CONTINUE
    CATCH e THEN
      RuntimeError("wrong handler")
    END
  CATCH e THEN
    RuntimeError("wrong handler")
  END
END
assert_eq(n, 1000, "CONTINUE inside nested TRY")

# --- invalid string operations are errors ---
FN str_plus_int() THEN "score: " + 5 END
FN str_minus() THEN "a" - "b" END
FN str_less() THEN "a" < "b" END
FN int_times_str() THEN 2 * "ab" END
assert_eq(raised(str_plus_int), 1, "string + int")
assert_eq(raised(str_minus), 1, "string - string")
assert_eq(raised(str_less), 1, "string < string")
assert_eq(raised(int_times_str), 1, "int * string")
assert_eq("ab" * 2, "abab", "string * int still works")

# --- JSON ---
VAR parsed = to_json("{\"a\": {\"b\": 1}, \"c\": 23}")
assert_eq(to_string(parsed), "[[a, [[b, 1]]], [c, 23]]", "nested JSON keys")
assert_eq(json_get_value(json_get_value(parsed, "a"), "b"), 1, "nested JSON lookup")
FN json_unclosed() THEN to_json("{\"a\": 1") END
assert_eq(raised(json_unclosed), 1, "unclosed JSON object")

# --- AND and OR ---
VAR one = [1]
VAR i = 1
assert_eq(i < len_of(one) AND one[i] == 3, 0, "AND short-circuits")
assert_eq(i == 1 OR one[i] == 3, 1, "OR short-circuits")
assert_eq(1 OR 0 AND 0, 1, "AND binds tighter than OR")
assert_eq(0.5 AND 1, 1, "fractions are true")
assert_eq(0 OR 0.0, 0, "zeros are false")

# conditions jump directly instead of computing a value first
FN pick(a, b, c) THEN
  IF a AND b OR c THEN RETURN 1 END
  IF (a OR b) AND NOT c THEN RETURN 2 ELIF a OR b OR c THEN RETURN 3 ELSE RETURN 4 END
END
assert_eq(pick(1, 1, 0), 1, "a AND b OR c")
assert_eq(pick(0, 0, 1), 1, "c alone")
assert_eq(pick(1, 0, 0), 2, "(a OR b) AND NOT c")
assert_eq(pick(0, 0, 0), 4, "nothing true")
FN fail_if_called() THEN RuntimeError("evaluated") END
VAR loops = 0
WHILE loops < 3 AND (loops < 5 OR fail_if_called()) THEN loops = loops + 1 END
assert_eq(loops, 3, "WHILE short-circuits")

# --- CATCH variable inside functions ---
FN catch_local(e) THEN
  VAR caught = ""
  TRY
    RuntimeError("real error")
  CATCH e THEN
    caught = e
  END
  RETURN [caught, e]
END
assert_eq(catch_local("my param")[0], "real error", "CATCH sees its own variable")
assert_eq(catch_local("my param")[1], "my param", "parameter survives CATCH")

# --- VAR inside a branch ---
FN branch(run) THEN
  VAR x = 1
  IF run THEN
    VAR x = 2
  END
  RETURN x
END
assert_eq(branch(0), 1, "VAR in a branch that does not run")
assert_eq(branch(1), 2, "VAR in a branch that runs updates the variable")

FN redeclare_in_loop() THEN
  VAR k = 0
  VAR total = 0
  WHILE k < 5 THEN
    VAR k = k + 1
    VAR total = total + k
  END
  RETURN total
END
assert_eq(redeclare_in_loop(), 15, "VAR in a loop updates the outer variable")

# --- strings with bytes outside ASCII and embedded NULs ---
VAR nul = "ab\0cd"
assert_eq(len_of(nul), 5, "length counts bytes after NUL")
assert_true(nul == "ab\0cd", "equal strings with NUL")
assert_true(nul != "ab\0ce", "strings that differ after NUL")
assert_eq(char_at(nul, 3), 99, "char_at after NUL")
assert_eq(len_of(nul + "x"), 6, "concatenation keeps NUL")
assert_eq(len_of(split_string("a\0b,c", ",")[0]), 3, "split_string keeps NUL")
assert_eq(len_of(split_string(",a,", ",")), 3, "split_string keeps empty parts")
assert_eq(char_at("é", 0), 195, "char_at is unsigned")

# --- numbers ---
assert_eq(1e5, 100000, "exponent")
assert_eq(2.5E-1, 0.25, "negative exponent")

# --- identity ---
VAR other = [1]
assert_true(one == one, "a list equals itself")
assert_true(one != other, "different lists are not equal")

# --- lists that contain themselves ---
VAR loop_list = [1]
append_list(loop_list, loop_list)
assert_true(len_of(to_string(loop_list)) > 0, "to_string ends for cyclic lists")

# --- standard library ---
assert_eq(fmod(5, 3), 2, "fmod")
assert_eq(fmod(-1, 3), 2, "fmod of a negative number")
assert_eq(logn(1), 0, "logn(1)")
assert_eq(logn(E), 1, "logn(e)")
assert_eq(logn(0.0000000001), -23.0258509, "logn of a small number")
assert_eq(logn(1e300), 690.7755279, "logn of a large number")
assert_eq(log(2, 1024), 10, "log")
assert_eq(max([-3, -7]), -3, "max")
assert_eq(min([3, 7]), 3, "min")
FN max_empty() THEN max([]) END
FN min_empty() THEN min([]) END
assert_eq(raised(max_empty), 1, "max of an empty list")
assert_eq(raised(min_empty), 1, "min of an empty list")
assert_eq(get_item([["a", 1]], "a"), 1, "get_item")
assert_true(get_item([["a", 1]], "b") == null, "get_item without a match")
FN strings_differ() THEN assert_eq("a", "b", "msg") END
assert_eq(raised(strings_differ), 1, "assert_eq compares strings")

print("test_regressions.arc passed")
