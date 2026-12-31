# Arc Architecture - How the Pieces Fit

Arc is small on purpose. Source text goes through a short pipeline: lexing, parsing, compiling, and running. Each stage has a clear owner, clear memory, and clear errors. This doc walks that pipeline and the runtime that lives around it.

## The Pipeline at a Glance

1. **Lexing** `src/lexer.c` - text to `Token`s
2. **Parsing** `src/parser.c` - `Token`s to `ASTNode` tree
3. **Compiling** `src/compiler.c` - AST to `Chunk` bytecode
4. **Running** `src/vm.c` - `Chunk` on a stack VM

All four share `Position` (`line`, `column`, `index`) so errors and warnings can point at the exact spot.

## 1. Lexing - `include/lexer.h`, `src/lexer.c`

The `Lexer` holds `text`, `textLen`, `filename`, `pos`, and `currChar`. `initLexer` takes the filename and the file content (duplicated with `stringDup` on `stringArena`) and sets `pos` to `{-1,0,-1}`.

`lexNextToken` skips spaces, tabs, newlines (including `\r`, so CRLF files work), and comments that start with `#`, then dispatches:

* `"` → `makeStringLexer` - handles `\n`, `\t`, `\r`, `\0`, `\"`, `\\`, grows a small `stackBuf[256]` and falls back to `stringArena` if needed
* `'` → `makeCharLexer` - single ASCII char, `\'`, `\"`, `\\`, with proper errors for unknown escapes or empty char
* `!` → `makeNotEqualsToken` - expects `!=`
* `=` → `makeEqualsToken` - `=` or `==`
* `<` `>` → `makeLessThanToken` / `makeGreaterThanToken` - `<`, `<=`, `>`, `>=`
* `+ - * / ^ ( ) [ ] { } : , .` → single char tokens
* digit → `makeNumberTokenLexer` - scans `0-9`, at most one `.`, and an optional exponent such as `e5` or `E-3` (which makes it a float), copies to a small buffer, then `strtoll` or `strtod` with `ERANGE` handling
* letter or `_` → `makeIdentifierLexer` - scans `alnum` and `_`, then `keywordType` does a case insensitive check. It uses a `CASE_MASK 0xDF...` and `loadKeyword64` to compare up to 8 chars without branching.

Keywords are case insensitive, identifiers are not. That check lives only here, so the parser and compiler never worry about case.

The lexer does not allocate a token array. It yields one `Token` at a time via `lexNextToken`, which keeps memory low.

## 2. Parsing - `include/parser.h`, `include/node.h`, `src/parser.c`

The parser is a recursive descent parser with Pratt style precedence for binary operators. It is built around:

* `Parser { Lexer *lexer; Token currentToken; Error **error; }`
* `ASTNode` with `getNodeStart` and `getNodeEnd` for every node type
* arena `parseArena` for all nodes and temporary arrays

**Precedence:** `getBinOpInfo` gives `OR/AND 1`, `== != < > <= >= 2`, `+ - 3`, `* / 4`, `^ 5` right associative. `parseExpr` and `continueExpr` use `minPrec` to build the tree correctly.

**Structure:** `parseExpr` → `parseExprPrimary` → `parseUnary` → `postfixParser` → `atomParser`. Then postfix handles calls, indexing, and property access in a loop:

* `(` → `initFunctionCallNode` with `args` grown from `4` to `N`
* `[` → `initIndexNode`
* `.` → `initPropertyAccessNode` (expects `IDENTIFIER` after `.`)

Other parsers: `parseIf` (handles `ELIF` and `ELSE`), `parseWhile`, `parseFor` (`FOR ident IN iterable THEN body END`), `parseFunction` (`FN name(params) THEN body END`), `parseClass` (`CLASS name body END`), `parseTryCatch` (`TRY body CATCH ident THEN handler END`), `parseDo` (`DO body END`, an expression that evaluates to its last value), `parseReturn`, `parseImport` (`IMPORT "path"`), `parseVar` (`VAR` / `CONSTVAL` / `CONSTREF` `ident = expr`), and `parseIdentifier` for bare assignments.

