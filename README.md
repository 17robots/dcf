# DCF

DCF is a configuration format with schemas. Words are strings, numbers are
numbers, and `true` and `false` are bools; the text never turns one into
another by guessing. A schema says which keys a file must have, their types,
their defaults and their limits.

```dcf
// app.dcf
name = chirp
port = 18090
database.path = data/chirp.sqlite3

routes = [
  { method = GET, path = / }
  { method = POST, path = /login }
]
```

```dcf
// app.schema.dcf
/// Shown in logs.
name: string required
port: u16 = 8080 min 1
database: {
  path: string required
}
routes: [{
  method: GET | POST
  path: string required
}]
```

If the second route said `method = PUT`, the check would report:

```sh
$ dcf check app.dcf --schema app.schema.dcf
app.dcf:8:14: routes[1].method: expected one of "GET", "POST"
```

Strings with spaces, escapes or other punctuation are quoted
(`title = "Chirp: a tiny web app"`, `url = "https://example.com"`), and a
table can also be written as a block, `database { path = data/chirp.sqlite3 }`.

The format and schema rules are in [SPEC.md](SPEC.md). Version 0.2 added
bare words, dotted keys and schema type lines; [CHANGES.md](CHANGES.md) says
how to move 0.1 schemas with `dcf migrate-schema`.

## What is here

| Path | What |
| --- | --- |
| [SPEC.md](SPEC.md) | DCF 0.2: the format and schemas |
| [dyn/dcf](dyn/dcf) | Dyn SDK: parse, schemas, checking, filling Dyn structs |
| [dyn/main.dyn](dyn/main.dyn) | the `dcf` tool, built with the Dyn SDK |
| [c/dcf.h](c/dcf.h) | C SDK: one header, C99 |
| [examples](examples) | a configuration file and its schema |
| [tests](tests) | the conformance suite every SDK runs |
| [CHANGES.md](CHANGES.md) | what changed in each version, and how to migrate |

## The `dcf` tool

```sh
dcf check FILE [--schema SCHEMA]   # the first problem as FILE:LINE:COLUMN: PATH: MESSAGE
dcf schema SCHEMA                  # check a schema file
dcf json FILE [--typed]            # FILE as JSON
dcf migrate-schema SCHEMA          # a DCF 0.1 schema as 0.2 type lines
dcf version
```

Build it with `just build`; the binary is `build/dcf`. It needs Dyn
0.1.0-preview.52 or later and a C99 compiler for `dcf-c`.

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
`tests/differential.py` generates documents and schemas (bare words, dotted
keys, type lines, docs) and mutates the suite's files, and checks that the two
tools give the same output or fail at the same place.

## Dyn versions

The Dyn SDK and the tool build with Dyn 0.1.0-preview.52. Preview 50 and
earlier do not build them: the pre-freeze release (preview 51) removed
`parse.valid` and `builder.append_grow`, and `dyn fix` migrated the rest. Every field type, including slices of structs such as
`routes: []Route`, decodes with preview 52.

## License

MIT; see [LICENSE](LICENSE). `c/dcf.h` carries the same notice so it can be
copied on its own.
