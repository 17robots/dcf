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

static char *dup_cstr(const char *s) {
  size_t n = strlen(s);
  char *out = (char *)malloc(n + 1);
  if (out) memcpy(out, s, n + 1);
  return out;
}

static int test_c_loader(void *user, const char *from_path, const char *import_path,
                         char **out_resolved, char **out_text, size_t *out_length,
                         char *err_buf, size_t err_cap) {
  (void)user;
  (void)from_path;
  const char *src = NULL;
  if (strcmp(import_path, "types.schema.dcf") == 0) src = "type Port = u16 min 1\n";
  else if (strcmp(import_path, "base.schema.dcf") == 0) src = "use types.schema.dcf\nname: string\n";
  else if (strcmp(import_path, "app.schema.dcf") == 0) src = "use types.schema.dcf\nhost: string = localhost\nport: Port = 8080\n";
  else if (strcmp(import_path, "cycle_a.schema.dcf") == 0) src = "use cycle_b.schema.dcf\n";
  else if (strcmp(import_path, "cycle_b.schema.dcf") == 0) src = "use cycle_a.schema.dcf\n";
  else if (strcmp(import_path, "data_base.dcf") == 0) src = "name = base_app\nport = 8080\ndb { host = local.db, port = 5432 }\n";
  else if (strcmp(import_path, "data_db.dcf") == 0) src = "host = replica.db\nport = 5432\n";
  else if (strcmp(import_path, "data_cyc_a.dcf") == 0) src = "use data_cyc_b.dcf\n";
  else if (strcmp(import_path, "data_cyc_b.dcf") == 0) src = "use data_cyc_a.dcf\n";
  if (!src) {
    snprintf(err_buf, err_cap, "missing %s", import_path);
    return 0;
  }
  *out_resolved = dup_cstr(import_path);
  *out_text = dup_cstr(src);
  *out_length = strlen(src);
  return 1;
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

  /* Schema imports (root `use` + type-position `app: use ...`) and `dcf_schema_merge`. */
  const char *imp_src =
    "use base.schema.dcf\n"
    "use types.schema.dcf\n"
    "app: use app.schema.dcf\n"
    "extra: Port = 9000\n";
  dcf_schema *imp_schema = NULL;
  assert(dcf_schema_parse_with_loader(imp_src, strlen(imp_src), "main.schema.dcf", test_c_loader, NULL, &imp_schema, &problem) == DCF_OK);
  dcf_document *imp_doc = NULL;
  const char *imp_data = "name = svc\napp { port = 4000 }\n";
  assert(dcf_parse(imp_data, strlen(imp_data), &imp_doc, &problem) == DCF_OK);
  assert(dcf_resolve(imp_doc, imp_schema, &problem) == DCF_OK);
  assert(strcmp(dcf_string(dcf_get(dcf_get(dcf_root(imp_doc), "app"), "host"), NULL), "localhost") == 0);
  assert(dcf_uint64(dcf_get(dcf_root(imp_doc), "extra")) == 9000);
  dcf_free(imp_doc);

  /* Cycle and key conflict must fail. */
  dcf_schema *bad_imp = NULL;
  assert(dcf_schema_parse_with_loader("use cycle_a.schema.dcf\n", 23, "root.schema.dcf", test_c_loader, NULL, &bad_imp, &problem) != DCF_OK);
  assert(bad_imp == NULL);
  assert(dcf_schema_parse_with_loader("use base.schema.dcf\nname: int\n", 30, "root.schema.dcf", test_c_loader, NULL, &bad_imp, &problem) != DCF_OK);
  assert(bad_imp == NULL);

  /* dcf_schema_merge combines disjoint schemas and rejects conflicts. */
  dcf_schema *extra = NULL, *merged = NULL, *dup_s = NULL;
  assert(dcf_schema_parse("metrics: bool = true\n", 21, &extra, &problem) == DCF_OK);
  assert(dcf_schema_merge(imp_schema, extra, &merged, &problem) == DCF_OK);
  dcf_schema_free(imp_schema);
  dcf_schema_free(extra);
  dcf_document *m_doc = NULL;
  assert(dcf_parse("name = svc\napp { port = 4000 }\n", 31, &m_doc, &problem) == DCF_OK);
  assert(dcf_resolve(m_doc, merged, &problem) == DCF_OK);
  assert(dcf_bool(dcf_get(dcf_root(m_doc), "metrics")) == 1);
  dcf_free(m_doc);

  assert(dcf_schema_parse("name: int\n", 10, &dup_s, &problem) == DCF_OK);
  dcf_schema *conflict_merged = NULL;
  assert(dcf_schema_merge(merged, dup_s, &conflict_merged, &problem) == DCF_SCHEMA);
  assert(conflict_merged == NULL);
  dcf_schema_free(dup_s);
  dcf_schema_free(merged);

  /* Freeform `any` schema type, `map { any }`, `[any]`, and default resolution. */
  const char *any_sch_src =
    "name: string\n"
    "extra?: any\n"
    "metadata: any = {}\n"
    "items: [any]\n"
    "plugins?: map { any }\n";
  dcf_schema *any_sch = NULL;
  assert(dcf_schema_parse(any_sch_src, strlen(any_sch_src), &any_sch, &problem) == DCF_OK);
  const char *any_data_src =
    "name = app\n"
    "extra { nested = [1, true, hello] }\n"
    "items = [1, \"two\", { k = v }]\n"
    "plugins { a = 1, b { c = true } }\n";
  dcf_document *any_doc = NULL;
  assert(dcf_parse(any_data_src, strlen(any_data_src), &any_doc, &problem) == DCF_OK);
  assert(dcf_resolve(any_doc, any_sch, &problem) == DCF_OK);
  assert(dcf_get(dcf_root(any_doc), "metadata")->kind == DCF_TABLE);
  assert(dcf_length(dcf_get(dcf_root(any_doc), "metadata")) == 0);
  assert(dcf_int64(dcf_get(dcf_get(dcf_root(any_doc), "plugins"), "a")) == 1);
  dcf_free(any_doc);
  dcf_schema_free(any_sch);

  /* `any` rejects limits/formats and cannot be shadowed by an alias. */
  dcf_schema *bad_any = NULL;
  assert(dcf_schema_parse("x: any min 1\n", 13, &bad_any, &problem) == DCF_SCHEMA);
  assert(dcf_schema_parse("type any = string\n", 18, &bad_any, &problem) == DCF_SCHEMA);

  /* Data `extend <path>` (overlay) vs strict `use <path>`, value-position use, and cycle detection. */
  dcf_document *use_doc = NULL;
  const char *use_data =
    "extend data_base.dcf\n"
    "port = 443\n"
    "db.host = prod.db\n"
    "backup = use data_db.dcf\n";
  assert(dcf_parse_with_loader(use_data, strlen(use_data), "prod.dcf", test_c_loader, NULL, &use_doc, &problem) == DCF_OK);
  assert(strcmp(dcf_string(dcf_get(dcf_root(use_doc), "name"), NULL), "base_app") == 0);
  assert(dcf_uint64(dcf_get(dcf_root(use_doc), "port")) == 443);
  assert(strcmp(dcf_string(dcf_get(dcf_get(dcf_root(use_doc), "db"), "host"), NULL), "prod.db") == 0);
  assert(dcf_uint64(dcf_get(dcf_get(dcf_root(use_doc), "db"), "port")) == 5432);
  assert(strcmp(dcf_string(dcf_get(dcf_get(dcf_root(use_doc), "backup"), "host"), NULL), "replica.db") == 0);
  dcf_free(use_doc);

  dcf_document *bad_use = NULL;
  assert(dcf_parse_with_loader("use data_base.dcf\nport = 443\n", 29, "prod.dcf", test_c_loader, NULL, &bad_use, &problem) == DCF_SYNTAX);
  assert(bad_use == NULL);
  assert(dcf_parse_with_loader("use data_cyc_a.dcf\n", 19, "root.dcf", test_c_loader, NULL, &bad_use, &problem) == DCF_SYNTAX);
  assert(bad_use == NULL);
  assert(dcf_parse("use data_base.dcf\n", 18, &bad_use, &problem) == DCF_SYNTAX);
  assert(bad_use == NULL);

  /* Schema `extend` overrides defaults & rules at root and inside inline table blocks. */
  const char *ext_sch_src =
    "extend app.schema.dcf\n"
    "port: Port = 9999\n"
    "inner: { extend app.schema.dcf, port: Port = 7777, label: string }\n";
  dcf_schema *ext_sch = NULL;
  assert(dcf_schema_parse_with_loader(ext_sch_src, strlen(ext_sch_src), "derived.schema.dcf", test_c_loader, NULL, &ext_sch, &problem) == DCF_OK);
  dcf_document *ext_doc = NULL;
  assert(dcf_parse("inner { label = ok }\n", 21, &ext_doc, &problem) == DCF_OK);
  assert(dcf_resolve(ext_doc, ext_sch, &problem) == DCF_OK);
  assert(dcf_uint64(dcf_get(dcf_root(ext_doc), "port")) == 9999);
  assert(dcf_uint64(dcf_get(dcf_get(dcf_root(ext_doc), "inner"), "port")) == 7777);
  dcf_free(ext_doc);
  dcf_schema_free(ext_sch);

  /* dcf_write serializer round-trip test. */
  const char *write_src =
    "name = \"hello world\"\n"
    "port = 8080\n"
    "neg = -9223372036854775808\n"
    "big = 18446744073709551615\n"
    "ratio = 3.5\n"
    "enabled = true\n"
    "timeout = 250ms\n"
    "max_body = 10MiB\n"
    "tags = [alpha, \"with space\"]\n"
    "db {\n"
    "  host = \"127.0.0.1\"\n"
    "  port = 5432\n"
    "}\n";
  dcf_document *wdoc1 = NULL;
  assert(dcf_parse(write_src, strlen(write_src), &wdoc1, &problem) == DCF_OK);
  char *written = NULL;
  size_t written_len = 0;
  assert(dcf_write(dcf_root(wdoc1), &written, &written_len) == DCF_OK);
  assert(written != NULL && written_len == strlen(written));
  dcf_document *wdoc2 = NULL;
  assert(dcf_parse(written, written_len, &wdoc2, &problem) == DCF_OK);
  assert(strcmp(dcf_string(dcf_get(dcf_root(wdoc2), "name"), NULL), "hello world") == 0);
  assert(dcf_uint64(dcf_get(dcf_root(wdoc2), "port")) == 8080);
  assert(dcf_int64(dcf_get(dcf_root(wdoc2), "neg")) == INT64_MIN);
  assert(dcf_uint64(dcf_get(dcf_root(wdoc2), "big")) == UINT64_MAX);
  assert(dcf_float64(dcf_get(dcf_root(wdoc2), "ratio")) == 3.5);
  assert(dcf_bool(dcf_get(dcf_root(wdoc2), "enabled")) == 1);
  assert(dcf_duration_ns(dcf_get(dcf_root(wdoc2), "timeout")) == 250000000ULL);
  assert(dcf_size_bytes(dcf_get(dcf_root(wdoc2), "max_body")) == 10485760ULL);
  assert(strcmp(dcf_string(dcf_at(dcf_get(dcf_root(wdoc2), "tags"), 1), NULL), "with space") == 0);
  assert(strcmp(dcf_string(dcf_get(dcf_get(dcf_root(wdoc2), "db"), "host"), NULL), "127.0.0.1") == 0);
  free(written);
  dcf_free(wdoc1);
  dcf_free(wdoc2);

  /* General type unions + open tables (`...: TYPE`) under ASan/UBSan. */
  const char *t2_schema_src =
    "type Ingress = { host: string min 1, path: string = \"/\" }\n"
    "type Flag = { enabled: bool = true }\n"
    "ingress: string min 1 | Ingress = \"localhost/\"\n"
    "cmd: string min 1 | [string] min 1\n"
    "spec: { kind: string, ...: any }\n"
    "flags?: { ...: Flag }\n";
  dcf_schema *t2_schema = NULL;
  assert(dcf_schema_parse(t2_schema_src, strlen(t2_schema_src), &t2_schema, &problem) == DCF_OK);

  const char *t2_data1 =
    "ingress { host = \"api.local\" }\n"
    "cmd = [\"sh\", \"-c\", \"ok\"]\n"
    "spec { kind = postgres, replicas = 3 }\n"
    "flags { dark {} }\n";
  dcf_document *t2_doc1 = NULL;
  assert(dcf_parse(t2_data1, strlen(t2_data1), &t2_doc1, &problem) == DCF_OK);
  assert(dcf_resolve(t2_doc1, t2_schema, &problem) == DCF_OK);
  assert(strcmp(dcf_string(dcf_get(dcf_get(dcf_root(t2_doc1), "ingress"), "path"), NULL), "/") == 0);
  assert(dcf_uint64(dcf_get(dcf_get(dcf_root(t2_doc1), "spec"), "replicas")) == 3);
  assert(dcf_bool(dcf_get(dcf_get(dcf_get(dcf_root(t2_doc1), "flags"), "dark"), "enabled")) == 1);
  dcf_free(t2_doc1);

  const char *t2_data2 = "cmd = \"echo hi\"\nspec { kind = redis }\n";
  dcf_document *t2_doc2 = NULL;
  assert(dcf_parse(t2_data2, strlen(t2_data2), &t2_doc2, &problem) == DCF_OK);
  assert(dcf_resolve(t2_doc2, t2_schema, &problem) == DCF_OK);
  assert(strcmp(dcf_string(dcf_get(dcf_root(t2_doc2), "ingress"), NULL), "localhost/") == 0);
  dcf_free(t2_doc2);
  dcf_schema_free(t2_schema);

  puts("PASS dcf_resolve, dcf_merge, dcf_check_all, union resolve, schema use imports, schema merge, any, data use, general unions, open tables, and dcf_write");
  return 0;
}