`blockParser` and `parseProgram` collect statements until `EOF`, `ELIF`, `ELSE`, `END`, or `CATCH`. They start with small capacities (`parseProgram` uses `1024` to avoid realloc, `__blockParser` uses `64`, call args use `16`, lists use `64`) and grow with `arenaRealloc`. Depth is guarded by `MAX_DEPTH 8192` and a per parse `sDepth` counter that is reset per top level statement.

Errors go through `setError` which creates a `SyntaxError` with start, end, filename, and source text. The parser stops and returns `NULL` on first error.

## 3. Compiling - `include/compiler.h`, `src/compiler.c`

The compiler walks the AST and emits bytecode into a `Chunk`:

```c
struct Chunk {
  uint8_t *code; size_t count, capacity;
  Object **constants; Value *constValues; size_t constCount, constCapacity;
  PosEntry *positions; size_t posCount, posCapacity;
  char *filename, *sourcetext;
  Function *selfFunc;
  int maxLocals, maxStack; size_t maxStackBytes; bool freed;
}
```

`constValues` caches unboxed numeric/`NULL` constants, `selfFunc` points back to the owning function for `OP_CALL_SELF`, and `maxStackBytes` is `maxStack * sizeof(Value)` (or `SIZE_MAX` when analysis cannot prove a bound).

**Positions:** `setPos` and `setPosFromNode` mark `posStart/posEnd/posDirty`. `emitByte` flushes a `PosEntry` when dirty, so `vmGetPos` can binary search `positions` by `currentInstr` to report errors.

**Locals:** `Compiler.locals[MAX_LOCALS 256]` tracks `name`, `len`, `slot`, `isMutable`, `isReference`. `resolveLocal` scans backwards with `strcmp`, `addLocal` appends. `c->isFunction` tells the compiler whether locals are allowed. At `FN` compile time a fresh `Compiler fc` is made, `maxLocals` is copied from `fc.maxLocalCount` to `func->chunk->maxLocals` and `func->maxLocals`. `compileDoNode` (`DO ... END`) temporarily flips `isFunction` to `true` and saves and restores `localCount`, so the block body gets its own locals without a call frame. Exceeding 256 locals, 255 function arguments, or 255 function parameters is reported as a compile error.

Only real function compilers set `funcObj` (and `funcParamCount`); this is also what enables `recordFastOp`/`emitFastOp` and the post-compilation `specializeFunctionChunk`. Once the final local count and `hasTry` are known, offsets recorded by `emitFastOp` are patched in place: self-calls with a local+imm argument become `OP_CALL_SELF_*_LOCAL0_CONST_FAST`, and returns become `OP_RETURN_LOCAL0_FAST` or `OP_*_RETURN_FAST` when `maxLocalCount == 1` and the function has no `TRY`. Allocation failure leaves the generic opcode unchanged. `compileReturn` fuses `return local`, `return a op b` (outside `FOR` loops), and `compileIfDiscard` compiles statement-position `IF`s without materializing/passing an implicit `0` result.

**Constants:** `chunkAddConst` grows `constants` with `arenaRealloc` and marks `obj->isStatic = true`; the compiler rejects indices past the 24-bit limit. Two dedup tables avoid bloat:

* `InternTable` for string constants (`INTERN_TABLE_INIT_CAP 64`, `hashStr`, linear probe; resized with zeroed entries)
* `NumConstTable` for numbers (`NUM_CONST_TABLE_INIT_CAP 64`, `hashNumKey`)

All string literals and variable/function/import names go through `internString`: it checks the `InternTable`, interns the backing bytes with `internIdentifier`, wraps them in `initStringConst`, adds the constant to the chunk, and records its index. There is no separate non-interning string constant path. `addNumberConst` dedups floats and ints separately and handles `isFloat` vs `key.i/key.f`; `addConst` enforces the 24-bit limit and reports errors.

