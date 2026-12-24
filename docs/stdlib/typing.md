# Type & Properties Library

- `len_of(value)`: Returns the length of a string or list. Raises `RuntimeError` for other types, including pointers.
- `typeof(value)`: Returns the type of the value as a string: `"int"`, `"float"`, `"string"`, `"list"`, `"pointer"`, `"function"`, `"file"`, `"error"`, and so on. Class instances return their class name.
- `to_int(value)`: Converts an `int`, `float`, or string to an `int`. Floats are truncated toward zero and must be finite and within `int64_t` range. Strings are parsed as base-10 integers; empty, invalid, or out-of-range strings raise `RuntimeError`. Pointers and other non-numeric types raise `RuntimeError`; use `int_at(pointer)` from `__c_tools` to read a C `int` through a pointer.
- `to_string(value)`: Converts an `int`, `float`, string, list, or pointer to a string. Strings return a fresh copy, lists are formatted like `[1, 2, 3]` with elements converted recursively, floats use the `%f` format (six fractional digits), and pointers produce `<pointer 0x...>` (a null pointer prints as `<pointer 0x0>`). Other types raise `RuntimeError` because conversion is not available.
