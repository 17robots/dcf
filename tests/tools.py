#!/usr/bin/env python3
"""Tests DCF 0.3 CLI tools: overlay merge, --resolve, fmt, json-schema, and lsp.

usage: tests/tools.py build/dcf build/dcf-c"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

if len(sys.argv) < 3:
    sys.exit(__doc__)

DCF, DCF_C = sys.argv[1], sys.argv[2]
ROOT = Path(__file__).resolve().parent.parent


def run(tool, *args):
    return subprocess.run([tool, *args], capture_output=True, text=True, timeout=15)


def test_merge_and_resolve():
    with tempfile.TemporaryDirectory(prefix="dcf-tools-") as tmp:
        d = Path(tmp)
        schema = d / "app.schema.dcf"
        base = d / "base.dcf"
        prod = d / "prod.dcf"
        schema.write_text(
            "type Port = u16 min 1\n"
            "name: string\n"
            "port: Port = 8080\n"
            "timeout: duration = 5s min 100ms\n"
            "db: { host: string, pool: u16 = 8 }\n"
            "tags?: [string]\n"
        )
        base.write_text("name = chirp\ndb { host = localhost }\ntags = [dev]\n")
        prod.write_text("port = 9000\ndb { host = db.prod }\ntags = [prod, web]\n")

        for tool in (DCF, DCF_C):
            r = run(tool, "check", str(base), str(prod), "--schema", str(schema))
            assert r.returncode == 0, f"{tool} merge check failed: {r.stderr}"
            r2 = run(tool, "json", str(base), str(prod), "--schema", str(schema), "--resolve")
            assert r2.returncode == 0, f"{tool} merge json --resolve failed: {r2.stderr}"
            obj = json.loads(r2.stdout)
            assert obj == {
                "name": "chirp",
                "db": {"host": "db.prod", "pool": 8},
                "tags": ["prod", "web"],
                "port": 9000,
                "timeout": 5000000000,
            }, f"{tool} unexpected resolved JSON: {obj}"
    print("PASS merge and resolve (dcf + dcf-c)")


def test_fmt():
    with tempfile.TemporaryDirectory(prefix="dcf-fmt-") as tmp:
        d = Path(tmp)
        data = d / "messy.dcf"
        data.write_text("name=chirp\ndb = { path = data/x.db, cache = 64KiB }\nroutes = [{ method = GET, path = / }]\n")
        r = run(DCF, "fmt", str(data))
        assert r.returncode == 0, r.stderr
        assert "db {\n" in r.stdout, f"expected canonical block syntax:\n{r.stdout}"
        # Idempotence
        formatted = d / "formatted.dcf"
        formatted.write_text(r.stdout)
        r_check = run(DCF, "fmt", "--check", str(formatted))
        assert r_check.returncode == 0, f"fmt not idempotent:\n{r.stdout}"
        # Semantic preservation
        j1 = run(DCF, "json", str(data), "--typed").stdout
        j2 = run(DCF, "json", str(formatted), "--typed").stdout
        assert j1 == j2, f"fmt changed semantics:\n{j1}\nvs\n{j2}"

        # Schema formatting (preserves aliases, docs, and round-trips)
        schema = ROOT / "examples" / "chirp.schema.dcf"
        rs = run(DCF, "fmt", str(schema))
        assert rs.returncode == 0, rs.stderr
        s2 = d / "chirp.schema.dcf"
        s2.write_text(rs.stdout)
        assert run(DCF, "schema", str(s2)).returncode == 0, "formatted schema failed to parse"
        assert run(DCF, "fmt", "--check", str(s2)).returncode == 0, "schema fmt not idempotent"
    print("PASS fmt (data + schema + idempotence)")


def test_json_schema():
    schema = ROOT / "examples" / "chirp.schema.dcf"
    r = run(DCF, "json-schema", str(schema))
    assert r.returncode == 0, r.stderr
    js = json.loads(r.stdout)
    assert js["$schema"] == "https://json-schema.org/draft/2020-12/schema"
    assert "Port" in js["$defs"] and "Route" in js["$defs"]
    assert "name" in js["required"] and "database" in js["required"]
    assert "tls" not in js["required"] and "port" not in js["required"]
    assert js["properties"]["name"]["description"] == "Shown in logs."
    assert js["properties"]["env"]["additionalProperties"]["maxLength"] == 256
    print("PASS json-schema")


def send_lsp(proc, obj):
    body = json.dumps(obj).encode("utf-8")
    proc.stdin.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)
    proc.stdin.flush()


def recv_lsp(proc):
    headers = {}
    while True:
        line = proc.stdout.readline()
        assert line, "unexpected EOF from dcf lsp"
        if line in (b"\r\n", b"\n"):
            break
        k, v = line.decode("ascii").split(":", 1)
        headers[k.strip().lower()] = v.strip()
    length = int(headers["content-length"])
    return json.loads(proc.stdout.read(length).decode("utf-8"))


def test_lsp():
    with tempfile.TemporaryDirectory(prefix="dcf-lsp-") as tmp:
        d = Path(tmp)
        schema_path = d / "app.schema.dcf"
        data_path = d / "app.dcf"
        schema_text = (
            "type Port = u16 min 1\n"
            "/// App name.\n"
            "name: string\n"
            "port: Port = 8080\n"
            "mode: dev | prod = dev\n"
        )
        schema_path.write_text(schema_text)
        data_uri = f"file://{data_path}"
        schema_uri = f"file://{schema_path}"

        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            # 1. initialize
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}})
            resp = recv_lsp(proc)
            assert resp["id"] == 1 and resp["result"]["capabilities"]["hoverProvider"] is True

            # 2. didOpen with schema violation -> publishDiagnostics
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": data_uri, "text": "name = ok\nmode = staging\n"}},
            })
            notif = recv_lsp(proc)
            assert notif["method"] == "textDocument/publishDiagnostics"
            assert len(notif["params"]["diagnostics"]) == 1
            assert "expected one of" in notif["params"]["diagnostics"][0]["message"]

            # 3. hover on `name`
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 2,
                "method": "textDocument/hover",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 0, "character": 1}},
            })
            hover = recv_lsp(proc)
            assert "App name." in hover["result"]["contents"]["value"]

            # 4. completion for choice value after `mode = `
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 3,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 1, "character": 7}},
            })
            comp = recv_lsp(proc)
            labels = {item["label"] for item in comp["result"]}
            assert {"dev", "prod"}.issubset(labels), f"missing choice completions: {labels}"

            # 5. didOpen schema + go-to-definition for `Port`
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": schema_uri, "text": schema_text}},
            })
            s_notif = recv_lsp(proc)
            assert s_notif["params"]["diagnostics"] == []

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 4,
                "method": "textDocument/definition",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 3, "character": 7}},
            })
            defn = recv_lsp(proc)
            assert defn["result"]["range"]["start"]["line"] == 0, f"bad defn: {defn}"

            # 6. codeAction quick fix for unquoted URL
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {
                    "textDocument": {"uri": data_uri},
                    "contentChanges": [{"text": "name = https://example.com\n"}],
                },
            })
            u_notif = recv_lsp(proc)
            diags = u_notif["params"]["diagnostics"]
            assert len(diags) == 1 and "quote" in diags[0]["message"]
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 5,
                "method": "textDocument/codeAction",
                "params": {"textDocument": {"uri": data_uri}, "context": {"diagnostics": diags}},
            })
            actions = recv_lsp(proc)["result"]
            assert len(actions) == 1 and actions[0]["kind"] == "quickfix"
            assert actions[0]["edit"]["changes"][data_uri][0]["newText"] == '"https://example.com"'

            # 7. shutdown + exit
            send_lsp(proc, {"jsonrpc": "2.0", "id": 6, "method": "shutdown"})
            assert recv_lsp(proc)["id"] == 6
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit"})
            assert proc.wait(timeout=5) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
    print("PASS lsp (diagnostics, hover, completion, definition, codeAction, shutdown)")


test_merge_and_resolve()
test_fmt()
test_json_schema()
test_lsp()
