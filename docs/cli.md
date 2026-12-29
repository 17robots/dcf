# CLI Reference

The `dcf` binary (and its C99 reference twin `dcf-c`) provides validation, scaffolding, formatting, JSON conversion, JSON Schema export, and an LSP server in one standalone executable.

## Commands at a glance

| Command | Purpose |
| --- | --- |
| `dcf check FILE [OVERLAY...] [--schema S]... [--no-schema] [--json \| --diagnostics json]` | Validate data files (and overlays) against schemas; reports all errors in one pass with source snippets and suggestions |
| `dcf resolve FILE [OVERLAY...] [--schema S]... [--no-schema] [--defaults] [--schema-file]` | Expand all `use` / `extend` imports (and optional schema defaults) into flattened canonical DCF |
| `dcf schema SCHEMA` | Validate a `.schema.dcf` file (including `use` / `extend` imports) |
| `dcf diff FILE_A FILE_B [--resolve] [--schema S]... [--no-schema]` | Semantically compare two DCF files as a unified diff (exit 0 if identical, 1 if different) |
| `dcf get FILE PATH [--resolve] [--schema S]... [--json] [--raw]` | Query a value by dot/index path (`database.host`, `routes[0].method`) |
| `dcf set FILE PATH VALUE [--write\|-w] [--no-schema]` | Surgically patch or add a value in place while preserving surrounding comments |
| `dcf init SCHEMA [OPTIONS]` | Generate a schema-valid starter `.dcf` file from a schema |
| `dcf infer FILE... [-o OUT]` | Infer a valid `.schema.dcf` from one or more DCF data files |
| `dcf import [FILE\|-] [--from json\|yaml\|env\|toml] [-o OUT]` | Convert JSON, YAML, `.env`, or TOML into canonical DCF |
| `dcf from-json \| from-toml \| from-yaml [FILE\|-] [-o OUT]` | Format-specific shorthand converters from JSON, TOML, or YAML into canonical DCF |
| `dcf gen <dyn\|c> SCHEMA [OPTIONS]` | Generate typed Dyn modules or C99 headers (with embedded schema) from a `.schema.dcf` |
| `dcf json FILE [OVERLAY...] [OPTIONS]` | Convert DCF data to JSON (with optional overlay merge, defaults, pretty print, safe numbers) |
| `dcf fmt [FILE\|DIR\|-]... [--check] [--diff] [--write\|-w] [--schema]` | Format DCF data or schema files (files, directories, or stdin) while preserving comments |
| `dcf json-schema SCHEMA` | Export a `.schema.dcf` file as a JSON Schema Draft 2020-12 document |
| `dcf lsp [--schema-prefix NAME=DIR]...` | Run the stdio Language Server Protocol server |
| `dcf prefixes [list \| set NAME DIR \| rm NAME]` | Manage `$prefix` schema directory mappings |
| `dcf migrate-schema SCHEMA` | Migrate a legacy DCF 0.2 schema to current DCF syntax |
| `dcf completions <bash\|zsh\|fish>` | Print shell tab-completion scripts |
| `dcf doctor [--json]` | Check `dcf` installation, `$prefix` schema registry, and environment |
| `dcf self-update [VERSION] [--check] [--force]` | Replace `dcf` with a signed GitHub release |
| `dcf version` / `dcf help [COMMAND]` | Print version or help for `dcf` or any subcommand |

Global option: pass `--schema-prefix NAME=DIR` (repeatable) with any command to register a `$NAME` schema prefix for that invocation.

## `dcf check`

```sh
dcf check app.dcf                                 # syntax-only if no //@schema; auto-discovers //@schema headers
dcf check base.dcf prod.dcf --schema app.schema.dcf
dcf check app.dcf --schema base.schema.dcf --schema extra.schema.dcf
dcf check raw.dcf --no-schema                     # syntax check only, ignore //@schema
dcf check app.dcf --json                          # structured JSON diagnostics on stdout (also --diagnostics json)
```

A data file can also declare `//@schema off` (or `//@schema none`) at the top to stay freeform unless an explicit `--schema` flag is passed on the command line. For well-known 17robots tool config filenames (`deck.dcf`, `dyn.dcf`, `cluster.dcf`, `infra.dcf`, `image.dcf`, `door.dcf`, `.dial.dcf`), `dcf` automatically infers the corresponding registered `$prefix` schema when no `//@schema` header is present (unless `--no-schema` or `//@schema off` is set).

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

Canonical, idempotent formatter that preserves inline comments, block-tail comments, empty commented blocks, `use` imports, and `type` alias references. Accepts one or more files, directories (recursively walking `*.dcf` while skipping `.git`, `deps`, `build`, and `node_modules`), or `-` for stdin:

