#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#include <curl/curl.h>

#include "../../../include/utils.h"
#include "../../../include/error.h"
#include "../../../include/repl/repl.h"
#include "../../../include/c-bridge.h"

#include "./axionetd/include/axionetd.h"
#include "./axionetd/include/memory-pool.h"
#include "./axionetd/include/http.h"
#include "./axionetd/include/router.h"

static CURL* curl = NULL;
static bool initialized = false;

typedef struct {
  Axionet* server;
  AxioRoute** routes;
  size_t routeCount;
  size_t routeCapacity;
  bool started;
} ArcNetServer;

static Object* unwrapPointer(Object* obj, size_t argN, void** out) {
  Object* err = enforceType(obj, OBJ_POINTER, argN);
  if (err) return err;

  void* ptr = ((Pointer*)obj)->ptr;
  if (!ptr) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument %zu to be a non-null pointer.", argN);
    return (Object*)initProgramError(buf);
  }

  *out = ptr;
  return NULL;
}

static char* dupString(const char* value) {
  size_t len = strlen(value) + 1;
  char* copy = malloc(len);

  if (!copy) return NULL;

  memcpy(copy, value, len);
  return copy;
}

static void freeMethodArray(char** methods, size_t count) {
  if (!methods) return;

  for (size_t i = 0; i < count; i++) {
    free(methods[i]);
  }

  free(methods);
}

static void freeOwnedRoute(AxioRoute* route) {
  if (!route) return;

  for (int i = 0; i < route->amountOfMethods; i++) {
    free(route->methods[i]);
  }

  free(route);
}

static void destroyUnstartedServer(Axionet* server) {
  if (!server) return;

  free(server->routes);
  free(server->host);
  close(server->fd);
  free(server);
}

Object* arcNet_request_init(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;
  
  if (curl) {
    return (Object*)initInt(1);
  }
  
  if (!initialized) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    initialized = true;
  }

  curl = curl_easy_init();

  if (!curl) {
    return (Object*)initProgramError("Failed to initialize CURL.");
  }

  return (Object*)initInt(1);
}

typedef struct {
  char *data;
  size_t size;
  size_t capacity;
} ResponseBuffer;

size_t __arcNet_writeCallback(void *ptr, size_t size, size_t nmemb, void *userdata) {
  size_t realsize = size * nmemb;
  ResponseBuffer *mem = (ResponseBuffer*)userdata;

  if (mem->size + realsize + 1 > mem->capacity) {
    size_t newCapacity = mem->capacity + realsize + 4096;
    char *newPtr = realloc(mem->data, newCapacity);
    
    if (!newPtr) {
      fprintf(stderr, "Not enough memory (realloc returned NULL)\n");
      return 0; // Returning 0 signals libcurl to abort the transfer
    }
    
    mem->data = newPtr;
    mem->capacity = newCapacity;
  }

  memcpy(&(mem->data[mem->size]), ptr, realsize);
  mem->size += realsize;
  mem->data[mem->size] = '\0';

  return realsize;
}

Object* arcNet_request_get(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_STRING, 1);
  if (err) return err;

  if (!curl) {
    return (Object*)initProgramError("Curl is not initialized, initialize net first.");
  }
  
  ResponseBuffer buffer = { .data = malloc(4096), .size = 0, .capacity = 4096};

  curl_easy_setopt(curl, CURLOPT_URL, ((String*)args[0])->value);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, __arcNet_writeCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&buffer);

  CURLcode res = curl_easy_perform(curl);

  if (res != CURLE_OK) {
    char buf[1024];
    snprintf(buf, sizeof(buf), "Failed to perform request: %s", curl_easy_strerror(res));

    return (Object*)initProgramError(buf);
  }

  return (Object*)noCopyInitString(buffer.data, buffer.size);
}

Object* arcNet_request_deinit(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;
  
  if (!curl) {
    return (Object*)initInt(1);
  }

  curl_easy_cleanup(curl);
  curl = NULL;

  curl_global_cleanup();
  initialized = false;

  return (Object*)initInt(1);
}

Object* arcNet_HttpServer(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_STRING, 1); // host 
  if (err) return err;

  err = enforceType(args[1], OBJ_NUMBER_INT, 2); // port 
  if (err) return err;

  err = enforceType(args[2], OBJ_NUMBER_INT, 3); // backlog
  if (err) return err;

  err = enforceType(args[3], OBJ_NUMBER_INT, 4); // workers
  if (err) return err;

  err = enforceType(args[4], OBJ_NUMBER_INT, 5); // logging 
  if (err) return err;

  int64_t logging = ((Number*)args[4])->as.i;

  if (logging != 0 && logging != 1) { // ensure bool
    return (Object*)initProgramError("Expected argument 5 to be a valid bool.");
  }
  
  const char *host = ((String*)args[0])->value;
  const int port = ((Number*)args[1])->as.i;
  const int backlog = ((Number*)args[2])->as.i;
  int workers = ((Number*)args[3])->as.i;

  Axionet* server = initServer(host, port, backlog, workers, logging);

  if (!server) {
    return (Object*)initProgramError("Failed to initialize HTTP server.");
  }

  ArcNetServer* handle = calloc(1, sizeof(ArcNetServer));

  if (!handle) {
    destroyUnstartedServer(server);
    return (Object*)initProgramError("Failed to allocate HTTP server handle.");
  }

  handle->server = server;

  Pointer* ptr = initPointer(handle);

  if (!ptr) {
    free(handle);
    destroyUnstartedServer(server);
    return (Object*)initProgramError("Failed to allocate HTTP server handle.");
  }
  
  return (Object*)ptr;
}

