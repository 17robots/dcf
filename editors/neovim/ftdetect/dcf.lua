vim.filetype.add({
  extension = {
    dcf = "dcf",
  },
  pattern = {
    [".*%.schema%.dcf"] = "dcf",
  },
})
