# DCF 0.2

DCF is a configuration format. A file holds keys and values. A schema, written
with the same values, says which keys a file must have, their types, their
defaults and their limits. The text never turns a word into a number or a
bool: `8080` is a number, `true` and `false` are bools, and a word such as
`chirp` or `/var/lib/chirp` is a string.

```dcf
// chirp.dcf
name = chirp
port = 18090
log = true

database.path = data/chirp.sqlite3
database.cache_size = 65536

routes = [
  { method = GET, path = / }
  { method = POST, path = /login }
]
```

Files use the extension `.dcf`. A schema conventionally uses `.schema.dcf`.

Every DCF 0.1 data file is a valid 0.2 file with the same meaning. 0.2 schemas
are written as type lines (section 4) instead of 0.1's rule tables; `dcf
migrate-schema` converts them. [CHANGES.md](CHANGES.md) has the details.

## 1. Text

A DCF file is UTF-8. A leading byte order mark (U+FEFF) is ignored. Lines end
with LF or CRLF. A carriage return anywhere else is an error.

Whitespace is space and tab. Newlines separate items (section 3). Control
characters other than tab, LF and CR are errors outside comments as well as
inside them.

A comment starts with `//` and runs to the end of the line. There are no block
comments. In a schema, a comment that starts with `///` is a doc (section 4).

## 2. Values

| Kind | Written as |
| --- | --- |
| String | `chirp`, `"two words"`, `` `raw text` ``, or a `"""` block |
| Integer | `42`, `-7`, `1_000_000`, `0xff`, `0o755`, `0b1010` |
| Float | `1.5`, `-0.25`, `6.02e23`, `1e-9` |
| Bool | `true`, `false` |
| List | `[ value, value ]` |
| Table | `{ key = value }`, or as a member, `key { ... }` |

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
or `+` right after it is an error.

## 3. Documents, tables and lists

A document is the body of a table without its braces. A table body is a
sequence of members. A member is one of:

```dcf
key = value
key { members }
```

The second form is the only way to write a table as a member. `key = { ... }`
is an error, so a table has one spelling in each position.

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

## 4. Schemas

A schema is a list of members, one per line or separated by commas, each a
key, a colon and a type:

```dcf
// chirp.schema.dcf
/// Shown in logs.
name: string required
port: u16 = 8080 min 1
log: bool = false
database: {
  path: string required
  cache_size: usize = 65536
} required
routes: [{
  method: GET | POST | DELETE
  path: string required
}] min 1
env: map [string max 256]
```

Each member of the schema is the rule for the key with the same name in the
data's top-level table.

### Members

```
key: TYPE [= DEFAULT] [required] [min V] [max V]
```

- The key is a bare key or a quoted key, not a dotted one. A key appears once
  in each table.
- `= DEFAULT` comes right after the type. It is any value, written as in data:
  `= localhost:8080`, `= 8080`, `= [a, b]`, and for a table, `= { path = x }`.
  A default after a modifier is an error.
- Then the modifiers, in any order, each at most once: `required`, `min V`,
  `max V`. V is an integer or a float. Any other word there is an error.
- A member ends at the end of its line or at a comma. Only `{ ... }` and
  `[ ... ]` types and a choice's `|` (below) carry it onto the next lines.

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
| `{ members }` | a table whose keys are exactly these members' (some may be absent); `{}` has none |
| `[TYPE]` | a list whose every item is a TYPE (with optional `min`/`max` inside `[ ... ]`) |
| `map [TYPE]` | a table with any keys, whose every member's value is a TYPE (with optional `min`/`max` inside `[ ... ]`) |
| `v1 \| v2 \| ...` | a choice: one of these values |

`{ members }` holds members as the schema's top level does, on separate lines
or separated by commas: `point: { x: f64, y: f64 }`.

`[TYPE]` and `map [TYPE]` take any type, so `[[u8]]`, `[{ ... }]` and
`map [[string]]` work. Inside `[ ... ]`, the item or value type may carry
`min V` and `max V` limits (each at most once, in either order) to bound each
item or value:

```dcf
tags: [string max 64] min 1
env: map [string max 256]
ports: [u16 min 1] = [80]
```

`= DEFAULT`, `required`, `min` and `max` outside the brackets apply to the list
or map itself (`min` and `max` count its items or members). `required` and
`= DEFAULT` inside `[ ... ]` are errors, since items in a list or map are never
absent.

### Choices

A choice is one or more values separated by `|`:

```dcf
method: GET | POST | DELETE = GET
level: 1 | 2 | 4
ratio: 0.5 | 1.0
path: `C:\temp` | "two words" | plain
```

