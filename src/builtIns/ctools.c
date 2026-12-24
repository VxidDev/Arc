#ifndef ARC_EXCLUDE_CTOOLS

#include "../../include/builtIns/ctools.h"
#include "../../include/utils.h"

#include <inttypes.h>
#include <stdlib.h>

#include <ffi.h>
#include <ffitarget.h>

#include <string.h>

#ifdef _WIN32
#include <windows.h>

typedef HMODULE arcLibHandle;

static inline arcLibHandle arcDlopen(const char *path) {
  return LoadLibraryA(path);
}

static inline void *arcDlsym(arcLibHandle handle, const char *name) {
  return (void *)GetProcAddress(handle, name);
}

static inline int arcDlclose(arcLibHandle handle) {
  return FreeLibrary(handle) ? 0 : -1;
}

#else
#include <dlfcn.h>

typedef void *arcLibHandle;

static inline arcLibHandle arcDlopen(const char *path) {
  return dlopen(path, RTLD_LAZY | RTLD_GLOBAL);
}

static inline void *arcDlsym(arcLibHandle handle, const char *name) {
  return dlsym(handle, name);
}

static inline int arcDlclose(arcLibHandle handle) {
  return dlclose(handle);
}
#endif

typedef struct {
  void *funcPtr;
  ffi_cif cif;
  ffi_type **argSignature;
  int64_t *argTypes;
  int64_t returnType;
  unsigned int nargs;
  bool isInitialized;
} FFICache;

typedef union {
  int32_t i32;
  int64_t i64;
  double d;
  float f;
  char c;
  void* p;
} FFIResult;

static FFICache last = { .isInitialized = false };

typedef enum C_FFI_TYPES {
  C_INT,
  C_INT_PTR,
  C_FLOAT,
  C_FLOAT_PTR,
  C_DOUBLE,
  C_DOUBLE_PTR,
  C_CHAR,
  C_CHAR_PTR,
  C_VOID_PTR,
  C_VOID
} C_FFI_TYPES;

static bool ffiTypeForCode(int64_t code, ffi_type** out) {
  switch (code) {
    case C_INT: *out = &ffi_type_sint; return true;
    case C_INT_PTR: *out = &ffi_type_pointer; return true;
    case C_FLOAT: *out = &ffi_type_float; return true;
    case C_FLOAT_PTR: *out = &ffi_type_pointer; return true;
    case C_DOUBLE: *out = &ffi_type_double; return true;
    case C_DOUBLE_PTR: *out = &ffi_type_pointer; return true;
    case C_CHAR: *out = &ffi_type_schar; return true;
    case C_CHAR_PTR: *out = &ffi_type_pointer; return true;
    case C_VOID_PTR: *out = &ffi_type_pointer; return true;
    case C_VOID: *out = &ffi_type_void; return true;
    default: return false;
  }
}

typedef union FFIArgSlot {
  int32_t i32;
  int64_t i64;
  float f;
  double d;
  char c;
  void* p;
} FFIArgSlot;

static double ffiNumberAsDouble(const Number* number) {
  return number->base.type == OBJ_NUMBER_FLOAT ? number->as.f : (double)number->as.i;
}

static Object* ffiArgError(size_t argN, const char* expected, Object* got) {
  char buf[256];
  snprintf(buf, sizeof(buf), "Expected FFI argument %zu to be %s, received '%s'.", argN, expected, typeofobj(got));
  return (Object*)initProgramError(buf);
}

static Object* convertFfiArg(Object* arg, int64_t ctype, FFIArgSlot* slot, size_t argN) {
  switch (ctype) {
    case C_INT:
      if (arg->type == OBJ_NUMBER_INT || arg->type == OBJ_NUMBER_FLOAT) {
        slot->i32 = (int32_t)ffiNumberAsDouble((Number*)arg);
        return NULL;
      }
      return ffiArgError(argN, "an integer", arg);

    case C_FLOAT:
      if (arg->type == OBJ_NUMBER_INT || arg->type == OBJ_NUMBER_FLOAT) {
        slot->f = (float)ffiNumberAsDouble((Number*)arg);
        return NULL;
      }
      return ffiArgError(argN, "a number", arg);

    case C_DOUBLE:
      if (arg->type == OBJ_NUMBER_INT || arg->type == OBJ_NUMBER_FLOAT) {
        slot->d = ffiNumberAsDouble((Number*)arg);
        return NULL;
      }
      return ffiArgError(argN, "a number", arg);

    case C_CHAR:
      if (arg->type == OBJ_NUMBER_INT) {
        slot->c = (char)((Number*)arg)->as.i;
        return NULL;
      }
      if (arg->type == OBJ_STRING && ((String*)arg)->len == 1) {
        slot->c = ((String*)arg)->value[0];
        return NULL;
      }
      return ffiArgError(argN, "an integer or a one-character string", arg);

    case C_CHAR_PTR:
      if (arg->type == OBJ_POINTER) {
        slot->p = ((Pointer*)arg)->ptr;
        return NULL;
      }
      if (arg->type == OBJ_NULL) {
        slot->p = NULL;
        return NULL;
      }
      if (arg->type == OBJ_STRING) {
        slot->p = ((String*)arg)->value;
        return NULL;
      }
      return ffiArgError(argN, "a pointer, string, or null", arg);

    case C_INT_PTR:
    case C_FLOAT_PTR:
    case C_DOUBLE_PTR:
    case C_VOID_PTR:
      if (arg->type == OBJ_POINTER) {
        slot->p = ((Pointer*)arg)->ptr;
        return NULL;
      }
      if (arg->type == OBJ_NULL) {
        slot->p = NULL;
        return NULL;
      }
      return ffiArgError(argN, "a pointer or null", arg);

    default:
      return (Object*)initProgramError("Invalid FFI argument type.");
  }
}

