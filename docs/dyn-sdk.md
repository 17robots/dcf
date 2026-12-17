# Dyn SDK

The pure-Dyn DCF SDK lives in [`dyn/dcf/`](https://github.com/17robots/dcf/tree/main/dyn/dcf) and builds with Dyn `0.1.0-preview.79+` with zero external C libraries. Everything allocates into the active `region` (`in region`), and the SDK uses only `core/` and `heap/` (no `std/fs` dependency), so you read files however your application prefers.

## Adding DCF to a Dyn project

Declare `dcf` in your project's `dyn.dcf` manifest and run `dyn get`:

```dcf
dependencies {
  dcf { git = "https://github.com/17robots/dcf", rev = v0.5.2, dir = dyn/dcf }
}
```

Then import it with `use "deps/dcf"` (or copy `dyn/dcf` directly into your project tree and `use "dcf"`).

## Parsing directly into Dyn structs (`dcf.parse<T>`)

Start struct-first with zero schema boilerplate. `dcf.parse<T>` parses DCF text, preserves your struct's field defaults for absent keys, and returns `T!dcf.Error` carrying the exact `dcf.Problem` payload on failure:

```dyn
use "deps/dcf"
use "heap/mem"
use "std/console"
use "std/fs"

enum Mode { dev, staging, prod }

struct Database {
  host: []const u8 = "localhost",
  port: u16 = 5432,
}

struct Settings {
  name: []const u8,
  port: u16 = 8080,
  mode: Mode = Mode.dev,
  timeout: dcf.Duration,
  max_body: dcf.Size,
  database: Database,
  tags: [][]const u8,
  env: []dcf.MapEntry<[]const u8>,
  note: *const []const u8,
  extra: *const dcf.Value,
}

fn main() i32 {
  arena := mem.arena_alloc(0)
  defer mem.arena_release(arena)

  text := fs.read_all(arena, "app.dcf", mem.MiB) catch err {
    console.eprintln("app.dcf: {}", err)
    return 1
  }

  settings := dcf.parse<Settings>(arena, text) catch err {
    console.eprintln("app.dcf:{}", dcf.format_error(arena, err))
    return 1
  }

  console.println("{} on port {} (db {}:{})", settings.name, settings.port, settings.database.host, settings.database.port)
  return 0
}
```

### Validating against a `.schema.dcf` at runtime

Pair your struct with a schema whenever you want bounds (`min`/`max`), string formats (`url`, `email`, `semver`, ...), schema defaults, or test-time validation:

```dyn
rules_text := try fs.read_all(arena, "app.schema.dcf", mem.MiB)
rules := try dcf.parse_schema(arena, rules_text)
settings := try dcf.parse_with_schema<Settings>(arena, text, rules)
```

For layered overlays, parse raw trees with `dcf.parse_value`, merge them, and decode:

```dyn
base := try dcf.parse_value(arena, base_text)
over := try dcf.parse_value(arena, prod_text)
settings := try dcf.decode_value<Settings>(arena, dcf.merge(arena, base, over), rules)
```

### Supported struct field types

| DCF type | Dyn struct field type |
| --- | --- |
| `string` | `[]const u8` |
| `bool` | `bool` |
| `int` / sized ints | `i8`..`i64`, `isize`, `u8`..`u64`, `usize` |
| `float` | `f32`, `f64` (with `f32` overflow/width guards) |
| `duration` | `dcf.Duration` (`.ns: u64`) |
| `size` | `dcf.Size` (`.bytes: u64`) |
| Choice (`a \| b`) | `[]const u8` or unit `enum` matching variant names |
| Table / List / Map | Nested `struct`, `[]T` / `[N]T`, `[]dcf.MapEntry<T>` |
| `any` (freeform subtree) | `*const dcf.Value` (inspect dynamically with `dcf.get` / `dcf.at`) |
| Optional (`?`) | `*T` or `*const T` (`nil` when absent) |

## Bidirectional Schema ↔ Types

Choose whichever direction fits your workflow — either can come first:

- **Struct-first → Schema (`dcf.schema_of<T>`):** Emit a valid `.schema.dcf` directly from any Dyn struct via `#typeof(T)` so you can immediately wire up `dcf lsp`, `dcf init`, or add `min`/`max`/`format` constraints:
  ```dyn
  schema_text := try dcf.schema_of<Settings>(arena)
  ```
- **Schema-first → Dyn code (`dcf gen dyn`):** Generate typed Dyn structs, choice enums, tagged union payload enums, `///` doc comments, and an embedded-schema `parse_<root>(arena, text)` loader directly from a `.schema.dcf` (including resolved `use` / `extend` imports):
  ```sh
  dcf gen dyn app.schema.dcf -o config_gen.dyn --root Config
  ```

## Encoding & formatting DCF

Write Dyn structs or `Value` trees back out as canonical DCF text:

```dyn
text := try dcf.encode<Settings>(arena, settings)   // omits nil optional pointers
formatted := dcf.format_value(arena, tree)          // formats a *const dcf.Value tree
```

## Multi-error validation, overlays, and loaders

- **Payload errors:** `dcf.Error` has variants `Syntax(Problem)`, `Schema(Problem)`, and `Data(Problem)`. Use `dcf.format_error(arena, err)` or `dcf.error_problem(err)`.
- **Collect all errors:** `dcf.check_all(arena, doc, rules)` returns every schema violation in one pass.
- **Merge overlays:** `dcf.merge(arena, base_doc, overlay_doc)` recursively merges tables left to right.
- **`use` / `extend` loaders:**
  - `dcf.parse_with_loader<T>(arena, source, base_path, &loader, rules)` (or `dcf.parse_value_with_loader`) resolves data `use` / `extend` imports via your callback.
  - `dcf.parse_schema_with_loader(arena, source, base_path, &loader)` resolves schema `use` / `extend` imports.
  - `dcf.merge_schemas(arena, base, extra, &problem)` merges two schemas, rejecting conflicting keys or aliases.
- **Direct tree inspection:** Use `dcf.parse_value`, `dcf.resolve`, `dcf.get`, and `dcf.at` whenever you want dynamic tree access without defining a struct.
