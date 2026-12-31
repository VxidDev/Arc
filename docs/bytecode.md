# Bytecode Reference - What the VM Runs

Bytecode is defined in `include/compiler.h` as `OpCode` and implemented in `src/vm.c` as a computed goto table. A `Chunk` holds `code` bytes, a `constants` pool, a predecoded `constValues` array, a `positions` map for errors, and compiler-computed `maxLocals`/`maxStack`/`maxStackBytes`. Operands that refer to constants use a 24 bit index `(b1<<16)|(b2<<8)|b3`; 16 bit signed jump offsets are little-endian (low byte first). Before executing a chunk, the VM checks that the remaining operand stack can hold its `maxStackBytes` and raises `RuntimeError: VM stack overflow.` otherwise; opcodes may therefore `PUSH` without an individual bounds check.

## How to Read This

* **Stack:** what the opcode pops and pushes. `...` is the rest of the stack.
* **Operands:** bytes that follow the opcode.
* **Notes:** what it does and what errors it can raise.

## Data Movement

**`OP_LOAD_CONST`**
* Stack: `... -> ..., value`
* Operands: 24b const index
* Does: `PUSH(constValues[idx])`. Numeric and `NULL` constants are already unboxed into `Value`s by the compiler; other constants are pushed as object references. Constants are `isStatic` and owned by the chunk.

**`OP_LOAD_IMM8`**
* Stack: `... -> ..., value`
* Operands: 8b signed immediate
* Does: `PUSH(VAL_INT((int8_t)imm))`. Used for small integer literals in `[-128, 127]` without a constant-pool entry.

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
* Does: `val = locals[slot]` from the current frame's local base; if `IS_UNDEF` raises `NameError: Variable used before assignment`. Pushes a copy (objects are copied unless `isStatic`).

**`OP_STORE_LOCAL`**
* Stack: `..., value -> ..., value` (peeks)
* Operands: 8b slot
* Does: unboxes `int`/`float` from `Object*` if needed, `freeValue(old)`, `locals[slot] = copyValue(peek)`.

**`OP_POP`**
* Stack: `..., value -> ...`
* Does: `freeValue(POP())`.

## Arithmetic and Logic

All of these pop `a` and `b` (or `a` for unary) and push the result. The fast path checks `IS_INT` on both sides first, otherwise `doArith` handles mixed types.

**`OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_POW`**
* Stack: `..., a, b -> ..., result`
* Does: `a + b` etc. `OP_DIV` checks `b==0` and raises `ValueError: Division by zero`. `OP_POW` uses `pow(double,double)`. String `+` concatenates via `addString`; string `* int` repeats via `mulString`. Both guard length arithmetic and raise `ValueError` (`String concatenation produced a string that is too large.` / `String repetition produced a string that is too large.`) on overflow or allocation failure. Pointer operands raise `TypeError` for every arithmetic operator.

**`OP_ADD_LOCAL_CONST, OP_SUB_LOCAL_CONST`**
* Stack: `... -> ..., result`
* Operands: 8b slot + 8b signed immediate
* Does: reads the local in `slot` (raising `NameError: Variable used before assignment.` if `UNDEF`), then performs `local + imm` or `local - imm`. The integer fast path avoids boxing and stack operands; non-integers fall back to `doArith` with a copied local and `VAL_INT(imm)`. Always pushes the result.

**`OP_ADD_RETURN, OP_SUB_RETURN, OP_MUL_RETURN, OP_DIV_RETURN`** (and **`..._FAST`** variants)
* Stack: `..., a, b -> ..., result` (result remains on the stack as the function return value)
* Does: performs the named binary operation like the matching `OP_*` and immediately returns from the current function through the shared return path, avoiding a separate `OP_RETURN`. The `_FAST` variants are emitted only when the function's final `maxLocals == 1` and it has no `TRY`; they use the fast return path that skips flags/table/try cleanup. On an error, the two operands are popped before `HANDLE_ERROR` unwinds.

**`OP_EQ, OP_NE, OP_LT, OP_GT, OP_LTE, OP_GTE`**
* Stack: `..., a, b -> ..., 0 or 1`
* Does: numeric compare, null compare (a null `Pointer` equals `null`), pointer address equality for `EQ`/`NE`, or string compare with `len` check then `memcmp`. Pointer ordering (`<`, `>`, `<=`, `>=`) raises `TypeError`. `EQ`/`NE` on lists, instances and other objects compares identity: a value equals itself and nothing else. Ordering strings raises `TypeError`.

**`OP_AND, OP_OR`**
* Stack: `..., a, b -> ..., 0 or 1`
* Does: `a != 0 && b != 0` etc. The compiler no longer emits these; see `OP_LOGIC_JUMP_IF_FALSE`.

