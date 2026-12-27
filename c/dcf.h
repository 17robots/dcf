/* dcf.h: DCF 0.4 reader and schema checker for C99, in one file.
   https://github.com/17robots/dcf
   Copyright (c) 2026 Matthew Dray. MIT License; the full text is at the end
   of this file.

   In exactly one C file, before including it:

     #define DCF_IMPLEMENTATION
     #include "dcf.h"

   Use:

     dcf_problem problem;
     dcf_document *document = NULL;
     if (dcf_parse(text, length, &document, &problem) != DCF_OK) {
       fprintf(stderr, "%u:%u: %s\n", problem.line, problem.column, problem.message);
     }
     const dcf_value *port = dcf_get(dcf_root(document), "port");
     uint64_t number = dcf_uint64(port);
     dcf_free(document);

   A schema, written as type lines (name: string), is read with
   dcf_schema_parse. dcf_check / dcf_check_all check a document
   against it; dcf_resolve checks and then adds each absent key's default to
   the document, so code reads defaults like any other value.

   Every value, key and string belongs to its document and lives until
   dcf_free. Strings are NUL-terminated and may also contain NUL bytes: use
   the length. Nothing here is thread-safe across one document while it is
   being resolved; reading is. */
#ifndef DCF_H
#define DCF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DCF_VERSION "0.5.2"

typedef enum {
  DCF_MISSING, DCF_STRING, DCF_INTEGER, DCF_FLOAT, DCF_BOOL, DCF_DURATION, DCF_SIZE, DCF_LIST, DCF_TABLE
} dcf_kind;

/* OK, or what failed: the text is not DCF (SYNTAX), the schema is wrong
   (SCHEMA), or the data breaks the schema (DATA). OUT_OF_MEMORY is malloc
   failing. */
typedef enum { DCF_OK, DCF_SYNTAX, DCF_SCHEMA, DCF_DATA, DCF_OUT_OF_MEMORY } dcf_status;

/* One value. Lists and tables chain children through first and next; table
   children carry their key. An integer is its magnitude and sign, exact from
   -2^63 through 2^64-1. text is a string's bytes, or a number's text without
   underscores. Lines and columns start at 1; columns count Unicode scalar
   values. A table made by dotted keys (a.b = 1) is dotted; one written as a
   block is not. */
typedef struct dcf_value {
  dcf_kind kind;
  const char *text;
  size_t length;
  uint64_t magnitude;
  int negative;
  double number;
  int boolean;
  size_t count;
  struct dcf_value *first, *last, *next;
  const char *key;
  size_t key_length;
  unsigned line, column, key_line, key_column;
  int dotted;
  int from_use;
  int overridable;
  int is_ref;
  int is_interp;
  const char *use_path;
  void *index;
} dcf_value;

/* Where and why the first error happened. path names the keys and list
   positions leading to it, such as routes[1].method; it is empty for syntax
   errors. Long paths and messages are cut short. */
typedef struct {
  unsigned line, column;
  char path[256];
  char message[256];
} dcf_problem;

typedef struct dcf_document dcf_document;
typedef struct dcf_schema dcf_schema;

/* Callback for resolving `use <path>` data or schema imports. Returns 1 on success
   (setting *out_resolved and *out_text as malloc'd buffers freed by DCF, and
   *out_length to the byte length of *out_text) or 0 on error (writing an
   optional message to err_buf). */
typedef int (*dcf_schema_loader_fn)(void *user, const char *from_path, const char *import_path,
                                    char **out_resolved, char **out_text, size_t *out_length,
                                    char *err_buf, size_t err_cap);
typedef dcf_schema_loader_fn dcf_loader_fn;

dcf_status dcf_parse(const char *text, size_t length, dcf_document **document, dcf_problem *problem);
dcf_status dcf_parse_with_loader(const char *text, size_t length, const char *base_path,
                                 dcf_loader_fn loader, void *user,
                                 dcf_document **document, dcf_problem *problem);
const dcf_value *dcf_root(const dcf_document *document);
void dcf_free(dcf_document *document);

/* Lookups return a missing value, never NULL, for absent keys, positions past
   the end and wrong kinds. */
const dcf_value *dcf_get(const dcf_value *table, const char *key);
const dcf_value *dcf_at(const dcf_value *list, size_t index);
size_t dcf_length(const dcf_value *value);
/* A string's bytes (length optional), or "" for anything else. */
const char *dcf_string(const dcf_value *value, size_t *length);
int dcf_bool(const dcf_value *value);
/* Zero when the value is not an integer or does not fit. */
int64_t dcf_int64(const dcf_value *value);
uint64_t dcf_uint64(const dcf_value *value);
/* A float, or an integer as a double; zero for anything else. */
double dcf_float64(const dcf_value *value);
/* A duration in nanoseconds, or a byte size in bytes; zero for anything else. */
uint64_t dcf_duration_ns(const dcf_value *value);
uint64_t dcf_size_bytes(const dcf_value *value);

/* Merges overlay (a table) onto base in place. Nested tables merge recursively
   by key; scalars and lists replace. */
dcf_status dcf_merge(dcf_document *base, const dcf_value *overlay);

typedef void (*dcf_problem_fn)(const dcf_problem *problem, void *user);

dcf_status dcf_schema_parse(const char *text, size_t length, dcf_schema **schema, dcf_problem *problem);
dcf_status dcf_schema_parse_with_loader(const char *text, size_t length, const char *base_path,
                                        dcf_schema_loader_fn loader, void *user,
                                        dcf_schema **schema, dcf_problem *problem);
dcf_status dcf_schema_merge(const dcf_schema *base, const dcf_schema *extra,
                            dcf_schema **out, dcf_problem *problem);
void dcf_schema_free(dcf_schema *schema);
dcf_status dcf_check(const dcf_value *root, const dcf_schema *schema, dcf_problem *problem);
dcf_status dcf_check_all(const dcf_value *root, const dcf_schema *schema, dcf_problem_fn on_problem, void *user);
dcf_status dcf_resolve(dcf_document *document, const dcf_schema *schema, dcf_problem *problem);

/* Formats a DCF value (typically dcf_root(document)) as canonical DCF text.
   On success, *out_text receives a NUL-terminated malloc'd buffer (free with
   free()), and *out_length (if non-NULL) receives its byte length. */
dcf_status dcf_write(const dcf_value *value, char **out_text, size_t *out_length);

#ifdef __cplusplus
}
#endif

#endif /* DCF_H */

#ifdef DCF_IMPLEMENTATION
#ifndef DCF_IMPLEMENTED
#define DCF_IMPLEMENTED

#include <locale.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DCF_MAX_DEPTH 128
#define DCF_MAX_EXPANDED_NODES 100000
#define DCF_MAX_EXPANDED_BYTES (16U * 1024U * 1024U)
#define DCF_MAX_RULE_NODES 65536
#define DCF_INDEX_THRESHOLD 16

/* ------------------------------------------------------------ memory */

typedef struct dcf_block {
  struct dcf_block *next;
  size_t used, size;
  /* storage follows */
} dcf_block;

struct dcf_document {
  dcf_block *blocks;
  dcf_value *root;
};

static const dcf_value dcf_missing_value = {0};

static void *dcf_alloc(dcf_document *document, size_t size) {
  if (size > SIZE_MAX - 15 - sizeof(dcf_block) - 16) return NULL;
  size = (size + 15) & ~(size_t)15;
  dcf_block *block = document->blocks;
  if (!block || block->size - block->used < size) {
    size_t capacity = size > 65536 ? size : 65536;
    if (capacity > SIZE_MAX - sizeof(dcf_block) - 16) return NULL;
    block = (dcf_block *)malloc(sizeof(dcf_block) + 16 + capacity);
    if (!block) return NULL;
    block->size = capacity;
    block->used = 0;
    block->next = document->blocks;
    document->blocks = block;
  }
  char *base = (char *)(block + 1);
  base += (16 - ((uintptr_t)base & 15)) & 15;
  void *result = base + block->used;
  block->used += size;
  memset(result, 0, size);
  return result;
}

void dcf_free(dcf_document *document) {
  if (!document) return;
  dcf_block *block = document->blocks;
  while (block) {
    dcf_block *next = block->next;
    free(block);
    block = next;
  }
  free(document);
}

const dcf_value *dcf_root(const dcf_document *document) {
  return document && document->root ? document->root : &dcf_missing_value;
}

/* ------------------------------------------------------------ text helpers */

static size_t dcf_utf8_valid_prefix(const unsigned char *s, size_t n) {
  size_t i = 0;
  while (i < n) {
    unsigned char c = s[i];
    if (c < 0x80) { i++; continue; }
    size_t need;
    uint32_t cp;
    if (c >= 0xc2 && c <= 0xdf) { need = 1; cp = c & 0x1f; }
    else if (c >= 0xe0 && c <= 0xef) { need = 2; cp = c & 0x0f; }
    else if (c >= 0xf0 && c <= 0xf4) { need = 3; cp = c & 0x07; }
    else return i;
    for (size_t k = 1; k <= need; k++) {
      if (i + k >= n || (s[i + k] & 0xc0) != 0x80) return i;
      cp = (cp << 6) | (s[i + k] & 0x3f);
    }
    if ((need == 2 && (cp < 0x800 || (cp >= 0xd800 && cp <= 0xdfff))) || (need == 3 && (cp < 0x10000 || cp > 0x10ffff)))
      return i;
    i += need + 1;
  }
  return n;
}

static size_t dcf_codepoints(const char *s, size_t n) {
  size_t count = 0;
  for (size_t i = 0; i < n; i++)
    if (((unsigned char)s[i] & 0xc0) != 0x80) count++;
  return count;
}

static size_t dcf_utf8_encode(char *out, uint32_t cp) {
  if (cp < 0x80) { out[0] = (char)cp; return 1; }
  if (cp < 0x800) { out[0] = (char)(0xc0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3f)); return 2; }
  if (cp < 0x10000) {
    out[0] = (char)(0xe0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3f)); out[2] = (char)(0x80 | (cp & 0x3f));
    return 3;
  }
  out[0] = (char)(0xf0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
  out[2] = (char)(0x80 | ((cp >> 6) & 0x3f)); out[3] = (char)(0x80 | (cp & 0x3f));
  return 4;
}

static int dcf_key_equal(const dcf_value *v, const char *key, size_t length) {
  return v->key_length == length && memcmp(v->key, key, length) == 0;
}

static uint64_t dcf_hash_seed(uintptr_t addr) {
  uint64_t z = (uint64_t)addr + UINT64_C(0x9e3779b97f4a7c15);
  z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
  z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
  return z ^ (z >> 31);
}

static uint64_t dcf_hash_bytes(uint64_t seed, const char *s, size_t len) {
  uint64_t h = UINT64_C(14695981039346656037) ^ seed;
  for (size_t i = 0; i < len; i++) {
    h ^= (unsigned char)s[i];
    h *= UINT64_C(1099511628211);
  }
  h ^= h >> 33;
  h *= UINT64_C(0xff51afd7ed558ccd);
  h ^= h >> 33;
  return h;
}

typedef struct dcf_val_index {
  dcf_value **slots;
  size_t cap;
  size_t used;
  uint64_t seed;
} dcf_val_index;

static void dcf_val_index_insert_raw(dcf_value **slots, size_t cap, uint64_t seed, dcf_value *child) {
  size_t mask = cap - 1;
  size_t pos = (size_t)dcf_hash_bytes(seed, child->key, child->key_length) & mask;
  for (;;) {
    dcf_value *cur = slots[pos];
    if (!cur || dcf_key_equal(cur, child->key, child->key_length)) {
      slots[pos] = child;
      return;
    }
    pos = (pos + 1) & mask;
  }
}

static dcf_value *dcf_val_index_lookup(const dcf_val_index *idx, const char *key, size_t length) {
  size_t mask = idx->cap - 1;
  size_t pos = (size_t)dcf_hash_bytes(idx->seed, key, length) & mask;
  for (;;) {
    dcf_value *cur = idx->slots[pos];
    if (!cur) return NULL;
    if (dcf_key_equal(cur, key, length)) return cur;
    pos = (pos + 1) & mask;
  }
}

static void dcf_val_index_add(dcf_document *doc, dcf_value *table, dcf_value *child) {
  if (!doc || !child->key) return;
  dcf_val_index *idx = (dcf_val_index *)table->index;
  if (idx) {
    if (idx->used + 1 == table->count) {
      if ((idx->used + 1) * 2 > idx->cap) {
        if (idx->cap > SIZE_MAX / 2 / sizeof(dcf_value *)) { table->index = NULL; return; }
        size_t ncap = idx->cap * 2;
        dcf_value **nslots = (dcf_value **)dcf_alloc(doc, ncap * sizeof(dcf_value *));
        if (!nslots) { table->index = NULL; return; }
        for (size_t i = 0; i < idx->cap; i++)
          if (idx->slots[i]) dcf_val_index_insert_raw(nslots, ncap, idx->seed, idx->slots[i]);
        idx->slots = nslots;
        idx->cap = ncap;
      }
      dcf_val_index_insert_raw(idx->slots, idx->cap, idx->seed, child);
      idx->used++;
      return;
    }
    table->index = NULL;
  }
  if (table->count < DCF_INDEX_THRESHOLD) return;
  size_t cap = 32;
  while (cap < table->count * 2) {
    if (cap > SIZE_MAX / 2 / sizeof(dcf_value *)) return;
    cap *= 2;
  }
  idx = (dcf_val_index *)dcf_alloc(doc, sizeof(dcf_val_index));
  if (!idx) return;
  idx->slots = (dcf_value **)dcf_alloc(doc, cap * sizeof(dcf_value *));
  if (!idx->slots) return;
  idx->cap = cap;
  idx->seed = dcf_hash_seed((uintptr_t)idx);
  for (dcf_value *cur = table->first; cur; cur = cur->next) {
    if (cur->key) dcf_val_index_insert_raw(idx->slots, idx->cap, idx->seed, cur);
    idx->used++;
  }
  table->index = idx;
}

/* ------------------------------------------------------------ lookups */

static const dcf_value *dcf_get_n(const dcf_value *table, const char *key, size_t length) {
  if (!table || table->kind != DCF_TABLE) return &dcf_missing_value;
  const dcf_val_index *idx = (const dcf_val_index *)table->index;
  if (idx && idx->used == table->count) {
    dcf_value *found = dcf_val_index_lookup(idx, key, length);
    return found ? found : &dcf_missing_value;
  }
  for (const dcf_value *child = table->first; child; child = child->next)
    if (dcf_key_equal(child, key, length)) return child;
  return &dcf_missing_value;
}

const dcf_value *dcf_get(const dcf_value *table, const char *key) {
  if (!table || table->kind != DCF_TABLE || !key) return &dcf_missing_value;
  return dcf_get_n(table, key, strlen(key));
}

const dcf_value *dcf_at(const dcf_value *list, size_t index) {
  if (!list || list->kind != DCF_LIST) return &dcf_missing_value;
  for (const dcf_value *child = list->first; child; child = child->next, index--)
    if (index == 0) return child;
  return &dcf_missing_value;
}

size_t dcf_length(const dcf_value *value) {
  return value && (value->kind == DCF_LIST || value->kind == DCF_TABLE) ? value->count : 0;
}

const char *dcf_string(const dcf_value *value, size_t *length) {
  if (!value || value->kind != DCF_STRING) {
    if (length) *length = 0;
    return "";
  }
  if (length) *length = value->length;
  return value->text;
}

int dcf_bool(const dcf_value *value) { return value && value->kind == DCF_BOOL && value->boolean; }

int64_t dcf_int64(const dcf_value *value) {
  if (!value || value->kind != DCF_INTEGER) return 0;
  if (value->negative) {
    if (value->magnitude > (uint64_t)1 << 63) return 0;
    return (int64_t)(0 - value->magnitude);
  }
  if (value->magnitude > INT64_MAX) return 0;
  return (int64_t)value->magnitude;
}

uint64_t dcf_uint64(const dcf_value *value) {
  if (!value || value->kind != DCF_INTEGER || value->negative) return 0;
  return value->magnitude;
}

double dcf_float64(const dcf_value *value) {
  if (!value) return 0;
  if (value->kind == DCF_FLOAT) return value->number;
  if (value->kind == DCF_INTEGER) return value->negative ? -(double)value->magnitude : (double)value->magnitude;
  return 0;
}

uint64_t dcf_duration_ns(const dcf_value *value) {
  return value && value->kind == DCF_DURATION ? value->magnitude : 0;
}

uint64_t dcf_size_bytes(const dcf_value *value) {
  return value && value->kind == DCF_SIZE ? value->magnitude : 0;
}

/* ------------------------------------------------------------ parser */

typedef struct dcf_data_import_cache {
  const char *resolved_path;
  const dcf_value *value;
  struct dcf_data_import_cache *next;
} dcf_data_import_cache;

typedef struct {
  dcf_loader_fn loader;
  void *user;
  const char *stack[DCF_MAX_DEPTH];
  size_t depth;
  size_t nodes;
  size_t bytes;
  dcf_data_import_cache *cache;
} dcf_data_import_ctx;

typedef struct {
  dcf_document *document;
  const char *source;
  size_t length, at, line_start;
  size_t col_line_start, col_at;
  unsigned line, col, depth;
  int is_ascii;
  dcf_problem *problem;
  jmp_buf fail;
  dcf_status status;
  dcf_data_import_ctx *imp;
  const char *current_path;
} dcf_parser;

static unsigned dcf_column_at(dcf_parser *p, size_t offset) {
  if (p->is_ascii) return (unsigned)(offset - p->line_start) + 1;
  if (p->col == 0 || p->col_line_start != p->line_start || offset < p->col_at) {
    p->col_line_start = p->line_start;
    p->col_at = p->line_start;
    p->col = 1;
  }
  if (offset > p->col_at) {
    p->col += (unsigned)dcf_codepoints(p->source + p->col_at, offset - p->col_at);
    p->col_at = offset;
  }
  return p->col;
}

static void dcf_vfail_at(dcf_parser *p, unsigned line, unsigned column, const char *format, va_list args) {
  if (p->problem) {
    p->problem->line = line;
    p->problem->column = column;
    p->problem->path[0] = 0;
    vsnprintf(p->problem->message, sizeof(p->problem->message), format, args);
  }
  p->status = DCF_SYNTAX;
  longjmp(p->fail, 1);
}

static void dcf_fail(dcf_parser *p, const char *format, ...) {
  va_list args;
  va_start(args, format);
  dcf_vfail_at(p, p->line, dcf_column_at(p, p->at), format, args);
  va_end(args);
}

static void dcf_fail_at(dcf_parser *p, unsigned line, unsigned column, const char *format, ...) {
  va_list args;
  va_start(args, format);
  dcf_vfail_at(p, line, column, format, args);
  va_end(args);
}

static void *dcf_need(dcf_parser *p, size_t size) {
  void *memory = dcf_alloc(p->document, size);
  if (!memory) {
    p->status = DCF_OUT_OF_MEMORY;
    if (p->problem) {
      p->problem->line = p->line;
      p->problem->column = 1;
      p->problem->path[0] = 0;
      snprintf(p->problem->message, sizeof(p->problem->message), "out of memory");
    }
    longjmp(p->fail, 1);
  }
  return memory;
}

static dcf_value *dcf_node(dcf_parser *p, dcf_kind kind) {
  dcf_value *v = (dcf_value *)dcf_need(p, sizeof(dcf_value));
  v->kind = kind;
  v->line = p->line;
  v->column = dcf_column_at(p, p->at);
  v->text = "";
  return v;
}

static void dcf_link(dcf_document *doc, dcf_value *parent, dcf_value *child) {
  if (parent->last) parent->last->next = child; else parent->first = child;
  parent->last = child;
  parent->count++;
  if (parent->kind == DCF_TABLE) dcf_val_index_add(doc, parent, child);
}

