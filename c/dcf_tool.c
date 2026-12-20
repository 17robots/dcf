/* dcf-c: the C SDK's command-line tool, matching dcf's core commands.
   The conformance suite runs it: tests/run.py build/dcf-c */
#define DCF_IMPLEMENTATION
#include "dcf.h"

#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DCF_TOOL_MAX_FILE (64U * 1024U * 1024U)

static char *read_file(const char *path, size_t *length) {
  if (!path || !path[0]) { *length = 0; return NULL; }
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  size_t capacity = 4096, used = 0;
  char *data = (char *)malloc(capacity);
  int failed = 0;
  for (;;) {
    if (!data) { failed = 1; break; }
    if (used == capacity) {
      if (capacity >= DCF_TOOL_MAX_FILE) {
        char probe;
        if (fread(&probe, 1, 1, file) > 0) {
          failed = 1;
        }
        break;
      }
      size_t ncap = capacity > DCF_TOOL_MAX_FILE / 2 ? DCF_TOOL_MAX_FILE : capacity * 2;
      char *grown = (char *)realloc(data, ncap);
      if (!grown) { failed = 1; break; }
      data = grown;
      capacity = ncap;
    }
    size_t n = fread(data + used, 1, capacity - used, file);
    used += n;
    if (n == 0) {
      if (ferror(file)) failed = 1;
      break;
    }
  }
  fclose(file);
  if (failed) {
    free(data);
    *length = 0;
    return NULL;
  }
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

static void report_cb(const dcf_problem *problem, void *user) {
  (void)report((const char *)user, problem);
}

static void write_json(const dcf_value *v, int is_typed, int safe_numbers) {
  char buf[32];
  int n;
  switch (v->kind) {
    case DCF_MISSING: fputs("null", stdout); break;
    case DCF_STRING:
      if (is_typed) typed("string", v->text, v->length); else json_string(v->text, v->length);
      break;
    case DCF_INTEGER:
      if (is_typed) typed("integer", v->text, v->length);
      else if (safe_numbers && v->magnitude > 9007199254740991ULL) json_string(v->text, v->length);
      else fputs(v->text, stdout);
      break;
    case DCF_FLOAT:
      if (is_typed) typed("float", v->text, v->length); else fputs(v->text, stdout);
      break;
    case DCF_BOOL:
      if (is_typed) typed("bool", v->boolean ? "true" : "false", v->boolean ? 4 : 5);
      else fputs(v->boolean ? "true" : "false", stdout);
      break;
    case DCF_DURATION:
      n = snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v->magnitude);
      if (is_typed) typed("duration", buf, (size_t)n);
      else if (safe_numbers && v->magnitude > 9007199254740991ULL) json_string(buf, (size_t)n);
      else fputs(buf, stdout);
      break;
    case DCF_SIZE:
      n = snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v->magnitude);
      if (is_typed) typed("size", buf, (size_t)n);
      else if (safe_numbers && v->magnitude > 9007199254740991ULL) json_string(buf, (size_t)n);
      else fputs(buf, stdout);
      break;
    case DCF_LIST:
      putchar('[');
      for (const dcf_value *c = v->first; c; c = c->next) {
        write_json(c, is_typed, safe_numbers);
        if (c->next) putchar(',');
      }
      putchar(']');
      break;
    case DCF_TABLE:
      putchar('{');
      for (const dcf_value *c = v->first; c; c = c->next) {
        json_string(c->key, c->key_length);
        putchar(':');
        write_json(c, is_typed, safe_numbers);
        if (c->next) putchar(',');
      }
      putchar('}');
      break;
  }
}

/* ------------------------------------------------------------ migrate-schema

   Converts a DCF 0.1 schema (rule tables) or DCF 0.2 schema (type lines with
   required / map [...]) into DCF 0.3, byte-for-byte identical to dcf. */

typedef struct {
  char *data;
  size_t length, capacity;
} buffer;

static void buf_put_n(buffer *b, const char *text, size_t n) {
  if (b->length + n + 1 > b->capacity) {
    size_t capacity = (b->length + n + 1) * 2;
    if (capacity < 64) capacity = 64;
    char *grown = realloc(b->data, capacity);
    if (!grown) {
      fputs("dcf-c: out of memory\n", stderr);
      exit(1);
    }
    b->data = grown;
    b->capacity = capacity;
  }
  if (n > 0) memcpy(b->data + b->length, text, n);
  b->length += n;
  b->data[b->length] = 0;
}

static void buf_put(buffer *b, const char *text) { buf_put_n(b, text, strlen(text)); }

static int looks_like_v02(const char *source, size_t length) {
  size_t at = 0;
  if (length >= 3 && memcmp(source, "\xef\xbb\xbf", 3) == 0) at = 3;
  while (at < length) {
    unsigned char c = (unsigned char)source[at];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { at++; continue; }
    if (c == '/' && at + 1 < length && source[at + 1] == '/') {
      while (at < length && source[at] != '\n') at++;
      continue;
    }
    break;
  }
  if (at >= length) return 0;
  const char *word = NULL;
  size_t wlen = 0;
  int is_bare = 0;
  if (source[at] == '"') {
    at++;
    while (at < length && source[at] != '"' && source[at] != '\n') {
      if (source[at] == '\\' && at + 1 < length) at++;
      at++;
    }
    if (at < length && source[at] == '"') at++;
  } else if (isalpha((unsigned char)source[at]) || source[at] == '_') {
    size_t wstart = at;
    while (at < length && (isalnum((unsigned char)source[at]) || source[at] == '_')) at++;
    word = source + wstart;
    wlen = at - wstart;
    is_bare = 1;
  } else {
    return 0;
  }
  if (at < length && source[at] == '?') at++;
  size_t ws_start = at;
  while (at < length && (source[at] == ' ' || source[at] == '\t')) at++;
  if (at < length && source[at] == ':') return 1;
  if (is_bare && at > ws_start && at < length) {
    if (wlen == 4 && memcmp(word, "type", 4) == 0 && (isalpha((unsigned char)source[at]) || source[at] == '_')) {
      while (at < length && (isalnum((unsigned char)source[at]) || source[at] == '_')) at++;
      while (at < length && (source[at] == ' ' || source[at] == '\t')) at++;
      return at < length && source[at] == '=';
    }
    if ((wlen == 3 && memcmp(word, "use", 3) == 0) || (wlen == 6 && memcmp(word, "extend", 6) == 0)) {
      unsigned char ch = (unsigned char)source[at];
      if (ch != '=' && ch != '{' && ch != ':' && ch != '\n' && ch != '\r') {
        if (!(ch == '/' && at + 1 < length && source[at + 1] == '/')) return 1;
      }
    }
  }
  return 0;
}

/* ------------------------------------------------------------ 0.2 -> 0.3 */

typedef struct {
  const char *source;
  size_t length, at, line_start;
  unsigned line;
  dcf_problem *problem;
  jmp_buf fail;
} v02_state;

