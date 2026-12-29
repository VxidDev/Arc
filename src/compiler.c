#include "../include/compiler.h"
#include "../include/memarena.h"
#include "../include/node.h"
#include "../include/object.h"
#include "../include/utils.h"
#include "../include/repl/repl.h"
#include "../include/ansi-colors.h"

#include "../include/mempool.h"

#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include <limits.h>

static void compileWarn(Compiler *c, Position start, Position end, const char *msg) {
  if (!c->filename) return;

  unsigned long line = start.line + 1;
  unsigned long col = start.column + 1;

  const char *text = c->sourcetext;
  unsigned long startIdx = start.index;
  size_t textLen = text ? strlen(text) : 0;

  if (startIdx >= textLen) {
    printf("%sWarning:%s %s\nFile %s, line %lu, column %lu\n",
      COLOR(ANSI_BRIGHT_YELLOW_FG), COLOR(ANSI_RESET), msg,
      c->filename, line, col);
    return;
  }

  unsigned long lineStart = startIdx;
  while (lineStart > 0 && text[lineStart - 1] != '\n')
    lineStart--;

  unsigned long lineEnd = startIdx;
  while (text[lineEnd] && text[lineEnd] != '\n')
    lineEnd++;

  unsigned long lineLen = lineEnd - lineStart;

  printf("%sWarning:%s %s\nFile %s, line %lu, column %lu\n\n%.*s\n",
    COLOR(ANSI_BRIGHT_YELLOW_FG), COLOR(ANSI_RESET), msg,
    c->filename, line, col,
    (int)lineLen, text + lineStart);

  unsigned long startCol = start.column;
  unsigned long endCol = end.column;
  if (endCol < startCol) endCol = startCol;

  printf("%*s", (int)startCol + 1, "");
  for (unsigned long i = startCol; i <= endCol; i++)
    printf("^");
  printf("\n");
}

static void chunkAddPosEntry(Chunk *chunk, uint32_t offset, Position start, Position end) {
  if (chunk->posCount > 0 && chunk->positions[chunk->posCount - 1].offset == offset) {
    chunk->positions[chunk->posCount - 1].start = start;
    chunk->positions[chunk->posCount - 1].end = end;
    return;
  }

  if (chunk->posCount >= chunk->posCapacity) {
    size_t oldCap = chunk->posCapacity;
    size_t newCap = oldCap == 0 ? 64 : oldCap * 2;
    if (newCap < oldCap) return;

    PosEntry *grown = arenaRealloc(objectArena, chunk->positions, oldCap * sizeof(PosEntry), newCap * sizeof(PosEntry));
    if (!grown) return;

    chunk->positions = grown;
    chunk->posCapacity = newCap;
  }

  chunk->positions[chunk->posCount++] = (PosEntry){
    .offset = offset, .start = start, .end = end
  };
}

static inline void setPos(Compiler *c, Position start, Position end) {
  c->posStart = start;
  c->posEnd = end;
  c->posDirty = true;
}

static inline void setPosFromNode(Compiler *c, ASTNode *node) {
  Position s = getNodeStart(node);
  Position e = getNodeEnd(node);
  setPos(c, s, e);
}

static void compileErrorAt(Compiler *c, Position start, Position end, const char *msg) {
  if (c->err && !*c->err)
    *c->err = initRuntimeError(start, end, c->filename, (char*)msg, c->sourcetext);
}

static void compileError(Compiler *c, ASTNode *node, const char *msg) {
  compileErrorAt(c, getNodeStart(node), getNodeEnd(node), msg);
}

static bool internTableResize(InternTable *t, size_t oldCap, size_t newCap) {
  if (_DEBUG) printf("[debug] Resizing intern table.\n");

  InternEntry *newEntries = arenaAlloc(objectArena, newCap * sizeof(InternEntry));
  if (!newEntries) return false;

  memset(newEntries, 0, newCap * sizeof(InternEntry));

  for (size_t i = 0; i < oldCap; i++) {
    if (!t->entries[i].used) continue;

    size_t slot = hashStr(t->entries[i].str, t->entries[i].len) & (newCap - 1);
    while (newEntries[slot].used)
      slot = (slot + 1) & (newCap - 1);

    newEntries[slot] = t->entries[i];
  }

  t->entries = newEntries;
  t->cap = newCap;

  return true;
}

static uint32_t internString(Compiler *c, char *str, size_t len) {
  if (!c->intern.entries) {
    size_t cap = INTERN_TABLE_INIT_CAP;
    c->intern.entries = arenaAlloc(objectArena, cap * sizeof(InternEntry));
    if (!c->intern.entries) goto oom;

    memset(c->intern.entries, 0, cap * sizeof(InternEntry));

    c->intern.cap = cap;
    c->intern.count = 0;
  }

  uint32_t hash = hashStr(str, len);
  size_t slot = hash & (c->intern.cap - 1);

  while (c->intern.entries[slot].used) {
    InternEntry *e = &c->intern.entries[slot];

    if (e->len == len && memcmp(e->str, str, len) == 0)
      return e->constIdx;  /* cache hit */

    slot = (slot + 1) & (c->intern.cap - 1);
  }

  if (c->chunk->constCount >= 0xFFFFFF) {
    if (c->err && !*c->err)
      *c->err = initRuntimeError(
        (Position){0,0,0}, (Position){0,0,0},
        c->filename,
        "Too many constants in chunk.",
        c->sourcetext);

    return 0;
  }

  char* interned = internIdentifier(str, len);
  Object *obj = (Object *)initStringConst(interned, len);

  if (!obj) goto oom;

  int raw = chunkAddConst(c->chunk, obj);
  if (raw < 0) goto oom;

  uint32_t idx = (uint32_t)raw;

  if (c->intern.count * 4 >= c->intern.cap * 3) {
    if (!internTableResize(&c->intern, c->intern.cap, c->intern.cap * 2)) goto oom;

    /* Recompute slot in the new table. */
    slot = hash & (c->intern.cap - 1);

    while (c->intern.entries[slot].used)
      slot = (slot + 1) & (c->intern.cap - 1);
  }

  c->intern.entries[slot] = (InternEntry){
    .str = ((String *)obj)->value,   /* interned pointer */
    .len = len,
    .constIdx = idx,
    .used = true,
  };

  c->intern.count++;

  return idx;

oom:
  if (c->err && !*c->err)
    *c->err = initRuntimeError(
    (Position){0,0,0}, (Position){0,0,0},
    c->filename, "Out of memory.", c->sourcetext);
  return 0;
}

#define CHUNK_INIT_CAP 256 // TODO: add flag for this 
#define CONST_INIT_CAP 64 // TODO: add flag for this 

Chunk *initChunk(void) {
  Chunk *chunk = arenaNew(objectArena, Chunk);
  if (!chunk) return NULL;

  chunk->code = arenaAlloc(objectArena, CHUNK_INIT_CAP * sizeof(uint8_t));
  if (!chunk->code) return NULL;
  
  chunk->count = 0; 
  chunk->capacity = CHUNK_INIT_CAP;

  chunk->constants = arenaAlloc(objectArena, CONST_INIT_CAP * sizeof(Object *));
  if (!chunk->constants) return NULL;

  chunk->constValues = arenaAlloc(objectArena, CONST_INIT_CAP * sizeof(Value));
  if (!chunk->constValues) return NULL;

  chunk->constCount = 0; 
  chunk->constCapacity = CONST_INIT_CAP;

  chunk->positions = NULL;
  chunk->posCount = 0;
  chunk->posCapacity = 0;
  chunk->filename = NULL;
  chunk->sourcetext = NULL;
  chunk->selfFunc = NULL;

  chunk->maxLocals = 0;
  chunk->maxStack = 0;
  chunk->maxStackBytes = 0;

  return chunk;
}

void chunkWrite(Chunk *chunk, uint8_t byte) {
  if (!chunk) return;

  if (chunk->count >= chunk->capacity) {
    size_t oldCap = chunk->capacity;
    size_t newCap = oldCap * 2;
    if (newCap < oldCap) return;
    uint8_t *grown = arenaRealloc(objectArena, chunk->code, oldCap * sizeof(uint8_t), newCap * sizeof(uint8_t));
    if (!grown) return;

    chunk->code = grown;
    chunk->capacity = newCap;
  }

  chunk->code[chunk->count++] = byte;
}

int chunkAddConst(Chunk *chunk, Object *obj) {
  if (!chunk || !obj) return -1;
  
  obj->isStatic = true;

  if (chunk->constCount >= chunk->constCapacity) {
    size_t oldCap = chunk->constCapacity;
    size_t newCap = oldCap * 2;
    if (newCap < oldCap) return -1;

    Object **grown = arenaRealloc(objectArena, chunk->constants, oldCap * sizeof(Object *), newCap * sizeof(Object *));
    if (!grown) return -1;

    Value *grownValues = arenaRealloc(objectArena, chunk->constValues, oldCap * sizeof(Value), newCap * sizeof(Value));
    if (!grownValues) return -1;

    chunk->constants = grown;
    chunk->constValues = grownValues;
    chunk->constCapacity = newCap;
  }

  int idx = (int)chunk->constCount;
  chunk->constants[chunk->constCount] = obj;

  Value value;
  if (obj->type == OBJ_NULL) value = VAL_NULL();
  else if (obj->type == OBJ_NUMBER_INT) value = VAL_INT(((Number *)obj)->as.i);
  else if (obj->type == OBJ_NUMBER_FLOAT) value = VAL_FLOAT(((Number *)obj)->as.f);
  else value = VAL_OBJ(obj);

  chunk->constValues[chunk->constCount++] = value;

  return idx;
}

void freeChunk(Chunk *chunk) {
  if (!chunk || chunk->freed) return;
  chunk->freed = true;

  for (size_t i = 0; i < chunk->constCount; i++) {
    Object *obj = chunk->constants[i];
    if (!obj) continue;

    if (obj->type == OBJ_STRING) {
      if (!obj->isStatic) {
        String *s = (String*)obj;
        if (s->ownsValue && s->value) free(s->value);
        poolFree(stringPool, obj);
      }
    } else if (!obj->isStatic) {
      freeObject(obj);
    }
  }

  chunk->count = 0;
  chunk->constCount = 0;
}

