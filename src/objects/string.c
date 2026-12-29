#include "../../include/object.h"
#include "../../include/utils.h"

#include "../../include/mempool.h"
#include "../../include/memarena.h"

#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "../../include/object.h"
#include "../../include/utils.h"

#include "../../include/mempool.h"
#include "../../include/memarena.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
  char *str;
  uint64_t len;
} IdentifierEntry;

typedef struct {
  IdentifierEntry *entries;
  size_t count;
  size_t capacity;
} IdentifierTable;

static IdentifierTable globalIdentifierTable;

static char* identifierTableFind(IdentifierTable* table, const char* value, uint64_t len, uint32_t hash) {
  if (table->capacity == 0) return NULL;

  uint32_t index = hash & (table->capacity - 1);
  for (;;) {
    IdentifierEntry* entry = &table->entries[index];
    if (entry->str == NULL) return NULL;
    if (entry->len == len && memcmp(entry->str, value, len) == 0) {
      return entry->str;
    }

    index = (index + 1) & (table->capacity - 1);
  }
}

static void identifierTableResize(IdentifierTable* table, size_t newCapacity) {
  IdentifierEntry* entries = arenaAlloc(objectArena, sizeof(IdentifierEntry) * newCapacity);
  if (!entries) return;

  for (size_t i = 0; i < newCapacity; i++) {
    entries[i].str = NULL;
    entries[i].len = 0;
  }

  for (size_t i = 0; i < table->capacity; i++) {
    IdentifierEntry entry = table->entries[i];
    if (entry.str == NULL) continue;

    uint32_t hash = hashStr(entry.str, entry.len);
    uint32_t index = hash & (newCapacity - 1);
    for (;;) {
      if (entries[index].str == NULL) {
        entries[index] = entry;
        break;
      }
      index = (index + 1) & (newCapacity - 1);
    }
  }

  table->entries = entries;
  table->capacity = newCapacity;
}

static void identifierTableAdd(IdentifierTable* table, char* identifier, uint64_t len, uint32_t hash) {
  if (table->count + 1 > table->capacity * 0.75) {
    size_t newCapacity = table->capacity < 8 ? 8 : table->capacity * 2;
    identifierTableResize(table, newCapacity);
    if (table->capacity == 0) return;
  }

  uint32_t index = hash & (table->capacity - 1);
  for (;;) {
    IdentifierEntry* entry = &table->entries[index];
    if (entry->str == NULL) {
      entry->str = identifier;
      entry->len = len;
      table->count++;
      return;
    }

    index = (index + 1) & (table->capacity - 1);
  }
}

char* internIdentifier(const char* value, uint64_t len) {
  uint32_t hash = hashStr(value, len);
  char* interned = identifierTableFind(&globalIdentifierTable, value, len, hash);
  if (interned) return interned;

  if (len == UINT64_MAX) return NULL;
  char* identifier = arenaAlloc(stringArena, (size_t)len + 1);
  if (!identifier) return NULL;

  if (len > 0 && value) memcpy(identifier, value, (size_t)len);
  identifier[len] = '\0';
  identifierTableAdd(&globalIdentifierTable, identifier, len, hash);
  return identifier;
}

String *initStringBuffer(size_t initialCapacity) {
  String* str = poolAlloc(stringPool);
  if (!str) return NULL;

  size_t cap = initialCapacity ? initialCapacity : 16;

  if (cap == SIZE_MAX) {
    poolFree(stringPool, str);
    return NULL;
  }

  str->value = malloc(cap + 1);

  if (!str->value) {
    poolFree(stringPool, str);
    return NULL;
  }

  str->value[0] = '\0';
  str->base.type = OBJ_STRING;
  str->base.isStatic = false;
  str->base.refCount = 1;
  str->len = 0;
  str->capacity = cap;
  str->isBuffer = true;
  str->ownsValue = true;
  str->finished = false;

  return str;
}

String *initString(char *value, uint64_t len) {
  String* str = poolAlloc(stringPool);

  if (!str) return NULL;

  if (len == UINT64_MAX) {
    poolFree(stringPool, str);
    return NULL;
  }

  str->value = malloc((size_t)len + 1);

  if (!str->value) {
    poolFree(stringPool, str);
    return NULL;
  }
  
  if (len > 0 && value) memcpy(str->value, value, (size_t)len);
  str->value[len] = '\0';
  
  str->base.type = OBJ_STRING;
  str->base.isStatic = false;
  str->base.refCount = 1;

  str->len = len;
  str->capacity = len;
  str->isBuffer = false;
  str->ownsValue = true;
  str->finished = false;

  return str;
}

