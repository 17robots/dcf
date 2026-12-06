# DCF 0.6

DCF is a configuration format. A file holds keys and values. A schema, written
with the same values, says which keys a file must have, their types, their
defaults and their limits. The text never turns a word into a number or a
bool: `8080` is a number, `5s` is a duration, `64KiB` is a byte size, `true`
and `false` are bools, and a word such as `chirp` or `/var/lib/chirp` is a
string.

```dcf
// chirp.dcf
name = chirp
port = 18090
log = true

database.path = data/chirp.sqlite3
database.cache_size = 64KiB

routes = [
  { method = GET, path = / }
  { method = POST, path = /login, timeout = 2s }
]
```

Files use the extension `.dcf`. A schema conventionally uses `.schema.dcf`.

Every DCF 0.1, 0.2, 0.3, and 0.4 data file is a valid 0.5 file with the same meaning.
0.5 builds on 0.4 schemas (required-by-default with `?` for optional, `map (KEY) { TYPE }`,
top-level `type` aliases, `duration`, `size`, tagged table unions, built-in string `format`
validators, and `//@schema PATH` header directives) by adding unified `use` (strict) and
`extend` (overlay/override) composition across data and schema files, `//@schema off`/`none`,
and the freeform `any` schema type; `dcf migrate-schema` converts
0.1 and 0.2 schemas to current syntax. [CHANGES.md](CHANGES.md) has the details.

## 1. Text

A DCF file is UTF-8. A leading byte order mark (U+FEFF) is ignored. Lines end
with LF or CRLF. A carriage return anywhere else is an error.

Whitespace is space and tab. Newlines separate items (section 3). Control
characters other than tab, LF and CR are errors outside comments as well as
inside them.

A comment starts with `//` and runs to the end of the line. There are no block
comments. In a schema, a comment that starts with `///` is a doc (section 4).
In a data file, one or more leading `//@schema PATH` comments associate the file
with schemas (resolved relative to the data file's directory, and merged in
order—erroring on conflicting keys) for tools such as `dcf check` and `dcf lsp`;
`//@schema off` (or `//@schema none`) explicitly opts a file out of
schema checking (for example, when extending a schema-backed base file). Parsers treat all `//@schema`
lines as ordinary comments.

## 2. Values

| Kind | Written as |
| --- | --- |
| String | `chirp`, `"two words"`, `` `raw text` ``, or a `"""` block |
| Integer | `42`, `-7`, `1_000_000`, `0xff`, `0o755`, `0b1010` |
| Float | `1.5`, `-0.25`, `6.02e23`, `1e-9` |
| Bool | `true`, `false` |
| Duration | `500ns`, `100us`, `250ms`, `5s`, `10m`, `2h`, `7d` |
| Size | `512B`, `10KB`, `2MB`, `1GB`, `1TB`, `4KiB`, `64MiB`, `2GiB`, `1TiB` |
| List | `[ value, value ]` |
| Table | `{ key = value }`, `key { ... }`, or `key = { ... }` |

There is no null. A key that is absent is absent; `null` is the string
`"null"`.

### Bare words

A bare word is a string written without quotes. It starts with a letter
(`A-Z`, `a-z`), `_`, `/`, or `.`, and continues with letters, digits and
`_ - . / : @ +`:

```dcf
name = chirp
path = data/chirp.sqlite3
host = localhost:8080
method = GET
root = /var/lib/chirp
target = x86_64-none
list = [a, b, c]
```

A bare word ends at whitespace, `,`, `]`, `}` or the end of the line. Any
other character right after it is an error that says to quote the string, so
`name = café`, `a = b=c` and `call = f(x)` are errors. A word with a space in
it needs quotes: in `title = hello world` the `world` is an error.

- `true` and `false` are bools. Any other word is a string, including `null`,
  `yes`, `inf` and `truex`.
- A bare word cannot contain `//`: `url = http://example.com` is an error that
  says to quote it. A comment after a bare word needs whitespace before it.
