# System & Time Library

Native modules register their functions when imported: `IMPORT "__sys"`, `IMPORT "__time"`, `IMPORT "__random"`, and `IMPORT "__lib_tools"`.

## System (`__sys`)

- `exit(code)`: Terminates the program with the given integer exit code. `CATCH` does not intercept it.
- `system(command)`: Runs a shell command with C `system` and returns its status as an integer.
- `getenv(key)`: Returns the environment variable's value as a string, or `""` if it is unset. `key` must be a string.
- `get_os()`: Returns `"Linux"`, `"MacOS"`, `"Windows"`, or `"Unknown"`.
- `access(path, mode)` *(non-Windows)*: Calls C `access` and returns `0` if accessible or `-1` otherwise.
- `unlink(path)` *(non-Windows)*: Deletes a file and returns `FS_OK` (`0`), `FS_NOTFOUND` (`1`), `FS_PERM` (`2`), or `FS_UNKNOWN` (`3`).
- `write(fd, string, length)` *(non-Windows)*: Writes `length` bytes from `string` to file descriptor `fd` and returns the number of bytes written. Raises `RuntimeError` if `fd` is negative or out of range, `length` is negative or larger than the string, or the write fails.

## Time (`__time`)

- `perf_counter()`: Returns a high-resolution monotonic performance counter in seconds as a float.
- `sleep(ms)`: Pauses execution for `ms` milliseconds (integer) and returns `1`.

## Random (`__random`)

- `randint(end)`: Returns a pseudo-random integer in `[0, end)`. `end` must be a positive integer; otherwise raises `RuntimeError`.

## Library Tools (`__lib_tools`)

- `stdlib_path()`: Returns the standard library directory as a string: the `ARC_LIB_DIR` environment variable if set, otherwise the install location.
