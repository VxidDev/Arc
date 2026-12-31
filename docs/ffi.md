# FFI - Calling C from Arc

Arc can load a shared library at runtime and call its functions as if they were Arc functions. The bridge is built on `libffi` and on `dlopen`/`dlsym`/`dlclose` in `src/builtIns/ctools.c` and `src/c-bridge.c`.

Native addresses are represented by a dedicated `Pointer` object, never by an integer. `typeof(pointer)` returns `"pointer"`, and pointers print and convert with `to_string` as `<pointer 0x...>`. Non-null pointers are truthy and null pointers are falsy (for `IF`, `WHILE`, and `NOT`). Pointer `==`/`!=` compares addresses (including `pointer == null` for a null Pointer), while pointer arithmetic, ordering, `AND`/`OR`, indexing, property access, calls, iteration, and integer conversion raise catchable type errors.

## What You Can Do

* Load a `.so` on Linux, `.dylib` on macOS, or `.dll` on Windows
* Look up any symbol by name
* Call it with Arc values and get an Arc value back
* Keep the library open as long as you need, then close it

## How It Looks in Arc

You use three builtins that are registered as `__c_tools`:

```arc
import "__c_tools"
import "__lib_tools"
import "__sys"

# pick the right file for the OS
if get_os() == "Linux" then
    var lib = dl_open(stdlib_path() + "/clib/libarcjson.so")
elif get_os() == "MacOS" then
    var lib = dl_open(stdlib_path() + "/clib/libarcjson.dylib")
else
    var lib = dl_open(stdlib_path() + "\\clib\\libarcjson.dll")
end

var myAdd = dl_sym(lib, "my_add", 2, false)
print(myAdd(2, 3))   # calls the C function

dl_close(lib)
```

That is the same pattern the stdlib uses for `json`, `net`, `ui`, `mixer`, and `image`.

## The C Side

A function you want to call from Arc through `dl_sym` must have this shape:

```c
Object* my_add(Object** args, size_t argCount) {
    // check args[0], args[1] with enforceType, typeofobj, etc.
    // do work, then return a new Object* like initInt(42) or initString(...)
    // on error return (Object*)initProgramError("message")
}
```

Use helpers from `include/object.h` and `include/builtIns/*.h`:

* `enforceType(arg, OBJ_STRING, 1)` for a quick type check
* `enforceType(arg, OBJ_POINTER, 1)` for a native pointer argument
* `initInt`, `initFloat`, `initString`, `noCopyInitString`
* `initPointer`, `initPointerWithCleanup` for pointer results
* `initProgramError`, `freeObject`, `copyObject`
* `typeofobj(arg0)` for a readable type name

The VM will box `Value` args to `Object**` for you (small buf `16` or `malloc` for more) and unbox the result with `objectToValue`. If you return `OBJ_ERROR`, the VM turns it into a catchable `RuntimeError`. The boxed argument references are owned by the VM during the call; after return, it frees all of them except one when the result is an argument returned unchanged.

For functions called through `c_run`, use `c_func_signature` (or a plain list of `C_*` constants) and the `C_*` types described below.

## Builtins You Get

### `dl_open(path)`
* String `path` to the file, or `null` to open the current process.
* Returns a non-null `Pointer` handle on success, `ProgramError` on failure.
* On Linux and macOS it uses `RTLD_LAZY | RTLD_GLOBAL`, on Windows it uses `LoadLibrary`.

### `dl_sym(handle, name, paramCount, isVariadic)`
* `handle` must be a non-null `Pointer` from `dl_open`; integers and null pointers are rejected.
* `name` is the exact C symbol.
* `paramCount` is `requiredArgCount` and must be non-negative.
* `isVariadic` is `1` or `0`.
* Returns a `NativeFunction` object that you can call like any Arc function. If the Arity check fails at call time you get `Function "foo" expects N arguments, got M`. A missing symbol or closed/null handle raises a catchable `ProgramError`.

### `dl_close(handle)`
* Closes the handle, returns `1` or `ProgramError`.
* `handle` must be a non-null `Pointer`. On success the Pointer is cleared to `null`, so closing it again raises an error.

### `__dl_sym(handle, name)`
* Low-level symbol lookup returning a borrowed `Pointer` to the symbol address (no cleanup callback).
* A missing symbol returns a null `Pointer` (`pointer == null` is true). Passing it to `c_run` raises `Cannot call a null function pointer.`
* The handle must be a non-null `Pointer`.