- A `.` followed by a digit starts a float that is missing its leading digit:
  `.5` is an error that says to write `0.5`. `.config` and `./run` are words.
- A value that starts with a digit or `-` is a number and must be a valid one.
  `1.2.3`, `2026-11-30` and `80:90` are errors whose message says to quote
  them; `-x` is an error too.

A reader reports a bare word as an ordinary string, the same as the quoted
string with the same text. Quoted, raw and block strings are still needed for
spaces, escapes, non-ASCII text and any other character.

### Strings

A quoted string is `"` ... `"` on one line. These escapes are recognized:

| Escape | Meaning |
| --- | --- |
| `\"` | quote |
| `\\` | backslash |
| `\n` | line feed |
| `\r` | carriage return |
| `\t` | tab |
| `\u{X}` | the Unicode scalar value X, 1 to 6 hex digits |

Any other escape is an error, and so is a `\u{}` that names a surrogate
(D800-DFFF) or a value above 10FFFF. A raw tab is allowed; other control
characters must be escaped.

A raw string is `` ` `` ... `` ` `` on one line. Its bytes are taken as written,
with no escapes, so `` `C:\temp` `` is the seven characters `C:\temp`. A raw
string cannot contain a backtick.

A block string starts with `"""` at the end of a line and ends with a line
that holds only whitespace and `"""`. The whitespace before the closing `"""`
is the indent. It is removed from the start of every content line, and each
nonempty content line must start with exactly that indent. The newline before
the closing line is not part of the string. Escapes work as in quoted strings.

```dcf
query = """
  SELECT id, title
  FROM task
  """
```

The value is `SELECT id, title\nFROM task`.

### Integers

A decimal integer is an optional `-` and digits, with no leading zeros: `0`,
`17` and `-17` are valid, `007` and `+7` are not. Hex (`0x`), octal (`0o`) and
binary (`0b`) forms take an optional `-` before the prefix. Digits after the
prefix are case-insensitive for hex. A single `_` may stand between two digits.

Every reader must accept integers from -2^63 through 2^64-1 exactly. A value
outside that range is an error. Which integers fit a particular field is the
schema's or the program's business, not the syntax's.

### Floats

A float is an optional `-`, digits, and then a fraction (`.` and digits), an
exponent (`e` or `E`, an optional sign, digits), or both. Both sides of `.`
need a digit: `.5` and `5.` are errors. The integer part follows the
leading-zero rule. `_` works as in integers. There is no infinity or NaN. A
float that overflows binary64 is an error.

A number ends like a bare word: a letter, digit, `_`, `-`, `.`, `/`, `:`, `@`
or `+` right after it is an error (other than a duration or size unit suffix on
a nonnegative decimal integer).

### Durations and byte sizes

A nonnegative decimal integer followed directly by a unit suffix is a duration
(stored as exact `u64` nanoseconds) or a byte size (stored as exact `u64`
bytes). Overflowing `u64` is an error.

| Kind | Units |
| --- | --- |
| Duration | `ns` (1), `us` (10^3), `ms` (10^6), `s` (10^9), `m` (60s), `h` (3600s), `d` (86400s) |
| Size | `B` (1), `KB` (10^3), `MB` (10^6), `GB` (10^9), `TB` (10^12), `KiB` (2^10), `MiB` (2^20), `GiB` (2^30), `TiB` (2^40) |

## 3. Documents, tables and lists

A document is the body of a table without its braces. A table body is a
sequence of members. A member is one of:

```dcf
key = value
key { members }
```

`key = { members }` is accepted as equivalent to `key { members }`; `dcf fmt`
canonicalizes table members to `key { ... }`.

A key segment is bare, `[A-Za-z_][A-Za-z0-9_]*`, or quoted with `"` like a
string (escapes allowed, not empty). A bare key and a quoted key with the same
text are the same key. Readers keep members in file order.

