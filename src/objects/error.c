#include "../../include/object.h"
#include "../../include/utils.h"

#include <stdlib.h>

ProgramError* initProgramError(char *details) {
  if (!details) return NULL;

  ProgramError* error = malloc(sizeof(ProgramError));

  if (!error) return NULL;

  error->base.type = OBJ_ERROR;
  error->base.isStatic = false;
  error->base.refCount = 1;

  error->details = stringDup(details);
  error->isExit = false;
  error->exitCode = 0;

  return error;
}

ProgramError* initExitError(int64_t code) {
  ProgramError* error = initProgramError("");
  if (!error) return NULL;

  error->isExit = true;
  error->exitCode = code;
  return error;
}
