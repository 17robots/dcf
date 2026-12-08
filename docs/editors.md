# Editors & LSP

DCF ships a built-in Language Server (`dcf lsp`) plus official syntax grammars for every major editor and code-block renderer.

## What `dcf lsp` provides

Point any editor's LSP client at `dcf lsp` (stdio) to get:

- **Explicit schema discovery & fragment pointers (1:1 with `dcf check`):** Reads one or more leading `//@schema <path>` headers (including sub-schema fragment pointers like `//@schema $dam/stack#resources` or `//@schema $desk/cluster#volumes`) or inherits `//@schema` from `extend <path>` base files.
- **Automatic reverse-`use` fragment inference:** When you open a split-out fragment `.dcf` file without its own `//@schema` header (for example `infra/edge.dcf` imported via `resources { use ./edge.dcf }` in `infra/stack.dcf`), `dcf lsp` automatically locates the importing parent file in the workspace and binds the fragment to the exact enclosing sub-schema for full live diagnostics, discriminated-union narrowing, hover docs, and autocomplete. Files can always opt out with `//@schema off` / `//@schema none` or disambiguate explicitly with `//@schema <path>#<subpath>`.
- **Multi-error live diagnostics:** Reports every schema violation via `dcf.check_all`, plus live revalidation when an imported or referenced schema changes.
- **Hover docs & composite previews:** Shows field types, defaults, bounds, formats, and `///` doc comments (including across dotted keys, tagged table unions, and `use`/`extend`-imported schemas), plus hover previews of both the referenced file and the **resolved composite** attributes when hovering on `//@schema`, `use`, `extend`, or table headers.
- **Schema & inherited-key completion:** Autocompletes schema fields, choices, booleans, tagged-union variant fields, and **inherited keys from `extend`/`use` bases** (including dotted sub-keys and freeform files with `//@schema off`/`none`, displaying each inherited attribute's current value), flagging `@deprecated` fields with LSP deprecation tags.
- **Go to definition:** Jump from keys to their schema rule, from `type` alias uses to their declaration, and across `//@schema` and both data and schema `use` file paths.
- **Quick-fix code actions:** One-click fixes to quote invalid bare words and insert missing required schema keys with valid placeholders.
- **Document symbols & formatting:** Outline view (`documentSymbol`) and lossless comment-preserving formatting (`formatting`).

## Editor setup

### DNA Editor
First-class `.dcf` and `.schema.dcf` support is **built into DNA (`0.1.0-preview.29+`)**: Tree-sitter highlighting, `dcf lsp` default registration, `:format` via `dcf fmt -`, and native `config.dcf` / `dna.dcf` / `.dcf` theme support.

### VS Code, Zed, Helix, Neovim, Sublime
Install from [`17robots/dyn-editors`](https://github.com/17robots/dyn-editors) (which bundles both Dyn and DCF support):

- **VS Code / forks:** Install `dyn-*.vsix` from `17robots/dyn-editors` Releases.
- **Zed:** Install `zed/` dev extension (bundles `tree-sitter-dcf` and `dcf lsp`).
- **Helix:** Merge `helix/languages.toml` and copy `helix/runtime/queries/dcf/`.
- **Neovim 0.11+:** Add `neovim/` to `runtimepath` (registers `.dcf` filetype, Tree-sitter queries, and `dcf lsp`).

### Standalone grammars & code-block renderers

- **Tree-sitter:** [`17robots/tree-sitter-dcf`](https://github.com/17robots/tree-sitter-dcf) (ABI 15 parser + `highlights.scm`, `folds.scm`, `indents.scm`, `locals.scm`).
- **TextMate / Shiki / Highlight.js / PrismJS / Chroma / Pygments / `bat`:** Ready-to-use grammars live in [`17robots/dyn-editors/grammars/`](https://github.com/17robots/dyn-editors/tree/main/grammars).

Install DCF syntax highlighting in **`bat` / `git-delta`** locally:

```sh
mkdir -p "$(bat --config-dir)/syntaxes"
cp path/to/dyn-editors/sublime/Dcf.sublime-syntax "$(bat --config-dir)/syntaxes/"
bat cache --build
```
