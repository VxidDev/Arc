# Extended standard library

For a local build, run these commands at the repository root. Setting the library directory lets the executable find this checkout's Arc modules without a system install.

```sh
make dev ARC_LIB_DIR="$PWD"
./arc examples/stdlib_pipeline.arc
```

The example lowercases words, counts them with a hash table, then prints sorted keys. It should print `arc 2` and `vm 1`. Rebuild with clean objects after changing the library directory or compiler flags.

## Loading native modules

The interpreter and its built-in module table are unchanged. The Arc wrappers import `@stdlib/clib/load.arc`, which uses `__c_tools` to open libraries under `stdlib_path() + "/clib"`. Each wrapper binds its own symbols with `dl_sym`. Handles stay open for the lifetime of the process because functions and SQLite cleanup callbacks can outlive an import.

The default build produces separate core and platform libraries. With an existing Arc executable built with C tools and exported symbols, run `make extensions EXTRAS=1` to build all nine libraries without relinking Arc on Linux. For one module, use e.g. `make clib/libarcstd_sqlite.so`. Run `make install-extensions EXTRAS=1` to install just the shared libraries, or use `make install-libs EXTRAS=1` to install the Arc wrappers too. As with other native libraries, rebuild the modules after changes to the Arc object ABI.

## Collections and transformations

Import paths below are relative to `@stdlib/`. Arc methods take an explicit receiver.

```arc
import "@stdlib/collections.arc"
import "@stdlib/functional.arc"

fn square(x) then return x * x end
var scores = Map()
scores.put(scores, "a", map([1, 2, 3], square))
print(scores.get(scores, "a"))
```

| Module | API and behavior |
| --- | --- |
| `string.arc` | `join(strings, sep)`, `replace(text, old, new)` (non-overlapping, nonempty pattern), `trim(text)`, `upper(text)`, `lower(text)`. Case conversion and whitespace are ASCII. |
| `string.arc` | `substring(text, start, end)` uses zero-based byte offsets and excludes end. `starts_with`, `ends_with`, `contains`, `index_of` take text and pattern. Missing index is -1. `string_compare(a,b)` returns -1, 0 or 1 in byte order. |
| `list.arc` | `copy_list`, `sort`, `reverse` (also `reverse_list`), `unique` (first occurrence) and recursive `flatten` return new lists. Sort uses stable merge sort. Use numbers or strings consistently for `sort` and `max_list`. |
| `list.arc` | `insert(items, index, value)` mutates and returns the list. `remove(items, index)` mutates and returns the removed item. `contains` and `index_of` also accept lists. |
| `functional.arc` | `map(items, fn)`, `filter(items, predicate)`, `reduce(items, combine, initial)` (left fold), `any`, `all`, `find` (first match or null), `zip(a,b)` (shorter length), `enumerate(items)` (zero-based pairs). |
| `random.arc` | `seed(integer)`, `choice(items)`, `shuffle(items)` (new list), `uniform(lo, hi)`. Uses Arc's existing pseudo-random generator. |

Import `collections.arc` for all six types, or import `collections/map.arc` and `collections/queues.arc` separately. The table omits the explicit receiver from each method.

| Type | Operations |
| --- | --- |
| Map | `put(key,value)` returns true on insertion, false on update. `get(key)` returns null for a missing key. Use `has(key)` to distinguish stored null. `delete(key)`, `keys()`, field `size`. Integer and string keys, unspecified iteration order. |
| Set | `add(key)`, `delete(key)`, `has(key)`, `values()`. Same key types as Map. |
| Stack | `push(value)`, `peek()`, `pop()` |
| Queue | `enqueue(value)`, `dequeue()` in FIFO order |
| Deque | `push_front(value)`, `push_back(value)`, `pop_front()`, `pop_back()`. Front operations shift elements. |
| PriorityQueue | Binary min-heap. `push(numeric_priority, value)`, `pop()` returns the value with the lowest priority number. Ties are unordered. |

Removing from an empty collection raises an error. Avoid cyclic lists and self-references in reference-counted collections.

## Files, time and tools

