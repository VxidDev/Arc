#include "../../include/builtIns/typing.h"
#include "../../include/object.h"
#include "../../include/utils.h"

#include "../../include/memarena.h"

#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <inttypes.h>
#include <stdint.h>
#include <math.h>

Object* builtIn_typeof(Object** args, size_t argCount) {
  (void)argCount;
  
  if (args[0]->type != OBJ_INSTANCE) {
    char* objName = typeofobj(args[0]);
    return (Object*)initString(objName, strlen(objName));
  }

  char *objName = ((Instance*)args[0])->klass->name;
  return (Object*)initString(objName, strlen(objName));
}

Object* builtIn_to_int(Object** args, size_t argCount) {
  (void)argCount;

  Object* obj = args[0];
  
  bool isNum = (obj->type == OBJ_NUMBER_FLOAT || obj->type == OBJ_NUMBER_INT);

  if (!isNum && obj->type != OBJ_STRING) {
    char buf[256];

    snprintf(buf, sizeof(buf), "Expected 'float', 'int' or 'string' object, received '%s'.", typeofobj(obj));

    return (Object*)initProgramError(buf);
  }
  
  if (isNum) {
    Number* num = (Number*)obj;
    
    if (num->base.type == OBJ_NUMBER_INT) {
      return (Object*)initInt(num->as.i);
    }

    double f = num->as.f;
    if (!isfinite(f) || f < (double)INT64_MIN || f >= (double)INT64_MAX) {
      return (Object*)initProgramError("Numeric value out of range.");
    }

    return (Object*)initInt((int64_t)f);
  }

  char *s = ((String*)obj)->value;
  if (s[0] == '\0') {
    return (Object*)initProgramError("Invalid numeric value.");
  }

  char* end;

  errno = 0;

  int64_t val = (int64_t)strtoll(s, &end, 10);

  if (errno == ERANGE) {
    return (Object*)initProgramError("Numeric value out of range.");
  }

  if (end == s || *end != '\0') {
    return (Object*)initProgramError("Invalid numeric value.");
  }

  return (Object*)initInt(val);
}

#define MAX_TO_STRING_DEPTH 64

static Object* to_stringDepth(Object* arg0, int depth) {
  switch (arg0->type) {
    case OBJ_STRING: return (Object*)copyString((String*)arg0);

    case OBJ_NUMBER_INT: { 
      int64_t val = ((Number*)arg0)->as.i;

      size_t len = snprintf(NULL, 0, "%" PRId64, val);
      char *str = malloc(len + 1);

      if (!str) {
        return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
      }

      snprintf(str, len + 1, "%" PRId64, val);
      return (Object*)noCopyInitString(str, len);
    }
    
    case OBJ_NUMBER_FLOAT: {
      double val = ((Number*)arg0)->as.f;

      size_t len = snprintf(NULL, 0, "%f", val);
      char *str = malloc(len + 1);

      if (!str) {
        return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
      }

      snprintf(str, len + 1, "%f", val);
      return (Object*)noCopyInitString(str, len);
    }

    case OBJ_POINTER: {
      void* ptr = ((Pointer*)arg0)->ptr;
      int len = snprintf(NULL, 0, "<pointer 0x%" PRIxPTR ">", (uintptr_t)ptr);
      char *str = malloc((size_t)len + 1);

      if (!str) {
        return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
      }

      snprintf(str, (size_t)len + 1, "<pointer 0x%" PRIxPTR ">", (uintptr_t)ptr);
      return (Object*)noCopyInitString(str, (uint64_t)len);
    }

    case OBJ_LIST: {
      if (depth >= MAX_TO_STRING_DEPTH) {
        return (Object*)initString("[...]", 5);
      }

      List* list = (List*)arg0;

      size_t cap = 16;
      char* buf = malloc(cap);
      size_t len = 0;

      if (!buf) {
        return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
      }

      buf[len++] = '[';

      for (uint64_t i = 0; i < list->size; i++) {
        Object* elem = list->objects[i];

        Object* strObj = to_stringDepth(elem, depth + 1);

        if (!strObj || strObj->type == OBJ_ERROR) {
          free(buf);
          return strObj ? strObj : (Object*)initProgramError("Failed to convert object to string.");
        }

        String* s = (String*)strObj;

        size_t slen = s->len;

        if (len + slen + 4 < len) {
          free(buf);
          freeObject(strObj);
          return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
        }

        // grow buffer if needed
        if (len + slen + 2 + 2 >= cap) {
          while (len + slen + 2 + 2 >= cap) {
            if (cap > SIZE_MAX / 2) {
              free(buf);
              freeObject(strObj);
              return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
            }
            cap *= 2;
          }

          char* newBuf = realloc(buf, cap);

          if (!newBuf) {
            free(buf);
            freeObject(strObj);
            return (Object*)initProgramError("Failed to convert object to string: Out of memory.");
          }

          buf = newBuf;
        }

        memcpy(buf + len, s->value, slen);
        len += slen;

        freeObject(strObj);

        if (i + 1 < list->size) {
          buf[len++] = ',';
          buf[len++] = ' ';
        }
      }

      buf[len++] = ']';
      buf[len] = '\0';

      return (Object*)noCopyInitString(buf, len);
    }

    default: break;
  }
  
  char buf[256];

  snprintf(buf, sizeof(buf), "Conversion from type '%s' to type 'string' is not yet available.", typeofobj(arg0));

  return (Object*)initProgramError(buf);
}

Object* builtIn_to_string(Object** args, size_t argCount) {
  (void)argCount;
  return to_stringDepth(args[0], 0);
}