**`OP_NEG`**
* Stack: `..., a -> ..., -a`
* Does: if `VAL_INT` then `-i`, if `VAL_FLOAT` then `-f`, else `TypeError: Operand must be a number`.

**`OP_NOT`**
* Stack: `..., a -> ..., !a`
* Does: evaluates `!isTruthy(a)`, frees `a`, and pushes `VAL_INT(0 or 1)` (works on numbers, `null`, strings, lists, pointers, and other values).

## Control Flow

**`OP_JUMP`**
* Operands: 16b signed offset (little-endian)
* Does: `ip += offset`.

**`OP_JUMP_IF_FALSE`**
* Stack: `..., cond -> ...` (pops)
* Operands: 16b signed offset (little-endian)
* Does: `if (!isTruthy(POP())) ip += offset; freeValue(cond)`.

**`OP_LOGIC_JUMP_IF_FALSE`**
* Stack and operands: like `OP_JUMP_IF_FALSE`
* Does: the same for an operand of `AND` or `OR`, except that a pointer raises `TypeError`.

**`OP_JUMP_IF_LOCAL_LT_CONST, _GT_, _LTE_, _GTE_, _EQ_, _NE_`**
* Stack: no stack change
* Operands: 8b slot + 8b signed immediate + 16b signed offset
* Does: reads the local in `slot` (raising `NameError` if `UNDEF`), compares the local against `imm` using the named operator, and adds `offset` to `ip` when the comparison is false. The integer fast path compares in place; other types fall back to `doArith` and `isTruthy` before freeing the temporary result. Used by the compiler to fuse simple loop/`if` conditions into one instruction.

**`OP_JUMP_IF_LOCAL0_LT_CONST, _GT_, _LTE_, _GTE_, _EQ_, _NE_`**
* Stack: no stack change
* Operands: 8b signed immediate + 16b signed offset
* Does: same as the slot variants with local slot 0 implicit, saving the slot operand byte. `OP_JUMP_IF_LOCAL0_LTE_CONST` is also recognized as a fast entry point for the single-local recursive function shape. Statement-position `IF` compilation discards branch results directly (no implicit `0`/`POP` pair), so the branch bodies simply leave the stack balanced.

**`OP_FOR_PREP`**
* Stack: `..., iterable -> ..., iterable, length, index`
* Does: expects `iterable` is `OBJ_LIST` or `OBJ_STRING`, pushes the object back, then `VAL_INT(len)` and `VAL_INT(0)`. Other types, including pointers, raise `TypeError: Object is not iterable`.

**`OP_FOR_ITER`**
* Stack: `..., iterable, length, index -> ..., iterable, length, index, item` or `...,  (cleaned)`
* Operands: 16b exit offset (little-endian)
* Does: if `index < length` pushes `item` (`list->objects[index]`, with numbers unboxed, or a cached static one-byte string from `getCharString` for strings) and bumps `index`, else pops `index,length,iterable` (freeing iterable) and jumps.

**`OP_TRY_PUSH`**
* Operands: 16b offset to catch (little-endian)
* Does: pushes `TryFrame{ip+offset, frameTop, stackTop}` onto `tryStack` (max `VM_TRY_STACK_MAX` 256). If the try stack is full, raises `RuntimeError: Try stack overflow.`.

**`OP_TRY_POP`**
* Does: pops `tryStack` if any.

**`OP_BREAK` / `OP_CONTINUE`**
* Returned by `vmRun` as `BREAK`/`CONTINUE` objects and handled at compile time as jumps. At runtime they just return.

## Functions, Classes, and Properties

**`OP_CALL`**
* Stack: `..., callee, arg1..argN -> ..., result`
* Operands: 8b `N`
* Does: pops `callee`. If `OBJ_FUNCTION` checks `N==paramCount`, lazy compiles `func->body` if `chunk==NULL`, checks `frameTop`, `nextLocals` against `VM_LOCALS_MAX`, and operand stack headroom, saves state, builds a new `CallFrame` with `locals` pointing at the caller's bump offset and `flags=0`, copies args, fills remaining locals with `VAL_UNDEF`, bumps `frameTop`, and dispatches. If `OBJ_NATIVE_FUNCTION` checks `isVariadic` vs `requiredArgCount`, boxes `Value` args to `Object**` (small buffer `16` or `malloc`), calls `nf->function`, frees all boxed argument references except one when the result is an argument returned unchanged (identity return), and handles `OBJ_ERROR`. If `OBJ_CLASS` frees the arguments, creates an `Instance` via `initInstance`, checks operand stack headroom, `frameTop`, and locals capacity, sets `flags=FRAME_OWNS_INSTANCE`, and runs its chunk. Any other callee type, including `OBJ_POINTER`, raises `TypeError: Object is not callable.`

