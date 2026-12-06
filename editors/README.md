# First-Class Editor & IDE Extensions for DCF

DCF ships with a built-in Language Server (`dcf lsp`), canonical formatter (`dcf fmt`), TextMate grammar, Tree-sitter grammar, and drop-in editor packages for **VS Code / Cursor / Windsurf**, **Neovim**, **Helix**, and **Zed**.

## Features (`dcf lsp`)
- Real-time syntax and schema diagnostics (`//@schema $desk/cluster`, `$dam/stack`, `$draw/recipe`, or relative paths)
- Hover documentation (`///` docstrings, types, defaults, constraints, choices)
- Autocomplete for table keys, schema types, `type` aliases, and enum choices
- Go-to-definition for `type` aliases in `.schema.dcf`
- Canonical formatting (`dcf fmt`)
- Quick-fix code actions for unquoted strings (`https://...`, `127.0.0.1:8080`)

## VS Code / Cursor / Windsurf

Zero-dependency extension (no `npm install` needed) in [`vscode/`](vscode/):

```bash
./editors/vscode/install.sh
```

Reload your window and open any `.dcf` file — syntax highlighting and `dcf lsp` activate automatically.

## Neovim

Drop-in plugin in [`neovim/`](neovim/):

```lua
-- lazy.nvim
{
  dir = "/path/to/dcf/editors/neovim",
  config = function()
    require("dcf").setup({ format_on_save = true })
  end,
}
```

## Helix

Merge [`helix/languages.toml`](helix/languages.toml) into `~/.config/helix/languages.toml` and run `hx --grammar fetch && hx --grammar build`.

## Zed

Install [`zed/`](zed/) as a Dev Extension in Zed (`zed: install dev extension` -> select `editors/zed/`), or add `dcf lsp` directly in `settings.json`:

```json
{
  "lsp": {
    "dcf": {
      "binary": { "path": "dcf", "arguments": ["lsp"] }
    }
  }
}
```
