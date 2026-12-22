# List Library

- `append_list(list, value)`: Appends `value` to the end of `list` and returns the list. Lists are reference counted, so the change is visible through aliases. Raises `RuntimeError` if the first argument is not a list or allocation fails.
- `pop_list(list)`: Removes the last element from `list` and returns the list (not the removed value). Raises `RuntimeError` if `list` is empty.
- `range(start, end)`: Generates a list of integers starting at `start` and excluding `end`. It counts up when `start < end`, counts down when `start > end` (so `range(3, 0)` is `[3, 2, 1]`), and returns `[]` when `start == end`. Both arguments must be `int`; oversized ranges raise `RuntimeError`.
