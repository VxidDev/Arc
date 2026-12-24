# Bytecode Reference - What the VM Runs

Bytecode is defined in `include/compiler.h` as `OpCode` and implemented in `src/vm.c` as a computed goto table. A `Chunk` holds `code` bytes, a `constants` pool, a `positions` map for errors, and compiler-computed `maxLocals`/`maxStack`. Operands that refer to constants use a 24 bit index `(b1<<16)|(b2<<8)|b3`, jumps use a 16 bit signed offset. Before executing a chunk, the VM checks that the remaining operand stack can hold its `maxStack` and raises `RuntimeError: VM stack overflow.` otherwise; opcodes may therefore `PUSH` without an individual bounds check.

## How to Read This

* **Stack:** what the opcode pops and pushes. `...` is the rest of the stack.
* **Operands:** bytes that follow the opcode.
* **Notes:** what it does and what errors it can raise.

## Data Movement

**`OP_LOAD_CONST`**
* Stack: `... -> ..., value`
* Operands: 24b const index
* Does: `PUSH(constants[idx])`. If the constant is `NULL` it pushes `VAL_NULL`, if it is an `int` or `float` it pushes `VAL_INT`/`VAL_FLOAT` directly, otherwise it pushes the object. Constants are `isStatic`.

**`OP_LOAD_VAR`**
* Stack: `... -> ..., value`
* Operands: 24b interned name index
* Does: `getTable(vars, name->value)` and pushes a copy. If `IS_UNDEF` it raises `NameError: Undefined variable "x"`.

**`OP_STORE_VAR`**
* Stack: `..., value -> ..., value` (peeks, does not pop)
* Operands: 24b name index
* Does: `peek = PEEK(0); setTable(vars,name,peek)` or `setTableLocal` when inside a class instance. If `setTable` returns false (constant) it raises `NameError: Cannot assign to constant`.

**`OP_DECLARE_VAR`**
* Stack: `..., value -> ..., value` (peeks)
* Operands: 24b name index + 1B flags (`0x1 mutable`, `0x2 ref`, `0x4 type annotation present`) + 24b type annotation name index (`0xFFFFFF` if absent)
* Does: `declareTable(vars,name,peek,isMutable,isReference)` or `setTableLocal` for instances. Type annotations are parsed and stored as constants but currently ignored at runtime.

**`OP_LOAD_LOCAL`**
* Stack: `... -> ..., value`
* Operands: 8b slot
* Does: `val = locals[base+slot]; if IS_UNDEF raise NameError: Variable used before assignment; PUSH(copyValue(val))` unless `isStatic`.

**`OP_STORE_LOCAL`**
* Stack: `..., value -> ..., value` (peeks)
* Operands: 8b slot
* Does: unboxes `int`/`float` from `Object*` if needed, `freeValue(old)`, `locals[base+slot]=copyValue(peek)`.

**`OP_POP`**
* Stack: `..., value -> ...`
* Does: `freeValue(POP())`.

## Arithmetic and Logic

All of these pop `a` and `b` (or `a` for unary) and push the result. The fast path checks `IS_INT` on both sides first, otherwise `doArith` handles mixed types.

**`OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_POW`**
* Stack: `..., a, b -> ..., result`
* Does: `a + b` etc. `OP_DIV` checks `b==0` and raises `ValueError: Division by zero`. `OP_POW` uses `pow(double,double)`. String `+` concatenates via `addString`; string `* int` repeats via `mulString`. Both guard length arithmetic and raise `ValueError` (`String concatenation produced a string that is too large.` / `String repetition produced a string that is too large.`) on overflow or allocation failure. Pointer operands raise `TypeError` for every arithmetic operator.

**`OP_EQ, OP_NE, OP_LT, OP_GT, OP_LTE, OP_GTE`**
* Stack: `..., a, b -> ..., 0 or 1`
* Does: numeric compare, null compare (a null `Pointer` equals `null`), pointer address equality for `EQ`/`NE`, or string compare with `len` check then `memcmp`. Pointer ordering (`<`, `>`, `<=`, `>=`) raises `TypeError`. `EQ`/`NE` on otherwise non-string, non-number, non-pointer values returns `false`/`true` without error.

**`OP_AND, OP_OR`**
* Stack: `..., a, b -> ..., 0 or 1`
* Does: `int(a) && int(b)` etc. Pointer operands raise `TypeError` rather than being coerced to integers.

**`OP_NEG`**
* Stack: `..., a -> ..., -a`
* Does: if `VAL_INT` then `-i`, if `VAL_FLOAT` then `-f`, else `TypeError: Operand must be a number`.

**`OP_NOT`**
* Stack: `..., a -> ..., !a`
* Does: logical not for `VAL_INT`/`VAL_FLOAT`, else `TypeError` (including pointers).

## Control Flow

**`OP_JUMP`**
* Operands: 16b signed offset
* Does: `ip += offset`.

**`OP_JUMP_IF_FALSE`**
* Stack: `..., cond -> ...` (pops)
* Operands: 16b offset
* Does: `if (!isTruthy(POP())) ip += offset; freeValue(cond)`.

**`OP_FOR_PREP`**
* Stack: `..., iterable -> ..., iterable, length, index`
* Does: expects `iterable` is `OBJ_LIST` or `OBJ_STRING`, pushes the object back, then `VAL_INT(len)` and `VAL_INT(0)`. Other types, including pointers, raise `TypeError: Object is not iterable`.