static int resolveLocal(Compiler *c, const char *name) {
  for (int i = c->localCount - 1; i >= 0; i--)
    if (strcmp(c->locals[i].name, name) == 0)
      return c->locals[i].slot;

  return -1;
}

static int addLocal(Compiler *c, const char *name, bool isMutable, bool isReference) {
  if (c->localCount >= MAX_LOCALS) return -1;
  Local *l = &c->locals[c->localCount];
  
  l->name = name; 
  l->len = strlen(name);
  l->slot = c->localCount;
  l->isMutable = isMutable;
  l->isReference = isReference;

  c->localCount++;

  if (c->localCount > c->maxLocalCount) {
    c->maxLocalCount = c->localCount;
  }

  return l->slot;
}

/* Long chains such as a + b + c + ... nest one level per operator. */
#define MAX_COMPILE_DEPTH 4096

/* Locals first declared inside a block disappear when the block ends. */
static int beginScope(Compiler *c) {
  return c->localCount;
}

static void endScope(Compiler *c, int savedLocalCount) {
  c->localCount = savedLocalCount;
}

static void compileNode(ASTNode *node, Compiler *c);

static void compileBlock(ASTNode *node, Compiler *c) {
  int scope = beginScope(c);
  compileNode(node, c);
  endScope(c, scope);
}

static void compileProgram(ASTNode *node, Compiler *c); 

static inline void emitByte(Compiler *c, uint8_t byte) {
  if (c->posDirty) {
    chunkAddPosEntry(c->chunk, (uint32_t)c->chunk->count, c->posStart, c->posEnd);
    c->posDirty = false;
  }

  chunkWrite(c->chunk, byte);
}

static inline void emitBytes(Compiler *c, uint8_t a, uint8_t b) {
  emitByte(c, a);
  emitByte(c, b);
}

static inline void emitConstRef(Compiler *c, uint32_t idx) {
  emitByte(c, (idx >> 16) & 0xFF);
  chunkWrite(c->chunk, (idx >> 8) & 0xFF);
  chunkWrite(c->chunk, idx & 0xFF);
}

/*
 * Record offsets of opcodes that can be specialized once the function's
 * final local count and try usage are known. Recording failures simply
 * leave the generic opcode in place.
 */
static void recordFastOp(Compiler *c, size_t offset) {
  if (!c->funcObj || offset > UINT32_MAX) return;

  if (c->fastOpCount >= c->fastOpCap) {
    size_t newCap = c->fastOpCap ? c->fastOpCap * 2 : 32;
    if (newCap < c->fastOpCap) return;

    uint32_t *grown = realloc(c->fastOpOffsets, newCap * sizeof(uint32_t));
    if (!grown) return;

    c->fastOpOffsets = grown;
    c->fastOpCap = newCap;
  }

  c->fastOpOffsets[c->fastOpCount++] = (uint32_t)offset;
}

static inline void emitFastOp(Compiler *c, uint8_t op) {
  if (c->funcObj) recordFastOp(c, c->chunk->count);
  emitByte(c, op);
}

static void freeFastOps(Compiler *c) {
  free(c->fastOpOffsets);
  c->fastOpOffsets = NULL;
  c->fastOpCount = 0;
  c->fastOpCap = 0;
}

static void specializeFunctionChunk(Compiler *c) {
  if (c->maxLocalCount != 1) return;

  for (size_t i = 0; i < c->fastOpCount; i++) {
    size_t offset = c->fastOpOffsets[i];
    if (offset >= c->chunk->count) continue;

    uint8_t op = c->chunk->code[offset];
    uint8_t fast = op;

    switch (op) {
      case OP_CALL_SELF_ADD_LOCAL0_CONST:
        fast = OP_CALL_SELF_ADD_LOCAL0_CONST_FAST;
        break;
      case OP_CALL_SELF_SUB_LOCAL0_CONST:
        fast = OP_CALL_SELF_SUB_LOCAL0_CONST_FAST;
        break;
      case OP_ADD_RETURN:
        if (!c->hasTry) fast = OP_ADD_RETURN_FAST;
        break;
      case OP_SUB_RETURN:
        if (!c->hasTry) fast = OP_SUB_RETURN_FAST;
        break;
      case OP_MUL_RETURN:
        if (!c->hasTry) fast = OP_MUL_RETURN_FAST;
        break;
      case OP_DIV_RETURN:
        if (!c->hasTry) fast = OP_DIV_RETURN_FAST;
        break;
      case OP_RETURN_LOCAL0:
        if (!c->hasTry) fast = OP_RETURN_LOCAL0_FAST;
        break;
      default:
        break;
    }

    c->chunk->code[offset] = fast;
  }
}

static uint32_t addConst(Compiler *c, Object *obj) {
  int idx = chunkAddConst(c->chunk, obj);

  if (idx < 0 || idx > 0xFFFFFF) { // 24-bit cap
    if (c->err && !*c->err)
      *c->err = initRuntimeError((Position){0, 0, 0}, (Position){0, 0, 0}, c->filename, "Too many constants in chunk.", c->sourcetext);

    return 0;
  }

  return (uint32_t)idx;
}

static int emitJump(Compiler *c, uint8_t op) {
  emitByte(c, op);
  emitByte(c, 0xFF);
  emitByte(c, 0xFF);

  return (int)c->chunk->count - 2;
}

static void patchJump(Compiler *c, int offset) {
  int jump = (int)c->chunk->count - offset - 2;

  if (jump < INT16_MIN || jump > INT16_MAX) {
    compileErrorAt(c, c->posStart, c->posEnd, "Jump offset is too large.");
    jump = 0;
  }

  c->chunk->code[offset] = jump & 0xFF;
  c->chunk->code[offset + 1] = (jump >> 8) & 0xFF;
}

static void emitLoop(Compiler *c, int loopStart) {
  emitByte(c, OP_JUMP);

  int jumpBytesPos = (int)c->chunk->count;

  emitByte(c, 0xFF);
  emitByte(c, 0xFF);

  int offset = loopStart - (int)c->chunk->count;

  if (offset < INT16_MIN || offset > INT16_MAX) {
    compileErrorAt(c, c->posStart, c->posEnd, "Loop body is too large.");
    offset = 0;
  }

  c->chunk->code[jumpBytesPos] = offset & 0xFF;
  c->chunk->code[jumpBytesPos + 1] = (offset >> 8) & 0xFF;
}

static inline int readChunkShort(const uint8_t *code, size_t offset) {
  return (int16_t)(((uint16_t)code[offset + 1] << 8) | code[offset]);
}

static void enqueueChunkDepth(size_t pc, int depthValue, int *depth, int *queue,
                              uint8_t *queued, size_t n, size_t head,
                              size_t *queuedCount) {
  if (depthValue <= depth[pc]) return;

  depth[pc] = depthValue;

  if (!queued[pc]) {
    queue[(head + *queuedCount) % n] = (int)pc;
    (*queuedCount)++;
    queued[pc] = 1;
  }
}

/*
 * Compute the maximum operand stack depth of a chunk before execution.
 * The VM checks this once on chunk/frame entry instead of on every
 * dispatched instruction. Invalid or unanalyzable chunks fail closed.
 */
