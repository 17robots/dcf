# DCF

**Documentation:** [17robots.github.io/dcf](https://17robots.github.io/dcf/)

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
type Port = u16 min 1

/// Shown in logs.
name: string
port: Port = 8080
database: {
  path: string
}
routes: [{
  method: GET | POST
  path: string
  timeout: duration = 5s min 100ms
}]
```

If the second route said `method = PUT`, the check would report:

```sh
$ dcf check app.dcf --schema app.schema.dcf
app.dcf:8:14: routes[1].method: expected one of "GET", "POST"
```

Strings with spaces, escapes or other punctuation are quoted
(`title = "Chirp: a tiny web app"`, `url = "https://example.com"`), and a
table can also be written as a block, `database { path = data/chirp.sqlite3 }`
(or `database = { ... }`, which `dcf fmt` normalizes to `database { ... }`).

The format and schema rules are in [SPEC.md](SPEC.md). Version 0.5 builds on
0.4 (`dcf init`, tagged table unions, 11 string `format` validators, constrained
map keys, multi-error checking, lossless `dcf fmt`) with unified `use` (strict)
and `extend` (overlay/override) imports across data and schema files, `any`
freeform subtrees, bidirectional Dyn SDK helpers (`dcf.parse<T>`, `dcf.encode<T>`,
`dcf.schema_of<T>`), `dcf gen dyn`/`dcf gen c` codegen, and live LSP hover
previews.

## What is here

| Path | What |
| --- | --- |
| [SPEC.md](SPEC.md) | DCF 0.6: the format and schemas |
| [dyn/dcf](dyn/dcf) | Dyn SDK: `dcf.parse<T>`, `dcf.encode<T>`, `dcf.schema_of<T>`, schemas, overlays, checking |
| [dyn/main.dyn](dyn/main.dyn) | the `dcf` tool (`check`, `resolve`, `schema`, `init`, `gen`, `json`, `fmt`, `json-schema`, `lsp`, `migrate-schema`) |
| [c/dcf.h](c/dcf.h) | C SDK: one header, C99 (parse, check, resolve, merge, `dcf_write`) |
| [editors](editors) | TextMate & Tree-sitter grammars and LSP editor setup |
| [examples](examples) | a configuration file and its schema |
| [tests](tests) | the conformance, tooling, and differential fuzzing suites |
| [CHANGES.md](CHANGES.md) | what changed in each version, and how to migrate |

## Install

Prebuilt `dcf` binaries (Linux x86_64/aarch64, macOS aarch64, Windows x86_64)
are published on [GitHub Releases](https://github.com/17robots/dcf/releases),
or install via [mise](https://mise.jdx.dev):

```sh
mise use -g github:17robots/dcf@0.12.1
```

Or build from source with Dyn (`0.1.0-preview.67+`) and a C99 compiler:

```sh
just build   # builds build/dcf and build/dcf-c
```

## The `dcf` tool

```sh
dcf check FILE [OVERLAY...] [--schema SCHEMA] [--no-schema]
dcf resolve FILE [OVERLAY...] [--schema SCHEMA]... [--no-schema] [--defaults] [--schema-file]
dcf schema SCHEMA
dcf init SCHEMA [-o FILE] [--force] [--no-optional|--include-optional] [--minimal] [--no-comments] [--no-schema-header] [--schema-path PATH]
dcf gen <dyn|c> SCHEMA [-o FILE] [--root NAME] [--prefix NAME] [--dcf-import PATH]
dcf json FILE [OVERLAY...] [--schema SCHEMA] [--resolve] [--typed] [--safe-numbers] [--pretty]
dcf fmt [FILE|-] [--check] [--write] [--schema]
dcf json-schema SCHEMA
dcf lsp
dcf migrate-schema SCHEMA
dcf version
dcf help
```

### Generating environment configs from a schema

Keep only `app.schema.dcf` in the repository and generate starter configs per
environment:

```sh
dcf init app.schema.dcf -o dev.dcf                   # defaults + commented optional blocks + //@schema header
dcf init app.schema.dcf -o usertest.dcf --no-optional # omit optional (?) keys completely
dcf init app.schema.dcf -o prod.dcf --minimal        # required keys only (omit optionals and defaulted keys)
dcf init app.schema.dcf -o full.dcf --include-optional
```

Every generated file includes `//@schema` for automatic `dcf lsp` completion,
hover docs, go-to-definition (`gd`), Find All References, Safe Rename, and
unknown-reference diagnostics across `$path`, `${input.*}`, `${ref.*}`,
`${data.*}`, `${module.*}`, and `depends_on` (respecting `min`, `max`, choices,
`format`, and discriminated table unions with open fallback arms), and passes
`dcf check` immediately.

Build it with `just build`; the binary is `build/dcf`. It needs a current Dyn
compiler and a C99 compiler for `dcf-c`.

## Dyn SDK

Copy `dyn/dcf` into your project and `use "dcf"`. A struct is the shape of the
data; a schema adds required keys, defaults and limits:

```dyn
use "dcf"
use "std/console"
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
    console.eprintln("app.dcf: {}", err)
    return 1
  }
  rules_text := fs.read_all(arena, "app.schema.dcf", mem.MiB) catch err {
    console.eprintln("app.schema.dcf: {}", err)
    return 1
  }
  rules := dcf.schema(arena, rules_text, &problem) catch {
    console.eprintln("app.schema.dcf:{}", dcf.describe(arena, &problem))
    return 1
  }
  settings := Settings{}
  dcf.read(arena, text, rules, &settings, &problem) catch {
    console.eprintln("app.dcf:{}", dcf.describe(arena, &problem))
    return 1
  }
  console.println("{} on port {}, {} routes", settings.name, settings.port, settings.routes.len)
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

The Dyn SDK and the `dcf` tool build with Dyn `0.1.0-preview.67` (using
`std/console`, `core/io`, `heap/strings`, and fallible `bytes.find`). Every
field type, including `dcf.Duration`, `dcf.Size`, optional pointers, maps
(`[]dcf.MapEntry<T>`), and slices of structs such as `routes: []Route`,
decodes natively.

## Editor & IDE Extensions

First-class syntax highlighting + built-in `dcf lsp` support is included in [`editors/`](editors/README.md):
- **VS Code / Cursor / Windsurf**: `./editors/vscode/install.sh` (or install the release `.vsix` via `code --install-extension 17robots.dcf-*.vsix`)
- **Neovim**: [`editors/neovim/`](editors/neovim/)
- **Helix**: [`editors/helix/languages.toml`](editors/helix/languages.toml)
- **Zed**: [`editors/zed/`](editors/zed/)

## Quick Install

```bash
curl -fsSL https://raw.githubusercontent.com/17robots/dcf/main/scripts/install.sh | bash
```

## License

MIT; see [LICENSE](LICENSE). `c/dcf.h` carries the same notice so it can be
copied on its own.
