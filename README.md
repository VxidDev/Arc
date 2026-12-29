# Arc - v0.7.1

Arc is a small, stack based programming language that compiles to its own bytecode and runs on a fast virtual machine. It is easy to read, easy to hack, and built to be practical. You write simple code, it gets compiled to compact bytecode, and the VM runs it with a direct dispatch loop, specialized fast paths, pooled objects, and lazy arena memory.

## Start Here

If you are new, read the docs in this order:

1. [Documentation Index](docs/index.md)
2. [Getting Started](docs/getting-started.md) - how to build, run, and install
3. [Language Reference](docs/syntax.md) - what the language looks like
4. [Architecture](docs/architecture.md) - how the compiler and VM fit together
5. [Bytecode Reference](docs/bytecode.md) - what the VM actually executes
6. [Object System](docs/object_system.md) - how values live in memory
7. [FFI](docs/ffi.md) - how to call C libraries

Standard library: [I/O](docs/stdlib/io.md) | [Types](docs/stdlib/typing.md) | [Properties](docs/stdlib/properties.md) | [String](docs/stdlib/string.md) | [List](docs/stdlib/list.md) | [Sys/Time](docs/stdlib/sys.md) | [Math](docs/stdlib/math.md) | [Assert](docs/stdlib/assert.md) | [JSON](docs/stdlib/json.md) | [Net](docs/stdlib/net.md) | [Mixer](docs/stdlib/mixer.md) | [UI](docs/stdlib/ui.md)

## What Arc Gives You

**Bytecode VM.** Your source is parsed into an AST, then compiled into a `Chunk` that holds code, constants, and source positions. The VM is a stack machine that dispatches with computed goto. It is small and quick, and it keeps full position info for nice errors.

**Simple syntax.** Keywords are case insensitive. You can write `VAR`, `var`, or `Var` and it means the same thing. Identifiers are case sensitive. Control flow reads like plain English: `IF`, `ELIF`, `ELSE`, `END`, `WHILE`, `FOR item IN list`, `BREAK`, `CONTINUE`, `TRY ... CATCH`, `DO ... END` blocks, `RETURN`.

**Functions and classes.** `FN` gives you first class functions with their own locals. `CLASS` gives you simple objects with dynamic fields. Methods take `self` explicitly, so there is no hidden binding.

**Memory that stays out of your way.** The front end uses arenas for parsing and compiling, and the runtime uses pools for numbers, strings, functions, instances, and pointers. Arenas and pool slabs allocate lazily to keep startup memory small. Strings are reference counted with copy-on-write value semantics, and string buffers can be finalized into normal strings. Caught exceptions release discarded temporaries and frame resources. You can run normally, or pass `--cleanup` to free everything on exit for leak checking.

**FFI.** Load a shared library with `dl_open`, look up a symbol with `dl_sym`, call it like a normal function. Native handles and addresses are reference-counted `Pointer` values with clear ownership rules, not integers. Works for `.so` on Linux, `.dylib` on macOS, `.dll` on Windows.

**Standard library.** File and stream I/O, copy-on-write strings and mutable string buffers, lists, type and property helpers, math, time, sys, JSON in pure Arc and in fast C, plus optional `net`, `mixer`, `ui`, and `image` when you build the clibs.

**Helpful diagnostics.** Errors show file, line, column, the source line, and a caret that points at the problem. The compiler also warns, for example if you write `RETURN` outside a function, and it will point at the exact spot. Failing scripts exit with a non-zero code. Warnings are yellow, they do not stop compilation, and they go to stdout with file and line info.

**Tooling you expect.** `--version` prints `Arc - version 0.7.1`, `--help` lists flags, `--debug` dumps tokens, AST, and bytecode, `--code` runs a string, and there are flags for float precision, colors, pool size, arena size, last result, and more. Sanitizer builds work with `make debug`.

## Requirements

* `gcc` or `clang`, `make`, `libffi-dev`
* Optional for sanitizers: `ASan` and `UBSan` come with your compiler
* Optional for extra libs: SDL, SDL_mixer, SDL_image where needed

