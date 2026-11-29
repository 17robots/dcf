/* dcf-c: the C SDK's command-line tool, with the same commands as dcf.
   The conformance suite runs it: tests/run.py build/dcf-c */
#define DCF_IMPLEMENTATION
#include "dcf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file(const char *path, size_t *length) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  size_t capacity = 4096, used = 0;
  char *data = malloc(capacity);
  for (;;) {
    if (!data) break;
    if (used == capacity) {
      char *grown = realloc(data, capacity * 2);
      if (!grown) { free(data); data = NULL; break; }
      data = grown;
      capacity *= 2;
    }
    size_t n = fread(data + used, 1, capacity - used, file);
    used += n;
    if (n == 0) break;
  }
  fclose(file);
  *length = used;
  return data;
}

static int report(const char *path, const dcf_problem *problem) {
  if (problem->path[0])
    fprintf(stderr, "%s:%u:%u: %s: %s\n", path, problem->line, problem->column, problem->path, problem->message);
  else
    fprintf(stderr, "%s:%u:%u: %s\n", path, problem->line, problem->column, problem->message);
  return 1;
}

static void json_string(const char *s, size_t n) {
  putchar('"');
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '"') fputs("\\\"", stdout);
    else if (c == '\\') fputs("\\\\", stdout);
    else if (c == '\n') fputs("\\n", stdout);
    else if (c == '\r') fputs("\\r", stdout);
    else if (c == '\t') fputs("\\t", stdout);
    else if (c < 0x20) printf("\\u%04x", c);
    else putchar(c);
  }
  putchar('"');
}

static void typed(const char *type, const char *text, size_t n) {
  printf("{\"type\":\"%s\",\"value\":", type);
  json_string(text, n);
  putchar('}');
}

static void write_json(const dcf_value *v, int is_typed) {
  switch (v->kind) {
    case DCF_MISSING: fputs("null", stdout); break;
    case DCF_STRING:
      if (is_typed) typed("string", v->text, v->length); else json_string(v->text, v->length);
      break;
    case DCF_INTEGER:
      if (is_typed) typed("integer", v->text, v->length); else fputs(v->text, stdout);
      break;
    case DCF_FLOAT:
      if (is_typed) typed("float", v->text, v->length); else fputs(v->text, stdout);
      break;
    case DCF_BOOL:
      if (is_typed) typed("bool", v->boolean ? "true" : "false", v->boolean ? 4 : 5);
      else fputs(v->boolean ? "true" : "false", stdout);
      break;
    case DCF_LIST:
      putchar('[');
      for (const dcf_value *c = v->first; c; c = c->next) {
        write_json(c, is_typed);
        if (c->next) putchar(',');
      }
      putchar(']');
      break;
    case DCF_TABLE:
      putchar('{');
      for (const dcf_value *c = v->first; c; c = c->next) {
        json_string(c->key, c->key_length);
        putchar(':');
        write_json(c, is_typed);
        if (c->next) putchar(',');
      }
      putchar('}');
      break;
  }
}

static int usage(void) {
  fputs("usage: dcf-c check FILE [--schema SCHEMA] | dcf-c schema SCHEMA | dcf-c json FILE [--typed] | dcf-c version\n",
        stderr);
  return 2;
}

int main(int argc, char **argv) {
  if (argc < 2) return usage();
  const char *command = argv[1];
  if (strcmp(command, "version") == 0) {
    printf("dcf-c %s\n", DCF_VERSION);
    return 0;
  }
  if (argc < 3) return usage();
  const char *path = argv[2];
  size_t length = 0;
  char *text = read_file(path, &length);
  if (!text) {
    fprintf(stderr, "dcf-c: %s: cannot read\n", path);
    return 1;
  }
  dcf_problem problem;
  if (strcmp(command, "schema") == 0) {
    if (argc != 3) return usage();
    dcf_schema *schema = NULL;
    if (dcf_schema_parse(text, length, &schema, &problem) != DCF_OK) return report(path, &problem);
    dcf_schema_free(schema);
    free(text);
    return 0;
  }
  int is_typed = strcmp(command, "json") == 0 && argc == 4 && strcmp(argv[3], "--typed") == 0;
  int with_schema = strcmp(command, "check") == 0 && argc == 5 && strcmp(argv[3], "--schema") == 0;
  if (strcmp(command, "json") == 0 ? !(argc == 3 || is_typed) : strcmp(command, "check") == 0 ? !(argc == 3 || with_schema) : 1)
    return usage();
  dcf_document *document = NULL;
  if (dcf_parse(text, length, &document, &problem) != DCF_OK) return report(path, &problem);
  if (with_schema) {
    size_t schema_length = 0;
    char *schema_text = read_file(argv[4], &schema_length);
    if (!schema_text) {
      fprintf(stderr, "dcf-c: %s: cannot read\n", argv[4]);
      return 1;
    }
    dcf_schema *schema = NULL;
    if (dcf_schema_parse(schema_text, schema_length, &schema, &problem) != DCF_OK) return report(argv[4], &problem);
    if (dcf_check(dcf_root(document), schema, &problem) != DCF_OK) return report(path, &problem);
    dcf_schema_free(schema);
    free(schema_text);
  }
  if (strcmp(command, "json") == 0) {
    write_json(dcf_root(document), is_typed);
    putchar('\n');
  }
  dcf_free(document);
  free(text);
  return 0;
}
