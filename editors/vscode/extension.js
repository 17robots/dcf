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
    try {
      this.proc = spawn(bin, ["lsp"], { stdio: ["pipe", "pipe", "pipe"] });
    } catch (err) {
      this.output.appendLine(`[dcf] spawn failed: ${err.message}`);
      return;
    }

    this.proc.stdout.on("data", (chunk) => this._onData(chunk));
    this.proc.stderr.on("data", (chunk) => this.output.append(chunk.toString("utf8")));
    this.proc.on("exit", (code, signal) => {
      this.output.appendLine(`[dcf] server exited (code=${code}, signal=${signal})`);
      this.initialized = false;
      this.proc = null;
      for (const [, p] of this.pending) {
        p.reject(new Error("dcf lsp exited"));
      }
      this.pending.clear();
    });

    const folders = vscode.workspace.workspaceFolders;
    const rootUri = folders && folders.length > 0 ? folders[0].uri.toString() : null;
    this.request("initialize", {
      processId: process.pid,
      rootUri,
      capabilities: {
        textDocument: {
          completion: { completionItem: { snippetSupport: false } },
          hover: { contentFormat: ["markdown", "plaintext"] },
          publishDiagnostics: {},
          formatting: {},
          definition: {},
          codeAction: {},
        },
      },
    })
      .then(() => {
        this.initialized = true;
        this.notify("initialized", {});
        for (const doc of vscode.workspace.textDocuments) {
          if (doc.languageId === "dcf") {
            this.didOpen(doc);
          }
        }
      })
      .catch((err) => {
        this.output.appendLine(`[dcf] initialize error: ${err.message}`);
      });
  }

  stop() {
    if (!this.proc) return;
    try {
      this.notify("exit", null);
      this.proc.kill();
    } catch (_) {}
    this.proc = null;
    this.initialized = false;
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
    if (!this.initialized || doc.languageId !== "dcf") return;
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
    if (!this.initialized || doc.languageId !== "dcf") return;
    this.notify("textDocument/didChange", {
      textDocument: { uri: doc.uri.toString(), version: doc.version },
      contentChanges: [{ text: doc.getText() }],
    });
  }

  didClose(doc) {
    if (doc.languageId !== "dcf") return;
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
        return diag;
      });
      this.diagnostics.set(uri, diags);
    }
  }
}

function toRange(r) {
  return new vscode.Range(r.start.line, r.start.character, r.end.line, r.end.character);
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
      ".",
      "$",
      "/"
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
            range: {
              start: { line: range.start.line, character: range.start.character },
              end: { line: range.end.line, character: range.end.character },
            },
            context: { diagnostics: [] },
          });
          return (actions || []).map((a) => {
            const ca = new vscode.CodeAction(a.title, vscode.CodeActionKind.QuickFix);
            if (a.edit && a.edit.changes) {
              const we = new vscode.WorkspaceEdit();
              for (const [u, list] of Object.entries(a.edit.changes)) {
                const uri = vscode.Uri.parse(u);
                for (const te of list) {
                  we.replace(uri, toRange(te.range), te.newText);
                }
              }
              ca.edit = we;
            }
            return ca;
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
