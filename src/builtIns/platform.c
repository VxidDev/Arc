#define _XOPEN_SOURCE 700
#include "../../include/builtIns/register.h"
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <dirent.h>
#include <unistd.h>
#else
#include <direct.h>
#include <process.h>
#define getpid _getpid
#define getcwd _getcwd
#define chdir _chdir
#endif

#define FAIL(s) ((Object*)initProgramError(s))
#define TEXT(i) (((String*)args[i])->value)
#define FN(name) static Object *name(Object **args, size_t count)
#define CHECK_TEXT(n) do { \
  (void)count; \
  for (size_t i = 0; i < (n); i++) \
    if (args[i]->type != OBJ_STRING || strlen(TEXT(i)) != ((String*)args[i])->len) \
      return FAIL("Expected text without NUL bytes."); \
} while (0)

static Object *status(int rc) {
  return rc ? FAIL(strerror(errno)) : (Object*)initInt(1);
}

FN(pid) {
  (void)args; (void)count;
  return (Object*)initInt(getpid());
}

FN(cwd) {
  (void)args; (void)count;
  char *path = getcwd(NULL, 0);
  if (!path) return FAIL(strerror(errno));
  String *result = initString(path, strlen(path));
  free(path);
  return (Object*)result;
}

FN(changeDir) { CHECK_TEXT(1); return status(chdir(TEXT(0))); }
FN(moveFile) { CHECK_TEXT(2); return status(rename(TEXT(0), TEXT(1))); }

FN(makeDir) {
  CHECK_TEXT(1);
#ifdef _WIN32
  return status(_mkdir(TEXT(0)));
#else
  return status(mkdir(TEXT(0), 0777));
#endif
}

FN(setEnv) {
  CHECK_TEXT(2);
#ifdef _WIN32
  return status(_putenv_s(TEXT(0), TEXT(1)));
#else
  return status(setenv(TEXT(0), TEXT(1), 1));
#endif
}

FN(fileKind) {
  CHECK_TEXT(1);
  struct stat st;
  if (stat(TEXT(0), &st)) return (Object*)initInt(0);
  return (Object*)initInt(S_ISDIR(st.st_mode) ? 1 : S_ISREG(st.st_mode) ? 2 : 0);
}

FN(fileSize) {
  CHECK_TEXT(1);
  struct stat st;
  if (stat(TEXT(0), &st)) return FAIL(strerror(errno));
  return (Object*)initInt(st.st_size);
}

#ifndef _WIN32
FN(listDir) {
  CHECK_TEXT(1);
  DIR *dir = opendir(TEXT(0));
  if (!dir) return FAIL(strerror(errno));
  Object *empty = NULL;
  List *out = initList(&empty, 0, 16);
  if (!out) { closedir(dir); return NULL; }
  for (;;) {
    errno = 0;
    struct dirent *entry = readdir(dir);
    if (!entry) {
      int err = errno;
      closedir(dir);
      if (!err) return (Object*)out;
      freeObject((Object*)out);
      return FAIL(strerror(err));
    }
    char *name = entry->d_name;
    if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
    if (out->size == out->capacity) {
      if (out->capacity > SIZE_MAX / 2 / sizeof(Object*)) break;
      Object **p = realloc(out->objects, 2 * out->capacity * sizeof(Object*));
      if (!p) break;
      out->objects = p;
      out->capacity *= 2;
    }
    Object *item = (Object*)initString(name, strlen(name));
    if (!item) break;
    out->objects[out->size++] = item;
  }
  closedir(dir);
  freeObject((Object*)out);
  return FAIL("Directory too large.");
}

FN(copyPath) {
  CHECK_TEXT(2);
  FILE *src = fopen(TEXT(0), "rb");
  if (!src) return FAIL(strerror(errno));
  FILE *dst = fopen(TEXT(1), "wbx");
  if (!dst) {
    int err = errno;
    fclose(src);
    return FAIL(strerror(err));
  }
  char buf[32768];
  size_t n;
  int failed = 0;
  while ((n = fread(buf, 1, sizeof buf, src))) {
    if (fwrite(buf, 1, n, dst) != n) { failed = 1; break; }
  }
  failed |= ferror(src);
  fclose(src);
  if (fclose(dst)) failed = 1;
  if (failed) { unlink(TEXT(1)); return FAIL("Failed to copy file."); }
  return (Object*)initInt(1);
}
#endif

