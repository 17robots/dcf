# Changes

## 0.2.0 (unreleased)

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