static unsigned char v02_peek(const v02_state *s) { return s->at < s->length ? (unsigned char)s->source[s->at] : 0; }
static unsigned char v02_peek_at(const v02_state *s, size_t ahead) {
  return s->at + ahead < s->length ? (unsigned char)s->source[s->at + ahead] : 0;
}

static void v02_fail(v02_state *s, const char *msg) {
  s->problem->line = s->line;
  s->problem->column = (unsigned)(s->at - s->line_start + 1);
  s->problem->path[0] = 0;
  snprintf(s->problem->message, sizeof(s->problem->message), "%s", msg);
  longjmp(s->fail, 1);
}

static void v02_skip_ws_copy(v02_state *s, buffer *out, int newlines) {
  while (s->at < s->length) {
    unsigned char c = v02_peek(s);
    if (c == ' ' || c == '\t') {
      buf_put_n(out, s->source + s->at, 1);
      s->at++;
      continue;
    }
    if (c == '/' && v02_peek_at(s, 1) == '/') {
      size_t start = s->at;
      while (s->at < s->length && v02_peek(s) != '\n' && v02_peek(s) != '\r') s->at++;
      buf_put_n(out, s->source + start, s->at - start);
      continue;
    }
    if (newlines && (c == '\n' || c == '\r')) {
      if (c == '\r' && v02_peek_at(s, 1) == '\n') {
        buf_put(out, "\r\n");
        s->at += 2;
      } else {
        buf_put_n(out, s->source + s->at, 1);
        s->at++;
      }
      s->line++;
      s->line_start = s->at;
      continue;
    }
    break;
  }
}

static void v02_copy_string(v02_state *s, buffer *out) {
  size_t start = s->at;
  if (v02_peek(s) == '"' && v02_peek_at(s, 1) == '"' && v02_peek_at(s, 2) == '"') {
    s->at += 3;
    while (s->at < s->length && v02_peek(s) != '\n') s->at++;
    if (s->at < s->length) { s->at++; s->line++; s->line_start = s->at; }
    while (s->at < s->length) {
      size_t line_begin = s->at;
      while (s->at < s->length && (v02_peek(s) == ' ' || v02_peek(s) == '\t')) s->at++;
      if (s->at + 3 <= s->length && memcmp(s->source + s->at, "\"\"\"", 3) == 0) {
        s->at += 3;
        buf_put_n(out, s->source + start, s->at - start);
        return;
      }
      s->at = line_begin;
      while (s->at < s->length && v02_peek(s) != '\n') s->at++;
      if (s->at < s->length) { s->at++; s->line++; s->line_start = s->at; }
    }
    v02_fail(s, "unterminated \"\"\" block");
  }
  if (v02_peek(s) == '"') {
    s->at++;
    while (s->at < s->length && v02_peek(s) != '"' && v02_peek(s) != '\n') {
      if (v02_peek(s) == '\\' && s->at + 1 < s->length) s->at++;
      s->at++;
    }
    if (v02_peek(s) != '"') v02_fail(s, "unterminated string");
    s->at++;
    buf_put_n(out, s->source + start, s->at - start);
    return;
  }
  if (v02_peek(s) == '`') {
    s->at++;
    while (s->at < s->length && v02_peek(s) != '`' && v02_peek(s) != '\n') s->at++;
    if (v02_peek(s) != '`') v02_fail(s, "unterminated raw string");
    s->at++;
    buf_put_n(out, s->source + start, s->at - start);
  }
}

static void v02_copy_value(v02_state *s, buffer *out) {
  unsigned char c = v02_peek(s);
  if (c == '"' || c == '`') { v02_copy_string(s, out); return; }
  if (c == '[' || c == '{') {
    unsigned char close = c == '{' ? '}' : ']';
    buf_put_n(out, s->source + s->at, 1);
    s->at++;
    size_t depth = 1;
    while (s->at < s->length && depth > 0) {
      v02_skip_ws_copy(s, out, 1);
      unsigned char ch = v02_peek(s);
      if (ch == '"' || ch == '`') v02_copy_string(s, out);
      else if (ch == c) { depth++; buf_put_n(out, s->source + s->at, 1); s->at++; }
      else if (ch == close) { depth--; buf_put_n(out, s->source + s->at, 1); s->at++; }
      else if (ch != 0) { buf_put_n(out, s->source + s->at, 1); s->at++; }
    }
    if (depth > 0) v02_fail(s, "unterminated container");
    return;
  }
  size_t start = s->at;
  while (s->at < s->length) {
    unsigned char ch = v02_peek(s);
    if (ch == ' ' || ch == '\t' || ch == ',' || ch == ']' || ch == '}' || ch == '\n' || ch == '\r' || ch == '|') break;
    s->at++;
  }
  if (s->at == start) v02_fail(s, "unexpected token");
  buf_put_n(out, s->source + start, s->at - start);
}

static void v02_members(v02_state *s, buffer *out, unsigned char closing);

static void v02_copy_type(v02_state *s, buffer *out) {
  unsigned char c = v02_peek(s);
  if (c == '{') {
    buf_put(out, "{");
    s->at++;
    v02_members(s, out, '}');
    return;
  }
  if (c == '[') {
    buf_put(out, "[");
    s->at++;
    v02_skip_ws_copy(s, out, 1);
    v02_copy_type(s, out);
    while (s->at < s->length) {
      v02_skip_ws_copy(s, out, 1);
      if (v02_peek(s) == ']') {
        buf_put(out, "]");
        s->at++;
        return;
      }
      v02_copy_value(s, out);
    }
    v02_fail(s, "expected \"]\"");
  }
  if (s->at + 3 <= s->length && memcmp(s->source + s->at, "map", 3) == 0) {
    size_t after = s->at + 3;
    if (after < s->length && (s->source[after] == '[' || s->source[after] == ' ' || s->source[after] == '\t')) {
      size_t scan = after;
      while (scan < s->length && (s->source[scan] == ' ' || s->source[scan] == '\t')) scan++;
      if (scan < s->length && (s->source[scan] == '[' || s->source[scan] == '{')) {
        unsigned char close = s->source[scan] == '{' ? '}' : ']';
        buf_put(out, "map {");
        s->at = scan + 1;
        unsigned char nxt = v02_peek(s);
        if (nxt != ' ' && nxt != '\t' && nxt != '\n' && nxt != '\r') buf_put(out, " ");
        v02_skip_ws_copy(s, out, 1);
        v02_copy_type(s, out);
        while (s->at < s->length) {
          v02_skip_ws_copy(s, out, 1);
          if (v02_peek(s) == close) {
            if (out->length > 0 && out->data[out->length - 1] != ' ' && out->data[out->length - 1] != '\t' &&
                out->data[out->length - 1] != '\n')
              buf_put(out, " ");
            buf_put(out, "}");
            s->at++;
            return;
          }
          v02_copy_value(s, out);
        }
        v02_fail(s, "expected closing delimiter for map");
      }
    }
  }
  v02_copy_value(s, out);
  for (;;) {
    size_t saved = s->at, saved_ls = s->line_start;
    unsigned saved_line = s->line;
    buffer tmp = {0};
    v02_skip_ws_copy(s, &tmp, 0);
    if (v02_peek(s) != '|') {
      free(tmp.data);
      s->at = saved;
      s->line = saved_line;
      s->line_start = saved_ls;
      return;
    }
    if (tmp.length) buf_put_n(out, tmp.data, tmp.length);
    free(tmp.data);
    buf_put(out, "|");
    s->at++;
    v02_skip_ws_copy(s, out, 1);
    v02_copy_value(s, out);
  }
}

