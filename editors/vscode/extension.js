// Zero-dependency VS Code / Cursor / Windsurf Language Client for `dcf lsp`.
// Speaks standard LSP JSON-RPC 2.0 (Content-Length framed) directly over stdio to `dcf lsp`.

"use strict";

const vscode = require("vscode");
const { spawn } = require("child_process");

class DcfLspClient {
  constructor(output, diagnostics) {
    this.output = output;
    this.diagnostics = diagnostics;
    this.proc = null;
    this.nextId = 1;
    this.pending = new Map();
    this.buffer = Buffer.alloc(0);
    this.initialized = false;
  }

  start() {
    const cfg = vscode.workspace.getConfiguration("dcf");
    if (!cfg.get("enableLsp", true)) {
      return;
    }
    const bin = cfg.get("executablePath", "dcf") || "dcf";
    this.output.appendLine(`[dcf] starting: ${bin} lsp`);
    const reportSpawnError = (err) => {
      this.output.appendLine(`[dcf] spawn failed: ${err.message}`);
      this.initialized = false;
      this.proc = null;
      for (const [, p] of this.pending) {
        p.reject(err);
      }
      this.pending.clear();
      if (err && err.code === "ENOENT") {
        vscode.window
          .showErrorMessage(
            `DCF language server failed to start: '${bin}' was not found on PATH. Install dcf or configure 'dcf.executablePath' in settings.`,
            "Open Settings"
          )
          .then((choice) => {
            if (choice === "Open Settings") {
              vscode.commands.executeCommand("workbench.action.openSettings", "dcf.executablePath");
            }
          });
      } else {
        vscode.window.showErrorMessage(`DCF language server failed to start: ${err.message}`);
      }
    };
    const proc = (() => {
      try {
        return spawn(bin, ["lsp"], { stdio: ["pipe", "pipe", "pipe"] });
      } catch (err) {
        reportSpawnError(err);
        return null;
      }
    })();
    if (!proc) return;
    this.proc = proc;
    this.buffer = Buffer.alloc(0);

    const isCurrent = () => this.proc === proc;

    proc.on("error", (err) => {
      if (!isCurrent()) return;
      reportSpawnError(err);
    });
    proc.stdin.on("error", (err) => {
      this.output.appendLine(`[dcf] stdin error: ${err.message}`);
    });
    proc.stdout.on("data", (chunk) => {
      if (!isCurrent()) return;
      this._onData(chunk);
    });
    proc.stderr.on("data", (chunk) => this.output.append(chunk.toString("utf8")));
    proc.on("exit", (code, signal) => {
      this.output.appendLine(`[dcf] server exited (code=${code}, signal=${signal})`);
      if (!isCurrent()) return;
      this.initialized = false;
      this.proc = null;
      this.buffer = Buffer.alloc(0);
      for (const [, p] of this.pending) {
        p.reject(new Error("dcf lsp exited"));
      }
      this.pending.clear();
    });

    const folders = vscode.workspace.workspaceFolders || [];
    const rootUri = folders.length > 0 ? folders[0].uri.toString() : null;
    const workspaceFolders =
      folders.length > 0 ? folders.map((f) => ({ uri: f.uri.toString(), name: f.name })) : null;
    this.request("initialize", {
      processId: process.pid,
      rootUri,
      workspaceFolders,
      capabilities: {
        textDocument: {
          completion: { completionItem: { snippetSupport: false } },
          hover: { contentFormat: ["markdown", "plaintext"] },
          publishDiagnostics: { tagSupport: { valueSet: [1, 2] } },
          formatting: {},
          definition: {},
          references: {},
          rename: {},
          documentSymbol: { hierarchicalDocumentSymbolSupport: true },
          codeAction: {},
          inlayHint: {},
        },
      },
    })
      .then(() => {
        if (!isCurrent()) return;
        this.initialized = true;
        this.notify("initialized", {});
        for (const doc of vscode.workspace.textDocuments) {
          if (isFileDcfDoc(doc)) {
            this.didOpen(doc);
          }
        }
      })
      .catch((err) => {
        this.output.appendLine(`[dcf] initialize error: ${err.message}`);
      });
  }

  stop() {
    const proc = this.proc;
    this.proc = null;
    this.initialized = false;
    this.buffer = Buffer.alloc(0);
    for (const [, p] of this.pending) {
      p.reject(new Error("dcf lsp stopped"));
    }
    this.pending.clear();
    if (!proc) return;
    try {
      if (proc.stdin && proc.stdin.writable) {
        const body = Buffer.from(JSON.stringify({ jsonrpc: "2.0", method: "exit", params: null }), "utf8");
        const header = Buffer.from(`Content-Length: ${body.length}\r\n\r\n`, "ascii");
        proc.stdin.write(Buffer.concat([header, body]));
      }
      proc.kill();
    } catch (_) {}
  }