### Dotted keys

A key may be several segments joined by `.`, with no whitespace around the
dots. Each segment but the last names a table, made the first time it is
used; the last segment is the member:

```dcf
database.path = data/chirp.sqlite3
port = 8080
database.cache_size = 65536
"x.y".z = 1
a.b { c = 2 }
```

is the same data as

```dcf
database {
  path = "data/chirp.sqlite3"
  cache_size = 65536
}
port = 8080
"x.y" { z = 1 }
a { b { c = 2 } }
```

- A table made by dotted keys gets its members from every dotted key that
  names it, wherever they are in the file. It takes its place in the file
  order where it first appears, and so does each of its members.
- Each member is set once. `a.b = 1` and `a.b = 2` in one file is an error,
  as is `a.b = 1` followed by `a = 2` or `a { ... }`, and `a = 1` followed by
  `a.b = 2`.
- A table written as a block, `database { ... }`, holds what its block says.
  A dotted key outside the block cannot add to it: `database { path = x }`
  then `database.size = 1` is an error, and so is the reverse order. The
  error is at the later key and names the line of the earlier one. Dotted
  keys inside the block, such as `database { cache.size = 1 }`, are fine.
- Dotted keys work in any table body, including a table inside a list:
  `[{ point.x = 1, point.y = 2 }]`.
- An error about a dotted key as a whole (a member set twice, a block
  conflict) is at the start of the key. A schema error about the member is at
  its last segment, and one about a table it made at that table's first
  segment.

A key may appear once in a table: a second one is an error.

### Lists and separators

A list is `[`, items, `]`. An item is any value. A table item is written
`{ members }`. Items in one list may have different kinds unless a schema says
otherwise.

Members and items are separated by a comma, one or more newlines, or a comma
followed by newlines. A trailing separator before `}`, `]` or the end of the
document is allowed. Two commas in a row are an error. A member must end where
the next one starts: `a = 1 b = 2` is an error.

Readers must support nesting at least 64 levels deep and may reject deeper
nesting. Each segment of a dotted key but the last counts as a level.

### Data imports (`use` and `extend`)

A data file can compose or extend other `.dcf` files by relative or absolute
path (bare word or quoted string):

```dcf
extend base.dcf
use shared/region.dcf

port = 443
database.host = prod-db.internal

backup_db = use shared/db.dcf
routes = [
  use routes/health.dcf
  use routes/auth.dcf
]
```

- **`use PATH` (strict composition):** At root or inside `{ ... }`, splices
  the imported file's members into the enclosing table; duplicate keys (across
  `use` or with local keys) are syntax errors. As a value (`key = use PATH` or
  `[use PATH]`), evaluates directly to the imported file's root table.
- **`extend PATH` (inheritance / overlay):** At root or inside `{ ... }`,
  loads the base file and merges it using overlay semantics (nested tables
  merge recursively; scalars and lists replace in file order). Local scalar,
  dotted-key, and block definitions override extended keys, while duplicate
  local keys in the same file remain an error. Tools (`dcf check`, `dcf lsp`)
  also inherit `//@schema` directives from extended base files unless the
  child file declares its own `//@schema` (or `//@schema off`).
- **Disambiguation:** `use` and `extend` are only imports when followed by
  horizontal whitespace and a path on the same line, so `use = true`,
  `extend = false`, `mode = use`, and `[use, drop]` remain ordinary keys and
  bare words.
- **Errors:** Missing files, circular imports, excessive nesting, or imports
  without a file loader are syntax errors.

### Intra-document references (`$path` and `$"...${path}..."`)

A data file can reference other keys in the merged root document without adding
scripting:

```dcf
inputs {
  env     = dev
  storage = 20GB
}

db {
  name    = $"${inputs.env}-db"
  storage = $inputs.storage
}
```