static void v02_members(v02_state *s, buffer *out, unsigned char closing) {
  for (;;) {
    v02_skip_ws_copy(s, out, 1);
    if (s->at >= s->length) {
      if (closing == 0) return;
      v02_fail(s, "expected \"}\"");
    }
    if (closing != 0 && v02_peek(s) == closing) {
      buf_put(out, "}");
      s->at++;
      return;
    }
    buffer key_buf = {0}, body_buf = {0};
    int is_bare_kw = 0;
    if (v02_peek(s) == '"') {
      v02_copy_string(s, &key_buf);
    } else if (isalpha(v02_peek(s)) || v02_peek(s) == '_') {
      size_t kstart = s->at;
      while (s->at < s->length && (isalnum(v02_peek(s)) || v02_peek(s) == '_')) s->at++;
      buf_put_n(&key_buf, s->source + kstart, s->at - kstart);
      is_bare_kw = 1;
    } else {
      free(key_buf.data);
      v02_fail(s, "expected a key");
    }
    if (is_bare_kw && closing == 0 && key_buf.length == 4 && memcmp(key_buf.data, "type", 4) == 0 &&
        (v02_peek(s) == ' ' || v02_peek(s) == '\t')) {
      size_t sp = s->at, sls = s->line_start;
      unsigned sl = s->line;
      buffer ws = {0};
      v02_skip_ws_copy(s, &ws, 0);
      if (isalpha(v02_peek(s)) || v02_peek(s) == '_') {
        buf_put(out, "type");
        if (ws.length) buf_put_n(out, ws.data, ws.length);
        free(ws.data);
        free(key_buf.data);
        size_t nstart = s->at;
        while (s->at < s->length && (isalnum(v02_peek(s)) || v02_peek(s) == '_')) s->at++;
        buf_put_n(out, s->source + nstart, s->at - nstart);
        v02_skip_ws_copy(s, out, 0);
        if (v02_peek(s) != '=') v02_fail(s, "expected \"=\" after type alias name");
        buf_put(out, "=");
        s->at++;
        v02_skip_ws_copy(s, out, 0);
        v02_copy_type(s, out);
        for (;;) {
          size_t mp = s->at, mls = s->line_start;
          unsigned ml = s->line;
          buffer mws = {0};
          v02_skip_ws_copy(s, &mws, 0);
          unsigned char ch = v02_peek(s);
          if (isalpha(ch) || ch == '_') {
            size_t ws2 = s->at;
            while (s->at < s->length && (isalnum(v02_peek(s)) || v02_peek(s) == '_')) s->at++;
            size_t wn2 = s->at - ws2;
            if ((wn2 == 3 && (memcmp(s->source + ws2, "min", 3) == 0 || memcmp(s->source + ws2, "max", 3) == 0)) ||
                (wn2 == 6 && memcmp(s->source + ws2, "format", 6) == 0)) {
              if (mws.length) buf_put_n(out, mws.data, mws.length);
              free(mws.data);
              buf_put_n(out, s->source + ws2, wn2);
              v02_skip_ws_copy(s, out, 0);
              v02_copy_value(s, out);
              continue;
            }
          }
          free(mws.data);
          s->at = mp; s->line = ml; s->line_start = mls;
          break;
        }
        continue;
      }
      free(ws.data);
      s->at = sp; s->line = sl; s->line_start = sls;
    }
    if (is_bare_kw && ((key_buf.length == 3 && memcmp(key_buf.data, "use", 3) == 0) ||
                       (key_buf.length == 6 && memcmp(key_buf.data, "extend", 6) == 0)) &&
        (v02_peek(s) == ' ' || v02_peek(s) == '\t')) {
      size_t sp = s->at, sls = s->line_start;
      unsigned sl = s->line;
      buffer ws = {0};
      v02_skip_ws_copy(s, &ws, 0);
      unsigned char ch = v02_peek(s);
      if (ch != 0 && ch != ':' && ch != '?' && ch != '=' && ch != '{' && ch != '\n' && ch != '\r') {
        buf_put_n(out, key_buf.data, key_buf.length);
        if (ws.length) buf_put_n(out, ws.data, ws.length);
        free(ws.data);
        free(key_buf.data);
        v02_copy_value(s, out);
        continue;
      }
      free(ws.data);
      s->at = sp; s->line = sl; s->line_start = sls;
    }
    int has_q = 0;
    if (v02_peek(s) == '?') { has_q = 1; s->at++; }
    v02_skip_ws_copy(s, &body_buf, 0);
    if (v02_peek(s) != ':') {
      free(key_buf.data);
      free(body_buf.data);
      v02_fail(s, "expected \":\" after the key");
    }
    buf_put(&body_buf, ":");
    s->at++;
    v02_skip_ws_copy(s, &body_buf, 0);
    v02_copy_type(s, &body_buf);
    int has_default = 0, has_required = 0;
    for (;;) {
      size_t saved = s->at, saved_ls = s->line_start;
      unsigned saved_line = s->line;
      buffer ws_buf = {0};
      v02_skip_ws_copy(s, &ws_buf, 0);
      unsigned char ch = v02_peek(s);
      if (ch == '=') {
        has_default = 1;
        if (ws_buf.length) buf_put_n(&body_buf, ws_buf.data, ws_buf.length);
        free(ws_buf.data);
        buf_put(&body_buf, "=");
        s->at++;
        v02_skip_ws_copy(s, &body_buf, 0);
        v02_copy_value(s, &body_buf);
        continue;
      }
      if (isalpha(ch) || ch == '_') {
        size_t wstart = s->at;
        while (s->at < s->length && (isalnum(v02_peek(s)) || v02_peek(s) == '_')) s->at++;
        size_t wn = s->at - wstart;
        if (wn == 8 && memcmp(s->source + wstart, "required", 8) == 0) {
          has_required = 1;
          free(ws_buf.data);
          continue;
        }
        if ((wn == 3 && (memcmp(s->source + wstart, "min", 3) == 0 || memcmp(s->source + wstart, "max", 3) == 0)) ||
            (wn == 6 && memcmp(s->source + wstart, "format", 6) == 0)) {
          if (ws_buf.length) buf_put_n(&body_buf, ws_buf.data, ws_buf.length);
          free(ws_buf.data);
          buf_put_n(&body_buf, s->source + wstart, wn);
          v02_skip_ws_copy(s, &body_buf, 0);
          v02_copy_value(s, &body_buf);
          continue;
        }
      }
      free(ws_buf.data);
      s->at = saved;
      s->line = saved_line;
      s->line_start = saved_ls;
      break;
    }
    if (key_buf.length) buf_put_n(out, key_buf.data, key_buf.length);
    if (has_q || (!has_required && !has_default)) buf_put(out, "?");
    if (body_buf.length) buf_put_n(out, body_buf.data, body_buf.length);
    free(key_buf.data);
    free(body_buf.data);
    v02_skip_ws_copy(s, out, 0);
    if (v02_peek(s) == ',') { buf_put(out, ","); s->at++; }
  }
}

