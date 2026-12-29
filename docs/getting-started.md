# Getting started

DCF (Dyn Configuration Format) is a small, human-friendly configuration format with built-in schemas, typed durations and byte sizes, lossless comment-preserving formatting, and a language server.

## Install

### With `mise` (recommended)

Prebuilt native binaries for Linux (x86-64 & ARM64), macOS (ARM64), and Windows (x86-64) are published on [GitHub Releases](https://github.com/17robots/dcf/releases):

```sh
mise use -g github:17robots/dcf@0.18.16
dcf version
```

### Direct download

Download the archive for your platform from [GitHub Releases](https://github.com/17robots/dcf/releases), verify against `SHA256SUMS.txt`, and place `bin/dcf` on your `PATH`.

### Build from source

Requires [Dyn](https://17robots.github.io/dyn/) (`0.1.0-preview.100+`) and a C99 compiler:

```sh
git clone https://github.com/17robots/dcf.git
cd dcf
just build   # produces build/dcf and build/dcf-c
just test    # runs 270+ conformance tests on both implementations
```

## Your first config (no schema required)

Schemas are completely optional in DCF — you can write a plain, freeform `.dcf` file and parse, format, or convert it right away:

```dcf
// app.dcf
name = chirp
port = 18090
timeout = 5s
max_body = 4MiB

database {
  host = localhost
  path = data/chirp.sqlite3
}

routes = [
  { method = GET, path = / }
  { method = POST, path = /login }
]
```

Check syntax, format losslessly, or export to JSON without any schema file:

```sh
dcf check app.dcf
dcf fmt --write app.dcf
dcf json app.dcf --pretty
```

> **Tip:** Generic `.dcf` files without a `//@schema` header stay freeform in `dcf check` and `dcf lsp` even if a `.schema.dcf` file sits in the same directory. Well-known tool config names (`deck.dcf`, `dyn.dcf`, `cluster.dcf`, `infra.dcf`, `image.dcf`, `door.dcf`, `.dial.dcf`) automatically use their registered `$prefix` schema when installed; put `//@schema off` at the top (or pass `--no-schema`) to keep any file freeform.

## Adding a schema when you want validation

Whenever you want required keys, defaults, bounds, string formats, or schema-driven editor completions, describe the shape in `app.schema.dcf`:

```dcf
type Port = u16 min 1 max 65535

/// Service name shown in logs.
name: string min 1
port: Port = 8080
timeout: duration = 5s min 100ms
max_body: size = 4MiB

database: {
  host: string format host = localhost
  path: string
}

routes: [{
  method: GET | POST | PUT | DELETE
  path: string
}]

/// Optional freeform block inside a validated config.
metadata?: any
```

You can validate an existing file with `dcf check app.dcf --schema app.schema.dcf`, or generate a schema-valid starter config straight from the schema with `dcf init`:

```sh
dcf init app.schema.dcf -o app.dcf
```

`dcf init` writes `app.dcf` with a leading `//@schema app.schema.dcf` directive, schema-valid defaults and placeholders, and commented optional fields.

## Validate, format, and export

Because `app.dcf` begins with `//@schema app.schema.dcf`, `dcf check` discovers the schema automatically (use `--no-schema` to ignore it and run a pure syntax check):

```sh
dcf check app.dcf
dcf fmt --write app.dcf
dcf json app.dcf --resolve --pretty
```

If someone writes an invalid value — such as `method = PATCH` or `port = 0` — `dcf check` reports every violation in one pass with exact line, column, and key path:

```sh
$ dcf check app.dcf
app.dcf:14:14: routes[0].method: expected one of "GET", "POST", "PUT", "DELETE"
```

## Everyday CLI workflows

Once you have a config, `dcf` includes everyday tools for migrating, querying, patching, and diffing configs without reaching for external parsers:

```sh
dcf import config.json -o app.dcf              # convert JSON, YAML, .env, or TOML to DCF
dcf infer dev.dcf prod.dcf -o app.schema.dcf   # infer a schema from existing configs
dcf get app.dcf database.host                  # query a value by dot/index path
dcf set app.dcf port 9090 --write              # patch in place while keeping comments
dcf diff dev.dcf prod.dcf --resolve            # compare resolved configs semantically
dcf fmt --check .                              # check formatting across a directory
```

You can also enable shell tab-completions (`dcf completions bash|zsh|fish`), register shared schema directories (`dcf prefixes set name dir` or `--schema-prefix name=dir`), and update standalone binaries with `dcf self-update`.

## Next steps

- Learn every data syntax rule in [Data Syntax](syntax.md).
- Master validation, formats, tagged unions, and `use` imports in [Schemas & Composition](schemas.md).
- Explore every CLI subcommand in [CLI Reference](cli.md).
- Embed DCF in your app with the [Dyn SDK](dyn-sdk.md) or [C99 SDK](c-sdk.md).
