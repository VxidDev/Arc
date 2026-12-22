# Properties Library

The `properties` module provides utility functions for inspecting data types.

## Built-in Functions

### `is_digit(string)`
- **Description:** Returns `1` if `string` is non-empty and every character is an ASCII digit (`0` through `9`), otherwise returns `0`. Raises `RuntimeError` if the argument is not a string.

## Module Functions (`stdlib/properties.arc`)

### `is_int(str)`
- **Description:** Attempts to convert a value to an integer with `to_int`. Returns `true` if conversion succeeds, `false` otherwise. Import the helper with `IMPORT "@stdlib/properties.arc"`.

See [Types](typing.md) for `len_of`, `typeof`, `to_int`, and `to_string`.