static int dcf_ended(const dcf_parser *p) { return p->at >= p->length; }
static unsigned char dcf_peek(const dcf_parser *p) { return p->at < p->length ? (unsigned char)p->source[p->at] : 0; }
static unsigned char dcf_peek_at(const dcf_parser *p, size_t ahead) {
  return p->at + ahead < p->length ? (unsigned char)p->source[p->at + ahead] : 0;
}
static int dcf_control(unsigned char c) { return (c < 0x20 && c != '\t') || c == 0x7f; }
static int dcf_ascii_alpha(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int dcf_key_start(unsigned char c) { return dcf_ascii_alpha(c) || c == '_'; }
static int dcf_key_byte(unsigned char c) { return dcf_key_start(c) || (c >= '0' && c <= '9'); }
static int dcf_digit(unsigned char c) { return c >= '0' && c <= '9'; }
/* A byte that may continue a bare word. */
static int dcf_word_byte(unsigned char c) {
  return dcf_key_byte(c) || c == '-' || c == '.' || c == '/' || c == ':' || c == '@' || c == '+';
}

static void dcf_skip_space(dcf_parser *p) {
  while (!dcf_ended(p)) {
    unsigned char c = dcf_peek(p);
    if (c == ' ' || c == '\t') { p->at++; continue; }
    if (c == '/' && dcf_peek_at(p, 1) == '/') {
      while (!dcf_ended(p) && dcf_peek(p) != '\n' && dcf_peek(p) != '\r') {
        if (dcf_control(dcf_peek(p))) dcf_fail(p, "control character in a comment");
        p->at++;
      }
      continue;
    }
    return;
  }
}

static int dcf_newline(dcf_parser *p) {
  if (dcf_peek(p) == '\r') {
    if (dcf_peek_at(p, 1) != '\n') dcf_fail(p, "carriage return without line feed");
    p->at++;
  }
  if (dcf_peek(p) != '\n') return 0;
  p->at++;
  p->line++;
  p->line_start = p->at;
  return 1;
}

static int dcf_skip_blank(dcf_parser *p) {
  int any = 0;
  for (;;) {
    dcf_skip_space(p);
    if (!dcf_newline(p)) return any;
    any = 1;
  }
}

static int dcf_separator(dcf_parser *p) {
  dcf_skip_space(p);
  int comma = 0;
  if (dcf_peek(p) == ',') { p->at++; comma = 1; }
  int lines = dcf_skip_blank(p);
  if (comma && dcf_peek(p) == ',') dcf_fail(p, "two commas in a row");
  return comma || lines;
}

static void dcf_enter(dcf_parser *p) {
  if (++p->depth > DCF_MAX_DEPTH) dcf_fail(p, "nesting is too deep");
}

static unsigned dcf_hex(unsigned char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return 16;
}

static size_t dcf_escape(dcf_parser *p, char *out, size_t length) {
  p->at++;
  unsigned char c = dcf_peek(p);
  char simple;
  switch (c) {
    case '"': simple = '"'; break;
    case '\\': simple = '\\'; break;
    case 'n': simple = '\n'; break;
    case 'r': simple = '\r'; break;
    case 't': simple = '\t'; break;
    case 'u': {
      if (dcf_peek_at(p, 1) != '{') dcf_fail(p, "expected \"{\" after \\u");
      p->at += 2;
      uint32_t cp = 0;
      int digits = 0;
      while (dcf_peek(p) != '}') {
        unsigned d = dcf_hex(dcf_peek(p));
        if (d == 16 || digits == 6) dcf_fail(p, "\\u{...} takes 1 to 6 hex digits");
        cp = cp * 16 + d;
        digits++;
        p->at++;
      }
      if (digits == 0) dcf_fail(p, "\\u{...} takes 1 to 6 hex digits");
      if ((cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) dcf_fail(p, "\\u{...} must name a Unicode scalar value");
      p->at++;
      return length + dcf_utf8_encode(out + length, cp);
    }
    default: dcf_fail(p, "unknown escape"); return length;
  }
  out[length] = simple;
  p->at++;
  return length + 1;
}

static const char *dcf_quoted(dcf_parser *p, size_t *out_length) {
  p->at++;
  size_t end = p->at;
  while (end < p->length && p->source[end] != '"' && p->source[end] != '\n' && p->source[end] != '\r') {
    if (p->source[end] == '\\') end++;
    end++;
  }
  char *out = (char *)dcf_need(p, end - p->at + 5);
  size_t length = 0;
  for (;;) {
    unsigned char c = dcf_peek(p);
    if (dcf_ended(p) || c == '\n' || c == '\r') dcf_fail(p, "unterminated string");
    if (c == '"') {
      p->at++;
      out[length] = 0;
      *out_length = length;
      return out;
    }
    if (c == '\\') { length = dcf_escape(p, out, length); continue; }
    if (dcf_control(c)) dcf_fail(p, "control character in a string: escape it");
    out[length++] = (char)c;
    p->at++;
  }
}

static dcf_value *dcf_block_string(dcf_parser *p) {
  dcf_value *v = dcf_node(p, DCF_STRING);
  size_t open_at = p->at, open_line_start = p->line_start;
  unsigned open_line = p->line;
  p->at += 3;
  while (dcf_peek(p) == ' ' || dcf_peek(p) == '\t') p->at++;
  if (!dcf_newline(p)) dcf_fail(p, "a \"\"\" block starts at the end of a line");
  size_t first_start = p->at, scan = p->at, closing = 0, indent_length = 0;
  const char *indent = "";
  int found = 0;
  while (scan < p->length) {
    size_t end = scan;
    while (end < p->length && p->source[end] != '\n') end++;
    size_t content_end = end;
    if (content_end > scan && p->source[content_end - 1] == '\r') content_end--;
    size_t white = scan;
    while (white < content_end && (p->source[white] == ' ' || p->source[white] == '\t')) white++;
    if (content_end - white == 3 && memcmp(p->source + white, "\"\"\"", 3) == 0) {
      indent = p->source + scan;
      indent_length = white - scan;
      closing = scan;
      found = 1;
      break;
    }
    scan = end + 1;
  }
  if (!found) {
    p->at = open_at;
    p->line = open_line;
    p->line_start = open_line_start;
    dcf_fail(p, "unterminated \"\"\" block");
  }
  char *out = (char *)dcf_need(p, closing - first_start + 5);
  size_t length = 0;
  int first = 1;
  while (p->at < closing) {
    if (!first) out[length++] = '\n';
    first = 0;
    size_t line_begin = p->at;
    int stripped = 0;
    if (closing - p->at >= indent_length && memcmp(p->source + p->at, indent, indent_length) == 0) {
      p->at += indent_length;
      stripped = 1;
    }
    while (!dcf_ended(p) && dcf_peek(p) != '\n' && dcf_peek(p) != '\r') {
      unsigned char c = dcf_peek(p);
      if (!stripped && c != ' ' && c != '\t') {
        p->at = line_begin;
        dcf_fail(p, "a block line must start with the closing line's indent");
      }
      if (c == '\\') { length = dcf_escape(p, out, length); continue; }
      if (dcf_control(c)) dcf_fail(p, "control character in a string: escape it");
      if (stripped) out[length++] = (char)c;
      p->at++;
    }
    dcf_newline(p);
  }
  p->at = closing + indent_length + 3;
  out[length] = 0;
  v->text = out;
  v->length = length;
  return v;
}

static double dcf_strtod_ascii(dcf_parser *p, const char *s, size_t len) {
  const struct lconv *lc = localeconv();
  const char *dp = (lc && lc->decimal_point && lc->decimal_point[0]) ? lc->decimal_point : ".";
  if (dp[0] == '.' && dp[1] == '\0') return strtod(s, NULL);
  const char *dot = (const char *)memchr(s, '.', len);
  if (!dot) return strtod(s, NULL);
  size_t dplen = strlen(dp);
  size_t prefix = (size_t)(dot - s);
  size_t suffix = len - prefix - 1;
  if (dplen > SIZE_MAX - 1 - len) dcf_fail(p, "float is out of range");
  size_t total = prefix + dplen + suffix;
  char stack_buf[256];
  char *buf = (total + 1 <= sizeof(stack_buf)) ? stack_buf : (char *)dcf_need(p, total + 1);
  memcpy(buf, s, prefix);
  memcpy(buf + prefix, dp, dplen);
  memcpy(buf + prefix + dplen, dot + 1, suffix);
  buf[total] = '\0';
  return strtod(buf, NULL);
}

static size_t dcf_digits(dcf_parser *p, unsigned base, char *clean, size_t *length) {
  size_t count = 0;
  for (;;) {
    unsigned char c = dcf_peek(p);
    unsigned d = dcf_hex(c);
    if (d < base) {
      clean[(*length)++] = (char)c;
      count++;
      p->at++;
      continue;
    }
    if (c == '_') {
      if (count == 0 || dcf_hex(dcf_peek_at(p, 1)) >= base) dcf_fail(p, "\"_\" must stand between two digits");
      p->at++;
      continue;
    }
    return count;
  }
}

static void dcf_integer_text(dcf_parser *p, dcf_value *v) {
  char digits[24];
  int n = snprintf(digits, sizeof(digits), "%s%llu", v->negative ? "-" : "", (unsigned long long)v->magnitude);
  char *text = (char *)dcf_need(p, (size_t)n + 1);
  memcpy(text, digits, (size_t)n + 1);
  v->text = text;
  v->length = (size_t)n;
}

static size_t dcf_token_preview(const dcf_parser *p, size_t start) {
  size_t end = start;
  while (end < p->length && end - start < 64) {
    unsigned char c = (unsigned char)p->source[end];
    if (c == ' ' || c == '\t' || c == ',' || c == ']' || c == '}' || c == '\n' || c == '\r' || c == '"') break;
    end++;
  }
  return end - start;
}

static void dcf_bad_number_char(dcf_parser *p, size_t start) {
  size_t n = dcf_token_preview(p, start);
  dcf_fail(p, "unexpected character in a number: quote \"%.*s\" if it is a string", (int)n, p->source + start);
}

static uint64_t dcf_unit_factor(const char *s, size_t n, dcf_kind *kind_out) {
  if (n == 2 && memcmp(s, "ns", 2) == 0) { *kind_out = DCF_DURATION; return 1ULL; }
  if (n == 2 && memcmp(s, "us", 2) == 0) { *kind_out = DCF_DURATION; return 1000ULL; }
  if (n == 2 && memcmp(s, "ms", 2) == 0) { *kind_out = DCF_DURATION; return 1000000ULL; }
  if (n == 1 && s[0] == 's') { *kind_out = DCF_DURATION; return 1000000000ULL; }
  if (n == 1 && s[0] == 'm') { *kind_out = DCF_DURATION; return 60000000000ULL; }
  if (n == 1 && s[0] == 'h') { *kind_out = DCF_DURATION; return 3600000000000ULL; }
  if (n == 1 && s[0] == 'd') { *kind_out = DCF_DURATION; return 86400000000000ULL; }
  if (n == 1 && s[0] == 'B') { *kind_out = DCF_SIZE; return 1ULL; }
  if (n == 2 && memcmp(s, "KB", 2) == 0) { *kind_out = DCF_SIZE; return 1000ULL; }
  if (n == 2 && memcmp(s, "MB", 2) == 0) { *kind_out = DCF_SIZE; return 1000000ULL; }
  if (n == 2 && memcmp(s, "GB", 2) == 0) { *kind_out = DCF_SIZE; return 1000000000ULL; }
  if (n == 2 && memcmp(s, "TB", 2) == 0) { *kind_out = DCF_SIZE; return 1000000000000ULL; }
  if (n == 3 && memcmp(s, "KiB", 3) == 0) { *kind_out = DCF_SIZE; return 1024ULL; }
  if (n == 3 && memcmp(s, "MiB", 3) == 0) { *kind_out = DCF_SIZE; return 1048576ULL; }
  if (n == 3 && memcmp(s, "GiB", 3) == 0) { *kind_out = DCF_SIZE; return 1073741824ULL; }
  if (n == 3 && memcmp(s, "TiB", 3) == 0) { *kind_out = DCF_SIZE; return 1099511627776ULL; }
  return 0;
}

static dcf_value *dcf_finish_integer(dcf_parser *p, dcf_value *v, uint64_t magnitude, size_t start) {
  if (dcf_word_byte(dcf_peek(p))) dcf_bad_number_char(p, start);
  if (v->negative && magnitude > (uint64_t)1 << 63) {
    p->at = start;
    dcf_fail(p, "integer is out of range");
  }
  v->magnitude = magnitude;
  if (v->negative && magnitude == 0) v->negative = 0;
  dcf_integer_text(p, v);
  return v;
}

static dcf_value *dcf_number(dcf_parser *p) {
  dcf_value *v = dcf_node(p, DCF_INTEGER);
  size_t start = p->at, end = p->at;
  while (end < p->length && (dcf_key_byte((unsigned char)p->source[end]) || p->source[end] == '.' ||
                             p->source[end] == '-' || p->source[end] == '+'))
    end++;
  char *clean = (char *)dcf_need(p, end - start + 2);
  size_t length = 0;
  if (dcf_peek(p) == '-') {
    v->negative = 1;
    clean[length++] = '-';
    p->at++;
  }
  if (dcf_peek(p) == '0' && (dcf_peek_at(p, 1) == 'x' || dcf_peek_at(p, 1) == 'o' || dcf_peek_at(p, 1) == 'b')) {
    unsigned char prefix = dcf_peek_at(p, 1);
    unsigned base = prefix == 'x' ? 16 : prefix == 'o' ? 8 : 2;
    p->at += 2;
    size_t digits_start = length;
    if (dcf_digits(p, base, clean, &length) == 0) dcf_fail(p, "expected digits after the prefix");
    uint64_t magnitude = 0;
    for (size_t i = digits_start; i < length; i++) {
      uint64_t d = dcf_hex((unsigned char)clean[i]);
      if (magnitude > (UINT64_MAX - d) / base) {
        p->at = start;
        dcf_fail(p, "integer is out of range");
      }
      magnitude = magnitude * base + d;
    }
    return dcf_finish_integer(p, v, magnitude, start);
  }
  size_t integer_start = p->at;
  if (dcf_digits(p, 10, clean, &length) == 0) dcf_fail(p, "expected a digit");
  if (p->source[integer_start] == '0' && p->at - integer_start > 1) {
    p->at = integer_start;
    dcf_fail(p, "a number cannot start with 0");
  }
  int is_float = 0;
  if (dcf_peek(p) == '.') {
    is_float = 1;
    clean[length++] = '.';
    p->at++;
    if (dcf_digits(p, 10, clean, &length) == 0) dcf_fail(p, "expected a digit after \".\"");
  }
  if (dcf_peek(p) == 'e' || dcf_peek(p) == 'E') {
    is_float = 1;
    clean[length++] = 'e';
    p->at++;
    if (dcf_peek(p) == '+' || dcf_peek(p) == '-') { clean[length++] = (char)dcf_peek(p); p->at++; }
    if (dcf_digits(p, 10, clean, &length) == 0) dcf_fail(p, "expected a digit in the exponent");
  }
  const char *suffix = NULL;
  size_t suffix_length = 0;
  dcf_kind unit_kind = DCF_INTEGER;
  uint64_t factor = 0;
  if (!is_float && !v->negative && dcf_ascii_alpha(dcf_peek(p))) {
    size_t suffix_start = p->at;
    while (dcf_ascii_alpha(dcf_peek(p))) p->at++;
    if (!dcf_word_byte(dcf_peek(p))) {
      size_t cand_len = p->at - suffix_start;
      factor = dcf_unit_factor(p->source + suffix_start, cand_len, &unit_kind);
      if (factor > 0) {
        suffix = p->source + suffix_start;
        suffix_length = cand_len;
      }
    }
    if (factor == 0) p->at = suffix_start;
  }
  if (dcf_word_byte(dcf_peek(p))) dcf_bad_number_char(p, start);
  clean[length] = 0;
  if (is_float) {
    v->kind = DCF_FLOAT;
    v->negative = 0;
    v->text = clean;
    v->length = length;
    v->number = dcf_strtod_ascii(p, clean, length);
    if (isinf(v->number) || isnan(v->number)) {
      p->at = start;
      dcf_fail(p, "float is out of range");
    }
    return v;
  }
  uint64_t magnitude = 0;
  for (size_t i = v->negative ? 1 : 0; i < length; i++) {
    uint64_t d = (uint64_t)(clean[i] - '0');
    if (magnitude > (UINT64_MAX - d) / 10) {
      p->at = start;
      if (factor > 0) dcf_fail(p, unit_kind == DCF_DURATION ? "duration is out of range" : "size is out of range");
      dcf_fail(p, "integer is out of range");
    }
    magnitude = magnitude * 10 + d;
  }
  if (factor > 0) {
    if (magnitude > UINT64_MAX / factor) {
      p->at = start;
      dcf_fail(p, unit_kind == DCF_DURATION ? "duration is out of range" : "size is out of range");
    }
    v->kind = unit_kind;
    v->magnitude = magnitude * factor;
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%llu%.*s", (unsigned long long)magnitude, (int)suffix_length, suffix);
    char *text = (char *)dcf_need(p, (size_t)n + 1);
    memcpy(text, buf, (size_t)n + 1);
    v->text = text;
    v->length = (size_t)n;
    return v;
  }
  return dcf_finish_integer(p, v, magnitude, start);
}

static void dcf_members(dcf_parser *p, dcf_value *table, unsigned char closing);
static dcf_value *dcf_parse_value(dcf_parser *p);

static dcf_value *dcf_list(dcf_parser *p) {
  dcf_value *v = dcf_node(p, DCF_LIST);
  p->at++;
  dcf_enter(p);
  dcf_skip_blank(p);
  for (;;) {
    if (dcf_ended(p)) dcf_fail(p, "expected \"]\" to close the list");
    if (dcf_peek(p) == ']') {
      p->at++;
      p->depth--;
      return v;
    }
    if (dcf_peek(p) == ',') dcf_fail(p, "expected a value");
    dcf_link(p->document, v, dcf_parse_value(p));
    int separated = dcf_separator(p);
    if (dcf_ended(p) || dcf_peek(p) == ']') continue;
    if (!separated) dcf_fail(p, "expected a new line or \",\" after the item");
  }
}

/* Whether a bare word starts here: a letter, "_", "/", or a "." that is not
   followed by a digit. */
static int dcf_word_start(const dcf_parser *p) {
  unsigned char c = dcf_peek(p);
  if (c == '.') return !dcf_digit(dcf_peek_at(p, 1));
  return dcf_key_start(c) || c == '/';
}

/* A bare word at p->at; its length. It ends at whitespace, ",", "]", "}",
   the end of the line or the text, or at extra when extra is not 0. */
static size_t dcf_word(dcf_parser *p, unsigned char extra) {
  size_t start = p->at;
  while (dcf_word_byte(dcf_peek(p))) {
    if (dcf_peek(p) == '/' && dcf_peek_at(p, 1) == '/') {
      size_t n = dcf_token_preview(p, start);
      p->at = start;
      dcf_fail(p, "a bare word cannot contain \"//\": quote \"%.*s\"", (int)n, p->source + start);
    }
    p->at++;
  }
  unsigned char c = dcf_peek(p);
  int ends = dcf_ended(p) || c == ' ' || c == '\t' || c == ',' || c == ']' || c == '}' || c == '\n' || c == '\r';
  if (!ends && (extra == 0 || c != extra)) dcf_fail(p, "unexpected character in a bare word: quote the string");
  return p->at - start;
}

static char *dcf_copy_text(dcf_parser *p, const char *text, size_t length) {
  char *copy = (char *)dcf_need(p, length + 1);
  memcpy(copy, text, length);
  copy[length] = 0;
  return copy;
}

/* A one-line value: a quoted or raw string, a number, true, false or a bare
   word. extra ends a bare word too. */
static dcf_value *dcf_scalar(dcf_parser *p, unsigned char extra) {
  unsigned char c = dcf_peek(p);
  if (c == '"') {
    dcf_value *v = dcf_node(p, DCF_STRING);
    v->text = dcf_quoted(p, &v->length);
    return v;
  }
  if (c == '`') {
    dcf_value *v = dcf_node(p, DCF_STRING);
    p->at++;
    size_t start = p->at;
    while (dcf_peek(p) != '`') {
      if (dcf_ended(p) || dcf_peek(p) == '\n' || dcf_peek(p) == '\r') dcf_fail(p, "unterminated raw string");
      if (dcf_control(dcf_peek(p))) dcf_fail(p, "control character in a raw string");
      p->at++;
    }
    v->text = dcf_copy_text(p, p->source + start, p->at - start);
    v->length = p->at - start;
    p->at++;
    return v;
  }
  if (c == '$') {
    if (dcf_peek_at(p, 1) == '"') {
      dcf_value *v = dcf_node(p, DCF_STRING);
      p->at++;
      v->text = dcf_quoted(p, &v->length);
      v->is_interp = 1;
      return v;
    }
    dcf_value *v = dcf_node(p, DCF_STRING);
    p->at++;
    size_t start = p->at;
    if (!dcf_key_start(dcf_peek(p))) dcf_fail(p, "expected a key path after \"$\"");
    for (;;) {
      while (dcf_key_byte(dcf_peek(p))) p->at++;
      if (dcf_peek(p) == '.') {
        p->at++;
        if (!dcf_key_start(dcf_peek(p))) dcf_fail(p, "expected a key segment after \".\" in reference");
        continue;
      }
      break;
    }
    unsigned char stop = dcf_peek(p);
    if (!dcf_ended(p) && stop != ' ' && stop != '\t' && stop != '\n' && stop != '\r' &&
        stop != ',' && stop != ']' && stop != '}' && stop != extra &&
        !(stop == '/' && dcf_peek_at(p, 1) == '/')) {
      dcf_fail(p, "unexpected character in reference path");
    }
    v->length = p->at - start;
    v->text = dcf_copy_text(p, p->source + start, v->length);
    v->is_ref = 1;
    return v;
  }
  if (c == '-' || dcf_digit(c)) return dcf_number(p);
  if (dcf_word_start(p)) {
    dcf_value *v = dcf_node(p, DCF_STRING);
    size_t start = p->at;
    size_t n = dcf_word(p, extra);
    if ((n == 4 && memcmp(p->source + start, "true", 4) == 0) || (n == 5 && memcmp(p->source + start, "false", 5) == 0)) {
      v->kind = DCF_BOOL;
      v->boolean = n == 4;
      return v;
    }
    v->text = dcf_copy_text(p, p->source + start, n);
    v->length = n;
    return v;
  }
  if (c == '.') dcf_fail(p, "a float needs a digit before \".\", such as 0.5");
  dcf_fail(p, "expected a value");
  return NULL;
}

static void dcf_begin(dcf_parser *p);
static const dcf_value *dcf_load_data_import(dcf_parser *p, const char *import_path, unsigned use_line, unsigned use_col);

static void dcf_mark_imported(dcf_value *v, int overridable, unsigned depth) {
  if (!v || depth > DCF_MAX_DEPTH) return;
  v->from_use = 1;
  v->overridable = overridable;
  v->dotted = 0;
  v->use_path = NULL;
  for (dcf_value *c = v->first; c; c = c->next) dcf_mark_imported(c, overridable, depth + 1);
}

static dcf_value *dcf_replace_member(dcf_value *existing, const dcf_value *replacement) {
  if (existing == replacement) return existing;
  dcf_value *saved_next = existing->next;
  *existing = *replacement;
  existing->next = saved_next;
  return existing;
}

static dcf_value *dcf_clone_limited(dcf_parser *p, const dcf_value *src, unsigned depth,
                                    size_t *nodes, size_t *bytes, unsigned err_line, unsigned err_col) {
  unsigned next_depth = depth;
  if (src->kind == DCF_TABLE || src->kind == DCF_LIST) {
    next_depth++;
    if (next_depth > DCF_MAX_DEPTH) dcf_fail_at(p, err_line, err_col, "nesting is too deep");
  } else if (depth > DCF_MAX_DEPTH) {
    dcf_fail_at(p, err_line, err_col, "nesting is too deep");
  }
  if (*nodes >= DCF_MAX_EXPANDED_NODES) {
    dcf_fail_at(p, err_line, err_col, "value expansion exceeds maximum node limit");
  }
  (*nodes)++;
  if (src->length > DCF_MAX_EXPANDED_BYTES || src->length > DCF_MAX_EXPANDED_BYTES - *bytes) {
    dcf_fail_at(p, err_line, err_col, "value expansion exceeds maximum size limit");
  }
  *bytes += src->length;
  dcf_value *copy = (dcf_value *)dcf_need(p, sizeof(dcf_value));
  *copy = *src;
  copy->first = copy->last = copy->next = NULL;
  copy->count = 0;
  copy->key = NULL;
  copy->key_length = 0;
  copy->index = NULL;
  if (src->text && src->length > 0) copy->text = dcf_copy_text(p, src->text, src->length);
  else copy->text = "";
  for (const dcf_value *c = src->first; c; c = c->next) {
    dcf_value *inner = dcf_clone_limited(p, c, next_depth, nodes, bytes, err_line, err_col);
    if (c->key) {
      if (c->key_length > DCF_MAX_EXPANDED_BYTES || c->key_length > DCF_MAX_EXPANDED_BYTES - *bytes) {
        dcf_fail_at(p, err_line, err_col, "value expansion exceeds maximum size limit");
      }
      *bytes += c->key_length;
      inner->key = dcf_copy_text(p, c->key, c->key_length);
      inner->key_length = c->key_length;
    }
    dcf_link(p->document, copy, inner);
  }
  return copy;
}

static void dcf_merge_use_strict_into(dcf_parser *p, dcf_value *dst, const dcf_value *src, unsigned cur_depth, unsigned use_line, unsigned use_col) {
  if (cur_depth > DCF_MAX_DEPTH) dcf_fail_at(p, use_line, use_col, "nesting is too deep");
  for (const dcf_value *m = src->first; m; m = m->next) {
    dcf_value *existing = (dcf_value *)dcf_get_n(dst, m->key, m->key_length);
    if (existing->kind == DCF_MISSING) {
      dcf_value *added = dcf_clone_limited(p, m, cur_depth, &p->imp->nodes, &p->imp->bytes, use_line, use_col);
      added->key = dcf_copy_text(p, m->key, m->key_length);
      added->key_length = m->key_length;
      dcf_mark_imported(added, 0, cur_depth);
      dcf_link(p->document, dst, added);
    } else if (existing->overridable) {
      if (existing->kind == DCF_TABLE && m->kind == DCF_TABLE) {
        dcf_merge_use_strict_into(p, existing, m, cur_depth + 1, use_line, use_col);
        existing->overridable = 0;
      } else {
        dcf_value *replaced = dcf_clone_limited(p, m, cur_depth, &p->imp->nodes, &p->imp->bytes, use_line, use_col);
        replaced->key = dcf_copy_text(p, m->key, m->key_length);
        replaced->key_length = m->key_length;
        dcf_mark_imported(replaced, 0, cur_depth);
        dcf_replace_member(existing, replaced);
      }
    } else {
      int n = (int)(m->key_length > 64 ? 64 : m->key_length);
      dcf_fail_at(p, use_line, use_col, "imported key \"%.*s\" conflicts with an existing key", n, m->key);
    }
  }
}

static void dcf_merge_extend_into(dcf_parser *p, dcf_value *dst, const dcf_value *src, unsigned cur_depth, unsigned use_line, unsigned use_col) {
  if (cur_depth > DCF_MAX_DEPTH) dcf_fail_at(p, use_line, use_col, "nesting is too deep");
  for (const dcf_value *m = src->first; m; m = m->next) {
    dcf_value *existing = (dcf_value *)dcf_get_n(dst, m->key, m->key_length);
    if (existing->kind == DCF_MISSING) {
      dcf_value *added = dcf_clone_limited(p, m, cur_depth, &p->imp->nodes, &p->imp->bytes, use_line, use_col);
      added->key = dcf_copy_text(p, m->key, m->key_length);
      added->key_length = m->key_length;
      dcf_mark_imported(added, 1, cur_depth);
      dcf_link(p->document, dst, added);
    } else if (existing->kind == DCF_TABLE && m->kind == DCF_TABLE) {
      dcf_merge_extend_into(p, existing, m, cur_depth + 1, use_line, use_col);
    } else {
      dcf_value *replaced = dcf_clone_limited(p, m, cur_depth, &p->imp->nodes, &p->imp->bytes, use_line, use_col);
      replaced->key = dcf_copy_text(p, m->key, m->key_length);
      replaced->key_length = m->key_length;
      dcf_mark_imported(replaced, 1, cur_depth);
      dcf_replace_member(existing, replaced);
    }
  }
}

static void dcf_merge_local_table_into(dcf_parser *p, dcf_value *dst, dcf_value *src, unsigned depth) {
  if (depth > DCF_MAX_DEPTH) dcf_fail(p, "nesting is too deep");
  dcf_value *m = src->first;
  while (m) {
    dcf_value *next_m = m->next;
    m->next = NULL;
    dcf_value *existing = (dcf_value *)dcf_get_n(dst, m->key, m->key_length);
    if (existing->kind == DCF_MISSING) {
      dcf_link(p->document, dst, m);
    } else if (existing->kind == DCF_TABLE && m->kind == DCF_TABLE && !m->use_path) {
      dcf_merge_local_table_into(p, existing, m, depth + 1);
      if (!m->from_use) {
        existing->from_use = 0;
        existing->overridable = 0;
        existing->dotted = m->dotted;
        existing->key_line = m->key_line;
        existing->key_column = m->key_column;
        existing->line = m->line;
        existing->column = m->column;
      }
    } else {
      dcf_replace_member(existing, m);
    }
    m = next_m;
  }
}

static int dcf_at_data_kw_member(const dcf_parser *p, const char *kw, size_t kw_len) {
  if (p->at + kw_len + 1 > p->length) return 0;
  if (memcmp(p->source + p->at, kw, kw_len) != 0) return 0;
  if (p->source[p->at + kw_len] != ' ' && p->source[p->at + kw_len] != '\t') return 0;
  size_t j = p->at + kw_len;
  while (j < p->length && (p->source[j] == ' ' || p->source[j] == '\t')) j++;
  if (j >= p->length) return 0;
  unsigned char ch = (unsigned char)p->source[j];
  if (ch == '/' && j + 1 < p->length && p->source[j + 1] == '/') return 0;
  if (ch == '.') return j + 1 >= p->length || !dcf_digit((unsigned char)p->source[j + 1]);
  return ch != '=' && ch != '{' && ch != '\n' && ch != '\r' && ch != ',' && ch != '}';
}

static int dcf_at_data_use_member(const dcf_parser *p) { return dcf_at_data_kw_member(p, "use", 3); }
static int dcf_at_data_extend_member(const dcf_parser *p) { return dcf_at_data_kw_member(p, "extend", 6); }

static int dcf_at_data_use_value(const dcf_parser *p) {
  if (p->at + 4 > p->length) return 0;
  if (memcmp(p->source + p->at, "use", 3) != 0) return 0;
  if (p->source[p->at + 3] != ' ' && p->source[p->at + 3] != '\t') return 0;
  size_t j = p->at + 3;
  while (j < p->length && (p->source[j] == ' ' || p->source[j] == '\t')) j++;
  if (j >= p->length) return 0;
  unsigned char ch = (unsigned char)p->source[j];
  if (ch == '/' && j + 1 < p->length && p->source[j + 1] == '/') return 0;
  if (ch == '"') return 1;
  if (ch == '.') return j + 1 >= p->length || !dcf_digit((unsigned char)p->source[j + 1]);
  return dcf_key_start(ch) || ch == '/';
}

static const char *dcf_parse_data_import_path(dcf_parser *p, size_t kw_len, const char *kw_name) {
  p->at += kw_len;
  dcf_skip_space(p);
  if (dcf_peek(p) == '"') {
    size_t n = 0;
    const char *path = dcf_quoted(p, &n);
    if (n == 0) dcf_fail(p, "%s path cannot be empty", kw_name);
    return path;
  }
  if (dcf_word_start(p)) {
    size_t start = p->at;
    size_t n = dcf_word(p, 0);
    if (n == 0) dcf_fail(p, "%s path cannot be empty", kw_name);
    return dcf_copy_text(p, p->source + start, n);
  }
  dcf_fail(p, "expected a file path after \"%s\"", kw_name);
  return "";
}

static const dcf_value *dcf_load_data_import(dcf_parser *p, const char *import_path, unsigned use_line, unsigned use_col) {
  if (!p->imp || !p->imp->loader) {
    dcf_fail_at(p, use_line, use_col, "data imports (use) require a file loader");
  }
  char *resolved = NULL;
  char *text = NULL;
  size_t text_len = 0;
  char err_buf[256] = {0};
  if (!p->imp->loader(p->imp->user, p->current_path ? p->current_path : "", import_path,
                      &resolved, &text, &text_len, err_buf, sizeof(err_buf))) {
    free(resolved);
    free(text);
    if (err_buf[0]) dcf_fail_at(p, use_line, use_col, "%s", err_buf);
    dcf_fail_at(p, use_line, use_col, "cannot read imported file \"%s\"", import_path);
  }
  for (size_t k = 0; k < p->imp->depth; k++) {
    if (resolved && p->imp->stack[k] && strcmp(p->imp->stack[k], resolved) == 0) {
      free(resolved);
      free(text);
      dcf_fail_at(p, use_line, use_col, "circular import of \"%s\"", import_path);
    }
  }
  if (resolved && resolved[0]) {
    for (const dcf_data_import_cache *c = p->imp->cache; c; c = c->next) {
      if (strcmp(c->resolved_path, resolved) == 0) {
        free(resolved);
        free(text);
        return c->value;
      }
    }
  }
  if (p->imp->depth >= DCF_MAX_DEPTH) {
    free(resolved);
    free(text);
    dcf_fail_at(p, use_line, use_col, "data imports are nested too deeply");
  }
  if (p->depth > DCF_MAX_DEPTH) {
    free(resolved);
    free(text);
    dcf_fail_at(p, use_line, use_col, "nesting is too deep");
  }
  const char *resolved_copy = "";
  if (resolved && resolved[0]) {
    size_t rlen = strlen(resolved);
    char *rbuf = (char *)dcf_alloc(p->document, rlen + 1);
    if (!rbuf) {
      free(resolved);
      free(text);
      p->status = DCF_OUT_OF_MEMORY;
      if (p->problem) {
        p->problem->line = use_line;
        p->problem->column = use_col;
        p->problem->path[0] = 0;
        snprintf(p->problem->message, sizeof(p->problem->message), "out of memory");
      }
      longjmp(p->fail, 1);
    }
    memcpy(rbuf, resolved, rlen + 1);
    resolved_copy = rbuf;
  }
  free(resolved);
  resolved = NULL;

  char *volatile text_owned = text;
  p->imp->stack[p->imp->depth++] = resolved_copy;

  dcf_problem sub_prob;
  memset(&sub_prob, 0, sizeof(sub_prob));
  dcf_parser sub;
  memset(&sub, 0, sizeof(sub));
  sub.document = p->document;
  sub.source = text_owned ? text_owned : "";
  sub.length = text_len;
  sub.line = 1;
  sub.depth = p->depth;
  sub.problem = &sub_prob;
  sub.imp = p->imp;
  sub.current_path = resolved_copy;
  if (setjmp(sub.fail)) {
    p->imp->depth--;
    free(text_owned);
    if (sub.status == DCF_OUT_OF_MEMORY) {
      p->status = DCF_OUT_OF_MEMORY;
      if (p->problem) *p->problem = sub_prob;
      longjmp(p->fail, 1);
    }
    if (sub_prob.path[0]) {
      dcf_fail_at(p, use_line, use_col, "in \"%s\": %u:%u: %s: %s",
                  import_path, sub_prob.line, sub_prob.column, sub_prob.path, sub_prob.message);
    } else {
      dcf_fail_at(p, use_line, use_col, "in \"%s\": %u:%u: %s",
                  import_path, sub_prob.line, sub_prob.column, sub_prob.message);
    }
  }
  dcf_begin(&sub);
  dcf_value *imported = dcf_node(&sub, DCF_TABLE);
  dcf_members(&sub, imported, 0);
  p->imp->depth--;
  free(text_owned);
  if (resolved_copy[0]) {
    dcf_data_import_cache *entry = (dcf_data_import_cache *)dcf_need(p, sizeof(dcf_data_import_cache));
    entry->resolved_path = resolved_copy;
    entry->value = imported;
    entry->next = p->imp->cache;
    p->imp->cache = entry;
  }
  return imported;
}

static dcf_value *dcf_parse_value(dcf_parser *p) {
  unsigned char c = dcf_peek(p);
  if (c == '"' && dcf_peek_at(p, 1) == '"' && dcf_peek_at(p, 2) == '"') return dcf_block_string(p);
  if (c == '[') return dcf_list(p);
  if (c == '{') {
    dcf_value *v = dcf_node(p, DCF_TABLE);
    p->at++;
    dcf_enter(p);
    dcf_members(p, v, '}');
    p->depth--;
    return v;
  }
  if (dcf_at_data_use_value(p)) {
    unsigned use_line = p->line, use_col = dcf_column_at(p, p->at);
    const char *raw_path = dcf_parse_data_import_path(p, 3, "use");
    const dcf_value *raw_imported = dcf_load_data_import(p, raw_path, use_line, use_col);
    dcf_value *imported = dcf_clone_limited(p, raw_imported, p->depth, &p->imp->nodes, &p->imp->bytes, use_line, use_col);
    imported->use_path = raw_path;
    imported->line = use_line;
    imported->column = use_col;
    imported->from_use = 0;
    return imported;
  }
  return dcf_scalar(p, 0);
}

/* One key segment: a quoted key or a bare key. */
static const char *dcf_key_segment(dcf_parser *p, size_t *length) {
  if (dcf_peek(p) == '"') {
    const char *key = dcf_quoted(p, length);
    if (*length == 0) dcf_fail(p, "a quoted key cannot be empty");
    return key;
  }
  if (!dcf_key_start(dcf_peek(p))) dcf_fail(p, "expected a key");
  size_t start = p->at;
  while (dcf_key_byte(dcf_peek(p))) p->at++;
  *length = p->at - start;
  return dcf_copy_text(p, p->source + start, *length);
}

/* The table a dotted key's segment names inside table, made on first use. */
static dcf_value *dcf_dotted_table(dcf_parser *p, dcf_value *table, const char *key, size_t key_length, unsigned column,
                                   unsigned key_line, unsigned key_column) {
  dcf_value *existing = (dcf_value *)dcf_get_n(table, key, key_length);
  int n = (int)(key_length > 64 ? 64 : key_length);
  if (existing->kind == DCF_MISSING) {
    dcf_enter(p);
    dcf_value *child = (dcf_value *)dcf_need(p, sizeof(dcf_value));
    child->kind = DCF_TABLE;
    child->text = "";
    child->dotted = 1;
    child->key = key;
    child->key_length = key_length;
    child->line = child->key_line = key_line;
    child->column = child->key_column = column;
    dcf_link(p->document, table, child);
    return child;
  }
  if (existing->kind == DCF_TABLE && (existing->dotted || existing->overridable)) {
    dcf_enter(p);
    if (existing->overridable) {
      existing->from_use = 0;
      existing->overridable = 0;
      existing->dotted = 1;
      existing->line = existing->key_line = key_line;
      existing->column = existing->key_column = column;
    }
    return existing;
  }
  if (existing->overridable) {
    dcf_enter(p);
    dcf_value *child = (dcf_value *)dcf_need(p, sizeof(dcf_value));
    child->kind = DCF_TABLE;
    child->text = "";
    child->dotted = 1;
    child->key = key;
    child->key_length = key_length;
    child->line = child->key_line = key_line;
    child->column = child->key_column = column;
    return dcf_replace_member(existing, child);
  }
  if (existing->kind == DCF_TABLE)
    dcf_fail_at(p, key_line, key_column, "\"%.*s\" is a table written as a block on line %u: set its members inside that block",
                n, key, existing->key_line);
  dcf_fail_at(p, key_line, key_column, "\"%.*s\" is already set on line %u, and not to a table", n, key, existing->key_line);
  return NULL;
}

static void dcf_member(dcf_parser *p, dcf_value *table) {
  unsigned key_line = p->line, key_column = dcf_column_at(p, p->at);
  size_t key_length = 0;
  const char *key = dcf_key_segment(p, &key_length);
  dcf_value *target = table;
  unsigned levels = 0, segment_column = key_column;
  while (dcf_peek(p) == '.') {
    target = dcf_dotted_table(p, target, key, key_length, segment_column, key_line, key_column);
    levels++;
    p->at++;
    segment_column = dcf_column_at(p, p->at);
    key = dcf_key_segment(p, &key_length);
  }
  dcf_value *existing = (dcf_value *)dcf_get_n(target, key, key_length);
  if (existing->kind != DCF_MISSING && !existing->overridable) {
    int n = (int)(key_length > 64 ? 64 : key_length);
    if (existing->kind == DCF_TABLE && existing->dotted)
      dcf_fail_at(p, key_line, key_column, "\"%.*s\" already has members from dotted keys on line %u", n, key,
                  existing->key_line);
    dcf_fail_at(p, key_line, key_column, "key \"%.*s\" appears twice", n, key);
  }
  dcf_skip_space(p);
  dcf_value *v = NULL;
  if (dcf_peek(p) == '=') {
    p->at++;
    dcf_skip_space(p);
    v = dcf_parse_value(p);
  } else if (dcf_peek(p) == '{') {
    v = dcf_node(p, DCF_TABLE);
    p->at++;
    dcf_enter(p);
    dcf_members(p, v, '}');
    p->depth--;
  } else {
    dcf_fail(p, "expected \"=\" or \"{\" after the key");
  }
  p->depth -= levels;
  v->key = key;
  v->key_length = key_length;
  v->key_line = key_line;
  v->key_column = segment_column;
  if (existing->kind != DCF_MISSING) {
    if (existing->kind == DCF_TABLE && v->kind == DCF_TABLE && !v->use_path) {
      dcf_merge_local_table_into(p, existing, v, p->depth);
      existing->from_use = 0;
      existing->overridable = 0;
      existing->dotted = 0;
      existing->key_line = key_line;
      existing->key_column = segment_column;
      existing->line = v->line;
      existing->column = v->column;
    } else {
      dcf_replace_member(existing, v);
    }
  } else {
    dcf_link(p->document, target, v);
  }
}

static void dcf_members(dcf_parser *p, dcf_value *table, unsigned char closing) {
  dcf_skip_blank(p);
  for (;;) {
    if (dcf_ended(p)) {
      if (closing == 0) return;
      dcf_fail(p, "expected \"}\" to close the table");
    }
    if (closing != 0 && dcf_peek(p) == closing) { p->at++; return; }
    if (dcf_peek(p) == ',') dcf_fail(p, "expected a key");
    if (dcf_at_data_use_member(p) || dcf_at_data_extend_member(p)) {
      int is_ext = dcf_at_data_extend_member(p);
      unsigned use_line = p->line, use_col = dcf_column_at(p, p->at);
      const char *raw_path = dcf_parse_data_import_path(p, is_ext ? 6 : 3, is_ext ? "extend" : "use");
      const dcf_value *imported = dcf_load_data_import(p, raw_path, use_line, use_col);
      if (is_ext) {
        dcf_merge_extend_into(p, table, imported, p->depth, use_line, use_col);
      } else {
        dcf_merge_use_strict_into(p, table, imported, p->depth, use_line, use_col);
      }
    } else {
      dcf_member(p, table);
    }
    int separated = dcf_separator(p);
    if (dcf_ended(p) || (closing != 0 && dcf_peek(p) == closing)) continue;
    if (!separated) dcf_fail(p, "expected a new line or \",\" after the member");
  }
}

/* Checks that the text is UTF-8 and steps over a byte order mark. */
static void dcf_begin(dcf_parser *p) {
  size_t offset = 0;
  while (offset < p->length && (unsigned char)p->source[offset] < 0x80) offset++;
  if (offset == p->length) {
    p->is_ascii = 1;
    return;
  }
  size_t valid = offset + dcf_utf8_valid_prefix((const unsigned char *)p->source + offset, p->length - offset);
  if (valid < p->length) {
    for (size_t i = 0; i < valid; i++)
      if (p->source[i] == '\n') { p->line++; p->line_start = i + 1; }
    p->at = valid;
    dcf_fail(p, "the text is not valid UTF-8");
  }
  if (p->length >= 3 && memcmp(p->source, "\xef\xbb\xbf", 3) == 0) p->at = p->line_start = 3;
}

typedef struct {
  dcf_parser *p;
  dcf_value *root;
  dcf_value *stack[DCF_MAX_DEPTH];
  size_t depth;
  size_t nodes;
  size_t bytes;
} dcf_ref_resolver;

static dcf_value *dcf_lookup_ref_path(dcf_value *root, const char *path, size_t len) {
  dcf_value *cur = root;
  size_t i = 0;
  while (i < len) {
    if (!cur || cur->kind != DCF_TABLE) return NULL;
    size_t start = i;
    while (i < len && path[i] != '.') i++;
    size_t seg_len = i - start;
    if (seg_len == 0) return NULL;
    const dcf_value *found = dcf_get_n(cur, path + start, seg_len);
    if (found->kind == DCF_MISSING) return NULL;
    cur = (dcf_value *)found;
    if (i < len && path[i] == '.') {
      i++;
      if (i == len) return NULL;
    }
  }
  return cur;
}

static int dcf_valid_ref_path(const char *path, size_t len) {
  if (len == 0) return 0;
  size_t i = 0;
  while (i < len) {
    if (!dcf_key_start((unsigned char)path[i])) return 0;
    i++;
    while (i < len && dcf_key_byte((unsigned char)path[i])) i++;
    if (i < len) {
      if (path[i] != '.') return 0;
      i++;
      if (i == len) return 0;
    }
  }
  return 1;
}

static void dcf_resolve_add_bytes(dcf_ref_resolver *r, size_t *out_len, size_t add, unsigned line, unsigned col) {
  if (add > DCF_MAX_EXPANDED_BYTES || add > DCF_MAX_EXPANDED_BYTES - r->bytes || add > SIZE_MAX - 1 - *out_len) {
    r->depth--;
    dcf_fail_at(r->p, line, col, "reference expansion exceeds maximum size limit");
  }
  r->bytes += add;
  *out_len += add;
}

static void dcf_resolve_node_refs(dcf_ref_resolver *r, dcf_value *v, unsigned tree_depth) {
  if (!v) return;
  if (tree_depth > DCF_MAX_DEPTH) dcf_fail_at(r->p, v->line, v->column, "nesting is too deep");
  if (v->is_ref) {
    for (size_t k = 0; k < r->depth; k++) {
      if (r->stack[k] == v) {
        dcf_fail_at(r->p, v->line, v->column, "reference \"$%.*s\" creates a cycle", (int)v->length, v->text);
      }
    }
    if (r->depth >= DCF_MAX_DEPTH) dcf_fail_at(r->p, v->line, v->column, "references are nested too deeply");
    dcf_value *target = dcf_lookup_ref_path(r->root, v->text, v->length);
    if (!target) {
      dcf_fail_at(r->p, v->line, v->column, "unresolved reference \"$%.*s\"", (int)v->length, v->text);
    }
    r->stack[r->depth++] = v;
    dcf_resolve_node_refs(r, target, 0);
    r->depth--;
    dcf_value *cloned = dcf_clone_limited(r->p, target, tree_depth, &r->nodes, &r->bytes, v->line, v->column);
    const char *sk = v->key;
    size_t skl = v->key_length;
    dcf_value *sn = v->next;
    unsigned kl = v->key_line, kc = v->key_column, vl = v->line, vc = v->column;
    *v = *cloned;
    v->key = sk;
    v->key_length = skl;
    v->next = sn;
    v->key_line = kl;
    v->key_column = kc;
    v->line = vl;
    v->column = vc;
    v->is_ref = 0;
    v->is_interp = 0;
    return;
  }

  if (v->is_interp) {
    for (size_t k = 0; k < r->depth; k++) {
      if (r->stack[k] == v) {
        dcf_fail_at(r->p, v->line, v->column, "interpolated string creates a reference cycle");
      }
    }
    if (r->depth >= DCF_MAX_DEPTH) dcf_fail_at(r->p, v->line, v->column, "references are nested too deeply");
    r->stack[r->depth++] = v;

    /* Pass 1: resolve all referenced targets and compute exact output length with budget + overflow checks. */
    const char *src = v->text;
    size_t slen = v->length;
    size_t out_len = 0;
    size_t i = 0;
    while (i < slen) {
      if (src[i] == '$' && i + 1 < slen && src[i + 1] == '$') {
        dcf_resolve_add_bytes(r, &out_len, 1, v->line, v->column);
        i += 2;
        continue;
      }
      if (src[i] == '$' && i + 1 < slen && src[i + 1] == '{') {
        size_t j = i + 2;
        while (j < slen && src[j] != '}') j++;
        if (j >= slen) {
          r->depth--;
          dcf_fail_at(r->p, v->line, v->column, "unterminated \"${...}\" in interpolated string");
        }
        const char *path = src + i + 2;
        size_t plen = j - (i + 2);
        if (!dcf_valid_ref_path(path, plen)) {
          r->depth--;
          dcf_fail_at(r->p, v->line, v->column, "invalid reference path \"${%.*s}\" in interpolated string", (int)plen, path);
        }
        dcf_value *target = dcf_lookup_ref_path(r->root, path, plen);
        if (!target) {
          r->depth--;
          dcf_fail_at(r->p, v->line, v->column, "unresolved reference \"$%.*s\"", (int)plen, path);
        }
        dcf_resolve_node_refs(r, target, 0);
        if (target->kind == DCF_TABLE || target->kind == DCF_LIST) {
          r->depth--;
          dcf_fail_at(r->p, v->line, v->column, "cannot interpolate non-scalar reference \"$%.*s\"", (int)plen, path);
        }
        size_t add = target->kind == DCF_BOOL ? (target->boolean ? 4U : 5U) : target->length;
        dcf_resolve_add_bytes(r, &out_len, add, v->line, v->column);
        i = j + 1;
        continue;
      }
      dcf_resolve_add_bytes(r, &out_len, 1, v->line, v->column);
      i += 1;
    }

    /* Pass 2: write directly into arena buffer (zero heap leaks on longjmp). */
    char *buf = (char *)dcf_need(r->p, out_len + 1);
    size_t pos = 0;
    i = 0;
    while (i < slen) {
      if (src[i] == '$' && i + 1 < slen && src[i + 1] == '$') {
        buf[pos++] = '$';
        i += 2;
        continue;
      }
      if (src[i] == '$' && i + 1 < slen && src[i + 1] == '{') {
        size_t j = i + 2;
        while (j < slen && src[j] != '}') j++;
        const char *path = src + i + 2;
        size_t plen = j - (i + 2);
        dcf_value *target = dcf_lookup_ref_path(r->root, path, plen);
        const char *rep = target->text ? target->text : "";
        size_t rlen = target->length;
        if (target->kind == DCF_BOOL) {
          rep = target->boolean ? "true" : "false";
          rlen = target->boolean ? 4 : 5;
        }
        if (rlen > 0) memcpy(buf + pos, rep, rlen);
        pos += rlen;
        i = j + 1;
        continue;
      }
      buf[pos++] = src[i++];
    }
    buf[pos] = 0;
    r->depth--;
    v->text = buf;
    v->length = out_len;
    v->is_interp = 0;
    return;
  }

  if (v->kind == DCF_TABLE || v->kind == DCF_LIST) {
    for (dcf_value *c = v->first; c; c = c->next) dcf_resolve_node_refs(r, c, tree_depth + 1);
  }
}

dcf_status dcf_parse_with_loader(const char *text, size_t length, const char *base_path,
                                 dcf_loader_fn loader, void *user,
                                 dcf_document **out, dcf_problem *problem) {
  *out = NULL;
  dcf_document *document = (dcf_document *)calloc(1, sizeof(dcf_document));
  if (!document) return DCF_OUT_OF_MEMORY;
  dcf_data_import_ctx imp;
  memset(&imp, 0, sizeof(imp));
  imp.loader = loader;
  imp.user = user;
  if (base_path && base_path[0]) imp.stack[imp.depth++] = base_path;
  dcf_parser p;
  memset(&p, 0, sizeof(p));
  p.document = document;
  p.source = text;
  p.length = length;
  p.line = 1;
  p.problem = problem;
  p.imp = &imp;
  p.current_path = (base_path && base_path[0]) ? base_path : "";
  if (setjmp(p.fail)) {
    dcf_free(document);
    return p.status;
  }
  dcf_begin(&p);
  document->root = dcf_node(&p, DCF_TABLE);
  dcf_members(&p, document->root, 0);
  dcf_ref_resolver rr;
  memset(&rr, 0, sizeof(rr));
  rr.p = &p;
  rr.root = document->root;
  for (dcf_value *c = document->root->first; c; c = c->next) dcf_resolve_node_refs(&rr, c, 0);
  *out = document;
  return DCF_OK;
}

dcf_status dcf_parse(const char *text, size_t length, dcf_document **out, dcf_problem *problem) {
  return dcf_parse_with_loader(text, length, NULL, NULL, NULL, out, problem);
}

/* ------------------------------------------------------------ schemas */

typedef enum {
  DCF_T_STRING, DCF_T_BOOL, DCF_T_I8, DCF_T_I16, DCF_T_I32, DCF_T_I64, DCF_T_U8, DCF_T_U16, DCF_T_U32, DCF_T_U64,
  DCF_T_F32, DCF_T_F64, DCF_T_DURATION, DCF_T_SIZE, DCF_T_ANY, DCF_T_LIST, DCF_T_TABLE, DCF_T_MAP, DCF_T_UNION
} dcf_type;

static const char *const dcf_type_names[] = {"string", "bool", "i8", "i16", "i32", "i64", "u8", "u16", "u32",
                                             "u64", "f32", "f64", "duration", "size", "any", "list", "table", "map", "table"};

typedef enum {
  DCF_FMT_NONE, DCF_FMT_URL, DCF_FMT_EMAIL, DCF_FMT_IP, DCF_FMT_IPV4, DCF_FMT_IPV6,
  DCF_FMT_HOST, DCF_FMT_HOSTPORT, DCF_FMT_SEMVER, DCF_FMT_DATE, DCF_FMT_RFC3339, DCF_FMT_UUID
} dcf_format;

static const char *const dcf_format_names[] = {
  "", "url", "email", "ip", "ipv4", "ipv6", "host", "hostport", "semver", "date", "rfc3339", "uuid"
};

typedef struct dcf_rule_index {
  struct dcf_rule **slots;
  size_t cap;
  size_t used;
  uint64_t seed;
} dcf_rule_index;

typedef struct dcf_rule {
  const char *name;
  size_t name_length;
  dcf_type type;
  dcf_format fmt;
  int required;
  const dcf_value *def, *min, *max, *one_of;
  struct dcf_rule *fields, *next, *item, *value, *key_rule, *rest, *variants;
  const char *tag_key;
  size_t tag_key_length;
  unsigned line, column;
  int overridable;
  unsigned resolved_depth;
  size_t resolved_nodes;
  dcf_rule_index *index;
} dcf_rule;

static void dcf_rule_index_insert_raw(dcf_rule **slots, size_t cap, uint64_t seed, dcf_rule *r) {
  size_t mask = cap - 1;
  size_t pos = (size_t)dcf_hash_bytes(seed, r->name, r->name_length) & mask;
  for (;;) {
    dcf_rule *cur = slots[pos];
    if (!cur || (cur->name_length == r->name_length && memcmp(cur->name, r->name, r->name_length) == 0)) {
      slots[pos] = r;
      return;
    }
    pos = (pos + 1) & mask;
  }
}

static dcf_rule *dcf_rule_index_lookup(const dcf_rule_index *idx, const char *key, size_t length) {
  size_t mask = idx->cap - 1;
  size_t pos = (size_t)dcf_hash_bytes(idx->seed, key, length) & mask;
  for (;;) {
    dcf_rule *cur = idx->slots[pos];
    if (!cur) return NULL;
    if (cur->name_length == length && memcmp(cur->name, key, length) == 0) return cur;
    pos = (pos + 1) & mask;
  }
}

typedef struct {
  dcf_rule *first;
  dcf_rule *last;
  size_t count;
  dcf_rule_index *index;
} dcf_rule_list;

static dcf_rule *dcf_rule_list_find(const dcf_rule_list *list, const char *name, size_t length) {
  if (list->index) return dcf_rule_index_lookup(list->index, name, length);
  for (dcf_rule *cur = list->first; cur; cur = cur->next)
    if (cur->name_length == length && memcmp(cur->name, name, length) == 0) return cur;
  return NULL;
}

static void dcf_rule_list_append(dcf_document *doc, dcf_rule_list *list, dcf_rule *r) {
  r->next = NULL;
  if (list->last) list->last->next = r; else list->first = r;
  list->last = r;
  list->count++;
  if (!doc || !r->name) return;
  if (list->index) {
    dcf_rule_index *idx = list->index;
    if ((idx->used + 1) * 2 > idx->cap) {
      if (idx->cap > SIZE_MAX / 2 / sizeof(dcf_rule *)) { list->index = NULL; return; }
      size_t ncap = idx->cap * 2;
      dcf_rule **nslots = (dcf_rule **)dcf_alloc(doc, ncap * sizeof(dcf_rule *));
      if (!nslots) { list->index = NULL; return; }
      for (size_t i = 0; i < idx->cap; i++)
        if (idx->slots[i]) dcf_rule_index_insert_raw(nslots, ncap, idx->seed, idx->slots[i]);
      idx->slots = nslots;
      idx->cap = ncap;
    }
    dcf_rule_index_insert_raw(idx->slots, idx->cap, idx->seed, r);
    idx->used++;
  } else if (list->count >= DCF_INDEX_THRESHOLD) {
    size_t cap = 32;
    while (cap < list->count * 2) {
      if (cap > SIZE_MAX / 2 / sizeof(dcf_rule *)) return;
      cap *= 2;
    }
    dcf_rule_index *idx = (dcf_rule_index *)dcf_alloc(doc, sizeof(dcf_rule_index));
    if (!idx) return;
    idx->slots = (dcf_rule **)dcf_alloc(doc, cap * sizeof(dcf_rule *));
    if (!idx->slots) return;
    idx->cap = cap;
    idx->seed = dcf_hash_seed((uintptr_t)idx);
    for (dcf_rule *cur = list->first; cur; cur = cur->next) {
      if (cur->name) dcf_rule_index_insert_raw(idx->slots, idx->cap, idx->seed, cur);
      idx->used++;
    }
    list->index = idx;
  }
}

static void dcf_rule_list_replace(dcf_rule_list *list, dcf_rule *existing, const dcf_rule *replacement) {
  (void)list;
  if (existing == replacement) return;
  dcf_rule *saved_next = existing->next;
  *existing = *replacement;
  existing->next = saved_next;
}

typedef struct dcf_alias {
  const char *name;
  size_t name_length;
  dcf_rule *rule;
  const char *source_path;
  unsigned line, column;
  int overridable;
  struct dcf_alias *next;
} dcf_alias;

typedef struct dcf_alias_index {
  dcf_alias **slots;
  size_t cap;
  size_t used;
  uint64_t seed;
} dcf_alias_index;

typedef struct {
  dcf_alias *head;
  dcf_alias *tail;
  size_t count;
  dcf_alias_index *index;
} dcf_alias_list;

static void dcf_alias_index_insert_raw(dcf_alias **slots, size_t cap, uint64_t seed, dcf_alias *a) {
  size_t mask = cap - 1;
  size_t pos = (size_t)dcf_hash_bytes(seed, a->name, a->name_length) & mask;
  for (;;) {
    dcf_alias *cur = slots[pos];
    if (!cur || (cur->name_length == a->name_length && memcmp(cur->name, a->name, a->name_length) == 0)) {
      slots[pos] = a;
      return;
    }
    pos = (pos + 1) & mask;
  }
}

static dcf_alias *dcf_alias_index_lookup(const dcf_alias_index *idx, const char *name, size_t length) {
  size_t mask = idx->cap - 1;
  size_t pos = (size_t)dcf_hash_bytes(idx->seed, name, length) & mask;
  for (;;) {
    dcf_alias *cur = idx->slots[pos];
    if (!cur) return NULL;
    if (cur->name_length == length && memcmp(cur->name, name, length) == 0) return cur;
    pos = (pos + 1) & mask;
  }
}

static dcf_alias *dcf_alias_list_find(const dcf_alias_list *list, const char *name, size_t length) {
  if (list->index) return dcf_alias_index_lookup(list->index, name, length);
  for (dcf_alias *cur = list->head; cur; cur = cur->next)
    if (cur->name_length == length && memcmp(cur->name, name, length) == 0) return cur;
  return NULL;
}

static void dcf_alias_list_append(dcf_document *doc, dcf_alias_list *list, dcf_alias *a) {
  a->next = NULL;
  if (list->tail) list->tail->next = a; else list->head = a;
  list->tail = a;
  list->count++;
  if (!doc || !a->name) return;
  if (list->index) {
    dcf_alias_index *idx = list->index;
    if ((idx->used + 1) * 2 > idx->cap) {
      if (idx->cap > SIZE_MAX / 2 / sizeof(dcf_alias *)) { list->index = NULL; return; }
      size_t ncap = idx->cap * 2;
      dcf_alias **nslots = (dcf_alias **)dcf_alloc(doc, ncap * sizeof(dcf_alias *));
      if (!nslots) { list->index = NULL; return; }
      for (size_t i = 0; i < idx->cap; i++)
        if (idx->slots[i]) dcf_alias_index_insert_raw(nslots, ncap, idx->seed, idx->slots[i]);
      idx->slots = nslots;
      idx->cap = ncap;
    }
    dcf_alias_index_insert_raw(idx->slots, idx->cap, idx->seed, a);
    idx->used++;
  } else if (list->count >= DCF_INDEX_THRESHOLD) {
    size_t cap = 32;
    while (cap < list->count * 2) {
      if (cap > SIZE_MAX / 2 / sizeof(dcf_alias *)) return;
      cap *= 2;
    }
    dcf_alias_index *idx = (dcf_alias_index *)dcf_alloc(doc, sizeof(dcf_alias_index));
    if (!idx) return;
    idx->slots = (dcf_alias **)dcf_alloc(doc, cap * sizeof(dcf_alias *));
    if (!idx->slots) return;
    idx->cap = cap;
    idx->seed = dcf_hash_seed((uintptr_t)idx);
    for (dcf_alias *cur = list->head; cur; cur = cur->next) {
      if (cur->name) dcf_alias_index_insert_raw(idx->slots, idx->cap, idx->seed, cur);
      idx->used++;
    }
    list->index = idx;
  }
}

static void dcf_replace_alias(dcf_alias *existing, const dcf_alias *replacement) {
  if (existing == replacement) return;
  dcf_alias *saved_next = existing->next;
  *existing = *replacement;
  existing->next = saved_next;
}

struct dcf_schema {
  dcf_document *document;
  dcf_rule root;
  dcf_alias *aliases;
};

typedef struct {
  const char *key;
  size_t key_length, index;
  int is_index;
} dcf_segment;

typedef struct {
  dcf_document *document;
  dcf_problem *problem;
  dcf_problem_fn on_problem;
  void *user;
  size_t error_count;
  dcf_segment path[DCF_MAX_DEPTH];
  size_t depth;
  unsigned check_depth;
  dcf_status status;
  jmp_buf fail;
} dcf_checker;

static void dcf_push(dcf_checker *c, const char *key, size_t key_length, size_t index, int is_index) {
  if (c->depth < DCF_MAX_DEPTH) c->path[c->depth] = (dcf_segment){key, key_length, index, is_index};
  c->depth++;
}

static void dcf_pop(dcf_checker *c) { c->depth--; }

static void dcf_complain(dcf_checker *c, unsigned line, unsigned column, const char *format, ...) {
  dcf_problem local;
  dcf_problem *out = c->on_problem ? &local : c->problem;
  if (out) {
    out->line = line ? line : 1;
    out->column = line ? column : 1;
    size_t used = 0, size = sizeof(out->path);
    out->path[0] = 0;
    size_t count = c->depth < DCF_MAX_DEPTH ? c->depth : DCF_MAX_DEPTH;
    for (size_t i = 0; i < count && used < size; i++) {
      const dcf_segment *s = &c->path[i];
      int n = s->is_index ? snprintf(out->path + used, size - used, "[%zu]", s->index)
                          : snprintf(out->path + used, size - used, "%s%.*s", i ? "." : "", (int)s->key_length,
                                     s->key);
      if (n < 0) break;
      used += (size_t)n;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(out->message, sizeof(out->message), format, args);
    va_end(args);
  }
  if (c->on_problem) {
    c->error_count++;
    c->on_problem(&local, c->user);
    return;
  }
  longjmp(c->fail, 1);
}

/* ------------------------------------------------------------ string formats */

static int dcf_is_hex(unsigned char ch) {
  return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
}

static int dcf_is_alpha(unsigned char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

static int dcf_is_alnum(unsigned char ch) {
  return dcf_is_alpha(ch) || (ch >= '0' && ch <= '9');
}

static int dcf_fmt_ipv4(const char *s, size_t n) {
  size_t i = 0;
  for (int part = 0; part < 4; part++) {
    if (part > 0) {
      if (i >= n || s[i] != '.') return 0;
      i++;
    }
    size_t start = i;
    unsigned val = 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') {
      if (i - start >= 3) return 0;
      val = val * 10 + (unsigned)(s[i] - '0');
      i++;
    }
    size_t len = i - start;
    if (len == 0 || (len > 1 && s[start] == '0') || val > 255) return 0;
  }
  return i == n;
}

static int dcf_fmt_ipv6(const char *s, size_t n) {
  if (n < 2) return 0;
  size_t i = 0;
  int groups = 0, seen_double = 0;
  if (s[0] == ':') {
    if (n < 2 || s[1] != ':') return 0;
    seen_double = 1;
    i = 2;
    if (i == n) return 1;
  }
  while (i < n) {
    if (groups > 8) return 0;
    size_t start = i;
    int has_dot = 0;
    while (i < n && s[i] != ':') {
      if (s[i] == '.') has_dot = 1;
      i++;
    }
    size_t len = i - start;
    if (has_dot) {
      if (i != n || !dcf_fmt_ipv4(s + start, len)) return 0;
      groups += 2;
      break;
    }
    if (len == 0 || len > 4) return 0;
    for (size_t k = start; k < i; k++)
      if (!dcf_is_hex((unsigned char)s[k])) return 0;
    groups++;
    if (i == n) break;
    i++; /* consume ':' */
    if (i == n) return 0; /* trailing single ':' */
    if (s[i] == ':') {
      if (seen_double) return 0;
      seen_double = 1;
      i++;
      if (i == n) break;
    }
  }
  return seen_double ? (groups < 8) : (groups == 8);
}

static int dcf_fmt_hostname(const char *s, size_t n) {
  if (n == 0 || n > 253) return 0;
  size_t i = 0;
  int last_all_digits = 0;
  while (i < n) {
    size_t start = i;
    while (i < n && s[i] != '.') i++;
    size_t len = i - start;
    if (len == 0 || len > 63) return 0;
    if (!dcf_is_alnum((unsigned char)s[start]) || !dcf_is_alnum((unsigned char)s[i - 1])) return 0;
    int all_digits = 1;
    for (size_t k = start; k < i; k++) {
      unsigned char ch = (unsigned char)s[k];
      if (!dcf_is_alnum(ch) && ch != '-') return 0;
      if (ch < '0' || ch > '9') all_digits = 0;
    }
    last_all_digits = all_digits;
    if (i < n) {
      i++;
      if (i == n) return 0; /* trailing '.' */
    }
  }
  return !last_all_digits;
}

static int dcf_fmt_port(const char *s, size_t n) {
  if (n == 0 || n > 5 || s[0] == '0') return 0;
  unsigned val = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    val = val * 10 + (unsigned)(s[i] - '0');
  }
  return val >= 1 && val <= 65535;
}

static int dcf_fmt_hostport(const char *s, size_t n) {
  if (n < 3) return 0;
  if (s[0] == '[') {
    size_t close = 1;
    while (close < n && s[close] != ']') close++;
    if (close + 2 > n || s[close] != ']' || s[close + 1] != ':') return 0;
    return dcf_fmt_ipv6(s + 1, close - 1) && dcf_fmt_port(s + close + 2, n - (close + 2));
  }
  size_t colon = n;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == ':') {
      if (colon != n) return 0; /* bare IPv6 without brackets */
      colon = i;
    }
  }
  if (colon == 0 || colon >= n - 1) return 0;
  return (dcf_fmt_ipv4(s, colon) || dcf_fmt_hostname(s, colon)) && dcf_fmt_port(s + colon + 1, n - colon - 1);
}

