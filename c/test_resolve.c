/* Checks dcf_resolve and dcf_merge: defaults appear after resolve, overlays merge recursively. */
#define DCF_IMPLEMENTATION
#include "dcf.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char schema_text[] =
  "type Port = u16 min 1\n"
  "port: Port = 8080\n"
  "ports: [Port] = [80]\n"
  "timeout: duration = 5s min 100ms\n"
  "env?: map { string max 16 }\n"
  "services?: map { { host: string, port: Port = 443 } }\n"
  "database: {\n"
  "  path: string\n"
  "  cache_size: size = 64KiB min 4KiB\n"
  "}\n"
  "routes: [{ method: GET | POST = GET, path: string }]\n"
  "storage: { kind: \"local\", path: string } | { kind: \"s3\", bucket: string, region: string = us-east-1 }\n";
static const char data_text[] =
  "database.path = x.db\n"
  "env { MODE = fast }\n"
  "services { api { host = api.local } }\n"
  "routes = [ { path = / }, { method = POST, path = /a } ]\n"
  "storage { kind = s3, bucket = backups }\n";
static const char overlay_text[] =
  "port = 9090\n"
  "env { DEBUG = on }\n";

static void count_errors(const dcf_problem *p, void *user) {
  (void)p;
  (*(size_t *)user)++;
}

int main(void) {
  dcf_problem problem;
  dcf_schema *schema = NULL;
  dcf_document *document = NULL;
  dcf_document *overlay = NULL;
  assert(dcf_schema_parse(schema_text, strlen(schema_text), &schema, &problem) == DCF_OK);
  assert(dcf_parse(data_text, strlen(data_text), &document, &problem) == DCF_OK);
  assert(dcf_parse(overlay_text, strlen(overlay_text), &overlay, &problem) == DCF_OK);
  assert(dcf_merge(document, dcf_root(overlay)) == DCF_OK);
  dcf_free(overlay);
  assert(dcf_resolve(document, schema, &problem) == DCF_OK);
  const dcf_value *root = dcf_root(document);
  assert(dcf_uint64(dcf_get(root, "port")) == 9090);
  assert(dcf_uint64(dcf_at(dcf_get(root, "ports"), 0)) == 80);
  assert(dcf_duration_ns(dcf_get(root, "timeout")) == 5000000000ULL);
  assert(strcmp(dcf_string(dcf_get(dcf_get(root, "env"), "MODE"), NULL), "fast") == 0);
  assert(strcmp(dcf_string(dcf_get(dcf_get(root, "env"), "DEBUG"), NULL), "on") == 0);
  assert(dcf_size_bytes(dcf_get(dcf_get(root, "database"), "cache_size")) == 65536ULL);
  assert(dcf_uint64(dcf_get(dcf_get(dcf_get(root, "services"), "api"), "port")) == 443);
  assert(strcmp(dcf_string(dcf_get(dcf_at(dcf_get(root, "routes"), 0), "method"), NULL), "GET") == 0);
  assert(strcmp(dcf_string(dcf_get(dcf_at(dcf_get(root, "routes"), 1), "method"), NULL), "POST") == 0);
  assert(strcmp(dcf_string(dcf_get(dcf_get(root, "storage"), "region"), NULL), "us-east-1") == 0);
  assert(dcf_get(root, "absent")->kind == DCF_MISSING && dcf_int64(dcf_get(root, "absent")) == 0);
  dcf_free(document);

  /* Multi-error check_all reports all errors in one pass. */
  const char *bad_text = "port = 0\nunknown_key = 1\n";
  dcf_document *bad = NULL;
  assert(dcf_parse(bad_text, strlen(bad_text), &bad, &problem) == DCF_OK);
  size_t err_count = 0;
  assert(dcf_check_all(dcf_root(bad), schema, count_errors, &err_count) == DCF_DATA);
  assert(err_count >= 5); /* port below min, unknown_key, missing database, routes, storage */
  dcf_free(bad);
  dcf_schema_free(schema);
  puts("PASS dcf_resolve, dcf_merge, dcf_check_all, and union resolve");
  return 0;
}