**Jumps:** `emitJump` writes `OP` and `0xFFFF`, `patchJump` fills the 16 bit offset later, `emitLoop` writes a backward `OP_JUMP`. Jump offsets are encoded little-endian (low byte first) and `patchJump`/`emitLoop` validate that the offset fits in the signed 16-bit operand and report a compile error otherwise. `emitJumpIfFalse` emits fused `OP_JUMP_IF_LOCAL_*_CONST` (or the slot-0 form with no slot byte) when the condition is a local compared with an 8-bit immediate. This is used for `IF` (`JUMP_IF_FALSE` + `JUMP` chains, or no value/jump when statement-position `compileIfDiscard` already discards branch results), `WHILE` (`condition, JUMP_IF_FALSE exit, body, POP, JUMP loopStart`), `FOR` (`FOR_PREP, FOR_ITER, STORE_VAR, body, JUMP loopStart`), `TRY` (`TRY_PUSH catch, body, TRY_POP, JUMP end`), and `BREAK`/`CONTINUE` which are collected in `LoopInfo` and patched.

**AND / OR:** `emitConditionJumps` compiles both to short-circuit jumps. In `IF` and `WHILE` conditions they branch straight to the body or past it; elsewhere `compileBinOp` turns the outcome into `1` or `0`.

**Nesting limits:** `MAX_DEPTH` in the parser and `MAX_COMPILE_DEPTH` in the compiler turn extremely deep input into an error instead of a crash.

**Stack depth:** `computeChunkMaxStack` walks reachable instructions with a work queue and models each opcode's operand stack effect, including jump and catch targets and the fused/return opcodes, to record `Chunk.maxStack` and `maxStackBytes`. Chunks that fail allocation or analysis get `INT_MAX` / `SIZE_MAX` so runtime entry checks fail closed.

**Warnings:** `compileWarn` prints a yellow `Warning:` with file, line, column, the source line, and a `^` caret span. It is used for `RETURN` outside a function and unknown operators in `compileBinOp`/`compileUnaryOp`.

**Chunk lifecycle:** `initChunk` uses `CHUNK_INIT_CAP 256` and `CONST_INIT_CAP 64`, `chunkWrite` grows `code` by `*2`, and `freeChunk` skips static constants (all literal and name constants are static) and releases any non-static constants defensively. If `*err` is set, `compileAST` frees the chunk and returns `NULL`; otherwise it records `maxLocals`, computes `maxStack`, and emits a final `OP_HALT`.

## 4. Running - `include/vm.h`, `src/vm.c`

The VM is a stack machine with computed goto:

```c
for(;;) { DISPATCH(); OP_ADD: { Value b=POP(); Value a=POP(); if(IS_INT(a)&&IS_INT(b)) {PUSH(VAL_INT(...)); DISPATCH();} ARITH_SLOW(...)} ... }
```

**State:** `LOAD_STATE` caches `frame`, `ip`, and `sp` in registers; symbol tables and constant pools are reached through `frame->variables` and `frame->chunk`. `SAVE_STATE` writes `sp` and `ip` back, and `REFRESH_FRAME` reloads after a call that may have grown `frames`.

**Reading operands:** `_read_const_idx` loads the 24 bit constant index as `(p[0]<<16)|(p[1]<<8)|p[2]`, while `_read_short` uses a `memcpy` load of a little-endian 16 bit jump offset (swapping only on big-endian hosts). `DISPATCH` reads the next opcode and jumps through the computed-goto table. Before a chunk runs (at `vmRun` entry, function/class calls, and imports), the VM checks that the remaining operand stack can hold `chunk->maxStackBytes` and raises `RuntimeError: VM stack overflow.` otherwise; opcodes can `PUSH` without an individual check. Bytecode is compiler-generated, so opcode indices themselves are trusted.