/* ------------------------------------------------------------ 0.1 -> 0.3 */

typedef struct {
  const char *source;
  size_t length;
  size_t *starts;
  size_t lines;
  buffer output;
  dcf_problem *problem;
  jmp_buf fail;
} migration;

static void put_n(migration *m, const char *text, size_t n) { buf_put_n(&m->output, text, n); }
static void put(migration *m, const char *text) { buf_put(&m->output, text); }
static void put_indent(migration *m, size_t indent) { for (size_t i = 0; i < indent; i++) put(m, " "); }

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
      put_n(m, &text[i], 1);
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
      if (v->count == 0) { put(m, "{}"); break; }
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
                                      "usize", "float", "f64", "f32", "duration", "size"};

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
  if (strcmp(name, "string") != 0 && !known(scalars + 2, 16, name))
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
    if (inner && (strcmp(s->key, "default") == 0 || strcmp(s->key, "required") == 0))
      complain(m, s->key_line, s->key_column, path, "DCF 0.3 cannot write %s on a list item or map value", s->key);
  }
  const dcf_value *type = dcf_get(rule, "type");
  if (missing(type)) complain(m, rule->line, rule->column, path, "the rule has no type");
  if (type->kind != DCF_STRING) complain(m, type->line, type->column, path, "type is a string, such as \"u16\"");
  const char *name = type->text;
  int is_table = strcmp(name, "table") == 0, is_list = strcmp(name, "list") == 0, is_map = strcmp(name, "map") == 0;
  if (!known(scalars, 18, name) && !is_table && !is_list && !is_map)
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
      complain(m, type->line, type->column, path, "DCF 0.3 lists need an item type: add item { type = \"...\" }");
    put(m, "[");
    emit_type(m, item, indent, path, 1);
    put(m, "]");
  } else if (is_map) {
    if (missing(value))
      complain(m, type->line, type->column, path, "DCF 0.3 maps need a value type: add value { type = \"...\" }");
    put(m, "map { ");
    emit_type(m, value, indent, path, 1);
    put(m, " }");
  } else {
    put(m, name);
  }
  if (!inner) {
    const dcf_value *def = dcf_get(rule, "default");
    if (!missing(def)) {
      put(m, " = ");
      put_value(m, def);
    }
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
      if (n > 0) { put(m, " "); put_n(m, piece, n); }
      put(m, "\n");
      if (!stop) break;
      piece = stop + 1;
    }
  }
  const dcf_value *required = dcf_get(rule, "required");
  int is_req = 0;
  if (!missing(required)) {
    if (required->kind != DCF_BOOL) complain(m, required->line, required->column, path, "required is true or false");
    is_req = required->boolean;
  }
  int has_def = !missing(dcf_get(rule, "default"));
  if (is_req && has_def)
    complain(m, required->key_line, required->key_column, path, "a member cannot be required and have a default");
  put_indent(m, indent);
  put_key(m, rule->key, rule->key_length);
  if (!is_req && !has_def) put(m, "?");
  put(m, ": ");
  emit_type(m, rule, indent, path, 0);
  put(m, "\n");
}

static int migrate(const char *path, const char *text, size_t length) {
  dcf_problem problem;
  buffer result = {0};
  if (looks_like_v02(text, length)) {
    v02_state s = {0};
    s.source = text;
    s.length = length;
    s.line = 1;
    s.problem = &problem;
    if (length >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0) { s.at = 3; s.line_start = 3; }
    buf_put(&result, "");
    if (setjmp(s.fail)) {
      free(result.data);
      return report(path, &problem);
    }
    v02_members(&s, &result, 0);
  } else {
    dcf_document *document = NULL;
    if (dcf_parse(text, length, &document, &problem) != DCF_OK) return report(path, &problem);
    migration *m = calloc(1, sizeof(migration));
    if (!m) { dcf_free(document); return 1; }
    m->source = text;
    m->length = length;
    m->problem = &problem;
    m->lines = 1;
    for (size_t i = 0; i < length; i++) if (text[i] == '\n') m->lines++;
    m->starts = malloc(m->lines * sizeof(size_t));
    if (!m->starts) { free(m); dcf_free(document); return 1; }
    m->starts[0] = 0;
    for (size_t i = 0, line = 1; i < length; i++) if (text[i] == '\n') m->starts[line++] = i + 1;
    put(m, "");
    if (setjmp(m->fail)) {
      dcf_free(document);
      free(m->output.data);
      free(m->starts);
      free(m);
      return report(path, &problem);
    }
    int first = 1;
    for (const dcf_value *member = dcf_root(document)->first; member; member = member->next) {
      emit_rule(m, member, 0, "", first, 1);
      first = 0;
    }
    if (first) {
      size_t last = m->lines, n = 0;
      while (last >= 1 && (line_text(m, last, &n), n == 0)) last--;
      emit_comments(m, (unsigned)last + 1, 0, 1, 1);
    }
    dcf_free(document);
    result = m->output;
    free(m->starts);
    free(m);
  }
  dcf_schema *schema = NULL;
  dcf_problem check;
  if (dcf_schema_parse(result.data, result.length, &schema, &check) != DCF_OK) {
    problem.line = 1;
    problem.column = 1;
    problem.path[0] = 0;
    snprintf(problem.message, sizeof(problem.message), "the converted schema does not read back, at its line %u:%u: %.180s",
             check.line, check.column, check.message);
    free(result.data);
    return report(path, &problem);
  }
  dcf_schema_free(schema);
  fwrite(result.data, 1, result.length, stdout);
  free(result.data);
  return 0;
}

static int is_abs_path_c(const char *p) {
  if (!p || !p[0]) return 0;
  if (p[0] == '/' || p[0] == '\\') return 1;
  return p[1] == ':' && (p[2] == '/' || p[2] == '\\');
}

