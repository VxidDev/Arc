#include "../../include/builtIns/lists.h"
#include "../../include/utils.h"

#include <stdlib.h>
#include <stdint.h>

Object* builtIn_append_list(Object** args, size_t argCount) {
  (void)argCount;

  Object* arg0 = args[0];

  if (arg0->type != OBJ_LIST) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument 1 to be object of type 'list', received '%s'.", typeofobj(arg0));
    return (Object*)initProgramError(buf);
  }

  List *list = (List*)arg0;

  if (list->size >= list->capacity) {
    if (list->capacity > UINT64_MAX / 2)
      return (Object*)initProgramError("Failed to append item to a list.");

    uint64_t tmpCap = list->capacity * 2;

    if (tmpCap > SIZE_MAX / sizeof(Object*))
      return (Object*)initProgramError("Failed to append item to a list.");

    void *tmp = realloc(list->objects, (size_t)tmpCap * sizeof(Object*));

    if (!tmp) return (Object*)initProgramError("Failed to append item to a list.");

    list->capacity = tmpCap;
    list->objects = tmp;
  }

  Object* copy = copyObject(args[1]);
  if (!copy) return (Object*)initProgramError("Failed to append item to a list.");

  list->objects[list->size++] = copy;
  return (Object*)list;
}

Object* builtIn_pop_list(Object** args, size_t argCount) {
  (void)argCount;

  Object* arg0 = args[0];

  if (arg0->type != OBJ_LIST) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument 1 to be object of type 'list', received '%s'.", typeofobj(arg0));
    return (Object*)initProgramError(buf);
  }

  List *list = (List*)arg0;
  
  if (list->size == 0) {
    return (Object*)initProgramError("Cannot pop from empty list.");
  }
  
  list->size--;
  Object* popped = list->objects[list->size];
  list->objects[list->size] = NULL;

  if (popped) freeObject(popped);

  return arg0;
}

Object* builtIn_range(Object** args, size_t argCount) {
  (void)argCount;

  Object* startObj = args[0];
  Object* endObj = args[1];

  if (startObj->type != OBJ_NUMBER_INT) {
    char buf[256];

    snprintf(buf, sizeof(buf), "Expected argument 1 to be object of type 'int', received '%s'.", typeofobj(startObj));

    return (Object*)initProgramError(buf);
  }

  if (endObj->type != OBJ_NUMBER_INT) {
    char buf[256];

    snprintf(buf, sizeof(buf), "Expected argument 2 to be object of type 'int', received '%s'.", typeofobj(endObj));

    return (Object*)initProgramError(buf);
  }

  int64_t start = ((Number*)startObj)->as.i;
  int64_t end = ((Number*)endObj)->as.i;

  int64_t step;
  uint64_t count;

  if (start <= end) {
    step = 1;
    count = (uint64_t)end - (uint64_t)start;
  } else {
    step = -1;
    count = (uint64_t)start - (uint64_t)end;
  }

  if (count > SIZE_MAX / sizeof(Object*))
    return (Object*)initProgramError("Range is too large.");

  size_t allocCount = count == 0 ? 1 : (size_t)count;
  Object** objects = malloc(sizeof(Object*) * allocCount);

  if (!objects)
    return (Object*)initProgramError("Failed to allocate range.");

  int64_t cur = start;

  for (uint64_t i = 0; i < count; i++) {
    Object* n = (Object*)initInt(cur);
    if (!n) {
      for (uint64_t j = 0; j < i; j++) freeObject(objects[j]);
      free(objects);
      return (Object*)initProgramError("Failed to allocate range.");
    }

    objects[i] = n;
    cur += step;
  }

  Object* ret = (Object*)initList(objects, count, count);

  if (!ret) {
    for (uint64_t i = 0; i < count; i++) freeObject(objects[i]);
  }

  free(objects);

  if (!ret)
    return (Object*)initProgramError("Failed to allocate range.");

  return ret;
}
