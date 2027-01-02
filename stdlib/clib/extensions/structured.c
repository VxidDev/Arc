#include "common.h"
#include "symbol-table.h"
#include <json-c/json_tokener.h>
#include <json-c/json_object_iterator.h>
#include <math.h>
#include "tomlc17.h"

// Arc unboxes scalar booleans as integers. Preserve nested boolean values.
static Number yes = { .base = { .type = OBJ_NUMBER_INT, .isStatic = true }, .as.i = 1 };
static Number no = { .base = { .type = OBJ_NUMBER_INT, .isStatic = true }, .as.i = 0 };

static Object *pair(const char *key, size_t n, Object *value) {
  List *p = array();
  bool ok = push(p, strn(key,n));
  ok &= push(p, value);
  if (!ok) { freeObject(OBJ(p)); return NULL; }
  return OBJ(p);
}

// Use Arc's JSONMap for objects, including empty tables. Arrays remain plain lists.
static Object *mapping(Class *klass, List *pairs) {
  Instance *map = initInstance(klass, NULL);
  if (map) {
    setTableLocal(map->fields, internIdentifier("kv_pairs", 8), VAL_OBJ(OBJ(pairs)));
    setTableLocal(map->fields, internIdentifier("length", 6), VAL_INT(pairs->size));
  }
  freeObject(OBJ(pairs));
  return OBJ(map);
}

static Object *decode(json_object *j, Class *klass) {
  List *result;
  switch (json_object_get_type(j)) {
    case json_type_null: return initNull();
    case json_type_boolean: return json_object_get_boolean(j) ? OBJ(&yes) : OBJ(&no);
    case json_type_int:
      if (json_object_get_uint64(j) > INT64_MAX) return NULL;
      return OBJ(initInt(json_object_get_int64(j)));
    case json_type_double: {
      double d = json_object_get_double(j);
      return isfinite(d) ? OBJ(initFloat(d)) : NULL;
    }
    case json_type_string: return strn(json_object_get_string(j), json_object_get_string_len(j));
    case json_type_array:
      result = array();
      for (size_t i = 0; i < json_object_array_length(j); i++)
        if (!push(result, decode(json_object_array_get_idx(j,i), klass))) goto failed;
      return OBJ(result);
    case json_type_object: {
      result = array();
      if (!result) return NULL;
      struct json_object_iterator it = json_object_iter_begin(j), end = json_object_iter_end(j);
      for (; !json_object_iter_equal(&it,&end); json_object_iter_next(&it)) {
        const char *key = json_object_iter_peek_name(&it);
        Object *value = decode(json_object_iter_peek_value(&it), klass);
        if (!push(result, pair(key, strlen(key), value))) goto failed;
      }
      return mapping(klass, result);
    }
    default: return NULL;
  }
failed:
  freeObject(OBJ(result));
  return NULL;
}