static char *normalize_path_c(const char *path) {
  if (!path || !path[0]) {
    char *empty = (char *)malloc(1);
    if (empty) empty[0] = 0;
    return empty;
  }
  char prefix[4];
  prefix[0] = 0;
  const char *rest = path;
  int is_abs = 0;
  if (path[0] && path[1] == ':' && (path[2] == '/' || path[2] == '\\')) {
    prefix[0] = path[0]; prefix[1] = ':'; prefix[2] = '/'; prefix[3] = 0;
    rest = path + 3;
    is_abs = 1;
  } else if (path[0] == '/' || path[0] == '\\') {
    prefix[0] = '/'; prefix[1] = 0;
    rest = path + 1;
    is_abs = 1;
  }
  const char *parts[128];
  size_t lens[128];
  size_t count = 0;
  size_t i = 0;
  while (rest[i]) {
    while (rest[i] == '/' || rest[i] == '\\') i++;
    if (!rest[i]) break;
    size_t start = i;
    while (rest[i] && rest[i] != '/' && rest[i] != '\\') i++;
    size_t len = i - start;
    if (len == 1 && rest[start] == '.') continue;
    if (len == 2 && rest[start] == '.' && rest[start + 1] == '.') {
      if (count > 0 && !(lens[count - 1] == 2 && memcmp(parts[count - 1], "..", 2) == 0)) {
        count--;
        continue;
      }
      if (is_abs) continue;
    }
    if (count < 128) {
      parts[count] = rest + start;
      lens[count] = len;
      count++;
    }
  }
  size_t total = strlen(prefix);
  for (size_t k = 0; k < count; k++) total += lens[k] + (k > 0 ? 1 : 0);
  char *out = (char *)malloc(total + 2);
  if (!out) return NULL;
  size_t at = 0;
  for (size_t k = 0; prefix[k]; k++) out[at++] = prefix[k];
  for (size_t k = 0; k < count; k++) {
    if (k > 0) out[at++] = '/';
    memcpy(out + at, parts[k], lens[k]);
    at += lens[k];
  }
  if (at == 0) out[at++] = '.';
  out[at] = 0;
  return out;
}

typedef struct {
  char *name;
  char *dir;
} c_schema_prefix;

static c_schema_prefix g_c_prefixes[64];
static size_t g_c_prefix_count = 0;

static int c_add_schema_prefix(const char *spec) {
  if (!spec || g_c_prefix_count >= 64) return 0;
  const char *eq = strchr(spec, '=');
  if (!eq || eq == spec || !eq[1]) return 0;
  size_t nlen = (size_t)(eq - spec);
  size_t dlen = strlen(eq + 1);
  char *name = (char *)malloc(nlen + 1);
  char *dir = (char *)malloc(dlen + 1);
  if (!name || !dir) { free(name); free(dir); return 0; }
  memcpy(name, spec, nlen); name[nlen] = 0;
  memcpy(dir, eq + 1, dlen + 1);
  g_c_prefixes[g_c_prefix_count].name = name;
  g_c_prefixes[g_c_prefix_count].dir = dir;
  g_c_prefix_count++;
  return 1;
}

static void c_free_schema_prefixes(void) {
  for (size_t i = 0; i < g_c_prefix_count; i++) {
    free(g_c_prefixes[i].name);
    free(g_c_prefixes[i].dir);
  }
  g_c_prefix_count = 0;
}

static int c_file_exists(const char *path) {
  if (!path || !path[0]) return 0;
  FILE *f = fopen(path, "rb");
  if (f) { fclose(f); return 1; }
  return 0;
}

static char *c_expand_tilde(const char *target) {
  if (!target || !target[0]) return NULL;
  if (target[0] == '~' && (target[1] == '/' || target[1] == '\\')) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = getenv("USERPROFILE");
    if (home && home[0]) {
      size_t hlen = strlen(home);
      size_t rlen = strlen(target + 1);
      char *joined = (char *)malloc(hlen + rlen + 1);
      if (!joined) return NULL;
      memcpy(joined, home, hlen);
      memcpy(joined + hlen, target + 1, rlen + 1);
      char *norm = normalize_path_c(joined);
      free(joined);
      return norm;
    }
  }
  return normalize_path_c(target);
}

static char *c_lookup_schema_prefix(const char *name, size_t nlen) {
  for (size_t i = 0; i < g_c_prefix_count; i++) {
    if (strlen(g_c_prefixes[i].name) == nlen && memcmp(g_c_prefixes[i].name, name, nlen) == 0) {
      return c_expand_tilde(g_c_prefixes[i].dir);
    }
  }
  const char *env = getenv("DCF_SCHEMA_PREFIXES");
  if (env && env[0]) {
    const char *p = env;
    while (*p) {
      const char *end = p;
      while (*end && *end != ':' && *end != ';' && *end != ',') end++;
      const char *eq = p;
      while (eq < end && *eq != '=') eq++;
      if (eq > p && eq + 1 < end && (size_t)(eq - p) == nlen && memcmp(p, name, nlen) == 0) {
        size_t vlen = (size_t)(end - (eq + 1));
        char *tmp = (char *)malloc(vlen + 1);
        if (!tmp) return NULL;
        memcpy(tmp, eq + 1, vlen); tmp[vlen] = 0;
        char *res = c_expand_tilde(tmp);
        free(tmp);
        return res;
      }
      p = *end ? end + 1 : end;
    }
  }
  /* Check ~/.config/dcf/prefixes.dcf (or $XDG_CONFIG_HOME/dcf/prefixes.dcf) */
  const char *xdg = getenv("XDG_CONFIG_HOME");
  const char *home = getenv("HOME");
  if (!home || !home[0]) home = getenv("USERPROFILE");
  char *reg_path = NULL;
  if (xdg && xdg[0]) {
    size_t l = strlen(xdg) + 20;
    reg_path = (char *)malloc(l);
    if (reg_path) snprintf(reg_path, l, "%s/dcf/prefixes.dcf", xdg);
  } else if (home && home[0]) {
    size_t l = strlen(home) + 28;
    reg_path = (char *)malloc(l);
    if (reg_path) snprintf(reg_path, l, "%s/.config/dcf/prefixes.dcf", home);
  }
  if (reg_path) {
    size_t rlen = 0;
    char *rtxt = read_file(reg_path, &rlen);
    free(reg_path);
    if (rtxt) {
      dcf_document *doc = NULL;
      dcf_problem prob;
      if (dcf_parse(rtxt, rlen, &doc, &prob) == DCF_OK && doc) {
        char *kbuf = (char *)malloc(nlen + 1);
        if (kbuf) {
          memcpy(kbuf, name, nlen); kbuf[nlen] = 0;
          const dcf_value *v = dcf_get(dcf_root(doc), kbuf);
          free(kbuf);
          if (v && v->kind == DCF_STRING) {
            size_t slen = 0;
            const char *s = dcf_string(v, &slen);
            if (s && slen > 0) {
              char *tmp = (char *)malloc(slen + 1);
              if (tmp) {
                memcpy(tmp, s, slen); tmp[slen] = 0;
                char *res = c_expand_tilde(tmp);
                free(tmp);
                dcf_free(doc);
                free(rtxt);
                return res;
              }
            }
          }
        }
        dcf_free(doc);
      }
      free(rtxt);
    }
  }
  /* Convention fallback: ~/.<name>/schemas */
  if (home && home[0]) {
    size_t l = strlen(home) + nlen + 16;
    char *conv = (char *)malloc(l);
    if (conv) {
      snprintf(conv, l, "%s/.%.*s/schemas", home, (int)nlen, name);
      char *norm = normalize_path_c(conv);
      free(conv);
      return norm;
    }
  }
  return NULL;
}

