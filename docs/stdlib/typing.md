# Type & Properties Library

- `len_of(value)`: Returns the length of a string or list. Raises `RuntimeError` for other types.
- `typeof(value)`: Returns the type of the value as a string: `"int"`, `"float"`, `"string"`, `"list"`, `"function"`, `"file"`, `"error"`, and so on. Class instances return their class name.
- `to_int(value)`: Converts an `int`, `float`, or string to an `int`. Floats are truncated toward zero and must be finite and within `int64_t` range. Strings are parsed as base-10 integers; empty, invalid, or out-of-range strings raise `RuntimeError`.
- `to_string(value)`: Converts an `int`, `float`, string, or list to a string. Strings return a fresh copy, lists are formatted like `[1, 2, 3]` with elements converted recursively, and floats use the `%f` format (six fractional digits). Other types raise `RuntimeError` because conversion is not available.
