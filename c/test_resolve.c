/* Checks dcf_resolve: defaults appear in the document after a check. */
#define DCF_IMPLEMENTATION
#include "dcf.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char schema_text[] =
  "port: u16 = 8080\n"
  "ports: [u16 min 1] = [80]\n"
  "env: map [string max 16]\n"
  "database: {\n"
  "  path: string required\n"
  "  cache_size: usize = 65536\n"
  "}\n"
  "routes: [{ method: GET | POST = GET, path: string }]\n";
static const char data_text[] =
  "database.path = x.db\nenv { MODE = fast }\nroutes = [ { path = / }, { method = POST, path = /a } ]\n";

int main(void) {
  dcf_problem problem;
  dcf_schema *schema = NULL;
  dcf_document *document = NULL;
  assert(dcf_schema_parse(schema_text, strlen(schema_text), &schema, &problem) == DCF_OK);
  assert(dcf_parse(data_text, strlen(data_text), &document, &problem) == DCF_OK);
  assert(dcf_resolve(document, schema, &problem) == DCF_OK);
  dcf_schema_free(schema);
  const dcf_value *root = dcf_root(document);
  assert(dcf_uint64(dcf_get(root, "port")) == 8080);
  assert(dcf_uint64(dcf_at(dcf_get(root, "ports"), 0)) == 80);
  assert(strcmp(dcf_string(dcf_get(dcf_get(root, "env"), "MODE"), NULL), "fast") == 0);
  assert(dcf_uint64(dcf_get(dcf_get(root, "database"), "cache_size")) == 65536);
  assert(strcmp(dcf_string(dcf_get(dcf_at(dcf_get(root, "routes"), 0), "method"), NULL), "GET") == 0);
  assert(strcmp(dcf_string(dcf_get(dcf_at(dcf_get(root, "routes"), 1), "method"), NULL), "POST") == 0);
  assert(dcf_get(root, "absent")->kind == DCF_MISSING && dcf_int64(dcf_get(root, "absent")) == 0);
  dcf_free(document);
  puts("PASS dcf_resolve fills defaults");
  return 0;
}