static int dcf_fmt_url_authority(const char *auth, size_t n) {
  if (n == 0) return 0;
  size_t host_start = 0;
  for (size_t i = 0; i < n; i++) {
    if (auth[i] == '@') {
      if (host_start != 0 || i == 0) return 0;
      host_start = i + 1;
    }
  }
  const char *host = auth + host_start;
  size_t hlen = n - host_start;
  if (hlen == 0) return 0;
  if (host[0] == '[') {
    size_t close = 1;
    while (close < hlen && host[close] != ']') close++;
    if (close >= hlen || host[close] != ']') return 0;
    if (!dcf_fmt_ipv6(host + 1, close - 1)) return 0;
    if (close + 1 == hlen) return 1;
    return host[close + 1] == ':' && dcf_fmt_port(host + close + 2, hlen - (close + 2));
  }
  size_t colon = hlen;
  for (size_t i = 0; i < hlen; i++) {
    if (host[i] == ':') {
      if (colon != hlen) return 0;
      colon = i;
    }
  }
  if (colon < hlen) {
    if (colon == 0 || !dcf_fmt_port(host + colon + 1, hlen - colon - 1)) return 0;
    hlen = colon;
  }
  return dcf_fmt_ipv4(host, hlen) || dcf_fmt_hostname(host, hlen);
}

