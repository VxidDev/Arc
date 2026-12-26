#include "common.h"
#include <sqlite3.h>
#include <ctype.h>

static void releaseDb(void *ptr) { sqlite3_close_v2(ptr); }

static sqlite3 *database(Object *obj) {
  if (obj->type != OBJ_POINTER || ((Pointer*)obj)->cleanup != releaseDb) return NULL;
  return ((Pointer*)obj)->ptr;
}

FN(openDb) {
  REQUIRE(textArg(args[0]), "Expected database path.");
  sqlite3 *db = NULL;
  if (sqlite3_open(DATA(0), &db) != SQLITE_OK) {
    Object *error = FAIL(sqlite3_errmsg(db));
    sqlite3_close(db);
    return error;
  }
  Pointer *handle = initPointerWithCleanup(db, releaseDb);
  if (!handle) sqlite3_close(db);
  return OBJ(handle);
}

FN(closeDb) {
  sqlite3 *db = database(args[0]);
  REQUIRE(db, "Expected open database.");
  REQUIRE(sqlite3_close(db) == SQLITE_OK, "Database busy.");
  ((Pointer*)args[0])->ptr = NULL;
  return initNull();
}

static int bindValue(sqlite3_stmt *stmt, int index, Object *v) {
  switch (v->type) {
    case OBJ_NULL: return sqlite3_bind_null(stmt, index);
    case OBJ_NUMBER_INT: return sqlite3_bind_int64(stmt, index, ((Number*)v)->as.i);
    case OBJ_NUMBER_FLOAT: return sqlite3_bind_double(stmt, index, ((Number*)v)->as.f);
    case OBJ_STRING:
      return sqlite3_bind_text64(stmt, index, STR(v)->value, STR(v)->len,
                                 SQLITE_TRANSIENT, SQLITE_UTF8);
    default: return SQLITE_MISMATCH;
  }
}

static Object *column(sqlite3_stmt *stmt, int i) {
  switch (sqlite3_column_type(stmt, i)) {
    case SQLITE_NULL: return initNull();
    case SQLITE_INTEGER: return OBJ(initInt(sqlite3_column_int64(stmt, i)));
    case SQLITE_FLOAT: return OBJ(initFloat(sqlite3_column_double(stmt, i)));
    case SQLITE_TEXT: {
      const char *text = (const char*)sqlite3_column_text(stmt, i);
      return text ? strn(text, sqlite3_column_bytes(stmt, i)) : NULL;
    }
    default: return NULL;
  }
}

FN(query) {
  sqlite3 *db = database(args[0]);
  REQUIRE(db && textArg(args[1]) && args[2]->type == OBJ_LIST,
          "Expected database, SQL text and parameter list.");
  sqlite3_stmt *stmt = NULL;
  const char *tail = NULL;
  if (sqlite3_prepare_v2(db, DATA(1), -1, &stmt, &tail) != SQLITE_OK)
    return FAIL(sqlite3_errmsg(db));
  List *params = LIST(args[2]);
  List *rows = array();
  Object *error = NULL;
  while (*tail && isspace((unsigned char)*tail)) tail++;
  if (!stmt || *tail || params->size != (size_t)sqlite3_bind_parameter_count(stmt)) {
    error = FAIL("Expected one statement and matching parameters.");
    goto done;
  }
  for (size_t i = 0; i < params->size; i++) {
    if (bindValue(stmt, i+1, params->objects[i]) != SQLITE_OK) {
      error = FAIL("Cannot bind SQL parameter.");
      goto done;
    }
  }
  int rc;
  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    List *row = array();
    if (!push(rows, OBJ(row))) { error = FAIL("Cannot allocate row."); goto done; }
    for (int i = 0; i < sqlite3_column_count(stmt); i++) {
      if (!push(row, column(stmt, i))) {
        error = FAIL("Cannot read SQL column. Convert BLOBs to text.");
        goto done;
      }
    }
  }
  if (rc != SQLITE_DONE) error = FAIL(sqlite3_errmsg(db));
done:
  sqlite3_finalize(stmt);
  if (error) { freeObject(OBJ(rows)); return error; }
  return OBJ(rows);
}

void init_sqlite(SymbolTable *table) {
  BIND("sqlite_open", openDb, 1);
  BIND("sqlite_query", query, 3);
  BIND("sqlite_close", closeDb, 1);
}