static void computeChunkMaxStack(Chunk *chunk) {
  if (!chunk) return;

  chunk->maxStack = 0;
  chunk->maxStackBytes = 0;

  size_t n = chunk->count;
  if (n == 0) return;

  int *depth = malloc(n * sizeof(int));
  int *queue = malloc(n * sizeof(int));
  uint8_t *queued = calloc(n, sizeof(uint8_t));

  if (!depth || !queue || !queued) {
    free(depth);
    free(queue);
    free(queued);
    chunk->maxStack = INT_MAX;
    chunk->maxStackBytes = (size_t)-1;
    return;
  }

  for (size_t i = 0; i < n; i++)
    depth[i] = -1;

  size_t head = 0;
  size_t queuedCount = 0;

  depth[0] = 0;
  queue[queuedCount++] = 0;
  queued[0] = 1;

  int maxStack = 0;
  bool valid = true;

  while (queuedCount > 0 && valid) {
    size_t pc = (size_t)queue[head];
    head = (head + 1) % n;
    queuedCount--;
    queued[pc] = 0;

    int d = depth[pc];
    if (d > maxStack) maxStack = d;

    uint8_t op = chunk->code[pc];
    size_t operand = pc + 1;
    size_t next = operand;
    bool hasFall = false;
    bool hasJump = false;
    int delta = 0;
    int jumpDelta = 0;
    size_t target = 0;

    switch (op) {
      case OP_LOAD_CONST:
      case OP_LOAD_VAR:
      case OP_IMPORT:
        next += 3;
        delta = 1;
        hasFall = true;
        break;

      case OP_LOAD_IMM8:
        next += 1;
        delta = 1;
        hasFall = true;
        break;

      case OP_ADD_LOCAL_CONST:
      case OP_SUB_LOCAL_CONST:
        next += 2;
        delta = 1;
        hasFall = true;
        break;

      case OP_LOAD_LOCAL:
        next += 1;
        delta = 1;
        hasFall = true;
        break;

      case OP_STORE_VAR:
        next += 3;
        hasFall = true;
        break;

      case OP_STORE_LOCAL:
        next += 1;
        hasFall = true;
        break;

      case OP_RETURN_LOCAL:
        if (operand + 1 > n) { valid = false; break; }
        if (d + 1 > maxStack) maxStack = d + 1;
        break;

      case OP_RETURN_LOCAL0:
      case OP_RETURN_LOCAL0_FAST:
        if (d + 1 > maxStack) maxStack = d + 1;
        break;

      case OP_ADD_RETURN:
      case OP_SUB_RETURN:
      case OP_MUL_RETURN:
      case OP_DIV_RETURN:
      case OP_ADD_RETURN_FAST:
      case OP_SUB_RETURN_FAST:
      case OP_MUL_RETURN_FAST:
      case OP_DIV_RETURN_FAST:
        if (d < 2) { valid = false; break; }
        break;

      case OP_CALL_SELF_ADD_LOCAL_CONST:
      case OP_CALL_SELF_SUB_LOCAL_CONST:
        if (operand + 2 > n) { valid = false; break; }
        next += 2;
        delta = 1;
        hasFall = true;
        break;

      case OP_CALL_SELF_ADD_LOCAL0_CONST:
      case OP_CALL_SELF_SUB_LOCAL0_CONST:
      case OP_CALL_SELF_ADD_LOCAL0_CONST_FAST:
      case OP_CALL_SELF_SUB_LOCAL0_CONST_FAST:
        if (operand + 1 > n) { valid = false; break; }
        next += 1;
        delta = 1;
        hasFall = true;
        break;

      case OP_ADD:
      case OP_SUB:
      case OP_MUL:
      case OP_DIV:
      case OP_POW:
      case OP_EQ:
      case OP_NE:
      case OP_LT:
      case OP_GT:
      case OP_LTE:
      case OP_GTE:
      case OP_AND:
      case OP_OR:
      case OP_INDEX_GET:
        delta = -1;
        hasFall = true;
        break;

      case OP_INDEX_SET:
        delta = -2;
        hasFall = true;
        break;

      case OP_NEG:
      case OP_NOT:
      case OP_TRY_POP:
        hasFall = true;
        break;

      case OP_PROPERTY_ACCESS:
        next += 3;
        hasFall = true;
        break;

      case OP_POP:
        delta = -1;
        hasFall = true;
        break;

      case OP_JUMP: {
        if (operand + 2 > n) { valid = false; break; }
        next += 2;
        int64_t tgt = (int64_t)next + readChunkShort(chunk->code, operand);
        if (tgt < 0 || (size_t)tgt > n) { valid = false; break; }
        target = (size_t)tgt;
        hasJump = true;
        break;
      }

      case OP_JUMP_IF_FALSE:
      case OP_LOGIC_JUMP_IF_FALSE: {
        if (operand + 2 > n) { valid = false; break; }
        next += 2;
        int64_t tgt = (int64_t)next + readChunkShort(chunk->code, operand);
        if (tgt < 0 || (size_t)tgt > n) { valid = false; break; }
        target = (size_t)tgt;
        delta = -1;
        jumpDelta = -1;
        hasFall = true;
        hasJump = true;
        break;
      }

      case OP_JUMP_IF_LOCAL_LT_CONST:
      case OP_JUMP_IF_LOCAL_GT_CONST:
      case OP_JUMP_IF_LOCAL_LTE_CONST:
      case OP_JUMP_IF_LOCAL_GTE_CONST:
      case OP_JUMP_IF_LOCAL_EQ_CONST:
      case OP_JUMP_IF_LOCAL_NE_CONST: {
        if (operand + 4 > n) { valid = false; break; }
        next += 4;
        int64_t tgt = (int64_t)next + readChunkShort(chunk->code, operand + 2);
        if (tgt < 0 || (size_t)tgt > n) { valid = false; break; }
        target = (size_t)tgt;
        hasFall = true;
        hasJump = true;
        break;
      }

      case OP_JUMP_IF_LOCAL0_LT_CONST:
      case OP_JUMP_IF_LOCAL0_GT_CONST:
      case OP_JUMP_IF_LOCAL0_LTE_CONST:
      case OP_JUMP_IF_LOCAL0_GTE_CONST:
      case OP_JUMP_IF_LOCAL0_EQ_CONST:
      case OP_JUMP_IF_LOCAL0_NE_CONST: {
        if (operand + 3 > n) { valid = false; break; }
        next += 3;
        int64_t tgt = (int64_t)next + readChunkShort(chunk->code, operand + 1);
        if (tgt < 0 || (size_t)tgt > n) { valid = false; break; }
        target = (size_t)tgt;
        hasFall = true;
        hasJump = true;
        break;
      }

      case OP_FOR_ITER: {
        if (operand + 2 > n) { valid = false; break; }
        next += 2;
        int64_t tgt = (int64_t)next + readChunkShort(chunk->code, operand);
        if (tgt < 0 || (size_t)tgt > n) { valid = false; break; }
        target = (size_t)tgt;
        delta = 1;
        jumpDelta = -3;
        hasFall = true;
        hasJump = true;
        break;
      }

      case OP_CALL:
        if (operand + 1 > n) { valid = false; break; }
        next += 1;
        delta = -(int)chunk->code[operand];
        hasFall = true;
        break;

      case OP_CALL_SELF:
        if (operand + 1 > n) { valid = false; break; }
        next += 1;
        delta = 1 - (int)chunk->code[operand];
        hasFall = true;
        break;

      case OP_BUILD_LIST: {
        if (operand + 3 > n) { valid = false; break; }
        uint32_t count = ((uint32_t)chunk->code[operand] << 16) |
                         ((uint32_t)chunk->code[operand + 1] << 8) |
                         (uint32_t)chunk->code[operand + 2];
        next += 3;
        delta = 1 - (int)count;
        hasFall = true;
        break;
      }

      case OP_FOR_PREP:
        delta = 2;
        hasFall = true;
        break;

      case OP_TRY_PUSH: {
        if (operand + 2 > n) { valid = false; break; }
        next += 2;
        int64_t tgt = (int64_t)next + readChunkShort(chunk->code, operand);
        if (tgt < 0 || (size_t)tgt > n) { valid = false; break; }
        target = (size_t)tgt;
        jumpDelta = 1;
        hasFall = true;
        hasJump = true;
        break;
      }

      case OP_PROPERTY_SET:
        next += 3;
        delta = -1;
        hasFall = true;
        break;

      case OP_DECLARE_VAR:
        next += 7;
        hasFall = true;
        break;

      case OP_RETURN:
      case OP_BREAK:
      case OP_CONTINUE:
      case OP_HALT:
        break;

      default:
        valid = false;
        break;
    }

    if (!valid) break;

    if (hasFall) {
      if (next > n) { valid = false; break; }
      int nd = d + delta;
      if (nd < 0) { valid = false; break; }

      if (next < n) {
        enqueueChunkDepth(next, nd, depth, queue, queued, n, head, &queuedCount);
      } else if (nd > maxStack) {
        maxStack = nd;
      }
    }

    if (hasJump) {
      int nd = d + jumpDelta;
      if (nd < 0) { valid = false; break; }

      if (target < n) {
        enqueueChunkDepth(target, nd, depth, queue, queued, n, head, &queuedCount);
      } else if (target == n) {
        if (nd > maxStack) maxStack = nd;
      } else {
        valid = false;
      }
    }
  }

  free(depth);
  free(queue);
  free(queued);

  chunk->maxStack = valid ? maxStack : INT_MAX;
  chunk->maxStackBytes = valid ? (size_t)maxStack * sizeof(Value) : (size_t)-1;
}

static inline uint32_t hashNumKey(bool isFloat, int64_t i, double f) {
  uint64_t x;

  if (isFloat) {
    memcpy(&x, &f, sizeof(x));
  } else {
    x = (uint64_t)i;
  }

  x ^= x >> 33; x *= 0xff51afd7ed558ccdULL;
  x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL;
  x ^= x >> 33;
  return (uint32_t)x ^ (isFloat ? 0x9E3779B9u : 0u);
}

static bool numConstTableResize(NumConstTable *t, size_t oldCap, size_t newCap) {
  NumConstEntry *newEntries = arenaRealloc(objectArena, t->entries, oldCap * sizeof(NumConstEntry), newCap * sizeof(NumConstEntry));
  if (!newEntries) return false;

  memset((char*)newEntries + oldCap * sizeof(NumConstEntry), 0, (newCap - oldCap) * sizeof(NumConstEntry));

  // Rehash old entries into new table
  for (size_t i = 0; i < oldCap; i++) {
    if (!newEntries[i].used) continue;

    NumConstEntry old = newEntries[i];
    newEntries[i].used = 0;
    
    uint32_t h = hashNumKey(old.isFloat, old.key.i, old.key.f);
    size_t slot = h & (newCap - 1);

    while (newEntries[slot].used)
      slot = (slot + 1) & (newCap - 1);

    newEntries[slot] = old;
  }

  t->entries = newEntries;
  t->cap = newCap;
  return true;
}

static uint32_t addNumberConst(Compiler *c, Object *obj) {
  bool isFloat = obj->type == OBJ_NUMBER_FLOAT;
  int64_t ikey = isFloat ? 0 : ((Number*)obj)->as.i;
  double fkey = isFloat ? ((Number*)obj)->as.f : 0;

  if (!c->numConsts.entries) {
    size_t cap = NUM_CONST_TABLE_INIT_CAP;
    c->numConsts.entries = arenaAlloc(objectArena, cap * sizeof(NumConstEntry));
    if (!c->numConsts.entries) { freeObject(obj); return 0; }

    memset(c->numConsts.entries, 0, cap * sizeof(NumConstEntry));
    c->numConsts.cap = cap;
    c->numConsts.count = 0;
  }

  uint32_t hash = hashNumKey(isFloat, ikey, fkey);
  size_t slot = hash & (c->numConsts.cap - 1);

  while (c->numConsts.entries[slot].used) {
    NumConstEntry *e = &c->numConsts.entries[slot];

    bool match = (e->isFloat == isFloat) &&
                 (isFloat ? e->key.f == fkey : e->key.i == ikey);

    if (match) {
      freeObject(obj);
      return e->constIdx;
    }

    slot = (slot + 1) & (c->numConsts.cap - 1);
  }

  uint32_t idx = addConst(c, obj);

  if (c->numConsts.count * 4 >= c->numConsts.cap * 3) {
    if (!numConstTableResize(&c->numConsts, c->numConsts.cap, c->numConsts.cap * 2))
      return idx; // skip caching this entry, dedup just misses it next time

    slot = hash & (c->numConsts.cap - 1);

    while (c->numConsts.entries[slot].used)
      slot = (slot + 1) & (c->numConsts.cap - 1);
  }

  NumConstEntry newEntry = {
    .used = true,
    .isFloat = isFloat,
    .constIdx = idx,
  };

  if (isFloat) 
    newEntry.key.f = fkey;
  else 
    newEntry.key.i = ikey;

  c->numConsts.entries[slot] = newEntry;
  c->numConsts.count++;

  return idx;
}

