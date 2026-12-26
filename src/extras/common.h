#pragma once
#include "builtIns/register.h"
#include <limits.h>
#include <stdlib.h>
#include <stdint.h>

#define FN(name) static Object *name(Object **args, size_t count __attribute__((unused)))
#define OBJ(p) ((Object*)(p))
#define FAIL(msg) OBJ(initProgramError((char*)(msg)))
#define STR(p) ((String*)(p))
#define LIST(p) ((List*)(p))
#define DATA(i) STR(args[i])->value
#define LEN(i) STR(args[i])->len
#define REQUIRE(ok,msg) do { if (!(ok)) return FAIL(msg); } while (0)
#define BIND(name, fn, n) registerBuiltin(table, name, fn, n)
#define LIMIT (32u * 1024 * 1024)

static inline bool textArg(Object *o) {
  return o->type == OBJ_STRING && !memchr(STR(o)->value, 0, STR(o)->len);
}
static inline Object *strn(const char *s, size_t n) {
  return OBJ(initString((char*)s, n));
}
static inline Object *str(const char *s) { return strn(s, strlen(s)); }
static inline List *array(void) {
  Object *dummy = NULL;
  return initList(&dummy, 0, 4);
}
// Takes ownership of value, including on failure.
static inline bool push(List *list, Object *value) {
  if (!value) return false;
  if (!list) { freeObject(value); return false; }
  if (list->size == list->capacity) {
    if (list->capacity > SIZE_MAX / sizeof(Object*) / 2) {
      freeObject(value);
      return false;
    }
    Object **p = realloc(list->objects, 2 * list->capacity * sizeof(*p));
    if (!p) { freeObject(value); return false; }
    list->objects = p;
    list->capacity *= 2;
  }
  list->objects[list->size++] = value;
  return true;
}

typedef struct { char *data; size_t len, cap; } Buffer;

static inline bool append(Buffer *b, const void *data, size_t len) {
  if (!len) return true;
  if (len > LIMIT - b->len) return false;
  if (b->len + len > b->cap) {
    size_t cap = b->cap ? b->cap : 128;
    while (cap < b->len + len) cap *= 2;
    char *p = realloc(b->data, cap);
    if (!p) return false;
    b->data = p;
    b->cap = cap;
  }
  memcpy(b->data + b->len, data, len);
  b->len += len;
  return true;
}
static inline Object *finish(Buffer *b) {
  Object *s = strn(b->data, b->len);
  free(b->data);
  *b = (Buffer){0};
  return s;
}

static inline Object *triple(Object *a, Object *b, Object *c) {
  List *out = array();
  bool ok = push(out, a);
  ok &= push(out, b);
  ok &= push(out, c);
  if (!ok) { freeObject(OBJ(out)); return NULL; }
  return OBJ(out);
}
