import "__c_tools"
import "__sys"
import "@stdlib/assert.arc"

if get_os() == "Linux" then
  var lib = dl_open("./lib.so") # requires ./lib.so
elif get_os() == "MacOS" then
  var lib = dl_open("./lib.dylib")
elif get_os() == "Windows" then
  var lib = dl_open("./lib.dll")
else
  RuntimeError("Unknown OS.")
end

fn expect_caught(caught, label) then
  if not caught then
    RuntimeError("FAIL: expected an error for " + label)
  end
end

# --- Pointer type, representation, and truthiness ---

assert_true(typeof(lib) == "pointer", "dl_open returns a Pointer")
assert_true(lib != null, "non-null pointer is not null")
assert_true(not (lib == null), "non-null pointer == null is false")

var lib_text = to_string(lib)
assert_true(len_of(lib_text) > 10, "to_string(pointer) is non-empty")
assert_true(lib_text[0] == "<", "to_string(pointer) starts with '<'")

var lib_truthy = 0
if lib then
  lib_truthy = 1
end
assert_true(lib_truthy == 1, "non-null pointer is truthy")
assert_eq(not lib, 0, "not on non-null pointer is false")

# --- FFI pointer handles, returns, identity, and null pointer ---

var yield_string_ptr = __dl_sym(lib, "yield_string")
var yield_int_ptr = __dl_sym(lib, "yield_int")
var c_add_ptr = __dl_sym(lib, "c_add")

assert_true(typeof(yield_string_ptr) == "pointer", "__dl_sym returns a Pointer")

var string_ptr_a = c_run(yield_string_ptr, c_func_signature(C_CHAR_PTR), [])
var string_ptr_b = c_run(yield_string_ptr, [C_CHAR_PTR], [])
var int_ptr = c_run(yield_int_ptr, c_func_signature(C_INT_PTR), [])

assert_true(typeof(string_ptr_a) == "pointer", "C_CHAR_PTR return is a Pointer")
assert_true(typeof(string_ptr_b) == "pointer", "pointer return signature is accepted")
assert_true(typeof(int_ptr) == "pointer", "C_INT_PTR return is a Pointer")

assert_true(string_ptr_a == string_ptr_a, "pointer identity equality")
assert_true(not (string_ptr_a != string_ptr_a), "pointer identity inequality")
assert_true(string_ptr_a != string_ptr_b, "distinct pointers are not equal")
assert_true(string_ptr_a != null, "pointer != null is true")
assert_true(null != string_ptr_a, "null != pointer is true")

var ptr_list = [string_ptr_a]
assert_true(ptr_list[0] == string_ptr_a, "pointer is preserved through a list")

# string_at takes ownership of the returned char buffer.
assert_true(string_at(string_ptr_b) == "hello", "string_at reads a C string")
assert_eq(int_at(int_ptr), 5, "int_at reads a C int")

var missing_ptr = __dl_sym(lib, "arc_pointer_missing_symbol")
assert_true(typeof(missing_ptr) == "pointer", "missing raw symbol is a null Pointer")
assert_true(missing_ptr == null, "null Pointer == null")
assert_true(null == missing_ptr, "null == null Pointer")
assert_true(not (missing_ptr != null), "null Pointer != null is false")
assert_true(missing_ptr == missing_ptr, "null pointer identity")
assert_true(to_string(missing_ptr)[0] == "<", "to_string(null Pointer) works")

var missing_truthy = 0
if missing_ptr then
  missing_truthy = 1
end
assert_true(missing_truthy == 0, "null Pointer is falsy")
assert_eq(not missing_ptr, 1, "not on null Pointer is true")

# --- FFI calls and conversions ---

assert_eq(c_run(c_add_ptr, c_func_signature(C_INT, C_INT, C_INT), [1, 2]), 3, "c_run with c_func_signature")
assert_eq(c_run(c_add_ptr, [C_INT, C_INT, C_INT], [1, 2]), 3, "c_run with raw signature")
assert_true(typeof(c_func_signature(C_VOID)) == "list", "c_func_signature accepts C_VOID")

var caught = 0
try
  c_run(c_add_ptr, [C_INT, C_INT, C_INT], [])
catch e then
  caught = 1
end
expect_caught(caught, "c_run argument count mismatch")

caught = 0
try
  c_run(c_add_ptr, [], [])
catch e then
  caught = 1
end
expect_caught(caught, "c_run empty signature")

caught = 0
try
  c_run(c_add_ptr, [C_INT], [1])
catch e then
  caught = 1
end
expect_caught(caught, "c_run signature without args")

caught = 0
try
  c_run(123, [C_INT], [])
catch e then
  caught = 1
end
expect_caught(caught, "c_run rejects integer function handles")

caught = 0
try
  c_run(missing_ptr, [C_INT], [])
catch e then
  caught = 1
end
expect_caught(caught, "c_run rejects null function pointer")

caught = 0
try
  c_run(c_add_ptr, [C_INT, C_INT, C_VOID_PTR], [1, 2])
catch e then
  caught = 1