### `c_run(funcPtr, signature, args[, fixedArgs])`
* `funcPtr` must be a non-null `Pointer` to a C function (for example from `__dl_sym`); integers and null pointers are rejected.
* `signature` is a list whose first element is the return `C_*` type and whose remaining elements are the argument `C_*` types.
* `args` is a list of Arc values matching the remaining signature entries.
* The optional fourth argument is the fixed-argument count for variadic functions; otherwise the call is non-variadic.
* Returns the converted C return value, or raises a catchable `ProgramError` for invalid signatures, argument counts, or argument types.

### `c_func_signature(type, ...)`
* Builds a signature list from `C_*` integer constants (`C_INT` through `C_VOID`).

### `string_at(ptr)`, `int_at(ptr)`, `pointer_at(ptr)`
* All require a non-null `Pointer`; integers and null Pointers are rejected.
* `string_at(ptr)` reads a NUL-terminated C string and returns an Arc string. It takes ownership of the C buffer (the string will free it when released).
* `int_at(ptr)` reads one C `int` and returns an Arc `int` copy.
* `pointer_at(ptr)` dereferences a `void**` and returns a borrowed `Pointer` to the stored address.

## C Type Conversions

| Signature type | Arc argument accepted | C return converted to |
| --- | --- | --- |
| `C_INT` | Number (`int` or `float`, truncated to `int32_t`) | Arc `int` |
| `C_FLOAT`, `C_DOUBLE` | Number | Arc `float` |
| `C_CHAR` | `int` or one-character string | one-character Arc string |
| `C_CHAR_PTR` | `Pointer`, `string`, or `null` | `Pointer` (null if C returned NULL) |
| `C_INT_PTR`, `C_FLOAT_PTR`, `C_DOUBLE_PTR`, `C_VOID_PTR` | `Pointer` or `null` | `Pointer` (null if C returned NULL) |
| `C_VOID` | only valid as a return type | `null` |

Integer addresses are never accepted for pointer signatures. Any pointer returned from C is wrapped in a `Pointer` object; a returned `NULL` becomes a null `Pointer` that compares equal to `null`.

## Pointer Ownership

`Pointer` objects are reference-counted. A `PointerCleanup` callback runs once when the last reference is released or during forced teardown.

* `dl_open` returns a handle whose lifetime is controlled by `dl_close`; it has no automatic library-unload callback.
* `__dl_sym`, `pointer_at`, and plain C pointer returns are borrowed addresses and have no cleanup callback.
* `initPointerWithCleanup(ptr, cleanup)` is used when C allocates memory that Arc should free at last release (for example UI `rect`/`point` buffers use `free`). C wrappers for long-lived resources (UI windows, mixer/texture/server handles) use explicit destroy/cleanup APIs instead.
* Native wrappers validate required pointer arguments with `enforceType(..., OBJ_POINTER, N)` and reject null pointers; destroy APIs clear the `Pointer` to `null` so double-destroy is rejected.

All builtins are variadic-checked at call time in `src/vm.c` `OP_CALL` for `OBJ_NATIVE_FUNCTION`.

## A Minimal Example

`mylib.c`:
```c
#include "object.h"
Object* my_add(Object** args, size_t argCount) {
    Number* a = (Number*)args[0];
    Number* b = (Number*)args[1];
    int64_t av = a->base.type==OBJ_NUMBER_INT ? a->as.i : (int64_t)a->as.f;
    int64_t bv = b->base.type==OBJ_NUMBER_INT ? b->as.i : (int64_t)b->as.f;
    return (Object*)initInt(av + bv);
}
```

Build it:
```bash
gcc -shared -fPIC -o mylib.so mylib.c -Iinclude
```

Call it:
```arc
import "__c_tools"
var lib = dl_open("./mylib.so")
var add = dl_sym(lib, "my_add", 2, false)
print(add(10, 32))  # 42
dl_close(lib)
```

## Tips

* Use `stdlib_path()` from `__lib_tools` to find `libarc*.so` after `make install` - it points at `$PREFIX/share/arc/lib`.
* Keep ownership in mind. The VM owns the boxed argument references and takes ownership of the returned object. If you return a newly allocated object (for example from `initString`), the VM frees all argument references and keeps the result. If you return one of the argument pointers unchanged, the VM transfers that one argument reference to the result and frees the rest. To return a borrowed non-static object that is not one of the arguments, take a reference with `copyObject` first. Constant interned strings and other static objects must stay marked `isStatic` so they are never freed.
* If you return a `Pointer` that owns allocated memory, pass a cleanup callback to `initPointerWithCleanup`; returning a borrowed address should use `initPointer`.
* For long running native code that may call back into Arc, be careful with `SAVE_STATE` and `REFRESH_FRAME` around the call - the VM does this for you in `OP_CALL`.
* On Windows the search path is different. The example in `tests/test_clib_net.arc` shows the three `if get_os()` branches you can copy.