static int c_valid_prefix_name(const char *name, size_t nlen) {
  if (!name || nlen == 0) return 0;
  for (size_t i = 0; i < nlen; i++) {
    unsigned char c = (unsigned char)name[i];
    if (!(isalnum(c) || c == '_' || c == '-')) return 0;
  }
  return 1;
}

static int c_path_within_root(const char *path, const char *root) {
  if (!path || !root || !path[0] || !root[0]) return 0;
  size_t rlen = strlen(root);
  size_t plen = strlen(path);
  if (plen == rlen && memcmp(path, root, rlen) == 0) return 1;
  if (plen < rlen || memcmp(path, root, rlen) != 0) return 0;
  if (root[rlen - 1] == '/') return 1;
  return plen > rlen && path[rlen] == '/';
}

static char *resolve_relative_path_c(const char *from_file, const char *target) {
  if (!target || !target[0]) return NULL;
  if (target[0] == '$') {
    const char *slash = target + 1;
    while (*slash && *slash != '/' && *slash != '\\') slash++;
    if (slash <= target + 1 || !*slash || !slash[1]) return NULL;
    size_t nlen = (size_t)(slash - (target + 1));
    const char *rest = slash + 1;
    if (!c_valid_prefix_name(target + 1, nlen) || is_abs_path_c(rest)) return NULL;
    char *base = c_lookup_schema_prefix(target + 1, nlen);
    if (!base || !base[0]) { free(base); return NULL; }
    char *base_norm = normalize_path_c(base);
    free(base);
    if (!base_norm || !base_norm[0]) { free(base_norm); return NULL; }
    size_t blen = strlen(base_norm);
    size_t rlen = strlen(rest);
    char *joined = (char *)malloc(blen + 1 + rlen + 16);
    if (!joined) { free(base_norm); return NULL; }
    snprintf(joined, blen + 1 + rlen + 16, "%s/%s", base_norm, rest);
    char *cand = normalize_path_c(joined);
    if (!cand || !c_path_within_root(cand, base_norm)) {
      free(cand);
      free(joined);
      free(base_norm);
      return NULL;
    }
    if (!(rlen >= 4 && strcmp(rest + rlen - 4, ".dcf") == 0) && !c_file_exists(cand)) {
      snprintf(joined, blen + 1 + rlen + 16, "%s/%s.schema.dcf", base_norm, rest);
      char *with_ext = normalize_path_c(joined);
      if (with_ext && c_path_within_root(with_ext, base_norm) && c_file_exists(with_ext)) {
        free(cand);
        free(joined);
        free(base_norm);
        return with_ext;
      }
      free(with_ext);
    }
    free(joined);
    free(base_norm);
    return cand;
  }
  if (target[0] == '~' && (target[1] == '/' || target[1] == '\\')) {
    return c_expand_tilde(target);
  }
  if (is_abs_path_c(target)) return normalize_path_c(target);
  size_t dir_len = 0;
  int found_sep = 0;
  if (from_file) {
    for (size_t i = 0; from_file[i]; i++) {
      if (from_file[i] == '/' || from_file[i] == '\\') {
        dir_len = i == 0 ? 1 : i;
        found_sep = 1;
      }
    }
  }
  if (!found_sep) return normalize_path_c(target);
  size_t tlen = strlen(target);
  char *joined = (char *)malloc(dir_len + 1 + tlen + 1);
  if (!joined) return NULL;
  memcpy(joined, from_file, dir_len);
  size_t at = dir_len;
  if (dir_len != 1 || from_file[0] != '/') joined[at++] = '/';
  memcpy(joined + at, target, tlen + 1);
  char *norm = normalize_path_c(joined);
  free(joined);
  return norm;
}

static int c_schema_loader(void *user, const char *from_path, const char *import_path,
                           char **out_resolved, char **out_text, size_t *out_length,
                           char *err_buf, size_t err_cap) {
  (void)user;
  char *resolved = resolve_relative_path_c(from_path, import_path);
  if (!resolved) {
    snprintf(err_buf, err_cap, "cannot resolve imported schema \"%s\"", import_path);
    return 0;
  }
  size_t len = 0;
  char *text = read_file(resolved, &len);
  if (!text) {
    snprintf(err_buf, err_cap, "cannot read imported schema \"%s\"", import_path);
    free(resolved);
    return 0;
  }
  *out_resolved = resolved;
  *out_text = text;
  *out_length = len;
  return 1;
}

static size_t extract_schema_headers_c(const char *file_path, const char *source, size_t length,
                                       char **out_paths, size_t max_paths, int *out_disabled) {
  if (out_disabled) *out_disabled = 0;
  size_t at = 0;
  if (length >= 3 && (unsigned char)source[0] == 0xef && (unsigned char)source[1] == 0xbb && (unsigned char)source[2] == 0xbf)
    at = 3;
  size_t count = 0;
  for (size_t line_idx = 0; line_idx < 64 && at < length; line_idx++) {
    size_t lstart = at;
    while (at < length && source[at] != '\n') at++;
    size_t lend = at;
    if (at < length && source[at] == '\n') at++;
    if (lend > lstart && source[lend - 1] == '\r') lend--;
    size_t s = lstart;
    while (s < lend && (source[s] == ' ' || source[s] == '\t')) s++;
    if (s == lend) continue;
    size_t tlen = lend - s;
    const char *trimmed = source + s;
    if (tlen > 9 && memcmp(trimmed, "//@schema", 9) == 0 && (trimmed[9] == ' ' || trimmed[9] == '\t')) {
      size_t r = 10;
      while (r < tlen && (trimmed[r] == ' ' || trimmed[r] == '\t')) r++;
      size_t e = tlen;
      while (e > r && (trimmed[e - 1] == ' ' || trimmed[e - 1] == '\t')) e--;
      if ((e - r == 3 && memcmp(trimmed + r, "off", 3) == 0) ||
          (e - r == 4 && memcmp(trimmed + r, "none", 4) == 0)) {
        for (size_t k = 0; k < count; k++) free(out_paths[k]);
        if (out_disabled) *out_disabled = 1;
        return 0;
      }
      if (e >= r + 2 && trimmed[r] == '"' && trimmed[e - 1] == '"') { r++; e--; }
      if (e > r && count < max_paths) {
        char *rel = (char *)malloc(e - r + 1);
        if (rel) {
          memcpy(rel, trimmed + r, e - r);
          rel[e - r] = 0;
          char *resolved = resolve_relative_path_c(file_path, rel);
          free(rel);
          if (!resolved) resolved = (char *)calloc(1, 1);
          if (resolved) out_paths[count++] = resolved;
        }
      }
      continue;
    }
    if (!(tlen >= 2 && trimmed[0] == '/' && trimmed[1] == '/')) break;
  }
  return count;
}

