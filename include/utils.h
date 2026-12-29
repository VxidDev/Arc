#ifndef UTILS_H
#define UTILS_H

#include "token.h"
#include "object.h"

char *stringDup(const char *s);
uint32_t hashStr(const char *str, size_t len);
char *tokToString(const TokType type);

char *typeofobj(const Object* obj);
char *objTypeToStr(const ObjType type);

bool getDirectory(const char *path, char *out, size_t outSize);

char *resolveImportPath(const char *currentFile, const char *importPath);
const char *getArcLibDir(void);

Object* enforceType(Object* obj, ObjType expectedType, size_t argN);

#endif // UTILS_H 