- **`$path` (typed value reference):** `$seg1.seg2` resolves late-bound (after
  all `use` and `extend` merges complete) to a deep copy of the target node,
  preserving its exact DCF kind (`size`, `duration`, integer, bool, string,
  list, or table). Overriding `inputs.storage = 200GB` in a child file via
  `extend` automatically updates every `$inputs.storage` reference.
- **`$"...${path}..."` (interpolated string):** Explicitly opts into scalar
  interpolation inside a quoted string (`$$` writes a literal `$`). Ordinary
  `"..."`, raw `` `...` ``, and block `"""..."""` strings are never
  interpolated.
- **Errors:** Missing reference paths, reference cycles (`a = $b`, `b = $a`),
  unterminated `${...}`, and interpolating non-scalar tables or lists are
  syntax errors.

## 4. Schemas

A schema is a list of top-level type aliases and members, one per line or
separated by commas:

```dcf
// chirp.schema.dcf
type NonEmpty = string min 1 max 256
type Port = u16 min 1
type Route = {
  method: GET | POST | DELETE = GET
  path: NonEmpty
  timeout: duration = 5s min 100ms max 1m
}

/// Shown in logs.
name: NonEmpty
port: Port = 8080
log: bool = false
database: {
  path: NonEmpty
  cache_size: size = 64KiB min 4KiB
}
tls?: {
  cert: NonEmpty
  key: NonEmpty
}
routes: [Route] min 1
env?: map { string max 256 }
```

Each member of the schema is the rule for the key with the same name in the
data's top-level table.

### Schema imports (`use` and `extend`)

A schema can compose or extend other schema files by relative or absolute path
(bare word or quoted string):

```dcf
extend base.schema.dcf
use shared/metrics.schema.dcf

type Db = use shared/db.schema.dcf

port: Port = 443
app: use shared/db.schema.dcf
thing: {
  extend shared/db.schema.dcf
  port: Port = 5433
  label: string
  inner: use shared/extra.schema.dcf
}
storage: use local.schema.dcf | use s3.schema.dcf
```

- **`use PATH` (strict composition):** At root or inside `{ ... }`, splices
  the imported schema's fields (and top-level `type` aliases at root);
  duplicate keys or conflicting aliases are hard schema errors. As a type
  (`key: use PATH`, `[use PATH]`, `type Name = use PATH`, or in a table union
  `use a.schema.dcf | use b.schema.dcf`), evaluates directly to the imported
  schema's root table.
- **`extend PATH` (inheritance / override):** At root or inside `{ ... }`,
  inherits the base schema's fields (and top-level `type` aliases at root) as
  overridable defaults so local fields or `type` aliases can override them,
  while duplicate local definitions in the same file remain an error.
- **Strict cycles & diamond imports:** Missing files and circular imports are
  schema errors. Identical `type` aliases originating from the same shared file
  (diamond imports) are deduplicated.
- Fields literally named `use` or `extend` (`use: string`, `extend?: bool`)
  still work normally because `use` and `extend` are only directives when
  followed by whitespace and a path.

### Type aliases

A top-level alias names a reusable type and optional `min`/`max` limits:

```dcf
type Name = TYPE [min V] [max V] [format NAME]
```

- Aliases are top-level only, non-recursive, and must be defined before use.
- An alias cannot redefine a built-in type name or carry a default or `?`.
- A field literally named `type` (`type: string`, `type?: string`) still works
  normally because `type` is only an alias when followed by whitespace and a
  bare identifier.

### Members

```
key[?]: TYPE [= DEFAULT] [min V] [max V] [format NAME]
```

- **Required by default:** `key: TYPE` is required. `key?: TYPE` is optional
  with no default. `key: TYPE = DEFAULT` is optional and defaults to `DEFAULT`.
  Writing both `?` and `= DEFAULT` is a schema error.
- The key is a bare key or a quoted key, not a dotted one. A key appears once
  in each table.
