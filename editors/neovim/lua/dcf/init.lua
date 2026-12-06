-- Official Neovim plugin for DCF (Dyn Configuration Format) & `dcf lsp`.
-- Usage with lazy.nvim:
--   { dir = "/path/to/dcf/editors/neovim", config = function() require("dcf").setup() end }

local M = {}

function M.setup(opts)
  opts = opts or {}
  local cmd = opts.cmd or { "dcf", "lsp" }
  local format_on_save = opts.format_on_save ~= false

  vim.filetype.add({
    extension = { dcf = "dcf" },
    pattern = { [".*%.schema%.dcf"] = "dcf" },
  })

  if vim.lsp and vim.lsp.config then
    vim.lsp.config("dcf", {
      cmd = cmd,
      filetypes = { "dcf" },
      root_markers = { ".git", "cluster.dcf", "infra.dcf" },
    })
    vim.lsp.enable("dcf")
  else
    vim.api.nvim_create_autocmd("FileType", {
      pattern = "dcf",
      callback = function(ev)
        vim.lsp.start({
          name = "dcf",
          cmd = cmd,
          root_dir = vim.fs.dirname(vim.fs.find({ ".git" }, { upward = true })[1]) or vim.fn.getcwd(),
        })
      end,
    })
  end

  if format_on_save then
    vim.api.nvim_create_autocmd("BufWritePre", {
      pattern = "*.dcf",
      callback = function(ev)
        vim.lsp.buf.format({ bufnr = ev.buf, async = false })
      end,
    })
  end
end

return M
