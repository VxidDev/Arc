#include "common.h"
#include <curl/curl.h>

static size_t receive(char *data, size_t size, size_t nmemb, void *ctx) {
  size_t n = size * nmemb;
  return append(ctx, data, n) ? n : 0;
}

static size_t header(char *data, size_t size, size_t nmemb, void *ctx) {
  size_t n = size * nmemb;
  List *headers = ctx;
  if (n >= 5 && !memcmp(data, "HTTP/", 5)) {
    while (headers->size) freeObject(headers->objects[--headers->size]);
    return n;
  }
  char *colon = memchr(data, ':', n);
  if (!colon) return n;
  char *value = colon+1, *end = data+n;
  while (value < end && (*value == ' ' || *value == '\t')) value++;
  while (end > value && (end[-1] == '\r' || end[-1] == '\n')) end--;
  List *pair = array();
  if (!push(pair, strn(data, colon-data)) || !push(pair, strn(value, end-value))) {
    freeObject(OBJ(pair));
    return 0;
  }
  return push(headers, OBJ(pair)) ? n : 0;
}

FN(request) {
  REQUIRE(textArg(args[0]) && textArg(args[1]) &&
          (args[2]->type == OBJ_NULL || args[2]->type == OBJ_STRING),
          "Expected HTTP method, URL, and text or null.");
  const char *method = DATA(0);
  REQUIRE(!strcmp(method,"GET") || !strcmp(method,"HEAD") || !strcmp(method,"POST") ||
          !strcmp(method,"PUT") || !strcmp(method,"PATCH") || !strcmp(method,"DELETE"),
          "Unsupported HTTP method.");
  CURL *curl = curl_easy_init();
  REQUIRE(curl, "Cannot initialize HTTP client.");
  List *headers = array();
  Buffer body = {0};
  CURLcode rc = CURLE_OUT_OF_MEMORY;
  long status = 0;
  if (!headers) goto done;
#define SET(option, value) do { rc = curl_easy_setopt(curl, option, value); if (rc) goto done; } while (0)
  SET(CURLOPT_URL, DATA(1));
#if LIBCURL_VERSION_NUM >= 0x075500
  SET(CURLOPT_PROTOCOLS_STR, "http,https");
#else
  SET(CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
  SET(CURLOPT_TIMEOUT, 15L);
  SET(CURLOPT_NOSIGNAL, 1L);
  SET(CURLOPT_CUSTOMREQUEST, method);
  if (!strcmp(method, "HEAD")) SET(CURLOPT_NOBODY, 1L);
  else if (args[2]->type == OBJ_STRING) {
    SET(CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)LEN(2));
    SET(CURLOPT_POSTFIELDS, DATA(2));
  }
  SET(CURLOPT_WRITEFUNCTION, receive);
  SET(CURLOPT_WRITEDATA, &body);
  SET(CURLOPT_HEADERFUNCTION, header);
  SET(CURLOPT_HEADERDATA, headers);
#undef SET
  rc = curl_easy_perform(curl);
  if (!rc) rc = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
done:
  curl_easy_cleanup(curl);
  if (rc) {
    freeObject(OBJ(headers));
    free(body.data);
    return FAIL(curl_easy_strerror(rc));
  }
  return triple(OBJ(initInt(status)), finish(&body), OBJ(headers));
}

void init_http(SymbolTable *table) { BIND("http_request", request, 3); }
