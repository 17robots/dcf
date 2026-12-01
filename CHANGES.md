# Changes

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