- `= DEFAULT` comes right after the type. It is any value, written as in data:
  `= localhost:8080`, `= 8080`, `= 5s`, `= [a, b]`, and for a table,
  `= { path = x }`. A default after a modifier is an error.
- Then the limits, in either order, each at most once: `min V`, `max V`.
- A member ends at the end of its line or at a comma. Only `{ ... }`,
  `[ ... ]`, `map { ... }`, and a choice's `|` carry it onto the next lines.

### Types

| Type | Accepts |
| --- | --- |
| `string` | a string |
| `bool` | a bool |
| `int` | an integer from -2^63 through 2^63-1 |
| `i8`, `i16`, `i32`, `i64` | an integer that fits the signed width |
| `u8`, `u16`, `u32`, `u64` | an integer that fits the unsigned width |
| `isize`, `usize` | as `i64` and `u64` |
| `float`, `f64` | a float, or an integer, taken as binary64 |
| `f32` | as `f64`, and finite after rounding to binary32 |
| `duration` | a duration literal (`5s`, `100ms`, ...), bounded by duration `min`/`max` |
| `size` | a byte size literal (`64KiB`, `10MB`, ...), bounded by size `min`/`max` |
| `any` | any valid DCF value (scalar, list, or nested freeform table) |
| `Alias` | a previously declared top-level `type` alias |
| `use PATH` | the root table of an imported schema file |
| `{ members }` | a table whose keys are exactly these members' (`{}` has none) |
| `[TYPE]` | a list whose every item is a TYPE (with optional `min`/`max` inside `[ ... ]`) |
| `map { TYPE }` | a table with any keys, whose every member's value is a TYPE (with optional `min`/`max` inside `{ ... }`) |
| `v1 \| v2 \| ...` | a choice: one of these values |

`{ members }` holds members as the schema's top level does, on separate lines
or separated by commas: `point: { x: f64, y: f64 }`.

`[TYPE]` and `map { TYPE }` take any type, so `[[u8]]`, `[{ ... }]` and
`map { [string] }` work. Inside `[ ... ]` or `map { ... }`, the item or value
type may carry `min V` and `max V` limits:

```dcf
tags: [string max 64] min 1
env?: map { string max 256 }
ports: [u16 min 1] = [80]
```

`= DEFAULT`, `min` and `max` outside the container apply to the list or map
itself (`min` and `max` count its items or members). `?`, `required` and
`= DEFAULT` inside `[ ... ]` or `map { ... }` are errors.

### Choices

A choice is one or more values separated by `|`:

```dcf
method: GET | POST | DELETE = GET
level: 1 | 2 | 4
ratio: 0.5 | 1.0
timeout: 500ms | 1s | 5s
path: `C:\temp` | "two words" | plain
```

- The values are bare words, quoted or raw strings, numbers, bools, durations,
  or sizes, all of one kind. Mixing kinds is an error.
- A bare word followed by `|` is a choice value even when it is a type name:
  `kind: string | bool` accepts the strings `"string"` and `"bool"`. A single
  bare word with no `|` is a type name, so a choice of one string is quoted:
  `mode: "only"`.
- A line may end after a `|`; the choice goes on with the next line.
- Every value must pass the member's other rules (`min`, `max`, integer range),
  and data must equal one of them.

### Type unions

A union of two or more types separated by `|` accepts a value matching one of
the variants:

```dcf
type Ingress = { host: string min 1, path: string = "/" }
type CopyStep = { kind: "copy", src: string min 1, dst: string min 1 }
type RunStep = { kind: "run", cmd: string min 1 }

ingress?: string min 1 | Ingress
cmd: string min 1 | [string] min 1
steps?: [string min 1 | CopyStep | RunStep]
```

- A `|` expression is a type union whenever at least one arm is a structured
  type (`{ ... }`, `[...]`, `map { ... }`, `use PATH`), a `type` alias, or a
  built-in type with inline `min`/`max`/`format` modifiers. When every arm is a
  bare word without modifiers (such as `GET | POST` or `string | bool | map`),
  it remains a literal string choice.
