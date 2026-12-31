# Object System - How Data Lives

Arc keeps two kinds of data. Small numbers live directly on the stack as a `Value`. Everything bigger lives on the heap as an `Object` and is pointed to by a `Value`. This keeps the hot path fast and keeps memory management simple.

## Value - The Stack Unit

Defined in `include/value.h`:

```c
typedef enum { VAL_UNDEF, VAL_NULL, VAL_INT, VAL_FLOAT, VAL_OBJ } ValueType;

typedef struct {
  ValueType type;
  union { int64_t i; double f; Object *obj; } as;
} Value;
```

* `VAL_INT` holds a full `int64_t` in `as.i`.
* `VAL_FLOAT` holds a `double` in `as.f`.
* `VAL_OBJ` holds a pointer to a heap `Object`.
* `VAL_NULL` and `VAL_UNDEF` are singletons. `VAL_UNDEF` means a local was created but not yet assigned and will raise `NameError: Variable used before assignment` if you read it.

Helpers: `VAL_INT(n)`, `VAL_FLOAT(n)`, `VAL_OBJ(o)`, `VAL_NULL()`, `VAL_UNDEF()`, plus `IS_INT(v)`, `IS_FLOAT(v)`, `IS_OBJ(v)`, `IS_NULL(v)`, `AS_INT(v)`, `AS_FLOAT(v)`, `AS_OBJ(v)`. `freeValue` and `copyValue` respect `isStatic` and `refCount`; a static object is returned unchanged without touching its reference count.

## Object - The Heap Header

Defined in `include/object.h`:

```c
typedef struct Object { ObjType type; int refCount; bool isStatic; } Object;
```

`ObjType` includes `OBJ_NUMBER_INT`, `OBJ_NUMBER_FLOAT`, `OBJ_STRING`, `OBJ_LIST`, `OBJ_FUNCTION`, `OBJ_NATIVE_FUNCTION`, `OBJ_CLASS`, `OBJ_INSTANCE`, `OBJ_FILE`, `OBJ_ERROR`, `OBJ_RETURN`, `OBJ_BREAK`, `OBJ_CONTINUE`, `OBJ_MODULE`, `OBJ_POINTER`, `OBJ_NULL`.

`isStatic` means the VM will not free it in `freeObject`, and `copyValue` returns it without changing `refCount`. Constants in a `Chunk` (including interned string literals and cached one-byte strings) are marked `isStatic = true`.

## What Each Object Looks Like

**Number** `src/objects/number.c` - `Number { Object base; union {i64,f} }`. Created by `initInt` and `initFloat` from `numberPool`. `copyNumber` dupes it.

**String** `src/objects/string.c` - `String { Object base; char *value; u64 len, capacity; long hash; bool isBuffer, ownsValue, finished; }`. `initString` mallocs `len+1` and copies, `noCopyInitString` takes ownership of an existing buffer, and `initStringConst` wraps interned storage as a static string (`ownsValue=false, isStatic=true`). `initStringBuffer` creates a mutable buffer (`isBuffer=true`, default capacity 16), and `getCharString` returns one of 256 cached static one-byte strings. Strings are reference counted and copy-on-write: `copyObject` bumps `refCount`, `copyString` makes a fresh value copy, and mutation clones static or shared strings before changing them so aliases keep their previous value. `addString` appends in place only when the destination is unique and `total <= capacity`; otherwise it allocates a new string (`newCap = total*2`, or `total+1` near overflow). `mulString` repeats with a `SIZE_MAX` overflow guard. `append_char` validates the one-character argument, grows capacity safely, and rejects finished buffers. `string_finish` detaches a buffer's storage into a new normal string and marks the original buffer `finished` with empty storage, so it can no longer be appended to or finished again. Identifiers are interned in a global `IdentifierTable` (entries with pointer and length in `objectArena`, with hash and linear probing) so `strlen` is not called on every probe.

**List** `src/objects/list.c` - `List { Object base; Object **objects; u64 size, capacity; }`. `initList` takes an `items` array, `copyList` bumps `refCount`. Lists are reference counted, not deep copied.

**Function** `src/objects/function.c` - `Function { Object base; char *name; char **params; size_t paramCount; ASTNode *body; Chunk *chunk; int maxLocals; }`. `initFunction` dups `name` and `params` with `stringDup` on `stringArena`. Functions are reference counted: `copyObject` shares a function by bumping `refCount`, and `freeObject` frees its compiled `Chunk` only when the last reference is dropped.