static void emitLoadInt(Compiler *c, int64_t value) {
  if (value >= INT8_MIN && value <= INT8_MAX) {
    emitBytes(c, OP_LOAD_IMM8, (uint8_t)(int8_t)value);
    return;
  }

  emitByte(c, OP_LOAD_CONST);
  emitConstRef(c, addNumberConst(c, (Object *)initInt(value)));
}

static void compileNumber(ASTNode *node, Compiler *c) {
  NumberNode *num = (NumberNode *)node;
  setPosFromNode(c, node);

  if (num->token.type == TOK_FLOAT) {
    Object *obj = (Object *)initFloat(num->token.val.f);
    emitByte(c, OP_LOAD_CONST);
    emitConstRef(c, addNumberConst(c, obj));
    return;
  }

  emitLoadInt(c, num->token.val.i);
}

static void compileString(ASTNode *node, Compiler *c) {
  StringNode *str = (StringNode *)node;
  setPosFromNode(c, node);

  emitByte(c, OP_LOAD_CONST);
  emitConstRef(c, internString(c, str->token.val.s, str->len));
}

static void compileVarAccess(ASTNode *node, Compiler *c) {
  VarAccessNode *va = (VarAccessNode *)node;

  setPosFromNode(c, node);

  if (c->isFunction) {
    int slot = resolveLocal(c, va->token.val.s);

    if (slot >= 0) {
      emitBytes(c, OP_LOAD_LOCAL, (uint8_t)slot);
      return;
    }

    if (c->funcName && strcmp(va->token.val.s, c->funcName) == 0 && c->funcObj) {
      emitByte(c, OP_LOAD_CONST);
      emitConstRef(c, addConst(c, c->funcObj));
      return;
    }
  }

  emitByte(c, OP_LOAD_VAR);
  emitConstRef(c, internString(c, va->token.val.s, strlen(va->token.val.s)));
}

static void compileVarAssign(ASTNode *node, Compiler *c) {
  VarAssignNode *va = (VarAssignNode *)node;
  
  setPosFromNode(c, va->value);
  compileNode(va->value, c);

  setPosFromNode(c, node);

  if (c->isFunction) {
    if (va->isDeclaration) {
      int existingSlot = resolveLocal(c, va->identifier);
      bool isVisible = existingSlot >= c->doScopeBase;

      if (isVisible && !c->locals[existingSlot].isMutable) {
        if (c->err && !*c->err) {
          char buf[256];
          snprintf(buf, sizeof(buf), "Cannot redeclare constant \"%s\".", va->identifier);
          *c->err = initRuntimeError(getNodeStart(node), getNodeEnd(node), c->filename, buf, c->sourcetext);
        }
        return;
      }

      /* VAR on a name this function already has reuses it, as it does at the top
         level. A branch that never runs then leaves the variable alone. */
      if (isVisible && va->isMutable) {
        emitBytes(c, OP_STORE_LOCAL, (uint8_t)existingSlot);
        return;
      }

      int slot = addLocal(c, va->identifier, va->isMutable, va->isReference);
      if (slot >= 0) {
        emitBytes(c, OP_STORE_LOCAL, (uint8_t)slot);
        return;
      }

      compileError(c, node, "Too many local variables (max 256).");
      return;
    } else {
      int slot = resolveLocal(c, va->identifier);
      if (slot >= 0) {
        if (!c->locals[slot].isMutable) {
          if (c->err && !*c->err) {
            char buf[256];
            snprintf(buf, sizeof(buf), "Cannot assign to constant \"%s\".", va->identifier);
            *c->err = initRuntimeError(getNodeStart(node), getNodeEnd(node), c->filename, buf, c->sourcetext);
          }

          return;
        }

        emitBytes(c, OP_STORE_LOCAL, (uint8_t)slot);
        return;
      }
    }
  }

  if (va->isDeclaration) {
    emitByte(c, OP_DECLARE_VAR);
    emitConstRef(c, internString(c, va->identifier, strlen(va->identifier)));
    emitByte(c, (uint8_t)((va->isMutable ? 0x1 : 0) | (va->isReference ? 0x2 : 0)) | (va->typeAnnotation.type != TOK_INVALID ? 0x4 : 0));

    uint32_t typeIdx = 0xFFFFFF;

    if (va->typeAnnotation.type != TOK_INVALID) {
      typeIdx = internString(
        c,
        va->typeAnnotation.val.s,
        strlen(va->typeAnnotation.val.s)
      );
    }

    emitConstRef(c, typeIdx);
  } else {
    emitByte(c, OP_STORE_VAR);
    emitConstRef(c, internString(c, va->identifier, strlen(va->identifier)));
  }
}

static bool matchLocalIntConst(Compiler *c, ASTNode *node, int *slotOut, int8_t *immOut) {
  if (!c->isFunction || !node || node->type != NODE_BINOP) return false;

  BinOpNode *bin = (BinOpNode *)node;
  if (!bin->leftNode || !bin->rightNode) return false;
  if (bin->leftNode->type != NODE_VARACCESS || bin->rightNode->type != NODE_NUMBER) return false;

  VarAccessNode *va = (VarAccessNode *)bin->leftNode;
  NumberNode *num = (NumberNode *)bin->rightNode;
  if (num->token.type != TOK_INT) return false;

  int64_t value = num->token.val.i;
  if (value < INT8_MIN || value > INT8_MAX) return false;

  int slot = resolveLocal(c, va->token.val.s);
  if (slot < 0) return false;

  *slotOut = slot;
  *immOut = (int8_t)value;
  return true;
}

static int emitSimpleJumpIfFalse(Compiler *c, ASTNode *condition, OpCode jumpOp) {
  int slot;
  int8_t imm;

  if (matchLocalIntConst(c, condition, &slot, &imm)) {
    uint8_t op = 0;
    BinOpNode *bin = (BinOpNode *)condition;
    bool slot0 = slot == 0;

    switch (bin->operTok.type) {
      case TOK_LT:  op = slot0 ? OP_JUMP_IF_LOCAL0_LT_CONST  : OP_JUMP_IF_LOCAL_LT_CONST;  break;
      case TOK_GT:  op = slot0 ? OP_JUMP_IF_LOCAL0_GT_CONST  : OP_JUMP_IF_LOCAL_GT_CONST;  break;
      case TOK_LTE: op = slot0 ? OP_JUMP_IF_LOCAL0_LTE_CONST : OP_JUMP_IF_LOCAL_LTE_CONST; break;
      case TOK_GTE: op = slot0 ? OP_JUMP_IF_LOCAL0_GTE_CONST : OP_JUMP_IF_LOCAL_GTE_CONST; break;
      case TOK_EE:  op = slot0 ? OP_JUMP_IF_LOCAL0_EQ_CONST  : OP_JUMP_IF_LOCAL_EQ_CONST;  break;
      case TOK_NE:  op = slot0 ? OP_JUMP_IF_LOCAL0_NE_CONST  : OP_JUMP_IF_LOCAL_NE_CONST;  break;
      default: break;
    }

    if (op != 0) {
      setPosFromNode(c, condition);
      emitByte(c, op);
      if (!slot0) emitByte(c, (uint8_t)slot);
      emitByte(c, (uint8_t)imm);
      emitByte(c, 0xFF);
      emitByte(c, 0xFF);
      return (int)c->chunk->count - 2;
    }
  }

  compileNode(condition, c);
  setPosFromNode(c, condition);
  return emitJump(c, jumpOp);
}

static void patchJumps(Compiler *c, JumpList *jumps) {
  for (; jumps; jumps = jumps->next) patchJump(c, jumps->offset);
}

/*
 * Emits code that continues when the condition holds and jumps when it does
 * not. The caller patches the returned jumps. AND and OR short-circuit by
 * jumping directly instead of producing a 0/1 value first.
 */
static JumpList *emitConditionJumps(Compiler *c, ASTNode *condition, OpCode jumpOp) {
  BinOpNode *bin = condition && condition->type == NODE_BINOP ? (BinOpNode *)condition : NULL;
  bool isAnd = bin && bin->operTok.type == TOK_AND;
  bool isOr = bin && bin->operTok.type == TOK_OR;

  if (!isAnd && !isOr) {
    JumpList *jump = arenaAlloc(objectArena, sizeof(JumpList));
    jump->offset = emitSimpleJumpIfFalse(c, condition, jumpOp);
    jump->next = NULL;
    return jump;
  }

  if (*c->err) return NULL;

  if (++c->depth > MAX_COMPILE_DEPTH) {
    --c->depth;
    compileError(c, condition, "Expression too deeply nested.");
    return NULL;
  }

  JumpList *leftFalse = emitConditionJumps(c, bin->leftNode, OP_LOGIC_JUMP_IF_FALSE);
  int leftTrue = -1;

  if (isOr) {
    leftTrue = emitJump(c, OP_JUMP);
    patchJumps(c, leftFalse);
    leftFalse = NULL;
  }

  JumpList *result = emitConditionJumps(c, bin->rightNode, OP_LOGIC_JUMP_IF_FALSE);
  if (isOr) patchJump(c, leftTrue);

  if (leftFalse) {
    JumpList *last = leftFalse;
    while (last->next) last = last->next;
    last->next = result;
    result = leftFalse;
  }

  --c->depth;
  return result;
}

static JumpList *emitJumpIfFalse(Compiler *c, ASTNode *condition) {
  return emitConditionJumps(c, condition, OP_JUMP_IF_FALSE);
}

