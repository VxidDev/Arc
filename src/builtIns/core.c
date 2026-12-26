#include "../../include/builtIns/register.h"
#include "../../include/builtIns/random.h"
#include <stdlib.h>

#define ERROR(msg) ((Object*)initProgramError(msg))
#define STR(i) ((String*)args[i])
#define INT(k) (((Number*)args[k])->as.i)
#define NATIVE(name) static Object *name(Object **args, size_t count)

static Object *checkStrings(Object **args, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (args[i]->type != OBJ_STRING) return ERROR("Expected string.");
  return NULL;
}

NATIVE(slice) {
  (void)count;
  if (args[0]->type != OBJ_STRING || args[1]->type != OBJ_NUMBER_INT ||
      args[2]->type != OBJ_NUMBER_INT || INT(1) < 0 || INT(2) < INT(1) ||
      (uint64_t)INT(2) > STR(0)->len)
    return ERROR("Expected substring(text, start, end) with 0 <= start <= end <= length.");
  return (Object*)initString(STR(0)->value + INT(1), INT(2) - INT(1));
}

static Object *asciiCase(Object *arg, int from, int to) {
  if (arg->type != OBJ_STRING) return ERROR("Expected string.");
  String *s = (String*)arg;
  String *out = initString(s->value, s->len);
  if (!out) return NULL;
  for (size_t i = 0; i < out->len; i++) {
    int offset = (unsigned char)out->value[i] - from;
    if (offset >= 0 && offset < 26) out->value[i] = to + offset;
  }
  return (Object*)out;
}

NATIVE(upper) { (void)count; return asciiCase(args[0], 'a', 'A'); }
NATIVE(lower) { (void)count; return asciiCase(args[0], 'A', 'a'); }

NATIVE(trim) {
  Object *err = checkStrings(args, count);
  if (err) return err;
  char *p = STR(0)->value;
  size_t n = STR(0)->len;
  const char *ws = " \t\r\n\v\f";
  while (n && *p && strchr(ws, *p)) { p++; n--; }
  while (n && p[n-1] && strchr(ws, p[n-1])) n--;
  return (Object*)initString(p, n);
}

static size_t locate(String *s, String *pattern, size_t start) {
  if (pattern->len <= s->len)
    for (size_t i = start; i <= s->len - pattern->len; i++)
      if (!memcmp(s->value + i, pattern->value, pattern->len)) return i;
  return SIZE_MAX;
}

NATIVE(compareStrings) {
  Object *err = checkStrings(args, count);
  if (err) return err;
  String *left = STR(0), *right = STR(1);
  size_t n = left->len < right->len ? left->len : right->len;
  int cmp = memcmp(left->value, right->value, n);
  if (!cmp) cmp = (left->len > right->len) - (left->len < right->len);
  return (Object*)initInt((cmp > 0) - (cmp < 0));
}

NATIVE(search) {
  Object *err = checkStrings(args, count);
  if (err) return err;
  size_t i = locate(STR(0), STR(1), 0);
  return (Object*)initInt(i == SIZE_MAX ? -1 : (int64_t)i);
}

NATIVE(replace) {
  Object *err = checkStrings(args, count);
  if (err) return err;
  String *s = STR(0), *old = STR(1), *sub = STR(2);
  if (!old->len) return ERROR("Empty search pattern.");
  size_t len = s->len, i, pos = 0;
  while ((i = locate(s, old, pos)) != SIZE_MAX) {
    len -= old->len;
    if (sub->len >= SIZE_MAX - len) return ERROR("Result too long.");
    len += sub->len;
    pos = i + old->len;
  }
  String *out = initString(NULL, len);
  if (!out) return NULL;
  char *p = out->value;
  pos = 0;
  while ((i = locate(s, old, pos)) != SIZE_MAX) {
    memcpy(p, s->value + pos, i - pos);
    p += i - pos;
    memcpy(p, sub->value, sub->len);
    p += sub->len;
    pos = i + old->len;
  }
  memcpy(p, s->value + pos, s->len - pos);
  return (Object*)out;
}

NATIVE(join) {
  (void)count;
  if (args[0]->type != OBJ_LIST || args[1]->type != OBJ_STRING)
    return ERROR("Expected join(strings, separator).");
  List *list = (List*)args[0];
  size_t len = 0;
  for (size_t i = 0; i < list->size; i++) {
    if (list->objects[i]->type != OBJ_STRING) return ERROR("Expected a list of strings.");
    size_t n = ((String*)list->objects[i])->len;
    if (n >= SIZE_MAX - len) return ERROR("Result too long.");
    len += n;
    if (i && STR(1)->len >= SIZE_MAX - len) return ERROR("Result too long.");
    if (i) len += STR(1)->len;
  }
  String *out = initString(NULL, len);
  if (!out) return NULL;
  char *p = out->value;
  for (size_t i = 0; i < list->size; i++) {
    String *s = (String*)list->objects[i];
    if (i) {
      memcpy(p, STR(1)->value, STR(1)->len);
      p += STR(1)->len;
    }
    memcpy(p, s->value, s->len);
    p += s->len;
  }
  return (Object*)out;
}

NATIVE(bucketIndex) {
  (void)count;
  if (args[1]->type != OBJ_NUMBER_INT || INT(1) <= 0) return ERROR("Invalid bucket count.");
  uint64_t h;
  if (args[0]->type == OBJ_STRING) h = hashStr(STR(0)->value, STR(0)->len);
  else if (args[0]->type == OBJ_NUMBER_INT) h = (uint64_t)INT(0);
  else return ERROR("Map keys must be integers or strings.");
  return (Object*)initInt(h % (uint64_t)INT(1));
}

NATIVE(seed) {
  (void)count;
  if (args[0]->type != OBJ_NUMBER_INT) return ERROR("Expected integer seed.");
  pcg32srandom(INT(0), 1);
  return initNull();
}

NATIVE(pathJoin) {
  Object *err = checkStrings(args, count);
  if (err) return err;
  size_t len = 0;
  for (size_t i = 0; i < count; i++) {
    if (STR(i)->len >= SIZE_MAX - len - 1) return ERROR("Path too long.");
    len += STR(i)->len + 1;
  }
  char *path = malloc(len);
  if (!path) return NULL;
  size_t used = 0;
  for (size_t i = 0; i < count; i++) {
    String *part = STR(i);
    if (!part->len) continue;
    if (part->value[0] == '/') used = 0;
    if (used && path[used-1] != '/') path[used++] = '/';
    memcpy(path + used, part->value, part->len);
    used += part->len;
  }
  String *out = initString(path, used);
  free(path);
  return (Object*)out;
}

void initCoreModule(SymbolTable *table) {
  NativeFunction *fn = initNativeFunction("path_join", pathJoin, 1, true);
  setTable(table, internIdentifier("path_join", 9), VAL_OBJ((Object*)fn));
  freeObject((Object*)fn);
  registerBuiltin(table, "substring", slice, 3);
  registerBuiltin(table, "upper", upper, 1);
  registerBuiltin(table, "lower", lower, 1);
  registerBuiltin(table, "trim", trim, 1);
  registerBuiltin(table, "string_compare", compareStrings, 2);
  registerBuiltin(table, "string_index", search, 2);
  registerBuiltin(table, "replace", replace, 3);
  registerBuiltin(table, "join", join, 2);
  registerBuiltin(table, "_bucket_index", bucketIndex, 2);
  registerBuiltin(table, "seed", seed, 1);
}
