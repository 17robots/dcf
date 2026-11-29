# DCF 0.1

DCF is a configuration format. A file holds keys and values. A schema, written
in DCF too, says which keys a file must have, their types, their defaults and
their limits. The text never decides a type by guessing: a value is a string
only when it is quoted, and a schema or a program's own types decide the rest.

```dcf
// chirp.dcf
name = "chirp"
port = 18090
log = true

database {
  path = "chirp.sqlite3"
  cache_size = 65536
}

routes = [
  { method = "GET", path = "/" }
  { method = "POST", path = "/login" }
]
```

Files use the extension `.dcf`. A schema conventionally uses `.schema.dcf`.

## 1. Text

A DCF file is UTF-8. A leading byte order mark (U+FEFF) is ignored. Lines end
with LF or CRLF. A carriage return anywhere else is an error.

Whitespace is space and tab. Newlines separate items (section 3). Control
characters other than tab, LF and CR are errors outside comments as well as
inside them.

A comment starts with `//` and runs to the end of the line. There are no block
comments.

## 2. Values

| Kind | Written as |
| --- | --- |
| String | `"text"`, `` `raw text` ``, or a `"""` block |
| Integer | `42`, `-7`, `1_000_000`, `0xff`, `0o755`, `0b1010` |
| Float | `1.5`, `-0.25`, `6.02e23`, `1e-9` |
| Bool | `true`, `false` |
| List | `[ value, value ]` |
| Table | `{ key = value }`, or as a member, `key { ... }` |

There is no null. A key that is absent is absent.

Any other bare word is an error. `name = chirp` fails, and a reader should say
that strings need quotes: `"chirp"`.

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
with no escapes, so `` `C:\temp` `` is the five characters `C:\temp`. A raw string
cannot contain a backtick.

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

## 3. Documents, tables and lists

A document is the body of a table without its braces. A table body is a
sequence of members. A member is one of:

```dcf
key = value
key { members }
```

The second form is the only way to write a table as a member. `key = { ... }`
is an error, so a table has one spelling in each position.

A key is bare, `[A-Za-z_][A-Za-z0-9_]*`, or quoted with `"` like a string
(escapes allowed, not empty). A bare key and a quoted key with the same text
are the same key. A key may appear once in a table: a second one is an error.
Readers keep members in file order.

A list is `[`, items, `]`. An item is any value. A table item is written
`{ members }`. Items in one list may have different kinds unless a schema says
otherwise.

Members and items are separated by a comma, one or more newlines, or a comma
followed by newlines. A trailing separator before `}`, `]` or the end of the
document is allowed. Two commas in a row are an error. A member must end where
the next one starts: `a = 1 b = 2` is an error.

Readers must support nesting at least 64 levels deep and may reject deeper
nesting.

## 4. Schemas

A schema is a DCF document. Each member of the document is a rule for the key
with the same name in the data's top-level table.

```dcf
// chirp.schema.dcf
name { type = "string", required = true, doc = "Shown in logs." }
port { type = "u16", default = 8080, min = 1 }
log { type = "bool", default = false }
database {
  type = "table"
  required = true
  fields {
    path { type = "string", required = true }
    cache_size { type = "usize", default = 65536 }
  }
}
routes {
  type = "list"
  min = 1
  item {
    type = "table"
    fields {
      method { type = "string", one_of = ["GET", "POST", "DELETE"] }
      path { type = "string", required = true }
    }
  }
}
```

### Rule keys

| Key | Value | Meaning |
| --- | --- | --- |
| `type` | string, required | the value's type, below |
| `doc` | string | a description for people and tools |
| `required` | bool | the key must be present; default `false` |
| `default` | value | used when the key is absent; must pass the rule |
| `min`, `max` | integer or float | limits: see below |
| `one_of` | list | the value must equal one of these items |
| `fields` | table of rules | for `table`: the rule for each key |
| `item` | rule | for `list`: the rule for every item |
| `value` | rule | for `map`: the rule for every member's value |

A rule with both `required = true` and `default` is a schema error. So is a
rule key that does not apply to the type, an unknown rule key, a `default` or
`one_of` item that fails the rule, and `min` greater than `max`.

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
| `list` | a list |
| `table` | a table whose keys are exactly those in `fields` (some may be absent) |
| `map` | a table with any keys; `value` checks each member |

`min` and `max` bound a number's value. For a string they bound its length in
Unicode scalar values, and for a list or map its number of items or members.

### Checking

A table is checked member by member:

1. A member whose key has no rule is an error.
2. A member is checked against its rule's type and limits.
3. A rule whose key is absent: if it is required, that is an error; if it has a
   default, the default is the value; otherwise the key stays absent.

Every error reports the line and column of the value or key at fault, the path
of keys and list positions that leads to it (such as `routes[1].method`), and
the rule it broke.

## 5. Reporting errors

A reader reports the line and column of the first error (both start at 1;
columns count Unicode scalar values) and a message. Messages are not part of
the format, but they should name what was expected, such as
`expected "=" or "{" after key`.

## 6. Versions

This is DCF 0.1. Until 1.0, versions may change the format; each change is
recorded in [CHANGES.md](CHANGES.md) with how to update files.