Tested with GCC 16 and Clang 22.

## Build and Install

```bash
# fast dev build, no optimization, with debug info
make            # same as make dev

# sanitizers, good for finding bugs
make debug

# full optimization for shipping
make release

# try it without installing
./arc --version
./arc examples/hello_world.arc
./arc -c 'print("hello from -c")'

# run the test suite
make test       # builds dev, runs the test suite against this checkout's stdlib

# install release binary and stdlib
sudo make install                 # to /usr
sudo make dev-install             # or pick a variant
sudo make debug-install
sudo make release-install
make install PREFIX=$HOME/.local  # to your home

# only the libraries
sudo make install-libs

# remove what you installed
sudo make uninstall

# clean build artifacts
make clean
```

All common flags work:

```
-h, --help
-v, --version
-c, --code <str>
-d, --debug
-p, --float-precision <n>
-n, --disable-colored-formatting
-m, --mempool-size <n>
-A, --arena-block-size <n>
-l, --last-result
-S, --skip-evaluation
-C, --cleanup
```

See `arc --help` and [Getting Started](docs/getting-started.md) for examples and troubleshooting.

## A Quick Example

```arc
VAR list = [1, 2, 3, 4, 5]

FOR item IN list THEN
    IF item == 3 THEN
        CONTINUE
    END
    print("Item:", item)
END
```

More examples live in `examples/`:

* `hello_world.arc` - the basics
* `fibonacci.arc` - recursion and loops
* `classes.arc` - fields, instances, methods with explicit `self`
* `file_io.arc` - reading and writing files
* `list_processing.arc` - list helpers
* `string_processing.arc` - string helpers
* `error_handling.arc` - `TRY` and `CATCH`

## How It Runs

1. **Lexer** turns text into tokens. Keywords are compared case insensitively with a fast SWAR style check.
2. **Parser** is a recursive descent parser that builds an AST. It tracks `Position` for every node.
3. **Compiler** walks the AST and emits bytecode into a `Chunk`. It interns strings, dedups numbers, resolves locals, and patches jumps, rejecting offsets that do not fit in 16 bits. Locals live in `Compiler.locals` up to `MAX_LOCALS 256`; exceeding the local, parameter, or argument limits is a compile error.
4. **VM** in `src/vm.c` executes the `Chunk` with a value stack (`VM_STACK_MAX 4096`), call frames (`VM_CALL_STACK_MAX 8192`), locals (`VM_LOCALS_MAX 65536`), and a try stack (`VM_TRY_STACK_MAX 256`). The compiler computes each chunk's maximum operand stack depth, and the VM checks it on chunk/frame entry alongside call/local/try stack limits, raising runtime errors instead of overrunning them. Numbers are kept as `VAL_INT` or `VAL_FLOAT` directly on the stack, no boxing, so `int64_t` stays intact.

Values are defined in `include/value.h`:

```c
VAL_UNDEF, VAL_NULL, VAL_INT, VAL_FLOAT, VAL_OBJ
```

`VAL_OBJ` points at heap objects like `String`, `List`, `Function`, `Class`, `Instance`, `File`, `NativeFunction`, and `Pointer`. Pools back the common ones, arenas back the short lived ones.

## Testing

```bash
make test
```

You will see `PASS` or `FAIL` per file, plus checks for compiler diagnostics, exit codes, and interactive mode. A test must exit with `0` and print `passed`; a crash or a timeout is a failure. The four `test_clib_*.arc` files open windows, play audio, or need the network, so they are skipped: run them by hand.

Tests live in `tests/*.arc`. The shell checks next to them are run by `make test`. Run `make test-clib` to test the native JSON and web server code (needs `libcurl` and `yyjson`), and `make test-leaks` to build the ASan debug binary and execute the LeakSanitizer cleanup regression checks in `tests/test_leaks.sh`.

## License

GPL-3.0. See `LICENSE`.
