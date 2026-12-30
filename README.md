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
app.dcf:8:14: routes[1].method: expected one of "GET", "POST", got "PUT"
 8 |   { method = PUT, path = /login }
   |              ^~~
```

Strings with spaces, escapes or other punctuation are quoted
(`title = "Chirp: a tiny web app"`, `url = "https://example.com"`), and a
table can also be written as a block, `database { path = data/chirp.sqlite3 }`
(or `database = { ... }`, which `dcf fmt` normalizes to `database { ... }`).

The format and schema rules are in [SPEC.md](SPEC.md). Version 0.6 builds on
0.4–0.5 (`dcf init`, tagged table unions, 11 string `format` validators,
constrained map keys, multi-error checking, lossless `dcf fmt`, unified `use`
strict and `extend` overlay imports across data and schema files, `any` freeform
subtrees) with general type unions, open tables (`...: TYPE`), `$path`
references, fragment schemas (`//@schema path#subpath`), bidirectional Dyn SDK
helpers (`dcf.parse<T>`, `dcf.encode<T>`, `dcf.schema_of<T>`), `dcf gen dyn` /
`dcf gen c` codegen, and live LSP hover previews and inlay hints.

## What is here

| Path | What |
| --- | --- |
| [SPEC.md](SPEC.md) | DCF 0.6: the format and schemas |
| [dyn/dcf](dyn/dcf) | Dyn SDK: `dcf.parse<T>`, `dcf.encode<T>`, `dcf.schema_of<T>`, schemas, overlays, checking |
| [dyn/main.dyn](dyn/main.dyn) | the `dcf` tool (`check`, `resolve`, `schema`, `init`, `gen`, `json`, `from-json`, `from-toml`, `from-yaml`, `import`, `infer`, `fmt`, `get`, `set`, `diff`, `json-schema`, `lsp`, `prefixes`, `completions`, `doctor`, `self-update`, `migrate-schema`) |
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
mise use -g github:17robots/dcf@0.18.17
```

Or build from source with Dyn (`0.1.0-preview.101+`) and a C99 compiler:

```sh
just build   # builds build/dcf and build/dcf-c
```

## The `dcf` tool

```sh
dcf check FILE [OVERLAY...] [--schema SCHEMA]... [--no-schema] [--json | --diagnostics json]
dcf resolve FILE [OVERLAY...] [--schema SCHEMA]... [--no-schema] [--defaults] [--schema-file]
dcf schema SCHEMA
dcf init SCHEMA [-o FILE] [--force] [--no-optional|--include-optional] [--minimal] [--no-comments] [--no-schema-header] [--schema-path PATH]
dcf gen <dyn|c> SCHEMA [-o FILE] [--root NAME] [--prefix NAME] [--dcf-import PATH]
dcf json FILE [OVERLAY...] [--schema SCHEMA]... [--resolve] [--typed] [--safe-numbers] [--pretty]
dcf from-json [FILE|-] [-o FILE]
dcf from-toml [FILE|-] [-o FILE]
dcf from-yaml [FILE|-] [-o FILE]
dcf import [FILE|-] [--from json|yaml|env|toml] [-o FILE]
dcf infer FILE... [-o FILE]
dcf fmt [FILE|DIR|-]... [--check] [--diff] [--write|-w] [--schema]
dcf get FILE PATH [--resolve] [--schema SCHEMA]... [--no-schema] [--json] [-r|--raw]
dcf set FILE PATH VALUE [-w|--write] [--no-schema] [--schema SCHEMA]...
dcf diff FILE_A FILE_B [--resolve] [--schema SCHEMA]... [--no-schema]
dcf json-schema SCHEMA
dcf lsp [--schema-prefix NAME=DIR]...
dcf prefixes [list | set NAME DIR | rm NAME]
dcf completions <bash|zsh|fish>
dcf doctor [--json]
dcf self-update [VERSION | --version VERSION] [--check] [--force]
dcf migrate-schema SCHEMA
dcf version | dcf -V | dcf --version
dcf help [COMMAND] | dcf <COMMAND> --help
```

### Migrating existing JSON, TOML, YAML, or `.env` configs

Convert existing configuration files (or stdin via `-`) into clean, canonical DCF:

```sh
echo '{"a":1,"b":"hello world"}' | dcf from-json -
dcf from-toml Cargo.toml -o cargo.dcf
dcf from-yaml config.yaml -o config.dcf
dcf import .env.production -o prod.dcf
```

### Shell completions, health checks, and self-update

```sh
eval "$(dcf completions bash)"   # or: eval "$(dcf completions zsh)"
dcf completions fish | source
dcf doctor                       # inspect version, prefixes.dcf, and environment (--json for scripts)
dcf self-update --check          # check or install the latest signed GitHub release
```

When a file has no explicit `//@schema` header, `dcf` automatically infers the
registered schema prefix for well-known ecosystem filenames (`deck.dcf`,
`dyn.dcf`, `cluster.dcf`, `infra.dcf`, `image.dcf`, `door.dcf`, `.dial.dcf`) if
the corresponding prefix is registered in `prefixes.dcf` (use `//@schema off` to
opt out).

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
use "std/fs"

