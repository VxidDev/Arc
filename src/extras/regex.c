#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#include "common.h"

static Object *regex(Object **args, int mode) {
  int err;
  PCRE2_SIZE offset;
  int input = mode == 2 ? 2 : 1;
  for (int i = 0; i <= input; i++)
    REQUIRE(args[i]->type == OBJ_STRING, "Expected regular expression and text.");
  pcre2_code *re = pcre2_compile((PCRE2_SPTR)DATA(0), LEN(0), PCRE2_UTF | PCRE2_UCP,
                                 &err, &offset, NULL);
  REQUIRE(re, "Invalid regular expression.");
  pcre2_match_data *match = pcre2_match_data_create_from_pattern(re, NULL);
  PCRE2_SPTR text = (PCRE2_SPTR)DATA(input);
  size_t n = LEN(input);
  Object *out = NULL;
  if (!match) goto done;
  if (mode == 2) {
    size_t cap = 256;
    unsigned char *buf = malloc(cap);
    while (buf) {
      size_t len = cap;
      int rc = pcre2_substitute(re, text, n, 0, PCRE2_SUBSTITUTE_GLOBAL |
                 PCRE2_SUBSTITUTE_OVERFLOW_LENGTH, match, NULL,
                 (PCRE2_SPTR)DATA(1), LEN(1), buf, &len);
      if (rc >= 0) out = strn((char*)buf, len);
      free(buf);
      if (rc != PCRE2_ERROR_NOMEMORY || len <= cap || len > LIMIT) break;
      cap = len;
      buf = malloc(cap);
    }
  } else {
    List *matches = mode ? array() : NULL;
    size_t pos = 0;
    uint32_t flags = 0;
    for (;;) {
      int rc = pcre2_match(re, text, n, pos, flags, match, NULL);
      if (rc == PCRE2_ERROR_NOMATCH && flags && pos < n) {
        do { pos++; } while (pos < n && (text[pos] & 0xc0) == 0x80);
        flags = 0;
        continue;
      }
      if (rc < 0 && rc != PCRE2_ERROR_NOMATCH) { freeObject(OBJ(matches)); break; }
      if (!mode) { out = OBJ(initInt(rc >= 0)); break; }
      if (rc < 0) { out = OBJ(matches); break; }
      PCRE2_SIZE *v = pcre2_get_ovector_pointer(match);
      if (v[0] > v[1] || !push(matches, strn((char*)text+v[0], v[1]-v[0]))) {
        freeObject(OBJ(matches));
        break;
      }
      pos = v[1];
      flags = v[0] == v[1] ? PCRE2_NOTEMPTY_ATSTART | PCRE2_ANCHORED : 0;
    }
  }
done:
  pcre2_match_data_free(match);
  pcre2_code_free(re);
  return out ? out : FAIL("Regular expression failed or output too large.");
}
FN(matches) { return regex(args, 0); }
FN(findAll) { return regex(args, 1); }
FN(substitute) { return regex(args, 2); }

void init_regex(SymbolTable *table) {
  BIND("regex_match", matches, 2);
  BIND("regex_find_all", findAll, 2);
  BIND("regex_replace", substitute, 3);
}
