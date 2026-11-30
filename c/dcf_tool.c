/* dcf-c: the C SDK's command-line tool, with the same commands as dcf.
   The conformance suite runs it: tests/run.py build/dcf-c */
#define DCF_IMPLEMENTATION
#include "dcf.h"

#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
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

/* ------------------------------------------------------------ migrate-schema

   A DCF 0.1 schema (rule tables) as DCF 0.2 type lines, the same text the Dyn
   tool's migrate-schema prints. */

typedef struct {
  char *data;
  size_t length, capacity;
} buffer;

typedef struct {
  const char *source;
  size_t length;
  size_t *starts;
  size_t lines;
  buffer output;
  dcf_problem *problem;
  jmp_buf fail;
} migration;

static void put_n(migration *m, const char *text, size_t n) {
  if (m->output.length + n + 1 > m->output.capacity) {
    size_t capacity = (m->output.length + n + 1) * 2;
    char *grown = realloc(m->output.data, capacity);
    if (!grown) {
      fputs("dcf-c: out of memory\n", stderr);
      exit(1);
    }
    m->output.data = grown;
    m->output.capacity = capacity;
  }
  memcpy(m->output.data + m->output.length, text, n);
  m->output.length += n;
  m->output.data[m->output.length] = 0;
}

static void put(migration *m, const char *text) { put_n(m, text, strlen(text)); }

static void put_indent(migration *m, size_t indent) {
  for (size_t i = 0; i < indent; i++) put(m, " ");
}

static void complain(migration *m, unsigned line, unsigned column, const char *path, const char *format, ...) {
  m->problem->line = line;
  m->problem->column = column;
  snprintf(m->problem->path, sizeof(m->problem->path), "%s", path);
  va_list args;
  va_start(args, format);
  vsnprintf(m->problem->message, sizeof(m->problem->message), format, args);
  va_end(args);
  longjmp(m->fail, 1);
}

/* Line number (from 1) without its line ending and leading whitespace. */
static const char *line_text(const migration *m, size_t number, size_t *n) {
  size_t start = m->starts[number - 1];
  size_t end = number < m->lines ? m->starts[number] - 1 : m->length;
  if (end > start && m->source[end - 1] == '\r') end--;
  if (number == 1 && end - start >= 3 && memcmp(m->source + start, "\xef\xbb\xbf", 3) == 0) start += 3;
  while (start < end && (m->source[start] == ' ' || m->source[start] == '\t')) start++;
  *n = end - start;
  return m->source + start;
}

static int is_comment(const char *text, size_t n) { return n >= 2 && text[0] == '/' && text[1] == '/'; }

static void put_comment(migration *m, const char *text, size_t n, size_t indent) {
  while (n > 0 && text[0] == '/') { text++; n--; }
  put_indent(m, indent);
  put(m, "//");
  put_n(m, text, n);
  put(m, "\n");
}

static void emit_comments(migration *m, unsigned key_line, size_t indent, int first, int top) {
  size_t n = 0;
  const char *text = NULL;
  if (top && first) {
    for (size_t number = 1; number < key_line; number++) {
      text = line_text(m, number, &n);
      if (n == 0) put(m, "\n"); else put_comment(m, text, n, indent);
    }
    return;
  }
  size_t above = key_line - 1;
  while (above >= 1 && (text = line_text(m, above, &n), is_comment(text, n))) above--;
  if (!first && above >= 1 && (line_text(m, above, &n), n == 0)) put(m, "\n");
  for (size_t number = above + 1; number < key_line; number++) {
    text = line_text(m, number, &n);
    put_comment(m, text, n, indent);
  }
}

static int word_byte(unsigned char c) {
  return isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/' || c == ':' || c == '@' || c == '+';
}

static int bareable(const char *text, size_t n) {
  if (n == 0 || (n == 4 && memcmp(text, "true", 4) == 0) || (n == 5 && memcmp(text, "false", 5) == 0)) return 0;
  for (size_t i = 0; i + 1 < n; i++)
    if (text[i] == '/' && text[i + 1] == '/') return 0;
  unsigned char first = (unsigned char)text[0];
  if (first == '.') {
    if (n > 1 && isdigit((unsigned char)text[1])) return 0;
  } else if (!isalpha(first) && first != '_' && first != '/') {
    return 0;
  }
  for (size_t i = 0; i < n; i++)
    if (!word_byte((unsigned char)text[i])) return 0;
  return 1;
}