static int dcf_fmt_url(const char *s, size_t n) {
  if (n < 5) return 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch <= 0x20 || ch >= 0x7f) return 0;
  }
  size_t sep = 0;
  while (sep + 2 < n && !(s[sep] == ':' && s[sep + 1] == '/' && s[sep + 2] == '/')) sep++;
  if (sep == 0 || sep + 3 >= n) return 0;
  if (!dcf_is_alpha((unsigned char)s[0])) return 0;
  for (size_t i = 1; i < sep; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (!dcf_is_alnum(ch) && ch != '+' && ch != '-' && ch != '.') return 0;
  }
  size_t auth = sep + 3;
  size_t end = auth;
  while (end < n && s[end] != '/' && s[end] != '?' && s[end] != '#') end++;
  return dcf_fmt_url_authority(s + auth, end - auth);
}

static int dcf_fmt_email_local_byte(unsigned char ch) {
  if (dcf_is_alnum(ch)) return 1;
  return ch == '.' || ch == '!' || ch == '#' || ch == '$' || ch == '%' || ch == '&' ||
    ch == '\'' || ch == '*' || ch == '+' || ch == '-' || ch == '/' || ch == '=' ||
    ch == '?' || ch == '^' || ch == '_' || ch == '`' || ch == '{' || ch == '|' ||
    ch == '}' || ch == '~';
}

static int dcf_fmt_email(const char *s, size_t n) {
  size_t at = n;
  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch <= 0x20 || ch >= 0x7f) return 0;
    if (ch == '@') {
      if (at != n) return 0;
      at = i;
    }
  }
  if (at == 0 || at > 64 || at + 3 >= n) return 0;
  if (s[0] == '.' || s[at - 1] == '.') return 0;
  for (size_t i = 0; i < at; i++) {
    if (!dcf_fmt_email_local_byte((unsigned char)s[i])) return 0;
    if (s[i] == '.' && i + 1 < at && s[i + 1] == '.') return 0;
  }
  int has_dot = 0;
  for (size_t i = at + 1; i < n; i++)
    if (s[i] == '.') has_dot = 1;
  return has_dot && dcf_fmt_hostname(s + at + 1, n - at - 1);
}

static int dcf_fmt_semver_ident(const char *s, size_t *pos, size_t n, int allow_leading_zero) {
  int count = 0;
  for (;;) {
    size_t start = *pos;
    int all_digits = 1;
    while (*pos < n && (dcf_is_alnum((unsigned char)s[*pos]) || s[*pos] == '-')) {
      if (s[*pos] < '0' || s[*pos] > '9') all_digits = 0;
      (*pos)++;
    }
    size_t len = *pos - start;
    if (len == 0) return 0;
    if (!allow_leading_zero && all_digits && len > 1 && s[start] == '0') return 0;
    count++;
    if (*pos < n && s[*pos] == '.') { (*pos)++; continue; }
    return count > 0;
  }
}

static int dcf_fmt_semver(const char *s, size_t n) {
  size_t i = 0;
  for (int part = 0; part < 3; part++) {
    if (part > 0) {
      if (i >= n || s[i] != '.') return 0;
      i++;
    }
    size_t start = i;
    while (i < n && s[i] >= '0' && s[i] <= '9') i++;
    size_t len = i - start;
    if (len == 0 || (len > 1 && s[start] == '0')) return 0;
  }
  if (i < n && s[i] == '-') {
    i++;
    if (!dcf_fmt_semver_ident(s, &i, n, 0)) return 0;
  }
  if (i < n && s[i] == '+') {
    i++;
    if (!dcf_fmt_semver_ident(s, &i, n, 1)) return 0;
  }
  return i == n;
}

static int dcf_parse_2d(const char *s) {
  if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return -1;
  return (s[0] - '0') * 10 + (s[1] - '0');
}

static int dcf_fmt_date(const char *s, size_t n) {
  if (n != 10 || s[4] != '-' || s[7] != '-') return 0;
  int y1 = dcf_parse_2d(s), y2 = dcf_parse_2d(s + 2);
  int month = dcf_parse_2d(s + 5), day = dcf_parse_2d(s + 8);
  if (y1 < 0 || y2 < 0 || month < 1 || month > 12 || day < 1) return 0;
  int year = y1 * 100 + y2;
  static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int maxd = mdays[month - 1];
  if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))) maxd = 29;
  return day <= maxd;
}

static int dcf_fmt_rfc3339(const char *s, size_t n) {
  if (n < 20 || !dcf_fmt_date(s, 10)) return 0;
  if (s[10] != 'T' && s[10] != 't' && s[10] != ' ') return 0;
  if (s[13] != ':' || s[16] != ':') return 0;
  int hh = dcf_parse_2d(s + 11), mm = dcf_parse_2d(s + 14), ss = dcf_parse_2d(s + 17);
  if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60) return 0;
  size_t i = 19;
  if (i < n && s[i] == '.') {
    i++;
    size_t fstart = i;
    while (i < n && s[i] >= '0' && s[i] <= '9') i++;
    if (i == fstart) return 0;
  }
  if (i >= n) return 0;
  if (s[i] == 'Z' || s[i] == 'z') return i + 1 == n;
  if (s[i] != '+' && s[i] != '-') return 0;
  if (i + 6 != n || s[i + 3] != ':') return 0;
  int oh = dcf_parse_2d(s + i + 1), om = dcf_parse_2d(s + i + 4);
  return oh >= 0 && oh <= 23 && om >= 0 && om <= 59;
}

static int dcf_fmt_uuid(const char *s, size_t n) {
  if (n != 36) return 0;
  for (size_t i = 0; i < 36; i++) {
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (s[i] != '-') return 0;
    } else if (!dcf_is_hex((unsigned char)s[i])) {
      return 0;
    }
  }
  return 1;
}

static int dcf_check_format(dcf_format fmt, const char *s, size_t n) {
  switch (fmt) {
    case DCF_FMT_NONE: return 1;
    case DCF_FMT_URL: return dcf_fmt_url(s, n);
    case DCF_FMT_EMAIL: return dcf_fmt_email(s, n);
    case DCF_FMT_IP: return dcf_fmt_ipv4(s, n) || dcf_fmt_ipv6(s, n);
    case DCF_FMT_IPV4: return dcf_fmt_ipv4(s, n);
    case DCF_FMT_IPV6: return dcf_fmt_ipv6(s, n);
    case DCF_FMT_HOST: return dcf_fmt_ipv4(s, n) || dcf_fmt_ipv6(s, n) || dcf_fmt_hostname(s, n);
    case DCF_FMT_HOSTPORT: return dcf_fmt_hostport(s, n);
    case DCF_FMT_SEMVER: return dcf_fmt_semver(s, n);
    case DCF_FMT_DATE: return dcf_fmt_date(s, n);
    case DCF_FMT_RFC3339: return dcf_fmt_rfc3339(s, n);
    case DCF_FMT_UUID: return dcf_fmt_uuid(s, n);
  }
  return 0;
}

static dcf_format dcf_format_named(const char *s, size_t n) {
  for (size_t i = 1; i < sizeof(dcf_format_names) / sizeof(dcf_format_names[0]); i++)
    if (strlen(dcf_format_names[i]) == n && memcmp(dcf_format_names[i], s, n) == 0) return (dcf_format)i;
  return DCF_FMT_NONE;
}

static int dcf_cmp_u64_pos_f64(uint64_t mag, double y) {
  if (y >= 18446744073709551616.0) return -1;
  if (y < 1.0) return mag == 0 ? -1 : 1;
  uint64_t iy = (uint64_t)y;
  if (mag < iy) return -1;
  if (mag > iy) return 1;
  double frac = y - (double)iy;
  return frac > 0.0 ? -1 : 0;
}

static int dcf_cmp_int_f64(int negative, uint64_t mag, double y) {
  if (y < 0.0) {
    if (!negative) return 1;
    return -dcf_cmp_u64_pos_f64(mag, -y);
  }
  if (y == 0.0) {
    if (mag == 0) return 0;
    return negative ? -1 : 1;
  }
  if (negative) return -1;
  return dcf_cmp_u64_pos_f64(mag, y);
}

static int dcf_compare(const dcf_value *a, const dcf_value *b) {
  if (a->kind == DCF_INTEGER && b->kind == DCF_INTEGER) {
    if (a->negative != b->negative) return a->negative ? -1 : 1;
    int order = a->magnitude < b->magnitude ? -1 : a->magnitude > b->magnitude ? 1 : 0;
    return a->negative ? -order : order;
  }
  if ((a->kind == DCF_DURATION && b->kind == DCF_DURATION) || (a->kind == DCF_SIZE && b->kind == DCF_SIZE)) {
    return a->magnitude < b->magnitude ? -1 : a->magnitude > b->magnitude ? 1 : 0;
  }
  if (a->kind == DCF_INTEGER && b->kind == DCF_FLOAT) {
    return dcf_cmp_int_f64(a->negative, a->magnitude, b->number);
  }
  if (a->kind == DCF_FLOAT && b->kind == DCF_INTEGER) {
    return -dcf_cmp_int_f64(b->negative, b->magnitude, a->number);
  }
  double x = dcf_float64(a), y = dcf_float64(b);
  return x < y ? -1 : x > y ? 1 : 0;
}

static int dcf_same(const dcf_value *a, const dcf_value *b) {
  if (a->kind == DCF_STRING || b->kind == DCF_STRING)
    return a->kind == b->kind && a->length == b->length && memcmp(a->text, b->text, a->length) == 0;
  if (a->kind == DCF_BOOL || b->kind == DCF_BOOL) return a->kind == b->kind && a->boolean == b->boolean;
  if (a->kind == DCF_DURATION || b->kind == DCF_DURATION || a->kind == DCF_SIZE || b->kind == DCF_SIZE)
    return a->kind == b->kind && a->magnitude == b->magnitude;
  if ((a->kind != DCF_INTEGER && a->kind != DCF_FLOAT) || (b->kind != DCF_INTEGER && b->kind != DCF_FLOAT))
    return 0;
  return dcf_compare(a, b) == 0;
}


static int dcf_fits(const dcf_value *v, dcf_type t) {
  static const unsigned bits[] = {0, 0, 8, 16, 32, 64, 8, 16, 32, 64};
  unsigned b = bits[t];
  if (t >= DCF_T_U8) {
    if (v->negative) return 0;
    return b == 64 || v->magnitude < ((uint64_t)1 << b);
  }
  uint64_t limit = (uint64_t)1 << (b - 1);
  return v->negative ? v->magnitude <= limit : v->magnitude < limit;
}

static const char *dcf_kind_name(dcf_kind k) {
  static const char *const names[] = {"nothing", "a string", "an integer", "a float", "a bool", "a duration",
                                      "a size", "a list", "a table"};
  return names[k];
}

static void dcf_limits(dcf_checker *c, const dcf_value *v, const dcf_rule *r, const dcf_value *amount, const char *what) {
  if (r->min && dcf_compare(amount, r->min) < 0)
    dcf_complain(c, v->line, v->column, "%s is below the minimum %s", what, r->min->text);
  if (r->max && dcf_compare(amount, r->max) > 0)
    dcf_complain(c, v->line, v->column, "%s is above the maximum %s", what, r->max->text);
}

static void dcf_check_value(dcf_checker *c, const dcf_value *v, const dcf_rule *r);

static dcf_rule *dcf_find_rule(const dcf_rule *r, const char *key, size_t length) {
  if (r->index) return dcf_rule_index_lookup(r->index, key, length);
  for (dcf_rule *f = r->fields; f; f = f->next)
    if (f->name_length == length && memcmp(f->name, key, length) == 0) return f;
  return NULL;
}