String *noCopyInitString(char *value, uint64_t len) {
  String* str = poolAlloc(stringPool);

  if (!str) {
    free(value);
    return NULL;
  }

  str->value = value;
 
  str->base.type = OBJ_STRING;
  str->base.isStatic = false;
  str->base.refCount = 1;

  str->len = len;
  str->capacity = len;
  str->isBuffer = false;
  str->ownsValue = true;
  str->finished = false;

  return str;
}

String *initStringConst(char *value, uint64_t len) {
  String* str = poolAlloc(stringPool);

  if (!str) return NULL;

  str->value = value;
  str->base.type = OBJ_STRING;
  str->base.isStatic = true;
  str->base.refCount = 1;

  str->len = len;
  str->capacity = len;
  str->isBuffer = false;
  str->ownsValue = false;
  str->finished = false;

  return str;
}

/*
 * One-character strings are extremely common (indexing, for-in over strings,
 * char_to_string). Cache all 256 byte values as immutable static strings.
 */
String *getCharString(unsigned char c) {
  static String cache[256];
  static char values[256][2];
  static bool initialized = false;

  if (!initialized) {
    for (int i = 0; i < 256; i++) {
      values[i][0] = (char)i;
      values[i][1] = '\0';

      cache[i].base.type = OBJ_STRING;
      cache[i].base.isStatic = true;
      cache[i].base.refCount = 1;
      cache[i].value = values[i];
      cache[i].len = 1;
      cache[i].capacity = 1;
      cache[i].hash = 0;
      cache[i].isBuffer = false;
      cache[i].ownsValue = false;
      cache[i].finished = false;
    }

    initialized = true;
  }

  return &cache[c];
}

String *copyString(String *str) {
  if (!str) return NULL;
  return initString(str->value, str->len);
}

String *addString(String *dest, const String *src) {
  if (!dest || !src) return NULL;
  if (dest->len > SIZE_MAX - src->len) return NULL;

  size_t lenDest = dest->len;
  size_t lenSrc = src->len;
  size_t total = lenDest + lenSrc;

  if (total > SIZE_MAX - 2) return NULL;

  bool shared = dest->base.isStatic || dest->base.refCount > 1;
 
  if (shared || total > dest->capacity) {
    String *res = poolAlloc(stringPool);
    if (!res) return NULL;
    
    size_t newCap = total > SIZE_MAX / 2 ? total + 1 : total * 2;
    char *buf = malloc(newCap + 1);

    if (!buf) {
      poolFree(stringPool, res);
      return NULL;
    }

    if (lenDest > 0) memcpy(buf, dest->value, lenDest);
    if (lenSrc > 0) memcpy(buf + lenDest, src->value, lenSrc);
    buf[total] = '\0';

    res->value = buf;
    res->base.type = OBJ_STRING;
    res->base.isStatic = false;
    res->base.refCount = 1;
    res->len = total;
    res->capacity = newCap;
    res->isBuffer = false;
    res->ownsValue = true;
    res->finished = false;

    return res;
  }
  
  if (lenSrc > 0) memcpy(dest->value + lenDest, src->value, lenSrc);
  dest->len = total;
  dest->value[total] = '\0';

  return dest;
}

String *mulString(String *dest, const Number *src) {
  if (!dest || !src || !dest->value) return NULL;

  int64_t times = src->as.i;
  if (times <= 0) return initString("", 0);

  size_t len = dest->len;
  if (len == 0) return initString("", 0);
  if ((uint64_t)times > (SIZE_MAX - 1) / len) return NULL;
  size_t total = len * (size_t)times;

  bool shared = dest->base.isStatic || dest->base.refCount > 1;
  
  if (shared || total > dest->capacity) {
    String *res = poolAlloc(stringPool);
    if (!res) return NULL;

    char *buf = malloc(total + 1);

    if (!buf) {
      poolFree(stringPool, res);
      return NULL;
    }

    char *p = buf;
    
    for (int64_t i = 0; i < times; i++, p += len)
      memcpy(p, dest->value, len);

    *p = '\0';

    res->value = buf;
    res->base.type = OBJ_STRING;
    res->base.isStatic = false;
    res->base.refCount = 1;
    res->len = total;
    res->capacity = total;
    res->isBuffer = false;
    res->ownsValue = true;
    res->finished = false;

    return res;
  }
  
  char *p = dest->value + len;

  for (int64_t i = 1; i < times; i++, p += len)
    memcpy(p, dest->value, len);
  
  dest->value[total] = '\0';
  dest->len = total;

  return dest;
}
