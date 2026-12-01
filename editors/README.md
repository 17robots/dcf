# Editor Integration for DCF 0.3

DCF ships with a built-in Language Server (`dcf lsp`), a canonical formatter (`dcf fmt`), and syntax grammars in this directory.

## Built-in LSP (`dcf lsp`)

Features:
- Real-time syntax and schema diagnostics (auto-discovers `//@schema <path>`, sibling `<name>.schema.dcf`, or sibling `schema.dcf`)
- Hover documentation (`///` comments, types, defaults, `min`/`max`, choices)
- Autocomplete for table keys, schema types, `type` aliases, and choice values
- Go-to-definition for `type` aliases in `.schema.dcf`
- Document formatting (`dcf fmt`)
- Quick-fix code actions for unquoted strings (`https://...`, `127.0.0.1:8080`)

### Neovim (`nvim-lspconfig` / built-in `vim.lsp.config`)

```lua
vim.lsp.config("dcf", {
  cmd = { "dcf", "lsp" },
  filetypes = { "dcf" },
  root_markers = { ".git" },
})
vim.lsp.enable("dcf")
```

### Zed (`settings.json`)

```json
{
  "lsp": {
    "dcf": {
      "binary": { "path": "dcf", "arguments": ["lsp"] }
    }
  }
}
```

### VS Code

Use [textmate/dcf.tmLanguage.json](textmate/dcf.tmLanguage.json) for syntax highlighting and point a generic LSP client (or your DCF extension) at `dcf lsp`.

### Tree-sitter (Neovim / Zed / Helix)

Grammar and highlight queries live in [tree-sitter-dcf/](tree-sitter-dcf/).