FN(parseJson) {
  REQUIRE(args[1]->type == OBJ_CLASS, "Expected map class.");
  REQUIRE(textArg(args[0]) && LEN(0) < INT_MAX, "Expected JSON text.");
  struct json_tokener *tok = json_tokener_new_ex(100);
  if (!tok) return NULL;
  json_tokener_set_flags(tok, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
  json_object *j = json_tokener_parse_ex(tok, DATA(0), LEN(0)+1);
  enum json_tokener_error err = json_tokener_get_error(tok);
  json_tokener_free(tok);
  Object *result = err == json_tokener_success ? decode(j, (Class*)args[1]) : FAIL(json_tokener_error_desc(err));
  json_object_put(j);
  return result ? result : FAIL("JSON value out of range.");
}

static bool validPair(Object *p) {
  return p->type == OBJ_LIST && LIST(p)->size == 2 && textArg(LIST(p)->objects[0]);
}

FN(makeObject) {
  REQUIRE(args[1]->type == OBJ_CLASS, "Expected map class.");
  REQUIRE(args[0]->type == OBJ_LIST, "Expected list of pairs.");
  List *input = LIST(args[0]);
  List *out = array();
  if (!out) return NULL;
  for (size_t i = 0; i < input->size; i++) {
    Object *p = input->objects[i];
    if (!validPair(p) || !push(out, copyObject(p))) {
      freeObject(OBJ(out));
      return FAIL("Expected key/value pairs with string keys.");
    }
  }
  return mapping((Class*)args[1], out);
}

static bool encode(Object *v, json_object **out, int depth) {
  if (depth > 100) return false;
  if (v == OBJ(&yes) || v == OBJ(&no)) {
    *out = json_object_new_boolean(v == OBJ(&yes));
    return *out != NULL;
  }
  switch (v->type) {
    case OBJ_NULL: *out = NULL; return true;
    case OBJ_NUMBER_INT: *out = json_object_new_int64(((Number*)v)->as.i); break;
    case OBJ_NUMBER_FLOAT:
      if (!isfinite(((Number*)v)->as.f)) return false;
      *out = json_object_new_double(((Number*)v)->as.f);
      break;
    case OBJ_STRING:
      if (STR(v)->len > INT_MAX) return false;
      *out = json_object_new_string_len(STR(v)->value, STR(v)->len);
      break;
    case OBJ_INSTANCE:
    case OBJ_LIST: {
      bool isMap = v->type == OBJ_INSTANCE;
      if (isMap) {
        Instance *map = (Instance*)v;
        if (strcmp(map->klass->name, "JSONMap")) return false;
        Value pairs = getTableLocal(map->fields, internIdentifier("kv_pairs", 8));
        if (!IS_OBJ(pairs) || AS_OBJ(pairs)->type != OBJ_LIST) return false;
        v = AS_OBJ(pairs);
      }
      List *l = LIST(v);
      json_object *container = isMap ? json_object_new_object() : json_object_new_array();
      if (!container) return false;
      for (size_t i = 0; i < l->size; i++) {
        Object *item = l->objects[i];
        char *key = NULL;
        if (isMap) {
          if (!validPair(item)) { json_object_put(container); return false; }
          key = STR(LIST(item)->objects[0])->value;
          item = LIST(item)->objects[1];
        }
        json_object *child = NULL;
        if (!encode(item,&child,depth+1)) { json_object_put(container); return false; }
        int rc = key ? json_object_object_add(container,key,child)
                     : json_object_array_add(container,child);
        if (rc < 0) {
          json_object_put(child);
          json_object_put(container);
          return false;
        }
      }
      *out = container;
      break;
    }
    default: return false;
  }
  return *out != NULL;
}

FN(writeJson) {
  json_object *j = NULL;
  REQUIRE(encode(args[0], &j, 0), "Invalid or deeply nested JSON value.");
  const char *s = json_object_to_json_string_ext(j, JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOSLASHESCAPE);
  Object *result = s ? str(s) : NULL;
  json_object_put(j);
  return result;
}

static Object *tomlDate(toml_datum_t d) {
  char s[96] = {0};
  if (d.type != TOML_TIME)
    snprintf(s,sizeof s,"%04d-%02d-%02d",d.u.ts.year,d.u.ts.month,d.u.ts.day);
  if (d.type != TOML_DATE) {
    size_t n = strlen(s);
    snprintf(s+n,sizeof s-n,"%s%02d:%02d:%02d",n ? "T" : "",
             d.u.ts.hour,d.u.ts.minute,d.u.ts.second);
    n = strlen(s);
    if (d.u.ts.usec) snprintf(s+n,sizeof s-n,".%06d",d.u.ts.usec);
    if (d.type == TOML_DATETIMETZ) {
      n = strlen(s);
      int tz = d.u.ts.tz;
      snprintf(s+n,sizeof s-n,"%c%02d:%02d",tz < 0 ? '-' : '+',abs(tz)/60,abs(tz)%60);
    }
  }
  return str(s);
}

static Object *convertToml(toml_datum_t d, int depth, Class *klass) {
  if (depth > 100) return NULL;
  switch (d.type) {
    case TOML_STRING: return strn(d.u.str.ptr, d.u.str.len);
    case TOML_INT64: return OBJ(initInt(d.u.int64));
    case TOML_FP64: return OBJ(initFloat(d.u.fp64));
    case TOML_BOOLEAN: return d.u.boolean ? OBJ(&yes) : OBJ(&no);
    case TOML_DATE: case TOML_TIME: case TOML_DATETIME: case TOML_DATETIMETZ:
      return tomlDate(d);
    case TOML_TABLE: case TOML_ARRAY: {
      List *list = array();
      if (!list) return NULL;
      bool isMap = d.type == TOML_TABLE;
      int n = isMap ? d.u.tab.size : d.u.arr.size;
      for (int i = 0; i < n; i++) {
        Object *v = convertToml(isMap ? d.u.tab.value[i] : d.u.arr.elem[i], depth+1, klass);
        if (isMap) v = pair(d.u.tab.key[i], d.u.tab.len[i], v);
        if (!push(list,v)) { freeObject(OBJ(list)); return NULL; }
      }
      return isMap ? mapping(klass, list) : OBJ(list);
    }
    default: return NULL;
  }
}

FN(parseToml) {
  REQUIRE(args[1]->type == OBJ_CLASS, "Expected map class.");
  REQUIRE(textArg(args[0]) && LEN(0) < INT_MAX, "Expected TOML text.");
  toml_result_t result = toml_parse(DATA(0), LEN(0));
  Object *out = result.ok ? convertToml(result.toptab,0,(Class*)args[1]) : FAIL(result.errmsg);
  toml_free(result);
  return out ? out : FAIL("TOML nesting too deep.");
}