```sh
dcf fmt app.dcf                 # print formatted output to stdout
dcf fmt --write app.dcf config/ # format files and directories in place
dcf fmt --check .               # exit non-zero and list unformatted files in CI
dcf fmt --diff app.dcf          # print unified diff without modifying file (exit non-zero if changes needed)
dcf fmt --schema app.schema.dcf # format a .schema.dcf file
cat app.dcf | dcf fmt -         # format from stdin (for editor integration)
```

## `dcf json`

Export merged, resolved DCF configs to JSON for scripts, CI pipelines, or non-DCF tools. `--resolve` automatically discovers `//@schema` headers as well as explicit `--schema` flags:

```sh
dcf json app.dcf --pretty
dcf json app.dcf --resolve --pretty
dcf json base.dcf prod.dcf --schema app.schema.dcf --resolve --pretty
dcf json app.dcf --safe-numbers --pretty   # quote integers/units > 2^53 - 1
dcf json app.dcf --typed                   # preserve duration/size type tags
```

## `dcf import`, `from-json`, `from-toml`, & `from-yaml`

Convert existing JSON, YAML, `.env`, or TOML files into canonical DCF. Format is auto-detected from the filename (`.json`, `.yaml`/`.yml`, `.env`/`.env.*`/`*.env`, `.toml`) or set explicitly with `--from` (or use `dcf from-json`, `dcf from-toml`, `dcf from-yaml` directly):

```sh
dcf import config.json -o config.dcf
dcf import config.yaml -o config.dcf
dcf import .env.production -o prod.dcf
dcf import Cargo.toml
dcf from-yaml compose.yml -o compose.dcf
cat data.json | dcf from-json -
```

## `dcf infer`

Infer a valid `.schema.dcf` directly from one or more DCF data files. Keys present in every input file are required, keys absent from any file become optional (`?`), and common string formats (`url`, `email`, `ipv4`, `hostport`, `semver`, `uuid`, `rfc3339`) are detected automatically:

```sh
dcf infer app.dcf -o app.schema.dcf
dcf infer dev.dcf staging.dcf prod.dcf -o app.schema.dcf
```

## `dcf get` & `dcf set`

Query values by dot/index path (`jq`/`yq`-style) or surgically patch values in place without disturbing surrounding comments and formatting:

```sh
dcf get app.dcf database.host               # prints raw scalar (localhost)
dcf get app.dcf routes[0].method            # prints GET
dcf get app.dcf timeout --resolve           # fills schema defaults before querying
dcf get app.dcf database --json             # prints JSON representation

dcf set app.dcf port 9090 --write           # patches token in place, keeps comments
dcf set app.dcf database.ssl true --write   # inserts missing leaf key cleanly
dcf set app.dcf port 0 --write --no-schema  # skip //@schema validation before writing
```

By default, `dcf set` validates the patched document against its `//@schema` before writing (pass `--no-schema` to bypass). Without `--write` (`-w`), it prints the modified DCF to stdout.

## `dcf diff`

Semantically compare two DCF files (expanding `use` / `extend` imports and formatting canonically before diffing). Exits `0` if identical, `1` if different:

```sh
dcf diff dev.dcf prod.dcf
dcf diff dev.dcf prod.dcf --resolve
dcf diff dev.dcf prod.dcf --schema app.schema.dcf --resolve
```

## `dcf prefixes` & `--schema-prefix`

Register named `$prefix` schema directories so any DCF file can reference shared schemas via `//@schema $acme/service`:

```sh
dcf prefixes set acme ~/acme/schemas
dcf prefixes list
dcf prefixes rm acme

# Or override per invocation (works with check, resolve, json, lsp, get, set, diff):
dcf check app.dcf --schema-prefix acme=/path/to/schemas
```

## `dcf json-schema`

Export any `.schema.dcf` file as standard JSON Schema (Draft 2020-12), including `$defs` for `type` aliases, `format`, `propertyNames` for constrained map keys, and `oneOf` for tagged table unions:

```sh
dcf json-schema app.schema.dcf > app.schema.json
```

## `dcf doctor`, `completions`, & `self-update`

Inspect your installation and registered `$prefix` schemas with `dcf doctor`, generate shell tab-completions for bash, zsh, or fish, or upgrade a standalone binary to the latest signed GitHub release:

```sh
dcf doctor                         # verify binary, prefixes registry, and companion tools
dcf doctor --json                  # machine-readable health check report

eval "$(dcf completions bash)"     # add to ~/.bashrc
eval "$(dcf completions zsh)"      # add to ~/.zshrc
dcf completions fish | source      # add to ~/.config/fish/config.fish

dcf self-update --check            # check if a newer release is available
dcf self-update                    # download, verify Ed25519 signature, and swap binary
```
