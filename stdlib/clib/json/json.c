#include "../../../include/utils.h"

#include <stdlib.h>
#include <errno.h>
#include <string.h>

typedef enum ARCJSON_TOKEN {
  ARCJSON_TOK_LCURLBRACK,
  ARCJSON_TOK_RCURLBRACK,
  ARCJSON_TOK_COLON,
  ARCJSON_TOK_COMMA,
  ARCJSON_TOK_INT, 
  ARCJSON_TOK_STRING,
  ARCJSON_END 
} ARCJSON_TOKEN;

typedef struct ArcJsonToken {
  size_t type;

  union {
    struct s { char *s; size_t len; } s;
    int64_t i;
  } val;
} ArcJsonToken;

typedef enum ARCJSON_VALUE {
  ARCJSON_STRING,
  ARCJSON_INT,
  ARCJSON_OBJ
} ARCJSON_VALUE;

typedef struct ArcJsonLexer {
  String* s;
  ArcJsonToken currentTok;
  size_t cursor;
  int depth;
} ArcJsonLexer;

#define ARCJSON_MAX_DEPTH 1024

const char *arcTokenRepr(ArcJsonToken tok) {
  switch (tok.type) {
    case ARCJSON_TOK_LCURLBRACK: return "LCURLBRACK";
    case ARCJSON_TOK_RCURLBRACK: return "RCURLBRACK";
    case ARCJSON_TOK_STRING: return "STRING";
    case ARCJSON_TOK_COLON: return "COLON";
    case ARCJSON_TOK_INT: return "INT";
    case ARCJSON_TOK_COMMA: return "COMMA";
    case ARCJSON_END: return "END";
    default: return "UNKNOWN";
  }
}

Object* arcJson_parseValue(ArcJsonLexer *lexer);
ArcJsonToken arcJson_getNextToken(ArcJsonLexer* lexer); 

Object* arcJson_parseObject(ArcJsonLexer *lexer) { 
  size_t size = 0;
  size_t capacity = 8;
  Object* k = NULL;
  Object* v = NULL;
  Object* error = NULL;

  if (++lexer->depth > ARCJSON_MAX_DEPTH) {
    return (Object*)initProgramError("JSON is nested too deeply.");
  }

  Object** objects = malloc(sizeof(Object*) * capacity);

  if (!objects) {
    return (Object*)initProgramError("Failed to parse JSON. (Memory Error)");
  }

  ArcJsonToken current = arcJson_getNextToken(lexer); // first key or '}'
  
  while (current.type != ARCJSON_END && current.type != ARCJSON_TOK_RCURLBRACK) {
    if (current.type != ARCJSON_TOK_STRING) {
      error = (Object*)initProgramError("Key must be a string.");
      goto fail;
    }

    k = (Object*)initString(current.val.s.s, current.val.s.len); 
    if (!k) goto fail;

    current = arcJson_getNextToken(lexer); // consumes colon 

    if (current.type != ARCJSON_TOK_COLON) {
      error = (Object*)initProgramError("Expected ':'.");
      goto fail;
    }
 
    v = arcJson_parseValue(lexer); // consumes value 

    if (!v || v->type == OBJ_ERROR) {
      error = v;
      v = NULL;
      goto fail;
    }

    if (size >= capacity) {
      void* tmp = realloc(objects, sizeof(Object*) * capacity * 2);
      if (!tmp) goto fail;

      capacity *= 2;
      objects = tmp;
    }
  
    Object *kv[2] = {k, v};
    List* l = initList(kv, 2, 2);
    if (!l) goto fail;

    objects[size++] = (Object*)l;
    k = NULL;
    v = NULL;
    
    current = arcJson_getNextToken(lexer);

    if (current.type == ARCJSON_TOK_COMMA) {
      current = arcJson_getNextToken(lexer);
    }
  }

  if (current.type != ARCJSON_TOK_RCURLBRACK) {
    error = (Object*)initProgramError("Expected '}'.");
    goto fail;
  }
   
  Object* obj = (Object*)initList(objects, size, capacity);
  free(objects);
  lexer->depth--;

  return obj;

fail:
  freeObject(k);
  freeObject(v);
  for (size_t i = 0; i < size; i++) freeObject(objects[i]);
  free(objects);

  return error ? error : (Object*)initProgramError("Failed to parse JSON. (Memory Error)");
}