static void compileBinOp(ASTNode *node, Compiler *c) {
  BinOpNode *bin = (BinOpNode *)node;
  int slot;
  int8_t imm;

  if (bin->operTok.type == TOK_AND || bin->operTok.type == TOK_OR) {
    JumpList *whenFalse = emitConditionJumps(c, node, OP_LOGIC_JUMP_IF_FALSE);
    emitLoadInt(c, 1);
    int end = emitJump(c, OP_JUMP);
    patchJumps(c, whenFalse);
    emitLoadInt(c, 0);
    patchJump(c, end);
    return;
  }

  if ((bin->operTok.type == TOK_PLUS || bin->operTok.type == TOK_MINUS) &&
      matchLocalIntConst(c, node, &slot, &imm)) {
    setPosFromNode(c, node);
    emitByte(c, bin->operTok.type == TOK_PLUS ? OP_ADD_LOCAL_CONST : OP_SUB_LOCAL_CONST);
    emitByte(c, (uint8_t)slot);
    emitByte(c, (uint8_t)imm);
    return;
  }

  compileNode(bin->leftNode, c);
  compileNode(bin->rightNode, c);

  setPosFromNode(c, node);

  switch (bin->operTok.type) {
    case TOK_PLUS: emitByte(c, OP_ADD); break;
    case TOK_MINUS: emitByte(c, OP_SUB); break;
    case TOK_MUL: emitByte(c, OP_MUL); break;
    case TOK_DIV: emitByte(c, OP_DIV); break;
    case TOK_POW: emitByte(c, OP_POW); break;
    case TOK_EE: emitByte(c, OP_EQ);  break;
    case TOK_NE: emitByte(c, OP_NE);  break;
    case TOK_LT: emitByte(c, OP_LT);  break;
    case TOK_GT: emitByte(c, OP_GT);  break;
    case TOK_LTE: emitByte(c, OP_LTE); break;
    case TOK_GTE: emitByte(c, OP_GTE); break;
    case TOK_AND: emitByte(c, OP_AND); break;
    case TOK_OR: emitByte(c, OP_OR);  break;
    default:
      compileWarn(c, getNodeStart(node), getNodeEnd(node),
        "Unknown binary operator. Operation will be ignored.");
      break;
  }
}

static void compileUnaryOp(ASTNode *node, Compiler *c) {
  UnaryOpNode *un = (UnaryOpNode *)node;

  compileNode(un->node, c);

  setPosFromNode(c, node);

  switch (un->operTok.type) {
    case TOK_MINUS: emitByte(c, OP_NEG); break;
    case TOK_NOT:   emitByte(c, OP_NOT); break;
    /* TOK_PLUS is a no-op: value already on stack */
    default:
      compileWarn(c, getNodeStart(node), getNodeEnd(node),
        "Unknown unary operator. Operation will be ignored.");
      break;
  }
}

/*
 * IF / ELIF / ELSE
 *
 * OP_JUMP_IF_FALSE pops the condition.
 * Every branch leaves exactly one result on the stack.
 *
 *   <condition>
 *   OP_JUMP_IF_FALSE  -> next
 *   <thenExpr>
 *   OP_JUMP           -> end
 *   [next:] <elifCond|elseExpr|0>
 *   ...
 *   [end:]
 */
static void compileIf(ASTNode *node, Compiler *c) {
  IfNode *n = (IfNode *)node;

  int endJumps[n->elifCount + 2];
  int endJumpCount = 0;

  JumpList *toNext = emitJumpIfFalse(c, n->condition);
  
  compileBlock(n->thenExpr, c);

  setPosFromNode(c, node);
  endJumps[endJumpCount++] = emitJump(c, OP_JUMP);
  patchJumps(c, toNext);

  for (size_t i = 0; i < n->elifCount; i++) {
    toNext = emitJumpIfFalse(c, n->elifConds[i]);

    compileBlock(n->elifExprs[i], c);

    setPosFromNode(c, node);
    endJumps[endJumpCount++] = emitJump(c, OP_JUMP);
    patchJumps(c, toNext);
  }

  if (n->elseExpr) {
    compileBlock(n->elseExpr, c);
  } else {
    setPosFromNode(c, node);
    emitLoadInt(c, 0);
  }

  for (int i = 0; i < endJumpCount; i++) 
    patchJump(c, endJumps[i]);
}

/*
 * WHILE
 *
 *   [loopStart:]
 *   <condition>
 *   OP_JUMP_IF_FALSE  -> exit
 *   <body>
 *   OP_POP
 *   OP_JUMP           -> loopStart
 *   [exit:]
 *   OP_LOAD_CONST 1
 */
static bool nodeDiscardsResult(ASTNode *node) {
  if (!node) return true;
  if (node->type == NODE_RETURN || node->type == NODE_BREAK || node->type == NODE_CONTINUE)
    return true;
  if (node->type == NODE_PROGRAM) {
    ProgramNode *prog = (ProgramNode *)node;
    /* compileProgram emits LOAD_IMM8 0 for an empty program. */
    if (prog->count == 0) return false;
    return nodeDiscardsResult(prog->statements[prog->count - 1]);
  }
  return false;
}

static void compileDiscardResult(ASTNode *node, Compiler *c) {
  if (!node) return;
  compileNode(node, c);
  if (!nodeDiscardsResult(node))
    emitByte(c, OP_POP);
}

static void compileBlockDiscard(ASTNode *node, Compiler *c) {
  int scope = beginScope(c);
  compileDiscardResult(node, c);
  endScope(c, scope);
}

/*
 * Statement-position IF: each branch leaves no value on the stack.
 * This avoids materializing and popping the implicit false value
 * and avoids an unconditional jump after a final branch when no
 * alternative follows.
 */
static void compileIfDiscard(ASTNode *node, Compiler *c) {
  IfNode *n = (IfNode *)node;
  int endJumps[n->elifCount + 2];
  int endJumpCount = 0;
  bool hasElse = n->elseExpr != NULL;

  JumpList *toNext = emitJumpIfFalse(c, n->condition);
  compileBlockDiscard(n->thenExpr, c);

  if (n->elifCount > 0 || hasElse) {
    setPosFromNode(c, node);
    endJumps[endJumpCount++] = emitJump(c, OP_JUMP);
    patchJumps(c, toNext);
  } else {
    patchJumps(c, toNext);
  }

  for (size_t i = 0; i < n->elifCount; i++) {
    toNext = emitJumpIfFalse(c, n->elifConds[i]);
    compileBlockDiscard(n->elifExprs[i], c);

    if (i + 1 < n->elifCount || hasElse) {
      setPosFromNode(c, node);
      endJumps[endJumpCount++] = emitJump(c, OP_JUMP);
      patchJumps(c, toNext);
    } else {
      patchJumps(c, toNext);
    }
  }

  if (hasElse) {
    compileBlockDiscard(n->elseExpr, c);
  }

  for (int i = 0; i < endJumpCount; i++)
    patchJump(c, endJumps[i]);
}

static void compileWhile(ASTNode *node, Compiler *c) {
  WhileNode *wn = (WhileNode *)node;

  int loopStart = (int)c->chunk->count;
  
  setPosFromNode(c, node);
  JumpList *exitJump = emitJumpIfFalse(c, wn->condition);

  LoopInfo info = { .start = loopStart, .breaks = NULL, .continues = NULL, .next = c->loop, .isFor = false, .tryDepth = c->tryDepth };
  c->loop = &info;

  int savedScope = beginScope(c);
  compileNode(wn->body, c);
  endScope(c, savedScope);

  setPosFromNode(c, node);
  emitByte(c, OP_POP);

  /* Patch continues to the back-edge (re-evaluate condition). */
  JumpList *cl = info.continues;

  while (cl) {
    patchJump(c, cl->offset);
    cl = cl->next;
  }

  c->loop = info.next;
  
  setPosFromNode(c, node);
  emitLoop(c, loopStart);
  patchJumps(c, exitJump);

  JumpList *bl = info.breaks;
  while (bl) { patchJump(c, bl->offset); bl = bl->next; }

  emitLoadInt(c, 1);
}

/*
 * FOR
 *
 *   <iterable>
 *   OP_FOR_PREP
 *   [loopStart:]
 *   OP_FOR_ITER       -> exit
 *   OP_STORE_VAR <loopVar>
 *   OP_POP
 *   <body>
 *   OP_POP
 *   [continueTarget:]
 *   OP_JUMP           -> loopStart
 *   [exit:]
 *   OP_POP  (index)
 *   OP_POP  (length)
 *   OP_POP  (iterable)
 *   OP_LOAD_CONST 1
 */
static void compileFor(ASTNode *node, Compiler *c) {
  ForNode *fn = (ForNode *)node;
  
  compileNode(fn->iterable, c);
  setPosFromNode(c, node);
  emitByte(c, OP_FOR_PREP);

  int loopStart = (int)c->chunk->count;
  int exitJump = emitJump(c, OP_FOR_ITER);
  int savedLoopScope = beginScope(c);
  
  int slot = -1;
  if (c->isFunction) {
    slot = addLocal(c, fn->ident.val.s, true, false);
    if (slot < 0) {
      compileError(c, node, "Too many local variables (max 256).");
      return;
    }
  }

  if (slot >= 0) {
    emitBytes(c, OP_STORE_LOCAL, (uint8_t)slot);
  } else {
    emitByte(c, OP_STORE_VAR);
    emitConstRef(c, internString(c, fn->ident.val.s, strlen(fn->ident.val.s)));
  }

  emitByte(c, OP_POP);

  LoopInfo info = { .start = loopStart, .breaks = NULL, .continues = NULL, .next = c->loop, .isFor = true, .tryDepth = c->tryDepth };
  c->loop = &info;

  compileNode(fn->body, c);
  endScope(c, savedLoopScope);
  emitByte(c, OP_POP);

  /* Patch continues to the back-edge (re-run FOR_ITER). */
  JumpList *cl = info.continues;

  while (cl) {
    patchJump(c, cl->offset);
    cl = cl->next;
  }

  c->loop = info.next;
  emitLoop(c, loopStart);
  patchJump(c, exitJump);
  JumpList *bl = info.breaks;

  while (bl) { 
    patchJump(c, bl->offset);
    bl = bl->next;
  }

  emitLoadInt(c, 1);
}

/*
 * FUNCTION DEFINITION
 *
 *   OP_LOAD_CONST  <Function>
 *   OP_STORE_VAR   <name>       (peek)
 *   OP_POP
 *   OP_LOAD_CONST  1
 */
