#include "../../include/builtIns/libtools.h"
#include "../../include/utils.h"

#include <string.h>

Object* builtIn_stdlib_path(Object** args, size_t argCount) {
  (void)argCount;
  (void)args;

  const char *dir = getArcLibDir();
  return (Object*)initString((char*)dir, strlen(dir));
}
