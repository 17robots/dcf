# Data Syntax

DCF is designed so the text never guesses types behind your back. Words are strings, numbers are numbers, `true`/`false` are booleans, and units like `5s` or `4MiB` are explicit typed literals.

## Comments and directives

- `// ...` starts a line comment.
- `/// ...` starts a documentation comment (used on schema fields to power hover docs, `dcf init` comments, JSON Schema `description`, and `@deprecated` annotations).
- `//@schema path.schema.dcf` at the top of a data file links it to one or more schemas for automatic `dcf check` and `dcf lsp` validation.
- `//@schema off` (or `//@schema none`) explicitly marks a file as freeform, disabling schema validation and sibling `schema.dcf` auto-discovery in `dcf check` and `dcf lsp`.

```dcf
//@schema base.schema.dcf
//@schema overrides.schema.dcf

// Regular comment
name = chirp
```

## Strings

DCF supports four clean string forms:

| Form | Example | When to use |
| --- | --- | --- |
| **Bare word** | `host = localhost`, `path = /api/v1`, `method = GET` | Simple identifiers, paths, enums, and URLs without spaces |
| **Double-quoted** | `title = "Chirp: a web app\n"` | Spaces, quotes, or escapes (`\"`, `\\`, `\n`, `\r`, `\t`, `\u{...}`) |
| **Triple-quoted** | `""" ... """` | Multi-line strings with automatic common-indent stripping |
| **Raw backtick** | ``pattern = `\d+\.\d+` `` | Literal strings with zero escape processing (e.g. regexes, Windows paths) |

Bare words cannot collide with booleans (`true`, `false`) or numbers (`42`, `3.14`), so `NO` or `on` or `0123` never silently morph into unexpected types.

## Numbers, booleans, durations and sizes

```dcf
enabled = true
retries = 3
mask = 0xff_00
bits = 0b1010_0101
ratio = 0.75

// Durations (stored as u64 nanoseconds): ns, us, ms, s, m, h, d
timeout = 250ms
session_ttl = 7d

// Byte sizes (stored as u64 bytes): B, KB, MB, GB, TB, KiB, MiB, GiB, TiB
buffer = 64KiB
max_upload = 100MB
```

Underscores (`1_000_000`, `0xff_ff`) are allowed between digits for readability.

## Tables, blocks and dotted keys

Tables map keys to values. You can write a table as a **block** (`server { ... }`), an **assignment** (`server = { ... }`), or **dotted keys** (`server.port = 8080`):

```dcf
// Block style (canonical output of `dcf fmt`)
server {
  host = 127.0.0.1
  port = 8080
}

// Equivalent dotted key
database.path = data/app.sqlite3

// Inline table inside a list
routes = [
  { method = GET, path = / }
  { method = POST, path = /login }
]
```

Commas between entries are optional when separated by newlines, and required when two entries share a line.

## Lists

Lists hold ordered values of any type (mixing newlines or commas):

```dcf
ports = [80, 443, 8080]

origins = [
  "https://app.example.com"
  "https://admin.example.com"
]
```

## Data `use` and `extend` imports

Compose disjoint `.dcf` files with **`use <path>`** (strict — duplicate keys error) or inherit and override a base file with **`extend <path>`** (overlay — local keys override base keys):

```dcf
// prod.dcf
extend base.dcf              // inherits keys AND //@schema from base.dcf
use shared/region.dcf        // strict composition (conflicts error)

// Local keys override extended keys (nested tables merge recursively)
port = 443
database.host = prod-db.internal

// Import a file directly as a table value or list item
backup_db = use shared/db.dcf
routes = [
  use routes/health.dcf
  use routes/auth.dcf
]
```

- **`use <path>` (strict):** Splices disjoint keys at root or inside `{ ... }`, or evaluates to a table value (`key = use path.dcf`, `[use path.dcf]`). Conflicting keys fail loudly.
- **`extend <path>` (overlay):** Uses the target file as a base at root or inside `{ ... }`, letting local scalar, dotted-key, and block keys override it (duplicate local keys in the same file still error). `dcf check` and `dcf lsp` also inherit `//@schema` directives from extended base files unless the child file declares its own `//@schema` or `//@schema off`.
- **Formatting & LSP:** `dcf fmt` preserves `use` and `extend` statements and keeps only your local overrides; `dcf lsp` shows a hover glimpse of imported files and their schemas and supports go-to-definition on every `use`/`extend` path.
- `use = true`, `extend = false`, and `mode = use` still work as normal keys and bare words.

## Overlay merging

Pass multiple data files to `dcf check` or `dcf json` to merge overlays left to right:

```sh
dcf check base.dcf prod.dcf --schema app.schema.dcf
dcf json base.dcf prod.dcf --schema app.schema.dcf --resolve --pretty
```

Tables merge recursively by key; scalar values and lists in later files replace earlier ones. Schema validation runs on the final merged document so base files can stay partial while production overlays fill in required secrets or hosts.
