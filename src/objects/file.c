#include "../../include/object.h"
#include "../../include/utils.h"

#include <stdlib.h>

File* copyFile(File* f) {
  if (!f) return NULL;
  f->base.refCount++;
  return f;
}

File* initFile(FILE* file, char* fname, char *fmod) {
  if (!file) return NULL;

  File* fileObj = malloc(sizeof(File));

  if (!fileObj) return NULL;
  
  fileObj->base.type = OBJ_FILE;
  fileObj->base.isStatic = false;
  fileObj->base.refCount = 1;

  fileObj->file = file;
  fileObj->fname = stringDup(fname);
  fileObj->fmod = stringDup(fmod);

  return fileObj;
}
