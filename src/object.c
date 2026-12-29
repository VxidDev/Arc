#include "../include/object.h"
#include "../include/symbol-table.h"
#include "../include/vm.h"

#include "../include/token.h"
#include "../include/utils.h"
#include "../include/repl/repl.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "../include/builtIns.h"
#include "../include/mempool.h"

const NativeModuleEntry* stdlibModules[] = {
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

typedef struct {
  Object **items;
  size_t count;
  size_t capacity;
  Object *inlineItems[32];
} ObjectStack;

static bool objectStackPush(ObjectStack *stack, Object *obj) {
  if (!obj) return true;

  if (stack->count == stack->capacity) {
    size_t newCapacity = stack->capacity ? stack->capacity * 2 : 32;
    if (newCapacity < stack->capacity) return false;

    Object **items;
    if (stack->items == stack->inlineItems) {
      items = malloc(sizeof(Object*) * newCapacity);
      if (!items) return false;
      memcpy(items, stack->inlineItems, sizeof(Object*) * stack->count);
    } else {
      items = realloc(stack->items, sizeof(Object*) * newCapacity);
      if (!items) return false;
    }

    stack->items = items;
    stack->capacity = newCapacity;
  }

  stack->items[stack->count++] = obj;
  return true;
}

static Object *objectStackPop(ObjectStack *stack) {
  return stack->items[--stack->count];
}

static void objectStackDispose(ObjectStack *stack) {
  if (stack->items != stack->inlineItems) free(stack->items);
}

void freeObject(Object* root) {
  if (!root || root->isStatic) return;

  // the common cases need no work list
  if (root->type == OBJ_NUMBER_INT || root->type == OBJ_NUMBER_FLOAT) {
    poolFree(numberPool, root);
    return;
  }

  if ((root->type == OBJ_LIST || root->type == OBJ_STRING || root->type == OBJ_INSTANCE) && root->refCount > 1) {
    root->refCount--;
    return;
  }

  ObjectStack stack;
  stack.items = stack.inlineItems;
  stack.count = 0;
  stack.capacity = sizeof(stack.inlineItems) / sizeof(stack.inlineItems[0]);

  if (!objectStackPush(&stack, root)) return;

  while (stack.count > 0) {
    Object* obj = objectStackPop(&stack);
    if (!obj || obj->isStatic) continue;

    switch (obj->type) {
      case OBJ_NUMBER_INT:
      case OBJ_NUMBER_FLOAT:
        poolFree(numberPool, obj);
        break;

      case OBJ_STRING: {
        String* s = (String*)obj;
        if (s->base.refCount > 1) {
          s->base.refCount--;
          break;
        }
        if (s->ownsValue && s->value) free(s->value);
        poolFree(stringPool, obj);
        break;
      }

      case OBJ_FUNCTION: {
        Function* f = (Function*)obj;
        if (f->base.refCount > 1) {
          f->base.refCount--;
          break;
        }
        if (f->chunk)
          freeChunk(f->chunk);

        poolFree(functionPool, obj);
        break;
      }

      case OBJ_RETURN: {
        Return* ret = (Return*)obj;
        objectStackPush(&stack, ret->value);
        free(obj);
        break;
      }

      case OBJ_FILE: {
        File* f = (File*)obj;
        if (--f->base.refCount > 0) break;
        if (f->file) fclose(f->file);
        free(f); // fname and fmod live in stringArena
        break;
      }

      case OBJ_ERROR:
      case OBJ_CONTINUE:
      case OBJ_MODULE:
      case OBJ_BREAK: {
        free(obj);
        break;
      }

      case OBJ_INSTANCE: {
        Instance* inst = (Instance*)obj;
        if (--inst->base.refCount > 0) break;

        freeTable(inst->fields);
        poolFree(instancePool, inst);
        break;
      }

      case OBJ_POINTER: {
        Pointer* pointer = (Pointer*)obj;
        if (--pointer->base.refCount > 0) break;

        if (pointer->cleanup && pointer->ptr)
          pointer->cleanup(pointer->ptr);
        poolFree(pointerPool, obj);
        break;
      }

      case OBJ_LIST: {
        List* list = (List*)obj;
        if (--list->base.refCount > 0) break;

        for (uint64_t i = 0; i < list->size; i++) {
          Object* elem = list->objects[i];

          if (!elem || elem->isStatic) continue;

          if (elem->type == OBJ_NUMBER_INT || elem->type == OBJ_NUMBER_FLOAT)
            poolFree(numberPool, elem);
          else
            objectStackPush(&stack, elem);
        }

        free(list->objects);
        free(list);
        break;
      }

      default: break;
    }
  }

  objectStackDispose(&stack);
}

// only used for full program teardown
typedef struct {
  Object **slots;
  size_t capacity;
  size_t count;
} ObjectSet;

static size_t objectPtrHash(const Object *obj) {
  uintptr_t x = (uintptr_t)obj;
  x ^= x >> 33;
  x *= (uintptr_t)0xff51afd7ed558ccdULL;
  x ^= x >> 33;
  x *= (uintptr_t)0xc4ceb9fe1a85ec53ULL;
  x ^= x >> 33;
  return (size_t)x;
}

static int objectSetAdd(ObjectSet *set, Object *obj) {
  if (!set->slots || (set->count + 1) * 10 > set->capacity * 7) {
    size_t newCapacity = set->capacity ? set->capacity * 2 : 64;
    if (newCapacity < set->capacity) return -1;

    Object **slots = calloc(newCapacity, sizeof(Object*));
    if (!slots) return -1;

    for (size_t i = 0; i < set->capacity; i++) {
      Object *entry = set->slots[i];
      if (!entry) continue;
      size_t index = objectPtrHash(entry) & (newCapacity - 1);
      while (slots[index]) index = (index + 1) & (newCapacity - 1);
      slots[index] = entry;
    }

    free(set->slots);
    set->slots = slots;
    set->capacity = newCapacity;
  }

  size_t index = objectPtrHash(obj) & (set->capacity - 1);
  while (set->slots[index]) {
    if (set->slots[index] == obj) return 0;
    index = (index + 1) & (set->capacity - 1);
  }

  set->slots[index] = obj;
  set->count++;
  return 1;
}

static void forceFreeSingle(Object *obj) {
  if (!obj) return;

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

void forceFreeObject(Object* root) {
  if (!root) return;

  if (root->type != OBJ_LIST && root->type != OBJ_INSTANCE) {
    forceFreeSingle(root);
    return;
  }

  ObjectStack stack;
  stack.items = stack.inlineItems;
  stack.count = 0;
  stack.capacity = sizeof(stack.inlineItems) / sizeof(stack.inlineItems[0]);

  ObjectSet seen = {0};
  int added = objectSetAdd(&seen, root);
  if (added <= 0) {
    free(seen.slots);
    return;
  }

  if (!objectStackPush(&stack, root)) {
    free(seen.slots);
    return;
  }

  while (stack.count > 0) {
    Object *obj = objectStackPop(&stack);
    if (!obj) continue;

    if (obj->type == OBJ_INSTANCE) {
      Instance* inst = (Instance*)obj;
      if (inst->fields) freeTable(inst->fields);
      poolFree(instancePool, inst);
      continue;
    }

    if (obj->type == OBJ_LIST) {
      List* list = (List*)obj;

      for (uint64_t i = 0; i < list->size; i++) {
        Object *elem = list->objects[i];
        if (!elem) continue;

        if (elem->type == OBJ_LIST || elem->type == OBJ_INSTANCE) {
          if (objectSetAdd(&seen, elem) == 1)
            objectStackPush(&stack, elem);
        } else {
          forceFreeSingle(elem);
        }
      }

      free(list->objects);
      free(list);
      continue;
    }

    forceFreeSingle(obj);
  }

  objectStackDispose(&stack);
  free(seen.slots);
}
