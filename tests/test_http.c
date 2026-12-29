/* Request parser and response builder of the web server. Built and run by
 * tests/test_clib.sh with AddressSanitizer. */
#include "../stdlib/clib/net/axionetd/include/http.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed = 0;

#define CHECK(cond, label) do { \
  if (!(cond)) { printf("  FAIL  %s\n", label); failed = 1; } \
} while (0)

/* An exactly sized heap copy, so that reading past the end is reported. */
static bool parse(AxioRequest *req, char **buf, const char *text, axio_MemoryPool *pool) {
  free(*buf);
  *buf = strdup(text);
  memset(req, 0, sizeof(*req));
  return parseRequest(req, *buf, pool);
}

int main(void) {
  axio_MemoryPool *queryPool = axio_poolCreate(sizeof(AxioQueryParam) * AXIO_MAX_QUERY_PARAMS, 16);
  axio_MemoryPool *responsePool = axio_poolCreate(16384, 4);
  AxioRequest *req = malloc(sizeof(*req));
  char *buf = NULL;

  CHECK(parse(req, &buf, "GET /hello?a=1&b=two HTTP/1.1\r\nHost: x\r\nContent-Type: text/plain\r\n\r\n", queryPool), "parses");
  CHECK(strcmp(req->method, "GET") == 0, "method");
  CHECK(strcmp(req->path, "/hello") == 0, "path");
  CHECK(req->queryParamAmount == 2, "query parameters");
  CHECK(req->headerAmount == 2 && strcmp(req->headers[0].value, "x") == 0, "headers");
  CHECK(strcmp(req->contentType, "text/plain") == 0, "content type");

  CHECK(parse(req, &buf, "GET / HTTP/1.1\r\n\r\n", queryPool), "no headers");
  CHECK(req->headerAmount == 0, "no headers: count");

  /* a path that is long compared to the rest used to push the parser past the end */
  CHECK(parse(req, &buf, "GET /aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa HTTP/1.1\r\n\r\n", queryPool), "long path");

  CHECK(!parse(req, &buf, "GET", queryPool), "method only is rejected");
  CHECK(!parse(req, &buf, "", queryPool), "empty request is rejected");
  CHECK(!parse(req, &buf, "GET ", queryPool), "missing path is rejected");
  CHECK(!parse(req, &buf, "GET /x", queryPool), "missing line end is rejected");

  char big[400];
  strcpy(big, "GET / HTTP/1.1\r\nContent-Type: ");
  memset(big + strlen(big) , 'x', 200);
  big[30 + 200] = '\0';
  strcat(big, "\r\n\r\n");
  CHECK(parse(req, &buf, big, queryPool), "long content type");
  CHECK(strlen(req->contentType) == sizeof(req->contentType) - 1, "content type is truncated");

  CHECK(parse(req, &buf, "POST / HTTP/1.1\r\nContent-Type: application/json\r\nX: y\r\n\r\n{\"a\": 5}", queryPool), "JSON request");
  CHECK(AxioRequest_parseJSON(req), "JSON body");
  if (req->json) {
    CHECK(yyjson_get_int(yyjson_obj_get(yyjson_doc_get_root(req->json), "a")) == 5, "JSON value");
    yyjson_doc_free(req->json);
  }

  AxioResponse resp = {0};
  AxioHeader extra = {"X-Test", "1", 6, 1};
  HTMLResponse(&resp, "<p>", 200, &extra, 1, responsePool);
  CHECK(resp.response && strstr(resp.response, "Content-Type: text/html\r\n"), "HTML response has its content type");
  CHECK(resp.response && strstr(resp.response, "X-Test: 1\r\n"), "HTML response keeps other headers");
  CHECK(resp.response && strstr(resp.response, "\r\n\r\n<p>"), "HTML response body");

  free(buf);
  free(req);
  if (!failed) printf("  test_http passed\n");
  return failed;
}
