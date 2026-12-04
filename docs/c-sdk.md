# C99 SDK

The entire C implementation of DCF lives in **one self-contained C99 header**: [`c/dcf.h`](https://github.com/17robots/dcf/blob/main/c/dcf.h) (MIT licensed, zero dependencies beyond the C99 standard library and `-lm`). It passes the exact same 270+ conformance suite and 3,000-case differential fuzz tests as the Dyn implementation.

## Drop-in installation

Copy `c/dcf.h` into your project. Define `DCF_IMPLEMENTATION` in **one** `.c` translation unit before including it:

```c
#define DCF_IMPLEMENTATION
#include "dcf.h"
#include <stdio.h>

int main(void) {
  const char *schema_text =
    "name: string min 1\n"
    "port: u16 = 8080 min 1\n"
    "timeout: duration = 5s\n";

  const char *config_text =
    "name = chirp\n"
    "port = 9000\n";

  dcf_problem problem;
  dcf_schema *schema = NULL;
  dcf_document *doc = NULL;

  if (dcf_schema_parse(schema_text, strlen(schema_text), &schema, &problem) != DCF_OK) {
    fprintf(stderr, "schema:%u:%u: %s: %s\n",
            problem.line, problem.column, problem.path, problem.message);
    return 1;
  }

  if (dcf_parse(config_text, strlen(config_text), &doc, &problem) != DCF_OK ||
      dcf_resolve(doc, schema, &problem) != DCF_OK) {
    fprintf(stderr, "config:%u:%u: %s: %s\n",
            problem.line, problem.column, problem.path, problem.message);
    dcf_free(doc);
    dcf_schema_free(schema);
    return 1;
  }

  const dcf_value *root = dcf_root(doc);
  printf("name=%s port=%llu timeout_ns=%llu\n",
         dcf_string(dcf_get(root, "name"), NULL),
         (unsigned long long)dcf_uint64(dcf_get(root, "port")),
         (unsigned long long)dcf_duration_ns(dcf_get(root, "timeout")));

  dcf_free(doc);
  dcf_schema_free(schema);
  return 0;
}
```

Compile with any C99 compiler:

```sh
cc -std=c99 -Wall -Wextra -Wpedantic -O2 main.c -lm -o app
```

## Core C API functions

| Function | Purpose |
| --- | --- |
| `dcf_parse(text, len, &doc, &problem)` | Parse a standalone DCF data document |
| `dcf_parse_with_loader(text, len, base_path, loader, ctx, &doc, &problem)` | Parse a data document resolving `use <path>` imports (0.4.4+) |
| `dcf_schema_parse(text, len, &schema, &problem)` | Parse a standalone `.schema.dcf` document |
| `dcf_schema_parse_with_loader(text, len, base_path, loader, ctx, &schema, &problem)` | Parse a schema resolving `use <path>` imports (0.4.2+) |
| `dcf_schema_merge(base, extra, &merged, &problem)` | Merge two schemas with conflict checking (0.4.2+) |
| `dcf_merge(base, overlay)` | Merge overlay data table onto base in place |
| `dcf_resolve(doc, schema, &problem)` | Validate against schema and materialize default values |
| `dcf_check_all(root, schema, on_problem, ctx)` | Collect every schema violation in one pass |
| `dcf_get(table, key)` / `dcf_at(list, idx)` | Traverse tables and lists |
| `dcf_string` / `dcf_bool` / `dcf_int64` / `dcf_uint64` / `dcf_float64` / `dcf_duration_ns` / `dcf_size_bytes` | Typed value accessors |
| `dcf_free(doc)` / `dcf_schema_free(schema)` | Free all memory owned by a document or schema |

## Memory and safety

`c/dcf.h` is continuously verified with `-Wall -Wextra -Wpedantic -Werror` and AddressSanitizer + UndefinedBehaviorSanitizer (`-fsanitize=address,undefined`). All string format validators (`url`, `email`, `ip`, `host`, `hostport`, `semver`, `date`, `rfc3339`, `uuid`) run in strict linear time with no regex engine or backtracking.