static void dcf_check_table(dcf_checker *c, const dcf_value *table, const dcf_rule *r) {
  for (const dcf_value *m = table->first; m; m = m->next) {
    dcf_rule *f = dcf_find_rule(r, m->key, m->key_length);
    dcf_push(c, m->key, m->key_length, 0, 0);
    if (!f) {
      if (r->rest) {
        dcf_check_value(c, m, r->rest);
      } else {
        dcf_complain(c, m->key_line, m->key_column, "no rule for key \"%.*s\"", (int)m->key_length, m->key);
      }
      dcf_pop(c);
      continue;
    }
    dcf_check_value(c, m, f);
    dcf_pop(c);
  }
  for (const dcf_rule *f = r->fields; f; f = f->next)
    if (f->required && dcf_get_n(table, f->name, f->name_length)->kind == DCF_MISSING)
      dcf_complain(c, table->line, table->column, "missing required key \"%.*s\"", (int)f->name_length, f->name);
}

static unsigned char dcf_variant_kind_bucket(dcf_type t) {
  switch (t) {
    case DCF_T_STRING: return 1;
    case DCF_T_BOOL: return 2;
    case DCF_T_F32:
    case DCF_T_F64: return 4;
    case DCF_T_DURATION: return 5;
    case DCF_T_SIZE: return 6;
    case DCF_T_LIST: return 7;
    case DCF_T_TABLE: return 8;
    case DCF_T_MAP: return 9;
    case DCF_T_ANY: return 10;
    case DCF_T_UNION: return 11;
    default: return 3;
  }
}

static int dcf_value_matches_variant_kind(dcf_kind vk, dcf_type t) {
  switch (t) {
    case DCF_T_STRING: return vk == DCF_STRING;
    case DCF_T_BOOL: return vk == DCF_BOOL;
    case DCF_T_F32:
    case DCF_T_F64: return vk == DCF_FLOAT || vk == DCF_INTEGER;
    case DCF_T_DURATION: return vk == DCF_DURATION;
    case DCF_T_SIZE: return vk == DCF_SIZE;
    case DCF_T_LIST: return vk == DCF_LIST;
    case DCF_T_TABLE:
    case DCF_T_MAP: return vk == DCF_TABLE;
    case DCF_T_ANY: return 1;
    case DCF_T_UNION: return 0;
    default: return vk == DCF_INTEGER;
  }
}

static const dcf_rule *dcf_find_union_variant_for_kind(const dcf_rule *r, dcf_kind vk) {
  if (vk == DCF_INTEGER) {
    for (const dcf_rule *v = r->variants; v; v = v->next)
      if (dcf_variant_kind_bucket(v->type) == 3) return v;
  }
  for (const dcf_rule *v = r->variants; v; v = v->next)
    if (dcf_value_matches_variant_kind(vk, v->type)) return v;
  return NULL;
}

static void dcf_mismatch_union(dcf_checker *c, const dcf_value *v, const dcf_rule *r) {
  char expected[200];
  size_t used = 0;
  expected[0] = 0;
  for (const dcf_rule *u = r->variants; u && used < sizeof(expected); u = u->next) {
    int n = snprintf(expected + used, sizeof(expected) - used, "%s%s", used ? " | " : "", dcf_type_names[u->type]);
    if (n < 0) break;
    used += (size_t)n;
  }
  dcf_complain(c, v->line, v->column, "expected %s, found %s", expected, dcf_kind_name(v->kind));
}

static const dcf_rule *dcf_match_union_variant(const dcf_value *table, const dcf_rule *r) {
  const dcf_value *tag = dcf_get_n(table, r->tag_key, r->tag_key_length);
  if (tag->kind == DCF_MISSING) return NULL;
  const dcf_rule *fallback = NULL;
  for (const dcf_rule *v = r->variants; v; v = v->next) {
    if (v->type != DCF_T_TABLE) continue;
    const dcf_rule *tf = dcf_find_rule(v, r->tag_key, r->tag_key_length);
    if (!tf) continue;
    if (tf->one_of) {
      for (const dcf_value *choice = tf->one_of->first; choice; choice = choice->next)
        if (dcf_same(tag, choice)) return v;
    } else if (!fallback) {
      fallback = v;
    }
  }
  return fallback;
}

static void dcf_check_union(dcf_checker *c, const dcf_value *table, const dcf_rule *r) {
  const dcf_value *tag = dcf_get_n(table, r->tag_key, r->tag_key_length);
  if (tag->kind == DCF_MISSING) {
    dcf_complain(c, table->line, table->column, "missing required key \"%.*s\"", (int)r->tag_key_length, r->tag_key);
    return;
  }
  const dcf_rule *matched = dcf_match_union_variant(table, r);
  if (matched) {
    dcf_check_table(c, table, matched);
    return;
  }
  char allowed[200];
  size_t used = 0;
  allowed[0] = 0;
  for (const dcf_rule *v = r->variants; v && used < sizeof(allowed); v = v->next) {
    if (v->type != DCF_T_TABLE) continue;
    const dcf_rule *tf = dcf_find_rule(v, r->tag_key, r->tag_key_length);
    if (!tf || !tf->one_of) continue;
    for (const dcf_value *choice = tf->one_of->first; choice && used < sizeof(allowed); choice = choice->next) {
      const char *text = choice->kind == DCF_BOOL ? (choice->boolean ? "true" : "false") : choice->text;
      int n = snprintf(allowed + used, sizeof(allowed) - used, choice->kind == DCF_STRING ? "%s\"%s\"" : "%s%s",
                       used ? ", " : "", text);
      if (n < 0) break;
      used += (size_t)n;
    }
  }
  dcf_push(c, r->tag_key, r->tag_key_length, 0, 0);
  dcf_complain(c, tag->line, tag->column, "expected one of %s", allowed);
  dcf_pop(c);
}

static void dcf_mismatch(dcf_checker *c, const dcf_value *v, const dcf_rule *r) {
  dcf_complain(c, v->line, v->column, "expected %s, found %s", dcf_type_names[r->type], dcf_kind_name(v->kind));
}

static void dcf_check_value_inner(dcf_checker *c, const dcf_value *v, const dcf_rule *r) {
  dcf_value amount = {0};
  amount.kind = DCF_INTEGER;
  switch (r->type) {
    case DCF_T_STRING:
      if (v->kind != DCF_STRING) { dcf_mismatch(c, v, r); return; }
      amount.magnitude = dcf_codepoints(v->text, v->length);
      dcf_limits(c, v, r, &amount, "the length");
      if (r->fmt != DCF_FMT_NONE && !dcf_check_format(r->fmt, v->text, v->length))
        dcf_complain(c, v->line, v->column, "invalid %s format", dcf_format_names[r->fmt]);
      break;
    case DCF_T_BOOL:
      if (v->kind != DCF_BOOL) { dcf_mismatch(c, v, r); return; }
      break;
    case DCF_T_DURATION:
      if (v->kind != DCF_DURATION) { dcf_mismatch(c, v, r); return; }
      dcf_limits(c, v, r, v, "the value");
      break;
    case DCF_T_SIZE:
      if (v->kind != DCF_SIZE) { dcf_mismatch(c, v, r); return; }
      dcf_limits(c, v, r, v, "the value");
      break;
    case DCF_T_ANY:
      break;
    case DCF_T_F32:
    case DCF_T_F64:
      if (v->kind != DCF_INTEGER && v->kind != DCF_FLOAT) { dcf_mismatch(c, v, r); return; }
      if (r->type == DCF_T_F32 && isinf((float)dcf_float64(v))) {
        dcf_complain(c, v->line, v->column, "the value is out of range for f32");
        return;
      }
      dcf_limits(c, v, r, v, "the value");
      break;
    case DCF_T_LIST: {
      if (v->kind != DCF_LIST) { dcf_mismatch(c, v, r); return; }
      amount.magnitude = v->count;
      dcf_limits(c, v, r, &amount, "the item count");
      size_t index = 0;
      if (r->item)
        for (const dcf_value *item = v->first; item; item = item->next, index++) {
          dcf_push(c, "", 0, index, 1);
          dcf_check_value(c, item, r->item);
          dcf_pop(c);
        }
      break;
    }
    case DCF_T_TABLE:
      if (v->kind != DCF_TABLE) { dcf_mismatch(c, v, r); return; }
      dcf_check_table(c, v, r);
      break;
    case DCF_T_UNION:
      if (v->kind == DCF_TABLE && r->tag_key_length > 0) {
        dcf_check_union(c, v, r);
      } else {
        const dcf_rule *mv = dcf_find_union_variant_for_kind(r, v->kind);
        if (!mv) { dcf_mismatch_union(c, v, r); return; }
        dcf_check_value(c, v, mv);
      }
      break;
    case DCF_T_MAP:
      if (v->kind != DCF_TABLE) { dcf_mismatch(c, v, r); return; }
      amount.magnitude = v->count;
      dcf_limits(c, v, r, &amount, "the member count");
      for (const dcf_value *m = v->first; m; m = m->next) {
        dcf_push(c, m->key, m->key_length, 0, 0);
        if (r->key_rule) {
          dcf_value kv = {0};
          kv.kind = DCF_STRING;
          kv.text = m->key;
          kv.length = m->key_length;
          kv.line = m->key_line;
          kv.column = m->key_column;
          dcf_check_value(c, &kv, r->key_rule);
        }
        if (r->value) dcf_check_value(c, m, r->value);
        dcf_pop(c);
      }
      break;
    default:
      if (v->kind != DCF_INTEGER) { dcf_mismatch(c, v, r); return; }
      if (!dcf_fits(v, r->type)) {
        dcf_complain(c, v->line, v->column, "%s is out of range for %s", v->text, dcf_type_names[r->type]);
        return;
      }
      dcf_limits(c, v, r, v, "the value");
      break;
  }
  if (r->one_of) {
    for (const dcf_value *choice = r->one_of->first; choice; choice = choice->next)
      if (dcf_same(v, choice)) return;
    char allowed[200];
    size_t used = 0;
    allowed[0] = 0;
    for (const dcf_value *choice = r->one_of->first; choice && used < sizeof(allowed); choice = choice->next) {
      const char *text = choice->kind == DCF_BOOL ? (choice->boolean ? "true" : "false") : choice->text;
      int n = snprintf(allowed + used, sizeof(allowed) - used, choice->kind == DCF_STRING ? "%s\"%s\"" : "%s%s",
                       used ? ", " : "", text);
      if (n < 0) break;
      used += (size_t)n;
    }
    dcf_complain(c, v->line, v->column, "expected one of %s", allowed);
  }
}

static void dcf_check_value(dcf_checker *c, const dcf_value *v, const dcf_rule *r) {
  if (c->check_depth > DCF_MAX_DEPTH) {
    dcf_complain(c, v->line, v->column, "nesting is too deep");
    return;
  }
  c->check_depth++;
  dcf_check_value_inner(c, v, r);
  c->check_depth--;
}

/* ------------------------------------------------------------ type lines */

typedef struct dcf_schema_import_cache {
  const char *resolved_path;
  dcf_rule root;
  dcf_alias *aliases;
  struct dcf_schema_import_cache *next;
} dcf_schema_import_cache;

typedef struct {
  dcf_schema_loader_fn loader;
  void *user;
  const char *stack[DCF_MAX_DEPTH];
  unsigned depth;
  dcf_schema_import_cache *cache;
} dcf_import_ctx;

typedef struct {
  dcf_parser *p;
  dcf_checker *c;
  dcf_alias_list aliases;
  dcf_import_ctx *imp;
  const char *current_path;
} dcf_schema_reader;

/* Where the /// lines directly above a member are. This SDK does not keep
   their text. */
typedef struct {
  unsigned line, column, last_line;
  int present;
} dcf_doc;

static void dcf_misplaced_doc(dcf_parser *p, const dcf_doc *doc) {
  dcf_fail_at(p, doc->line, doc->column, "a /// doc must be directly above a member");
}

static void dcf_schema_space(dcf_parser *p) {
  while (dcf_peek(p) == ' ' || dcf_peek(p) == '\t') p->at++;
  if (dcf_peek(p) == '/' && dcf_peek_at(p, 1) == '/' && dcf_peek_at(p, 2) == '/')
    dcf_fail(p, "a /// doc goes on its own line, directly above a member");
  dcf_skip_space(p);
}

static void dcf_schema_blank(dcf_parser *p) {
  for (;;) {
    dcf_schema_space(p);
    if (!dcf_newline(p)) return;
  }
}

/* Spaces, comments and line endings up to the next token, collecting the ///
   lines directly above it. */
static void dcf_docs(dcf_parser *p, dcf_doc *doc) {
  memset(doc, 0, sizeof(*doc));
  for (;;) {
    while (dcf_peek(p) == ' ' || dcf_peek(p) == '\t') p->at++;
    if (dcf_peek(p) == '/' && dcf_peek_at(p, 1) == '/') {
      int is_doc = dcf_peek_at(p, 2) == '/';
      if (doc->present && (!is_doc || p->line != doc->last_line + 1)) dcf_misplaced_doc(p, doc);
      if (is_doc) {
        for (size_t i = p->line_start; i < p->at; i++)
          if (p->source[i] != ' ' && p->source[i] != '\t')
            dcf_fail(p, "a /// doc goes on its own line, directly above a member");
        if (!doc->present) {
          doc->present = 1;
          doc->line = p->line;
          doc->column = dcf_column_at(p, p->at);
        }
        p->at += 3;
        while (!dcf_ended(p) && dcf_peek(p) != '\n' && dcf_peek(p) != '\r') {
          if (dcf_control(dcf_peek(p))) dcf_fail(p, "control character in a comment");
          p->at++;
        }
        doc->last_line = p->line;
      } else {
        dcf_skip_space(p);
      }
    }
    if (!dcf_newline(p)) break;
  }
  if (doc->present && p->line != doc->last_line + 1) dcf_misplaced_doc(p, doc);
}

static dcf_rule *dcf_type_members(dcf_schema_reader *r, unsigned char closing, dcf_rule **rest_out, dcf_rule_index **index_out);
static dcf_status dcf_parse_schema_into(dcf_document *document, const char *text, size_t length, const char *current_path,
                                        dcf_import_ctx *imp, unsigned initial_depth, dcf_rule *out_root, dcf_alias **out_aliases,
                                        dcf_problem *problem);

static int dcf_same_alias_origin(const dcf_alias *a, const dcf_alias *b) {
  return a->source_path && b->source_path && a->source_path[0] != 0 &&
         strcmp(a->source_path, b->source_path) == 0 && a->line == b->line;
}

static int dcf_is_schema_kw_start(const dcf_parser *p, const char *kw, size_t kw_len) {
  if (p->at + kw_len + 1 > p->length || memcmp(p->source + p->at, kw, kw_len) != 0) return 0;
  size_t pos = p->at + kw_len;
  if (p->source[pos] != ' ' && p->source[pos] != '\t') return 0;
  while (pos < p->length && (p->source[pos] == ' ' || p->source[pos] == '\t')) pos++;
  if (pos >= p->length) return 0;
  unsigned char ch = (unsigned char)p->source[pos];
  if (ch == ':' || ch == '?' || ch == '=' || ch == '{' || ch == '\n' || ch == '\r' || ch == ',' || ch == '}') return 0;
  if (ch == '/' && pos + 1 < p->length && p->source[pos + 1] == '/') return 0;
  return 1;
}

static int dcf_is_use_start(const dcf_parser *p) { return dcf_is_schema_kw_start(p, "use", 3); }
static int dcf_is_extend_start(const dcf_parser *p) { return dcf_is_schema_kw_start(p, "extend", 6); }

static const char *dcf_parse_use_path(dcf_parser *p, size_t *out_len) {
  if (dcf_peek(p) == '"') {
    const char *path = dcf_quoted(p, out_len);
    if (*out_len == 0) dcf_fail(p, "expected a schema path after \"use\"");
    return path;
  }
  if (dcf_word_start(p)) {
    size_t start = p->at;
    size_t n = dcf_word(p, '|');
    *out_len = n;
    return dcf_copy_text(p, p->source + start, n);
  }
  dcf_fail(p, "expected a schema path after \"use\"");
  return NULL;
}

static void dcf_load_imported_schema(dcf_schema_reader *reader, unsigned use_line, unsigned use_col,
                                     const char *import_path, dcf_rule *out_root, dcf_alias **out_aliases) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  dcf_import_ctx *imp = reader->imp;
  if (!imp || !imp->loader) {
    dcf_complain(c, use_line, use_col, "schema imports (use) require a schema loader");
  }
  char *loaded_resolved = NULL;
  char *loaded_text = NULL;
  size_t loaded_len = 0;
  char err_buf[200];
  err_buf[0] = 0;
  int ok = imp->loader(imp->user, reader->current_path ? reader->current_path : "", import_path,
                       &loaded_resolved, &loaded_text, &loaded_len, err_buf, sizeof(err_buf));
  if (!ok) {
    free(loaded_resolved);
    free(loaded_text);
    if (err_buf[0]) dcf_complain(c, use_line, use_col, "%s", err_buf);
    dcf_complain(c, use_line, use_col, "cannot read imported schema \"%s\"", import_path);
  }
  const char *resolved_str = (loaded_resolved && loaded_resolved[0]) ? loaded_resolved : import_path;
  for (unsigned i = 0; i < imp->depth; i++) {
    if (strcmp(imp->stack[i], resolved_str) == 0) {
      free(loaded_resolved);
      free(loaded_text);
      dcf_complain(c, use_line, use_col, "circular schema import \"%s\"", import_path);
    }
  }
  for (const dcf_schema_import_cache *cached = imp->cache; cached; cached = cached->next) {
    if (strcmp(cached->resolved_path, resolved_str) == 0) {
      free(loaded_resolved);
      free(loaded_text);
      *out_root = cached->root;
      *out_aliases = cached->aliases;
      if ((size_t)p->depth + (size_t)out_root->resolved_depth > DCF_MAX_DEPTH) {
        dcf_complain(c, use_line, use_col, "nesting is too deep");
      }
      if (out_root->resolved_nodes > DCF_MAX_RULE_NODES) {
        dcf_complain(c, use_line, use_col, "schema type expansion is too large");
      }
      return;
    }
  }
  size_t rlen = strlen(resolved_str);
  char *resolved_copy = (char *)dcf_alloc(p->document, rlen + 1);
  if (!resolved_copy) {
    free(loaded_resolved);
    free(loaded_text);
    p->status = DCF_OUT_OF_MEMORY;
    if (p->problem) {
      p->problem->line = use_line;
      p->problem->column = use_col;
      p->problem->path[0] = 0;
      snprintf(p->problem->message, sizeof(p->problem->message), "out of memory");
    }
    longjmp(p->fail, 1);
  }
  memcpy(resolved_copy, resolved_str, rlen + 1);
  free(loaded_resolved);
  loaded_resolved = NULL;

  dcf_problem sub_prob;
  memset(&sub_prob, 0, sizeof(sub_prob));
  dcf_status sub_st = dcf_parse_schema_into(p->document, loaded_text ? loaded_text : "", loaded_len,
                                            resolved_copy, imp, p->depth, out_root, out_aliases, &sub_prob);
  free(loaded_text);
  loaded_text = NULL;
  if (sub_st != DCF_OK) {
    if (sub_st == DCF_OUT_OF_MEMORY) {
      p->status = DCF_OUT_OF_MEMORY;
      if (p->problem) *p->problem = sub_prob;
      longjmp(p->fail, 1);
    }
    if (sub_prob.path[0]) {
      dcf_complain(c, use_line, use_col, "in imported schema \"%s\": %u:%u: %s: %s",
                   import_path, sub_prob.line, sub_prob.column, sub_prob.path, sub_prob.message);
    } else {
      dcf_complain(c, use_line, use_col, "in imported schema \"%s\": %u:%u: %s",
                   import_path, sub_prob.line, sub_prob.column, sub_prob.message);
    }
  }
  if ((size_t)p->depth + (size_t)out_root->resolved_depth > DCF_MAX_DEPTH) {
    dcf_complain(c, use_line, use_col, "nesting is too deep");
  }
  if (out_root->resolved_nodes > DCF_MAX_RULE_NODES) {
    dcf_complain(c, use_line, use_col, "schema type expansion is too large");
  }
  dcf_schema_import_cache *entry = (dcf_schema_import_cache *)dcf_need(p, sizeof(dcf_schema_import_cache));
  entry->resolved_path = resolved_copy;
  entry->root = *out_root;
  entry->aliases = *out_aliases;
  entry->next = imp->cache;
  imp->cache = entry;
}

static int dcf_builtin_type(const char *name, size_t n, dcf_type *out) {
  static const struct { const char *name; dcf_type type; } builtins[] = {
    {"string", DCF_T_STRING}, {"bool", DCF_T_BOOL}, {"int", DCF_T_I64}, {"i64", DCF_T_I64}, {"isize", DCF_T_I64},
    {"i8", DCF_T_I8}, {"i16", DCF_T_I16}, {"i32", DCF_T_I32}, {"u8", DCF_T_U8}, {"u16", DCF_T_U16},
    {"u32", DCF_T_U32}, {"u64", DCF_T_U64}, {"usize", DCF_T_U64}, {"float", DCF_T_F64}, {"f64", DCF_T_F64},
    {"f32", DCF_T_F32}, {"duration", DCF_T_DURATION}, {"size", DCF_T_SIZE}, {"any", DCF_T_ANY}};
  for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++)
    if (strlen(builtins[i].name) == n && memcmp(builtins[i].name, name, n) == 0) {
      if (out) *out = builtins[i].type;
      return 1;
    }
  return 0;
}

static void dcf_validate(dcf_checker *c, dcf_rule *r) {
  if (r->min && r->max && dcf_compare(r->min, r->max) > 0)
    dcf_complain(c, r->min->line, r->min->column, "min is greater than max");
  if (r->one_of) {
    const dcf_value *choices = r->one_of;
    r->one_of = NULL;
    for (const dcf_value *item = choices->first; item; item = item->next) dcf_check_value(c, item, r);
    r->one_of = choices;
  }
  if (r->def) dcf_check_value(c, r->def, r);
}

static void dcf_parse_limit(dcf_schema_reader *reader, dcf_rule *r, int is_min, unsigned word_line, unsigned word_column) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  const char *label = is_min ? "min" : "max";
  if (is_min ? r->min != NULL : r->max != NULL) dcf_fail_at(p, word_line, word_column, "%s appears twice", label);
  dcf_schema_space(p);
  if (dcf_peek(p) != '-' && !dcf_digit(dcf_peek(p))) {
    if (r->type == DCF_T_DURATION) dcf_fail(p, "%s takes a duration", label);
    if (r->type == DCF_T_SIZE) dcf_fail(p, "%s takes a size", label);
    dcf_fail(p, "%s takes a number", label);
  }
  dcf_value *limit = dcf_number(p);
  if (r->type == DCF_T_BOOL || r->type == DCF_T_TABLE || r->type == DCF_T_UNION || r->type == DCF_T_ANY)
    dcf_complain(c, word_line, word_column, "%s does not apply to %s", label, dcf_type_names[r->type]);
  if (r->type == DCF_T_DURATION) {
    if (limit->kind != DCF_DURATION) dcf_complain(c, limit->line, limit->column, "%s on a duration takes a duration literal", label);
  } else if (r->type == DCF_T_SIZE) {
    if (limit->kind != DCF_SIZE) dcf_complain(c, limit->line, limit->column, "%s on a size takes a size literal", label);
  } else if (r->type == DCF_T_STRING || r->type == DCF_T_LIST || r->type == DCF_T_MAP) {
    if (limit->kind != DCF_INTEGER || limit->negative)
      dcf_complain(c, limit->line, limit->column, "%s on %s takes a non-negative integer", label, dcf_type_names[r->type]);
  } else if (r->type == DCF_T_F32 || r->type == DCF_T_F64) {
    if (limit->kind != DCF_INTEGER && limit->kind != DCF_FLOAT)
      dcf_complain(c, limit->line, limit->column, "%s on %s takes a number", label, dcf_type_names[r->type]);
  } else {
    if (limit->kind != DCF_INTEGER)
      dcf_complain(c, limit->line, limit->column, "%s on %s takes an integer", label, dcf_type_names[r->type]);
    else if (!dcf_fits(limit, r->type))
      dcf_complain(c, limit->line, limit->column, "%s %s is out of range for %s", label, limit->text, dcf_type_names[r->type]);
  }
  if (is_min) r->min = limit; else r->max = limit;
}

static void dcf_parse_format(dcf_schema_reader *reader, dcf_rule *r, unsigned word_line, unsigned word_column) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  if (r->fmt != DCF_FMT_NONE) dcf_fail_at(p, word_line, word_column, "format appears twice");
  dcf_schema_space(p);
  unsigned arg_line = p->line, arg_column = dcf_column_at(p, p->at);
  if (!dcf_key_start(dcf_peek(p))) dcf_fail(p, "format takes a format name");
  size_t start = p->at;
  while (dcf_key_byte(dcf_peek(p))) p->at++;
  const char *name = p->source + start;
  size_t n = p->at - start;
  if (r->type != DCF_T_STRING) dcf_complain(c, word_line, word_column, "format only applies to string");
  dcf_format fmt = dcf_format_named(name, n);
  if (fmt == DCF_FMT_NONE)
    dcf_complain(c, arg_line, arg_column, "unknown format \"%.*s\"", (int)(n > 64 ? 64 : n), name);
  r->fmt = fmt;
}

static dcf_rule *dcf_parse_type(dcf_schema_reader *reader);