**NativeFunction** - `NativeFunction { Object base; char *name; NativeFunc function; bool isVariadic; size_t requiredArgCount; }`. Created by `initNativeFunction` and registered in `registerBuiltins`.

**Class / Instance** `src/objects/class.c` - `Class { Object base; char *name; Chunk *chunk; int maxLocals; }`, `Instance { Object base; Class *klass; SymbolTable *fields; }`. `initClass` copies the class chunk, `initInstance` creates `fields` with `createTable`.

**Pointer** `src/objects/pointer.c` - `Pointer { Object base; void* ptr; PointerCleanup cleanup; }`, where `typedef void (*PointerCleanup)(void* ptr);`. Native addresses are always represented by `OBJ_POINTER` values, never by integers. `initPointer(ptr)` allocates a pointer with no cleanup callback for borrowed or explicitly managed resources; `initPointerWithCleanup(ptr, cleanup)` registers ownership of a native allocation. `copyPointer` (and `copyObject`) increments `refCount`, sharing the address. Pointers print and convert with `to_string` as `<pointer 0x...>`; non-null pointers are truthy and null pointers are falsy. `typeof` reports `"pointer"`. Identity `==`/`!=` compares the stored address (and a null `Pointer` compares equal to `null`) and unary `NOT` negates pointer truthiness, while arithmetic, ordering, `AND`/`OR`, indexing, calls, property access, iteration, and `to_int` raise catchable type errors.

**File, Error, Return, Break, Continue, Module** - small wrappers with `initFile`, `initProgramError`, `initReturn`, `initBreak`, `initContinue`.

## Lifecycles

**Arenas** `src/memarena.c` - `parseArena`, `stringArena`, `objectArena`, `poolArena`. `arenaAlloc` bumps `block->size` aligned to 8, `arenaRealloc` tries to grow in place at the tip else copies, `arenaReset` frees all blocks and clears `head` and `current`. An arena's first block is allocated lazily on first `arenaAlloc`/`arenaRealloc` (default block size 32 KiB).

**Pools** `src/mempool.c` - `numberPool`, `stringPool`, `nativeFuncPool`, `functionPool`, `instancePool`, `symbolPool`, `symbolTablePool`, `pointerPool`. Each pool lazily allocates its zeroed slab of `POOL_SIZE` objects (default 512) on first allocation, plus a zero-initialized `calloc` fallback for overflow allocations. `poolAlloc` pops `slots[top-1]`, `poolFree` returns an object to the slot list or `free`s it if it is not in the slab. `initPool` checks `objSize > SIZE_MAX/POOL_SIZE`, and slot growth checks `cap*2` overflow.

**Copy and free:** `copyObject` returns `isStatic` objects directly. Otherwise it copies numbers, calls `copyFile` for files, and bumps `refCount` for strings, functions, lists, instances, and pointers. `freeObject` returns early for `NULL` or `isStatic` objects. `NUMBER` objects go back to `numberPool`; `STRING` and `FUNCTION` decrement `refCount` and release `value` (when `ownsValue`) or the compiled `Chunk` on the last reference; `LIST` decrements `refCount` and, at zero, frees all non-static elements with `freeObject` (using the number pool fast path); `INSTANCE` decrements and calls `freeTable` on its fields at zero; `POINTER` decrements `refCount`, runs `cleanup(ptr)` once on the last reference when `cleanup` is set and `ptr` is non-null, and returns the object to `pointerPool`; `FILE`, errors, modules, and control objects are freed directly. `forceFreeObject` is a shutdown helper that handles containers and remaining objects; for `OBJ_POINTER` it delegates to `freeObject` so reference counts are respected.

**Chunks:** Every object added with `chunkAddConst` is marked `isStatic = true`; string literals are interned once and wrapped by `initStringConst`. `freeChunk` iterates `constants`, skips static objects, frees any non-static string storage or object defensively, resets `count`/`constCount`, and uses the `freed` flag to avoid double frees.

If you run with `-C`, `src/repl/main.c:61` `arcExit` will `freeTable(variables)`, `freeObject` the `argVect`, `freeMemPools`, and `freeArenas`.