Object* builtIn_c_run(Object** args, size_t argCount) {
  if (argCount < 3 || argCount > 4) {
    return (Object*)initProgramError("c_run expects 3 or 4 arguments.");
  }

  if (argCount > 3) {
    Object* err = enforceType(args[3], OBJ_NUMBER_INT, 4);
    if (err) return err;
  }

  Object* err = enforceType(args[0], OBJ_POINTER, 1); // function pointer
  if (err) return err;

  err = enforceType(args[1], OBJ_LIST, 2); // signature
  if (err) return err;

  err = enforceType(args[2], OBJ_LIST, 3); // args
  if (err) return err;

  bool isVariadic = (argCount > 3);
  int64_t fixedArgsCount = isVariadic ? ((Number*)args[3])->as.i : 0;

  void* funcPtr = ((Pointer*)args[0])->ptr;
  if (!funcPtr) {
    return (Object*)initProgramError("Cannot call a null function pointer.");
  }

  if (isVariadic && fixedArgsCount < 0) {
    return (Object*)initProgramError("FFI fixed argument count cannot be negative.");
  }

  List* arguments = (List*)args[2];
  List* signature = (List*)args[1];

  if (signature->size == 0) {
    return (Object*)initProgramError("FFI signature must include a return type.");
  }

  unsigned int expectedArgs = (unsigned int)signature->size - 1;

  if (arguments->size != expectedArgs) {
    char buf[128];

    snprintf(buf, sizeof(buf),
      "FFI call argument count mismatch: signature expects %u args, got %zu",
      expectedArgs, arguments->size);

    return (Object*)initProgramError(buf);
  }

  if (isVariadic && (uint64_t)fixedArgsCount > arguments->size) {
    return (Object*)initProgramError("FFI fixed argument count exceeds total arguments.");
  }

  for (size_t i = 0; i < signature->size; i++) {
    if (signature->objects[i]->type != OBJ_NUMBER_INT) {
      char buf[256];
      snprintf(buf, sizeof(buf), "FFI signature entry %zu must be an integer C_* type.", i + 1);
      return (Object*)initProgramError(buf);
    }

    int64_t code = ((Number*)signature->objects[i])->as.i;
    if (code < C_INT || code > C_VOID) {
      char buf[256];
      if (i == 0)
        snprintf(buf, sizeof(buf), "Invalid FFI return type signature. (Value %" PRId64 " is not valid)", code);
      else
        snprintf(buf, sizeof(buf), "Invalid FFI function signature. (Value %" PRId64 " is not valid)", code);
      return (Object*)initProgramError(buf);
    }

    if (i > 0 && code == C_VOID) {
      char buf[128];
      snprintf(buf, sizeof(buf), "FFI argument %zu cannot have type C_VOID.", i);
      return (Object*)initProgramError(buf);
    }
  }

  int64_t retType = ((Number*)signature->objects[0])->as.i;
  ffi_type* returnType = NULL;

  if (!ffiTypeForCode(retType, &returnType)) {
    return (Object*)initProgramError("Invalid FFI return type signature.");
  }

  ffi_cif cif;
  ffi_type **local_argSignature = NULL;

  bool cacheHit = !isVariadic && last.isInitialized &&
    last.funcPtr == funcPtr &&
    last.nargs == expectedArgs &&
    last.returnType == retType;

  if (cacheHit) {
    for (size_t i = 1; i < signature->size; i++) {
      int64_t type = ((Number*)signature->objects[i])->as.i;
      if (!last.argTypes || last.argTypes[i - 1] != type) {
        cacheHit = false;
        break;
      }
    }
  }

  if (cacheHit) {
    cif = last.cif;
  } else {
    ffi_type **argSignature = malloc(sizeof(ffi_type*) * signature->size);
    int64_t *argTypes = NULL;

    if (!argSignature) {
      return (Object*)initProgramError("Failed to prepare argSignature for ffi_cif. (Out of memory)");
    }

    if (!isVariadic && expectedArgs > 0) {
      argTypes = malloc(sizeof(int64_t) * expectedArgs);

      if (!argTypes) {
        free(argSignature);
        return (Object*)initProgramError("Failed to prepare argTypes for ffi_cif. (Out of memory)");
      }
    }

    for (size_t i = 1; i < signature->size; i++) {
      int64_t type = ((Number*)signature->objects[i])->as.i;

      if (!ffiTypeForCode(type, &argSignature[i - 1])) {
        char buf[256];
        snprintf(buf, sizeof(buf), "Invalid FFI function signature. (Value %" PRId64 " is not valid)", type);
        free(argTypes);
        free(argSignature);
        return (Object*)initProgramError(buf);
      }

      if (argTypes) argTypes[i - 1] = type;
    }

    unsigned int totalArgsCount = signature->size - 1;

    if (isVariadic) {
      if (ffi_prep_cif_var(&cif, FFI_DEFAULT_ABI, (unsigned int)fixedArgsCount, totalArgsCount, returnType, argSignature) != FFI_OK) {
        free(argTypes);
        free(argSignature);
        return (Object*)initProgramError("Failed to prepare variadic ffi_cif.");
      }

      local_argSignature = argSignature;
    } else {
      if (ffi_prep_cif(&cif, FFI_DEFAULT_ABI, totalArgsCount, returnType, argSignature) != FFI_OK) {
        free(argTypes);
        free(argSignature);
        return (Object*)initProgramError("Failed to prepare ffi_cif.");
      }

      if (last.isInitialized) {
        free(last.argSignature);
        free(last.argTypes);
      }

      last.cif = cif;
      last.funcPtr = funcPtr;
      last.argSignature = argSignature;
      last.argTypes = argTypes;
      last.returnType = retType;
      last.isInitialized = true;
      last.nargs = totalArgsCount;
    }
  }

  size_t slotCount = arguments->size ? arguments->size : 1;
  FFIArgSlot* slots = calloc(slotCount, sizeof(FFIArgSlot));
  void** values = malloc(sizeof(void*) * slotCount);

  if (!slots || !values) {
    free(slots);
    free(values);
    if (local_argSignature) free(local_argSignature);
    return (Object*)initProgramError("Failed to prepare values for ffi_call. (Out of memory)");
  }

  for (size_t i = 0; i < arguments->size; i++) {
    int64_t ctype = ((Number*)signature->objects[i + 1])->as.i;
    err = convertFfiArg(arguments->objects[i], ctype, &slots[i], i + 1);

    if (err) {
      free(values);
      free(slots);
      if (local_argSignature) free(local_argSignature);
      return err;
    }

    values[i] = &slots[i];
  }

  FFIResult result;
  memset(&result, 0, sizeof(result));
  ffi_call(&cif, FFI_FN(funcPtr), &result, values);

  free(values);
  free(slots);
  if (local_argSignature) free(local_argSignature);

  switch (retType) {
    case C_INT: return (Object*)initInt((int64_t)result.i32);
    case C_INT_PTR: return (Object*)initPointer(result.p);
    case C_FLOAT: return (Object*)initFloat((double)result.f);
    case C_FLOAT_PTR: return (Object*)initPointer(result.p);
    case C_DOUBLE: return (Object*)initFloat(result.d);
    case C_DOUBLE_PTR: return (Object*)initPointer(result.p);
    case C_CHAR: {
      char buf[2] = { result.c, '\0' };
      return (Object*)initString(buf, 1);
    }
    case C_CHAR_PTR: return (Object*)initPointer(result.p);
    case C_VOID_PTR: return (Object*)initPointer(result.p);
    case C_VOID: return (Object*)initNull();
  }

  return (Object*)initNull();
}