/* Inside map ( KEY_TYPE [min/max/format] ) { ... } */
static dcf_rule *dcf_parse_map_key(dcf_schema_reader *reader) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  p->at++; /* consume '(' */
  dcf_enter(p);
  dcf_schema_blank(p);
  dcf_rule *key_rule = dcf_parse_type(reader);
  if (key_rule->type != DCF_T_STRING)
    dcf_complain(c, key_rule->line, key_rule->column, "a map key type must be string");
  for (;;) {
    dcf_schema_blank(p);
    if (dcf_peek(p) == ')') break;
    if (dcf_peek(p) == '=') dcf_complain(c, p->line, dcf_column_at(p, p->at), "a map key cannot have a default");
    if (dcf_peek(p) == '?') dcf_complain(c, p->line, dcf_column_at(p, p->at), "a map key cannot be optional");
    if (!dcf_key_start(dcf_peek(p))) break;
    unsigned word_line = p->line, word_column = dcf_column_at(p, p->at);
    size_t start = p->at;
    while (dcf_key_byte(dcf_peek(p))) p->at++;
    const char *name = p->source + start;
    size_t n = p->at - start;
    if (n == 8 && memcmp(name, "required", 8) == 0) {
      dcf_complain(c, word_line, word_column, "a map key cannot be required");
    } else if (n == 3 && (memcmp(name, "min", 3) == 0 || memcmp(name, "max", 3) == 0)) {
      dcf_parse_limit(reader, key_rule, name[1] == 'i', word_line, word_column);
    } else if (n == 6 && memcmp(name, "format", 6) == 0) {
      dcf_parse_format(reader, key_rule, word_line, word_column);
    } else {
      dcf_fail_at(p, word_line, word_column, "unknown modifier \"%.*s\": expected min, max, or format",
                  (int)(n > 64 ? 64 : n), name);
    }
  }
  if (dcf_peek(p) != ')') dcf_fail(p, "expected \")\" after the map's key type");
  p->at++;
  p->depth--;
  dcf_validate(c, key_rule);
  return key_rule;
}

/* Inside [...] (list) or map { ... } (map): a type and optional min/max/format limits. */
static dcf_rule *dcf_parse_container(dcf_schema_reader *reader, int is_map) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  const char *what = is_map ? "a map value" : "a list item";
  const char *after = is_map ? "the map's value type" : "the list's item type";
  unsigned char close = is_map ? '}' : ']';
  if (is_map && dcf_peek(p) != '{') {
    if (dcf_peek(p) == '[')
      dcf_fail(p, "expected \"{\" after \"map\": DCF 0.3 uses map { TYPE } (dcf migrate-schema converts 0.2 schemas)");
    dcf_fail(p, "expected \"{\" after \"map\"");
  }
  p->at++;
  dcf_enter(p);
  dcf_schema_blank(p);
  dcf_rule *inner = dcf_parse_type(reader);
  for (;;) {
    dcf_schema_blank(p);
    if (dcf_peek(p) == close) break;
    if (dcf_peek(p) == '=') dcf_complain(c, p->line, dcf_column_at(p, p->at), "%s cannot have a default", what);
    if (dcf_peek(p) == '?') dcf_complain(c, p->line, dcf_column_at(p, p->at), "%s cannot be optional", what);
    if (!dcf_key_start(dcf_peek(p))) break;
    unsigned word_line = p->line, word_column = dcf_column_at(p, p->at);
    size_t start = p->at;
    while (dcf_key_byte(dcf_peek(p))) p->at++;
    const char *name = p->source + start;
    size_t n = p->at - start;
    if (n == 8 && memcmp(name, "required", 8) == 0) {
      dcf_complain(c, word_line, word_column, "%s cannot be required", what);
    } else if (n == 3 && (memcmp(name, "min", 3) == 0 || memcmp(name, "max", 3) == 0)) {
      dcf_parse_limit(reader, inner, name[1] == 'i', word_line, word_column);
    } else if (n == 6 && memcmp(name, "format", 6) == 0) {
      dcf_parse_format(reader, inner, word_line, word_column);
    } else {
      dcf_fail_at(p, word_line, word_column, "unknown modifier \"%.*s\": expected min, max, or format",
                  (int)(n > 64 ? 64 : n), name);
    }
  }
  if (dcf_peek(p) != close) dcf_fail(p, is_map ? "expected \"}\" after %s" : "expected \"]\" after %s", after);
  p->at++;
  p->depth--;
  dcf_validate(c, inner);
  return inner;
}

static size_t dcf_add_nodes_capped(size_t a, size_t b) {
  if (a > DCF_MAX_RULE_NODES || b > DCF_MAX_RULE_NODES) return DCF_MAX_RULE_NODES + 1;
  size_t sum = a + b;
  return sum > DCF_MAX_RULE_NODES ? DCF_MAX_RULE_NODES + 1 : sum;
}

static size_t dcf_rule_nodes(const dcf_rule *r) {
  return (!r || r->resolved_nodes == 0) ? 1 : r->resolved_nodes;
}

static void dcf_compute_rule_metrics(dcf_rule *r) {
  if (!r) return;
  unsigned d = 0;
  size_t n = 1;
  switch (r->type) {
    case DCF_T_LIST:
      if (r->item) {
        d = 1 + r->item->resolved_depth;
        n = dcf_add_nodes_capped(1, dcf_rule_nodes(r->item));
      } else {
        d = 1;
      }
      break;
    case DCF_T_MAP:
      if (r->value) {
        d = r->value->resolved_depth;
        n = dcf_add_nodes_capped(n, dcf_rule_nodes(r->value));
      }
      if (r->key_rule) {
        if (r->key_rule->resolved_depth > d) d = r->key_rule->resolved_depth;
        n = dcf_add_nodes_capped(n, dcf_rule_nodes(r->key_rule));
      }
      d += 1;
      break;
    case DCF_T_TABLE:
      for (const dcf_rule *f = r->fields; f; f = f->next) {
        if (f->resolved_depth > d) d = f->resolved_depth;
        n = dcf_add_nodes_capped(n, dcf_rule_nodes(f));
      }
      if (r->rest) {
        if (r->rest->resolved_depth > d) d = r->rest->resolved_depth;
        n = dcf_add_nodes_capped(n, dcf_rule_nodes(r->rest));
      }
      d += 1;
      break;
    case DCF_T_UNION:
      for (const dcf_rule *v = r->variants; v; v = v->next) {
        if (v->resolved_depth > d) d = v->resolved_depth;
        n = dcf_add_nodes_capped(n, dcf_rule_nodes(v));
      }
      break;
    default:
      d = 0;
      n = 1;
      break;
  }
  r->resolved_depth = d;
  r->resolved_nodes = n;
}

static void dcf_check_rule_limits(dcf_parser *p, dcf_checker *c, const dcf_rule *r) {
  if ((size_t)p->depth + (size_t)r->resolved_depth > DCF_MAX_DEPTH)
    dcf_complain(c, r->line, r->column, "nesting is too deep");
  if (dcf_rule_nodes(r) > DCF_MAX_RULE_NODES)
    dcf_complain(c, r->line, r->column, "schema type expansion is too large");
}

static void dcf_check_no_refs(dcf_checker *c, const dcf_value *v, const char *what, unsigned depth) {
  if (!v) return;
  if (depth > DCF_MAX_DEPTH) {
    dcf_complain(c, v->line, v->column, "nesting is too deep");
    return;
  }
  if (v->is_ref || v->is_interp) {
    dcf_complain(c, v->line, v->column, "references cannot be used in %s", what);
    return;
  }
  if (v->kind == DCF_TABLE || v->kind == DCF_LIST) {
    for (const dcf_value *child = v->first; child; child = child->next)
      dcf_check_no_refs(c, child, what, depth + 1);
  }
}

static void dcf_copy_alias_into_rule(dcf_schema_reader *reader, dcf_rule *r, const dcf_alias *alias) {
  r->type = alias->rule->type;
  r->fmt = alias->rule->fmt;
  r->min = alias->rule->min;
  r->max = alias->rule->max;
  r->one_of = alias->rule->one_of;
  r->fields = alias->rule->fields;
  r->item = alias->rule->item;
  r->value = alias->rule->value;
  r->key_rule = alias->rule->key_rule;
  r->rest = alias->rule->rest;
  r->variants = alias->rule->variants;
  r->tag_key = alias->rule->tag_key;
  r->tag_key_length = alias->rule->tag_key_length;
  r->index = alias->rule->index;
  r->resolved_depth = alias->rule->resolved_depth;
  r->resolved_nodes = dcf_rule_nodes(alias->rule);
  dcf_check_rule_limits(reader->p, reader->c, r);
}

static size_t dcf_skip_space_pos(const char *src, size_t len, size_t pos) {
  while (pos < len && (src[pos] == ' ' || src[pos] == '\t')) pos++;
  return pos;
}

static size_t dcf_skip_blank_pos(const char *src, size_t len, size_t pos) {
  while (pos < len) {
    if (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\n' || src[pos] == '\r') {
      pos++;
    } else if (src[pos] == '/' && pos + 1 < len && src[pos + 1] == '/') {
      pos += 2;
      while (pos < len && src[pos] != '\n' && src[pos] != '\r') pos++;
    } else {
      break;
    }
  }
  return pos;
}

static int dcf_peek_pipe_after_modifiers(const char *src, size_t len, size_t pos, int *saw_mod) {
  *saw_mod = 0;
  size_t p = pos;
  for (;;) {
    p = dcf_skip_space_pos(src, len, p);
    if (p >= len) return 0;
    if (src[p] == '|') return 1;
    if (!dcf_key_start((unsigned char)src[p])) return 0;
    size_t wstart = p;
    while (p < len && dcf_key_byte((unsigned char)src[p])) p++;
    size_t wn = p - wstart;
    if (!((wn == 3 && (memcmp(src + wstart, "min", 3) == 0 || memcmp(src + wstart, "max", 3) == 0)) ||
          (wn == 6 && memcmp(src + wstart, "format", 6) == 0)))
      return 0;
    p = dcf_skip_space_pos(src, len, p);
    if (p >= len) return 0;
    size_t arg_start = p;
    while (p < len && src[p] != ' ' && src[p] != '\t' && src[p] != '\n' && src[p] != '\r' &&
           src[p] != '|' && src[p] != ',' && src[p] != '}' && src[p] != ']' && src[p] != ')')
      p++;
    if (p == arg_start) return 0;
    *saw_mod = 1;
  }
}

static int dcf_union_tail_has_type_arm(const char *src, size_t len, size_t pos, const dcf_alias_list *aliases) {
  size_t p = pos;
  while (p < len && src[p] == '|') {
    p++;
    p = dcf_skip_blank_pos(src, len, p);
    if (p >= len) return 0;
    unsigned char ch = (unsigned char)src[p];
    if (ch == '{' || ch == '[') return 1;
    if (!dcf_key_start(ch)) return 0;
    size_t wstart = p;
    while (p < len && dcf_key_byte((unsigned char)src[p])) p++;
    size_t wn = p - wstart;
    const char *w = src + wstart;
    size_t p_after = dcf_skip_space_pos(src, len, p);
    if (wn == 3 && memcmp(w, "map", 3) == 0 && p_after < len && (src[p_after] == '{' || src[p_after] == '('))
      return 1;
    if (wn == 3 && memcmp(w, "use", 3) == 0 && p_after < len &&
        (src[p_after] == '"' || (src[p_after] != '|' && src[p_after] != ',' && src[p_after] != '\n' &&
                                 src[p_after] != '\r' && src[p_after] != '}' && src[p_after] != ']')))
      return 1;
    if (dcf_alias_list_find(aliases, w, wn)) return 1;
    dcf_type tmp;
    if (!dcf_builtin_type(w, wn, &tmp)) return 0;
    p = p_after;
    if (p < len && dcf_key_start((unsigned char)src[p])) {
      size_t mstart = p;
      while (p < len && dcf_key_byte((unsigned char)src[p])) p++;
      size_t mn = p - mstart;
      if ((mn == 3 && (memcmp(src + mstart, "min", 3) == 0 || memcmp(src + mstart, "max", 3) == 0)) ||
          (mn == 6 && memcmp(src + mstart, "format", 6) == 0))
        return 1;
      return 0;
    }
    if (p >= len || src[p] != '|') break;
  }
  return 0;
}

static void dcf_parse_inline_modifiers(dcf_schema_reader *reader, dcf_rule *r) {
  dcf_parser *p = reader->p;
  for (;;) {
    dcf_schema_space(p);
    if (!dcf_key_start(dcf_peek(p))) break;
    size_t save = p->at;
    unsigned wline = p->line, wcol = dcf_column_at(p, p->at);
    while (dcf_key_byte(dcf_peek(p))) p->at++;
    const char *mname = p->source + save;
    size_t mn = p->at - save;
    if (mn == 3 && (memcmp(mname, "min", 3) == 0 || memcmp(mname, "max", 3) == 0)) {
      dcf_parse_limit(reader, r, mname[1] == 'i', wline, wcol);
    } else if (mn == 6 && memcmp(mname, "format", 6) == 0) {
      dcf_parse_format(reader, r, wline, wcol);
    } else {
      p->at = save;
      break;
    }
  }
}

static dcf_rule *dcf_parse_single_union_variant(dcf_schema_reader *reader) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  dcf_rule *v = (dcf_rule *)dcf_need(p, sizeof(dcf_rule));
  v->line = p->line;
  v->column = dcf_column_at(p, p->at);
  unsigned char ch = dcf_peek(p);
  if (ch == '{') {
    p->at++;
    dcf_enter(p);
    v->type = DCF_T_TABLE;
    v->fields = dcf_type_members(reader, '}', &v->rest, &v->index);
    p->depth--;
    dcf_compute_rule_metrics(v);
    dcf_check_rule_limits(p, c, v);
    return v;
  }
  if (ch == '[') {
    v->type = DCF_T_LIST;
    v->item = dcf_parse_container(reader, 0);
    dcf_parse_inline_modifiers(reader, v);
    dcf_validate(c, v);
    dcf_compute_rule_metrics(v);
    dcf_check_rule_limits(p, c, v);
    return v;
  }
  if (p->at + 4 <= p->length && (memcmp(p->source + p->at, "map{", 4) == 0 || memcmp(p->source + p->at, "map(", 4) == 0)) {
    p->at += 3;
    v->type = DCF_T_MAP;
    if (dcf_peek(p) == '(') {
      v->key_rule = dcf_parse_map_key(reader);
      dcf_schema_space(p);
    }
    v->value = dcf_parse_container(reader, 1);
    dcf_parse_inline_modifiers(reader, v);
    dcf_validate(c, v);
    dcf_compute_rule_metrics(v);
    dcf_check_rule_limits(p, c, v);
    return v;
  }
  if (dcf_word_start(p)) {
    size_t start = p->at;
    size_t n = dcf_word(p, '|');
    const char *name = p->source + start;
    if (n == 3 && memcmp(name, "use", 3) == 0) {
      dcf_schema_space(p);
      if (dcf_peek(p) == '"' || dcf_word_start(p)) {
        size_t plen = 0;
        const char *ipath = dcf_parse_use_path(p, &plen);
        dcf_rule sub_root;
        dcf_alias *sub_aliases = NULL;
        dcf_load_imported_schema(reader, v->line, v->column, ipath, &sub_root, &sub_aliases);
        v->type = DCF_T_TABLE;
        v->fields = sub_root.fields;
        v->rest = sub_root.rest;
        v->index = sub_root.index;
        dcf_compute_rule_metrics(v);
        dcf_check_rule_limits(p, c, v);
        return v;
      }
    }
    if (n == 3 && memcmp(name, "map", 3) == 0) {
      dcf_schema_space(p);
      v->type = DCF_T_MAP;
      if (dcf_peek(p) == '(') {
        v->key_rule = dcf_parse_map_key(reader);
        dcf_schema_space(p);
      }
      v->value = dcf_parse_container(reader, 1);
      dcf_parse_inline_modifiers(reader, v);
      dcf_validate(c, v);
      dcf_compute_rule_metrics(v);
      dcf_check_rule_limits(p, c, v);
      return v;
    }
    if (dcf_builtin_type(name, n, &v->type)) {
      dcf_parse_inline_modifiers(reader, v);
      dcf_validate(c, v);
      return v;
    }
    const dcf_alias *alias = dcf_alias_list_find(&reader->aliases, name, n);
    if (alias) {
      dcf_copy_alias_into_rule(reader, v, alias);
      return v;
    }
  }
  dcf_complain(c, v->line, v->column, "each variant of a type union must be a valid type or table schema");
  return v;
}

static void dcf_append_union_variant(dcf_parser *p, dcf_rule **head, dcf_rule **tail, dcf_rule *v) {
  if (v->type == DCF_T_UNION && v->variants) {
    for (dcf_rule *sub = v->variants; sub; sub = sub->next) {
      dcf_rule *copy = (dcf_rule *)dcf_need(p, sizeof(dcf_rule));
      *copy = *sub;
      copy->next = NULL;
      if (*tail) (*tail)->next = copy; else *head = copy;
      *tail = copy;
    }
    return;
  }
  v->next = NULL;
  if (*tail) (*tail)->next = v; else *head = v;
  *tail = v;
}

static void dcf_finalize_union(dcf_checker *c, dcf_rule *u) {
  size_t table_count = 0;
  int has_map = 0;
  unsigned char seen[16];
  memset(seen, 0, sizeof(seen));
  for (const dcf_rule *v = u->variants; v; v = v->next) {
    if (v->type == DCF_T_TABLE) {
      table_count++;
    } else if (v->type == DCF_T_MAP) {
      if (has_map) {
        dcf_complain(c, v->line, v->column, "union has duplicate map variant");
        return;
      }
      has_map = 1;
    } else {
      unsigned char b = dcf_variant_kind_bucket(v->type);
      if (seen[b]) {
        dcf_complain(c, v->line, v->column, "union has duplicate variant for type \"%s\"", dcf_type_names[v->type]);
        return;
      }
      seen[b] = 1;
    }
  }
  if (has_map && table_count > 0) {
    dcf_complain(c, u->line, u->column, "a union cannot combine map and table variants");
    return;
  }
  if (table_count <= 1) {
    u->tag_key = NULL;
    u->tag_key_length = 0;
    return;
  }
  const dcf_rule *seeds[2] = {NULL, NULL};
  for (const dcf_rule *v = u->variants; v; v = v->next) {
    if (v->type == DCF_T_TABLE) {
      if (!seeds[0]) seeds[0] = v;
      else { seeds[1] = v; break; }
    }
  }
  for (int si = 0; si < 2; si++) {
    const dcf_rule *seed = seeds[si];
    if (!seed) continue;
    for (const dcf_rule *cand = seed->fields; cand; cand = cand->next) {
      if (!cand->required || !cand->one_of || !cand->one_of->first) continue;
      dcf_kind tag_kind = cand->one_of->first->kind;
      int ok = 1;
      size_t tagged_count = 0;
      size_t fallback_count = 0;
      for (const dcf_rule *v = u->variants; v && ok; v = v->next) {
        if (v->type != DCF_T_TABLE) continue;
        const dcf_rule *vf = dcf_find_rule(v, cand->name, cand->name_length);
        if (!vf || !vf->required) { ok = 0; break; }
        if (vf->one_of && vf->one_of->first) {
          if (vf->one_of->first->kind != tag_kind) { ok = 0; break; }
          for (const dcf_rule *prev = u->variants; prev != v && ok; prev = prev->next) {
            if (prev->type != DCF_T_TABLE) continue;
            const dcf_rule *pf = dcf_find_rule(prev, cand->name, cand->name_length);
            if (!pf || !pf->one_of) continue;
            for (const dcf_value *a = pf->one_of->first; a && ok; a = a->next)
              for (const dcf_value *b = vf->one_of->first; b && ok; b = b->next)
                if (dcf_same(a, b)) ok = 0;
          }
          tagged_count++;
        } else {
          if (vf->one_of || vf->type == DCF_T_ANY || !dcf_value_matches_variant_kind(tag_kind, vf->type)) {
            ok = 0;
            break;
          }
          fallback_count++;
          if (fallback_count > 1) { ok = 0; break; }
        }
      }
      if (ok && tagged_count >= 1) {
        u->tag_key = cand->name;
        u->tag_key_length = cand->name_length;
        return;
      }
    }
  }
  dcf_complain(c, u->line, u->column,
               "a table union needs a shared required choice field with distinct values across variants");
}

static dcf_rule *dcf_finish_type_union(dcf_schema_reader *reader, dcf_rule *first_variant) {
  dcf_parser *p = reader->p;
  dcf_rule *u = (dcf_rule *)dcf_need(p, sizeof(dcf_rule));
  u->type = DCF_T_UNION;
  u->line = first_variant->line;
  u->column = first_variant->column;
  dcf_rule *head = NULL, *tail = NULL;
  dcf_append_union_variant(p, &head, &tail, first_variant);
  while (dcf_peek(p) == '|') {
    p->at++;
    dcf_schema_blank(p);
    dcf_rule *v = dcf_parse_single_union_variant(reader);
    dcf_append_union_variant(p, &head, &tail, v);
    dcf_schema_space(p);
  }
  u->variants = head;
  dcf_finalize_union(reader->c, u);
  dcf_compute_rule_metrics(u);
  dcf_check_rule_limits(p, reader->c, u);
  return u;
}

/* TYPE: a scalar or alias name, use PATH, { members }, [TYPE limits],
   map [(KEY)] { TYPE limits }, a general type union T1 | T2, or a choice v1 | v2. */
static dcf_rule *dcf_parse_type(dcf_schema_reader *reader) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  dcf_rule *r = (dcf_rule *)dcf_need(p, sizeof(dcf_rule));
  r->line = p->line;
  r->column = dcf_column_at(p, p->at);
  unsigned char ch = dcf_peek(p);
  if (ch == '{') {
    p->at++;
    dcf_enter(p);
    r->type = DCF_T_TABLE;
    r->fields = dcf_type_members(reader, '}', &r->rest, &r->index);
    p->depth--;
    dcf_compute_rule_metrics(r);
    dcf_check_rule_limits(p, c, r);
    dcf_schema_space(p);
    if (dcf_peek(p) == '|') return dcf_finish_type_union(reader, r);
    return r;
  }
  if (ch == '[') {
    r->type = DCF_T_LIST;
    r->item = dcf_parse_container(reader, 0);
    dcf_compute_rule_metrics(r);
    dcf_check_rule_limits(p, c, r);
    int saw_mod = 0;
    if (dcf_peek_pipe_after_modifiers(p->source, p->length, p->at, &saw_mod)) {
      if (saw_mod) {
        dcf_parse_inline_modifiers(reader, r);
        dcf_validate(c, r);
      }
      dcf_schema_space(p);
      return dcf_finish_type_union(reader, r);
    }
    return r;
  }
  if (p->at + 4 <= p->length && (memcmp(p->source + p->at, "map{", 4) == 0 || memcmp(p->source + p->at, "map(", 4) == 0)) {
    p->at += 3;
    r->type = DCF_T_MAP;
    if (dcf_peek(p) == '(') {
      r->key_rule = dcf_parse_map_key(reader);
      dcf_schema_space(p);
    }
    r->value = dcf_parse_container(reader, 1);
    dcf_compute_rule_metrics(r);
    dcf_check_rule_limits(p, c, r);
    int saw_mod = 0;
    if (dcf_peek_pipe_after_modifiers(p->source, p->length, p->at, &saw_mod)) {
      if (saw_mod) {
        dcf_parse_inline_modifiers(reader, r);
        dcf_validate(c, r);
      }
      dcf_schema_space(p);
      return dcf_finish_type_union(reader, r);
    }
    return r;
  }
  if (p->at + 4 <= p->length && memcmp(p->source + p->at, "map[", 4) == 0) {
    p->at += 3;
    dcf_fail(p, "expected \"{\" after \"map\": DCF 0.3 uses map { TYPE } (dcf migrate-schema converts 0.2 schemas)");
  }
  if (dcf_word_start(p)) {
    size_t start = p->at;
    size_t n = dcf_word(p, '|');
    const char *name = p->source + start;
    dcf_schema_space(p);
    if (dcf_peek(p) != '|') {
      if (n == 3 && memcmp(name, "use", 3) == 0 && (dcf_peek(p) == '"' || dcf_word_start(p))) {
        size_t plen = 0;
        const char *ipath = dcf_parse_use_path(p, &plen);
        dcf_rule sub_root;
        dcf_alias *sub_aliases = NULL;
        dcf_load_imported_schema(reader, r->line, r->column, ipath, &sub_root, &sub_aliases);
        r->type = DCF_T_TABLE;
        r->fields = sub_root.fields;
        r->rest = sub_root.rest;
        r->index = sub_root.index;
        dcf_compute_rule_metrics(r);
        dcf_check_rule_limits(p, c, r);
        dcf_schema_space(p);
        if (dcf_peek(p) == '|') return dcf_finish_type_union(reader, r);
        return r;
      }
      if (n == 3 && memcmp(name, "map", 3) == 0) {
        r->type = DCF_T_MAP;
        if (dcf_peek(p) == '(') {
          r->key_rule = dcf_parse_map_key(reader);
          dcf_schema_space(p);
        }
        r->value = dcf_parse_container(reader, 1);
        dcf_compute_rule_metrics(r);
        dcf_check_rule_limits(p, c, r);
        int saw_mod = 0;
        if (dcf_peek_pipe_after_modifiers(p->source, p->length, p->at, &saw_mod)) {
          if (saw_mod) {
            dcf_parse_inline_modifiers(reader, r);
            dcf_validate(c, r);
          }
          dcf_schema_space(p);
          return dcf_finish_type_union(reader, r);
        }
        return r;
      }
      if (dcf_builtin_type(name, n, &r->type)) {
        int saw_mod = 0;
        if (dcf_peek_pipe_after_modifiers(p->source, p->length, p->at, &saw_mod) && saw_mod) {
          dcf_parse_inline_modifiers(reader, r);
          dcf_validate(c, r);
          dcf_schema_space(p);
          return dcf_finish_type_union(reader, r);
        }
        return r;
      }
      const dcf_alias *alias = dcf_alias_list_find(&reader->aliases, name, n);
      if (alias) {
        dcf_copy_alias_into_rule(reader, r, alias);
        return r;
      }
      dcf_complain(c, r->line, r->column, "unknown type \"%.*s\"", (int)(n > 64 ? 64 : n), name);
    }
    const dcf_alias *type_alias = dcf_alias_list_find(&reader->aliases, name, n);
    if (type_alias) {
      dcf_copy_alias_into_rule(reader, r, type_alias);
      return dcf_finish_type_union(reader, r);
    }
    if (dcf_builtin_type(name, n, &r->type) &&
        dcf_union_tail_has_type_arm(p->source, p->length, p->at, &reader->aliases)) {
      return dcf_finish_type_union(reader, r);
    }
    p->at = start;
  } else if (ch != '"' && ch != '`' && ch != '-' && !dcf_digit(ch) && ch != '.') {
    dcf_fail(p, "expected a type");
  }
  dcf_value *choices = dcf_node(p, DCF_LIST);
  for (;;) {
    dcf_value *choice = dcf_scalar(p, '|');
    dcf_check_no_refs(c, choice, "a schema choice", 0);
    if (choices->first && choice->kind != choices->first->kind)
      dcf_complain(c, choice->line, choice->column,
                   "a choice's values must all be strings, all integers, all floats, all bools, all durations or all sizes");
    dcf_link(p->document, choices, choice);
    dcf_schema_space(p);
    if (dcf_peek(p) != '|') break;
    p->at++;
    dcf_schema_blank(p);
  }
  switch (choices->first->kind) {
    case DCF_INTEGER: r->type = DCF_T_I64; break;
    case DCF_FLOAT: r->type = DCF_T_F64; break;
    case DCF_BOOL: r->type = DCF_T_BOOL; break;
    case DCF_DURATION: r->type = DCF_T_DURATION; break;
    case DCF_SIZE: r->type = DCF_T_SIZE; break;
    default: r->type = DCF_T_STRING; break;
  }
  r->one_of = choices;
  return r;
}

