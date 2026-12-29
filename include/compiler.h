#ifndef ARC_COMPILER_H
#define ARC_COMPILER_H 

#include "object.h"
#include "value.h"

typedef enum OpCode {
  OP_LOAD_CONST, // push a constant onto the stack
  OP_LOAD_IMM8, // push a sign-extended 8-bit integer immediate
  OP_LOAD_VAR, // push variable value
  OP_LOAD_LOCAL,
  OP_STORE_VAR, // pop and assign to variable
  OP_STORE_LOCAL,
  OP_ADD,
  OP_SUB,
  OP_ADD_LOCAL_CONST,
  OP_SUB_LOCAL_CONST,
  OP_MUL,
  OP_DIV,
  OP_ADD_RETURN,
  OP_SUB_RETURN,
  OP_MUL_RETURN,
  OP_DIV_RETURN,
  OP_ADD_RETURN_FAST,
  OP_SUB_RETURN_FAST,
  OP_MUL_RETURN_FAST,
  OP_DIV_RETURN_FAST,
  OP_POW,
  OP_NEG, // unary minus
  OP_NOT,
  OP_EQ, OP_NE, OP_LT, OP_GT, OP_LTE, OP_GTE,
  OP_AND, OP_OR,
  OP_JUMP, // unconditional jump
  OP_JUMP_IF_FALSE, // for if/while conditions
  OP_LOGIC_JUMP_IF_FALSE, // same, for AND/OR operands: rejects pointers
  OP_JUMP_IF_LOCAL_LT_CONST,
  OP_JUMP_IF_LOCAL_GT_CONST,
  OP_JUMP_IF_LOCAL_LTE_CONST,
  OP_JUMP_IF_LOCAL_GTE_CONST,
  OP_JUMP_IF_LOCAL_EQ_CONST,
  OP_JUMP_IF_LOCAL_NE_CONST,
  OP_JUMP_IF_LOCAL0_LT_CONST,
  OP_JUMP_IF_LOCAL0_GT_CONST,
  OP_JUMP_IF_LOCAL0_LTE_CONST,
  OP_JUMP_IF_LOCAL0_GTE_CONST,
  OP_JUMP_IF_LOCAL0_EQ_CONST,
  OP_JUMP_IF_LOCAL0_NE_CONST,
  OP_CALL, // function call
  OP_CALL_SELF, // direct self-recursive function call
  OP_CALL_SELF_ADD_LOCAL_CONST, // self-call with one local+imm8 argument
  OP_CALL_SELF_SUB_LOCAL_CONST, // self-call with one local-imm8 argument
  OP_CALL_SELF_ADD_LOCAL0_CONST, // self-call with slot 0 + imm8 argument
  OP_CALL_SELF_SUB_LOCAL0_CONST, // self-call with slot 0 - imm8 argument
  OP_CALL_SELF_ADD_LOCAL0_CONST_FAST, // single-local function variant
  OP_CALL_SELF_SUB_LOCAL0_CONST_FAST, // single-local function variant
  OP_RETURN,
  OP_RETURN_LOCAL, // return one local slot
  OP_RETURN_LOCAL0, // return local slot 0
  OP_RETURN_LOCAL0_FAST, // single-local, no-try function variant
  OP_BREAK,
  OP_CONTINUE,
  OP_INDEX_GET,
  OP_INDEX_SET,
  OP_BUILD_LIST, // pop N items, build a list
  OP_POP,
  OP_FOR_PREP,
  OP_FOR_ITER,
  OP_TRY_PUSH,
  OP_TRY_POP,
  OP_IMPORT,
  OP_PROPERTY_ACCESS,
  OP_PROPERTY_SET,
  OP_DECLARE_VAR,
  OP_HALT
} OpCode;

#define MAX_LOCALS 256 // TODO: add flag for this 

typedef struct Local {
  const char *name;
  size_t len;
  int slot;
  bool isReference, isMutable;
} Local;

typedef struct PosEntry {
  uint32_t offset; // first bytecode offset where this span applies
  Position start;
  Position end;
} PosEntry;

typedef struct Chunk {
  uint8_t *code;
  size_t count;
  size_t capacity;
  Object **constants;  
  Value *constValues;
  size_t constCount;
  size_t constCapacity;

  PosEntry *positions;
  size_t posCount, posCapacity;

  char* filename;
  char* sourcetext;
  Function *selfFunc;

  int maxLocals;
  int maxStack;
  size_t maxStackBytes;
  bool freed;
} Chunk;

typedef struct JumpList {
  int offset;
  struct JumpList *next;
} JumpList;

typedef struct LoopInfo {
  int start;
  JumpList *breaks;
  JumpList *continues;
  bool isFor;
  int tryDepth;
  struct LoopInfo *next;
} LoopInfo;

#define INTERN_TABLE_INIT_CAP 64 // TODO: add flag for this 

typedef struct InternEntry {
  const char *str;  
  size_t len;
  uint32_t constIdx;
  bool used;
} InternEntry;

typedef struct InternTable {
  InternEntry *entries;
  size_t cap;     
  size_t count; 
} InternTable;

#define NUM_CONST_TABLE_INIT_CAP 64 // TODO: add flag for this

typedef struct NumConstEntry {
  bool used;
  bool isFloat;
  union {
    int64_t i;
    double f;
  } key;
  uint32_t constIdx;
} NumConstEntry;

typedef struct NumConstTable {
  NumConstEntry *entries;
  size_t cap;
  size_t count;
} NumConstTable;

typedef struct Compiler {
  Chunk *chunk;
  Error **err;
  char *filename;
  char *sourcetext;
  LoopInfo *loop;

  Local locals[MAX_LOCALS];
  int localCount;
  bool isFunction; // false = top-level, no locals
  InternTable intern;
  NumConstTable numConsts;

  int doScopeBase; // first local slot of the innermost DO block
  int maxLocalCount;  

  Position posStart;
  Position posEnd;
  bool posDirty;

  const char* funcName;
  Object* funcObj;
  size_t funcParamCount;

  uint32_t *fastOpOffsets;
  size_t fastOpCount;
  size_t fastOpCap;
  bool hasTry;
  int tryDepth;
  int depth;
} Compiler;

Chunk* initChunk(void);
void chunkWrite(Chunk *c, uint8_t byte);
int chunkAddConst(Chunk *c, Object *obj); // returns index
void freeChunk(Chunk* chunk);

Compiler *initCompiler(Error **err, char *filename, char *sourcetext);
Chunk *compileAST(ASTNode *ast, Error **err, char *filename, char *sourcetext);
void disassembleChunk(Chunk* chunk, const char *name);

#endif // ARC_COMPILER_H
