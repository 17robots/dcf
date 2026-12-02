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

        # Inline comments, list comments, trailing comments, and block strings containing """.
        rich = d / "rich.dcf"
        rich.write_text(
            "// header comment\n"
            "port = 8080 // HTTP port\n"
            "items = [\n"
            "  // first item\n"
            "  alpha // inline item\n"
            "  beta\n"
            "]\n"
            "quotes = \"line1\\n\\\"\\\"\\\"\\nline3\"\n"
            "// trailing comment\n"
        )
        rr = run(DCF, "fmt", str(rich))
        assert rr.returncode == 0, rr.stderr
        assert "// HTTP port" in rr.stdout, f"lost inline comment:\n{rr.stdout}"
        assert "// first item" in rr.stdout, f"lost list comment:\n{rr.stdout}"
        assert "// inline item" in rr.stdout, f"lost inline list comment:\n{rr.stdout}"
        assert "// trailing comment" in rr.stdout, f"lost trailing comment:\n{rr.stdout}"
        rich_fmt = d / "rich_fmt.dcf"
        rich_fmt.write_text(rr.stdout)
        assert run(DCF, "check", str(rich_fmt)).returncode == 0, f"formatted triple-quote string failed to parse:\n{rr.stdout}"
        assert run(DCF, "fmt", "--check", str(rich_fmt)).returncode == 0, f"rich fmt not idempotent:\n{rr.stdout}"
        assert run(DCF, "json", str(rich), "--typed").stdout == run(DCF, "json", str(rich_fmt), "--typed").stdout

        # Schema formatting (preserves aliases, docs, formats, map keys, unions, and round-trips)
        schema = ROOT / "examples" / "chirp.schema.dcf"
        rs = run(DCF, "fmt", str(schema))
        assert rs.returncode == 0, rs.stderr
        s2 = d / "chirp.schema.dcf"
        s2.write_text(rs.stdout)
        assert run(DCF, "schema", str(s2)).returncode == 0, "formatted schema failed to parse"
        assert run(DCF, "fmt", "--check", str(s2)).returncode == 0, "schema fmt not idempotent"

        v04_schema = d / "v04.schema.dcf"
        v04_schema.write_text(
            'endpoint: string format url\n'
            'hosts: map (string format host max 64) { u16 min 1 }\n'
            'storage: { kind: "local", path: string } | { kind: "s3", bucket: string }\n'
        )
        rv04 = run(DCF, "fmt", str(v04_schema))
        assert rv04.returncode == 0, rv04.stderr
        v04_fmt = d / "v04_fmt.schema.dcf"
        v04_fmt.write_text(rv04.stdout)
        assert run(DCF, "schema", str(v04_fmt)).returncode == 0, f"v04 formatted schema failed:\n{rv04.stdout}"
        assert run(DCF, "fmt", "--check", str(v04_fmt)).returncode == 0, f"v04 schema fmt not idempotent:\n{rv04.stdout}"
    print("PASS fmt (data + comments + triple-quotes + v0.4 schema + idempotence)")


def test_init():
    with tempfile.TemporaryDirectory(prefix="dcf-init-") as tmp:
        d = Path(tmp)
        schema = d / "app.schema.dcf"
        schema.write_text(
            'type Port = u16 min 1\n'
            '/// Environment name.\n'
            'name: string min 2 max 32\n'
            'port: Port = 8080\n'
            'api_url: string format url\n'
            'timeout: duration min 250ms max 10s\n'
            'tls?: {\n'
            '  cert: string min 1\n'
            '  key: string min 1\n'
            '}\n'
            'storage: { kind: "local", path: string min 1 } | { kind: "s3", bucket: string min 1, region: string = us-east-1 }\n'
            'hosts: map (string format host) { Port } min 1\n'
        )

        # 1. Default: optional commented out, //@schema header present, passes dcf & dcf-c check
        dev = d / "dev.dcf"
        r = run(DCF, "init", str(schema), "-o", str(dev))
        assert r.returncode == 0, r.stderr
        text = dev.read_text()
        assert "//@schema " in text
        assert "// tls {" in text
        assert "Alternative (kind = s3):" in text
        for tool in (DCF, DCF_C):
            c = run(tool, "check", str(dev), "--schema", str(schema))
            assert c.returncode == 0, f"{tool} rejected default init:\n{text}\n{c.stderr}"

        # Overwrite guard without --force, succeeds with --force
        r_dup = run(DCF, "init", str(schema), "-o", str(dev))
        assert r_dup.returncode == 1 and "already exists" in r_dup.stderr
        r_force = run(DCF, "init", str(schema), "-o", str(dev), "--force", "--no-optional")
        assert r_force.returncode == 0, r_force.stderr
        no_opt = dev.read_text()
        assert "tls" not in no_opt, f"--no-optional leaked optional field:\n{no_opt}"
        for tool in (DCF, DCF_C):
            c = run(tool, "check", str(dev), "--schema", str(schema))
            assert c.returncode == 0, f"{tool} rejected --no-optional init:\n{no_opt}\n{c.stderr}"

        # 2. --include-optional: optionals uncommented and valid
        full = d / "prod.dcf"
        r_full = run(DCF, "init", str(schema), "-o", str(full), "--include-optional")
        assert r_full.returncode == 0, r_full.stderr
        full_text = full.read_text()
        assert "\ntls {" in full_text, f"--include-optional missing tls block:\n{full_text}"
        for tool in (DCF, DCF_C):
            c = run(tool, "check", str(full), "--schema", str(schema))
            assert c.returncode == 0, f"{tool} rejected --include-optional init:\n{full_text}\n{c.stderr}"

        # 3. --minimal: omits optionals AND defaulted fields (port), still valid!
        mini = d / "usertest.dcf"
        r_mini = run(DCF, "init", str(schema), "-o", str(mini), "--minimal", "--no-comments", "--no-schema-header")
        assert r_mini.returncode == 0, r_mini.stderr
        mini_text = mini.read_text()
        assert not any(ln.lstrip().startswith("//") for ln in mini_text.splitlines())
        assert "port" not in mini_text and "tls" not in mini_text
        for tool in (DCF, DCF_C):
            c = run(tool, "check", str(mini), "--schema", str(schema))
            assert c.returncode == 0, f"{tool} rejected --minimal init:\n{mini_text}\n{c.stderr}"
    print("PASS init (default + --no-optional + --include-optional + --minimal + overwrite guard + dcf/dcf-c valid)")