**`OP_FOR_ITER`**
* Stack: `..., iterable, length, index -> ..., iterable, length, index, item` or `...,  (cleaned)`
* Operands: 16b exit offset
* Does: if `index < length` pushes `item` (`list->objects[index]`, with numbers unboxed, or a cached static one-byte string from `getCharString` for strings) and bumps `index`, else pops `index,length,iterable` (freeing iterable) and jumps.

**`OP_TRY_PUSH`**
* Operands: 16b offset to catch
* Does: pushes `TryFrame{ip+offset, frameTop, stackTop}` onto `tryStack` (max `VM_TRY_STACK_MAX` 256). If the try stack is full, raises `RuntimeError: Try stack overflow.`.

**`OP_TRY_POP`**
* Does: pops `tryStack` if any.

**`OP_BREAK` / `OP_CONTINUE`**
* Returned by `vmRun` as `BREAK`/`CONTINUE` objects and handled at compile time as jumps. At runtime they just return.

## Functions, Classes, and Properties

**`OP_CALL`**
* Stack: `..., callee, arg1..argN -> ..., result`
* Operands: 8b `N`
* Does: pops `callee`. If `OBJ_FUNCTION` checks `N==paramCount`, lazy compiles `func->body` if `chunk==NULL`, checks `frameTop`, `localsTop`, and operand stack headroom, saves state, builds a new `CallFrame` with `variables` or `instance->fields`, copies args, zeroes remaining locals to `VAL_UNDEF`, bumps `frameTop`/`localsTop`, and dispatches. If `OBJ_NATIVE_FUNCTION` checks `isVariadic` vs `requiredArgCount`, boxes `Value` args to `Object**` (small buffer `16` or `malloc`), calls `nf->function`, frees all boxed argument references except one when the result is an argument returned unchanged (identity return), and handles `OBJ_ERROR`. If `OBJ_CLASS` frees the arguments, creates an `Instance` via `initInstance`, checks operand stack headroom, `frameTop`, and `localsTop`, and runs its chunk. Any other callee type, including `OBJ_POINTER`, raises `TypeError: Object is not callable.`

**`OP_RETURN`**
* Stack: `..., result -> ...` (to caller)
* Does: pops `result`, unwinds one `CallFrame`, frees its locals, restores `localsTop` and `tryStackTop`, handles `instance` vs `variables`, frees `ownsChunk`, pushes `result` to caller or returns `valueToObject(result)`.

**`OP_PROPERTY_ACCESS`**
* Stack: `..., instance -> ..., value`
* Operands: 24b name index
* Does: expects `OBJ_INSTANCE`, `getTableLocal(fields,name)`, pushes copy, frees instance. Other types (including pointers) raise `TypeError: Only instances have properties.`

**`OP_PROPERTY_SET`**
* Stack: `..., instance, value -> ..., value`
* Operands: 24b name index
* Does: expects `OBJ_INSTANCE`, `setTableLocal(fields,name,value)`, pushes `value`, frees instance. Other types (including pointers) raise `TypeError: Only instances have properties.`

## Collections

**`OP_BUILD_LIST`**
* Stack: `..., v1..vN -> ..., list`
* Operands: 24b `N`
* Does: allocates an item array (`smallBuf[64]` or `malloc`), `valueToObject`s each `PEEK`, pops `N`, and `initList`s. Allocation failures clean up partial items and raise `RuntimeError: Out of memory.`. The compiler rejects list literals larger than the 24-bit count field.

**`OP_INDEX_GET`**
* Stack: `..., target, index -> ..., value`
* Does: expects `index` is `VAL_INT` (otherwise `IndexError`) and target is `String` or `List` (otherwise `TypeError`, including pointers). For a string pushes a cached static one-char string from `getCharString`; for a list pushes unboxed number values or `copyValue` of `objects[i]`. Out of range raises `IndexError`.

**`OP_INDEX_SET`**
* Stack: `..., target, index, value -> ..., target`
* Does: expects `index` is `VAL_INT` (otherwise `TypeError`) and target is `List` or `String` (otherwise `TypeError`, including pointers). For a `List`, validates bounds (`IndexError`), `valueToObject`s the value, frees the old element, stores the new one, and pushes the original target. For a `String`, requires a one-char string value and an in-range index (`IndexError`); if the target is a buffer or a unique non-static string it writes in place and pushes the target, otherwise it clones the string copy-on-write and pushes the clone. `compileIndexAssign` stores the pushed target back into a direct variable target, then pops it and loads `1` so an index assignment expression still evaluates to `1`.

## Imports and Halt

**`OP_IMPORT`**
* Operands: 24b path index
* Does: first scans `stdlibModules` for a native name and `init`s it. Otherwise `resolveImportPath` from `frame->filename`, `readFile`, `initLexer`, `parseProgram`, `compileAST`, checks operand stack headroom and `frameTop`, builds a new `CallFrame` with `ownsChunk=true` and the same `vars`, and dispatches.

**`OP_DECLARE_VAR` vs `OP_STORE_VAR`:** `DECLARE` is the first `VAR` or `CONSTVAL`/`CONSTREF` for that name, `STORE` is a later plain assignment.

**`OP_HALT`**
* Does: pops result if any else `0`, unwinds one frame if `frameTop > exitFrameTop` (handling instance vs variables and `ownsChunk`), pushes result and dispatches, otherwise `return valueToObject(result)` and exits `vmRun`.

All jumps are patched by `emitJump`/`patchJump`/`emitLoop` at compile time, so offsets are already correct when the VM sees them.

