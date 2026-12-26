#include "common.h"
#include <archive.h>
#include <archive_entry.h>
#include <fcntl.h>
#include <unistd.h>
#include <zlib.h>

FN(gzipWrite) {
  REQUIRE(textArg(args[0]) && args[1]->type == OBJ_STRING && LEN(1) <= LIMIT,
          "Expected path and up to 32 MiB of data.");
  gzFile file = gzopen(DATA(0), "wb");
  REQUIRE(file, "Cannot create gzip file.");
  int n = gzwrite(file, DATA(1), LEN(1));
  REQUIRE(gzclose(file) == Z_OK && n == (int)LEN(1), "Cannot write gzip file.");
  return initNull();
}

FN(gzipRead) {
  REQUIRE(textArg(args[0]), "Expected gzip path.");
  gzFile file = gzopen(DATA(0), "rb");
  REQUIRE(file, "Cannot open gzip file.");
  Buffer b = {0};
  char chunk[16384];
  int n = -1;
  if (!gzdirect(file)) {
    while ((n = gzread(file, chunk, sizeof chunk)) > 0)
      if (!append(&b, chunk, n)) break;
  }
  if (gzclose(file) != Z_OK || n != 0) {
    free(b.data);
    return FAIL("Invalid gzip or output exceeds 32 MiB.");
  }
  return finish(&b);
}

static bool validName(const char *s) {
  if (strpbrk(s, ":\\")) return false;
  for (;;) {
    size_t len = strcspn(s, "/");
    if (!len || (len == 1 && *s == '.') || (len == 2 && !memcmp(s, "..", 2))) return false;
    if (!s[len]) return true;
    s += len+1;
  }
}

FN(zipWrite) {
  REQUIRE(textArg(args[0]) && args[1]->type == OBJ_LIST, "Expected ZIP path and entries.");
  List *items = LIST(args[1]);
  for (size_t i = 0; i < items->size; i++) {
    Object *item = items->objects[i];
    REQUIRE(item->type == OBJ_LIST && LIST(item)->size == 2, "Expected [name, data].");
    Object **p = LIST(item)->objects;
    REQUIRE(textArg(p[0]) && validName(STR(p[0])->value) &&
            p[1]->type == OBJ_STRING && STR(p[1])->len <= LIMIT, "Invalid ZIP member.");
    for (size_t j = 0; j < i; j++)
      REQUIRE(strcmp(STR(LIST(items->objects[j])->objects[0])->value, STR(p[0])->value),
              "Duplicate ZIP member.");
  }
  int fd = open(DATA(0), O_WRONLY | O_CREAT | O_EXCL, 0666);
  REQUIRE(fd >= 0, "Expected a new ZIP path.");
  struct archive *a = archive_write_new();
  bool ok = a && archive_write_set_format_zip(a) == ARCHIVE_OK &&
            archive_write_open_fd(a, fd) == ARCHIVE_OK;
  for (size_t i = 0; ok && i < items->size; i++) {
    Object **p = LIST(items->objects[i])->objects;
    String *data = STR(p[1]);
    struct archive_entry *e = archive_entry_new();
    if (!e) { ok = false; break; }
    archive_entry_set_pathname(e, STR(p[0])->value);
    archive_entry_set_size(e, data->len);
    archive_entry_set_filetype(e, AE_IFREG);
    archive_entry_set_perm(e, 0644);
    ok = archive_write_header(a,e) == ARCHIVE_OK &&
         archive_write_data(a,data->value,data->len) == (la_ssize_t)data->len;
    archive_entry_free(e);
  }
  if (a) {
    if (archive_write_close(a) != ARCHIVE_OK) ok = false;
    archive_write_free(a);
  }
  if (close(fd)) ok = false;
  if (!ok) { unlink(DATA(0)); return FAIL("Failed to write ZIP."); }
  return initNull();
}

static Object *readZip(Object **args, bool listing) {
  REQUIRE(textArg(args[0]) && (listing || textArg(args[1])), "Expected path and member name.");
  struct archive *a = archive_read_new();
  if (!a) return NULL;
  List *names = listing ? array() : NULL;
  Object *out = NULL;
  struct archive_entry *entry;
  archive_read_support_format_zip(a);
  if (archive_read_open_filename(a, DATA(0), 16384) != ARCHIVE_OK) goto done;
  int rc;
  while ((rc = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
    const char *name = archive_entry_pathname(entry);
    if (!name) break;
    if (listing) {
      if (!push(names, str(name))) break;
    } else if (!strcmp(DATA(1), name)) {
      Buffer b = {0};
      char chunk[16384];
      la_ssize_t n;
      while ((n = archive_read_data(a, chunk, sizeof chunk)) > 0)
        if (!append(&b, chunk, n)) break;
      if (n == 0) out = finish(&b);
      else free(b.data);
      break;
    }
    if (archive_read_data_skip(a) != ARCHIVE_OK) break;
  }
  if (listing && rc == ARCHIVE_EOF) { out = OBJ(names); names = NULL; }
done:
  freeObject(OBJ(names));
  archive_read_free(a);
  return out ? out : FAIL("Invalid ZIP, missing member or output exceeds 32 MiB.");
}
FN(zipNames) { return readZip(args, true); }
FN(zipRead) { return readZip(args, false); }

void init_compression(SymbolTable *table) {
  BIND("gzip_write", gzipWrite, 2);
  BIND("gzip_read", gzipRead, 1);
  BIND("zip_write", zipWrite, 2);
  BIND("zip_read", zipRead, 2);
  BIND("zip_names", zipNames, 1);
}
