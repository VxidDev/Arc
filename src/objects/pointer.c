#include "../../include/object.h"
#include "../../include/mempool.h"

#include <stdlib.h>

Pointer* initPointerWithCleanup(void* ptr, PointerCleanup cleanup) {
  Pointer* pointer = poolAlloc(pointerPool);
  if (!pointer) return NULL;

  pointer->base.type = OBJ_POINTER;
  pointer->base.isStatic = false;
  pointer->base.refCount = 1;
  pointer->ptr = ptr;
  pointer->cleanup = cleanup;

  return pointer;
}

Pointer* initPointer(void* ptr) {
  return initPointerWithCleanup(ptr, NULL);
}

Pointer* copyPointer(Pointer* ptr) {
  if (!ptr) return NULL;
  ptr->base.refCount++;
  return ptr;
}
