# String Library

Strings have value semantics: they are reference counted and use copy-on-write, so mutating one variable's string does not change aliases that share the same storage. Functions that modify a string return the resulting string, so assign the result back (for example `s = append_char(s, "x")`).

- `split_string(string, delimiter)`: Splits a string into a list of strings based on the delimiter. An empty delimiter raises `RuntimeError`.
- `char_at(string, index)`: Returns the byte value at zero-based `index` as an `int` (for example `char_at("hello", 0)` returns `104`). Out-of-range indices raise `RuntimeError`.
- `char_to_string(code)`: Converts a byte value in the range `0` to `255` into a one-character string. Out-of-range codes raise `RuntimeError`.
- `append_char(string, char)`: Returns `string` with the one-character string `char` appended. Raises `RuntimeError` if `char` is not exactly one character long or if allocation fails.
- `string_buffer()`: Creates an empty mutable string buffer (default capacity 16). Buffers support `append_char` and string indexing until they are finalized.
- `string_finish(buffer)`: Finalizes a string buffer and returns a new normal string containing its contents. The original buffer is marked finished and left as an empty string; it cannot be appended to or finished again, and any aliases to it see the finished empty buffer. Passing a non-buffer or finalizing twice raises `RuntimeError`.
