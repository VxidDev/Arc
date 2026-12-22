#include "../include/token.h"
#include "../include/position.h"

#include <stdlib.h>
#include <string.h>

Token initToken(TokType type, void* value, Position start, Position end) {
  Token token = { .type = type, .start = start, .end = end};

  switch (type) {
    case TOK_INT: token.val.i = *(int64_t*)value; break;
    case TOK_FLOAT: token.val.f = *(double*)value; break;
    default: token.val.s = (char*)value; break;
  }

  return token;
}
