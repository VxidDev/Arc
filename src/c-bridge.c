#include "../include/c-bridge.h"

#include "../include/object.h"
#include "../include/vm.h"
/**
 * callArcFunction
 * * Summary: Executes a compiled or AST-based Arc function within the virtual machine environment.
 * * @param vm: Pointer to the active Virtual Machine (VM) instance.
 * * @param func: Pointer to the Arc Function object to be executed.
 * * @param args: Pointer to the array of input arguments (Value) for the function.
 * * @param argCount: The total number of arguments passed to the function.
 * * @returns: Pointer to the resulting Object returned by the function execution, or NULL if a runtime/compilation error occurs.
 * * @note: Lazily compiles the AST function body to bytecode on first invocation. Validates parameter counts and prevents call stack or local variable overflow. Manages call frame push/pop and frees local variables upon execution completion.
 */
Object *callArcFunction(VM *vm, Function *func, Value *args, int argCount) {
  if (!func->chunk && func->body) {
    func->chunk = compileAST(func->body, vm->err, vm->filename, vm->sourcetext);
    if (func->chunk) func->maxLocals = func->chunk->maxLocals;
    func->body = NULL;
  }

  if (!func->chunk) {
    if (vm->err && !*vm->err)
      *vm->err = initRuntimeError((Position){0,0,0}, (Position){0,0,0}, vm->filename, "Bytecode chunk is null. (internal error)", vm->sourcetext);

    return NULL;
  }

  if (argCount != (int)func->paramCount) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Function \"%s\" expects %zu arguments, got %d.", func->name, func->paramCount, argCount);

    if (vm->err && !*vm->err)
      *vm->err = initRuntimeError((Position){0,0,0}, (Position){0,0,0}, vm->filename, buf, vm->sourcetext);

    return NULL;
  }

  CallFrame *callerFrame = &vm->frames[vm->frameTop - 1];
  Value *localsBase = callerFrame->locals + callerFrame->localCount;
  if (vm->frameTop >= VM_CALL_STACK_MAX ||
      (size_t)(localsBase - vm->locals) + (size_t)func->maxLocals > (size_t)VM_LOCALS_MAX) {
    if (vm->err && !*vm->err)
      *vm->err = initRuntimeError((Position){0,0,0}, (Position){0,0,0}, vm->filename, "Call stack or locals overflow.", vm->sourcetext);

    return NULL;
  }

  int callerFrameTop = vm->frameTop;

  SymbolTable *vars = callerFrame->variables; // reuse caller's/global vars

  CallFrame *newFrame = &vm->frames[vm->frameTop];

  newFrame->chunk = func->chunk;
  newFrame->ip = func->chunk->code;
  newFrame->variables = vars;
  newFrame->locals = localsBase;
  newFrame->localCount = func->maxLocals;
  newFrame->instance = NULL;
  newFrame->filename = vm->filename;
  newFrame->flags = 0;

  for (int i = 0; i < argCount; i++)
    localsBase[i] = args[i];

  for (int i = argCount; i < func->maxLocals; i++)
    localsBase[i] = VAL_UNDEF();

  vm->frameTop++;

  CallFrame *savedExit = vm->exitFrame;
  vm->exitFrame = &vm->frames[callerFrameTop + 1]; // stop exactly when this call finishes
  Object *result = vmRun(vm);
  vm->exitFrame = savedExit;

  CallFrame *finishedFrame = &vm->frames[callerFrameTop];

  for (int i = 0; i < finishedFrame->localCount; i++)
    freeValue(finishedFrame->locals[i]);

  if (finishedFrame->flags & FRAME_OWNS_CHUNK)
    freeChunk(finishedFrame->chunk);
  finishedFrame->flags = 0;

  vm->frameTop = callerFrameTop;

  return result;
}
