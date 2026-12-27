# CLI Reference

The `dcf` binary (and its C99 reference twin `dcf-c`) provides validation, scaffolding, formatting, JSON conversion, JSON Schema export, and an LSP server in one standalone executable.

## Commands at a glance

| Command | Purpose |
| --- | --- |
| `dcf check FILE [OVERLAY...] [--schema S]... [--no-schema] [--json \| --diagnostics json]` | Validate data files (and overlays) against schemas; reports all errors in one pass with source snippets and suggestions |
| `dcf resolve FILE [OVERLAY...] [--schema S]... [--no-schema] [--defaults] [--schema-file]` | Expand all `use` / `extend` imports (and optional schema defaults) into flattened canonical DCF |
| `dcf schema SCHEMA` | Validate a `.schema.dcf` file (including `use` / `extend` imports) |
| `dcf init SCHEMA [OPTIONS]` | Generate a schema-valid starter `.dcf` file from a schema |
| `dcf gen <dyn\|c> SCHEMA [OPTIONS]` | Generate typed Dyn modules or C99 headers (with embedded schema) from a `.schema.dcf` |
| `dcf json FILE [OVERLAY...] [OPTIONS]` | Convert DCF data to JSON (with optional overlay merge, defaults, pretty print, safe numbers) |
| `dcf fmt [FILE|-] [--check] [--diff] [--write] [--schema]` | Format DCF data or schema files while preserving comments |
| `dcf json-schema SCHEMA` | Export a `.schema.dcf` file as a JSON Schema Draft 2020-12 document |
| `dcf lsp` | Run the stdio Language Server Protocol server |
| `dcf migrate-schema SCHEMA` | Migrate a legacy DCF 0.2 schema to current DCF syntax |
| `dcf version` / `dcf help` | Print version or command usage |

## `dcf check`

```sh
dcf check app.dcf                                 # syntax-only if no //@schema; auto-discovers //@schema headers
dcf check base.dcf prod.dcf --schema app.schema.dcf
dcf check app.dcf --schema base.schema.dcf --schema extra.schema.dcf
dcf check raw.dcf --no-schema                     # syntax check only, ignore //@schema
dcf check app.dcf --json                          # structured JSON diagnostics on stdout (also --diagnostics json)
```

A data file can also declare `//@schema off` (or `//@schema none`) at the top to stay freeform unless an explicit `--schema` flag is passed on the command line.

`dcf check` collects **every** schema violation in one pass (`dcf.check_all` / `dcf_check_all`) instead of stopping at the first error.

## `dcf resolve`

Inspect the flattened composite DCF produced by all `use` and `extend` imports (and optional extra overlays or schema defaults) for either data files or `.schema.dcf` schemas:

```sh
dcf resolve prod.dcf                         # expand all use/extend into canonical DCF
dcf resolve prod.dcf --defaults              # also validate and fill in schema defaults
dcf resolve base.dcf override.dcf            # merge multiple layers into one DCF view
dcf resolve derived.schema.dcf               # flatten a composed schema into one view
```

## `dcf init`

Generate clean, commented starter configs per environment directly from your schema:

```sh
dcf init app.schema.dcf -o dev.dcf                    # defaults + commented optionals + //@schema
dcf init app.schema.dcf -o staging.dcf --no-optional  # omit optional (?) keys
dcf init app.schema.dcf -o prod.dcf --minimal         # required keys only
dcf init app.schema.dcf -o full.dcf --include-optional
dcf init app.schema.dcf -o app.dcf --force            # overwrite existing file
```

Additional flags:
- `--no-comments` — omit `///` schema doc comments from output.
- `--no-schema-header` — omit the leading `//@schema` directive.
- `--schema-path PATH` — override the relative path written in `//@schema`.

## `dcf gen`

Generate typed config structs, choice enums, tagged table unions, doc comments, and an embedded-schema parser directly from a `.schema.dcf` file (resolving `use` / `extend` imports automatically):

```sh
dcf gen dyn app.schema.dcf -o config_gen.dyn --root Config
dcf gen dyn app.schema.dcf -o config_gen.dyn --root Config --dcf-import dcf
dcf gen c app.schema.dcf -o app_config.h --prefix app
```

Flags:
- `-o FILE` / `--output FILE` — write output to `FILE` instead of stdout.
- `--root NAME` — root struct name (default: `Config`).
- `--prefix NAME` — C identifier prefix for `dcf gen c` (default: `app`).
- `--dcf-import PATH` — Dyn `use` path for the DCF SDK in `dcf gen dyn` (default: `deps/dcf`).

## `dcf fmt`

Canonical, idempotent formatter that preserves inline comments, block-tail comments, empty commented blocks, `use` imports, and `type` alias references:

```sh
dcf fmt app.dcf                 # print formatted output to stdout
dcf fmt --write app.dcf         # format in place
dcf fmt --check app.dcf         # exit non-zero in CI if unformatted
dcf fmt --diff app.dcf          # print unified diff without modifying file (exit non-zero if changes needed)
dcf fmt --schema app.schema.dcf # format a .schema.dcf file
cat app.dcf | dcf fmt -         # format from stdin (for editor integration)
```

## `dcf json`

Export merged, resolved DCF configs to JSON for scripts, CI pipelines, or non-DCF tools:

```sh
dcf json app.dcf --pretty
dcf json base.dcf prod.dcf --schema app.schema.dcf --resolve --pretty
dcf json app.dcf --safe-numbers --pretty   # quote integers/units > 2^53 - 1
dcf json app.dcf --typed                   # preserve duration/size type tags
```

## `dcf json-schema`

Export any `.schema.dcf` file as standard JSON Schema (Draft 2020-12), including `$defs` for `type` aliases, `format`, `propertyNames` for constrained map keys, and `oneOf` for tagged table unions:

```sh
dcf json-schema app.schema.dcf > app.schema.json
```