static void collect_schema_headers_recursive_c(const char *file_path, const char *source, size_t length,
                                               char **out_paths, size_t *out_count, size_t max_paths, int depth) {
  if (depth > 16 || *out_count >= max_paths) return;
  char *local[32];
  int disabled = 0;
  size_t lcount = extract_schema_headers_c(file_path, source, length, local, 32, &disabled);
  if (disabled) return;
  if (lcount > 0) {
    for (size_t i = 0; i < lcount; i++) {
      int dup = 0;
      for (size_t k = 0; k < *out_count; k++) {
        if (strcmp(out_paths[k], local[i]) == 0) { dup = 1; break; }
      }
      if (!dup && *out_count < max_paths) {
        out_paths[(*out_count)++] = local[i];
      } else {
        free(local[i]);
      }
    }
    return;
  }
  size_t brace_depth = 0;
  size_t at = 0;
  if (length >= 3 && (unsigned char)source[0] == 0xef && (unsigned char)source[1] == 0xbb && (unsigned char)source[2] == 0xbf)
    at = 3;
  while (at < length) {
    size_t lstart = at;
    while (at < length && source[at] != '\n') at++;
    size_t lend = at;
    if (at < length && source[at] == '\n') at++;
    if (lend > lstart && source[lend - 1] == '\r') lend--;
    size_t s = lstart;
    while (s < lend && (source[s] == ' ' || source[s] == '\t')) s++;
    size_t tlen = lend - s;
    const char *trimmed = source + s;
    if (brace_depth == 0 && tlen > 6 && memcmp(trimmed, "extend", 6) == 0 && (trimmed[6] == ' ' || trimmed[6] == '\t')) {
      size_t r = 7;
      while (r < tlen && (trimmed[r] == ' ' || trimmed[r] == '\t')) r++;
      if (r < tlen) {
        char ch = trimmed[r];
        if (ch != '=' && ch != '{' && ch != ':' && ch != '?' && ch != ',' && ch != '}' &&
            !(ch == '.' && r + 1 < tlen && trimmed[r + 1] >= '0' && trimmed[r + 1] <= '9') &&
            !(ch == '/' && r + 1 < tlen && trimmed[r + 1] == '/')) {
          size_t ps = r, pe = r;
          if (ch == '"') {
            ps = r + 1;
            pe = ps;
            while (pe < tlen && trimmed[pe] != '"') pe++;
            if (pe >= tlen) pe = ps;
          } else {
            while (pe < tlen && trimmed[pe] != ' ' && trimmed[pe] != '\t' && trimmed[pe] != ',' && trimmed[pe] != '}') {
              if (trimmed[pe] == '/' && pe + 1 < tlen && trimmed[pe + 1] == '/') break;
              pe++;
            }
          }
          if (pe > ps) {
            char *rel = (char *)malloc(pe - ps + 1);
            if (rel) {
              memcpy(rel, trimmed + ps, pe - ps);
              rel[pe - ps] = 0;
              char *resolved = resolve_relative_path_c(file_path, rel);
              free(rel);
              if (resolved) {
                size_t sub_len = 0;
                char *sub_text = read_file(resolved, &sub_len);
                if (sub_text) {
                  collect_schema_headers_recursive_c(resolved, sub_text, sub_len, out_paths, out_count, max_paths, depth + 1);
                  free(sub_text);
                }
                free(resolved);
              }
            }
          }
        }
      }
    }
    int in_q = 0, in_raw = 0;
    for (size_t i = 0; i < tlen; i++) {
      char c = trimmed[i];
      if (in_raw) { if (c == '`') in_raw = 0; continue; }
      if (in_q) { if (c == '\\' && i + 1 < tlen) { i++; continue; } if (c == '"') in_q = 0; continue; }
      if (c == '/' && i + 1 < tlen && trimmed[i + 1] == '/') break;
      if (c == '"') in_q = 1;
      else if (c == '`') in_raw = 1;
      else if (c == '{') brace_depth++;
      else if (c == '}' && brace_depth > 0) brace_depth--;
    }
  }
}

static size_t extract_schema_headers_with_extend_c(const char *file_path, const char *source, size_t length,
                                                   char **out_paths, size_t max_paths) {
  size_t count = 0;
  collect_schema_headers_recursive_c(file_path, source, length, out_paths, &count, max_paths, 0);
  return count;
}

static int usage(void) {
  fputs("usage: dcf-c check FILE [OVERLAY...] [--schema SCHEMA]... [--no-schema] | dcf-c schema SCHEMA | "
        "dcf-c json FILE [OVERLAY...] [--schema SCHEMA]... [--resolve] [--typed] [--safe-numbers] | "
        "dcf-c migrate-schema SCHEMA | dcf-c version\n",
        stderr);
  return 2;
}

