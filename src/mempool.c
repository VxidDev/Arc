#include "../include/mempool.h"
#include "../include/repl/repl.h"
#include "../include/memarena.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32

#include <malloc.h>

static inline int arcAlignedAlloc(void **ptr, size_t alignment, size_t size) {
  *ptr = _aligned_malloc(size, alignment);
  return (*ptr == NULL) ? -1 : 0;
}

static inline void arcAlignedFree(void *ptr) {
  _aligned_free(ptr);
}

#else 

static inline int arcAlignedAlloc(void **ptr, size_t alignment, size_t size) {
  return posix_memalign(ptr, alignment, size);
}

static inline void arcAlignedFree(void *ptr) {
  free(ptr);
}

#endif // _WIN32

#define POOL_GROWTH_FACTOR 2

MemPool* initPool(size_t objSize) {
  if (objSize == 0) return NULL;
  size_t count = (size_t)POOL_SIZE;
  if (count == 0 || objSize > SIZE_MAX / count) return NULL;

  MemPool* pool = NULL;
  
  if (arcAlignedAlloc((void**)&pool, 64, sizeof(MemPool)) != 0 || !pool)
    return NULL;

  pool->slots = NULL;
  pool->slab = NULL;
  pool->top = 0;
  pool->cap = 0;
  pool->objSize = objSize;
  pool->slabCount = 0;

  return pool;
}

static int _initSlab(MemPool* pool) {
  size_t count = (size_t)POOL_SIZE;
  if (count == 0 || pool->objSize > SIZE_MAX / count) return 0;
  if (count > SIZE_MAX / sizeof(void*)) return 0;

  void** slots = malloc(count * sizeof(void*));
  if (!slots) return 0;

  size_t slabBytes = pool->objSize * count;
  void* slab = arenaAlloc(poolArena, slabBytes);
  if (!slab) {
    free(slots);
    return 0;
  }

  memset(slab, 0, slabBytes);

  char* base = (char*)slab;
  for (size_t i = 0; i < count; i++)
    slots[i] = base + i * pool->objSize;

  pool->slots = slots;
  pool->slab = slab;
  pool->top = count;
  pool->cap = count;
  pool->slabCount = count;

  return 1;
}

static inline int _isSlabPtr(const MemPool* pool, const void* ptr) {
  if (!pool->slab) return 0;
  const char* p = (const char*)ptr;
  const char* start = (const char*)pool->slab;
  // overflow-safe end computation
  if (pool->objSize != 0 && pool->slabCount > SIZE_MAX / pool->objSize) return 0;
  const char* end = start + pool->objSize * pool->slabCount;
  return p >= start && p < end;
}

static int _growSlots(MemPool* pool) {
  if (pool->cap > SIZE_MAX / POOL_GROWTH_FACTOR) return 0;
  size_t newCap = pool->cap * POOL_GROWTH_FACTOR;
  if (newCap > SIZE_MAX / sizeof(void*)) return 0;
  void** newSlots = realloc(pool->slots, newCap * sizeof(void*));
  if (!newSlots) return 0;
  pool->slots = newSlots;
  pool->cap = newCap;
  return 1;
}

void* poolAlloc(MemPool* pool) {
  if (MP_UNLIKELY(!pool)) return NULL;

  if (MP_LIKELY(pool->top > 0))
    return pool->slots[--pool->top];

  if (MP_UNLIKELY(pool->slab == NULL) && _initSlab(pool))
    return pool->slots[--pool->top];

  return calloc(1, pool->objSize);
}

void poolFree(MemPool* pool, void* obj) {
  if (MP_UNLIKELY(!pool || !obj)) return;

  if (MP_UNLIKELY(!_isSlabPtr(pool, obj))) {
    free(obj);
    return;
  }

  if (MP_UNLIKELY(pool->top >= pool->cap)) {
    if (!_growSlots(pool)) return;
  }

  pool->slots[pool->top++] = obj;
}

void freePool(MemPool* pool) {
  if (!pool) return;
  free(pool->slots);
  arcAlignedFree(pool);
}