FN(readText) {
  CHECK_TEXT(1);
  FILE *file = fopen(TEXT(0), "rb");
  if (!file) return FAIL(strerror(errno));
  size_t n = 0, cap = 4096;
  char *data = malloc(cap);
  while (data) {
    size_t got = fread(data+n, 1, cap-n, file);
    n += got;
    if (n < cap) break;
    char *p = cap <= SIZE_MAX/2 ? realloc(data, cap*2) : NULL;
    if (!p) free(data);
    data = p;
    cap *= 2;
  }
  int failed = ferror(file);
  fclose(file);
  Object *result = (!data || failed) ? FAIL("Failed to read file.") : (Object*)initString(data,n);
  free(data);
  return result;
}

static Object *writeText(Object **args, size_t count, char *mode) {
  CHECK_TEXT(1);
  if (args[1]->type != OBJ_STRING) return FAIL("Expected string data.");
  FILE *file = fopen(TEXT(0), mode);
  if (!file) return FAIL(strerror(errno));
  size_t len = ((String*)args[1])->len;
  size_t n = fwrite(TEXT(1), 1, len, file);
  if (fclose(file) || n != len) return FAIL("Failed to write file.");
  return (Object*)initInt(n);
}

FN(overwrite) { return writeText(args, count, "wb"); }
FN(appendText) { return writeText(args, count, "ab"); }

FN(timestamp) {
  (void)args; (void)count;
  return (Object*)initInt(time(NULL));
}

FN(formatTime) {
  CHECK_TEXT(1);
  if (args[1]->type != OBJ_NUMBER_INT) return FAIL("Expected timestamp.");
  time_t t = ((Number*)args[1])->as.i;
  struct tm *local = localtime(&t);
  if (!local) return FAIL("Invalid timestamp.");
  char buf[4096];
  size_t n = strftime(buf, sizeof buf, TEXT(0), local);
  if (!n && *TEXT(0)) return FAIL("Time output empty or too long.");
  return (Object*)initString(buf, n);
}

#ifndef _WIN32
FN(parseTime) {
  CHECK_TEXT(2);
  struct tm local = { .tm_year = 70, .tm_mday = 1, .tm_isdst = -1 };
  char *end = strptime(TEXT(0), TEXT(1), &local);
  if (!end || *end) return FAIL("Time does not match format.");
  struct tm expected = local;
  errno = 0;
  time_t t = mktime(&local);
  if (errno == EOVERFLOW || expected.tm_year != local.tm_year ||
      expected.tm_mon != local.tm_mon || expected.tm_mday != local.tm_mday ||
      expected.tm_hour != local.tm_hour || expected.tm_min != local.tm_min ||
      expected.tm_sec != local.tm_sec) return FAIL("Invalid date or time.");
  return (Object*)initInt(t);
}
#endif

void initPlatformModule(SymbolTable *table) {
  registerBuiltin(table, "get_pid", pid, 0);
  registerBuiltin(table, "get_cwd", cwd, 0);
  registerBuiltin(table, "set_cwd", changeDir, 1);
  registerBuiltin(table, "setenv", setEnv, 2);
  registerBuiltin(table, "mkdir", makeDir, 1);
  registerBuiltin(table, "move", moveFile, 2);
  registerBuiltin(table, "_file_kind", fileKind, 1);
  registerBuiltin(table, "file_size", fileSize, 1);
  registerBuiltin(table, "read_text", readText, 1);
  registerBuiltin(table, "write_text", overwrite, 2);
  registerBuiltin(table, "append_text", appendText, 2);
  registerBuiltin(table, "timestamp", timestamp, 0);
  registerBuiltin(table, "format_time", formatTime, 2);
#ifndef _WIN32
  registerBuiltin(table, "parse_time", parseTime, 2);
  registerBuiltin(table, "copy", copyPath, 2);
  registerBuiltin(table, "list_dir", listDir, 1);
#endif
}
