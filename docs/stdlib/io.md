# I/O Library

The I/O library provides tools for standard Input/Output operations, file manipulation, and filesystem utilities.

## Built-in Functions

- `print(value1, ...)`: Prints one or more values to stdout separated by spaces, followed by a newline, and flushes stdout. Returns `1`.
- `get_input(prompt)`: Requires one string argument. Prints `prompt` and reads a line from stdin until a newline or EOF, returning the text without the newline. Raises `RuntimeError` if allocation fails or the input is too large.
- `open_file(path, mode)`: Opens a file with the specified mode and returns a `file` object. Raises `RuntimeError` if the file cannot be opened.
- `close_file(file)`: Closes an open file object and returns `1`. Raises `RuntimeError` if the argument is not a file.
- `read_file(file)`: Reads the entire content of a `file` object and returns it as a string. Raises `RuntimeError` if the file is closed or reading fails.
- `write_file(file, string)`: Writes a string to a `file` object and returns `1`. Raises `RuntimeError` if the file is closed or writing fails.
- `stream_read_char(file)`: Reads and returns the next byte as a one-character string. At EOF it returns `-1` as an `int`. Raises `RuntimeError` if the stream is closed.
- `stream_seek(file, offset, whence)`: Seeks the stream and returns `1`. `whence` must be `0` (`SEEK_SET`), `1` (`SEEK_CUR`), or `2` (`SEEK_END`); negative offsets with `SEEK_SET` are rejected. Raises `RuntimeError` on invalid arguments or seek failure.
- `stream_tell(file)`: Returns the current stream position as an `int`. Raises `RuntimeError` if the stream is closed or the position cannot be determined.

## File Class (`stdlib/io/file.arc`)

The `File` class provides a higher-level wrapper for file operations.

### Methods
- `open()`: Opens the file.
- `close()`: Closes the file.
- `write(string)`: Writes a string.
- `read()`: Reads the entire content.
- `read_char()`: Reads a single character as a one-character string (or `-1` at EOF).
- `seek(offset, whence)`: Seeks in the file.
- `tell()`: Returns the current position.
- `get_size()`: Returns file size.

## Filesystem Utilities (`stdlib/io/fs.arc`)

- `fs_exists(path)`: Returns `true` if file exists, `false` otherwise.
- `fs_delete(path)`: Deletes a file. Returns `FS_OK` (`0`) on success and raises `RuntimeError` if the file is not found, permission is denied, or deletion fails.