**Stacks:** `VM.stack[VM_STACK_MAX 4096]`, `Value locals[VM_LOCALS_MAX 65536]`, `CallFrame frames[VM_CALL_STACK_MAX 8192]`, `TryFrame tryStack[VM_TRY_STACK_MAX 256]`, plus cached `exitFrame`, `localsLimit`, and `stackEnd` pointers. `PUSH` and `POP` are macros around `*sp++` and `*--sp`. A `CallFrame` is 64 bytes: its first 32 bytes are the `FrameMeta` prefix (`chunk`, `variables`, `filename`, `localCount`, `flags`), followed by `ip`, `locals`, `instance`, and `currentInstr`; `LOCAL(slot)` is `frame->locals[slot]`. Locals are bump-allocated from the flat `vm->locals` array using `frame->locals` and `frame->localCount` (no separate `localsTop`); `nextLocals = frame->locals + frame->localCount`, and calls check that the new range fits within `VM_LOCALS_MAX`. `flags` carries `FRAME_OWNS_CHUNK` (imports) and `FRAME_OWNS_INSTANCE` (class bodies). Function frames always enter with `flags=0`; frames carrying ownership flags clear them when popped, and the specialized self-call fast path preserves the zero-flags invariant when copying `FrameMeta`, so a reused frame slot is always zero-flagged. `OP_TRY_PUSH` reports a `RuntimeError` if the try stack is full.

**Values:** `include/value.h` defines `Value { ValueType type; union {i64,f,ptr} }`. `VAL_INT` and `VAL_FLOAT` live directly on the stack with no allocation, so `int64_t` keeps all 64 bits. `isTruthy` checks `INT !=0`, `FLOAT !=0.0`, `NULL`/`UNDEF` false, empty string/list false, and non-null pointers true (null pointers false).

**Arithmetic:** `OP_ADD` etc have a fast path for `IS_INT` on both sides (unsigned casts avoid signed-overflow UB), operate in place on the stack top where possible, and otherwise `doArith` handles mixed int/float, null, strings, pointer identity, and `Number` objects. Return-fused `OP_ADD_RETURN`/`OP_SUB_RETURN`/`OP_MUL_RETURN`/`OP_DIV_RETURN` (and `_FAST` single-local/no-try variants) compute a binary operation and immediately return its result. String `+` uses `addString`; string `* int` uses `mulString`. Both guard against size overflow and allocation failure, raising `ValueError` (`String concatenation produced a string that is too large.` / `String repetition produced a string that is too large.`). Pointers support `==`/`!=` (including comparison with `null`) and unary `NOT` (via `isTruthy`); pointer arithmetic, ordering, and `AND`/`OR` raise `TypeError`. `doArith` is marked `cold` so the hot loop stays small.

**Locals vs globals:** `OP_LOAD_LOCAL`/`OP_STORE_LOCAL` use a slot, `OP_LOAD_VAR`/`OP_STORE_VAR`/`OP_DECLARE_VAR` use an interned `String*` name and `getTable/setTable/declareTable` on `SymbolTable`. `OP_STORE_VAR` respects `isMutable`, `OP_DECLARE_VAR` carries flags `0x1 mutable, 0x2 ref` plus an optional type annotation index.

**Control:** `OP_JUMP` adds `int16_t`, `OP_JUMP_IF_FALSE` pops and calls `isTruthy`, `OP_FOR_PREP` pushes `iterable,length,0`, and `OP_FOR_ITER` checks `index<length` and pushes `item` (one-byte strings come from the static `getCharString` cache) or cleans up and jumps. `OP_BUILD_LIST` pops `N` values, `valueToObject`s them, and builds a list, cleaning up on allocation failure. `OP_INDEX_GET` returns cached static one-char strings or list elements. `OP_INDEX_SET` updates lists in place, clones shared/static strings copy-on-write, and leaves the target on the stack so `compileIndexAssign` can store it back into a direct variable target, then pops it and reloads `1` as the expression result.