Object* arcJson_parseValue(ArcJsonLexer* lexer) {
  ArcJsonToken current = arcJson_getNextToken(lexer);

  if (current.type == ARCJSON_TOK_STRING) {
    Object* o = (Object*)initString(current.val.s.s, current.val.s.len);
    return o;
  }

  if (current.type == ARCJSON_TOK_INT) {
    Object* o = (Object*)initInt(current.val.i);
    return o;
  }

  if (current.type == ARCJSON_TOK_LCURLBRACK) { 
    return arcJson_parseObject(lexer); 
  }
  
  char buf[96];
  snprintf(buf, sizeof(buf), "Invalid JSON value. (Token type: %s)", arcTokenRepr(current));
  return (Object*)initProgramError(buf);
}

ArcJsonToken arcJson_getNextToken(ArcJsonLexer* lexer) { 
  ARCJSON_TOKEN type = ARCJSON_END;
  void* value = NULL;
  size_t len = 0;
  
  char *s = lexer->s->value;
  size_t total = (size_t)lexer->s->len;
  
  while (lexer->cursor < total && (unsigned char)s[lexer->cursor] <= ' ') lexer->cursor++;

  if (lexer->cursor >= total) {
    return (ArcJsonToken){ARCJSON_END, {.i = 0}};
  }

  switch (s[lexer->cursor++]) {
    case '{': type = ARCJSON_TOK_LCURLBRACK; goto end;
    case '}': type = ARCJSON_TOK_RCURLBRACK; goto end;
    case ':': type = ARCJSON_TOK_COLON; goto end;
    case ',': type = ARCJSON_TOK_COMMA; goto end;  
    case '\"': {
      size_t start = lexer->cursor;
      char *closing = memchr(s + start, '\"', total - start);
      if (!closing) {
        lexer->cursor = total;
        return (ArcJsonToken){ARCJSON_END, {.i = 0}};
      }
      len = (size_t)(closing - (s + start));
      *closing = '\0';
      
      lexer->cursor = (size_t)(closing - s) + 1;

      type = ARCJSON_TOK_STRING;
      value = &s[start];
      goto end;
    }

    case '0' ... '9': {
      char *start = &s[lexer->cursor - 1];
      char *endptr;

      errno = 0;
      int64_t num = strtoll(start, &endptr, 10);

      if (endptr == start) {
        lexer->cursor++;
        goto end;
      }


      if (errno == ERANGE || (*endptr != '\0' && *endptr != '}' && *endptr != ']' && *endptr != ',' && *endptr > ' ')) {
        return (ArcJsonToken){ARCJSON_END, {.i = 0}};
      }

      lexer->cursor = (size_t)(endptr - s);
      
      type = ARCJSON_TOK_INT;
      value = (void*)(uintptr_t)num;
    }
  }
  
  end:
     return type == ARCJSON_TOK_INT ? (ArcJsonToken){type, .val = {.i = (int64_t)(uintptr_t)value}} : (ArcJsonToken){type, {.s = { value, len}}};
}

Object* arcJson_loads(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_STRING, 1);
  if (err) return err;
  
  String* jsonString = (String*)args[0];
  String* copiedString = initString(jsonString->value, jsonString->len);

  ArcJsonLexer lexer = (ArcJsonLexer){copiedString, {0}, 0, 0};
 
  Object* map = arcJson_parseValue(&lexer);
  
  freeObject((Object*)copiedString);

  return map;
}