**`OP_CALL_SELF`**
* Stack: `..., arg1..argN -> ..., result`
* Operands: 8b `N`
* Does: direct self-recursive call emitted when a function calls itself by its own name and no local shadows that name. The callee is loaded from the current chunk's `selfFunc` pointer instead of being pushed on the stack as a constant. Applies the same function-call checks, frame setup, frame/local/stack headroom checks, and argument-count error as `OP_CALL`'s `OBJ_FUNCTION` path.

**`OP_CALL_SELF_ADD_LOCAL_CONST, OP_CALL_SELF_SUB_LOCAL_CONST, OP_CALL_SELF_ADD_LOCAL0_CONST, OP_CALL_SELF_SUB_LOCAL0_CONST`**
* Stack: `... -> ..., result` (no callee or argument values are pushed)
* Operands: generic slot forms: 8b slot + 8b signed immediate; slot-0 forms: only the 8b signed immediate (slot 0 implicit)
* Does: one-argument self-recursive call specialized when the compiler sees `self(local + imm)` or `self(local - imm)`. Computes the argument from the local and immediate (falling back to `doArith` for non-integers and raising the usual undefined-variable error if needed), applies normal self-call frame checks, copies the argument into the callee's local 0, bumps `frameTop`, and enters the callee chunk. The argument count is one and is validated at compile time only when the function has one parameter; other cases use `OP_CALL_SELF`.

**`OP_CALL_SELF_ADD_LOCAL0_CONST_FAST, OP_CALL_SELF_SUB_LOCAL0_CONST_FAST`**
* Operands: 8b signed immediate (slot 0 implicit)
* Does: single-local-function variant of the two slot-0 self-call opcodes, selected after compilation when the function's final `maxLocals == 1`. The hot integer path copies the 32-byte `FrameMeta` frame prefix with one `memcpy` (inheriting the function frame's zero flags), writes the single local, and directly dispatches the next frame's first `OP_JUMP_IF_LOCAL0_LTE_CONST` when present; overflow/non-integer cases use the safe fallback paths.

**`OP_RETURN`**
* Stack: `..., result -> ..., result` (in caller)
* Does: returns the top of stack to the caller without copying it: pops the frame (frees `localCount` locals via the frame's `locals` pointer, frees owned tables/chunks/instances according to `flags`, unwinds try entries above the caller, and reloads the caller's `frame`/`ip`), dispatching in the caller with `result` still on the stack. If `frame < exitFrame` (no caller within this VM run), pops `result` and returns `valueToObject(result)`.

**`OP_RETURN_LOCAL` / `OP_RETURN_LOCAL0`**
* Stack: `... -> ..., value` (in caller)
* Operands: `OP_RETURN_LOCAL` has an 8b slot; `OP_RETURN_LOCAL0` uses slot 0 implicit
* Does: pushes a copy of the selected local (same undefined/copy semantics as `OP_LOAD_LOCAL`) and returns through `OP_RETURN`'s frame teardown without a separate `OP_LOAD_LOCAL`+`OP_RETURN` pair.

**`OP_RETURN_LOCAL0_FAST`**
* Stack: `... -> ..., value` (in caller)
* Does: single-local, no-try variant of `OP_RETURN_LOCAL0`; uses the fast return path that frees local 0 and skips flags/table/try bookkeeping, then directly dispatches the hot caller continuations when possible.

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
* Does: first scans `stdlibModules` for a native name and `init`s it on `frame->variables`. Otherwise `resolveImportPath` from `frame->filename`, `readFile`, `initLexer`, `parseProgram`, `compileAST`, checks operand stack headroom, `frameTop`, and locals capacity, builds a new `CallFrame` whose `locals` starts after the caller's locals and whose `flags` include `FRAME_OWNS_CHUNK`, updates `vm->filename`, and dispatches. Returning or halting restores the caller's `vm->filename`.

**`OP_DECLARE_VAR` vs `OP_STORE_VAR`:** `DECLARE` is the first `VAR` or `CONSTVAL`/`CONSTREF` for that name, `STORE` is a later plain assignment.

**`OP_HALT`**
* Does: pops result if any else `0`, unwinds one frame if `frame >= exitFrame` (freeing locals via `locals`, handling owned instances/chunks/tables and clearing `flags`, unwinding try entries above the caller, and restoring `vm->filename` for owned chunks), pushes result and dispatches, otherwise `return valueToObject(result)` and exits `vmRun`.

All jumps are patched by `emitJump`/`patchJump`/`emitLoop` at compile time (little-endian 16-bit offsets), so offsets are already correct when the VM sees them.

