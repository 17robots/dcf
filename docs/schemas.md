# Schemas & Composition

A `.schema.dcf` file is **optional** — plain `.dcf` files work freeform out of the box. When you add a schema, it describes every allowed key, its type, whether it is optional (`?`), its default value, its bounds or string format, and its documentation. Unknown keys are rejected by default, catching typos immediately.

## Primitive types, defaults and optionals

```dcf
/// Required string with length bounds.
name: string min 1 max 64

/// Optional field (marked with ?).
description?: string

/// Default value applied by --resolve / dcf.read / dcf_resolve.
workers: u16 = 4 min 1 max 128
timeout: duration = 5s min 100ms max 1m
cache_size: size = 64MiB max 4GiB
debug: bool = false
```

Available scalar types: `string`, `bool`, `int`, `i8`, `i16`, `i32`, `i64`, `isize`, `u8`, `u16`, `u32`, `u64`, `usize`, `float`, `f32`, `f64`, `duration`, and `size`, plus `any` for freeform values.

## Freeform subtrees with `any`

Use `any` when most of a file should be strictly validated, while specific fields hold arbitrary freeform DCF data (scalars, heterogeneous lists, or nested tables with any keys):

```dcf
name: string min 1
extra?: any
metadata: any = {}
items?: [any]
plugins?: map { any }
```

`any` accepts every valid DCF value and rejects `min`/`max`/`format` limits. In `dcf json-schema`, `any` exports as `{}`.

## Choices and `type` aliases

Use `|` for closed sets of string or integer choices, and `type Name = ...` to share reusable rules:

```dcf
type Port = u16 min 1 max 65535
type LogLevel = debug | info | warn | error

port: Port = 8080
log_level: LogLevel = info
```

## Built-in string formats

DCF 0.4 includes **11 zero-dependency linear-time string format validators** (identical in both C99 and Dyn, and exported to JSON Schema `format`):

| Format | Accepts |
| --- | --- |
| `url` | `http://` or `https://` URL with valid host |
| `email` | Standard `local@domain` email address |
| `ip` / `ipv4` / `ipv6` | IPv4, IPv6, or either |
| `host` | Valid hostname or IP literal |
| `hostport` | `host:port` (including `[ipv6]:port`) with valid port `1..65535` |
| `semver` | Semantic version (`1.2.3`, optional prerelease/build metadata) |
| `date` | ISO 8601 calendar date (`YYYY-MM-DD`, leap-year checked) |
| `rfc3339` | RFC 3339 timestamp (`2026-01-15T12:30:00Z`) |
| `uuid` | Canonical 36-character UUID |

```dcf
endpoint: string format url
listen: string format hostport = "127.0.0.1:8080"
version: string format semver
```

## Maps and constrained map keys

Open key-value maps use `map { VALUE_TYPE }`, and you can constrain map keys directly with `map (KEY_RULE) { VALUE_TYPE }`:

```dcf
// Plain string-keyed map
env?: map { string }

// Map whose keys must be valid hostnames of length 1..64
upstreams: map (string min 1 max 64 format host) {
  port: u16 min 1
  tls: bool = true
}
```

## Tagged table unions

Model polymorphic configuration variants using `|` between tables (or `type` table aliases) that share a discriminating choice field:

```dcf
type LocalStorage = {
  kind: local
  path: string min 1
}

type S3Storage = {
  kind: s3
  bucket: string min 1
  region: string = us-east-1
}

storage: LocalStorage | S3Storage
```

DCF automatically validates the matching variant based on `kind`, powers variant-aware `dcf lsp` completion, and exports a JSON Schema `oneOf`.

## Schema `use` and `extend` imports

Split schemas across files with **`use <path>`** (strict composition — key/alias conflicts are hard errors) or inherit and override a base schema with **`extend <path>`** (at root or inside any `{ ... }` table block):

```dcf
// common.schema.dcf
type Port = u16 min 1 max 65535
```

```dcf
// db.schema.dcf
use common.schema.dcf

host: string format host = localhost
port: Port = 5432
```

```dcf
// app.schema.dcf
// 1. Strict composition (conflicts error):
use common.schema.dcf

// 2. Extend a base schema and override defaults or add fields inside a block:
database: {
  extend db.schema.dcf
  port: Port = 5433
  pool_size: u16 = 16
  tls?: use tls.schema.dcf
}

// 3. Or use an imported schema directly as a field type / union:
// backup_db: use db.schema.dcf
// storage: use local.schema.dcf | use s3.schema.dcf
```

`use` and `extend` follow the exact same rules in both `.dcf` data files and `.schema.dcf` schema files: `use` is strict composition, and `extend` is explicit inheritance/override.

## Multiple `//@schema` merging (DCF 0.4.2+)

A data file can reference multiple schemas in its leading headers (or via repeated `--schema` flags on the CLI):

```dcf
//@schema base.schema.dcf
//@schema metrics.schema.dcf

name = api
metrics_port = 9090
```

Schemas merge in order; duplicate keys or conflicting type aliases fail loudly so composition stays unambiguous.

## Deprecation annotations

Annotate any schema field with `/// @deprecated <reason>` to emit LSP `Deprecated` diagnostic hints and strike-through completions without breaking existing configs:

```dcf
/// @deprecated Use listen_addr instead.
host?: string
listen_addr?: string format hostport
```
