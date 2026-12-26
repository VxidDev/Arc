#include "common.h"

static const char alphabet[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

FN(encode64) {
  REQUIRE(args[0]->type == OBJ_STRING && LEN(0) <= LIMIT, "Expected up to 32 MiB.");
  const unsigned char *p = (unsigned char*)DATA(0);
  size_t n = LEN(0);
  String *out = initString(NULL, (n+2)/3*4);
  if (!out) return NULL;
  char *q = out->value;
  for (size_t i = 0; i < n; i += 3) {
    unsigned v = p[i] << 16;
    if (i+1 < n) v |= p[i+1] << 8;
    if (i+2 < n) v |= p[i+2];
    *q++ = alphabet[v >> 18];
    *q++ = alphabet[(v >> 12) & 63];
    *q++ = i+1 < n ? alphabet[(v >> 6) & 63] : '=';
    *q++ = i+2 < n ? alphabet[v & 63] : '=';
  }
  return OBJ(out);
}

FN(decode64) {
  REQUIRE(textArg(args[0]) && LEN(0)%4 == 0, "Invalid Base64 length.");
  Buffer b = {0};
  for (size_t i = 0; i < LEN(0); i += 4) {
    unsigned v = 0, pad = 0;
    for (size_t j = 0; j < 4; j++) {
      char c = DATA(0)[i+j];
      v <<= 6;
      if (c == '=' && i+4 == LEN(0) && j >= 2) { pad++; continue; }
      const char *p = strchr(alphabet, c);
      if (!p || pad) goto invalid;
      v |= (unsigned)(p - alphabet);
    }
    if ((pad == 1 && (v & 255)) || (pad == 2 && (v & 65535))) goto invalid;
    unsigned char bytes[] = {v >> 16, v >> 8, v};
    if (!append(&b, bytes, 3-pad)) goto invalid;
  }
  return finish(&b);
invalid:
  free(b.data);
  return FAIL("Invalid Base64 or decoded data too large.");
}

FN(uuid4) {
  (void)args;
  unsigned char bytes[16];
  FILE *fp = fopen("/dev/urandom", "rb");
  REQUIRE(fp, "Cannot open OS random source.");
  size_t n = fread(bytes, 1, sizeof bytes, fp);
  fclose(fp);
  REQUIRE(n == sizeof bytes, "Cannot read OS random source.");
  bytes[6] = (bytes[6] & 15) | 64;
  bytes[8] = (bytes[8] & 63) | 128;
  char out[37], *p = out;
  for (int i = 0; i < 16; i++) {
    if (i == 4 || i == 6 || i == 8 || i == 10) *p++ = '-';
    snprintf(p, 3, "%02x", bytes[i]);
    p += 2;
  }
  return str(out);
}

FN(parseCsv) {
  REQUIRE(args[0]->type == OBJ_STRING, "Expected CSV string.");
  char *s = DATA(0);
  size_t n = LEN(0), i = 0;
  List *rows = array(), *row = NULL;
  Buffer field = {0};
  while (i < n) {
    row = array();
    if (!row) goto fail;
    if (s[i] != '\r' && s[i] != '\n') {
      for (;;) {
        if (i < n && s[i] == '"') {
          i++;
          for (;;) {
            if (i == n) goto fail;
            if (s[i] == '"') {
              i++;
              if (i == n || s[i] != '"') break;
            }
            if (!append(&field, s+i++, 1)) goto fail;
          }
        } else {
          size_t start = i;
          while (i < n && s[i] != ',' && s[i] != '\r' && s[i] != '\n') {
            if (s[i++] == '"') goto fail;
          }
          if (!append(&field, s+start, i-start)) goto fail;
        }
        if (!push(row, finish(&field))) goto fail;
        if (i == n || s[i] != ',') break;
        i++;
      }
    }
    if (i < n && s[i] != '\r' && s[i] != '\n') goto fail;
    if (i < n && s[i] == '\r') i++;
    if (i < n && s[i] == '\n') i++;
    bool ok = push(rows, OBJ(row));
    row = NULL;
    if (!ok) goto fail;
  }
  return OBJ(rows);
fail:
  free(field.data);
  freeObject(OBJ(row));
  freeObject(OBJ(rows));
  return FAIL("Invalid CSV or field too large.");
}

FN(writeCsv) {
  REQUIRE(args[0]->type == OBJ_LIST, "Expected CSV rows.");
  Buffer b = {0};
  List *rows = LIST(args[0]);
  for (size_t i = 0; i < rows->size; i++) {
    if (rows->objects[i]->type != OBJ_LIST) goto fail;
    List *row = LIST(rows->objects[i]);
    for (size_t j = 0; j < row->size; j++) {
      if (j && !append(&b, ",", 1)) goto fail;
      Object *cell = row->objects[j];
      if (cell->type != OBJ_STRING) goto fail;
      String *s = STR(cell);
      bool quote = (!s->len && row->size == 1);
      for (size_t k = 0; k < s->len; k++)
        if (strchr(",\"\r\n", s->value[k])) quote = true;
      if (quote && !append(&b, "\"", 1)) goto fail;
      for (size_t k = 0; k < s->len; k++) {
        if (s->value[k] == '"' && !append(&b, "\"", 1)) goto fail;
        if (!append(&b, s->value+k, 1)) goto fail;
      }
      if (quote && !append(&b, "\"", 1)) goto fail;
    }
    if (!append(&b, "\r\n", 2)) goto fail;
  }
  return finish(&b);
fail:
  free(b.data);
  return FAIL("Expected rows of strings with at most 32 MiB of CSV output.");
}

void init_csv(SymbolTable *table) {
  BIND("csv_parse", parseCsv, 1);
  BIND("csv_stringify", writeCsv, 1);
}
void init_base64(SymbolTable *table) {
  BIND("base64_encode", encode64, 1);
  BIND("base64_decode", decode64, 1);
}
void init_uuid(SymbolTable *table) { BIND("uuid4", uuid4, 0); }