void ctoolsCleanup(void) {
  if (last.isInitialized && last.argSignature) {
    free(last.argSignature);
    last.argSignature = NULL;
    last.isInitialized = false;
  }
  free(last.argTypes);
  last.argTypes = NULL;
}

Object* builtIn_dl_open(Object** args, size_t argCount) {
  (void)argCount;
  
  if (args[0]->type != OBJ_STRING && args[0]->type != OBJ_NULL) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Expected argument 1 to be object of type 'string' or 'null', received '%s'.", typeofobj(args[0]));
    return (Object*)initProgramError(buf);
  }
  
  char *path = args[0]->type == OBJ_STRING ? ((String*)args[0])->value : NULL;
  arcLibHandle handle = arcDlopen(path);

  if (!handle) {
    return (Object*)initProgramError("Failed to open shared object.");
  }

  /* The library handle stays owned by the caller until dl_close(). */
  return (Object*)initPointer((void*)handle);
}

Object* builtIn_dl_close(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_POINTER, 1);
  if (err) return err;

  Pointer* handleObj = (Pointer*)args[0];
  void* handle = handleObj->ptr;

  if (!handle) {
    return (Object*)initProgramError("Cannot close a null library handle.");
  }

  if (arcDlclose((arcLibHandle)handle) != 0) {
    return (Object*)initProgramError("Failed to close shared object.");
  }

  handleObj->ptr = NULL;

  return (Object*)initInt(1);
}