  _send(msg) {
    if (!this.proc || !this.proc.stdin.writable) return;
    const body = Buffer.from(JSON.stringify(msg), "utf8");
    const header = Buffer.from(`Content-Length: ${body.length}\r\n\r\n`, "ascii");
    this.proc.stdin.write(Buffer.concat([header, body]));
  }

  request(method, params) {
    return new Promise((resolve, reject) => {
      if (!this.proc) {
        reject(new Error("dcf lsp not running"));
        return;
      }
      const id = this.nextId++;
      this.pending.set(id, { resolve, reject });
      this._send({ jsonrpc: "2.0", id, method, params });
    });
  }

  notify(method, params) {
    if (!this.proc) return;
    this._send({ jsonrpc: "2.0", method, params });
  }

  didOpen(doc) {
    if (!this.initialized || !isFileDcfDoc(doc)) return;
    this.notify("textDocument/didOpen", {
      textDocument: {
        uri: doc.uri.toString(),
        languageId: "dcf",
        version: doc.version,
        text: doc.getText(),
      },
    });
  }

  didChange(doc) {
    if (!this.initialized || !isFileDcfDoc(doc)) return;
    this.notify("textDocument/didChange", {
      textDocument: { uri: doc.uri.toString(), version: doc.version },
      contentChanges: [{ text: doc.getText() }],
    });
  }

  didClose(doc) {
    if (!isFileDcfDoc(doc)) return;
    this.diagnostics.delete(doc.uri);
    if (!this.initialized) return;
    this.notify("textDocument/didClose", {
      textDocument: { uri: doc.uri.toString() },
    });
  }

  _onData(chunk) {
    this.buffer = Buffer.concat([this.buffer, chunk]);
    while (true) {
      const sep = this.buffer.indexOf("\r\n\r\n");
      if (sep === -1) break;
      const hdr = this.buffer.slice(0, sep).toString("ascii");
      const m = /Content-Length:\s*(\d+)/i.exec(hdr);
      if (!m) {
        this.buffer = this.buffer.slice(sep + 4);
        continue;
      }
      const len = parseInt(m[1], 10);
      if (this.buffer.length < sep + 4 + len) break;
      const body = this.buffer.slice(sep + 4, sep + 4 + len).toString("utf8");
      this.buffer = this.buffer.slice(sep + 4 + len);
      try {
        this._handleMessage(JSON.parse(body));
      } catch (err) {
        this.output.appendLine(`[dcf] invalid JSON-RPC message: ${err.message}`);
      }
    }
  }

  _handleMessage(msg) {
    if (msg.id !== undefined && this.pending.has(msg.id)) {
      const p = this.pending.get(msg.id);
      this.pending.delete(msg.id);
      if (msg.error) p.reject(new Error(msg.error.message || "LSP error"));
      else p.resolve(msg.result);
      return;
    }
    if (msg.method === "textDocument/publishDiagnostics" && msg.params) {
      const uri = vscode.Uri.parse(msg.params.uri);
      const diags = (msg.params.diagnostics || []).map((d) => {
        const range = new vscode.Range(
          d.range.start.line,
          d.range.start.character,
          d.range.end.line,
          d.range.end.character
        );
        const sevMap = {
          1: vscode.DiagnosticSeverity.Error,
          2: vscode.DiagnosticSeverity.Warning,
          3: vscode.DiagnosticSeverity.Information,
          4: vscode.DiagnosticSeverity.Hint,
        };
        const diag = new vscode.Diagnostic(range, d.message, sevMap[d.severity] ?? vscode.DiagnosticSeverity.Error);
        diag.source = d.source || "dcf";
        if (Array.isArray(d.tags) && d.tags.length > 0) {
          const tagMap = {
            1: vscode.DiagnosticTag.Unnecessary,
            2: vscode.DiagnosticTag.Deprecated,
          };
          const mapped = d.tags.map((t) => tagMap[t]).filter((t) => t !== undefined);
          if (mapped.length > 0) diag.tags = mapped;
        }
        return diag;
      });
      this.diagnostics.set(uri, diags);
    }
  }
}

function isFileDcfDoc(doc) {
  if (!doc || doc.languageId !== "dcf" || !doc.uri) return false;
  if (typeof doc.uri.scheme === "string") return doc.uri.scheme === "file";
  return typeof doc.uri.toString === "function" && doc.uri.toString().startsWith("file:");
}

