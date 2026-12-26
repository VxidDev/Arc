#include "../include/object.h"
#include "../include/symbol-table.h"
#include "../include/vm.h"

#include "../include/token.h"
#include "../include/utils.h"
#include "../include/repl/repl.h"

#include <stddef.h>
#include <stdlib.h>

#include "../include/builtIns.h"
#include "../include/mempool.h"

const NativeModuleEntry* stdlibModules[] = {
  &(NativeModuleEntry){ "__core", initCoreModule },
  &(NativeModuleEntry){ "__platform", initPlatformModule },
#ifdef ARC_EXTRAS
  &(NativeModuleEntry){ "__extras_regex", init_regex },
  &(NativeModuleEntry){ "__extras_csv", init_csv },
  &(NativeModuleEntry){ "__extras_base64", init_base64 },
  &(NativeModuleEntry){ "__extras_uuid", init_uuid },
  &(NativeModuleEntry){ "__extras_json", init_json },
  &(NativeModuleEntry){ "__extras_toml", init_toml },
  &(NativeModuleEntry){ "__extras_sqlite", init_sqlite },
  &(NativeModuleEntry){ "__extras_process", init_process },
  &(NativeModuleEntry){ "__extras_http", init_http },
  &(NativeModuleEntry){ "__extras_compression", init_compression },
#endif
  &(NativeModuleEntry){ "__sys", initSysModule }, 
  &(NativeModuleEntry){ "__time", initTimeModule },
  
  #ifndef ARC_EXCLUDE_CTOOLS
  &(NativeModuleEntry){ "__c_tools", initCTools },
  #endif // ARC_EXCLUDE_CTOOLS
  
  &(NativeModuleEntry){ "__random", initRandomModule },

  &(NativeModuleEntry){ "__lib_tools", initLibtools }, NULL 
};

static Object nullSingleton = { .type = OBJ_NULL, .isStatic = true };

Object* initNull(void) {
  return &nullSingleton;
}

Object* copyObject(Object* obj) {
  if (!obj) return NULL;
  if (obj->isStatic) return obj;
  
  switch (obj->type) {
    case OBJ_NUMBER_INT:
    case OBJ_NUMBER_FLOAT:
      return (Object*)copyNumber((Number*)obj);
    case OBJ_STRING:
      /* Strings are reference-counted and copy-on-write. */
      obj->refCount++;
      return obj;
    case OBJ_FUNCTION:
      obj->refCount++;
      return obj;
    case OBJ_LIST:
    case OBJ_INSTANCE:
      obj->refCount++;
      return obj;
    case OBJ_FILE:
      return (Object*)copyFile((File*)obj);
    case OBJ_POINTER:
      obj->refCount++;
      return obj;
    default: 
      return obj;
  }
}

void freeObject(Object* obj) {
  if (!obj || obj->isStatic) return;
  
  switch (obj->type) {
    case OBJ_NUMBER_INT:
    case OBJ_NUMBER_FLOAT:
      poolFree(numberPool, obj);
      return;

    case OBJ_STRING: {
      String* s = (String*)obj;
      if (s->base.refCount > 1) {
        s->base.refCount--;
        return;
      }
      if (s->ownsValue && s->value) free(s->value);
      poolFree(stringPool, obj); 
      return;
    }
 
    case OBJ_FUNCTION: {
      Function* f = (Function*)obj;
      if (f->base.refCount > 1) {
        f->base.refCount--;
        return;
      }
      if (f->chunk)
        freeChunk(f->chunk);

      poolFree(functionPool, obj);
      return;
    }

    case OBJ_RETURN: {
      freeObject(((Return*)obj)->value);
      free(obj);
      return;
    }
 
    case OBJ_ERROR:
    case OBJ_FILE: 
    case OBJ_CONTINUE:
    case OBJ_MODULE:
    case OBJ_BREAK: {
      free(obj);
      return;
    }

    case OBJ_INSTANCE: {
      Instance* inst = (Instance*)obj;
      if (--inst->base.refCount > 0) break;

      freeTable(inst->fields);
      poolFree(instancePool, inst);
      return;
    }

    case OBJ_POINTER: {
      Pointer* pointer = (Pointer*)obj;
      if (--pointer->base.refCount > 0) return;

      if (pointer->cleanup && pointer->ptr)
        pointer->cleanup(pointer->ptr);
      poolFree(pointerPool, obj);
      return;
    }
    
    case OBJ_LIST: {
      List* list = (List*)obj;
      if (--list->base.refCount > 0) return;
      
      for (uint64_t i = 0; i < list->size; i++) {
        Object* elem = list->objects[i];

        if (elem && !elem->isStatic) {
          if (elem->type == OBJ_NUMBER_INT || elem->type == OBJ_NUMBER_FLOAT)
            poolFree(numberPool, elem);
          else
            freeObject(elem);
        }
      }

      free(list->objects);
      free(list);

      return;
    }

    default: return;
  }
}

// only used for full program teardown
void forceFreeObject(Object* obj) {
  if (!obj) return;

  if (obj->type == OBJ_INSTANCE) {
    Instance* inst = (Instance*)obj;
    if (inst->fields) freeTable(inst->fields);
    poolFree(instancePool, inst);
    return;
  }

  if (obj->type == OBJ_LIST) {
    List* list = (List*)obj;

    for (uint64_t i = 0; i < list->size; i++)
      forceFreeObject(list->objects[i]);

    free(list->objects);
    free(list);

    return;
  }

  if (obj->type == OBJ_NATIVE_FUNCTION) {
    poolFree(nativeFuncPool, obj);
    return;
  }

  if (obj->type == OBJ_POINTER) {
    freeObject(obj);
    return;
  }
  
  freeValue(VAL_OBJ(obj));
}