static void put_quoted(migration *m, const char *text, size_t n) {
  put(m, "\"");
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)text[i];
    char escape[8];
    if (c == '"') put(m, "\\\"");
    else if (c == '\\') put(m, "\\\\");
    else if (c == '\n') put(m, "\\n");
    else if (c == '\r') put(m, "\\r");
    else if (c == '\t') put(m, "\\t");
    else if (c < 0x20 || c == 0x7f) {
      snprintf(escape, sizeof(escape), "\\u{%x%x}", c >> 4, c & 15);
      put(m, escape);
    } else {
      put_n(m, (const char *)&text[i], 1);
    }
  }
  put(m, "\"");
}

static void put_key(migration *m, const char *key, size_t n) {
  int bare = n > 0 && (isalpha((unsigned char)key[0]) || key[0] == '_');
  for (size_t i = 0; i < n && bare; i++)
    if (!isalnum((unsigned char)key[i]) && key[i] != '_') bare = 0;
  if (bare) put_n(m, key, n); else put_quoted(m, key, n);
}

static void put_value(migration *m, const dcf_value *v) {
  switch (v->kind) {
    case DCF_STRING:
      if (bareable(v->text, v->length)) put_n(m, v->text, v->length); else put_quoted(m, v->text, v->length);
      break;
    case DCF_BOOL: put(m, v->boolean ? "true" : "false"); break;
    case DCF_LIST:
      put(m, "[");
      for (const dcf_value *item = v->first; item; item = item->next) {
        put_value(m, item);
        if (item->next) put(m, ", ");
      }
      put(m, "]");
      break;
    case DCF_TABLE:
      if (v->count == 0) {
        put(m, "{}");
        break;
      }
      put(m, "{ ");
      for (const dcf_value *member = v->first; member; member = member->next) {
        put_key(m, member->key, member->key_length);
        put(m, member->kind == DCF_TABLE ? " " : " = ");
        put_value(m, member);
        if (member->next) put(m, ", ");
      }
      put(m, " }");
      break;
    default: put_n(m, v->text, v->length); break;
  }
}

static const char *const rule_keys[] = {"type", "doc", "required", "default", "min", "max", "one_of", "fields", "item", "value"};
static const char *const scalars[] = {"string", "bool", "int", "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "isize",
                                      "usize", "float", "f64", "f32"};

static int known(const char *const *names, size_t count, const char *name) {
  for (size_t i = 0; i < count; i++)
    if (strcmp(names[i], name) == 0) return 1;
  return 0;
}

static int is_float_type(const char *name) {
  return strcmp(name, "float") == 0 || strcmp(name, "f64") == 0 || strcmp(name, "f32") == 0;
}

static int is_number(const dcf_value *v) { return v->kind == DCF_INTEGER || v->kind == DCF_FLOAT; }

static int missing(const dcf_value *v) { return v->kind == DCF_MISSING; }

static void emit_rule(migration *m, const dcf_value *rule, size_t indent, const char *parent, int first, int top);

static void emit_choice(migration *m, const dcf_value *one_of, const char *name, const char *path) {
  if (one_of->kind != DCF_LIST) complain(m, one_of->line, one_of->column, path, "one_of is a list");
  if (strcmp(name, "string") != 0 && !known(scalars + 2, 14, name))
    complain(m, one_of->key_line, one_of->key_column, path, "one_of does not apply to %s", name);
  if (one_of->count == 0) complain(m, one_of->line, one_of->column, path, "one_of is empty");
  for (const dcf_value *choice = one_of->first; choice; choice = choice->next) {
    int fits = strcmp(name, "string") == 0 ? choice->kind == DCF_STRING
               : is_float_type(name)       ? is_number(choice)
                                           : choice->kind == DCF_INTEGER;
    if (!fits) complain(m, choice->line, choice->column, path, "the one_of item does not fit %s", name);
    if (choice != one_of->first) put(m, " | ");
    if (choice->kind == DCF_STRING) {
      if (one_of->count > 1 && bareable(choice->text, choice->length)) put_n(m, choice->text, choice->length);
      else put_quoted(m, choice->text, choice->length);
    } else {
      put_n(m, choice->text, choice->length);
      if (choice->kind == DCF_INTEGER && is_float_type(name)) put(m, ".0");
    }
  }
}