int main(int argc, char **argv) {
  atexit(c_free_schema_prefixes);
  if (argc < 2) return usage();
  const char *command = argv[1];
  if (strcmp(command, "version") == 0) {
    printf("dcf-c %s\n", DCF_VERSION);
    return 0;
  }
  if (argc < 3) return usage();
  dcf_problem problem;
  if (strcmp(command, "migrate-schema") == 0) {
    if (argc != 3) return usage();
    size_t length = 0;
    char *text = read_file(argv[2], &length);
    if (!text) { fprintf(stderr, "dcf-c: %s: cannot read\n", argv[2]); return 1; }
    int status = migrate(argv[2], text, length);
    free(text);
    return status;
  }
  if (strcmp(command, "schema") == 0) {
    if (argc != 3) return usage();
    size_t length = 0;
    char *text = read_file(argv[2], &length);
    if (!text) { fprintf(stderr, "dcf-c: %s: cannot read\n", argv[2]); return 1; }
    char *base = strcmp(argv[2], "-") == 0 ? NULL : normalize_path_c(argv[2]);
    dcf_schema *schema = NULL;
    int status = dcf_schema_parse_with_loader(text, length, base, c_schema_loader, NULL, &schema, &problem) == DCF_OK
                 ? 0 : report(argv[2], &problem);
    free(base);
    dcf_schema_free(schema);
    free(text);
    return status;
  }
  int is_json = strcmp(command, "json") == 0;
  int is_check = strcmp(command, "check") == 0;
  int is_resolve_cmd = strcmp(command, "resolve") == 0;
  if (!is_json && !is_check && !is_resolve_cmd) return usage();
  int is_typed = 0, do_resolve = 0, safe_numbers = 0, no_schema = 0;
  const char *schema_paths[32];
  size_t schema_count = 0;
  char *owned_schema_paths[32];
  size_t owned_schema_count = 0;
  const char *files[64];
  size_t file_count = 0;
  for (int i = 2; i < argc; i++) {
    if (strcmp(argv[i], "--schema-prefix") == 0) {
      if (i + 1 >= argc || !c_add_schema_prefix(argv[++i])) { c_free_schema_prefixes(); return usage(); }
    } else if (strncmp(argv[i], "--schema-prefix=", 16) == 0) {
      if (!c_add_schema_prefix(argv[i] + 16)) { c_free_schema_prefixes(); return usage(); }
    } else if (strcmp(argv[i], "--schema") == 0) {
      if (i + 1 >= argc || schema_count >= 32) return usage();
      schema_paths[schema_count++] = argv[++i];
    } else if (!is_json && strcmp(argv[i], "--no-schema") == 0) {
      no_schema = 1;
    } else if (is_resolve_cmd && strcmp(argv[i], "--defaults") == 0) {
      do_resolve = 1;
    } else if (is_json && strcmp(argv[i], "--typed") == 0) {
      is_typed = 1;
    } else if (is_json && strcmp(argv[i], "--resolve") == 0) {
      do_resolve = 1;
    } else if (is_json && strcmp(argv[i], "--safe-numbers") == 0) {
      safe_numbers = 1;
    } else if (argv[i][0] == '-' && argv[i][1] != 0) {
      return usage();
    } else {
      if (file_count >= 64) return usage();
      files[file_count++] = argv[i];
    }
  }
  if (file_count == 0) return usage();
  dcf_document *document = NULL;
  char *first_text = NULL;
  size_t first_length = 0;
  for (size_t i = 0; i < file_count; i++) {
    size_t length = 0;
    char *text = read_file(files[i], &length);
    if (!text) {
      free(first_text);
      dcf_free(document);
      fprintf(stderr, "dcf-c: %s: cannot read\n", files[i]);
      return 1;
    }
    dcf_document *layer = NULL;
    char *norm_path = strcmp(files[i], "-") == 0 ? NULL : normalize_path_c(files[i]);
    dcf_status parse_st = dcf_parse_with_loader(text, length, norm_path ? norm_path : "",
                                                c_schema_loader, NULL, &layer, &problem);
    free(norm_path);
    if (parse_st != DCF_OK) {
      free(text);
      free(first_text);
      dcf_free(document);
      return report(files[i], &problem);
    }
    if (i == 0) {
      first_text = text;
      first_length = length;
    } else {
      free(text);
    }
    if (!document) {
      document = layer;
    } else {
      if (dcf_merge(document, dcf_root(layer)) != DCF_OK) {
        dcf_free(layer);
        free(first_text);
        dcf_free(document);
        fputs("dcf-c: out of memory\n", stderr);
        return 1;
      }
      dcf_free(layer);
    }
  }
  if (schema_count == 0 && !no_schema && (is_check || is_resolve_cmd) && first_text) {
    char *norm0 = strcmp(files[0], "-") == 0 ? NULL : normalize_path_c(files[0]);
    owned_schema_count = extract_schema_headers_with_extend_c(norm0 ? norm0 : "", first_text, first_length, owned_schema_paths, 32);
    free(norm0);
    for (size_t si = 0; si < owned_schema_count; si++) schema_paths[schema_count++] = owned_schema_paths[si];
  }
  free(first_text);
  if (do_resolve && is_json && schema_count == 0) {
    for (size_t si = 0; si < owned_schema_count; si++) free(owned_schema_paths[si]);
    dcf_free(document);
    return usage();
  }
  if (schema_count > 0) {
    dcf_schema *schema = NULL;
    for (size_t si = 0; si < schema_count; si++) {
      const char *sp = schema_paths[si];
      size_t schema_length = 0;
      char *schema_text = read_file(sp, &schema_length);
      if (!schema_text) {
        fprintf(stderr, "dcf-c: %s: cannot read\n", sp);
        dcf_schema_free(schema);
        for (size_t k = 0; k < owned_schema_count; k++) free(owned_schema_paths[k]);
        dcf_free(document);
        return 1;
      }
      char *base = strcmp(sp, "-") == 0 ? NULL : normalize_path_c(sp);
      dcf_schema *parsed = NULL;
      if (dcf_schema_parse_with_loader(schema_text, schema_length, base, c_schema_loader, NULL, &parsed, &problem) != DCF_OK) {
        free(base);
        free(schema_text);
        dcf_schema_free(schema);
        int rc = report(sp, &problem);
        for (size_t k = 0; k < owned_schema_count; k++) free(owned_schema_paths[k]);
        dcf_free(document);
        return rc;
      }
      free(base);
      free(schema_text);
      if (!schema) {
        schema = parsed;
      } else {
        dcf_schema *merged = NULL;
        if (dcf_schema_merge(schema, parsed, &merged, &problem) != DCF_OK) {
          dcf_schema_free(parsed);
          dcf_schema_free(schema);
          int rc = report(sp, &problem);
          for (size_t k = 0; k < owned_schema_count; k++) free(owned_schema_paths[k]);
          dcf_free(document);
          return rc;
        }
        dcf_schema_free(parsed);
        dcf_schema_free(schema);
        schema = merged;
      }
    }
    dcf_status st;
    if (do_resolve) {
      st = dcf_resolve(document, schema, &problem);
      dcf_schema_free(schema);
      if (st != DCF_OK) {
        for (size_t k = 0; k < owned_schema_count; k++) free(owned_schema_paths[k]);
        dcf_free(document);
        return report(files[file_count - 1], &problem);
      }
    } else {
      st = dcf_check_all(dcf_root(document), schema, report_cb, (void *)files[file_count - 1]);
      dcf_schema_free(schema);
      if (st != DCF_OK) {
        for (size_t k = 0; k < owned_schema_count; k++) free(owned_schema_paths[k]);
        dcf_free(document);
        return 1;
      }
    }
  }
  for (size_t k = 0; k < owned_schema_count; k++) free(owned_schema_paths[k]);
  if (is_json) {
    write_json(dcf_root(document), is_typed, safe_numbers);
    putchar('\n');
  } else if (is_resolve_cmd) {
    char *out_text = NULL;
    size_t out_len = 0;
    if (dcf_write(dcf_root(document), &out_text, &out_len) != DCF_OK) {
      dcf_free(document);
      fputs("dcf-c: out of memory\n", stderr);
      return 1;
    }
    if (out_len > 0) fwrite(out_text, 1, out_len, stdout);
    free(out_text);
  }
  dcf_free(document);
  return 0;
}