static void compileFunction(ASTNode *node, Compiler *c) {
  FunctionNode *fn = (FunctionNode *)node;

  if (fn->paramCount > UINT8_MAX) {
    compileError(c, node, "Too many parameters (max 255).");
    return;
  }

  Function *func = initFunction(fn);
  if (!func) {
    compileError(c, node, "Out of memory.");
    return;
  }

  // compile body with a fresh compiler marked as function scope
  Compiler fc = {0};
  fc.chunk = initChunk();
  fc.err = c->err;
  fc.filename = c->filename;
  fc.sourcetext = c->sourcetext;
  fc.isFunction = true;
  fc.depth = c->depth;
  fc.funcName = fn->name;
  fc.funcObj = (Object*)func;
  fc.funcParamCount = fn->paramCount;

  fc.chunk->filename = c->filename;
  fc.chunk->sourcetext = c->sourcetext;
  
  setPosFromNode(&fc, fn->body);

  // pre-declare parameters as locals in order
  for (size_t i = 0; i < fn->paramCount; i++) {
    if (addLocal(&fc, fn->params[i], true, false) < 0) {
      compileError(c, node, "Too many local variables (max 256).");
      freeFastOps(&fc);
      freeChunk(fc.chunk);
      freeObject((Object *)func);
      return;
    }
  }

  if (fn->body->type == NODE_PROGRAM)
    compileProgram(fn->body, &fc);
  else
    compileNode(fn->body, &fc);

  if (fc.err && *fc.err) {
    freeFastOps(&fc);
    freeChunk(fc.chunk);
    freeObject((Object *)func);
    return;
  }

  setPosFromNode(&fc, node);
  emitByte(&fc, OP_HALT);

  specializeFunctionChunk(&fc);
  freeFastOps(&fc);

  func->chunk = fc.chunk;
  func->chunk->selfFunc = func;
  func->chunk->maxLocals = fc.maxLocalCount;
  computeChunkMaxStack(func->chunk);
  func->maxLocals = fc.maxLocalCount;

  if (_DEBUG) disassembleChunk(func->chunk, func->name);

  setPosFromNode(c, node);
  emitByte(c, OP_LOAD_CONST);
  emitConstRef(c, addConst(c, (Object *)func));
  emitByte(c, OP_STORE_VAR);
  emitConstRef(c, internString(c, fn->name, strlen(fn->name)));
  emitByte(c, OP_POP);

  setPosFromNode(c, node);
  emitLoadInt(c, 1);
}

/*
 * TRY / CATCH
 *
 *   OP_TRY_PUSH       -> catch
 *   <body>
 *   OP_TRY_POP
 *   OP_JUMP           -> end
 *   [catch:]          ; error string on stack
 *   OP_STORE_VAR <errVar>   (peek)
 *   OP_POP
 *   <errHandler>
 *   [end:]
 */
static void compileTryCatch(ASTNode *node, Compiler *c) {
  TryCatchNode *tn = (TryCatchNode *)node;
  c->hasTry = true;
  
  setPosFromNode(c, node);
  int catchJump = emitJump(c, OP_TRY_PUSH);
  
  c->tryDepth++;
  int savedTryScope = beginScope(c);
  compileNode(tn->body, c);
  endScope(c, savedTryScope);
  c->tryDepth--;

  setPosFromNode(c, node);
  emitByte(c, OP_TRY_POP);
  
  setPosFromNode(c, node);
  int endJump = emitJump(c, OP_JUMP);

  setPosFromNode(c, node);
  patchJump(c, catchJump);
  
  setPosFromNode(c, node);
  int savedCatchScope = beginScope(c);
  int errSlot = c->isFunction ? addLocal(c, tn->errIdentifier.val.s, true, false) : -1;
  if (c->isFunction && errSlot < 0) {
    compileError(c, node, "Too many local variables (max 256).");
    return;
  }
  if (errSlot >= 0) {
    emitBytes(c, OP_STORE_LOCAL, (uint8_t)errSlot);
  } else {
    emitByte(c, OP_STORE_VAR);
    emitConstRef(c, internString(c, tn->errIdentifier.val.s, strlen(tn->errIdentifier.val.s)));
  }

  setPosFromNode(c, node);
  emitByte(c, OP_POP);
  
  compileNode(tn->errHandler, c);
  endScope(c, savedCatchScope);
  
  setPosFromNode(c, node);
  patchJump(c, endJump);
}

static void compileImport(ASTNode *node, Compiler *c) {
  ImportNode *in = (ImportNode *)node;
  setPosFromNode(c, node);
  emitByte(c, OP_IMPORT);
  emitConstRef(c, internString(c, in->filePath.val.s, strlen(in->filePath.val.s)));
}

static void compileNull(ASTNode *node, Compiler *c) {
  setPosFromNode(c, node);
  emitByte(c, OP_LOAD_CONST);
  emitConstRef(c, addConst(c, initNull()));
}

static void compileReturn(ASTNode *node, Compiler *c) {
  if (!c->isFunction) {
    compileWarn(c, getNodeStart(node), getNodeEnd(node),
      "'RETURN' used outside of a function. This statement will have no effect.");
  }

  ReturnNode *ret = (ReturnNode *)node;

  int forDepth = 0;

  for (LoopInfo *l = c->loop; l; l = l->next) {
    if (l->isFor) forDepth++;
  }

  if (c->isFunction && forDepth == 0 && ret->expr) {
    if (ret->expr->type == NODE_VARACCESS) {
      VarAccessNode *va = (VarAccessNode *)ret->expr;
      int slot = resolveLocal(c, va->token.val.s);

      if (slot >= 0) {
        setPosFromNode(c, node);
        if (slot == 0)
          emitFastOp(c, OP_RETURN_LOCAL0);
        else
          emitBytes(c, OP_RETURN_LOCAL, (uint8_t)slot);
        return;
      }
    }

    if (ret->expr->type == NODE_BINOP) {
      BinOpNode *bin = (BinOpNode *)ret->expr;
      int slot;
      int8_t imm;
      bool localConst = (bin->operTok.type == TOK_PLUS || bin->operTok.type == TOK_MINUS) &&
                        matchLocalIntConst(c, ret->expr, &slot, &imm);

      if (!localConst) {
        uint8_t fused = 0;

        switch (bin->operTok.type) {
          case TOK_PLUS: fused = OP_ADD_RETURN; break;
          case TOK_MINUS: fused = OP_SUB_RETURN; break;
          case TOK_MUL: fused = OP_MUL_RETURN; break;
          case TOK_DIV: fused = OP_DIV_RETURN; break;
          default: break;
        }

        if (fused) {
          compileNode(bin->leftNode, c);
          compileNode(bin->rightNode, c);
          setPosFromNode(c, node);
          emitFastOp(c, fused);
          return;
        }
      }
    }
  }

  compileNode(ret->expr, c);

  setPosFromNode(c, node);

  if (forDepth > 0 && c->isFunction) {
    int tmpSlot = addLocal(c, "$ret_tmp", true, false);
    if (tmpSlot < 0) {
      compileError(c, node, "Too many local variables (max 256).");
      return;
    }

    emitBytes(c, OP_STORE_LOCAL, (uint8_t)tmpSlot);
    emitByte(c, OP_POP);

    for (int i = 0; i < forDepth; i++) {
      emitByte(c, OP_POP); // index
      emitByte(c, OP_POP); // length
      emitByte(c, OP_POP); // iterVal
    }

    emitBytes(c, OP_LOAD_LOCAL, (uint8_t)tmpSlot);
  }

  emitByte(c, OP_RETURN);
}

static void compileList(ASTNode *node, Compiler *c) {
  ListNode *ln = (ListNode *)node;
  setPosFromNode(c, node);

  for (uint64_t i = 0; i < ln->size; i++) {
    compileNode(ln->objects[i], c);
  }

  if (ln->size > 0xFFFFFF) {
    if (c->err && !*c->err)
      *c->err = initRuntimeError((Position){0,0,0}, (Position){0,0,0}, c->filename, "List literal too large.", c->sourcetext);
    return;
  }
  
  setPosFromNode(c, node);
  emitByte(c, OP_BUILD_LIST);
  emitConstRef(c, (uint32_t)ln->size);
}

static void compileIndex(ASTNode *node, Compiler *c) {
  IndexNode *in = (IndexNode *)node;

  compileNode(in->target, c); 
  compileNode(in->index, c);

  setPosFromNode(c, node);

  emitByte(c, OP_INDEX_GET);
}

static void compileIndexAssign(ASTNode *node, Compiler *c) {
  IndexAssignNode *ia = (IndexAssignNode *)node;
  
  compileNode(ia->target, c);
  compileNode(ia->index, c);  
  compileNode(ia->value, c);

  setPosFromNode(c, node);
  emitByte(c, OP_INDEX_SET);

  /*
   * Strings are values, so OP_INDEX_SET pushes the (possibly cloned)
   * target back. Store that result into a direct variable target;
   * lists and nested lvalues still work through shared references.
   */
  if (ia->target->type == NODE_VARACCESS) {
    VarAccessNode *va = (VarAccessNode *)ia->target;

    if (c->isFunction) {
      int slot = resolveLocal(c, va->token.val.s);
      if (slot >= 0) {
        if (!c->locals[slot].isMutable) {
          compileError(c, node, "Cannot assign to a constant.");
          return;
        }

        emitBytes(c, OP_STORE_LOCAL, (uint8_t)slot);
      } else {
        emitByte(c, OP_STORE_VAR);
        emitConstRef(c, internString(c, va->token.val.s, strlen(va->token.val.s)));
      }
    } else {
      emitByte(c, OP_STORE_VAR);
      emitConstRef(c, internString(c, va->token.val.s, strlen(va->token.val.s)));
    }
  }

  /* Preserve the historical result of an index assignment: 1. */
  emitByte(c, OP_POP);
  emitLoadInt(c, 1);
}

static bool isSelfFunctionReference(ASTNode *callee, Compiler *c) {
  if (!c->isFunction || !c->funcName || !c->funcObj) return false;
  if (!callee || callee->type != NODE_VARACCESS) return false;

  VarAccessNode *va = (VarAccessNode *)callee;
  if (!va->token.val.s) return false;

  if (resolveLocal(c, va->token.val.s) >= 0) return false;
  return strcmp(va->token.val.s, c->funcName) == 0;
}