- The values are bare words, quoted or raw strings, numbers, or bools, all of
  one kind. A string choice has type `string`, an integer choice `int`, a
  float choice `f64` and a bool choice `bool`. Mixing kinds is an error.
- A bare word followed by `|` is a choice value even when it is a type name:
  `kind: string | bool` accepts the strings `"string"` and `"bool"`. A single
  bare word with no `|` is a type name, so a choice of one string is quoted:
  `mode: "only"`. A choice of one number is just the number.
- A line may end after a `|`; the choice goes on with the next line. A bare
  word in a choice may be followed by `|` directly: `GET|POST`.
- Every value must pass the member's other rules (`min`, `max`, the range of
  `int`), and data must equal one of them.

### Limits

`min` and `max` bound a number's value. For a string they bound its length in
Unicode scalar values, for a list its number of items and for a map its number
of members. They apply to choices of strings and numbers. On `bool`, a bool
choice and `{ ... }` they are errors.

### Docs

`///` lines directly above a member are its doc, for people and tools:

```dcf
/// Where the database lives.
/// Relative paths start at the working directory.
path: string = data/chirp.sqlite3
```

- The doc is the text after `///` on each line, less one space if there is
  one, joined by line feeds.
- A `///` line must be on its own line, and the run of `///` lines must be
  directly above a member: a blank line, a `//` comment, a `}` or the end of
  the file after it is an error, and so is `///` after other text on a line.
- `//` is an ordinary comment anywhere. In a data file `///` is an ordinary
  comment too.

### Schema errors

These make a schema invalid:

- `required` together with a default.
- A default that fails the member's own rules, such as `a: u8 = 300` or
  `method: GET | POST = PUT`.
- A choice value that fails them, such as `code: a | bbbb max 3`.
- `min` greater than `max`.
- A modifier that does not apply to the type, an unknown modifier, a modifier
  given twice, or `min` or `max` without a number.
- `required` or `= DEFAULT` inside `[ ... ]` (on a list item or map value).
- An unknown type name, such as `text`, or `list` and `table`, which 0.2 spells
  `[TYPE]` and `{ ... }`.
- A 0.1 rule table, `name { type = "string" }`; the message points to
  `dcf migrate-schema`.

### Checking

A table is checked member by member:

1. A member whose key has no rule is an error.
2. A member is checked against its rule's type and limits.
3. A rule whose key is absent: if it is required, that is an error; if it has a
   default, the default is the value; otherwise the key stays absent.

Every error reports the line and column of the value or key at fault, the path
of keys and list positions that leads to it (such as `routes[1].method`), and
the rule it broke. Errors in a schema report the path of member keys that
leads to the rule (such as `routes.method`).

## 5. Grammar

The grammar below sums up sections 2 to 4. `ws` is spaces, tabs and `//`
comments; `nl` is a line ending. Whitespace may stand between tokens except
inside a key, a number or a word.

```
document  = sep? (member (sep member)*)? sep?
sep       = ws ("," | nl) (ws nl)*
member    = key ws ("=" ws value | "{" table "}")
key       = segment ("." segment)*
segment   = [A-Za-z_][A-Za-z0-9_]* | quoted
value     = scalar | block | "[" list "]" | "{" table "}"
scalar    = quoted | raw | number | "true" | "false" | word
word      = (letter | "_" | "/" | "." not before a digit) (letter | digit | [_\-./:@+])*
            -- not containing "//"; followed by ws, ",", "]", "}" or nl

schema    = sep? (rule (sep rule)*)? sep?
rule      = doc* segment ws ":" ws type (ws "=" ws value)? (ws modifier)*
doc       = "///" text nl
modifier  = "required" | limit
limit     = "min" ws number | "max" ws number
type      = name | "{" schema "}" | "[" inner "]" | "map" ws "[" inner "]" | choice
inner     = type (ws limit)*
name      = "string" | "bool" | "int" | "i8" | "i16" | "i32" | "i64" | "u8" | "u16"
          | "u32" | "u64" | "isize" | "usize" | "float" | "f64" | "f32"
choice    = scalar (ws "|" ws nl* scalar)*   -- a lone bare word is a name
```

## 6. Reporting errors

A reader reports the line and column of the first error (both start at 1;
columns count Unicode scalar values) and a message. Messages are not part of
the format, but they should name what was expected, such as
`expected "=" or "{" after the key`, and say how to fix a common mistake, such
as quoting a string.

## 7. Versions

This is DCF 0.2. Until 1.0, versions may change the format; each change is
recorded in [CHANGES.md](CHANGES.md) with how to update files.