end
expect_caught(caught, "FFI pointer argument rejects integer address")

caught = 0
try
  c_run(c_add_ptr, [C_INT, C_VOID], [null])
catch e then
  caught = 1
end
expect_caught(caught, "c_run rejects C_VOID in argument position")

caught = 0
try
  c_run(c_add_ptr, [C_INT, C_INT, C_INT], [1, 2], 0, 99)
catch e then
  caught = 1
end
expect_caught(caught, "c_run rejects too many arguments")

caught = 0
try
  c_run(c_add_ptr, [C_INT, C_INT, C_INT], [1, 2], -1)
catch e then
  caught = 1
end
expect_caught(caught, "c_run rejects negative fixed argument count")

caught = 0
try
  c_run(c_add_ptr, [C_INT, C_INT, C_INT], [1, 2], 3)
catch e then
  caught = 1
end
expect_caught(caught, "c_run rejects fixed argument count greater than arguments")

caught = 0
try
  c_func_signature(99)
catch e then
  caught = 1
end
expect_caught(caught, "c_func_signature rejects invalid type")

# --- FFI cache keys on the full signature ---

var cache_mix_ptr = __dl_sym(lib, "cache_mix")

if cache_mix_ptr != null then
  assert_eq(c_run(cache_mix_ptr, [C_INT, C_INT, C_INT], [1, 2]), 102, "FFI cache baseline signature")

  assert_eq(c_run(cache_mix_ptr, [C_INT, C_INT, C_INT_PTR], [1, null]), 100, "FFI cache refreshes pointer argument signature")

  assert_eq(c_run(cache_mix_ptr, [C_INT, C_INT, C_INT], [3, 4]), 304, "FFI cache refreshes back to int argument signature")

  var mixed_char = c_run(cache_mix_ptr, [C_CHAR, C_INT, C_INT], [1, 2])
  assert_true(typeof(mixed_char) == "string" and mixed_char == "f", "FFI cache refreshes return type signature")
end

# --- Pointer cleanup and reference ownership ---

var make_owned_ptr = __dl_sym(lib, "arc_test_make_owned_pointer")
var cleanup_count_ptr = __dl_sym(lib, "arc_test_pointer_cleanup_count")
var cleanup_reset_ptr = __dl_sym(lib, "arc_test_pointer_cleanup_reset")
var force_free_ptr = __dl_sym(lib, "arc_test_force_free_pointer")
var refcount_ptr = __dl_sym(lib, "arc_test_pointer_refcount")

if make_owned_ptr != null and cleanup_count_ptr != null and cleanup_reset_ptr != null and force_free_ptr != null and refcount_ptr != null then
  var make_owned_pointer = dl_sym(lib, "arc_test_make_owned_pointer", 0, false)
  var pointer_cleanup_count = dl_sym(lib, "arc_test_pointer_cleanup_count", 0, false)
  var pointer_cleanup_reset = dl_sym(lib, "arc_test_pointer_cleanup_reset", 0, false)
  var force_free_pointer = dl_sym(lib, "arc_test_force_free_pointer", 0, false)
  var pointer_refcount_check = dl_sym(lib, "arc_test_pointer_refcount", 0, false)

  pointer_cleanup_reset()

  fn cleanup_scope_test() then
    var p = make_owned_pointer()
    var p2 = p

    if pointer_cleanup_count() != 0 then
      RuntimeError("FAIL: pointer cleanup ran while references remained")
    end

    p = null

    if pointer_cleanup_count() != 0 then
      RuntimeError("FAIL: pointer cleanup ran with a shared reference")
    end

    p2 = null

    if pointer_cleanup_count() != 1 then
      RuntimeError("FAIL: pointer cleanup did not run on last reference release")
    end
  end

  cleanup_scope_test()
  assert_eq(pointer_cleanup_count(), 1, "pointer cleanup runs once on final reference release")

  fn list_pointer_cleanup_test() then
    pointer_cleanup_reset()

    var items = [make_owned_pointer()]

    if pointer_cleanup_count() != 0 then
      RuntimeError("FAIL: pointer cleanup ran while list held a reference")
    end

    items = null

    if pointer_cleanup_count() != 1 then
      RuntimeError("FAIL: pointer cleanup did not run when list released its reference")
    end
  end

  list_pointer_cleanup_test()
  assert_eq(pointer_cleanup_count(), 1, "list release cleans up owned pointer once")

  pointer_cleanup_reset()
  assert_eq(pointer_refcount_check(), 1, "copyPointer and copyObject share pointer ownership")
  assert_eq(pointer_cleanup_count(), 1, "shared pointer cleanup runs once")

  pointer_cleanup_reset()
  assert_eq(not make_owned_pointer(), 0, "not on owned pointer evaluates truthiness")
  assert_eq(pointer_cleanup_count(), 1, "not releases temporary pointer reference")

  pointer_cleanup_reset()
  assert_eq(force_free_pointer(), 1, "forceFreeObject cleans up an owned pointer once")
  assert_eq(pointer_cleanup_count(), 1, "forced pointer cleanup count")