static void compileFunctionCall(ASTNode *node, Compiler *c) {
  FunctionCallNode *fc = (FunctionCallNode *)node;

  if (fc->argCount > UINT8_MAX) {
    compileError(c, node, "Too many arguments (max 255).");
    return;
  }

  bool selfCall = isSelfFunctionReference(fc->callee, c);

  if (selfCall && c->funcParamCount == 1 && fc->argCount == 1 &&
      fc->args[0] && fc->args[0]->type == NODE_BINOP) {
    BinOpNode *bin = (BinOpNode *)fc->args[0];
    int slot;
    int8_t imm;

    if ((bin->operTok.type == TOK_PLUS || bin->operTok.type == TOK_MINUS) &&
        matchLocalIntConst(c, fc->args[0], &slot, &imm)) {
      setPosFromNode(c, node);
      bool slot0 = slot == 0;
      uint8_t op;
      if (bin->operTok.type == TOK_PLUS)
        op = slot0 ? OP_CALL_SELF_ADD_LOCAL0_CONST : OP_CALL_SELF_ADD_LOCAL_CONST;
      else
        op = slot0 ? OP_CALL_SELF_SUB_LOCAL0_CONST : OP_CALL_SELF_SUB_LOCAL_CONST;
      if (slot0)
        emitFastOp(c, op);
      else
        emitByte(c, op);
      if (!slot0) emitByte(c, (uint8_t)slot);
      emitByte(c, (uint8_t)imm);
      return;
    }
  }

  if (!selfCall) {
    compileNode(fc->callee, c);
  }

  for (size_t i = 0; i < fc->argCount; i++) {
    compileNode(fc->args[i], c);
  }
  
  setPosFromNode(c, node);
  emitByte(c, selfCall ? OP_CALL_SELF : OP_CALL);
  emitByte(c, (uint8_t)fc->argCount);
}

static void compilePropertyAssignNode(ASTNode* node, Compiler* c) {
  PropertyAssignNode* pa = (PropertyAssignNode*)node;

  compileNode(pa->target, c);   
  compileNode(pa->value, c);

  setPosFromNode(c, node);
  emitByte(c, OP_PROPERTY_SET);
  emitConstRef(c, internString(c, pa->field.val.s, strlen(pa->field.val.s)));
}

/*
 * PROGRAM
 *
 * All statements except the last are popped. The last result stays
 * on the stack for OP_HALT (or the caller in a function body).
 */
static void compileProgram(ASTNode *node, Compiler *c) {
  ProgramNode *prog = (ProgramNode *)node;

  if (prog->count == 0) {
    setPosFromNode(c, node);
    emitLoadInt(c, 0);
    return;
  }

  for (size_t i = 0; i < prog->count; i++) {
    if (i < prog->count - 1) {
      ASTNode *stmt = prog->statements[i];
      if (stmt && stmt->type == NODE_IF) {
        compileIfDiscard(stmt, c);
      } else {
        compileNode(stmt, c);
        emitByte(c, OP_POP);
      }
    } else {
      compileNode(prog->statements[i], c);
    }
  }
}

static void compileClass(ASTNode *node, Compiler *c) {
  ClassNode *cn = (ClassNode *)node;
  Class *class = initClass(cn);

  Compiler cc = {0};

  cc.chunk = initChunk(),
  cc.err = c->err,
  cc.filename = c->filename,
  cc.sourcetext = c->sourcetext,
  cc.depth = c->depth;

  cc.chunk->filename = c->filename;
  cc.chunk->sourcetext = c->sourcetext;

  setPosFromNode(&cc, cn->body);

  if (cn->body->type == NODE_PROGRAM)
    compileProgram(cn->body, &cc);
  else
    compileNode(cn->body, &cc);

  if (cc.err && *cc.err) {
    freeChunk(cc.chunk);
    freeObject((Object *)class);
    return;
  }

  setPosFromNode(&cc, node);
  emitByte(&cc, OP_HALT);

  class->chunk = cc.chunk;
  computeChunkMaxStack(class->chunk);
  class->maxLocals = cc.maxLocalCount;

  setPosFromNode(c, node);
  emitByte(c, OP_LOAD_CONST);
  emitConstRef(c, addConst(c, (Object *)class));

  emitByte(c, OP_STORE_VAR);
  emitConstRef(c, internString(c, class->name, strlen(class->name)));
  emitByte(c, OP_POP);

  setPosFromNode(c, node);
  emitLoadInt(c, 1);
}

static void compilePropertyAccessNode(ASTNode* node, Compiler* c) {
  PropertyAccessNode* pa = (PropertyAccessNode*)node;

  compileNode(pa->target, c);
  
  setPosFromNode(c, node);
  emitByte(c, OP_PROPERTY_ACCESS);
  emitConstRef(c, internString(c, pa->field.val.s, strlen(pa->field.val.s)));
}

static void compileDoNode(ASTNode* node, Compiler* c) {
  DoNode* dn = (DoNode*)node;

  bool savedIsFunction = c->isFunction;
  int savedDoScopeBase = c->doScopeBase;
  int savedScope = beginScope(c);

  c->doScopeBase = c->localCount; // names from outside the block are shadowed

  c->isFunction = true;

  if (dn->body->type == NODE_PROGRAM)
    compileProgram(dn->body, c);
  else
    compileNode(dn->body, c);

  c->isFunction = savedIsFunction;
  c->doScopeBase = savedDoScopeBase;
  endScope(c, savedScope);
}

static void compileNode(ASTNode *node, Compiler *c) {
  if (!node || *c->err) return;

  if (++c->depth > MAX_COMPILE_DEPTH) {
    --c->depth;
    compileError(c, node, "Expression too deeply nested.");
    return;
  }

  switch (node->type) {
    case NODE_NUMBER: compileNumber(node, c); break;
    case NODE_STRING: compileString(node, c); break;
    case NODE_LIST: compileList(node, c); break;
    case NODE_INDEX: compileIndex(node, c); break;
    case NODE_INDEXASSIGN: compileIndexAssign(node, c); break;
    case NODE_VARACCESS: compileVarAccess(node, c); break;
    case NODE_VARASSIGN: compileVarAssign(node, c); break;
    case NODE_BINOP: compileBinOp(node, c); break;
    case NODE_UNARYOP: compileUnaryOp(node, c); break;
    case NODE_IF: compileIf(node, c); break;
    case NODE_WHILE: compileWhile(node, c); break;
    case NODE_FOR: compileFor(node, c); break;
    case NODE_FUNCTION: compileFunction(node, c); break;
    case NODE_FUNCTION_CALL: compileFunctionCall(node, c); break;
    case NODE_TRYCATCH: compileTryCatch(node, c); break;
    case NODE_IMPORT: compileImport(node, c); break;
    case NODE_RETURN: compileReturn(node, c); break;
    case NODE_CLASS: compileClass(node, c); break;
    case NODE_NULL: compileNull(node, c); break;
    case NODE_PROPERTYACCESS: compilePropertyAccessNode(node, c); break;
    case NODE_PROPERTYASSIGN: compilePropertyAssignNode(node, c); break;
    case NODE_DO: compileDoNode(node, c); break;
    case NODE_BREAK:
      if (c->loop) {
        setPosFromNode(c, node);
        for (int t = c->tryDepth; t > c->loop->tryDepth; t--) emitByte(c, OP_TRY_POP);
        
        if (c->loop->isFor) {
          emitByte(c, OP_POP); // index
          emitByte(c, OP_POP); // length
          emitByte(c, OP_POP); // iterVal
        }

        int j = emitJump(c, OP_JUMP);
        JumpList *bl = arenaAlloc(objectArena, sizeof(JumpList));
        bl->offset = j; bl->next = c->loop->breaks; c->loop->breaks = bl;
      } else {
        compileError(c, node, "'BREAK' used outside of a loop.");
      }
      break;
    case NODE_CONTINUE:
      if (c->loop) {
        setPosFromNode(c, node);
        for (int t = c->tryDepth; t > c->loop->tryDepth; t--) emitByte(c, OP_TRY_POP);
        int j = emitJump(c, OP_JUMP);
        JumpList *cl = arenaAlloc(objectArena, sizeof(JumpList));
        cl->offset = j; cl->next = c->loop->continues; c->loop->continues = cl;
      } else {
        compileError(c, node, "'CONTINUE' used outside of a loop.");
      }

      break;
    case NODE_PROGRAM: compileProgram(node, c); break;
    default: break;
  }

  --c->depth;
}

Chunk *compileAST(ASTNode *ast, Error **err, char *filename, char *sourcetext) {
  Compiler c = {
    .chunk = initChunk(),
    .err = err,
    .filename = filename,
    .sourcetext = sourcetext,
    .maxLocalCount = 0,
    .loop = NULL
  };

  if (!c.chunk) return NULL;

  c.chunk->filename = filename;
  c.chunk->sourcetext = sourcetext;

  if (ast->type == NODE_PROGRAM) 
    compileProgram(ast, &c);
  else                           
    compileNode(ast, &c);
  
  setPos(&c, getNodeStart(ast), getNodeEnd(ast));
  emitByte(&c, OP_HALT);

  c.chunk->maxLocals = c.maxLocalCount;

  if (*err) { 
    freeChunk(c.chunk);
    return NULL;
  }

  computeChunkMaxStack(c.chunk);

  return c.chunk;
}

static void printConstant(Chunk *chunk, uint32_t idx) {
  if (idx >= chunk->constCount) { 
    printf(" <invalid const %u>", idx);
    return;
  }

  Object *obj = chunk->constants[idx];

  switch (obj->type) {
    case OBJ_NUMBER_INT: printf(" %" PRId64, ((Number*)obj)->as.i); break;
    case OBJ_NUMBER_FLOAT: printf(" %f", ((Number*)obj)->as.f); break;
    case OBJ_STRING: printf(" \"%s\"", ((String*)obj)->value); break;
    default: printf(" <obj>"); break;
  }
}

