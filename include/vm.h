#ifndef VM_H
#define VM_H

#include "compiler.h"
#include "object.h"
#include "symbol-table.h"
#include "error.h"
#include "value.h"

#define VM_STACK_MAX 4096
#define VM_TRY_STACK_MAX 256
#define VM_CALL_STACK_MAX 8192

#define VM_LOCALS_MAX 65536

#define FRAME_OWNS_CHUNK 1u
#define FRAME_OWNS_INSTANCE 2u

/*
 * Prefix of CallFrame shared identically between a function and its
 * self-recursive callees. Keep these fields first and contiguous so
 * self-call fast paths can copy the whole block in one memcpy.
 */
typedef struct FrameMeta {
  Chunk *chunk;
  SymbolTable *variables;
  char *filename;
  int localCount;
  uint32_t flags;
} FrameMeta;

typedef struct CallFrame {
  Chunk *chunk;
  SymbolTable *variables;
  char *filename;
  int localCount;
  uint32_t flags;

  uint8_t *ip;
  Value *locals;
  Object *instance;
  uint32_t currentInstr;
} CallFrame;

typedef struct {
  uint8_t *ip;
  int frameTop;
  int stackTop;
} TryFrame;

typedef struct VM {
  CallFrame frames[VM_CALL_STACK_MAX];
  int frameTop;

  Value stack[VM_STACK_MAX];
  int stackTop;

  Value locals[VM_LOCALS_MAX];

  TryFrame tryStack[VM_TRY_STACK_MAX];
  int tryStackTop;

  Error **err;
  char *filename;
  char *sourcetext;

  bool exitRequested;
  int64_t exitCode;

  CallFrame *exitFrame;
  Value *localsLimit;
  Value *stackEnd;
} VM;

VM *initVM(Chunk *chunk, SymbolTable *variables, Error **err, char *filename, char *sourcetext);
void deinitVM(VM *vm);
Object *vmRun(VM *vm);

#endif