Object* builtIn_dl_sym(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_POINTER, 1);
  if (err) return err;

  err = enforceType(args[1], OBJ_STRING, 2);
  if (err) return err;

  err = enforceType(args[2], OBJ_NUMBER_INT, 3);
  if (err) return err;

  err = enforceType(args[3], OBJ_NUMBER_INT, 4);
  if (err) return err;
  
  void* handle = ((Pointer*)args[0])->ptr;

  if (!handle) {
    return (Object*)initProgramError("Cannot resolve a symbol from a null library handle.");
  }

  String* name = (String*)args[1];
  Number* paramCount = (Number*)args[2];
  Number* isVariant = (Number*)args[3];

  if (paramCount->as.i < 0) {
    return (Object*)initProgramError("Expected argument 3 to be a non-negative integer.");
  }

  if (isVariant->as.i != 0 && isVariant->as.i != 1) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument 4 to be an integer of values '0' or '1', received '%" PRId64 "'", isVariant->as.i);
    return (Object*)initProgramError(buf);
  }

  void* sym = arcDlsym((arcLibHandle)handle, name->value);

  if (!sym) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Failed to resolve symbol \"%s\".", name->value);
    return (Object*)initProgramError(buf);
  }

  NativeFunc func = (NativeFunc)sym;

  return (Object*)initNativeFunction(name->value, func, (size_t)paramCount->as.i, isVariant->as.i);
}

Object* builtIn_raw_dl_sym(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_POINTER, 1);
  if (err) return err;

  err = enforceType(args[1], OBJ_STRING, 2);
  if (err) return err;
 
  void* handle = ((Pointer*)args[0])->ptr;

  if (!handle) {
    return (Object*)initProgramError("Cannot resolve a symbol from a null library handle.");
  }

  String* name = (String*)args[1];
  void* func = arcDlsym((arcLibHandle)handle, name->value);

  /* The symbol address is a borrowed process address, not an owned resource. */
  return (Object*)initPointer(func);
}

Object* builtIn_c_func_signature(Object** args, size_t argCount) {
  Object** copiedObjects = malloc(sizeof(Object*) * argCount);

  if (!copiedObjects) {
    return NULL;
  }

  for (size_t i = 0; i < argCount; i++) {
    Object* err = enforceType(args[i], OBJ_NUMBER_INT, i + 1);
    
    if (!err) {
      Number* n = (Number*)args[i];

      if (n->as.i < C_INT || n->as.i > C_VOID) {
        char buf[256];
        snprintf(buf, sizeof(buf), "Argument %zu is not a valid C_FFI_TYPES enum value.", i + 1);
        err = (Object*)initProgramError(buf);
      }
    }

    if (err) {
      for (size_t j = 0; j < i; j++) {
        freeObject(copiedObjects[j]);
      }

      free(copiedObjects);
      return err;
    }

    copiedObjects[i] = copyObject(args[i]);
  }

  List* list = initList(copiedObjects, argCount, argCount);
  free(copiedObjects);

  return (Object*)list;
}

Object* builtIn_string_at(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_POINTER, 1);
  if (err) return err;
  
  char* s = (char*)((Pointer*)args[0])->ptr;

  if (!s) {
    return (Object*)initProgramError("Cannot read a string from a null pointer.");
  }

  return (Object*)noCopyInitString(s, strlen(s));
}

Object* builtIn_int_at(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_POINTER, 1);
  if (err) return err;

  void* ptr = ((Pointer*)args[0])->ptr;

  if (!ptr) {
    return (Object*)initProgramError("Cannot read an integer from a null pointer.");
  }

  int i = *(int*)ptr;

  return (Object*)initInt(i);
}

Object* builtIn_pointer_at(Object** args, size_t argCount) {
  (void)argCount;

  Object* err = enforceType(args[0], OBJ_POINTER, 1);
  if (err) return err;

  void** ptr = (void**)((Pointer*)args[0])->ptr;

  if (!ptr) {
    return (Object*)initProgramError("Cannot dereference a null pointer.");
  }

  void* deref = *ptr;

  /* The dereferenced pointer is borrowed from the pointed-to storage. */
  return (Object*)initPointer(deref);
}

#endif