void disassembleChunk(Chunk *chunk, const char *name) {
  printf("== Chunk: %s ==\n", name);

  for (size_t i = 0; i < chunk->count; i++) {
    printf("%04zu  ", i);
    uint8_t op = chunk->code[i];

    switch (op) {
      case OP_LOAD_CONST: {
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        printf("OP_LOAD_CONST"); 
        printConstant(chunk, idx);
        printf("\n");
        break;
      }
      case OP_LOAD_VAR: {
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        printf("OP_LOAD_VAR");
        printConstant(chunk, idx); 
        printf("\n");
        break;
      }
      case OP_STORE_VAR: {
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        printf("OP_STORE_VAR"); 
        printConstant(chunk, idx);
        printf("\n");
        break;
      }
      case OP_DECLARE_VAR: {
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        uint8_t flags = chunk->code[++i];
        printf("OP_DECLARE_VAR");
        
        printConstant(chunk, idx);
        
        uint32_t typeAnnotationIdx = ((uint32_t)chunk->code[i + 1] << 16) | ((uint32_t)chunk->code[i + 2] << 8) | (uint32_t)chunk->code[i + 3];
        i += 3;

        String* s = (String*)(typeAnnotationIdx == 0xFFFFFF ? NULL : chunk->constants[typeAnnotationIdx]); 

        printf(" [%s/%s/%s]",
              (flags & 0x1) ? "mutable" : "const",
              (flags & 0x2) ? "ref" : "not-a-ref",
              (flags & 0x4) ? s ? s->value : "<?>" : "");

        printf("\n");
        break;
      }
      case OP_LOAD_IMM8:
        printf("OP_LOAD_IMM8 %d\n", (int)(int8_t)chunk->code[++i]);
        break;
      case OP_ADD_LOCAL_CONST: {
        uint8_t slot = chunk->code[++i];
        int imm = (int)(int8_t)chunk->code[++i];
        printf("OP_ADD_LOCAL_CONST %u %d\n", slot, imm);
        break;
      }
      case OP_SUB_LOCAL_CONST: {
        uint8_t slot = chunk->code[++i];
        int imm = (int)(int8_t)chunk->code[++i];
        printf("OP_SUB_LOCAL_CONST %u %d\n", slot, imm);
        break;
      }
      case OP_ADD: printf("OP_ADD\n"); break;
      case OP_SUB: printf("OP_SUB\n"); break;
      case OP_MUL: printf("OP_MUL\n"); break;
      case OP_DIV: printf("OP_DIV\n"); break;
      case OP_ADD_RETURN: printf("OP_ADD_RETURN\n"); break;
      case OP_SUB_RETURN: printf("OP_SUB_RETURN\n"); break;
      case OP_MUL_RETURN: printf("OP_MUL_RETURN\n"); break;
      case OP_DIV_RETURN: printf("OP_DIV_RETURN\n"); break;
      case OP_ADD_RETURN_FAST: printf("OP_ADD_RETURN_FAST\n"); break;
      case OP_SUB_RETURN_FAST: printf("OP_SUB_RETURN_FAST\n"); break;
      case OP_MUL_RETURN_FAST: printf("OP_MUL_RETURN_FAST\n"); break;
      case OP_DIV_RETURN_FAST: printf("OP_DIV_RETURN_FAST\n"); break;
      case OP_POW: printf("OP_POW\n"); break;
      case OP_EQ: printf("OP_EQ\n"); break;
      case OP_NE: printf("OP_NE\n"); break;
      case OP_LT: printf("OP_LT\n"); break;
      case OP_GT: printf("OP_GT\n"); break;
      case OP_LTE: printf("OP_LTE\n"); break;
      case OP_GTE: printf("OP_GTE\n"); break;
      case OP_AND: printf("OP_AND\n"); break;
      case OP_OR: printf("OP_OR\n"); break;
      case OP_NOT: printf("OP_NOT\n"); break;
      case OP_NEG: printf("OP_NEG\n"); break;
      case OP_INDEX_GET: printf("OP_INDEX_GET\n"); break;
      case OP_INDEX_SET: printf("OP_INDEX_SET\n"); break;
      case OP_BUILD_LIST: printf("OP_BUILD_LIST %u\n", chunk->code[++i]); break;
      case OP_POP: printf("OP_POP\n"); break;
      case OP_FOR_PREP: printf("OP_FOR_PREP\n"); break;

      case OP_FOR_ITER: {
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        printf("OP_FOR_ITER %d\n", (int16_t)(((uint16_t)hi << 8) | lo));
        break;
      }

      case OP_TRY_PUSH: {
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        printf("OP_TRY_PUSH %d\n", (int16_t)(((uint16_t)hi << 8) | lo));
        break;
      }

      case OP_TRY_POP: printf("OP_TRY_POP\n"); break;
      case OP_IMPORT: {
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        printf("OP_IMPORT");
        printConstant(chunk, idx);
        printf("\n");
        break;
      }
      case OP_CALL: printf("OP_CALL %u\n", chunk->code[++i]); break;
      case OP_CALL_SELF: printf("OP_CALL_SELF %u\n", chunk->code[++i]); break;
      case OP_CALL_SELF_ADD_LOCAL_CONST: {
        uint8_t slot = chunk->code[++i];
        int imm = (int)(int8_t)chunk->code[++i];
        printf("OP_CALL_SELF_ADD_LOCAL_CONST %u %d\n", slot, imm);
        break;
      }
      case OP_CALL_SELF_SUB_LOCAL_CONST: {
        uint8_t slot = chunk->code[++i];
        int imm = (int)(int8_t)chunk->code[++i];
        printf("OP_CALL_SELF_SUB_LOCAL_CONST %u %d\n", slot, imm);
        break;
      }
      case OP_CALL_SELF_ADD_LOCAL0_CONST:
        printf("OP_CALL_SELF_ADD_LOCAL0_CONST %d\n", (int)(int8_t)chunk->code[++i]);
        break;
      case OP_CALL_SELF_SUB_LOCAL0_CONST:
        printf("OP_CALL_SELF_SUB_LOCAL0_CONST %d\n", (int)(int8_t)chunk->code[++i]);
        break;
      case OP_CALL_SELF_ADD_LOCAL0_CONST_FAST:
        printf("OP_CALL_SELF_ADD_LOCAL0_CONST_FAST %d\n", (int)(int8_t)chunk->code[++i]);
        break;
      case OP_CALL_SELF_SUB_LOCAL0_CONST_FAST:
        printf("OP_CALL_SELF_SUB_LOCAL0_CONST_FAST %d\n", (int)(int8_t)chunk->code[++i]);
        break;
      case OP_BREAK: printf("OP_BREAK\n"); break;
      case OP_CONTINUE: printf("OP_CONTINUE\n"); break;
      case OP_RETURN: printf("OP_RETURN\n"); break;
      case OP_RETURN_LOCAL: printf("OP_RETURN_LOCAL %u\n", chunk->code[++i]); break;
      case OP_RETURN_LOCAL0: printf("OP_RETURN_LOCAL0\n"); break;
      case OP_RETURN_LOCAL0_FAST: printf("OP_RETURN_LOCAL0_FAST\n"); break;
      case OP_HALT: printf("OP_HALT\n"); break;
      case OP_LOAD_LOCAL:  printf("OP_LOAD_LOCAL  %u\n", chunk->code[++i]); break;
      case OP_STORE_LOCAL: printf("OP_STORE_LOCAL %u\n", chunk->code[++i]); break;
      case OP_PROPERTY_ACCESS: {
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        printf("OP_PROPERTY_ACCESS");
        printConstant(chunk, idx);
        printf("\n");
        break;
      }
      case OP_PROPERTY_SET: { 
        uint32_t idx = ((uint32_t)chunk->code[i+1] << 16) | ((uint32_t)chunk->code[i+2] << 8) | chunk->code[i+3];
        i += 3;
        printf("OP_PROPERTY_ASSIGN");
        printConstant(chunk, idx);
        printf("\n");
        break;
      }

      case OP_JUMP: {
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        printf("OP_JUMP %d\n", (int16_t)(((uint16_t)hi << 8) | lo)); break;
      }

      case OP_JUMP_IF_FALSE: {
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        printf("OP_JUMP_IF_FALSE %d\n", (int16_t)(((uint16_t)hi << 8) | lo)); break;
      }
      case OP_LOGIC_JUMP_IF_FALSE: {
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        printf("OP_LOGIC_JUMP_IF_FALSE %d\n", (int16_t)(((uint16_t)hi << 8) | lo)); break;
      }

      case OP_JUMP_IF_LOCAL_LT_CONST:
      case OP_JUMP_IF_LOCAL_GT_CONST:
      case OP_JUMP_IF_LOCAL_LTE_CONST:
      case OP_JUMP_IF_LOCAL_GTE_CONST:
      case OP_JUMP_IF_LOCAL_EQ_CONST:
      case OP_JUMP_IF_LOCAL_NE_CONST: {
        uint8_t slot = chunk->code[++i];
        int imm = (int)(int8_t)chunk->code[++i];
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        const char *name = op == OP_JUMP_IF_LOCAL_LT_CONST ? "LT" :
                           op == OP_JUMP_IF_LOCAL_GT_CONST ? "GT" :
                           op == OP_JUMP_IF_LOCAL_LTE_CONST ? "LTE" :
                           op == OP_JUMP_IF_LOCAL_GTE_CONST ? "GTE" :
                           op == OP_JUMP_IF_LOCAL_EQ_CONST ? "EQ" : "NE";
        printf("OP_JUMP_IF_LOCAL_%s_CONST %u %d %d\n", name, slot, imm, (int16_t)(((uint16_t)hi << 8) | lo));
        break;
      }

      case OP_JUMP_IF_LOCAL0_LT_CONST:
      case OP_JUMP_IF_LOCAL0_GT_CONST:
      case OP_JUMP_IF_LOCAL0_LTE_CONST:
      case OP_JUMP_IF_LOCAL0_GTE_CONST:
      case OP_JUMP_IF_LOCAL0_EQ_CONST:
      case OP_JUMP_IF_LOCAL0_NE_CONST: {
        int imm = (int)(int8_t)chunk->code[++i];
        uint8_t lo = chunk->code[++i], hi = chunk->code[++i];
        const char *name = op == OP_JUMP_IF_LOCAL0_LT_CONST ? "LT" :
                           op == OP_JUMP_IF_LOCAL0_GT_CONST ? "GT" :
                           op == OP_JUMP_IF_LOCAL0_LTE_CONST ? "LTE" :
                           op == OP_JUMP_IF_LOCAL0_GTE_CONST ? "GTE" :
                           op == OP_JUMP_IF_LOCAL0_EQ_CONST ? "EQ" : "NE";
        printf("OP_JUMP_IF_LOCAL0_%s_CONST %d %d\n", name, imm, (int16_t)(((uint16_t)hi << 8) | lo));
        break;
      }

      default: printf("UNKNOWN_OPCODE %u\n", op); break;
    }
  }

  printf("== End Chunk ==\n");
}
