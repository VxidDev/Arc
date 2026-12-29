# Getting Started - Arc v0.7.0

This guide gets you from zero to running Arc, whether you want to try a file, hack on the VM, or install it for daily use.

## What You Need

* `gcc` or `clang`
* `make`
* `libffi-dev` (for FFI)

Optional:
* SDL, SDL_image, SDL_mixer if you want to build `image`, `ui`, `mixer`
* The C JSON and net libs build by default as part of `make`

We test on GCC 16 and Clang 22 on Linux.

## Build

Arc uses a small `makefile` with a few targets:

**Dev build (default) - fast to compile, easy to debug:**
```bash
make        # same as make dev
# gives you -O0 -g, no sanitizers
```

**Debug build - finds memory bugs:**
```bash
make debug
# gives you -O0 -g + ASan + UBSan + -fno-omit-frame-pointer
```

**Release build - what you ship:**
```bash
make release
# gives you -O3 -flto=auto + section GC
make release NATIVE=1
# also tunes for this machine (-march=native); may not run on older CPUs
```

**Profile build - for `gprof`:**
```bash
make profile
# gives you -O2 -g -pg
```

Each kind of build keeps its files in its own directory (`build/dev`, `build/release`, ...), so you can switch without `make clean`. `./arc` is always the one you built last. Changing flags rebuilds what is needed.

You can add your own flags:
```bash
make dev EXTRA_CFLAGS="-DDEBUG" EXTRA_LDFLAGS="-L/opt/lib"
make V=1   # verbose, shows every compile line
```

## Run

From the repo root, without installing:

```bash
./arc --version          # Arc - version 0.7.0
./arc --help
./arc examples/hello_world.arc
./arc -c 'print(1 + 2)'  # run a string
./arc -d script.arc      # dump tokens, AST, and bytecode
```

If you installed with `make install`, you can just run `arc` instead of `./arc`.

### All Flags

| Flag | What it does |
|---|---|
| `-h, --help` | Show help and exit |
| `-v, --version` | Print version like `Arc - version 0.7.0` |
| `-c, --code <str>` | Run the code in `<str>` instead of a file |
| `-d, --debug` | Dump tokens, AST, and disassembled bytecode before running |
| `-p, --float-precision <n>` | How many digits to print for floats |
| `-n, --disable-colored-formatting` | Turn off ANSI colors |
| `-m, --mempool-size <n>` | Pool size for `Number`, `String`, etc (default 512) |
| `-A, --arena-block-size <n>` | Arena block size in KB (default 32) |
| `-l, --last-result` | Print the value the program leaves on the stack |
| `-S, --skip-evaluation` | Only parse and compile, do not run (syntax check) |
| `-C, --cleanup` | Free arenas and pools on exit - use with `valgrind` or `ASan` |
| `--` | Everything after this is treated as a script argument, not a flag |

Examples:

```bash
./arc -d script.arc
./arc -p 10 -c 'print(1/3)'
./arc -n script.arc
./arc -m 2048 -A 512 script.arc
./arc -S script.arc        # check syntax only
./arc -C script.arc        # full cleanup for leak checkers
./arc -c 'print(argv)' -- arg1 arg2   # script args after --
```

**Diagnostics:** Errors are red and show file, line, column, the source line, and a `^` caret under the problem. Warnings are yellow, they do not stop the build, and they also show file, line, column and a snippet. You will see warnings for `RETURN` outside a function and for unknown operators. A script that fails, whether from a syntax, compile, or runtime error, exits with code 1.

## Install

```bash
sudo make install              # release binary to /usr/bin, libs to /usr/share/arc/lib
sudo make dev-install          # dev binary
sudo make debug-install        # debug binary
sudo make release-install      # release binary

# to your home directory
make install PREFIX=$HOME/.local

# cross compile with MinGW
make CC=x86_64-w64-mingw32-gcc

# only rebuild the C libs (json, net)
make dev-libs
make release-libs
sudo make install-libs         # just the libs
```

Uninstall and clean:

```bash
sudo make uninstall
make clean
```

The binary needs `libffi` at runtime. The installed stdlib lives in `$PREFIX/share/arc/lib`. When you write `IMPORT "@math.arc"` or `IMPORT "@stdlib/json/json.arc"`, that is where it looks. Set the `ARC_LIB_DIR` environment variable to use another directory.

## Testing

```bash
make test
```

This builds `dev` if needed and runs everything against the `stdlib` in this checkout, not the installed one:

1. `tests/run_tests.sh` runs the `tests/*.arc` files, several at a time.
   * `PASS` means the file exited with `0` and printed `passed`.
   * `FAIL` means anything else, including a crash after printing `passed` and a timeout (20 seconds, change it with `TEST_TIMEOUT`).
   * `SKIP` is only used for the four `test_clib_*.arc` files. They open windows, play audio, or need the network, so run them by hand.
2. `tests/test_warnings.sh` checks compiler errors and warnings (`BREAK`, `CONTINUE`, `RETURN` in the wrong place).
3. `tests/test_cli.sh` checks exit codes, error locations, interactive mode, and very deeply nested input.

The native JSON parser and the web server's request parser have their own target. It needs `libcurl` and `yyjson`:

```bash
make test-clib
```

Leak regression checks require an ASan/UBSan debug build:

```bash
make test-leaks
```

This builds the debug binary in `build/debug`, leaves `./arc` alone, and runs `tests/test_leaks.sh`, which checks caught-exception, frame-unwind, class-instance, and pool-overflow cleanup paths under LeakSanitizer.

## Where to Go Next

* [Language Reference](syntax.md) - literals, variables, `CLASS`, `FN`, lists, `IF`, `WHILE`, `FOR`, `DO ... END` blocks, `TRY`/`CATCH`
* [Architecture](architecture.md) - how `src/lexer.c` → `src/parser.c` → `src/compiler.c` → `src/vm.c` fits together
* [Bytecode Reference](bytecode.md) - what each opcode does
* Look at `examples/` - `hello_world.arc`, `fibonacci.arc`, `classes.arc`, `file_io.arc`, `list_processing.arc`, `string_processing.arc`, `error_handling.arc`

## Troubleshooting

**Colors look wrong in my terminal or in a file:**
Use `-n` or pipe through `cat`.

**I want to check for leaks:**
```bash
make test-leaks
./arc -C script.arc
valgrind ./arc -C script.arc
```

**Missing `clib` libs:**
```bash
make dev-libs        # builds stdlib/clib/{json,net}/build/*.so
make release-libs
sudo make install-libs
ls /usr/share/arc/lib/clib/
```

**Verbose build:**
```bash
make V=1
```