Object* arcNet_start_server(Object** args, size_t argCount) {
  (void)argCount;

  void* serverPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &serverPtr);
  if (err) return err;

  ArcNetServer* handle = (ArcNetServer*)serverPtr;

  if (handle->started) {
    return (Object*)initProgramError("HTTP server has already been started.");
  }

  handle->started = true;
  startServer(handle->server);
  return (Object*)initInt(0);
}

void __arcNet_axionet_trampoline(AxioRequest *req, AxioResponse *res, axio_MemoryPool *pool, void *userdata) {
  Function* func = (Function*)userdata;
  
  Value args[] = { VAL_OBJ((Object*)initString(req->path, strlen(req->path))) };
  Object* result = callArcFunction(vm, func, args, 1);

  if (vm->err && *vm->err) {
    printf("%s\n", errorAsString(*vm->err));
    freeError(*vm->err);
    *vm->err = NULL;
  }

  if (!result) {
    printf("Route handler returned null.\n");
    return;
  }
  
  if (result->type != OBJ_STRING) {
    printf("Expected route response to be string, received: %s\n", typeofobj(result));
    freeObject(result);
    return;
  }

  HTMLResponse(res, ((String*)result)->value, 200, NULL, 0, pool);
  freeObject(result);
}

Object* arcNet_add_route(Object** args, size_t argCount) {
  (void)argCount;

  void* serverPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &serverPtr); // server handle
  if (err) return err;

  ArcNetServer* handle = (ArcNetServer*)serverPtr;

  if (handle->started) {
    return (Object*)initProgramError("Cannot add routes to a server that has already been started.");
  }

  err = enforceType(args[1], OBJ_STRING, 2); // path 
  if (err) return err;

  err = enforceType(args[2], OBJ_LIST, 3); // list of methods
  if (err) return err;

  err = enforceType(args[3], OBJ_FUNCTION, 4); // handler
  if (err) return err;

  List* methodsList = (List*)args[2];

  if (methodsList->size > (size_t)AXIO_MAX_METHODS) {
    return (Object*)initProgramError("Too many HTTP methods for a route.");
  }

  AxioRoute* route = calloc(1, sizeof(AxioRoute));

  if (!route) {
    return (Object*)initProgramError("Failed to register route. (Out of memory)");
  }

  char* path = ((String*)args[1])->value;
  char** methods = NULL;

  if (methodsList->size > 0) {
    methods = malloc(sizeof(char*) * methodsList->size);

    if (!methods) {
      free(route);
      return (Object*)initProgramError("Failed to register route. (Out of memory)");
    }
  }

  for (size_t i = 0; i < methodsList->size; i++) {
    if (methodsList->objects[i]->type != OBJ_STRING) {
      freeMethodArray(methods, i);
      free(route);
      return (Object*)initProgramError("Methods are supposed to be list of strings.");
    }

    methods[i] = dupString(((String*)methodsList->objects[i])->value);

    if (!methods[i]) {
      freeMethodArray(methods, i);
      free(route);
      return (Object*)initProgramError("Failed to register route. (Out of memory)");
    }
  }

  if (handle->routeCount == handle->routeCapacity) {
    size_t newCapacity = handle->routeCapacity ? handle->routeCapacity * 2 : 4;
    AxioRoute** grownRoutes = realloc(handle->routes, sizeof(AxioRoute*) * newCapacity);

    if (!grownRoutes) {
      freeMethodArray(methods, methodsList->size);
      free(route);
      return (Object*)initProgramError("Failed to register route. (Out of memory)");
    }

    handle->routes = grownRoutes;
    handle->routeCapacity = newCapacity;
  }

  Function* func = (Function*)args[3];
  route->userdata = func;

  bool ok = addRoute(handle->server, path, methods, methodsList->size, __arcNet_axionet_trampoline, route, false);

  if (!ok) {
    freeMethodArray(methods, methodsList->size);
    free(route);
    return (Object*)initProgramError("Failed to register route.");
  }

  handle->routes[handle->routeCount++] = route;
  free(methods);
  return (Object*)initInt(1);
}

Object* arcNet_free_server(Object** args, size_t argCount) {
  (void)argCount;

  void* serverPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &serverPtr);
  if (err) return err;

  ArcNetServer* handle = (ArcNetServer*)serverPtr;
  Axionet* server = handle->server;

  for (size_t i = 0; i < handle->routeCount; i++) {
    freeOwnedRoute(handle->routes[i]);
  }
  free(handle->routes);

  if (handle->started) {
    /* startServer() already freed the route array, host, and fd. */
    free(server);
  } else {
    destroyUnstartedServer(server);
  }

  free(handle);
  ((Pointer*)args[0])->ptr = NULL;
  return (Object*)initInt(1);
}