def test_multi_error_and_safe_numbers():
    with tempfile.TemporaryDirectory(prefix="dcf-v04-") as tmp:
        d = Path(tmp)
        schema = d / "s.schema.dcf"
        data = d / "bad.dcf"
        schema.write_text("a: u16 min 10\nb: string format email\nc: bool\n")
        data.write_text("a = 1\nb = not-an-email\nextra = 99\n")
        for tool in (DCF, DCF_C):
            r = run(tool, "check", str(data), "--schema", str(schema))
            assert r.returncode == 1
            lines = [ln for ln in r.stderr.splitlines() if ln.strip()]
            assert len(lines) == 4, f"{tool} expected 4 errors, got {len(lines)}:\n{r.stderr}"

        big = d / "big.dcf"
        big.write_text("small = 42\nhuge = 9007199254740993\nlong_dur = 200d\n")
        for tool in (DCF, DCF_C):
            r = run(tool, "json", str(big), "--safe-numbers")
            assert r.returncode == 0, r.stderr
            obj = json.loads(r.stdout)
            assert obj["small"] == 42
            assert obj["huge"] == "9007199254740993"
            assert obj["long_dur"] == str(200 * 86400 * 1000000000)
    print("PASS multi-error check + --safe-numbers (dcf + dcf-c)")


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
    with tempfile.TemporaryDirectory(prefix="dcf-js-") as tmp:
        s = Path(tmp) / "v04.schema.dcf"
        s.write_text(
            'site: string format url\n'
            'hosts: map (string format host) { u16 }\n'
            'storage: { kind: "local", path: string } | { kind: "s3", bucket: string }\n'
        )
        r2 = run(DCF, "json-schema", str(s))
        assert r2.returncode == 0, r2.stderr
        js2 = json.loads(r2.stdout)
        assert js2["properties"]["site"]["format"] == "uri"
        assert js2["properties"]["hosts"]["propertyNames"]["format"] == "hostname"
        assert len(js2["properties"]["storage"]["oneOf"]) == 2
    print("PASS json-schema (v0.3 + v0.4 format/propertyNames/oneOf)")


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

            # 6. multi-error diagnostics + block string brace safety + didChange memory churn
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {
                    "textDocument": {"uri": data_uri},
                    "contentChanges": [{"text": 'note = """\n  { not a table }\n"""\nmode = staging\n'}],
                },
            })
            m_notif = recv_lsp(proc)
            assert len(m_notif["params"]["diagnostics"]) >= 3, f"expected multi diagnostics: {m_notif}"

            # 7. codeAction quick fix for unquoted URL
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

            # 8. shutdown + exit
            send_lsp(proc, {"jsonrpc": "2.0", "id": 6, "method": "shutdown"})
            assert recv_lsp(proc)["id"] == 6
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit"})
            assert proc.wait(timeout=5) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
    print("PASS lsp (multi-diagnostics, hover, completion, definition, codeAction, shutdown)")


test_merge_and_resolve()
test_fmt()
test_init()
test_multi_error_and_safe_numbers()
test_json_schema()
test_lsp()