static void emit_type(migration *m, const dcf_value *rule, size_t indent, const char *path, int inner) {
  if (rule->kind != DCF_TABLE) complain(m, rule->line, rule->column, path, "a rule is a table: name { type = \"...\" }");
  for (const dcf_value *s = rule->first; s; s = s->next) {
    if (!known(rule_keys, 10, s->key)) complain(m, s->key_line, s->key_column, path, "unknown rule key \"%s\"", s->key);
    if (inner && (strcmp(s->key, "default") == 0 || strcmp(s->key, "required") == 0 || strcmp(s->key, "min") == 0 ||
                  strcmp(s->key, "max") == 0))
      complain(m, s->key_line, s->key_column, path, "DCF 0.2 cannot write %s on a list item or map value", s->key);
  }
  const dcf_value *type = dcf_get(rule, "type");
  if (missing(type)) complain(m, rule->line, rule->column, path, "the rule has no type");
  if (type->kind != DCF_STRING) complain(m, type->line, type->column, path, "type is a string, such as \"u16\"");
  const char *name = type->text;
  int is_table = strcmp(name, "table") == 0, is_list = strcmp(name, "list") == 0, is_map = strcmp(name, "map") == 0;
  if (!known(scalars, 16, name) && !is_table && !is_list && !is_map)
    complain(m, type->line, type->column, path, "unknown type \"%s\"", name);
  const dcf_value *fields = dcf_get(rule, "fields"), *item = dcf_get(rule, "item"), *value = dcf_get(rule, "value");
  const dcf_value *one_of = dcf_get(rule, "one_of");
  if (!missing(fields) && !is_table) complain(m, fields->key_line, fields->key_column, path, "fields applies to table only");
  if (!missing(item) && !is_list) complain(m, item->key_line, item->key_column, path, "item applies to list only");
  if (!missing(value) && !is_map) complain(m, value->key_line, value->key_column, path, "value applies to map only");
  if (!missing(one_of)) {
    emit_choice(m, one_of, name, path);
  } else if (is_table) {
    if (!missing(fields) && fields->kind != DCF_TABLE)
      complain(m, fields->line, fields->column, path, "fields is a table of rules");
    if (dcf_length(fields) == 0) {
      put(m, "{}");
    } else {
      put(m, "{\n");
      int first = 1;
      for (const dcf_value *member = fields->first; member; member = member->next) {
        emit_rule(m, member, indent + 2, path, first, 0);
        first = 0;
      }
      put_indent(m, indent);
      put(m, "}");
    }
  } else if (is_list) {
    if (missing(item))
      complain(m, type->line, type->column, path, "DCF 0.2 lists need an item type: add item { type = \"...\" }");
    put(m, "[");
    emit_type(m, item, indent, path, 1);
    put(m, "]");
  } else if (is_map) {
    if (missing(value))
      complain(m, type->line, type->column, path, "DCF 0.2 maps need a value type: add value { type = \"...\" }");
    put(m, "map ");
    emit_type(m, value, indent, path, 1);
  } else {
    put(m, name);
  }
  if (inner) return;
  const dcf_value *def = dcf_get(rule, "default");
  if (!missing(def)) {
    put(m, " = ");
    put_value(m, def);
  }
  const dcf_value *required = dcf_get(rule, "required");
  if (!missing(required)) {
    if (required->kind != DCF_BOOL) complain(m, required->line, required->column, path, "required is true or false");
    if (required->boolean) put(m, " required");
  }
  static const char *const limits[] = {"min", "max"};
  for (size_t i = 0; i < 2; i++) {
    const dcf_value *limit = dcf_get(rule, limits[i]);
    if (missing(limit)) continue;
    if (!is_number(limit)) complain(m, limit->line, limit->column, path, "%s is a number", limits[i]);
    if (strcmp(name, "bool") == 0 || is_table)
      complain(m, limit->key_line, limit->key_column, path, "%s does not apply to %s", limits[i], name);
    put(m, " ");
    put(m, limits[i]);
    put(m, " ");
    put_n(m, limit->text, limit->length);
  }
}