function toRange(r) {
  return new vscode.Range(r.start.line, r.start.character, r.end.line, r.end.character);
}

function toLspRange(r) {
  return {
    start: { line: r.start.line, character: r.start.character },
    end: { line: r.end.line, character: r.end.character },
  };
}

function toWorkspaceEdit(edit) {
  if (!edit || !edit.changes) return null;
  const we = new vscode.WorkspaceEdit();
  for (const [u, list] of Object.entries(edit.changes)) {
    const uri = vscode.Uri.parse(u);
    for (const te of list) {
      we.replace(uri, toRange(te.range), te.newText);
    }
  }
  return we;
}

function toDocumentSymbol(s) {
  const kind = Math.max(0, (s.kind || 1) - 1);
  const name = typeof s.name === "string" && s.name.length > 0 ? s.name : "(anonymous)";
  const ds = new vscode.DocumentSymbol(
    name,
    s.detail || "",
    kind,
    toRange(s.range),
    toRange(s.selectionRange || s.range)
  );
  if (Array.isArray(s.children) && s.children.length > 0) {
    ds.children = s.children.map(toDocumentSymbol);
  }
  return ds;
}

function serializeDiagnostics(diags) {
  const sevToLsp = {
    [vscode.DiagnosticSeverity.Error]: 1,
    [vscode.DiagnosticSeverity.Warning]: 2,
    [vscode.DiagnosticSeverity.Information]: 3,
    [vscode.DiagnosticSeverity.Hint]: 4,
  };
  return (diags || []).map((d) => ({
    range: toLspRange(d.range),
    severity: sevToLsp[d.severity] ?? 1,
    source: d.source || "dcf",
    message: d.message,
  }));
}