static int dcf_is_type_alias_start(const dcf_parser *p) {
  if (p->at + 5 > p->length || memcmp(p->source + p->at, "type", 4) != 0) return 0;
  size_t pos = p->at + 4;
  if (p->source[pos] != ' ' && p->source[pos] != '\t') return 0;
  while (pos < p->length && (p->source[pos] == ' ' || p->source[pos] == '\t')) pos++;
  return pos < p->length && dcf_key_start((unsigned char)p->source[pos]);
}

static void dcf_parse_type_alias(dcf_schema_reader *reader) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  unsigned alias_line = p->line, alias_column = dcf_column_at(p, p->at);
  p->at += 4;
  dcf_schema_space(p);
  unsigned name_line = p->line, name_column = dcf_column_at(p, p->at);
  if (!dcf_key_start(dcf_peek(p))) dcf_fail(p, "expected a type alias name");
  size_t start = p->at;
  while (dcf_key_byte(dcf_peek(p))) p->at++;
  size_t n = p->at - start;
  const char *name = dcf_copy_text(p, p->source + start, n);
  if (dcf_builtin_type(name, n, NULL) || (n == 3 && memcmp(name, "map", 3) == 0) ||
      (n == 3 && memcmp(name, "use", 3) == 0) || (n == 6 && memcmp(name, "extend", 6) == 0))
    dcf_complain(c, name_line, name_column, "cannot redefine built-in type \"%.*s\"", (int)(n > 64 ? 64 : n), name);
  dcf_alias *existing_alias = dcf_alias_list_find(&reader->aliases, name, n);
  if (existing_alias && !existing_alias->overridable)
    dcf_fail_at(p, name_line, name_column, "type \"%.*s\" is already defined", (int)(n > 64 ? 64 : n), name);
  dcf_schema_space(p);
  if (dcf_peek(p) != '=') dcf_fail(p, "expected \"=\" after the type alias name");
  p->at++;
  dcf_schema_space(p);
  dcf_push(c, name, n, 0, 0);
  dcf_rule *r = dcf_parse_type(reader);
  r->name = name;
  r->name_length = n;
  r->line = alias_line;
  r->column = alias_column;
  for (;;) {
    dcf_schema_space(p);
    if (dcf_peek(p) == '=') dcf_complain(c, p->line, dcf_column_at(p, p->at), "a type alias cannot have a default");
    if (!dcf_key_start(dcf_peek(p))) break;
    unsigned word_line = p->line, word_column = dcf_column_at(p, p->at);
    size_t wstart = p->at;
    while (dcf_key_byte(dcf_peek(p))) p->at++;
    const char *mname = p->source + wstart;
    size_t mn = p->at - wstart;
    if (mn == 3 && (memcmp(mname, "min", 3) == 0 || memcmp(mname, "max", 3) == 0)) {
      dcf_parse_limit(reader, r, mname[1] == 'i', word_line, word_column);
    } else if (mn == 6 && memcmp(mname, "format", 6) == 0) {
      dcf_parse_format(reader, r, word_line, word_column);
    } else if (mn == 8 && memcmp(mname, "required", 8) == 0) {
      dcf_complain(c, word_line, word_column, "a type alias cannot be required");
    } else {
      dcf_fail_at(p, word_line, word_column, "unknown modifier \"%.*s\": expected min, max, or format",
                  (int)(mn > 64 ? 64 : mn), mname);
    }
  }
  dcf_validate(c, r);
  dcf_pop(c);
  dcf_alias *alias = (dcf_alias *)dcf_need(p, sizeof(dcf_alias));
  alias->name = name;
  alias->name_length = n;
  alias->rule = r;
  alias->source_path = reader->current_path;
  alias->line = alias_line;
  alias->column = alias_column;
  if (existing_alias) {
    dcf_replace_alias(existing_alias, alias);
  } else {
    dcf_alias_list_append(p->document, &reader->aliases, alias);
  }
}

/* key[?]: TYPE [= DEFAULT] [min V] [max V]. */
static dcf_rule *dcf_type_member(dcf_schema_reader *reader, const dcf_rule_list *siblings, dcf_rule **existing_out) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  *existing_out = NULL;
  unsigned key_line = p->line, key_column = dcf_column_at(p, p->at);
  size_t key_length = 0;
  const char *key = dcf_key_segment(p, &key_length);
  dcf_rule *sibling = dcf_rule_list_find(siblings, key, key_length);
  if (sibling) {
    if (!sibling->overridable)
      dcf_fail_at(p, key_line, key_column, "key \"%.*s\" appears twice", (int)(key_length > 64 ? 64 : key_length), key);
    *existing_out = sibling;
  }
  int optional = 0;
  unsigned opt_line = 0, opt_column = 0;
  if (dcf_peek(p) == '?') {
    optional = 1;
    opt_line = p->line;
    opt_column = dcf_column_at(p, p->at);
    p->at++;
  }
  dcf_schema_space(p);
  if (dcf_peek(p) != ':') {
    if (dcf_peek(p) == '{' || dcf_peek(p) == '=')
      dcf_fail(p, "expected \":\" after the key: DCF 0.3 schemas use type lines (dcf migrate-schema converts 0.1/0.2 schemas)");
    dcf_fail(p, "expected \":\" after the key");
  }
  p->at++;
  dcf_schema_space(p);
  dcf_push(c, key, key_length, 0, 0);
  dcf_rule *r = dcf_parse_type(reader);
  r->name = key;
  r->name_length = key_length;
  r->line = key_line;
  r->column = key_column;
  dcf_schema_space(p);
  if (dcf_peek(p) == '=') {
    p->at++;
    dcf_schema_space(p);
    r->def = dcf_parse_value(p);
    dcf_check_no_refs(c, r->def, "a schema default", 0);
  }
  for (;;) {
    dcf_schema_space(p);
    if (dcf_peek(p) == '=') dcf_fail(p, "the default goes right after the type");
    if (!dcf_key_start(dcf_peek(p))) break;
    unsigned word_line = p->line, word_column = dcf_column_at(p, p->at);
    size_t start = p->at;
    while (dcf_key_byte(dcf_peek(p))) p->at++;
    const char *name = p->source + start;
    size_t n = p->at - start;
    if (n == 3 && (memcmp(name, "min", 3) == 0 || memcmp(name, "max", 3) == 0)) {
      dcf_parse_limit(reader, r, name[1] == 'i', word_line, word_column);
    } else if (n == 6 && memcmp(name, "format", 6) == 0) {
      dcf_parse_format(reader, r, word_line, word_column);
    } else if (n == 8 && memcmp(name, "required", 8) == 0) {
      dcf_fail_at(p, word_line, word_column,
                  "keys are required by default in DCF 0.3; use key?: TYPE for optional (dcf migrate-schema converts 0.1/0.2 schemas)");
    } else {
      dcf_fail_at(p, word_line, word_column, "unknown modifier \"%.*s\": expected min, max, or format",
                  (int)(n > 64 ? 64 : n), name);
    }
  }
  if (optional && r->def) dcf_complain(c, opt_line, opt_column, "an optional member (?) cannot also have a default");
  r->required = !optional && !r->def;
  dcf_validate(c, r);
  dcf_pop(c);
  return r;
}

static void dcf_parse_use_splice(dcf_schema_reader *reader, unsigned char closing, dcf_rule_list *flist, dcf_rule **rest_out, const dcf_doc *doc, int is_extend) {
  dcf_parser *p = reader->p;
  if (doc->present) dcf_misplaced_doc(p, doc);
  unsigned use_line = p->line, use_col = dcf_column_at(p, p->at);
  p->at += is_extend ? 6 : 3;
  dcf_schema_space(p);
  size_t plen = 0;
  const char *ipath = dcf_parse_use_path(p, &plen);
  dcf_rule sub_root;
  dcf_alias *sub_aliases = NULL;
  dcf_load_imported_schema(reader, use_line, use_col, ipath, &sub_root, &sub_aliases);
  if (closing == 0) {
    for (dcf_alias *a = sub_aliases; a; a = a->next) {
      dcf_alias *existing = dcf_alias_list_find(&reader->aliases, a->name, a->name_length);
      if (existing) {
        if (existing->overridable) {
          dcf_alias *copy = (dcf_alias *)dcf_need(p, sizeof(dcf_alias));
          *copy = *a;
          copy->overridable = is_extend;
          copy->next = NULL;
          dcf_replace_alias(existing, copy);
        } else if (!dcf_same_alias_origin(existing, a)) {
          dcf_fail_at(p, use_line, use_col, "imported type \"%.*s\" conflicts with an existing type",
                      (int)(a->name_length > 64 ? 64 : a->name_length), a->name);
        }
      } else {
        dcf_alias *copy = (dcf_alias *)dcf_need(p, sizeof(dcf_alias));
        *copy = *a;
        copy->overridable = is_extend;
        copy->next = NULL;
        dcf_alias_list_append(p->document, &reader->aliases, copy);
      }
    }
  }
  for (dcf_rule *f = sub_root.fields; f; f = f->next) {
    dcf_rule *existing = dcf_rule_list_find(flist, f->name, f->name_length);
    dcf_rule *copy = (dcf_rule *)dcf_need(p, sizeof(dcf_rule));
    *copy = *f;
    copy->overridable = is_extend;
    copy->next = NULL;
    if (existing) {
      if (!existing->overridable) {
        dcf_fail_at(p, use_line, use_col, "imported key \"%.*s\" conflicts with an existing key",
                    (int)(f->name_length > 64 ? 64 : f->name_length), f->name);
      }
      dcf_rule_list_replace(flist, existing, copy);
    } else {
      dcf_rule_list_append(p->document, flist, copy);
    }
  }
  if (sub_root.rest) {
    dcf_rule *rcopy = (dcf_rule *)dcf_need(p, sizeof(dcf_rule));
    *rcopy = *sub_root.rest;
    rcopy->overridable = is_extend;
    rcopy->next = NULL;
    if (*rest_out && !(*rest_out)->overridable) {
      dcf_fail_at(p, use_line, use_col, "imported open table rule \"...\" conflicts with an existing rule");
    }
    *rest_out = rcopy;
  }
}

static dcf_rule *dcf_type_members(dcf_schema_reader *reader, unsigned char closing, dcf_rule **rest_out, dcf_rule_index **index_out) {
  dcf_parser *p = reader->p;
  dcf_checker *c = reader->c;
  dcf_rule_list flist = {0};
  dcf_doc doc;
  dcf_docs(p, &doc);
  for (;;) {
    if (doc.present && (dcf_ended(p) || dcf_peek(p) == ',' || (closing != 0 && dcf_peek(p) == closing)))
      dcf_misplaced_doc(p, &doc);
    if (dcf_ended(p)) {
      if (closing == 0) {
        if (index_out) *index_out = flist.index;
        return flist.first;
      }
      dcf_fail(p, "expected \"}\" to close the table");
    }
    if (closing != 0 && dcf_peek(p) == closing) {
      p->at++;
      if (index_out) *index_out = flist.index;
      return flist.first;
    }
    if (dcf_peek(p) == ',') dcf_fail(p, "expected a key");
    if (dcf_is_use_start(p)) {
      dcf_parse_use_splice(reader, closing, &flist, rest_out, &doc, 0);
    } else if (dcf_is_extend_start(p)) {
      dcf_parse_use_splice(reader, closing, &flist, rest_out, &doc, 1);
    } else if (p->at + 3 <= p->length && memcmp(p->source + p->at, "...", 3) == 0) {
      unsigned rest_line = p->line, rest_col = dcf_column_at(p, p->at);
      if (*rest_out && !(*rest_out)->overridable) {
        dcf_fail_at(p, rest_line, rest_col, "open table rule \"...\" appears twice");
      }
      p->at += 3;
      dcf_schema_space(p);
      if (dcf_peek(p) != ':') dcf_fail(p, "expected \":\" after \"...\"");
      p->at++;
      dcf_schema_space(p);
      dcf_rule *rr = dcf_parse_type(reader);
      rr->name = "...";
      rr->name_length = 3;
      rr->line = rest_line;
      rr->column = rest_col;
      for (;;) {
        dcf_schema_space(p);
        if (!dcf_key_start(dcf_peek(p))) break;
        unsigned wline = p->line, wcol = dcf_column_at(p, p->at);
        size_t wstart = p->at;
        while (dcf_key_byte(dcf_peek(p))) p->at++;
        const char *mname = p->source + wstart;
        size_t mn = p->at - wstart;
        if (mn == 3 && (memcmp(mname, "min", 3) == 0 || memcmp(mname, "max", 3) == 0)) {
          dcf_parse_limit(reader, rr, mname[1] == 'i', wline, wcol);
        } else if (mn == 6 && memcmp(mname, "format", 6) == 0) {
          dcf_parse_format(reader, rr, wline, wcol);
        } else {
          dcf_fail_at(p, wline, wcol, "unknown modifier \"%.*s\": expected min, max, or format",
                      (int)(mn > 64 ? 64 : mn), mname);
        }
      }
      dcf_validate(c, rr);
      *rest_out = rr;
    } else if (closing == 0 && dcf_is_type_alias_start(p)) {
      dcf_parse_type_alias(reader);
    } else {
      dcf_rule *existing = NULL;
      dcf_rule *r = dcf_type_member(reader, &flist, &existing);
      if (existing) {
        dcf_rule_list_replace(&flist, existing, r);
      } else {
        dcf_rule_list_append(p->document, &flist, r);
      }
    }
    dcf_schema_space(p);
    int comma = 0;
    if (dcf_peek(p) == ',') {
      p->at++;
      comma = 1;
    }
    unsigned line = p->line;
    dcf_docs(p, &doc);
    if (comma && dcf_peek(p) == ',') dcf_fail(p, "two commas in a row");
    if (dcf_ended(p) || (closing != 0 && dcf_peek(p) == closing)) continue;
    if (!comma && p->line == line) dcf_fail(p, "expected a new line or \",\" after the member");
  }
}

static dcf_status dcf_parse_schema_into(dcf_document *document, const char *text, size_t length, const char *current_path,
                                        dcf_import_ctx *imp, unsigned initial_depth, dcf_rule *out_root, dcf_alias **out_aliases,
                                        dcf_problem *problem) {
  volatile int pushed = 0;
  if (imp && current_path && current_path[0]) {
    if (imp->depth >= DCF_MAX_DEPTH) {
      if (problem) {
        memset(problem, 0, sizeof(*problem));
        problem->line = 1;
        problem->column = 1;
        snprintf(problem->message, sizeof(problem->message), "schema imports are nested too deeply");
      }
      return DCF_SCHEMA;
    }
    imp->stack[imp->depth++] = current_path;
    pushed = 1;
  }
  dcf_parser *volatile p = (dcf_parser *)calloc(1, sizeof(dcf_parser));
  dcf_checker *volatile c = (dcf_checker *)calloc(1, sizeof(dcf_checker));
  if (!p || !c) {
    free(p);
    free(c);
    if (pushed) imp->depth--;
    return DCF_OUT_OF_MEMORY;
  }
  memset(out_root, 0, sizeof(*out_root));
  out_root->type = DCF_T_TABLE;
  out_root->line = 1;
  out_root->column = 1;
  *out_aliases = NULL;
  p->document = document;
  p->source = text;
  p->length = length;
  p->line = 1;
  p->depth = initial_depth;
  p->problem = problem;
  c->document = document;
  c->problem = problem;
  c->status = DCF_SCHEMA;
  dcf_schema_reader reader;
  memset(&reader, 0, sizeof(reader));
  reader.p = p;
  reader.c = c;
  reader.imp = imp;
  reader.current_path = current_path;
  if (setjmp(p->fail)) {
    dcf_status st = p->status;
    free(p);
    free(c);
    if (pushed) imp->depth--;
    return st;
  }
  if (setjmp(c->fail)) {
    dcf_status st = c->status;
    free(p);
    free(c);
    if (pushed) imp->depth--;
    return st;
  }
  dcf_begin(p);
  out_root->fields = dcf_type_members(&reader, 0, &out_root->rest, &out_root->index);
  dcf_compute_rule_metrics(out_root);
  if (out_root->resolved_depth > 0) out_root->resolved_depth--;
  dcf_check_rule_limits(p, c, out_root);
  *out_aliases = reader.aliases.head;
  free(p);
  free(c);
  if (pushed) imp->depth--;
  return DCF_OK;
}

dcf_status dcf_schema_parse_with_loader(const char *text, size_t length, const char *base_path,
                                        dcf_schema_loader_fn loader, void *user,
                                        dcf_schema **out, dcf_problem *problem) {
  *out = NULL;
  dcf_schema *volatile schema = (dcf_schema *)calloc(1, sizeof(dcf_schema));
  dcf_document *document = (dcf_document *)calloc(1, sizeof(dcf_document));
  if (!schema || !document) {
    free(schema);
    free(document);
    return DCF_OUT_OF_MEMORY;
  }
  schema->document = document;
  dcf_import_ctx imp;
  memset(&imp, 0, sizeof(imp));
  imp.loader = loader;
  imp.user = user;
  const char *base_copy = NULL;
  if (base_path && base_path[0]) {
    size_t blen = strlen(base_path);
    char *buf = (char *)dcf_alloc(document, blen + 1);
    if (!buf) {
      dcf_schema_free(schema);
      return DCF_OUT_OF_MEMORY;
    }
    memcpy(buf, base_path, blen + 1);
    base_copy = buf;
  }
  dcf_parser *volatile p = (dcf_parser *)calloc(1, sizeof(dcf_parser));
  dcf_checker *volatile c = (dcf_checker *)calloc(1, sizeof(dcf_checker));
  if (!p || !c) {
    free(p);
    free(c);
    dcf_schema_free(schema);
    return DCF_OUT_OF_MEMORY;
  }
  volatile int pushed = 0;
  if (base_copy && base_copy[0]) {
    imp.stack[imp.depth++] = base_copy;
    pushed = 1;
  }
  schema->root.type = DCF_T_TABLE;
  schema->root.line = 1;
  schema->root.column = 1;
  p->document = document;
  p->source = text;
  p->length = length;
  p->line = 1;
  p->problem = problem;
  c->document = document;
  c->problem = problem;
  c->status = DCF_SCHEMA;
  dcf_schema_reader reader;
  memset(&reader, 0, sizeof(reader));
  reader.p = p;
  reader.c = c;
  reader.imp = &imp;
  reader.current_path = base_copy;
  if (setjmp(p->fail)) {
    dcf_status status = p->status;
    free(p);
    free(c);
    if (pushed) imp.depth--;
    dcf_schema_free(schema);
    return status;
  }
  if (setjmp(c->fail)) {
    dcf_status status = c->status;
    free(p);
    free(c);
    if (pushed) imp.depth--;
    dcf_schema_free(schema);
    return status;
  }
  dcf_begin(p);
  schema->root.fields = dcf_type_members(&reader, 0, &schema->root.rest, &schema->root.index);
  dcf_compute_rule_metrics(&schema->root);
  if (schema->root.resolved_depth > 0) schema->root.resolved_depth--;
  dcf_check_rule_limits(p, c, &schema->root);
  schema->aliases = reader.aliases.head;
  free(p);
  free(c);
  if (pushed) imp.depth--;
  *out = schema;
  return DCF_OK;
}

dcf_status dcf_schema_parse(const char *text, size_t length, dcf_schema **out, dcf_problem *problem) {
  return dcf_schema_parse_with_loader(text, length, NULL, NULL, NULL, out, problem);
}

void dcf_schema_free(dcf_schema *schema) {
  if (!schema) return;
  dcf_free(schema->document);
  free(schema);
}

dcf_status dcf_check(const dcf_value *root, const dcf_schema *schema, dcf_problem *problem) {
  dcf_checker *volatile c = (dcf_checker *)calloc(1, sizeof(dcf_checker));
  if (!c) return DCF_OUT_OF_MEMORY;
  c->problem = problem;
  c->status = DCF_DATA;
  if (setjmp(c->fail)) {
    dcf_status status = c->status;
    free(c);
    return status;
  }
  dcf_check_value(c, root, &schema->root);
  free(c);
  return DCF_OK;
}

dcf_status dcf_check_all(const dcf_value *root, const dcf_schema *schema, dcf_problem_fn on_problem, void *user) {
  dcf_checker *c = (dcf_checker *)calloc(1, sizeof(dcf_checker));
  if (!c) return DCF_OUT_OF_MEMORY;
  c->on_problem = on_problem;
  c->user = user;
  c->status = DCF_DATA;
  dcf_check_value(c, root, &schema->root);
  dcf_status status = c->error_count > 0 ? DCF_DATA : DCF_OK;
  free(c);
  return status;
}

/* Copies value (and its children) into document, so defaults and merges outlive
   their source. */
static dcf_value *dcf_copy(dcf_document *document, const dcf_value *value, unsigned depth) {
  if (depth > DCF_MAX_DEPTH) return NULL;
  dcf_value *copy = (dcf_value *)dcf_alloc(document, sizeof(dcf_value));
  if (!copy) return NULL;
  *copy = *value;
  copy->first = copy->last = copy->next = NULL;
  copy->count = 0;
  copy->key = NULL;
  copy->key_length = 0;
  copy->index = NULL;
  if (value->length || value->kind == DCF_STRING || value->kind == DCF_INTEGER || value->kind == DCF_FLOAT ||
      value->kind == DCF_DURATION || value->kind == DCF_SIZE) {
    if (value->length == SIZE_MAX) return NULL;
    char *text = (char *)dcf_alloc(document, value->length + 1);
    if (!text) return NULL;
    memcpy(text, value->text, value->length);
    text[value->length] = 0;
    copy->text = text;
  }
  for (const dcf_value *child = value->first; child; child = child->next) {
    dcf_value *inner = dcf_copy(document, child, depth + 1);
    if (!inner) return NULL;
    if (child->key) {
      if (child->key_length == SIZE_MAX) return NULL;
      char *key = (char *)dcf_alloc(document, child->key_length + 1);
      if (!key) return NULL;
      memcpy(key, child->key, child->key_length);
      inner->key = key;
      inner->key_length = child->key_length;
    }
    dcf_link(document, copy, inner);
  }
  return copy;
}