- Nested union `type` aliases flatten automatically (`type TableStep = CopyStep | RunStep`, `type Step = string | TableStep`).
- Non-table variants are discriminated by DCF value kind; duplicate kinds (or
  combining `map { ... }` and `{ ... }` in the same union) are schema errors.
- If a union has **0 or 1 table variants**, DCF value kind discriminates every
  variant unambiguously with no tag field required.
- If a union has **2 or more table variants**, all table variants must share a
  required choice field (such as `kind: "copy"` vs `kind: "run"`) whose allowed
  values have the same scalar kind and are pairwise disjoint across variants.
  That field is the discriminator for table values.
- A value is checked against the single matching variant, and `resolve` fills
  defaults from that variant.

### Open tables (`...: TYPE`)

By default, a `{ ... }` table (and a schema's top level) is closed: any key not
explicitly listed is an error. Adding a rest rule `...: TYPE` (with optional
`min`/`max`/`format` modifiers) keeps known fields strictly typed while
validating any additional undeclared keys against `TYPE`:

```dcf
type Resource = {
  kind: string min 1
  name: string min 1
  ...: any
}

labels: {
  env: string = "dev"
  ...: string min 1
}
```

- Known fields are still validated strictly (including required checks and
  defaults).
- Any undeclared key in the table is validated against the `...:` rule, and
  `resolve` fills defaults inside values matched by `...:`.
- `...:` may appear at most once per table (unless overriding an inherited rule
  from `extend`), is inherited across `use`/`extend` and schema merges, and
  maps to JSON Schema `additionalProperties`.

### Limits and string formats

`min` and `max` bound a number's value (with numbers), a duration's value
(with duration literals), or a size's value (with size literals). For a string
they bound its length in Unicode scalar values, for a list its item count, and
for a map its member count; for strings, lists, and maps `min` and `max` must
be non-negative integers. On `bool`, a bool choice, `any`, `{ ... }`, and table
unions they are errors.

`format NAME` applies to `string` rules and checks a built-in linear-time
format:

| Format | Rule |
| --- | --- |
| `url` | ASCII printable (no spaces), RFC 3986 scheme + `://` + valid authority (`[userinfo@]host[:port]`) + optional path/query/fragment |
| `email` | ASCII `local@domain` (local ≤ 64 bytes, RFC 5322 atext without leading/trailing `.` or `..`; domain contains `.` and is a valid `host` name) |
| `ipv4` | Dotted-quad decimal octets `0..255` without leading zeros |
| `ipv6` | Standard RFC 4291 hex groups with optional single `::` compression and optional embedded IPv4 |
| `ip` | Either `ipv4` or `ipv6` |
| `host` | Either `ipv4`, `ipv6`, or DNS hostname (1–253 bytes, labels 1–63 ASCII alnum/hyphen, final label not all-numeric) |
| `hostport` | `(ipv4 | hostname):port` or `[ipv6]:port`, with port `1..65535` |
| `semver` | SemVer 2.0.0 `MAJOR.MINOR.PATCH[-PRERELEASE][+BUILD]` (no leading zeros on numeric core or pre-release identifiers) |
| `date` | Calendar-valid `YYYY-MM-DD` (including leap years) |
| `rfc3339` | Calendar-valid `YYYY-MM-DD[T|t| ]HH:MM:SS[.frac](Z|z|±HH:MM)` |
| `uuid` | Canonical 36-character hyphenated hex `8-4-4-4-12` |

Maps may also constrain their keys with an optional string rule in parentheses
before the value braces: `map (string format host max 64) { u16 min 1 }`.

### Docs

`///` lines directly above a member or `type` alias are its doc, for people
and tools (`dcf lsp`, `dcf json-schema`):

```dcf
/// Where the database lives.
/// Relative paths start at the working directory.
path: string = data/chirp.sqlite3
```

- The doc is the text after `///` on each line, less one space if there is
  one, joined by line feeds.
- A `///` line must be on its own line, directly above a member or type alias.
- `//` is an ordinary comment anywhere. In a data file `///` is an ordinary
  comment too.

### Schema errors

These make a schema invalid:

- `?` together with `= DEFAULT`.
- `required` modifier or `map [...]` from 0.2, or a 0.1 rule table; messages
  point to `dcf migrate-schema`.
- A default or choice value that fails the member's own rules.
- `min` greater than `max`, mismatched limit kinds (e.g. `duration min 10`),
  or a limit on `bool` / `{ ... }`.
- `?`, `required`, or `= DEFAULT` inside `[ ... ]`, `map { ... }`, or on a
  `type` alias.
- Unknown, duplicate, recursive, or built-in-shadowing type alias names.
- Missing, circular, or key/alias-conflicting `use PATH` schema imports.

### Checking and overlays

A table is checked member by member:

1. A member whose key has no rule is an error.
2. A member is checked against its rule's type and limits.
3. A rule whose key is absent: if it is required, that is an error; if it has a
   default, the default is the value; otherwise the key stays absent.

Multiple data files can be layered via `dcf.merge` / `dcf_merge` (or passing
multiple files to `dcf check` / `dcf json`): nested tables merge recursively by
key while scalars and lists replace.

## 5. Grammar

The grammar below sums up sections 2 to 4. `ws` is spaces, tabs and `//`
comments; `nl` is a line ending. Whitespace may stand between tokens except
inside a key, a number, a unit literal or a word.

```
document  = sep? (entry (sep entry)*)? sep?
sep       = ws ("," | nl) (ws nl)*
entry     = use | extend | member
member    = key ws ("=" ws value | "{" table "}")
key       = segment ("." segment)*
segment   = [A-Za-z_][A-Za-z0-9_]* | quoted
value     = use | scalar | block | "[" list "]" | "{" table "}"
scalar    = quoted | raw | duration | size | number | "true" | "false" | word
word      = (letter | "_" | "/" | "." not before a digit) (letter | digit | [_\-./:@+])*
            -- not containing "//"; followed by ws, ",", "]", "}" or nl

schema    = sep? (item (sep item)*)? sep?
item      = use | extend | alias | rule
use       = "use" ws (word | quoted)
extend    = "extend" ws (word | quoted)
alias     = doc* "type" ws ident ws "=" ws inner
rule      = doc* segment "?"? ws ":" ws type (ws "=" ws value)? (ws mod)*
doc       = "///" text nl
mod       = "min" ws bound | "max" ws bound | "format" ws ident
type      = name | ident | use | "{" table_schema "}" | union | "[" inner "]"
          | "map" (ws "(" inner ")")? ws "{" inner "}" | choice
union     = table_ref (ws "|" ws nl* table_ref)+
table_ref = "{" table_schema "}" | use | ident  -- ident must alias a table
inner     = type (ws mod)*
name      = "string" | "bool" | "int" | "i8" | "i16" | "i32" | "i64" | "u8" | "u16"
          | "u32" | "u64" | "isize" | "usize" | "float" | "f64" | "f32" | "duration" | "size" | "any"
choice    = scalar (ws "|" ws nl* scalar)*   -- a lone bare word is a type name
```

## 6. Reporting errors

A reader reports the line and column of each error (both start at 1; columns
count Unicode scalar values) and a message. Fail-fast APIs (`dcf.check` /
`dcf_check`) stop on the first error; collecting APIs (`dcf.check_all` /
`dcf_check_all`, `dcf check`, `dcf lsp`) report every schema violation in one
pass. Messages are not part of the format, but they should name what was
expected and show how to fix common mistakes, such as quoting an unquoted URL
or IP address.

## 7. Versions

This is DCF 0.6. Until 1.0, versions may change the format; each change is
recorded in [CHANGES.md](CHANGES.md) with how to update files.
