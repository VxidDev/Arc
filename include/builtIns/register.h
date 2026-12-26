#pragma once
#include "../builtIns.h"
#include "../utils.h"
#include <string.h>

static inline void registerBuiltin(SymbolTable *table, char *name, NativeFunc f, size_t arity) {
  NativeFunction *fn = initNativeFunction(name, f, arity, false);
  setTable(table, internIdentifier(name, strlen(name)), VAL_OBJ((Object*)fn));
  freeObject((Object*)fn);
}