enum Method { GET, POST }
struct Database { host: str = "localhost", path: str }
struct Route { method: Method, path: str }

struct Settings {
  name: str,
  port: u16 = 8080,
  timeout: dcf.Duration,
  database: Database,
  routes: []Route,
}

fn main() i32 {
  region {
    text := fs.read_text("app.dcf") catch err {
      console.eprintln("app.dcf: {}", err)
      return 1
    }
    rules_text := fs.read_text("app.schema.dcf") catch err {
      console.eprintln("app.schema.dcf: {}", err)
      return 1
    }
    rules := dcf.parse_schema(rules_text) catch err {
      console.eprintln("app.schema.dcf:{}", dcf.format_error(err))
      return 1
    }
    settings := dcf.parse_with_schema<Settings>(text, rules) catch err {
      console.eprintln("app.dcf:{}", dcf.format_error(err))
      return 1
    }
    console.println("{} on port {}, {} routes", settings.name, settings.port, settings.routes.len)

    // Struct-first parsing (no schema), encoding back to DCF, or deriving a schema:
    quick := dcf.parse<Settings>(text) catch err {
      console.eprintln("app.dcf:{}", dcf.format_error(err))
      return 1
    }
    encoded := dcf.encode<Settings>(quick) catch err {
      console.eprintln("encode: {}", dcf.format_error(err))
      return 1
    }
    schema_text := dcf.schema_of<Settings>() catch err {
      console.eprintln("schema_of: {}", dcf.format_error(err))
      return 1
    }
    _ = encoded
    _ = schema_text
    return 0
  }
}
```

`dcf.parse<T>` parses directly into a Dyn struct (keeping struct field defaults
for absent keys), while `dcf.parse_with_schema<T>` also validates against a
`.schema.dcf` and applies schema defaults; a key with no matching field is an
error, so typos are caught. `dcf.encode<T>` writes any struct back as canonical
DCF, and `dcf.schema_of<T>` derives a `.schema.dcf` directly from your struct.
Fields may be `bool`, any integer or float type, `str` / `[]const u8`,
`dcf.Duration`, `dcf.Size`, payload-free enums (from the variant name as a
string), optional pointers (`*T` / `*const T`), maps (`[]dcf.MapEntry<T>`),
freeform `*const dcf.Value`, nested structs, and slices or arrays of these.
Everything allocates cleanly into the active `region`.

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

The Dyn SDK and the `dcf` tool build with Dyn `0.1.0-preview.101+` (using
region-based allocation, `std/console`, `std/fs`, `core/io`, and
`core/strings`). Every field type, including `dcf.Duration`, `dcf.Size`,
optional pointers, maps (`[]dcf.MapEntry<T>`), and slices of structs such as
`routes: []Route`, decodes natively.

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