| Module | API and behavior |
| --- | --- |
| `io/text.arc` | `read_text(path)`, `read_lines(path)` (LF or CRLF, no extra final line), `write_text(path, text)` (truncate), `append_text(path, text)`. Writers return byte counts. |
| `io/fs.arc` | `mkdir(path)` creates one level. `list_dir(path)` returns names without dot entries. `copy(src,dst)` requires a new destination. `move(src,dst)` uses OS rename semantics and may replace a file. `is_file(path)`, `is_dir(path)`, `file_size(path)` in bytes. |
| `io/path.arc` | `path_join(part, ...)` resets on absolute components. `path_normalize(path)` resolves dot segments lexically. `path_basename`, `path_dirname`, `path_ext` (including the dot). Uses POSIX separators and never resolves symlinks. |
| `sys.arc` | `get_args()` copies argv including the script path. `get_cwd()`, `set_cwd(path)`, `setenv(name, value)`, `get_pid()`. |
| `time.arc` | `timestamp()` returns Unix seconds. `now()` returns local time as YYYY-MM-DDTHH:MM:SS. `format_time(format, seconds)` and `parse_time(text, format)` use local time and strftime/strptime patterns. |
| `cli.arc` | `parse_args(args)` accepts a list excluding the script name. Returns an object with `options` (Map) and `positional` (list). Supports `--flag`, `--key=value`, and `--` to stop parsing. Use `./arc script.arc -- --flag` to pass flags through Arc. |
| `color.arc` | `ansi(text, code)`, `red(text)`, `green(text)`, `blue(text)`, `yellow(text)`. |
| `log.arc` | `var log = Logger()`, then `log.log(log, LOG_INFO, "ready")`. Set `log.level` to LOG_DEBUG, LOG_INFO (default), LOG_WARN or LOG_ERROR. |
| `benchmark.arc` | `benchmark(task, runs)` returns mean elapsed seconds for a zero-argument function. |
| `testing.arc` | Includes `assert.arc` and `assert_raises(task, message)`. Create `var suite = TestSuite()`, call `suite.run(suite, name, task)` for each zero-argument test and `suite.finish(suite)` to fail if any test failed. |

The current implementations of `list_dir`, `copy` and `parse_time` require POSIX. The Windows build has not been tested.

## Optional services

```sh
make dev EXTRAS=1 ARC_LIB_DIR="$PWD"
make test-extras ARC_LIB_DIR="$PWD"
```

The optional modules target POSIX and use C and Arc. Install the development packages for libcurl, SQLite 3, libarchive, json-c (0.15+), PCRE2 (8-bit) and zlib in addition to the normal build dependencies. For example, on Debian or Ubuntu:

```sh
sudo apt install build-essential libffi-dev libcurl4-openssl-dev libsqlite3-dev libarchive-dev libjson-c-dev libpcre2-dev zlib1g-dev
```

The [tomlc17 parser](https://github.com/cktan/tomlc17/tree/93f6a3eedeaeba594cd6b8831222e1e036823142) is included under its [MIT license](../../vendor/tomlc17/LICENSE). Building the modules requires no network access. The C integration runner uses a temporary directory and an ephemeral loopback HTTP server. The default build omits these services.

```arc
import "@stdlib/sqlite.arc"
import "@stdlib/json.arc"

var db = sqlite_open(":memory:")
var rows = sqlite_query(db, "SELECT ? AS name", ["Arc"])
sqlite_close(db)
print(json_stringify(json_object([["rows", rows]])))
```

| Module | API and behavior |
| --- | --- |
| `json.arc` | `json_parse(text)`, `json_stringify(value)`, `json_object(pairs)`, `json_has(pairs,key)`, `json_keys(pairs)`, `json_get_value(pairs,key)`. Parsed objects use the existing `JSONMap` class. Read the underlying list through `obj.kv_pairs`. Key helpers also accept legacy pair lists. Plain lists encode as arrays. Wrap manually built pairs with `json_object`. Arc scalar booleans become 0/1. Unmodified nested JSON booleans retain their type. Integers must fit int64. |
| `net/http.arc` | `http_get(url)`, `http_post(url, text)`, `http(method, url, body)` return `status`, raw `body` and `headers` as pairs. HTTP error codes are responses. Transport errors raise. Uses libcurl with redirects disabled, a 15-second request timeout and a 32 MiB body limit. Existing `net/net.arc` remains independent. |
| `regex.arc` | `regex_match(pattern,text)` searches anywhere. `regex_find_all(pattern,text)` returns complete matches. `regex_replace(pattern,replacement,text)` uses PCRE2 in UTF mode. Use `$1` to insert the first captured group. |
| `csv.arc` | `csv_parse(text)` and `csv_stringify(rows)` use comma-separated rows of strings with quoting and embedded line breaks. |
| `toml.arc` | `toml_parse(text)` returns a `JSONMap`, with dates and times as ISO strings. |
| `base64.arc`, `uuid.arc` | `base64_encode(text)`, `base64_decode(encoded)` for UTF-8 text. `uuid4()` returns a random UUID string. |
| `sqlite.arc` | `sqlite_open(path)`, `sqlite_query(db, sql, params)`, `sqlite_close(db)`. Each call executes one statement with bound parameters. SQLite autocommits outside explicit transactions. Returns rows as lists. Convert BLOB columns to text in SQL. |
| `process.arc` | `process_run([program, arg, ...], timeout_seconds)` returns `[exit_code, stdout, stderr]`. No implicit shell. Captures up to 32 MiB per stream. A timeout terminates the process group and raises an error. |
| `compression.arc` | `gzip_write(path,text)`, `gzip_read(path)`, `zip_write(new_path, [[name,text], ...])`, `zip_names(path)`, `zip_read(path,name)`. Reads one UTF-8 member at a time, with a 32 MiB decoded limit. |

The original `@stdlib/json/json.arc` remains usable without extras for the legacy parser and key helpers. See [integration tests](../../tests/extras/services.arc) for additional examples.
