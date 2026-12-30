# Changes

## 0.18.17

- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.101` (including `dcf gen dyn` `#alloc_many` codegen) and `kit` `v0.11.18`.

## 0.18.16

- **Query, edit, import & schema inference:** added `dcf get` / `dcf set`, `dcf import` (JSON/TOML/YAML/`.env` to DCF), `dcf infer`, and `kit` CLI/diag/doctor/completions integration.
- **VS Code LSP & site:** hardened VS Code extension LSP lifecycle/URI filtering, refreshed the documentation site, and added `deck.dcf`.
- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.100` and `kit` `v0.11.17`.

## 0.18.15

- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.98` and `kit` `v0.11.16`.

## 0.18.14

- **Zero-`#raw` comptime reflection (`dyn/dcf/decode.dyn`, `dyn/dcf/encode.dyn`):** migrated DCF decoding and encoding onto Dyn `0.1.0-preview.97` compile-time `#typeof`/`#type`/`#field`/`#variant` reflection and removed `dyn/dcf/reflect_raw.dyn`.
- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.97`, applied `dyn fix --vet`, and upgraded `kit` to `v0.11.15`.

## 0.18.13

- **Diagnostics, CLI & LSP (`dyn/diag.dyn`, `dyn/main.dyn`, `dyn/dcf/schema.dyn`, `dyn/lsp.dyn`):**
  - Richer `dcf check` diagnostics with source snippets, ANSI colors, and "did you mean?" typo suggestions, plus `--json` structured output and `dcf fmt --diff`.
  - Added LSP inlay hints for schema types and defaults.
- **Docs & site playground (`site/main.dyn`, `site/assets/playground.js`, `README.md`, `docs/*`):** added an interactive DCF playground on the docs site and refreshed CLI/SDK documentation.
- **Toolchain & deps:** upgraded `kit` to `v0.11.14`.

## 0.18.12

- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.95` and `kit v0.11.13`.

## 0.18.11

- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.94` (isolated `#raw` reflection helpers in `dyn/dcf/reflect_raw.dyn`, type-safe `dcf.schema_loader` constructor, comptime lookup tables in parser/formats/JSON encoder, `bytes.find_byte` line scanning in `migrate.dyn`) and `kit v0.11.12`.

## 0.18.10

- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.91` (`core/*` imports, statement-only `if`/`case`, removed `break value`, packed multi-register `T!E` return ABI) and `kit v0.11.10`.

## 0.18.9

- **Region architecture modernization (`dyn/lsp.dyn`, `dyn/format.dyn`, `dyn/main.dyn`, `dyn/dcf/encode.dyn`, `dyn/gen.dyn`, `dyn/jsonschema.dyn`, `dyn/migrate.dyn`, `site/main.dyn`):**
  - Replace LSP stop-the-world document compaction with per-open-document T2 `mem: region` ownership (`#take`/`#delete`), split T0 boot from T1 LSP, use `#try_alloc` at `Content-Length` boundaries and `json.parse_borrowed` per request, and separate scratch from output across formatter, codegen, JSON Schema, and migration paths.
  - Replace hand-rolled `OutBuf` doubling in `dyn/dcf/encode.dyn` with `strings.Builder`, and clear all `dyn vet` warnings across `dyn` and `site`.
- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.89` and `kit v0.11.9`.

## 0.18.8

- **LSP, formatter & C SDK performance (`dyn/lsp.dyn`, `dyn/format.dyn`, `dyn/main.dyn`, `c/dcf.h`):** stat-cache `prefixes.dcf`, precompute O(1) line offsets and single-pass enclosing/data walks, add stamp-validated `data_cache` and 32-line capped preview formatting, check import caches before disk reads via `SchemaLoader.resolve`, scope `infer_cache` invalidation, eliminate O(D×N)/O(N²) block rescanning in `dcf fmt`, and add seeded alias hashing, O(1) incremental UTF-8 columns, import caches, and `longjmp` leak fixes to `c/dcf.h`.
- **Toolchain & deps:** upgraded to Dyn `0.1.0-preview.88` and `kit v0.11.8`.

## 0.18.7

- **Security hardening (`dcf lsp`, `dcf`, `c/dcf.h`, `c/dcf_tool.c`):**
  - Fixed workspace sandbox escape in `dcf lsp` and `resolve_relative_path()` when `$prefix` lookups fail or symlinks point outside workspace/prefix roots, enforced regular-file and `MaxFile` (64 MiB) read limits across CLI/LSP and `dcf-c`, and fixed `uri_to_path()` for `file://localhost/...` and `%00`.
  - Returned JSON-RPC `-32601` (`Method not found`) for unknown LSP request methods.
  - Hardened C99 SDK (`c/dcf.h`) against billion-laughs `$ref`/`$"..."` expansion bombs, `size_t` allocation/write-buffer overflows, unbounded recursion across imports/check/resolve/merge/copy/write, schema alias DAG explosions, `longjmp` OOM memory leaks, schema default/choice refs, and locale-dependent float parsing/formatting.
  - Added seeded open-addressed hash indexing to `dcf_value` tables and `dcf_rule` fields in `c/dcf.h` and seeded `wyhash` indexing in `dyn/dcf`.
- **Correctness fixes (`dcf fmt`, `dyn/dcf`, `dcf gen`, `dcf init`, `dcf migrate-schema`, `dcf resolve`):**
  - Preserved relative source order of `use`/`extend` vs local keys in `dcf fmt` (data and schemas), prevented comment duplication on dotted keys, and fixed `fmt_find_closing_brace()` block-string scanning.
  - Fixed >53-bit integer vs float comparison precision loss in both Dyn and C99 schema validators, matched mixed tagged-union error messages across SDKs, and reported conflicts on duplicate strict `use`-imported `...:` open-table rules.
  - Cloned bytes when decoding into mutable `[]u8` in `dyn/dcf/decode.dyn`, quoted single-variant and keyword enum variants in `schema_of<T>`, and checked all elements before inlining lists in `encode<T>`.
  - Improved `dcf gen` (additional Dyn keywords, deferred `any` in mixed tagged unions, pre-reserved C entry-point names, signed-char-safe embedded schema bytes, NUL-safe `memcmp`), `dcf init` (output byte cap on keys, RFC-compliant email/host padding), `dcf migrate-schema` (`type`/`use` 0.2 detection), and `dcf resolve` (`//@schema` auto-discovery and arbitrary-depth `normalize_path()`).

## 0.18.6

- **LSP prefix schema imports & kit v0.11.7:** allow relative `use` imports (such as `../shared.schema.dcf`) within registered `$prefix` schema directories in `dcf lsp` while staying strictly confined to the prefix root, and updated `kit` dependency to `v0.11.7`.

## 0.18.5

- **Dyn preview 85 & kit v0.11.6:** updated the Dyn toolchain pin to `0.1.0-preview.85` and `kit` dependency to `v0.11.6`. Requires Dyn `0.1.0-preview.85+`.

## 0.18.4

- **Security hardening, correctness fixes, and performance optimizations:** hardened parser, schema validator, code generator, and LSP, and resolved correctness and performance findings across the pure-Dyn SDK and C implementation.

## 0.18.3

- **Dyn preview 83 & kit v0.11.5:** updated the Dyn toolchain pin to `0.1.0-preview.83`, updated `kit` dependency to `v0.11.5`, and resolved all remaining `dyn vet` warnings across `dyn/dcf`, CLI/LSP, and site packages. Requires Dyn `0.1.0-preview.83+`.

## 0.18.2

- **Dyn preview 80 & kit v0.11.4:** updated the Dyn toolchain pin to `0.1.0-preview.80`, updated `kit` dependency to `v0.11.4`, and scoped `lsp_infer_parent_fragment_schema` directory listing in a scratch region (`dyn vet` clean). Requires Dyn `0.1.0-preview.80+`.

## 0.18.1

- **Dyn preview 79 & kit v0.11.1:** updated the Dyn toolchain pin to `0.1.0-preview.79` and `kit` dependency to `v0.11.1`. Requires Dyn `0.1.0-preview.79+`.

## 0.18.0

- **Dyn preview 78:** migrated the pure-Dyn SDK (`dyn/dcf`), `dcf` CLI/LSP, and docs site generator to Dyn `0.1.0-preview.78` native regions (`region { ... }`, `in region`, `[..]T`, `map[K]V`) and `kit v0.11.0`. Requires Dyn `0.1.0-preview.78+`.

## 0.17.0

- **Dyn preview 76:** adopted one-way `str` → `[]const u8` coercion, zero-allocation
  `strings.push_format` across `dcf gen`/`lsp`/`main`, string `case` dispatch, and `kit v0.10.0`.
  Requires Dyn `0.1.0-preview.76+`.

## 0.16.0

- **Dyn preview 75 & `str` API:** migrated the pure-Dyn SDK (`dyn/dcf`), `dcf`
  CLI/LSP, and docs site generator to Dyn `0.1.0-preview.75`, using `str` across
  text APIs, `json.parse_borrowed`, anonymous struct literals (`.{...}`), and
  expression `if`/`case`. Requires Dyn `0.1.0-preview.75+` and `kit v0.9.0`.

## 0.15.0

- **Dyn preview 71:** the Dyn SDK (`dyn/dcf`), the `dcf` tool and the docs
  site generator now build with Dyn `0.1.0-preview.71` (string builders hold
  their arena, containers own their memory, splitters step with `bytes.next`).
  The SDK's public API is unchanged. CI and the docs name preview 71 as the
  minimum Dyn version.

## 0.8.0

- **General type unions (`T1 | T2 | ...`):**
  - Schemas can now union scalars, lists, maps, tables, `use` schemas, and
    `type` aliases (e.g. `ingress?: string min 1 | Ingress`,
    `cmd: string min 1 | [string] min 1`, `steps?: [string | CopyStep | RunStep]`)
    across both the Dyn and C99 SDKs, `dcf resolve`, `dcf fmt --schema`,
    `dcf json-schema`, `dcf init`, and `dcf lsp`.
  - Unions with 0 or 1 table variants discriminate cleanly by DCF value kind
    with no tag field required; unions with 2+ table variants continue to
    require a shared required choice discriminator across table variants.
  - Pure bare-word choices (`GET | POST`, `string | bool | map`) remain 100%
    backwards-compatible literal string choices.
- **Open-table rest rules (`...: TYPE`):**
  - Any `{ ... }` table or root `.schema.dcf` can now declare `...: TYPE`
    (with optional `min`/`max`/`format` modifiers, e.g. `...: any` or
    `...: string min 1`) so known fields stay strictly typed while undeclared
    keys are validated against `TYPE` (and filled by `resolve`).
  - Inherited across `use` / `extend` (and overridable via `extend`), formatted
    in `dcf fmt --schema`, emitted as JSON Schema `additionalProperties` in
    `dcf json-schema`, and supported in `dcf lsp` (including `.schema.dcf`
    completion).

## 0.6.0

- **Native intra-document references (`$path` & `$"...${path}..."`):**
  - Standalone `$a.b.c` references resolve late-bound (after `use` / `extend`
    composition) to the referenced node's exact typed DCF value (`size`,
    `duration`, integer, bool, string, list, or table), with static cycle and
    unresolved-path checking across both Dyn and C99 readers.
  - Explicit interpolated strings `$"prefix-${a.b}"` substitute scalar
    references (with `$$` escaping a literal `$`), while ordinary `"..."`,
    `` `...` ``, and `"""..."""` strings stay 100% literal and backwards-compatible.
- **Leading-dot relative import paths:** Fixed `extend ./base.dcf`,
  `use ./shared.dcf`, and `extend ../common.dcf` unquoted bare paths in both
  the Dyn and C99 parsers and `//@schema` inheritance scanners.

## 0.5.2

- **Explicit-only schema discovery (`dcf lsp` 1:1 with `dcf check`):** Removed
  implicit sibling `<name>.schema.dcf` / `schema.dcf` filename guessing from
  `dcf lsp`. A `.dcf` file is validated against a schema iff it declares
  `//@schema <path>` or `extend`s a file that does — plain `.dcf` files always
  stay freeform even when a `.schema.dcf` sits in the same directory.
- **One-click schema attachment code action:** When an unattached `.dcf` file
  has a sibling `<name>.schema.dcf` or `schema.dcf` nearby (and isn't marked
  `//@schema off`/`none`), `dcf lsp` offers an opt-in `Add //@schema ...` quick
  fix instead of activating it silently.

## 0.5.1

- **`dcf resolve` / `dcf-c resolve`:** New CLI subcommand to inspect the
  flattened canonical DCF result of all `use` and `extend` imports (plus
  overlays, optional `--defaults` materialization, and `.schema.dcf` schema
  flattening).
- **LSP inherited-attribute completion:** `dcf lsp` now completes inherited keys
  from `extend` / `use` bases (both top-level and dotted sub-keys, even in
  freeform / `//@schema off` files) with each attribute's current inherited
  value shown in completion details.
- **LSP resolved-composite hover:** Hovering on `extend`, `use`, `//@schema`
  (including `//@schema off`/`none`), or table headers now shows a live
  **Resolved composite** preview (or **Resolved schema** in `.schema.dcf`
  files).
- **Inherited `//@schema off`/`none` across `extend`:** Files extending a base
  with `//@schema off` / `//@schema none` now inherit that opt-out instead of
  falling through to an unrelated sibling `<name>.schema.dcf`, while explicit
  `//@schema` headers on the child still override it.
- **DCF 0.5 docs & grammars:** Updated spec/site references to DCF 0.5 and
  synced TextMate & Tree-sitter grammars (`use`, `extend`, `any`).

## 0.5.0

Unified `use` / `extend` composition, bidirectional Dyn SDK (`parse<T>`,
`encode<T>`, `schema_of<T>`), schema-to-code generation (`dcf gen dyn` /
`dcf gen c`), and live LSP hover previews (built with Dyn `0.1.0-preview.67`).

- **Unified `use` (strict) and `extend` (overlay/override) across data and
  schemas (Dyn + C99):**
  - `use <path>` enforces strict non-overlapping composition in both `.dcf` data
    files and `.schema.dcf` schema files (duplicate keys or conflicting type
    aliases are hard errors).
  - `extend <path>` imports a base file with recursive overlay/override
    semantics in both data files (at root or inside `{ ... }` table blocks) and
    schema files (at root or inside `{ extend base.schema.dcf, ... }` table
    blocks, overriding fields and `type` aliases).
  - `//@schema` inheritance: data files using `extend base.dcf` automatically
    inherit `base.dcf`'s `//@schema` directives (resolved relative to the base
    file), unless overridden with `//@schema off` / `//@schema none`.
  - `dcf fmt` preserves both `use` and `extend` declarations; `dcf lsp` adds
    live hover previews of resolved schema/data contents on `//@schema`, `use`,
    and `extend` lines plus go-to-definition.
- **Ergonomic Dyn SDK (`dyn/dcf/`):**
  - Struct-first `dcf.parse<T>`, `dcf.parse_with_schema<T>`,
    `dcf.parse_with_loader<T>`, `dcf.decode_value<T>`, `dcf.parse_value`, and
    `dcf.parse_schema` returning payload `dcf.Error` (`dcf.format_error`),
    preserving Dyn struct field defaults for omitted keys, and supporting unit
    enums and `f32` width/overflow guards.
  - `dcf.encode<T>` and `dcf.format_value` for writing Dyn structs and `Value`
    trees back out as canonical DCF text.
  - `dcf.schema_of<T>` for deriving a `.schema.dcf` directly from any Dyn struct
    via `#typeof(T)`.
- **Schema codegen (`dcf gen dyn` and `dcf gen c`):**
  - Generates typed Dyn modules (structs, choice enums, tagged union payload
    enums, `///` doc comments, embedded-schema `parse_<root>` loaders) and
    single-header C99 bindings (`dcf gen c`, verified under ASan/UBSan) from
    resolved `.schema.dcf` files.

## 0.4.4

- **Data `use <path>` imports (Dyn + C99):** `.dcf` data files can now import
  other `.dcf` files via `use path.dcf` at root, inside `{ ... }` table blocks,
  as a field value (`backup_db = use shared/db.dcf`), or inside lists
  (`[use routes/health.dcf, use routes/auth.dcf]`).
- **Overlay/merge semantics:** Member-position `use` merges recursively into the
  enclosing table (scalars and lists replace in file order), so local scalar,
  dotted-key, and block definitions cleanly override imported keys while
  same-file duplicate local keys remain an error. Circular imports and missing
  files fail loudly.
- **SDK, formatter & LSP support:** Added `dcf.parse_with_loader` and
  `dcf.read_with_loader` (Dyn) plus `dcf_parse_with_loader` (C99). `dcf fmt`
  preserves `use` statements and formats only local overrides; `dcf lsp`
  resolves data imports live, scopes document symbols to local keys, and
  supports go-to-definition on data `use` paths.

## 0.4.3

- **Explicit freeform opt-out (`//@schema off` / `//@schema none`):** Data files
  can now place `//@schema off` (or `//@schema none`) at the top to opt out of
  sibling `schema.dcf` / `<name>.schema.dcf` auto-discovery in `dcf lsp` and
  header auto-discovery in `dcf check` / `dcf-c check` (explicit `--schema` CLI
  flags still override it).
- **Freeform `any` schema type (Dyn + C99):** Schemas now support `any` to allow
  arbitrary freeform DCF values (scalars, lists, or nested tables with any keys)
  inside otherwise strictly validated schemas — including `extra?: any`,
  `metadata: any = {}`, `[any]`, and `map { any }`. Supported across `dcf check`,
  `dcf-c check`, `dcf fmt`, `dcf init`, `dcf json-schema` (exports `{}`), and
  `dcf lsp`.
- **Dyn SDK `*const dcf.Value` decoding:** Typed Dyn structs passed to
  `dcf.read` / `dcf.decode` can now declare `*const dcf.Value` fields to capture
  `any` / freeform subtrees directly.
- **`dcf fmt --schema` idempotence fix:** Fixed duplicate blank lines between
  `type` aliases and the first schema field on repeated formatting passes.
- **Documentation site:** Added the pure-Dyn static documentation site at
  https://17robots.github.io/dcf/ with freeform-first guides.

## 0.4.2

- **Schema `use <path>` imports (Dyn + C99):** Schemas can now import other
  schemas via `use path.schema.dcf` at root (splicing fields + top-level type
  aliases), inside `{ ... }` table blocks, or directly as a field/alias/union
  type (`app: use app.schema.dcf`, `type Db = use db.schema.dcf`,
  `use a.schema.dcf | use b.schema.dcf`). Duplicate keys, conflicting aliases,
  missing files, and circular imports are hard errors. Added
  `dcf.schema_with_loader` / `dcf.merge_schemas` (Dyn) and
  `dcf_schema_parse_with_loader` / `dcf_schema_merge` (C99).
- **Multiple `//@schema` directives & `--schema` merging:** Data files can list
  multiple leading `//@schema <path>` headers (merged in order with hard errors
  on key/alias conflicts or missing schema files); `dcf check`, `dcf-c check`,
  `dcf json`, and `dcf-c json` accept repeated `--schema` flags; `dcf fmt`
  preserves `use` declarations; `dcf lsp` supports cross-file `definition`,
  diagnostics, hover, completion, and live reload across imported and merged
  schemas.

## 0.4.1

Hardening, editor/LSP ergonomics, stdin formatting, and prebuilt cross-platform
releases (built with Dyn `0.1.0-preview.64`).

- **Prebuilt releases:** Added `.github/workflows/release.yml` publishing
  Linux (x86-64, ARM64), macOS (ARM64), and Windows (x86-64) archives plus
  `SHA256SUMS.txt` for direct download and `mise`.
- **`dcf fmt`:** Added stdin support (`dcf fmt` / `dcf fmt -`), fixed EOF
  comment duplication after block strings, preserved comments inside empty and
  trailing table blocks before `}`, preserved schema inline comments, and
  retained `type` alias references.
- **`dcf lsp`:** Added `codeAction` quick-fixes (quoting invalid bare words and
  inserting missing required schema keys), `@deprecated` doc-comment
  diagnostics (`Deprecated` tag) and completion tags, single-line `{`/`[` scope
  tracking, dotted keys and tagged union hover/completion, `definition`,
  `documentSymbol`, `formatting`, live schema revalidation, and Windows URI
  handling.
- **`dcf init`, `dcf check`, `dcf json`:** Relative `//@schema` paths and
  format+bound-fitting placeholders in `dcf init`, `//@schema` auto-discovery
  with `--no-schema` in `dcf check`, `dcf json --pretty`, and `--help` support.
- **C99 & Dyn SDK parity:** Stricter `url`, `host`/`hostport`, `email`,
  `semver`, and non-negative length-bound validation in both `c/dcf.h` and
  `dyn/dcf/`, plus `f32` overflow/width guards in `dcf.decode`.

## 0.4.0

Schema-driven config generation (`dcf init`), tagged table unions, built-in
string formats, constrained map keys, multi-error diagnostics, and SDK/tooling
hardening.

### Schemas
- **Tagged table unions:** `{ kind: "local", path: string } | { kind: "s3", bucket: string }`
  (and unions of `type` table aliases `Local | S3`), discriminated by a shared
  required choice field with disjoint values across variants. Exported as
  JSON Schema `oneOf`.
- **Built-in string formats:** `string format <name>` supporting `url`,
  `email`, `ip`, `ipv4`, `ipv6`, `host`, `hostport`, `semver`, `date`,
  `rfc3339`, and `uuid` (linear-time, zero-dependency in both C99 and Dyn;
  exported to JSON Schema `format`).
- **Map key constraints:** `map (string min 1 max 64 format host) { TYPE }`
  validates map keys as strings and exports to JSON Schema `propertyNames`.
- **Multi-error checking:** `dcf.check_all` / `dcf_check_all` collect every
  schema violation in one pass instead of stopping at the first error; used by
  `dcf check`, `dcf-c check`, and `dcf lsp`.

### Tooling & SDKs
- **`dcf init SCHEMA`:** generates schema-valid starter `.dcf` files (e.g.
  `dev.dcf`, `usertest.dcf`, `prod.dcf`) directly from a `.schema.dcf` file,
  with `--no-optional`, `--include-optional`, `--minimal`, `--no-comments`,
  `--no-schema-header`, `--schema-path`, and `-o FILE` (with overwrite guard
  and `--force`).
- **`dcf fmt` hardening:** preserves inline end-of-line comments, comments
  inside lists, comments inside empty/trailing table blocks before `}`, and
  EOF trailing comments without duplicating block-string lines; safely quotes
  multiline strings containing `"""`; preserves type-alias references; formats
  DCF 0.4 `format`, `map (KEY) { VAL }`, and tagged unions idempotently.
- **`dcf.decode` upgrades:** adds `dcf.Duration`, `dcf.Size`, `dcf.MapEntry<T>`
  for decoding `map { T }`, optional pointer fields (`*T` / `*const T`),
  `f32` overflow/width guards, and portable `#sizeof(usize)` + aligned slice
  allocation.
- **`dcf lsp` hardening:** per-document text arenas (eliminating unbounded
  memory growth on `didChange`), multi-error diagnostics via `dcf.check_all`,
  block/raw string skipping and single-line `{`/`[` scope scanning, dotted
  keys & tagged union hover/completion, `definition` (including `//@schema`),
  `documentSymbol`, `formatting`, `codeAction` quick-fixes (quoting invalid
  bare words and inserting missing required schema keys), live revalidation
  on schema `didChange`/`didSave`, and Windows `file:///C:/` URI support.
- **`dcf json --pretty` & `--safe-numbers`:** pretty-printed JSON output plus
  exact quoting of integers, durations, and sizes larger than IEEE-754
  `2^53 - 1` in both `dcf` and `dcf-c`.
- **`dcf check` `//@schema` auto-discovery** (with `--no-schema` opt-out) and
  stricter C99/Dyn format & bound validation (`url`, `host`/`hostport`,
  `email`, `semver`, non-negative integer `min`/`max` for `string`/`list`/`map`).
- Fixed an unescaped `}` format panic in unclosed `map {` schema errors.

## 0.3.0

Cleaner schemas, durations/sizes, overlay merging, and first-class tooling.

### Data
- **Durations and byte sizes:** `500ns`, `100us`, `250ms`, `5s`, `10m`, `2h`,
  `7d` (`duration`, stored as `u64` nanoseconds) and `512B`, `10KB`, `2MB`,
  `1GB`, `1TB`, `4KiB`, `64MiB`, `2GiB`, `1TiB` (`size`, stored as `u64`
  bytes).
- **`key = { ... }` accepted:** table members may be written either
  `key { ... }` or `key = { ... }`; `dcf fmt` canonicalizes to `key { ... }`.
- **Quoting hints:** parse errors on unquoted URLs (`https://...`) or
  digit-leading tokens (`127.0.0.1:8080`) quote the exact offending token in
  the diagnostic message.

### Schemas
- **Required by default + `?` for optional:** `key: TYPE` is required,
  `key?: TYPE` is optional with no default, and `key: TYPE = DEFAULT` is
  optional with a default (`?` + `= DEFAULT` is an error). The `required`
  modifier is removed.
- **`map { TYPE }`:** maps now use braces (`map { string max 256 }`) so braces
  always mean tables/maps and brackets always mean lists (`map { [string] }`).
- **Top-level non-recursive `type` aliases:** `type Port = u16 min 1`,
  `type Route = { method: Method, path: string }`. Fields literally named
  `type:` continue to work normally.
- **`duration` and `size` schema types:** bounded by unit-matched `min`/`max`
  and usable in choices (`500ms | 1s | 5s`).

### Tooling & SDKs
- **Overlay merging & resolution:** `dcf.merge` / `dcf_merge` recursively merge
  tables while replacing scalars and lists; `dcf.resolve` fills schema defaults
  into tables, lists, and maps; CLI `check` and `json` accept multiple overlay
  files and `--resolve`.
- **`dcf fmt [--check] [--write] [--schema]`:** canonical formatter for `.dcf`
  and `.schema.dcf`.
- **`dcf json-schema SCHEMA`:** exports DCF 0.3 schemas to JSON Schema draft
  2020-12 (`$defs`, `required`, `minimum`/`maximum`, `enum`, `description`).
- **`dcf lsp`:** built-in Language Server (diagnostics with `//@schema` /
  sibling schema discovery, hover with `///` docs, key/type/choice completion,
  alias go-to-definition, formatting, and quoting quick-fixes).
- **Editor grammars:** TextMate (`editors/textmate/dcf.tmLanguage.json`) and
  Tree-sitter (`editors/tree-sitter-dcf/`) grammars.
- **`dcf migrate-schema`:** converts both DCF 0.1 rule tables and DCF 0.2
  type-line schemas to DCF 0.3.

## 0.2.0

A less noisy syntax. Every 0.1 data file reads the same in 0.2; schemas move
to type lines.

### Data

- **Bare words are strings.** `name = chirp`, `path = data/chirp.sqlite3`,
  `host = localhost:8080`, `list = [a, b, c]`. A bare word starts with a
  letter, `_`, `/` or `.` and continues with letters, digits and
  `_ - . / : @ +`. `true` and `false` stay bools. Quotes are still needed for
  spaces, escapes, non-ASCII text, other punctuation and anything with `//` in
  it, such as a URL.
- **Dotted keys.** `database.path = x` sets `path` in table `database`,
  making the table on first use. Dotted members of one table may be spread
  through the file; a table written as a block, `database { ... }`, cannot
  also get members from dotted keys outside its block.
- `null`, `yes`, `inf` and other words that were errors in 0.1 are now
  strings. A schema that expects a bool or a number still rejects them.
- Numbers followed by word characters (`1.2.3`, `2026-11-30`, `80:90`) are
  errors whose message says to quote them.

### Schemas

Rule tables are replaced by type lines:

```dcf
// 0.1
port { type = "u16", default = 8080, min = 1, doc = "The port." }
routes { type = "list", item { type = "table", fields {
  method { type = "string", one_of = ["GET", "POST"] }
} } }

// 0.2
/// The port.
port: u16 = 8080 min 1
routes: [{
  method: GET | POST
}]
```

| 0.1 | 0.2 |
| --- | --- |
| `type = "u16"` | `u16` |
| `type = "table", fields { ... }` | `{ ... }` |
| `type = "list", item { ... }` | `[TYPE]` (with item `min`/`max` inside `[ ... ]`) |
| `type = "map", value { ... }` | `map [TYPE]` (with value `min`/`max` inside `[ ... ]`) |
| `one_of = ["a", "b"]` | `a \| b` |
| `default = 8080` | `= 8080` |
| `required = true` | `required` |
| `min = 1`, `max = 9` | `min 1`, `max 9` |
| `doc = "..."` | `/// ...` lines above the member |

Checking, defaults, limits and error positions work as in 0.1.

### Migrating

- Data files need no change. To drop quotes, `"chirp"` can become `chirp`
  wherever the text is a bare word.
- Run `dcf migrate-schema OLD.schema.dcf > NEW.schema.dcf` on each schema. It
  keeps the comment lines directly above each rule and the ones above the
  first rule, writes each `doc` as `///` lines, and checks that the result
  reads as a 0.2 schema. Things it changes or cannot carry over:
  - A `one_of` becomes a choice, whose type comes from its values: integers
    make an `int` choice and strings a `string` one, so `type = "u8"` is
    dropped (every value already fits it). Integers in the `one_of` of a
    `float`, `f64` or `f32` rule are written as floats (`1` as `1.0`).
  - Numbers are written in decimal without `_` (`0x10` becomes `16`).
  - Comments inside a rule table and after the last rule are dropped.
  - A list without `item` or a map without `value` has no 0.2 spelling: give
    it an item or value type first. `default` and `required` on an `item` or
    `value` rule have none either, and its `doc` is dropped (`min` and `max`
    on `item` or `value` convert into `[TYPE min ... max ...]`).
- Code that reads values does not change: bare words are ordinary strings, and
  dotted keys make ordinary tables. `dcf_value` (C) and `dcf.Value` (Dyn) have
  a new `dotted` field, and `dcf.Rule.doc` (Dyn) holds a member's `///` text.

## 0.1.0

The first version of the format, its schemas, the Dyn and C SDKs and the
`dcf` tool.
