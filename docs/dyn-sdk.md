# Dyn SDK

The pure-Dyn DCF SDK lives in [`dyn/dcf/`](https://github.com/17robots/dcf/tree/main/dyn/dcf) and builds with Dyn `0.1.0-preview.64+` with zero external C libraries. Everything allocates into the `*mem.Arena` you pass in.

## Adding DCF to a Dyn project

Declare `dcf` in your project's `dyn.dcf` manifest and run `dyn get`:

```dcf
name = "myapp"
version = "0.1.0"

dependencies {
  dcf { git = "https://github.com/17robots/dcf.git", tag = "v0.4.4" }
}
```

Or copy `dyn/dcf` directly into your project tree and `use "dcf"`.

## Decoding directly into Dyn structs (`dcf.read`)

`dcf.read` parses a document, validates it against an optional schema, applies schema defaults, and fills a Dyn struct by field name. Unknown keys or type mismatches fail cleanly with a `dcf.Problem`:

```dyn
use "dcf"
use "heap/mem"
use "std/console"
use "std/fs"

struct Database {
  host: []const u8,
  path: []const u8,
}

struct Route {
  method: []const u8,
  path: []const u8,
  timeout: dcf.Duration,
}

struct Settings {
  name: []const u8,
  port: u16,
  max_body: dcf.Size,
  database: Database,
  routes: []Route,
  env: []dcf.MapEntry<[]const u8>,
  note: *const []const u8,
}

fn main() i32 {
  arena := mem.arena_alloc(0)
  defer mem.arena_release(arena)
  problem: dcf.Problem

  text := fs.read_all(arena, "app.dcf", mem.MiB) catch err {
    console.eprintln("app.dcf: {}", err)
    return 1
  }
  rules_text := fs.read_all(arena, "app.schema.dcf", mem.MiB) catch err {
    console.eprintln("app.schema.dcf: {}", err)
    return 1
  }
  rules := dcf.schema(arena, rules_text, &problem) catch {
    console.eprintln("app.schema.dcf:{}", dcf.describe(arena, &problem))
    return 1
  }

  settings := Settings{}
  dcf.read(arena, text, rules, &settings, &problem) catch {
    console.eprintln("app.dcf:{}", dcf.describe(arena, &problem))
    return 1
  }
  console.println("{} on port {} ({} routes)", settings.name, settings.port, settings.routes.len)
  return 0
}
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

> **Note:** Schemas are optional in the Dyn SDK too — pass `nil` for `rules` in `dcf.read(arena, text, nil, &settings, &problem)` to decode directly into a struct without a `.schema.dcf` file, or use `dcf.parse` for completely freeform tree access.

## Multi-error validation, overlays and schema composition

- **Collect all errors:** `dcf.check_all(arena, doc, rules)` returns every schema violation in one pass instead of stopping at the first error.
- **Merge overlays:** `dcf.merge(arena, base_doc, overlay_doc)` recursively merges tables left to right.
- **Data `use` imports (0.4.4+):**
  - `dcf.parse_with_loader(arena, source, base_path, &loader, &problem)` parses data files resolving `use <path>` overlay and value imports via your callback.
  - `dcf.read_with_loader(arena, source, base_path, &loader, rules, &settings, &problem)` parses with data imports, validates against an optional schema, and decodes directly into your struct.
- **Schema `use` imports & merging (0.4.2+):**
  - `dcf.schema_with_loader(arena, source, base_path, &loader, &problem)` resolves `use <path>` directives via your callback (filesystem or in-memory).
  - `dcf.merge_schemas(arena, base, extra, &problem)` merges schemas in order, rejecting conflicting keys or aliases.
- **Direct tree inspection:** Use `dcf.parse`, `dcf.resolve`, `dcf.get`, and `dcf.at` whenever you want dynamic tree access without defining a struct.