end

# --- Builtin handle validation ---

caught = 0
try
  dl_open(1)
catch e then
  caught = 1
end
expect_caught(caught, "dl_open rejects non-string path")

caught = 0
try
  dl_sym(1, "c_add", 2, false)
catch e then
  caught = 1
end
expect_caught(caught, "dl_sym rejects integer handle")

caught = 0
try
  dl_sym(lib, "arc_pointer_missing_symbol", 0, false)
catch e then
  caught = 1
end
expect_caught(caught, "dl_sym rejects missing symbol")

caught = 0
try
  dl_close(1)
catch e then
  caught = 1
end
expect_caught(caught, "dl_close rejects integer handle")

caught = 0
try
  dl_close(missing_ptr)
catch e then
  caught = 1
end
expect_caught(caught, "dl_close rejects null Pointer")

caught = 0
try
  string_at(1)
catch e then
  caught = 1
end
expect_caught(caught, "string_at rejects integer handle")

caught = 0
try
  int_at(1)
catch e then
  caught = 1
end
expect_caught(caught, "int_at rejects integer handle")

caught = 0
try
  pointer_at(1)
catch e then
  caught = 1
end
expect_caught(caught, "pointer_at rejects integer handle")

caught = 0
try
  string_at(missing_ptr)
catch e then
  caught = 1
end
expect_caught(caught, "string_at rejects null Pointer")

caught = 0
try
  int_at(missing_ptr)
catch e then
  caught = 1
end
expect_caught(caught, "int_at rejects null Pointer")

caught = 0
try
  pointer_at(missing_ptr)
catch e then
  caught = 1
end
expect_caught(caught, "pointer_at rejects null Pointer")

# --- Pointer operator restrictions ---

caught = 0
try
  var r = string_ptr_a + 1
catch e then
  caught = 1
end
expect_caught(caught, "pointer + int")

caught = 0
try
  var r = 1 + string_ptr_a
catch e then
  caught = 1
end
expect_caught(caught, "int + pointer")

caught = 0
try
  var r = string_ptr_a - 1
catch e then
  caught = 1
end
expect_caught(caught, "pointer - int")

caught = 0
try
  var r = string_ptr_a * 2
catch e then
  caught = 1
end
expect_caught(caught, "pointer * int")

caught = 0
try
  var r = string_ptr_a / 2
catch e then
  caught = 1
end
expect_caught(caught, "pointer / int")

caught = 0
try
  var r = string_ptr_a ^ 2
catch e then
  caught = 1
end
expect_caught(caught, "pointer ^ int")

caught = 0
try
  var r = "x" + string_ptr_a
catch e then
  caught = 1
end
expect_caught(caught, "string + pointer")

caught = 0
try
  var r = -string_ptr_a
catch e then
  caught = 1
end
expect_caught(caught, "unary minus on pointer")

caught = 0
try
  var r = string_ptr_a and 1
catch e then
  caught = 1
end
expect_caught(caught, "pointer and int")

caught = 0
try
  var r = string_ptr_a or 0
catch e then
  caught = 1
end
expect_caught(caught, "pointer or int")

caught = 0
try
  var r = string_ptr_a < string_ptr_b
catch e then
  caught = 1
end
expect_caught(caught, "pointer < pointer")

caught = 0
try
  var r = string_ptr_a <= string_ptr_b
catch e then
  caught = 1
end
expect_caught(caught, "pointer <= pointer")

caught = 0
try
  var r = string_ptr_a > string_ptr_b
catch e then
  caught = 1
end
expect_caught(caught, "pointer > pointer")

caught = 0
try
  var r = string_ptr_a >= string_ptr_b
catch e then
  caught = 1
end
expect_caught(caught, "pointer >= pointer")

caught = 0
try
  var r = string_ptr_a[0]
catch e then
  caught = 1
end
expect_caught(caught, "pointer indexing")

caught = 0
try
  string_ptr_a[0] = 1
catch e then
  caught = 1
end
expect_caught(caught, "pointer index assignment")

caught = 0
try
  var r = string_ptr_a.missing
catch e then
  caught = 1
end
expect_caught(caught, "pointer property access")

caught = 0
try
  string_ptr_a.missing = 1
catch e then
  caught = 1
end
expect_caught(caught, "pointer property assignment")

caught = 0
try
  string_ptr_a()
catch e then
  caught = 1
end
expect_caught(caught, "calling a pointer")

caught = 0
try
  for x in string_ptr_a then
    var y = x
  end
catch e then
  caught = 1
end
expect_caught(caught, "iterating a pointer")

caught = 0
try
  to_int(string_ptr_a)
catch e then
  caught = 1
end
expect_caught(caught, "to_int(pointer)")

# --- Lifecycle ---

assert_eq(dl_close(lib), 1, "dl_close succeeds")

caught = 0
try
  dl_close(lib)
catch e then
  caught = 1
end
expect_caught(caught, "dl_close on already closed handle")

print("test_pointer.arc passed\n")