function activate(context) {
  const output = vscode.window.createOutputChannel("DCF Language Server");
  const diagnostics = vscode.languages.createDiagnosticCollection("dcf");
  const client = new DcfLspClient(output, diagnostics);
  client.start();

  const selector = { language: "dcf", scheme: "file" };

  context.subscriptions.push(
    output,
    diagnostics,
    { dispose: () => client.stop() },
    vscode.commands.registerCommand("dcf.restartServer", () => {
      client.stop();
      client.start();
      vscode.window.showInformationMessage("DCF language server restarted.");
    }),
    vscode.workspace.onDidOpenTextDocument((doc) => client.didOpen(doc)),
    vscode.workspace.onDidChangeTextDocument((ev) => client.didChange(ev.document)),
    vscode.workspace.onDidCloseTextDocument((doc) => client.didClose(doc)),
    vscode.languages.registerCompletionItemProvider(
      selector,
      {
        async provideCompletionItems(doc, pos) {
          if (!client.initialized) return [];
          try {
            const res = await client.request("textDocument/completion", {
              textDocument: { uri: doc.uri.toString() },
              position: { line: pos.line, character: pos.character },
            });
            const items = Array.isArray(res) ? res : (res && res.items) || [];
            return items.map((it) => {
              const ci = new vscode.CompletionItem(it.label, it.kind ? it.kind - 1 : vscode.CompletionItemKind.Property);
              if (it.detail) ci.detail = it.detail;
              if (it.documentation) {
                ci.documentation = typeof it.documentation === "string" ? it.documentation : new vscode.MarkdownString(it.documentation.value || "");
              }
              if (it.insertText) ci.insertText = it.insertText;
              return ci;
            });
          } catch (_) {
            return [];
          }
        },
      },
      "=",
      " ",
      ":",
      ".",
      "$",
      "/",
      "@",
      "|",
      "[",
      '"'
    ),
    vscode.languages.registerHoverProvider(selector, {
      async provideHover(doc, pos) {
        if (!client.initialized) return null;
        try {
          const res = await client.request("textDocument/hover", {
            textDocument: { uri: doc.uri.toString() },
            position: { line: pos.line, character: pos.character },
          });
          if (!res || !res.contents) return null;
          const text = typeof res.contents === "string" ? res.contents : res.contents.value || "";
          return new vscode.Hover(new vscode.MarkdownString(text));
        } catch (_) {
          return null;
        }
      },
    }),
    vscode.languages.registerDefinitionProvider(selector, {
      async provideDefinition(doc, pos) {
        if (!client.initialized) return null;
        try {
          const res = await client.request("textDocument/definition", {
            textDocument: { uri: doc.uri.toString() },
            position: { line: pos.line, character: pos.character },
          });
          if (!res) return null;
          const locs = Array.isArray(res) ? res : [res];
          return locs.map((l) => new vscode.Location(vscode.Uri.parse(l.uri), toRange(l.range)));
        } catch (_) {
          return null;
        }
      },
    }),
    vscode.languages.registerDocumentFormattingEditProvider(selector, {
      async provideDocumentFormattingEdits(doc) {
        if (!client.initialized) return [];
        try {
          const edits = await client.request("textDocument/formatting", {
            textDocument: { uri: doc.uri.toString() },
            options: { tabSize: 2, insertSpaces: true },
          });
          return (edits || []).map((e) => vscode.TextEdit.replace(toRange(e.range), e.newText));
        } catch (_) {
          return [];
        }
      },
    }),
    vscode.languages.registerCodeActionsProvider(selector, {
      async provideCodeActions(doc, range, ctx) {
        if (!client.initialized) return [];
        try {
          const actions = await client.request("textDocument/codeAction", {
            textDocument: { uri: doc.uri.toString() },
            range: toLspRange(range),
            context: { diagnostics: serializeDiagnostics(ctx && ctx.diagnostics) },
          });
          return (actions || []).map((a) => {
            const ca = new vscode.CodeAction(a.title, vscode.CodeActionKind.QuickFix);
            const we = toWorkspaceEdit(a.edit);
            if (we) ca.edit = we;
            return ca;
          });
        } catch (_) {
          return [];
        }
      },
    }),
    vscode.languages.registerReferenceProvider(selector, {
      async provideReferences(doc, pos, ctx) {
        if (!client.initialized) return [];
        try {
          const res = await client.request("textDocument/references", {
            textDocument: { uri: doc.uri.toString() },
            position: { line: pos.line, character: pos.character },
            context: { includeDeclaration: !!(ctx && ctx.includeDeclaration) },
          });
          if (!Array.isArray(res)) return [];
          return res.map((l) => new vscode.Location(vscode.Uri.parse(l.uri), toRange(l.range)));
        } catch (_) {
          return [];
        }
      },
    }),
    vscode.languages.registerRenameProvider(selector, {
      async provideRenameEdits(doc, pos, newName) {
        if (!client.initialized) return null;
        try {
          const res = await client.request("textDocument/rename", {
            textDocument: { uri: doc.uri.toString() },
            position: { line: pos.line, character: pos.character },
            newName,
          });
          return toWorkspaceEdit(res);
        } catch (_) {
          return null;
        }
      },
    }),
    vscode.languages.registerDocumentSymbolProvider(selector, {
      async provideDocumentSymbols(doc) {
        if (!client.initialized) return [];
        try {
          const res = await client.request("textDocument/documentSymbol", {
            textDocument: { uri: doc.uri.toString() },
          });
          if (!Array.isArray(res)) return [];
          return res.map(toDocumentSymbol);
        } catch (_) {
          return [];
        }
      },
    }),
    vscode.languages.registerInlayHintsProvider(selector, {
      async provideInlayHints(doc, range) {
        if (!client.initialized) return [];
        try {
          const res = await client.request("textDocument/inlayHint", {
            textDocument: { uri: doc.uri.toString() },
            range: toLspRange(range),
          });
          if (!Array.isArray(res)) return [];
          return res.map((h) => {
            const pos = new vscode.Position(h.position.line, h.position.character);
            let label;
            if (typeof h.label === "string") {
              label = h.label;
            } else if (Array.isArray(h.label)) {
              label = h.label.map((part) => {
                const lp = new vscode.InlayHintLabelPart(String(part && part.value !== undefined ? part.value : ""));
                if (part && part.tooltip) {
                  lp.tooltip =
                    typeof part.tooltip === "string"
                      ? part.tooltip
                      : new vscode.MarkdownString(part.tooltip.value || "");
                }
                if (part && part.location && part.location.uri && part.location.range) {
                  lp.location = new vscode.Location(vscode.Uri.parse(part.location.uri), toRange(part.location.range));
                }
                return lp;
              });
            } else {
              label = String(h.label || "");
            }
            let kind;
            if (h.kind === 1) kind = vscode.InlayHintKind.Type;
            else if (h.kind === 2) kind = vscode.InlayHintKind.Parameter;
            const ih = new vscode.InlayHint(pos, label, kind);
            if (h.paddingLeft) ih.paddingLeft = true;
            if (h.paddingRight) ih.paddingRight = true;
            if (h.tooltip) {
              ih.tooltip =
                typeof h.tooltip === "string"
                  ? h.tooltip
                  : new vscode.MarkdownString(h.tooltip.value || "");
            }
            return ih;
          });
        } catch (_) {
          return [];
        }
      },
    })
  );
}

function deactivate() {}

module.exports = { activate, deactivate };
