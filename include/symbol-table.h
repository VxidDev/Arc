#ifndef SYMBOL_TABLE_H
#define SYMBOL_TABLE_H

#include "object.h"
#include "value.h"

typedef struct Symbol {
  char *name;
  Value value;
  bool isMutable;
  bool isReference;
  const char *declSource;  // source text and offset of the declaration,
  uint32_t declOffset;     // used to recognise the same constant running again
  struct Symbol *next;
} Symbol;

typedef struct SymbolTable {
  Symbol **buckets;
  size_t capacity;
  size_t count;
  struct SymbolTable *parent;
} SymbolTable;

SymbolTable *createTable(size_t capacity, SymbolTable *parent);
bool setTable(SymbolTable *table, char *name, Value value);
bool declareTable(SymbolTable *table, char *name, Value value, bool isMutable, bool isReference, const char *declSource, uint32_t declOffset);
Value getTable(SymbolTable *table, const char *name);
void removeSymbol(SymbolTable *table, const char *name);
void freeTable(SymbolTable *table);

void setTableLocal(SymbolTable *table, char *name, Value value);
Value getTableLocal(SymbolTable *table, const char *name);

#endif // SYMBOL_TABLE_H