**Call entry:** `OP_CALL` pops `callee` and `N` args. For `OBJ_FUNCTION` it checks `argCount==paramCount`, lazy compiles `func->body` if needed, checks `frameTop`, `newLocals + maxLocals` against `VM_LOCALS_MAX`, and operand-stack headroom against `stackEnd`, saves state, builds a new `CallFrame` at `frame+1` with a `locals` pointer and `flags=0`, copies params, fills remaining locals with `VAL_UNDEF`, bumps `frameTop`, and `DISPATCH`es. `OP_CALL_SELF` resolves the callee from `chunk->selfFunc` and skips pushing/popping the callee value while using the same checks/frame setup. The compiler also emits specialized one-argument self-call opcodes (`OP_CALL_SELF_{ADD,SUB}_{LOCAL,LOCAL0}_CONST`, and `_FAST` variants for single-local functions); they compute the argument from a local and 8-bit immediate, copy the 32-byte `FrameMeta` prefix with `__builtin_memcpy`, and directly dispatch the callee's first `OP_JUMP_IF_LOCAL0_LTE_CONST` when present. `OBJ_NATIVE_FUNCTION` checks `isVariadic` vs `requiredArgCount`, boxes args to `Object**` (small buffer `16` or `malloc`), calls `nf->function`, frees the boxed argument references except one when the result is an argument returned unchanged (identity return), and turns `OBJ_ERROR` into a VM error. `OBJ_CLASS` checks headroom, creates an `Instance` with `initInstance`, and runs its chunk with `instance->fields` as `variables`, `locals` at the current bump offset, and `FRAME_OWNS_INSTANCE`.

**Return entry:** `OP_RETURN` and the fused return opcodes pop a frame and continue in its caller when `frame >= vm->exitFrame`; when `frame < vm->exitFrame` (the C-bridge call boundary), they return the result from `vmRun`. Popping frees `localCount` locals via `leavingFrame->locals`, restores `tryStack` entries above the caller with `RESTORE_TRY_DEPTH`, frees owned chunks/tables/instances according to `flags`, clears flags, and reloads the caller's `ip`. Single-local, no-try functions use `OP_RETURN_LOCAL0_FAST`/`OP_*_RETURN_FAST` and the shared `do_func_return_fast` path, which skips flags/table/try bookkeeping (function frames are entered with zero flags and the fast self-call paths preserve that invariant) and directly dispatches back into the two hot caller continuations `OP_CALL_SELF_SUB_LOCAL0_CONST_FAST` and `OP_ADD_RETURN_FAST`.

**Errors:** `VM_ERR` and `VM_ERR_FRAME` set `*vm->err` with `vmGetPos` (binary search). `HANDLE_ERROR` frees live operand-stack temporaries above the try-entry stack height, unwinds `tryStack` and `frames` through `releaseFrame`, clears flags/owned tables/instances/chunks, restores `vm->filename` from the current frame, pushes the error string, and jumps to the catch `ip` via `goto dispatch_next`. `OP_RETURN` and `OP_HALT` unwind one frame, restore `tryStack` depth and owned resources, and either `PUSH` the result and `DISPATCH` or `return valueToObject`.

**Memory:** `initVM` creates the first frame. `deinitVM` frees remaining operand-stack values and releases all frames through `releaseFrame`, including owned chunks, tables, and instances. With `-C` the VM frees `variables`, `argVect`, pools, and arenas on exit for leak checkers.

## Memory Management in Short

* **Arenas** `src/memarena.c` - `parseArena`, `stringArena`, `objectArena`, `poolArena` - bump allocation, `arenaAlloc` aligns to 8, `arenaRealloc` tries in-place at tip else copies. Blocks are allocated lazily on first use with a default size of `ARENA_BLOCK_SIZE` (32 KiB). `arenaReset` frees all blocks.
* **Pools** `src/mempool.c` - `numberPool`, `stringPool`, `nativeFuncPool`, `functionPool`, `instancePool`, `pointerPool`, `symbolPool`, `symbolTablePool` - each pool lazily allocates its zeroed slab of `POOL_SIZE` objects (default 512) on first allocation, plus zero-initialized `calloc` fallback; `poolAlloc` pops a slot, `poolFree` returns slab objects or frees heap objects, and slot growth checks for overflow.
* **Objects** `src/object.c` - `isStatic` means never freed via `freeObject`; `copyObject` returns static objects directly, copies numbers/files, and bumps `refCount` for strings, functions, lists, instances, and pointers. `freeObject` drops those references and frees storage, chunks, elements, or fields on the last reference; strings are copy-on-write and free `value` only when `ownsValue` is set, and pointers run their `PointerCleanup` callback once when the last reference is released (for non-null pointers) before returning to `pointerPool`. `forceFreeObject` delegates pointer cleanup to `freeObject` so shared references are respected.

Together this keeps parsing and compiling cheap, and keeps hot runtime values on the stack without allocation.

