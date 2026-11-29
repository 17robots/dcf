# DCF

DCF is a configuration format with schemas. Strings are always quoted, so the
text never decides a type by guessing. A schema, written in DCF too, says
which keys a file must have, their types, their defaults and their limits.

```dcf
// app.dcf
name = "chirp"
port = 18090

database {
  path = "chirp.sqlite3"
}

routes = [
  { method = "GET", path = "/" }
  { method = "POST", path = "/login" }
]
```

```dcf
// app.schema.dcf
name { type = "string", required = true }
port { type = "u16", default = 8080, min = 1 }
database { type = "table", required = true, fields { path { type = "string", required = true } } }
routes { type = "list", item { type = "table", fields {
  method { type = "string", one_of = ["GET", "POST"] }
  path { type = "string", required = true }
} } }
```

If the second route said `method = "PUT"`, the check would report:

```sh
$ dcf check app.dcf --schema app.schema.dcf
app.dcf:11:14: routes[1].method: expected one of "GET", "POST"
```

The format and schema rules are in [SPEC.md](SPEC.md).

## What is here

| Path | What |
| --- | --- |
| [SPEC.md](SPEC.md) | DCF 0.1: the format and schemas |
| [dyn/dcf](dyn/dcf) | Dyn SDK: parse, schemas, checking, filling Dyn structs |
| [dyn/main.dyn](dyn/main.dyn) | the `dcf` tool, built with the Dyn SDK |
| [c/dcf.h](c/dcf.h) | C SDK: one header, C99 |
| [tests](tests) | the conformance suite every SDK runs |

## The `dcf` tool

```sh
dcf check FILE [--schema SCHEMA]   # the first problem as FILE:LINE:COLUMN: PATH: MESSAGE
dcf schema SCHEMA                  # check a schema file
dcf json FILE [--typed]            # FILE as JSON
dcf version
```

Build it with `just build`; the binary is `build/dcf`. It needs Dyn
0.1.0-preview.50 or later and a C99 compiler for `dcf-c`.

## Dyn SDK

Copy `dyn/dcf` into your project and `use "dcf"`. A struct is the shape of the
data; a schema adds required keys, defaults and limits:

```dyn
use "dcf"
use "heap/io"
use "heap/mem"
use "std/fs"

struct Database { path: []const u8 }
struct Route { method: []const u8, path: []const u8 }
struct Settings { name: []const u8, port: u16, database: Database, routes: []Route }

fn main() i32 {
  arena := mem.arena_alloc(0)
  defer mem.arena_release(arena)
  problem: dcf.Problem
  text := fs.read_all(arena, "app.dcf", mem.MiB) catch err {
    io.eprintln("app.dcf: {}", err)
    return 1
  }
  rules_text := fs.read_all(arena, "app.schema.dcf", mem.MiB) catch err {
    io.eprintln("app.schema.dcf: {}", err)
    return 1
  }
  rules := dcf.schema(arena, rules_text, &problem) catch {
    io.eprintln("app.schema.dcf:{}", dcf.describe(arena, &problem))
    return 1
  }
  settings := Settings{}
  dcf.read(arena, text, rules, &settings, &problem) catch {
    io.eprintln("app.dcf:{}", dcf.describe(arena, &problem))
    return 1
  }
  io.println("{} on port {}, {} routes", settings.name, settings.port, settings.routes.len)
  return 0
}
```

`dcf.read` parses, checks against the schema (pass `nil` for none) and fills
the struct by field name. Absent keys keep the struct's value or take the
schema's default; a key with no field is an error, so typos are caught.
Fields may be `bool`, any integer or float type, `[]const u8`, payload-free
enums (from the variant name as a string), structs, and slices or arrays of
these. `dcf.parse`, `dcf.get`, `dcf.at` and the value accessors read the tree
directly. Everything lives in the arena you pass.

Filling a slice of structs needs a Dyn compiler whose `#typeof` on an `any`
finds slice element types (the change after 0.1.0-preview.50).

## C SDK

```c
#define DCF_IMPLEMENTATION
#include "dcf.h"

dcf_problem problem;
dcf_document *document = NULL;
dcf_schema *schema = NULL;
if (dcf_schema_parse(schema_text, schema_length, &schema, &problem) != DCF_OK ||
    dcf_parse(text, length, &document, &problem) != DCF_OK ||
    dcf_resolve(document, schema, &problem) != DCF_OK) {
  fprintf(stderr, "%u:%u: %s: %s\n", problem.line, problem.column, problem.path, problem.message);
}
uint64_t port = dcf_uint64(dcf_get(dcf_root(document), "port"));
```

`dcf_resolve` checks the document and adds every absent key's default, so code
reads defaults like any other value.

## Tests

```sh
just test          # both SDKs against tests/, plus the SDK unit tests
just differential  # mutated inputs: the Dyn and C tools must agree
```

`tests/run.py TOOL` runs the conformance suite against any implementation
that provides the `dcf` commands, so a new SDK proves itself the same way.

## Dyn versions

The Dyn SDK and the tool build with Dyn 0.1.0-preview.50. Filling a slice of
structs, such as `routes: []Route`, needs the next Dyn release: preview 50
leaves struct element types out of the run-time type table, and `dcf.read`
reports `DCF cannot fill a field of type` for them. Every other field type
works with preview 50.

## License

MIT; see [LICENSE](LICENSE). `c/dcf.h` carries the same notice so it can be
copied on its own.