static dcf_status dcf_fill_value(dcf_document *document, dcf_value *v, const dcf_rule *r, unsigned depth) {
  if (!r) return DCF_OK;
  if (depth > DCF_MAX_DEPTH) return DCF_DATA;
  if (r->type == DCF_T_TABLE && v->kind == DCF_TABLE) {
    for (const dcf_rule *f = r->fields; f; f = f->next) {
      dcf_value *member = (dcf_value *)dcf_get_n(v, f->name, f->name_length);
      if (member->kind == DCF_MISSING) {
        if (!f->def) continue;
        dcf_value *copy = dcf_copy(document, f->def, depth);
        if (!copy) return DCF_OUT_OF_MEMORY;
        char *key = (char *)dcf_alloc(document, f->name_length + 1);
        if (!key) return DCF_OUT_OF_MEMORY;
        memcpy(key, f->name, f->name_length);
        copy->key = key;
        copy->key_length = f->name_length;
        copy->line = v->line;
        copy->column = v->column;
        dcf_link(document, v, copy);
        member = copy;
      }
      dcf_status st = dcf_fill_value(document, member, f, depth + 1);
      if (st != DCF_OK) return st;
    }
    if (r->rest) {
      for (dcf_value *m = v->first; m; m = m->next) {
        if (!dcf_find_rule(r, m->key, m->key_length)) {
          dcf_status st = dcf_fill_value(document, m, r->rest, depth + 1);
          if (st != DCF_OK) return st;
        }
      }
    }
  } else if (r->type == DCF_T_UNION) {
    const dcf_rule *matched = NULL;
    if (v->kind == DCF_TABLE && r->tag_key_length > 0) {
      matched = dcf_match_union_variant(v, r);
    } else {
      matched = dcf_find_union_variant_for_kind(r, v->kind);
    }
    if (matched) {
      dcf_status st = dcf_fill_value(document, v, matched, depth + 1);
      if (st != DCF_OK) return st;
    }
  } else if (r->type == DCF_T_LIST && v->kind == DCF_LIST && r->item) {
    for (dcf_value *item = v->first; item; item = item->next) {
      dcf_status st = dcf_fill_value(document, item, r->item, depth + 1);
      if (st != DCF_OK) return st;
    }
  } else if (r->type == DCF_T_MAP && v->kind == DCF_TABLE && r->value) {
    for (dcf_value *m = v->first; m; m = m->next) {
      dcf_status st = dcf_fill_value(document, m, r->value, depth + 1);
      if (st != DCF_OK) return st;
    }
  }
  return DCF_OK;
}

dcf_status dcf_resolve(dcf_document *document, const dcf_schema *schema, dcf_problem *problem) {
  dcf_status status = dcf_check(dcf_root(document), schema, problem);
  if (status != DCF_OK) return status;
  return dcf_fill_value(document, document->root, &schema->root, 0);
}

static dcf_status dcf_merge_tables(dcf_document *doc, dcf_value *base, const dcf_value *overlay, unsigned depth) {
  if (depth > DCF_MAX_DEPTH) return DCF_DATA;
  for (const dcf_value *m = overlay->first; m; m = m->next) {
    dcf_value *existing = (dcf_value *)dcf_get_n(base, m->key, m->key_length);
    if (existing->kind == DCF_MISSING) {
      dcf_value *added = dcf_copy(doc, m, depth);
      if (!added) return DCF_OUT_OF_MEMORY;
      char *key = (char *)dcf_alloc(doc, m->key_length + 1);
      if (!key) return DCF_OUT_OF_MEMORY;
      memcpy(key, m->key, m->key_length);
      added->key = key;
      added->key_length = m->key_length;
      dcf_link(doc, base, added);
    } else if (existing->kind == DCF_TABLE && m->kind == DCF_TABLE) {
      dcf_status st = dcf_merge_tables(doc, existing, m, depth + 1);
      if (st != DCF_OK) return st;
    } else {
      dcf_value *replaced = dcf_copy(doc, m, depth);
      if (!replaced) return DCF_OUT_OF_MEMORY;
      char *key = (char *)dcf_alloc(doc, m->key_length + 1);
      if (!key) return DCF_OUT_OF_MEMORY;
      memcpy(key, m->key, m->key_length);
      replaced->key = key;
      replaced->key_length = m->key_length;
      dcf_replace_member(existing, replaced);
    }
  }
  return DCF_OK;
}

dcf_status dcf_merge(dcf_document *base, const dcf_value *overlay) {
  if (!base || !base->root || !overlay || overlay->kind != DCF_TABLE) return DCF_OK;
  return dcf_merge_tables(base, base->root, overlay, 0);
}

static char *dcf_dup_str(dcf_document *doc, const char *s, size_t len) {
  if (!s || len == SIZE_MAX) return NULL;
  char *buf = (char *)dcf_alloc(doc, len + 1);
  if (!buf) return NULL;
  if (len) memcpy(buf, s, len);
  buf[len] = 0;
  return buf;
}

static dcf_rule *dcf_copy_rule(dcf_document *doc, const dcf_rule *src, unsigned depth, size_t *nodes, dcf_status *err) {
  if (!src) return NULL;
  if (depth > DCF_MAX_DEPTH) { *err = DCF_SCHEMA; return NULL; }
  if (*nodes >= DCF_MAX_RULE_NODES) { *err = DCF_SCHEMA; return NULL; }
  (*nodes)++;
  dcf_rule *dst = (dcf_rule *)dcf_alloc(doc, sizeof(dcf_rule));
  if (!dst) { *err = DCF_OUT_OF_MEMORY; return NULL; }
  memset(dst, 0, sizeof(*dst));
  dst->type = src->type;
  dst->fmt = src->fmt;
  dst->required = src->required;
  dst->line = src->line;
  dst->column = src->column;
  dst->resolved_depth = src->resolved_depth;
  dst->resolved_nodes = src->resolved_nodes;
  if (src->name) {
    dst->name = dcf_dup_str(doc, src->name, src->name_length);
    if (!dst->name) { *err = DCF_OUT_OF_MEMORY; return NULL; }
    dst->name_length = src->name_length;
  }
  if (src->tag_key) {
    dst->tag_key = dcf_dup_str(doc, src->tag_key, src->tag_key_length);
    if (!dst->tag_key) { *err = DCF_OUT_OF_MEMORY; return NULL; }
    dst->tag_key_length = src->tag_key_length;
  }
  if (src->def && !(dst->def = dcf_copy(doc, src->def, 0))) { *err = DCF_OUT_OF_MEMORY; return NULL; }
  if (src->min && !(dst->min = dcf_copy(doc, src->min, 0))) { *err = DCF_OUT_OF_MEMORY; return NULL; }
  if (src->max && !(dst->max = dcf_copy(doc, src->max, 0))) { *err = DCF_OUT_OF_MEMORY; return NULL; }
  if (src->one_of && !(dst->one_of = dcf_copy(doc, src->one_of, 0))) { *err = DCF_OUT_OF_MEMORY; return NULL; }
  if (src->item && !(dst->item = dcf_copy_rule(doc, src->item, depth + 1, nodes, err))) return NULL;
  if (src->value && !(dst->value = dcf_copy_rule(doc, src->value, depth + 1, nodes, err))) return NULL;
  if (src->key_rule && !(dst->key_rule = dcf_copy_rule(doc, src->key_rule, depth + 1, nodes, err))) return NULL;
  if (src->rest && !(dst->rest = dcf_copy_rule(doc, src->rest, depth + 1, nodes, err))) return NULL;
  dcf_rule_list flist = {0};
  for (const dcf_rule *f = src->fields; f; f = f->next) {
    dcf_rule *fc = dcf_copy_rule(doc, f, depth + 1, nodes, err);
    if (!fc) return NULL;
    dcf_rule_list_append(doc, &flist, fc);
  }
  dst->fields = flist.first;
  dst->index = flist.index;
  dcf_rule *vtail = NULL;
  for (const dcf_rule *v = src->variants; v; v = v->next) {
    dcf_rule *vc = dcf_copy_rule(doc, v, depth + 1, nodes, err);
    if (!vc) return NULL;
    if (vtail) vtail->next = vc; else dst->variants = vc;
    vtail = vc;
  }
  return dst;
}

dcf_status dcf_schema_merge(const dcf_schema *base, const dcf_schema *extra,
                            dcf_schema **out, dcf_problem *problem) {
  *out = NULL;
  dcf_schema *merged = (dcf_schema *)calloc(1, sizeof(dcf_schema));
  dcf_document *doc = (dcf_document *)calloc(1, sizeof(dcf_document));
  if (!merged || !doc) {
    free(merged);
    free(doc);
    return DCF_OUT_OF_MEMORY;
  }
  merged->document = doc;
  merged->root.type = DCF_T_TABLE;
  merged->root.line = 1;
  merged->root.column = 1;
  size_t copy_nodes = 0;
  dcf_status copy_err = DCF_OUT_OF_MEMORY;
  dcf_alias_list alist = {0};
  const dcf_schema *pair[2] = { base, extra };
  for (int si = 0; si < 2; si++) {
    for (const dcf_alias *a = pair[si]->aliases; a; a = a->next) {
      const dcf_alias *existing = dcf_alias_list_find(&alist, a->name, a->name_length);
      if (existing) {
        if (!dcf_same_alias_origin(existing, a)) {
          if (problem) {
            memset(problem, 0, sizeof(*problem));
            problem->line = a->line;
            problem->column = a->column;
            snprintf(problem->message, sizeof(problem->message),
                     "type \"%.*s\" is defined in multiple schemas",
                     (int)(a->name_length > 64 ? 64 : a->name_length), a->name);
          }
          dcf_schema_free(merged);
          return DCF_SCHEMA;
        }
        continue;
      }
      dcf_alias *copy = (dcf_alias *)dcf_alloc(doc, sizeof(dcf_alias));
      if (!copy) { dcf_schema_free(merged); return DCF_OUT_OF_MEMORY; }
      memset(copy, 0, sizeof(*copy));
      copy->name = dcf_dup_str(doc, a->name, a->name_length);
      copy->name_length = a->name_length;
      copy_err = DCF_OUT_OF_MEMORY;
      copy->rule = dcf_copy_rule(doc, a->rule, 0, &copy_nodes, &copy_err);
      if (a->source_path) copy->source_path = dcf_dup_str(doc, a->source_path, strlen(a->source_path));
      copy->line = a->line;
      copy->column = a->column;
      if (!copy->name || !copy->rule) {
        if (copy_err == DCF_SCHEMA && problem) {
          memset(problem, 0, sizeof(*problem));
          problem->line = a->line;
          problem->column = a->column;
          snprintf(problem->message, sizeof(problem->message), "schema type expansion is too large");
        }
        dcf_schema_free(merged);
        return !copy->name ? DCF_OUT_OF_MEMORY : copy_err;
      }
      dcf_alias_list_append(doc, &alist, copy);
    }
  }
  merged->aliases = alist.head;
  dcf_rule_list flist = {0};
  for (int si = 0; si < 2; si++) {
    for (const dcf_rule *f = pair[si]->root.fields; f; f = f->next) {
      if (dcf_rule_list_find(&flist, f->name, f->name_length)) {
        if (problem) {
          memset(problem, 0, sizeof(*problem));
          problem->line = f->line;
          problem->column = f->column;
          snprintf(problem->message, sizeof(problem->message),
                   "key \"%.*s\" is defined in multiple schemas",
                   (int)(f->name_length > 64 ? 64 : f->name_length), f->name);
        }
        dcf_schema_free(merged);
        return DCF_SCHEMA;
      }
      copy_err = DCF_OUT_OF_MEMORY;
      dcf_rule *fc = dcf_copy_rule(doc, f, 0, &copy_nodes, &copy_err);
      if (!fc) {
        if (copy_err == DCF_SCHEMA && problem) {
          memset(problem, 0, sizeof(*problem));
          problem->line = f->line;
          problem->column = f->column;
          snprintf(problem->message, sizeof(problem->message), "schema type expansion is too large");
        }
        dcf_schema_free(merged);
        return copy_err;
      }
      dcf_rule_list_append(doc, &flist, fc);
    }
  }
  merged->root.fields = flist.first;
  merged->root.index = flist.index;
  const dcf_rule *src_rest = extra->root.rest ? extra->root.rest : base->root.rest;
  if (src_rest) {
    copy_err = DCF_OUT_OF_MEMORY;
    merged->root.rest = dcf_copy_rule(doc, src_rest, 0, &copy_nodes, &copy_err);
    if (!merged->root.rest) {
      if (copy_err == DCF_SCHEMA && problem) {
        memset(problem, 0, sizeof(*problem));
        problem->line = src_rest->line;
        problem->column = src_rest->column;
        snprintf(problem->message, sizeof(problem->message), "schema type expansion is too large");
      }
      dcf_schema_free(merged);
      return copy_err;
    }
  }
  *out = merged;
  return DCF_OK;
}

/* ------------------------------------------------------------ serializer */

typedef struct {
  char *data;
  size_t len;
  size_t cap;
  int oom;
  int depth_err;
} dcf_wbuf;

static void dcf_wbuf_append(dcf_wbuf *b, const char *s, size_t n) {
  if (b->oom || b->depth_err || n == 0) return;
  if (n > SIZE_MAX - 1 || b->len > SIZE_MAX - 1 - n) { b->oom = 1; return; }
  size_t need = b->len + n + 1;
  if (need > b->cap) {
    size_t ncap = b->cap ? b->cap : 256;
    while (ncap < need) {
      if (ncap > SIZE_MAX / 2) { ncap = need; break; }
      ncap *= 2;
    }
    char *p = (char *)realloc(b->data, ncap);
    if (!p) { b->oom = 1; return; }
    b->data = p;
    b->cap = ncap;
  }
  memcpy(b->data + b->len, s, n);
  b->len += n;
  b->data[b->len] = '\0';
}

static void dcf_wbuf_puts(dcf_wbuf *b, const char *s) {
  dcf_wbuf_append(b, s, strlen(s));
}

static void dcf_wbuf_indent(dcf_wbuf *b, size_t spaces) {
  for (size_t i = 0; i < spaces; i++) dcf_wbuf_append(b, " ", 1);
}

static int dcf_w_bare_key_start(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int dcf_w_bare_key_byte(unsigned char c) {
  return dcf_w_bare_key_start(c) || (c >= '0' && c <= '9');
}

static int dcf_w_word_byte(unsigned char c) {
  return dcf_w_bare_key_byte(c) || c == '-' || c == '.' || c == '/' || c == ':' || c == '@' || c == '+';
}

static int dcf_w_is_bare_key(const char *s, size_t n) {
  if (n == 0 || !dcf_w_bare_key_start((unsigned char)s[0])) return 0;
  for (size_t i = 0; i < n; i++)
    if (!dcf_w_bare_key_byte((unsigned char)s[i])) return 0;
  return 1;
}

static int dcf_w_is_bare_word(const char *s, size_t n) {
  if (n == 0) return 0;
  if ((n == 4 && memcmp(s, "true", 4) == 0) ||
      (n == 5 && memcmp(s, "false", 5) == 0) ||
      (n == 3 && memcmp(s, "use", 3) == 0) ||
      (n == 6 && memcmp(s, "extend", 6) == 0)) return 0;
  unsigned char first = (unsigned char)s[0];
  if (first == '.') {
    if (n > 1 && s[1] >= '0' && s[1] <= '9') return 0;
  } else if (!dcf_w_bare_key_start(first) && first != '/') {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (!dcf_w_word_byte((unsigned char)s[i])) return 0;
    if (s[i] == '/' && i + 1 < n && s[i + 1] == '/') return 0;
  }
  return 1;
}

static void dcf_w_quoted(dcf_wbuf *b, const char *s, size_t n) {
  static const char hex[] = "0123456789abcdef";
  dcf_wbuf_append(b, "\"", 1);
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '"') dcf_wbuf_puts(b, "\\\"");
    else if (c == '\\') dcf_wbuf_puts(b, "\\\\");
    else if (c == '\n') dcf_wbuf_puts(b, "\\n");
    else if (c == '\r') dcf_wbuf_puts(b, "\\r");
    else if (c == '\t') dcf_wbuf_puts(b, "\\t");
    else if (c < 0x20 || c == 0x7f) {
      char esc[6] = { '\\', 'u', '{', hex[c >> 4], hex[c & 15], '}' };
      dcf_wbuf_append(b, esc, 6);
    } else {
      char ch = (char)c;
      dcf_wbuf_append(b, &ch, 1);
    }
  }
  dcf_wbuf_append(b, "\"", 1);
}

static void dcf_w_key(dcf_wbuf *b, const char *s, size_t n) {
  if (dcf_w_is_bare_key(s, n)) dcf_wbuf_append(b, s, n);
  else dcf_w_quoted(b, s, n);
}

static void dcf_w_string(dcf_wbuf *b, const char *s, size_t n) {
  if (dcf_w_is_bare_word(s, n)) dcf_wbuf_append(b, s, n);
  else dcf_w_quoted(b, s, n);
}

static int dcf_w_is_scalar(dcf_kind k) {
  return k != DCF_LIST && k != DCF_TABLE;
}

static int dcf_w_has_newline(const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) if (s[i] == '\n') return 1;
  return 0;
}

static int dcf_w_inline_list(const dcf_value *v) {
  if (v->count == 0) return 1;
  if (v->count > 6) return 0;
  size_t total = 0;
  for (const dcf_value *it = v->first; it; it = it->next) {
    if (!dcf_w_is_scalar(it->kind)) return 0;
    if (it->kind == DCF_STRING && dcf_w_has_newline(it->text, it->length)) return 0;
    total += it->length + 3;
  }
  return total <= 72;
}

static int dcf_w_inline_table(const dcf_value *v) {
  if (v->count == 0) return 1;
  if (v->count > 4) return 0;
  size_t total = 0;
  for (const dcf_value *m = v->first; m; m = m->next) {
    if (!dcf_w_is_scalar(m->kind)) return 0;
    if (m->kind == DCF_STRING && dcf_w_has_newline(m->text, m->length)) return 0;
    total += m->key_length + m->length + 6;
  }
  return total <= 72;
}

static void dcf_format_f64_ascii(char *buf, size_t cap, double val) {
  snprintf(buf, cap, "%.17g", val);
  const struct lconv *lc = localeconv();
  const char *dp = (lc && lc->decimal_point && lc->decimal_point[0]) ? lc->decimal_point : ".";
  if (dp[0] == '.' && dp[1] == '\0') return;
  size_t dplen = strlen(dp);
  char *hit = strstr(buf, dp);
  if (hit) {
    *hit = '.';
    if (dplen > 1) {
      memmove(hit + 1, hit + dplen, strlen(hit + dplen) + 1);
    }
  }
}

static void dcf_w_table_members(dcf_wbuf *b, const dcf_value *t, size_t indent, unsigned depth);

static void dcf_w_value(dcf_wbuf *b, const dcf_value *v, size_t indent, unsigned depth) {
  char num[64];
  if (b->oom || b->depth_err) return;
  if (depth > DCF_MAX_DEPTH) { b->depth_err = 1; return; }
  if (!v) { dcf_wbuf_puts(b, "{}"); return; }
  switch (v->kind) {
    case DCF_MISSING:
      dcf_wbuf_puts(b, "{}");
      break;
    case DCF_STRING:
      dcf_w_string(b, v->text ? v->text : "", v->length);
      break;
    case DCF_BOOL:
      dcf_wbuf_puts(b, v->boolean ? "true" : "false");
      break;
    case DCF_INTEGER:
      if (v->negative) snprintf(num, sizeof(num), "-%llu", (unsigned long long)v->magnitude);
      else snprintf(num, sizeof(num), "%llu", (unsigned long long)v->magnitude);
      dcf_wbuf_puts(b, num);
      break;
    case DCF_FLOAT:
      if (v->text && v->length > 0) {
        dcf_wbuf_append(b, v->text, v->length);
      } else {
        dcf_format_f64_ascii(num, sizeof(num), v->number);
        dcf_wbuf_puts(b, num);
        if (!strchr(num, '.') && !strchr(num, 'e') && !strchr(num, 'E')) dcf_wbuf_puts(b, ".0");
      }
      break;
    case DCF_DURATION:
      if (v->text && v->length > 0) {
        dcf_wbuf_append(b, v->text, v->length);
      } else if (v->magnitude == 0) {
        dcf_wbuf_puts(b, "0ns");
      } else if (v->magnitude % 86400000000000ULL == 0) {
        snprintf(num, sizeof(num), "%llud", (unsigned long long)(v->magnitude / 86400000000000ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 3600000000000ULL == 0) {
        snprintf(num, sizeof(num), "%lluh", (unsigned long long)(v->magnitude / 3600000000000ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 60000000000ULL == 0) {
        snprintf(num, sizeof(num), "%llum", (unsigned long long)(v->magnitude / 60000000000ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 1000000000ULL == 0) {
        snprintf(num, sizeof(num), "%llus", (unsigned long long)(v->magnitude / 1000000000ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 1000000ULL == 0) {
        snprintf(num, sizeof(num), "%llums", (unsigned long long)(v->magnitude / 1000000ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 1000ULL == 0) {
        snprintf(num, sizeof(num), "%lluus", (unsigned long long)(v->magnitude / 1000ULL));
        dcf_wbuf_puts(b, num);
      } else {
        snprintf(num, sizeof(num), "%lluns", (unsigned long long)v->magnitude);
        dcf_wbuf_puts(b, num);
      }
      break;
    case DCF_SIZE:
      if (v->text && v->length > 0) {
        dcf_wbuf_append(b, v->text, v->length);
      } else if (v->magnitude == 0) {
        dcf_wbuf_puts(b, "0B");
      } else if (v->magnitude % 1099511627776ULL == 0) {
        snprintf(num, sizeof(num), "%lluTiB", (unsigned long long)(v->magnitude / 1099511627776ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 1073741824ULL == 0) {
        snprintf(num, sizeof(num), "%lluGiB", (unsigned long long)(v->magnitude / 1073741824ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 1048576ULL == 0) {
        snprintf(num, sizeof(num), "%lluMiB", (unsigned long long)(v->magnitude / 1048576ULL));
        dcf_wbuf_puts(b, num);
      } else if (v->magnitude % 1024ULL == 0) {
        snprintf(num, sizeof(num), "%lluKiB", (unsigned long long)(v->magnitude / 1024ULL));
        dcf_wbuf_puts(b, num);
      } else {
        snprintf(num, sizeof(num), "%lluB", (unsigned long long)v->magnitude);
        dcf_wbuf_puts(b, num);
      }
      break;
    case DCF_LIST:
      if (v->count == 0) {
        dcf_wbuf_puts(b, "[]");
      } else if (dcf_w_inline_list(v)) {
        dcf_wbuf_puts(b, "[");
        int first = 1;
        for (const dcf_value *it = v->first; it; it = it->next) {
          if (!first) dcf_wbuf_puts(b, ", ");
          first = 0;
          dcf_w_value(b, it, indent, depth + 1);
        }
        dcf_wbuf_puts(b, "]");
      } else {
        dcf_wbuf_puts(b, "[\n");
        for (const dcf_value *it = v->first; it; it = it->next) {
          dcf_wbuf_indent(b, indent + 2);
          dcf_w_value(b, it, indent + 2, depth + 1);
          dcf_wbuf_puts(b, "\n");
        }
        dcf_wbuf_indent(b, indent);
        dcf_wbuf_puts(b, "]");
      }
      break;
    case DCF_TABLE:
      if (v->count == 0) {
        dcf_wbuf_puts(b, "{}");
      } else if (dcf_w_inline_table(v)) {
        dcf_wbuf_puts(b, "{ ");
        int first = 1;
        for (const dcf_value *m = v->first; m; m = m->next) {
          if (!first) dcf_wbuf_puts(b, ", ");
          first = 0;
          dcf_w_key(b, m->key, m->key_length);
          dcf_wbuf_puts(b, " = ");
          dcf_w_value(b, m, indent, depth + 1);
        }
        dcf_wbuf_puts(b, " }");
      } else {
        dcf_wbuf_puts(b, "{\n");
        dcf_w_table_members(b, v, indent + 2, depth + 1);
        dcf_wbuf_indent(b, indent);
        dcf_wbuf_puts(b, "}");
      }
      break;
  }
}

static void dcf_w_table_members(dcf_wbuf *b, const dcf_value *t, size_t indent, unsigned depth) {
  if (b->oom || b->depth_err) return;
  if (depth > DCF_MAX_DEPTH) { b->depth_err = 1; return; }
  for (const dcf_value *m = t->first; m; m = m->next) {
    dcf_wbuf_indent(b, indent);
    dcf_w_key(b, m->key, m->key_length);
    if (m->kind == DCF_TABLE && m->count > 0) {
      dcf_wbuf_puts(b, " {\n");
      dcf_w_table_members(b, m, indent + 2, depth + 1);
      dcf_wbuf_indent(b, indent);
      dcf_wbuf_puts(b, "}\n");
    } else {
      dcf_wbuf_puts(b, " = ");
      dcf_w_value(b, m, indent, depth + 1);
      dcf_wbuf_puts(b, "\n");
    }
  }
}

dcf_status dcf_write(const dcf_value *value, char **out_text, size_t *out_length) {
  if (!out_text) return DCF_DATA;
  *out_text = NULL;
  if (out_length) *out_length = 0;
  dcf_wbuf b;
  memset(&b, 0, sizeof(b));
  if (value && value->kind == DCF_TABLE) {
    dcf_w_table_members(&b, value, 0, 0);
  } else {
    dcf_w_value(&b, value, 0, 0);
    dcf_wbuf_puts(&b, "\n");
  }
  if (b.depth_err) {
    free(b.data);
    return DCF_DATA;
  }
  if (b.oom) {
    free(b.data);
    return DCF_OUT_OF_MEMORY;
  }
  if (!b.data) {
    b.data = (char *)malloc(1);
    if (!b.data) return DCF_OUT_OF_MEMORY;
    b.data[0] = '\0';
  }
  *out_text = b.data;
  if (out_length) *out_length = b.len;
  return DCF_OK;
}

#endif /* DCF_IMPLEMENTED */
#endif /* DCF_IMPLEMENTATION */

/* MIT License

   Copyright (c) 2026 Matthew Dray

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to
   deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
   sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
   IN THE SOFTWARE. */
