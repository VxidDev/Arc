IMPORT "math.arc"

VAR EPS = 0.0001

FN assert_eq(a, b, msg) THEN
  VAR ta = typeof(a)
  VAR tb = typeof(b)
  VAR numeric = (ta == "int" OR ta == "float") AND (tb == "int" OR tb == "float")

  # floats only have to be close; == covers strings, lists and other objects
  IF NOT (a == b) AND NOT (numeric AND abs(a - b) <= EPS) THEN
    RuntimeError("FAIL: " + msg + " | expected " + to_string(b) + " got " + to_string(a))
  END
END

FN assert_true(cond, msg) THEN
  IF NOT cond THEN
    RuntimeError("FAIL: " + msg)
  END
END
