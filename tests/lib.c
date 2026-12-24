#include "include/object.h"
#include "include/c-bridge.h"
#include "include/repl/repl.h"

#include <stdlib.h>
#include <string.h>

Object* run_fn(Object** args, size_t argCount) {
  (void)argCount;
  
  Function* fn = (Function*)args[0];
  List* argList = (List*)args[1];
  Value passedArgs[argList->size];

  for (size_t i = 0; i < argList->size; i++) {
    passedArgs[i] = VAL_OBJ(copyObject(argList->objects[i]));
  }

  return callArcFunction(vm, fn, passedArgs, argList->size);
}

Object* add(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  return (Object*)initInt(((Number*)args[0])->as.i + ((Number*)args[1])->as.i);
}

int c_add(int x, int y) {
  return x + y;
}

char* yield_string() {
  char *s = malloc(6);
  memcpy(s, "hello", 6);

  return s;
}

int* yield_int() {
  int* i = malloc(sizeof(int));
  *i = 5;

  return i;
}

int cache_mix(int a, int b) {
  return a * 100 + b;
}

static int pointer_cleanup_runs = 0;

static void testPointerCleanup(void* ptr) {
  pointer_cleanup_runs++;
  free(ptr);
}

static Pointer* makeTestPointer(void) {
  int* boxed = malloc(sizeof(int));

  if (!boxed) return NULL;

  *boxed = 42;

  Pointer* ptr = initPointerWithCleanup(boxed, testPointerCleanup);

  if (!ptr) {
    free(boxed);
    return NULL;
  }

  return ptr;
}

Object* arc_test_make_owned_pointer(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  Pointer* ptr = makeTestPointer();

  if (!ptr) {
    return (Object*)initProgramError("Failed to allocate test pointer.");
  }

  return (Object*)ptr;
}

Object* arc_test_pointer_cleanup_count(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  return (Object*)initInt(pointer_cleanup_runs);
}

Object* arc_test_pointer_cleanup_reset(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  pointer_cleanup_runs = 0;
  return (Object*)initInt(0);
}

Object* arc_test_force_free_pointer(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  int before = pointer_cleanup_runs;
  Pointer* ptr = makeTestPointer();

  if (!ptr) {
    return (Object*)initProgramError("Failed to allocate test pointer.");
  }

  forceFreeObject((Object*)ptr);
  return (Object*)initInt(pointer_cleanup_runs - before);
}

Object* arc_test_pointer_refcount(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  int before = pointer_cleanup_runs;
  Pointer* ptr = makeTestPointer();

  if (!ptr) {
    return (Object*)initProgramError("Failed to allocate test pointer.");
  }

  Pointer* copy1 = copyPointer(ptr);
  Object* copy2 = copyObject((Object*)ptr);

  freeObject((Object*)ptr);
  freeObject((Object*)copy1);

  if (pointer_cleanup_runs != before) {
    freeObject(copy2);
    return (Object*)initProgramError("Pointer cleanup ran before the last reference was released.");
  }

  freeObject(copy2);

  if (pointer_cleanup_runs != before + 1) {
    return (Object*)initProgramError("Pointer cleanup did not run exactly once.");
  }

  return (Object*)initInt(1);
}