static void emit_rule(migration *m, const dcf_value *rule, size_t indent, const char *parent, int first, int top) {
  char path[256];
  snprintf(path, sizeof(path), "%s%s%s", parent, parent[0] ? "." : "", rule->key);
  if (rule->kind != DCF_TABLE) complain(m, rule->line, rule->column, path, "a rule is a table: name { type = \"...\" }");
  emit_comments(m, rule->key_line, indent, first, top);
  const dcf_value *doc = dcf_get(rule, "doc");
  if (!missing(doc)) {
    if (doc->kind != DCF_STRING) complain(m, doc->line, doc->column, path, "doc is a string");
    const char *piece = doc->text, *end = doc->text + doc->length;
    for (;;) {
      const char *stop = memchr(piece, '\n', (size_t)(end - piece));
      size_t n = stop ? (size_t)(stop - piece) : (size_t)(end - piece);
      put_indent(m, indent);
      put(m, "///");
      if (n > 0) {
        put(m, " ");
        put_n(m, piece, n);
      }
      put(m, "\n");
      if (!stop) break;
      piece = stop + 1;
    }
  }
  put_indent(m, indent);
  put_key(m, rule->key, rule->key_length);
  put(m, ": ");
  emit_type(m, rule, indent, path, 0);
  put(m, "\n");
}

static int migrate(const char *path, const char *text, size_t length) {
  dcf_problem problem;
  dcf_document *document = NULL;
  if (dcf_parse(text, length, &document, &problem) != DCF_OK) return report(path, &problem);
  migration *m = calloc(1, sizeof(migration));
  if (!m) return 1;
  m->source = text;
  m->length = length;
  m->problem = &problem;
  m->lines = 1;
  for (size_t i = 0; i < length; i++)
    if (text[i] == '\n') m->lines++;
  m->starts = malloc(m->lines * sizeof(size_t));
  if (!m->starts) return 1;
  m->starts[0] = 0;
  for (size_t i = 0, line = 1; i < length; i++)
    if (text[i] == '\n') m->starts[line++] = i + 1;
  put(m, "");
  if (setjmp(m->fail)) {
    dcf_free(document);
    return report(path, &problem);
  }
  int first = 1;
  for (const dcf_value *member = dcf_root(document)->first; member; member = member->next) {
    emit_rule(m, member, 0, "", first, 1);
    first = 0;
  }
  if (first) {
    /* No rules: keep the comments, up to the last line that has any. */
    size_t last = m->lines, n = 0;
    while (last >= 1 && (line_text(m, last, &n), n == 0)) last--;
    emit_comments(m, (unsigned)last + 1, 0, 1, 1);
  }
  dcf_free(document);
  dcf_schema *schema = NULL;
  dcf_problem check;
  if (dcf_schema_parse(m->output.data, m->output.length, &schema, &check) != DCF_OK) {
    problem.line = 1;
    problem.column = 1;
    problem.path[0] = 0;
    snprintf(problem.message, sizeof(problem.message), "the converted schema does not read back, at its line %u:%u: %.180s",
             check.line, check.column, check.message);
    return report(path, &problem);
  }
  dcf_schema_free(schema);
  fwrite(m->output.data, 1, m->output.length, stdout);
  free(m->output.data);
  free(m->starts);
  free(m);
  return 0;
}

static int usage(void) {
  fputs("usage: dcf-c check FILE [--schema SCHEMA] | dcf-c schema SCHEMA | dcf-c json FILE [--typed] | "
        "dcf-c migrate-schema SCHEMA | dcf-c version\n",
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
  if (strcmp(command, "migrate-schema") == 0) {
    if (argc != 3) return usage();
    int status = migrate(path, text, length);
    free(text);
    return status;
  }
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
