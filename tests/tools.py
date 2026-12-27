#!/usr/bin/env python3
"""Tests DCF 0.3 CLI tools: overlay merge, --resolve, fmt, json-schema, and lsp.

usage: tests/tools.py build/dcf build/dcf-c"""
import json
import os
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
            lines = [ln for ln in r.stderr.splitlines() if ln.startswith(f"{data}:")]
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
                "params": {"textDocument": {"uri": data_uri, "text": "//@schema app.schema.dcf\nname = ok\nmode = staging\n"}},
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
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 1, "character": 1}},
            })
            hover = recv_lsp(proc)
            assert "App name." in hover["result"]["contents"]["value"]

            # 4. completion for choice value after `mode = `
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 3,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 2, "character": 7}},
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
                    "contentChanges": [{"text": '//@schema app.schema.dcf\nnote = """\n  { not a table }\n"""\nmode = staging\n'}],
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
                    "contentChanges": [{"text": "//@schema app.schema.dcf\nname = https://example.com\n"}],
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
            # 8. new v0.4+ LSP features: single-line, dotted key, union, documentSymbol, data->schema def, format completion, live schema revalidation
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 10,
                "method": "textDocument/documentSymbol",
                "params": {"textDocument": {"uri": schema_uri}},
            })
            syms = recv_lsp(proc)
            sym_names = {s["name"] for s in syms["result"]}
            assert {"Port", "name", "port", "mode"}.issubset(sym_names), f"bad schema symbols: {sym_names}"

            # Data -> schema definition
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {"textDocument": {"uri": data_uri}, "contentChanges": [{"text": "//@schema app.schema.dcf\nname = ok\nmode = dev\n"}]},
            })
            _ = recv_lsp(proc)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 11,
                "method": "textDocument/definition",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 1, "character": 1}},
            })
            data_defn = recv_lsp(proc)
            assert data_defn["result"]["uri"] == schema_uri, f"bad data->schema defn: {data_defn}"

            # Hovering value after `=` returns null (not field lookup)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 12,
                "method": "textDocument/hover",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 2, "character": 8}},
            })
            val_hover = recv_lsp(proc)
            assert val_hover["result"] is None, f"value hover should be null: {val_hover}"

            # Schema `format ` completion + live revalidation on schema didChange
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {
                    "textDocument": {"uri": schema_uri},
                    "contentChanges": [{"text": schema_text + "site?: string format \n"}],
                },
            })
            _ = recv_lsp(proc)  # schema diags
            _ = recv_lsp(proc)  # live revalidation of open data doc
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 13,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 5, "character": 21}},
            })
            fmt_comp = recv_lsp(proc)
            fmt_labels = {item["label"] for item in fmt_comp["result"]}
            assert {"url", "email", "ipv4", "uuid"}.issubset(fmt_labels), f"missing format completions: {fmt_labels}"

            # Context-aware schema authoring autocomplete:
            # (a) Type position on incomplete line still resolves local type alias `Port` + built-ins
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {
                    "textDocument": {"uri": schema_uri},
                    "contentChanges": [{"text": schema_text + "listen: \n"}],
                },
            })
            _ = recv_lsp(proc)  # schema diags
            _ = recv_lsp(proc)  # data diags
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 14,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 5, "character": 8}},
            })
            type_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert {"string", "duration", "size", "Port"}.issubset(type_labels), f"missing schema type completions: {type_labels}"

            # (b) Modifier position after `string ` suggests `min`, `max`, `format`
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {
                    "textDocument": {"uri": schema_uri},
                    "contentChanges": [{"text": schema_text + "host: string \n"}],
                },
            })
            _ = recv_lsp(proc)
            _ = recv_lsp(proc)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 15,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 5, "character": 13}},
            })
            mod_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert {"min", "max", "format"}.issubset(mod_labels) and "u16" not in mod_labels, f"bad modifier completions: {mod_labels}"

            # (c) Default value completion for inline union `tier: free | pro = ` and `bool = `
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didChange",
                "params": {
                    "textDocument": {"uri": schema_uri},
                    "contentChanges": [{"text": schema_text + "tier: free | pro = \nflag: bool = \n/// @\nuse ./\n"}],
                },
            })
            _ = recv_lsp(proc)
            _ = recv_lsp(proc)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 16,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 5, "character": 19}},
            })
            union_def_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert {"free", "pro"}.issubset(union_def_labels), f"missing union default completions: {union_def_labels}"

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 17,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 6, "character": 13}},
            })
            bool_def_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert {"true", "false"}.issubset(bool_def_labels), f"missing bool default completions: {bool_def_labels}"

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 18,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 7, "character": 5}},
            })
            ann_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "@deprecated" in ann_labels, f"missing @deprecated completion: {ann_labels}"

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 19,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": schema_uri}, "position": {"line": 8, "character": 6}},
            })
            use_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "app.schema.dcf" in use_labels, f"missing relative schema use completion: {use_labels}"

            # (d) Hover & go-to-definition on inline `extend` inside a list even when another `use` is missing!
            base_wl = Path(tmp) / "base_wl.dcf"
            base_wl.write_text("name = migrator\nmode = job\n", encoding="utf-8")
            partial_uri = (Path(tmp) / "partial.dcf").as_uri()
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {
                    "textDocument": {
                        "uri": partial_uri,
                        "text": "workloads = [\n  {\n    extend \"./base_wl.dcf\"\n    env {\n      use \"./does_not_exist.dcf\"\n    }\n  }\n]\n",
                    }
                },
            })
            _ = recv_lsp(proc)  # diagnostics for missing does_not_exist.dcf
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 20,
                "method": "textDocument/definition",
                "params": {"textDocument": {"uri": partial_uri}, "position": {"line": 2, "character": 15}},
            })
            ext_def = recv_lsp(proc)["result"]
            assert ext_def and ext_def["uri"] == base_wl.as_uri(), f"extend go-to-def failed on partial file: {ext_def}"
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 21,
                "method": "textDocument/hover",
                "params": {"textDocument": {"uri": partial_uri}, "position": {"line": 2, "character": 15}},
            })
            ext_hov = recv_lsp(proc)["result"]
            assert ext_hov and "migrator" in ext_hov["contents"]["value"], f"extend hover failed on partial file: {ext_hov}"

            send_lsp(proc, {"jsonrpc": "2.0", "id": 6, "method": "shutdown"})
            assert recv_lsp(proc)["id"] == 6
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit"})
            assert proc.wait(timeout=5) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
    print("PASS lsp (multi-diagnostics, hover, completion, definition, codeAction, shutdown)")


def test_hardening():
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        # 1. fmt must not duplicate // lines inside block strings or drop schema inline comments
        blk = d / "blk.dcf"
        blk.write_text('script = """\n// inside block string\nhello\n"""\n// trailing comment\n', encoding="utf-8")
        r = run(DCF, "fmt", str(blk))
        assert r.returncode == 0, r.stderr
        assert r.stdout.count("// inside block string") == 1, f"duplicated block comment:\n{r.stdout}"
        assert "// trailing comment" in r.stdout, f"missing trailing comment:\n{r.stdout}"

        sch_fmt = d / "inline.schema.dcf"
        sch_fmt.write_text("type Name = string min 1\ntype ShortName = Name max 8 // short\nname: ShortName // user name\n", encoding="utf-8")
        r = run(DCF, "fmt", "--schema", str(sch_fmt))
        assert r.returncode == 0, r.stderr
        assert "type ShortName = Name max 8 // short" in r.stdout, f"lost alias or inline comment:\n{r.stdout}"
        assert "name: ShortName // user name" in r.stdout, f"lost field inline comment:\n{r.stdout}"

        # 2. init relative //@schema path, format+min/max, unique map keys with min/max
        (d / "schemas").mkdir()
        (d / "env").mkdir()
        sch = d / "schemas" / "hard.schema.dcf"
        sch.write_text(
            "site: string format url min 30\n"
            "mail: string format email min 25\n"
            "hosts: map (string format host max 5) { int } min 3\n"
            "short_keys: map (string max 2) { bool } min 3\n"
            "uuids: map (string format uuid) { int } min 2\n",
            encoding="utf-8",
        )
        out = d / "env" / "dev.dcf"
        r = run(DCF, "init", str(sch), "-o", str(out))
        assert r.returncode == 0, r.stderr
        text = out.read_text(encoding="utf-8")
        assert text.startswith("//@schema ../schemas/hard.schema.dcf\n"), f"bad relative header:\n{text}"
        # Auto-discovered //@schema check passes!
        r_auto = run(DCF, "check", str(out))
        assert r_auto.returncode == 0, f"auto-schema check failed:\n{text}\n{r_auto.stderr}"
        # Also passes dcf-c check!
        r_c = run(DCF_C, "check", str(out), "--schema", str(sch))
        assert r_c.returncode == 0, f"dcf-c check failed:\n{text}\n{r_c.stderr}"

        # 3. json --pretty and --help
        r_pretty = run(DCF, "json", str(out), "--pretty")
        assert r_pretty.returncode == 0 and "\n  \"" in r_pretty.stdout, r_pretty.stdout
        r_help = run(DCF, "--help")
        assert r_help.returncode == 0 and "dcf check" in r_help.stdout

        # 4. C99 + Dyn reject negative/float length bounds and hardened invalid formats
        bad_lim = d / "bad_lim.schema.dcf"
        for bad_rule in ["s: string min -1\n", "s: string max 2.5\n", "xs: [int] min -2\n", "m: map { int } max 1.5\n"]:
            bad_lim.write_text(bad_rule, encoding="utf-8")
            for bin_path in (DCF, DCF_C):
                rb = run(bin_path, "schema", str(bad_lim))
                assert rb.returncode != 0, f"{bin_path} accepted invalid bound: {bad_rule}"

        fmt_sch = d / "fmt_hard.schema.dcf"
        fmt_sch.write_text(
            "u?: string format url\n"
            "e?: string format email\n"
            "h?: string format host\n"
            "hp?: string format hostport\n"
            "v?: string format semver\n",
            encoding="utf-8",
        )
        bad_vals = [
            'u = "http://!!!"\n',
            'u = "http://:"\n',
            'e = "a..b@example.com"\n',
            'e = "a@999.999"\n',
            'h = "999.999.999.999"\n',
            'hp = "999.999.999.999:80"\n',
            'v = "1.0.0-01"\n',
        ]
        bad_data = d / "bad_fmt.dcf"
        for line in bad_vals:
            bad_data.write_text(line, encoding="utf-8")
            for bin_path in (DCF, DCF_C):
                rb = run(bin_path, "check", str(bad_data), "--schema", str(fmt_sch))
                assert rb.returncode != 0, f"{bin_path} accepted invalid format value: {line}"

        # 5. dcf fmt preserves trailing comments inside table blocks and empty commented blocks.
        blk = d / "block_comments.dcf"
        blk.write_text(
            "keys {\n"
            "  normal {\n"
            "    f2 = terminal\n"
            "  }\n"
            "  // vim {\n"
            "  //   normal { Y = \"keys:y$\" }\n"
            "  // }\n"
            "}\n"
            "empty_noted {\n"
            "  // keep this note\n"
            "}\n",
            encoding="utf-8",
        )
        r_blk = run(DCF, "fmt", str(blk))
        assert r_blk.returncode == 0, r_blk.stderr
        assert "// vim {" in r_blk.stdout and "// keep this note" in r_blk.stdout, r_blk.stdout
        # Idempotent on second format!
        blk.write_text(r_blk.stdout, encoding="utf-8")
        r_blk2 = run(DCF, "fmt", str(blk))
        assert r_blk2.returncode == 0 and r_blk2.stdout == r_blk.stdout, r_blk2.stdout

        # 6. dcf lsp codeAction offers "Add required key" quick-fix for missing required keys.
        qa_sch = d / "qa.schema.dcf"
        qa_sch.write_text("name: string\ndb: {\n  host: string format host\n  port: u16 = 5432\n}\n", encoding="utf-8")
        qa_dat = d / "qa.dcf"
        qa_dat.write_text("//@schema qa.schema.dcf\ndb {}\n", encoding="utf-8")
        proc = subprocess.Popen([str(DCF), "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            _ = recv_lsp(proc)
            uri = qa_dat.as_uri()
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": uri, "languageId": "dcf", "version": 1,
                                                        "text": qa_dat.read_text(encoding="utf-8")}}})
            pub = recv_lsp(proc)
            diags = pub["params"]["diagnostics"]
            assert any('missing required key "name"' in x["message"] for x in diags), diags
            assert any('missing required key "host"' in x["message"] for x in diags), diags
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/codeAction",
                            "params": {"textDocument": {"uri": uri},
                                       "range": {"start": {"line": 0, "character": 0}, "end": {"line": 2, "character": 0}},
                                       "context": {"diagnostics": diags}}})
            ca = recv_lsp(proc)
            titles = [a["title"] for a in ca["result"]]
            assert 'Add required key "name"' in titles, titles
            assert 'Add required key "host"' in titles, titles
            host_action = next(a for a in ca["result"] if a["title"] == 'Add required key "host"')
            host_edit = host_action["edit"]["changes"][uri][0]["newText"]
            assert "host = localhost" in host_edit, host_edit

            # 7. @deprecated doc annotation emits Deprecated tag (2) diagnostic + completion tag (1).
            dep_sch = d / "dep.schema.dcf"
            dep_sch.write_text("/// @deprecated Use new_host instead.\nold_host?: string\nnew_host?: string\n", encoding="utf-8")
            dep_dat = d / "dep.dcf"
            dep_dat.write_text("//@schema dep.schema.dcf\nold_host = localhost\n", encoding="utf-8")
            dep_uri = dep_dat.as_uri()
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": dep_uri, "languageId": "dcf", "version": 1,
                                                        "text": dep_dat.read_text(encoding="utf-8")}}})
            dep_pub = recv_lsp(proc)
            dep_diags = dep_pub["params"]["diagnostics"]
            assert len(dep_diags) == 1 and dep_diags[0].get("tags") == [2] and "Use new_host instead." in dep_diags[0]["message"], dep_diags
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/completion",
                            "params": {"textDocument": {"uri": dep_uri}, "position": {"line": 2, "character": 0}}})
            dep_comp = recv_lsp(proc)
            old_item = next(x for x in dep_comp["result"] if x["label"] == "old_host")
            assert old_item.get("tags") == [1] and old_item.get("deprecated") is True, old_item

            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "shutdown", "params": None})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
        finally:
            proc.wait(timeout=5)
    print("PASS hardening (fmt comments, block comments, init bounds/paths, auto-schema, pretty json, lsp codeAction, bounds & formats parity)")


def test_schema_imports_and_multi_schema():
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        (d / "shared").mkdir()
        (d / "shared" / "types.schema.dcf").write_text(
            "/// Reusable port type.\ntype Port = u16 min 1\n",
            encoding="utf-8",
        )
        (d / "shared" / "db.schema.dcf").write_text(
            "use types.schema.dcf\n/// Database host.\nhost: string = localhost\nport: Port = 5432\n",
            encoding="utf-8",
        )
        (d / "base.schema.dcf").write_text(
            "use shared/types.schema.dcf\n/// Service name.\nname: string\n",
            encoding="utf-8",
        )
        (d / "metrics.schema.dcf").write_text(
            "use shared/types.schema.dcf\n/// Metrics endpoint port.\nmetrics_port: Port = 9100\n",
            encoding="utf-8",
        )
        (d / "local.schema.dcf").write_text('kind: "local"\npath: string\n', encoding="utf-8")
        (d / "s3.schema.dcf").write_text('kind: "s3"\nbucket: string\n', encoding="utf-8")

        # 1. Schema with root `use`, nested `{ use ... }`, direct `app: use ...`, union `use ... | use ...`, and `use?: bool` field.
        main_sch = d / "main.schema.dcf"
        main_sch.write_text(
            "use base.schema.dcf\n\n"
            "type Db = use shared/db.schema.dcf\n\n"
            "app: use shared/db.schema.dcf\n"
            "replica?: Db\n"
            "extra_db?: {\n"
            "  use shared/db.schema.dcf\n"
            "  label: string\n"
            "}\n"
            "storage: use local.schema.dcf | use s3.schema.dcf\n"
            "use?: bool\n",
            encoding="utf-8",
        )
        for tool in (DCF, DCF_C):
            r = run(tool, "schema", str(main_sch))
            assert r.returncode == 0, f"{tool} schema failed:\n{r.stderr}"

        # 2. Data file using multiple top-level `//@schema` directives (merged!).
        data_file = d / "service.dcf"
        data_file.write_text(
            "//@schema main.schema.dcf\n"
            "//@schema metrics.schema.dcf\n"
            "name = chirp\n"
            "app { port = 8080 }\n"
            "extra_db { port = 5433, label = analytics }\n"
            "storage { kind = s3, bucket = logs }\n"
            "use = true\n",
            encoding="utf-8",
        )
        for tool in (DCF, DCF_C):
            r = run(tool, "check", str(data_file))
            assert r.returncode == 0, f"{tool} auto multi-@schema check failed:\n{r.stderr}"
            rj = run(tool, "json", str(data_file), "--schema", str(main_sch), "--schema", str(d / "metrics.schema.dcf"), "--resolve")
            assert rj.returncode == 0, f"{tool} multi --schema json --resolve failed:\n{rj.stderr}"
            obj = json.loads(rj.stdout)
            assert obj["app"]["host"] == "localhost" and obj["metrics_port"] == 9100 and obj["use"] is True, obj

        # 3. Hard error on conflicting keys in `use` and in multiple `//@schema` / `--schema`.
        conflict_sch = d / "conflict.schema.dcf"
        conflict_sch.write_text("use base.schema.dcf\nname: int\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            rc = run(tool, "schema", str(conflict_sch))
            assert rc.returncode != 0, f"{tool} should reject conflicting imported key"

        dup_metrics = d / "dup_name.schema.dcf"
        dup_metrics.write_text("name: int\n", encoding="utf-8")
        conflict_data = d / "conflict.dcf"
        conflict_data.write_text(
            "//@schema base.schema.dcf\n//@schema dup_name.schema.dcf\nname = x\n",
            encoding="utf-8",
        )
        for tool in (DCF, DCF_C):
            rc = run(tool, "check", str(conflict_data))
            assert rc.returncode != 0, f"{tool} should reject conflicting merged @schema keys"
            # --no-schema opts out
            rc_no = run(tool, "check", str(conflict_data), "--no-schema")
            assert rc_no.returncode == 0, f"{tool} --no-schema failed:\n{rc_no.stderr}"

        # 4. Hard error on circular `use` imports.
        (d / "cyc_a.schema.dcf").write_text("use cyc_b.schema.dcf\na: int\n", encoding="utf-8")
        (d / "cyc_b.schema.dcf").write_text("use cyc_a.schema.dcf\nb: int\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            rc = run(tool, "schema", str(d / "cyc_a.schema.dcf"))
            assert rc.returncode != 0 and "circular" in rc.stderr, f"{tool} cycle error expected:\n{rc.stderr}"

        # 5. Hard error on missing `//@schema` target (no silent skip).
        missing_data = d / "missing.dcf"
        missing_data.write_text("//@schema nope.schema.dcf\nx = 1\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            rc = run(tool, "check", str(missing_data))
            assert rc.returncode != 0, f"{tool} should error on missing //@schema file"

        # 6. `dcf fmt`, `dcf init`, and `dcf json-schema` all work with `use`.
        rf = run(DCF, "fmt", str(main_sch))
        assert rf.returncode == 0, rf.stderr
        assert "use base.schema.dcf\n" in rf.stdout, rf.stdout
        assert "app: use shared/db.schema.dcf\n" in rf.stdout, rf.stdout
        assert "  use shared/db.schema.dcf\n" in rf.stdout, rf.stdout
        assert "storage: use local.schema.dcf | use s3.schema.dcf\n" in rf.stdout, rf.stdout
        # Idempotent
        main_sch.write_text(rf.stdout, encoding="utf-8")
        rf2 = run(DCF, "fmt", "--check", str(main_sch))
        assert rf2.returncode == 0, f"fmt not idempotent:\n{rf.stdout}"

        ri = run(DCF, "init", str(main_sch))
        assert ri.returncode == 0 and "name = " in ri.stdout and "app {" in ri.stdout, ri.stdout
        rjs = run(DCF, "json-schema", str(main_sch))
        assert rjs.returncode == 0, rjs.stderr
        js = json.loads(rjs.stdout)
        assert "name" in js["properties"] and "app" in js["properties"] and "host" in js["properties"]["app"]["properties"], js

        # 7. LSP: multiple `//@schema` diagnostics/hover/definition, schema `use` definition, and live unsaved edits.
        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "initialized", "params": {}})

            data_uri = data_file.as_uri()
            main_uri = main_sch.as_uri()
            metrics_uri = (d / "metrics.schema.dcf").as_uri()
            base_uri = (d / "base.schema.dcf").as_uri()
            db_uri = (d / "shared" / "db.schema.dcf").as_uri()

            # Open data file with 2 //@schema headers + valid contents -> 0 diagnostics
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": data_uri, "languageId": "dcf", "version": 1,
                                                        "text": data_file.read_text(encoding="utf-8")}}})
            pub = recv_lsp(proc)
            assert pub["params"]["diagnostics"] == [], pub

            # Definition on 2nd `//@schema metrics.schema.dcf` jumps to metrics.schema.dcf
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": data_uri}, "position": {"line": 1, "character": 12}}})
            def_hdr = recv_lsp(proc)
            assert def_hdr["result"]["uri"] == metrics_uri, def_hdr

            # Definition on `name = chirp` (line 2) jumps to `base.schema.dcf` where `name` was defined via `use`!
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": data_uri}, "position": {"line": 2, "character": 1}}})
            def_name = recv_lsp(proc)
            assert def_name["result"]["uri"] == base_uri, def_name

            # Open main.schema.dcf and jump-to-definition on `app: use shared/db.schema.dcf` -> shared/db.schema.dcf
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": main_uri, "languageId": "dcf", "version": 1,
                                                        "text": main_sch.read_text(encoding="utf-8")}}})
            pub_sch = recv_lsp(proc)
            assert pub_sch["params"]["diagnostics"] == [], pub_sch

            app_line_idx = next(i for i, ln in enumerate(main_sch.read_text(encoding="utf-8").splitlines()) if ln.startswith("app:"))
            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": main_uri}, "position": {"line": app_line_idx, "character": 10}}})
            def_use = recv_lsp(proc)
            assert def_use["result"]["uri"] == db_uri, def_use

            # Live unsaved edit in `metrics.schema.dcf` introducing a required key triggers diagnostic in open `service.dcf`!
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": metrics_uri, "languageId": "dcf", "version": 1,
                                                        "text": "use shared/types.schema.dcf\nmetrics_port: Port = 9100\n"}}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange",
                            "params": {"textDocument": {"uri": metrics_uri, "version": 2},
                                       "contentChanges": [{"text": "use shared/types.schema.dcf\nmetrics_port: Port = 9100\nmetrics_token: string\n"}]}})
            # Expect publishDiagnostics for metrics.schema.dcf + republished open docs (service.dcf & main.schema.dcf)
            seen = {}
            for _ in range(3):
                msg = recv_lsp(proc)
                seen[msg["params"]["uri"]] = msg["params"]["diagnostics"]
            assert any("metrics_token" in diag["message"] for diag in seen.get(data_uri, [])), seen

            # Broken `//@schema` emits a clear diagnostic on line 0 instead of silently ignoring it
            bad_uri = missing_data.as_uri()
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": bad_uri, "languageId": "dcf", "version": 1,
                                                        "text": missing_data.read_text(encoding="utf-8")}}})
            bad_pub = recv_lsp(proc)
            assert len(bad_pub["params"]["diagnostics"]) == 1 and "nope.schema.dcf" in bad_pub["params"]["diagnostics"][0]["message"], bad_pub

            send_lsp(proc, {"jsonrpc": "2.0", "id": 5, "method": "shutdown", "params": None})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
        finally:
            proc.wait(timeout=5)
    print("PASS schema use imports + multi-@schema merge (dcf + dcf-c + fmt + init + json-schema + lsp)")


def test_freeform_and_any():
    with tempfile.TemporaryDirectory(prefix="dcf-freeform-") as tmp:
        d = Path(tmp)
        # Sibling schema.dcf in the same directory
        (d / "schema.dcf").write_text("required_key: string\n", encoding="utf-8")

        # 1. Freeform file opting out of sibling/auto schema via `//@schema off` and `//@schema none`
        free_off = d / "free_off.dcf"
        free_off.write_text(
            "//@schema off\n"
            "anything = 123\n"
            "nested { whatever = [true, hello, 5s] }\n",
            encoding="utf-8",
        )
        free_none = d / "free_none.dcf"
        free_none.write_text(
            "//@schema none\n"
            "other = value\n",
            encoding="utf-8",
        )
        for tool in (DCF, DCF_C):
            for f in (free_off, free_none):
                r = run(tool, "check", str(f))
                assert r.returncode == 0, f"{tool} check {f.name} failed:\n{r.stderr}"
                # Explicit --schema flag still overrides //@schema off
                r_exp = run(tool, "check", str(f), "--schema", str(d / "schema.dcf"))
                assert r_exp.returncode != 0, f"{tool} explicit --schema should override //@schema off"

        # 2. `any` schema type: scalar, list, nested freeform table, map { any }, [any], alias, default
        any_sch = d / "any.schema.dcf"
        any_sch.write_text(
            "type Payload = any\n"
            "name: string\n"
            "extra?: any\n"
            "metadata: any = {}\n"
            "payload: Payload\n"
            "items: [any]\n"
            "plugins?: map { any }\n",
            encoding="utf-8",
        )
        any_data = d / "any.dcf"
        any_data.write_text(
            "//@schema any.schema.dcf\n"
            "name = chirp\n"
            "extra { arbitrary = 42, flags = [true, fast, 10ms] }\n"
            "payload = \"raw string\"\n"
            "items = [1, two, { k = v }, [true]]\n"
            "plugins { auth { enabled = true, ttl = 5m }, banner = hi }\n",
            encoding="utf-8",
        )
        for tool in (DCF, DCF_C):
            r = run(tool, "schema", str(any_sch))
            assert r.returncode == 0, f"{tool} any schema failed:\n{r.stderr}"
            r2 = run(tool, "check", str(any_data))
            assert r2.returncode == 0, f"{tool} any data check failed:\n{r2.stderr}"
            rj = run(tool, "json", str(any_data), "--schema", str(any_sch), "--resolve")
            assert rj.returncode == 0, f"{tool} any resolve failed:\n{rj.stderr}"
            obj = json.loads(rj.stdout)
            assert obj["metadata"] == {} and obj["extra"]["arbitrary"] == 42 and obj["plugins"]["banner"] == "hi", obj

            # Limits/formats/shadowing on `any` must fail
            for bad_src, label in [
                ("x: any min 1\n", "min on any"),
                ("x: any max 5\n", "max on any"),
                ("x: any format url\n", "format on any"),
                ("type any = string\n", "alias named any"),
            ]:
                bad_f = d / "bad_any.schema.dcf"
                bad_f.write_text(bad_src, encoding="utf-8")
                rb = run(tool, "schema", str(bad_f))
                assert rb.returncode != 0, f"{tool} should reject {label}"

        # 3. `dcf fmt`, `dcf init`, and `dcf json-schema` with `any`
        rf = run(DCF, "fmt", str(any_sch))
        assert rf.returncode == 0 and "extra?: any\n" in rf.stdout and "items: [any]\n" in rf.stdout and "plugins?: map { any }\n" in rf.stdout, rf.stdout
        any_sch.write_text(rf.stdout, encoding="utf-8")
        assert run(DCF, "fmt", "--check", str(any_sch)).returncode == 0

        init_out = d / "init_any.dcf"
        ri = run(DCF, "init", str(any_sch), "-o", str(init_out))
        assert ri.returncode == 0, ri.stderr
        for tool in (DCF, DCF_C):
            rc = run(tool, "check", str(init_out))
            assert rc.returncode == 0, f"{tool} init output for any failed:\n{rc.stderr}"

        rjs = run(DCF, "json-schema", str(any_sch))
        assert rjs.returncode == 0, rjs.stderr
        js = json.loads(rjs.stdout)
        assert js["properties"]["extra"] == {}, js["properties"]["extra"]
        assert js["properties"]["items"]["items"] == {}, js["properties"]["items"]

        # 4. LSP: files without //@schema stay freeform (no silent sibling auto-discovery),
        #    while codeAction offers opt-in `Add //@schema schema.dcf`; `//@schema off` opts out of
        #    inherited schemas and suppresses the codeAction; `any` produces 0 diagnostics.
        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "initialized", "params": {}})

            # Without `//@schema`, a plain file stays freeform (0 diagnostics) even when sibling `schema.dcf` exists!
            plain = d / "plain.dcf"
            plain.write_text("anything = 1\n", encoding="utf-8")
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": plain.as_uri(), "languageId": "dcf", "version": 1, "text": "anything = 1\n"}}})
            pub_plain = recv_lsp(proc)
            assert pub_plain["params"]["diagnostics"] == [], pub_plain

            # Opt-in codeAction offers `Add //@schema schema.dcf` when a sibling schema exists.
            send_lsp(proc, {"jsonrpc": "2.0", "id": 10, "method": "textDocument/codeAction",
                            "params": {"textDocument": {"uri": plain.as_uri()},
                                       "range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
                                       "context": {"diagnostics": []}}})
            ca_plain = recv_lsp(proc)
            ca_titles = [a["title"] for a in ca_plain["result"]]
            assert "Add //@schema schema.dcf" in ca_titles, ca_titles

            # With `//@schema off`, 0 diagnostics and no attach codeAction.
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": free_off.as_uri(), "languageId": "dcf", "version": 1,
                                                        "text": free_off.read_text(encoding="utf-8")}}})
            pub_off = recv_lsp(proc)
            assert pub_off["params"]["diagnostics"] == [], pub_off
            send_lsp(proc, {"jsonrpc": "2.0", "id": 11, "method": "textDocument/codeAction",
                            "params": {"textDocument": {"uri": free_off.as_uri()},
                                       "range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
                                       "context": {"diagnostics": []}}})
            ca_off = recv_lsp(proc)
            assert ca_off["result"] == [], ca_off

            # `//@schema off` opts out of an inherited schema from `extend base.dcf`.
            sch_base = d / "sch_base.dcf"
            sch_base.write_text("//@schema schema.dcf\nrequired_key = ok\n", encoding="utf-8")
            opt_out_child = d / "opt_out_child.dcf"
            opt_out_child.write_text("//@schema off\nextend sch_base.dcf\nunknown_extra = 42\n", encoding="utf-8")
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": opt_out_child.as_uri(), "languageId": "dcf", "version": 1,
                                                        "text": opt_out_child.read_text(encoding="utf-8")}}})
            pub_opt = recv_lsp(proc)
            assert pub_opt["params"]["diagnostics"] == [], pub_opt

            # Clicking definition on `//@schema off` returns null (doesn't jump to nonexistent file)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": free_off.as_uri()}, "position": {"line": 0, "character": 11}}})
            def_off = recv_lsp(proc)
            assert def_off["result"] is None, def_off

            # `any.dcf` has 0 diagnostics despite arbitrary nested keys under `extra` and `plugins`
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": any_data.as_uri(), "languageId": "dcf", "version": 1,
                                                        "text": any_data.read_text(encoding="utf-8")}}})
            pub_any = recv_lsp(proc)
            assert pub_any["params"]["diagnostics"] == [], pub_any

            # Schema completions include `any`
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": any_sch.as_uri(), "languageId": "dcf", "version": 1,
                                                        "text": "x: \n"}}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/completion",
                            "params": {"textDocument": {"uri": any_sch.as_uri()}, "position": {"line": 0, "character": 3}}})
            comp = recv_lsp(proc)
            res = comp["result"]
            items_list = res["items"] if isinstance(res, dict) else res
            labels = {item["label"] for item in items_list}
            assert "any" in labels, labels

            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "shutdown", "params": None})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
        finally:
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    print("PASS freeform (//@schema off/none + any type across dcf, dcf-c, fmt, init, json-schema, lsp)")


def test_data_use_and_extend():
    with tempfile.TemporaryDirectory(prefix="dcf-data-use-") as tmp:
        d = Path(tmp)
        (d / "shared").mkdir()
        (d / "routes").mkdir()
        (d / "dir with space").mkdir()

        (d / "shared" / "db.dcf").write_text(
            "host = localhost\n"
            "port = 5432\n"
            "pool = 8\n",
            encoding="utf-8",
        )
        (d / "routes" / "health.dcf").write_text("method = GET\npath = /health\n", encoding="utf-8")
        (d / "routes" / "auth.dcf").write_text("method = POST\npath = /login\n", encoding="utf-8")
        (d / "dir with space" / "extra.dcf").write_text("region = us-east-1\n", encoding="utf-8")
        (d / "base.schema.dcf").write_text(
            "type Port = u16 min 1\n"
            "/// App name\n"
            "name: string\n"
            "port: Port = 8080\n"
            "region: string\n"
            "database: { host: string, port: Port, pool: u16 }\n"
            "backup_db: { host: string, port: Port, pool: u16 }\n"
            "cache: { enabled: bool, ttl: duration }\n"
            "routes: [{ method: GET | POST, path: string }]\n"
            "use: bool\n"
            "extend: bool\n"
            "mode: string\n"
            "modes: [string]\n",
            encoding="utf-8",
        )
        # base.dcf carries //@schema base.schema.dcf; prod.dcf inherits it via `extend base.dcf`!
        (d / "base.dcf").write_text(
            "//@schema base.schema.dcf\n"
            "name = chirp\n"
            "port = 8080\n"
            "database {\n"
            "  extend shared/db.dcf\n"
            "}\n"
            "cache {\n"
            "  enabled = true\n"
            "  ttl = 5m\n"
            "}\n",
            encoding="utf-8",
        )
        prod = d / "prod.dcf"
        prod.write_text(
            "extend base.dcf\n"
            'use "dir with space/extra.dcf"\n'
            "\n"
            "port = 443\n"
            "database.host = prod-db.internal\n"
            "cache {\n"
            "  ttl = 30m\n"
            "}\n"
            "backup_db = use shared/db.dcf\n"
            "routes = [\n"
            "  use routes/health.dcf\n"
            "  use routes/auth.dcf\n"
            "]\n"
            "use = true\n"
            "extend = false\n"
            "mode = use\n"
            "modes = [use, skip]\n",
            encoding="utf-8",
        )

        # 1. Both dcf and dcf-c check (inheriting //@schema from base.dcf!) + json agree identically
        outputs = []
        for tool in (DCF, DCF_C):
            r = run(tool, "check", str(prod))
            assert r.returncode == 0, f"{tool} check prod.dcf failed:\n{r.stderr}"
            rj = run(tool, "json", str(prod))
            assert rj.returncode == 0, f"{tool} json prod.dcf failed:\n{rj.stderr}"
            obj = json.loads(rj.stdout)
            assert obj["name"] == "chirp"
            assert obj["port"] == 443
            assert obj["region"] == "us-east-1"
            assert obj["database"] == {"host": "prod-db.internal", "port": 5432, "pool": 8}
            assert obj["backup_db"] == {"host": "localhost", "port": 5432, "pool": 8}
            assert obj["cache"]["enabled"] is True and obj["cache"]["ttl"] == 30 * 60 * 1_000_000_000
            assert obj["routes"] == [{"method": "GET", "path": "/health"}, {"method": "POST", "path": "/login"}]
            assert obj["use"] is True and obj["extend"] is False and obj["mode"] == "use" and obj["modes"] == ["use", "skip"]
            outputs.append(obj)
        assert outputs[0] == outputs[1]

        # 1b. Inherited //@schema catches schema violations in prod_bad.dcf, while //@schema off opts out!
        prod_bad = d / "prod_bad.dcf"
        prod_bad.write_text("extend base.dcf\nport = 0\n", encoding="utf-8")
        prod_off = d / "prod_off.dcf"
        prod_off.write_text("//@schema off\nextend base.dcf\nport = 0\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            assert run(tool, "check", str(prod_bad)).returncode != 0, f"{tool} should inherit //@schema via extend"
            assert run(tool, "check", str(prod_off)).returncode == 0, f"{tool} //@schema off should opt out of inherited schema"

        # 2. Strict `use` rejects duplicate keys (just like schema `use`), and duplicate local keys still error!
        use_conflict = d / "use_conflict.dcf"
        use_conflict.write_text("use base.dcf\nport = 443\n", encoding="utf-8")
        dup_local = d / "dup_local.dcf"
        dup_local.write_text("extend base.dcf\nport = 1\nport = 2\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            r_strict = run(tool, "check", str(use_conflict), "--no-schema")
            assert r_strict.returncode != 0, f"{tool} strict data `use` should reject conflicting key"
            r_dup = run(tool, "check", str(dup_local), "--no-schema")
            assert r_dup.returncode != 0, f"{tool} should reject duplicate local key after extend"

        # 3. Missing file & circular import errors
        missing = d / "missing.dcf"
        missing.write_text("extend nope.dcf\n", encoding="utf-8")
        (d / "cyc_a.dcf").write_text("extend cyc_b.dcf\na = 1\n", encoding="utf-8")
        (d / "cyc_b.dcf").write_text("extend cyc_a.dcf\nb = 2\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            assert run(tool, "check", str(missing)).returncode != 0
            rc = run(tool, "check", str(d / "cyc_a.dcf"))
            assert rc.returncode != 0 and "circular" in rc.stderr, f"{tool} should report circular import:\n{rc.stderr}"

        # 4. Schema `extend` at root AND inside inline table blocks:
        #    `thing: { extend some.schema.dcf, other: string, thing_inside: use what.schema.dcf }`
        (d / "shared" / "some.schema.dcf").write_text(
            "host: string = localhost\n"
            "port: u16 = 5432\n",
            encoding="utf-8",
        )
        (d / "shared" / "what.schema.dcf").write_text("tag: string\n", encoding="utf-8")
        (d / "derived.schema.dcf").write_text(
            "extend shared/some.schema.dcf\n"
            "port: u16 = 5433\n"
            "thing: {\n"
            "  extend shared/some.schema.dcf\n"
            "  port: u16 = 9999\n"
            "  other: string\n"
            "  thing_inside: use shared/what.schema.dcf\n"
            "}\n"
            "extend?: bool\n",
            encoding="utf-8",
        )
        derived_data = d / "derived.dcf"
        derived_data.write_text(
            "//@schema derived.schema.dcf\n"
            "thing {\n"
            "  other = ok\n"
            "  thing_inside { tag = v1 }\n"
            "}\n"
            "extend = true\n",
            encoding="utf-8",
        )
        for tool in (DCF, DCF_C):
            rs = run(tool, "schema", str(d / "derived.schema.dcf"))
            assert rs.returncode == 0, f"{tool} schema extend failed:\n{rs.stderr}"
            rc = run(tool, "check", str(derived_data))
            assert rc.returncode == 0, f"{tool} check derived.dcf failed:\n{rc.stderr}"
            rj = run(tool, "json", str(derived_data), "--schema", str(d / "derived.schema.dcf"), "--resolve")
            assert rj.returncode == 0, rj.stderr
            dobj = json.loads(rj.stdout)
            assert dobj["port"] == 5433 and dobj["host"] == "localhost" and dobj["thing"]["port"] == 9999 and dobj["thing"]["thing_inside"]["tag"] == "v1", dobj

        # 5. `dcf fmt` preserves `extend` & `use` in BOTH data and schemas and is idempotent!
        rf = run(DCF, "fmt", str(prod))
        assert rf.returncode == 0, rf.stderr
        assert "extend base.dcf\n" in rf.stdout, rf.stdout
        assert 'use "dir with space/extra.dcf"\n' in rf.stdout, rf.stdout
        assert "backup_db = use shared/db.dcf\n" in rf.stdout, rf.stdout
        assert "name = chirp" not in rf.stdout, rf.stdout
        prod_fmt = d / "prod_fmt.dcf"
        prod_fmt.write_text(rf.stdout, encoding="utf-8")
        assert run(DCF, "fmt", "--check", str(prod_fmt)).returncode == 0, f"data extend fmt not idempotent:\n{rf.stdout}"
        assert json.loads(run(DCF, "json", str(prod_fmt)).stdout) == outputs[0]

        rfs = run(DCF, "fmt", str(d / "derived.schema.dcf"))
        assert rfs.returncode == 0, rfs.stderr
        assert "extend shared/some.schema.dcf\n" in rfs.stdout and "  extend shared/some.schema.dcf\n" in rfs.stdout, rfs.stdout
        assert "  thing_inside: use shared/what.schema.dcf\n" in rfs.stdout, rfs.stdout
        (d / "derived.schema.dcf").write_text(rfs.stdout, encoding="utf-8")
        assert run(DCF, "fmt", "--check", str(d / "derived.schema.dcf")).returncode == 0, f"schema extend fmt not idempotent:\n{rfs.stdout}"

        # 6. LSP: inherited schema validation, go-to-definition, and rich hover previews on //@schema, extend, and use!
        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "initialized", "params": {}})

            prod_text = prod.read_text(encoding="utf-8")
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": prod.as_uri(), "languageId": "dcf", "version": 1, "text": prod_text}}})
            pub = recv_lsp(proc)
            assert pub["params"]["diagnostics"] == [], pub

            # Hover on `extend base.dcf` (line 0) shows BOTH base.dcf's keys AND its schema preview!
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/hover",
                            "params": {"textDocument": {"uri": prod.as_uri()}, "position": {"line": 0, "character": 8}}})
            hov_ext = recv_lsp(proc)
            hov_val = hov_ext["result"]["contents"]["value"]
            assert "**DCF**" in hov_val and "name = chirp" in hov_val and "**Schema**" in hov_val and "port: Port = 8080" in hov_val, hov_val

            # Hover on `//@schema derived.schema.dcf` in derived.dcf gives schema glimpse!
            derived_text = derived_data.read_text(encoding="utf-8")
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": derived_data.as_uri(), "languageId": "dcf", "version": 1, "text": derived_text}}})
            pub_d = recv_lsp(proc)
            assert pub_d["params"]["diagnostics"] == [], pub_d
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/hover",
                            "params": {"textDocument": {"uri": derived_data.as_uri()}, "position": {"line": 0, "character": 12}}})
            hov_sch = recv_lsp(proc)
            hov_sch_val = hov_sch["result"]["contents"]["value"]
            assert "**Schema**" in hov_sch_val and "port: u16 = 5433" in hov_sch_val and "thing:" in hov_sch_val, hov_sch_val

            # Definition on `extend base.dcf` (line 0) jumps to base.dcf
            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": prod.as_uri()}, "position": {"line": 0, "character": 8}}})
            def_base = recv_lsp(proc)
            assert def_base["result"]["uri"] == (d / "base.dcf").as_uri(), def_base

            # Hover on `extend shared/some.schema.dcf` inside derived.schema.dcf previews some.schema.dcf!
            ds_uri = (d / "derived.schema.dcf").as_uri()
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": ds_uri, "languageId": "dcf", "version": 1,
                                                        "text": (d / "derived.schema.dcf").read_text(encoding="utf-8")}}})
            pub_ds = recv_lsp(proc)
            assert pub_ds["params"]["diagnostics"] == [], pub_ds
            send_lsp(proc, {"jsonrpc": "2.0", "id": 5, "method": "textDocument/hover",
                            "params": {"textDocument": {"uri": ds_uri}, "position": {"line": 0, "character": 10}}})
            hov_ds = recv_lsp(proc)
            assert "**Schema**" in hov_ds["result"]["contents"]["value"] and "host: string = localhost" in hov_ds["result"]["contents"]["value"], hov_ds

            # Document symbols should not include untouched inherited `name` or `region`
            send_lsp(proc, {"jsonrpc": "2.0", "id": 6, "method": "textDocument/documentSymbol",
                            "params": {"textDocument": {"uri": prod.as_uri()}}})
            syms = recv_lsp(proc)
            sym_names = {s["name"] for s in syms["result"]}
            assert "port" in sym_names and "backup_db" in sym_names and "name" not in sym_names, sym_names

            # Inheriting `//@schema none` via `extend` suppresses sibling `<stem>.schema.dcf`,
            # while an explicit `//@schema` on the child overrides it.
            free_base = d / "free_base.dcf"
            free_base.write_text(
                "//@schema none\n"
                "thing = value\n"
                "other = \"something else\"\n"
                "nested {\n"
                "  host = db.internal\n"
                "  port = 5432\n"
                "}\n",
                encoding="utf-8",
            )
            (d / "free_child.schema.dcf").write_text("resources: [string] = []\n", encoding="utf-8")
            free_child = d / "free_child.dcf"
            free_child.write_text("extend free_base.dcf\nthing = val\n", encoding="utf-8")

            # CLI `dcf resolve` (and `dcf-c resolve`) prints flattened canonical DCF for data + schemas
            for tool in (DCF, DCF_C):
                rr = run(tool, "resolve", str(free_child))
                assert rr.returncode == 0, (tool, rr.stderr)
                assert "thing = val" in rr.stdout and 'other = "something else"' in rr.stdout and "host = db.internal" in rr.stdout, rr.stdout
            rr_def = run(DCF, "resolve", str(prod), "--defaults")
            assert rr_def.returncode == 0 and "name = chirp" in rr_def.stdout and "port = 443" in rr_def.stdout, rr_def.stdout
            rr_sch = run(DCF, "resolve", str(d / "derived.schema.dcf"))
            assert rr_sch.returncode == 0 and "port: u16 = 5433" in rr_sch.stdout and "tag: string" in rr_sch.stdout, rr_sch.stdout

            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": free_child.as_uri(), "languageId": "dcf", "version": 1,
                                                        "text": free_child.read_text(encoding="utf-8")}}})
            pub_fc = recv_lsp(proc)
            assert pub_fc["params"]["diagnostics"] == [], pub_fc

            # Hover on `extend free_base.dcf` shows imported DCF + Resolved composite of free_child.dcf!
            send_lsp(proc, {"jsonrpc": "2.0", "id": 10, "method": "textDocument/hover",
                            "params": {"textDocument": {"uri": free_child.as_uri()}, "position": {"line": 0, "character": 8}}})
            hov_fc = recv_lsp(proc)
            hov_fc_val = hov_fc["result"]["contents"]["value"]
            assert "**DCF**" in hov_fc_val and "**Resolved composite**" in hov_fc_val and "thing = val" in hov_fc_val and 'other = "something else"' in hov_fc_val, hov_fc_val

            # Completion on freeform file with `extend` suggests inherited keys (top-level and dotted)!
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange",
                            "params": {"textDocument": {"uri": free_child.as_uri(), "version": 2},
                                       "contentChanges": [{"text": "extend free_base.dcf\nthing = val\n"}]}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 11, "method": "textDocument/completion",
                            "params": {"textDocument": {"uri": free_child.as_uri()}, "position": {"line": 2, "character": 0}}})
            comp_fc = recv_lsp(proc)
            comp_map = {it["label"]: it.get("detail", "") for it in comp_fc["result"]}
            assert "other" in comp_map and "inherited" in comp_map["other"] and "nested" in comp_map, comp_map

            # Dotted completion `nested.` on freeform file suggests inherited nested fields (`host`, `port`)!
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange",
                            "params": {"textDocument": {"uri": free_child.as_uri(), "version": 3},
                                       "contentChanges": [{"text": "extend free_base.dcf\nthing = val\nnested."}]}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 12, "method": "textDocument/completion",
                            "params": {"textDocument": {"uri": free_child.as_uri()}, "position": {"line": 2, "character": 7}}})
            comp_dot = recv_lsp(proc)
            dot_labels = {it["label"] for it in comp_dot["result"]}
            assert "host" in dot_labels and "port" in dot_labels, dot_labels

            # Hover on `extend shared/some.schema.dcf` in derived.schema.dcf also includes **Resolved schema**!
            assert "**Resolved schema**" in hov_ds["result"]["contents"]["value"], hov_ds

            # Explicit //@schema on the child overrides the inherited //@schema none.
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange",
                            "params": {"textDocument": {"uri": free_child.as_uri(), "version": 4},
                                       "contentChanges": [{"text": "//@schema free_child.schema.dcf\nextend free_base.dcf\nthing = val\n"}]}})
            pub_fc2 = recv_lsp(proc)
            assert any("no rule for key" in diag["message"] for diag in pub_fc2["params"]["diagnostics"]), pub_fc2

            send_lsp(proc, {"jsonrpc": "2.0", "id": 7, "method": "shutdown", "params": None})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
        finally:
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    print("PASS data & schema use (strict) + extend (overlay/override) + schema inheritance + LSP hover previews")


def test_codegen():
    import os
    import shutil

    repo_root = Path(__file__).resolve().parent.parent
    dyn_bin = os.environ.get("DYN", "dyn")
    with tempfile.TemporaryDirectory() as td:
        d = Path(td)
        (d / "common.schema.dcf").write_text(
            "type Method = GET | POST | DELETE\n"
            "/// Shared app port\n"
            "port: u16 = 8080 min 1\n",
            encoding="utf-8",
        )
        schema = d / "app.schema.dcf"
        schema.write_text(
            "use common.schema.dcf\n"
            "/// Service name\n"
            "name: string min 1\n"
            "enabled: bool = true\n"
            "timeout: duration = 5s\n"
            "max_body: size = 4MiB\n"
            "routes: [{\n"
            "  method: Method = GET\n"
            "  path: string\n"
            "}]\n"
            'storage: { kind: "local", path: string } | { kind: "s3", bucket: string, region?: string } | { kind: "memory" }\n'
            "env?: map { string }\n"
            "extra?: any\n",
            encoding="utf-8",
        )

        # 1. Generate Dyn module and compile + run it against real data and invalid data
        dyn_proj = d / "dyn_proj"
        dyn_proj.mkdir()
        shutil.copytree(repo_root / "dyn" / "dcf", dyn_proj / "dcf")
        r_dyn = run(DCF, "gen", "dyn", str(schema), "-o", str(dyn_proj / "config_gen.dyn"), "--root", "AppConfig", "--dcf-import", "dcf")
        assert r_dyn.returncode == 0, f"dcf gen dyn failed:\n{r_dyn.stderr}"

        (dyn_proj / "main.dyn").write_text(
            'use "dcf"\n'
            'use "std/console"\n'
            "\n"
            "fn main() i32 {\n"
            "  region {\n"
            '    src := "name = demo\\nroutes = [{ path = /health }, { method = POST, path = /login }]\\nstorage { kind = s3, bucket = uploads, region = us-east-1 }\\nenv { MODE = prod }\\nextra { k = 42 }\\n"\n'
            "    cfg := parse_app_config(src) catch err {\n"
            '      console.eprintln("parse failed: {}", dcf.format_error(err))\n'
            "      return 1\n"
            "    }\n"
            '    if cfg.name != "demo" || cfg.port != 8080 || !cfg.enabled { return 2 }\n'
            "    if cfg.timeout.ns != 5000000000 || cfg.max_body.bytes != 4194304 { return 3 }\n"
            "    if cfg.routes.len != 2 || cfg.routes[0].method != Method.GET || cfg.routes[1].method != Method.POST { return 4 }\n"
            "    ok_storage := false\n"
            "    case cfg.storage {\n"
            "      AppConfigStorage.S3(s3) => {\n"
            '        ok_storage = s3.bucket == "uploads" && s3.region_ != nil && s3.region_.* == "us-east-1"\n'
            "      }\n"
            "      _ => {}\n"
            "    }\n"
            "    if !ok_storage { return 5 }\n"
            '    if cfg.env == nil || cfg.env.*.len != 1 || cfg.env.*[0].key != "MODE" { return 6 }\n'
            '    if cfg.extra == nil || dcf.int64(dcf.get(cfg.extra, "k")) != 42 { return 7 }\n'
            "\n"
            "    // Unit variant of tagged union\n"
            '    src2 := "name = mem\\nroutes = []\\nstorage { kind = memory }\\n"\n'
            "    cfg2 := parse_app_config(src2) catch err {\n"
            '      console.eprintln("parse2 failed: {}", dcf.format_error(err))\n'
            "      return 8\n"
            "    }\n"
            "    ok_mem := false\n"
            "    case cfg2.storage {\n"
            "      AppConfigStorage.Memory => { ok_mem = true }\n"
            "      _ => {}\n"
            "    }\n"
            "    if !ok_mem { return 9 }\n"
            "\n"
            "    // Invalid config must fail with dcf.Error.Data\n"
            "    rejected := false\n"
            "    for {\n"
            '      _ = parse_app_config("name = bad\\nport = 0\\nroutes = []\\nstorage { kind = memory }\\n") catch err {\n'
            "        case err {\n"
            "          dcf.Error.Data(_) => { rejected = true }\n"
            "          _ => {}\n"
            "        }\n"
            "        break\n"
            "      }\n"
            "      break\n"
            "    }\n"
            "    if !rejected { return 10 }\n"
            '    console.println("DYN_GEN_OK")\n'
            "    return 0\n"
            "  }\n"
            "}\n",
            encoding="utf-8",
        )
        r_vet = subprocess.run([dyn_bin, "vet", str(dyn_proj)], capture_output=True, text=True)
        assert r_vet.returncode == 0, f"generated Dyn vet failed:\nstdout={r_vet.stdout}\nstderr={r_vet.stderr}"
        r_run = subprocess.run([dyn_bin, "run", str(dyn_proj)], capture_output=True, text=True)
        assert r_run.returncode == 0 and "DYN_GEN_OK" in r_run.stdout, f"generated Dyn failed:\nstdout={r_run.stdout}\nstderr={r_run.stderr}"

        # 2. Generate C99 header and compile + run under -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined
        c_proj = d / "c_proj"
        c_proj.mkdir()
        shutil.copy(repo_root / "c" / "dcf.h", c_proj / "dcf.h")
        r_c = run(DCF, "gen", "c", str(schema), "-o", str(c_proj / "app_config.h"), "--prefix", "app")
        assert r_c.returncode == 0, f"dcf gen c failed:\n{r_c.stderr}"

        (c_proj / "main.c").write_text(
            '#define DCF_IMPLEMENTATION\n'
            '#include "dcf.h"\n'
            '#include "app_config.h"\n'
            '#include <assert.h>\n'
            '#include <stdio.h>\n'
            '#include <string.h>\n'
            '\n'
            'int main(void) {\n'
            '  const char *src =\n'
            '    "name = demo\\n"\n'
            '    "routes = [{ path = /health }, { method = POST, path = /login }]\\n"\n'
            '    "storage { kind = s3, bucket = uploads, region = us-east-1 }\\n"\n'
            '    "env { MODE = prod }\\n"\n'
            '    "extra { k = 42 }\\n";\n'
            '  app_config cfg;\n'
            '  dcf_problem prob;\n'
            '  assert(app_parse(src, strlen(src), &cfg, &prob) == DCF_OK);\n'
            '  assert(strcmp(cfg.name, "demo") == 0);\n'
            '  assert(cfg.port == 8080);\n'
            '  assert(cfg.enabled == 1);\n'
            '  assert(cfg.timeout == 5000000000ULL);\n'
            '  assert(cfg.max_body == 4194304ULL);\n'
            '  assert(cfg.routes.count == 2);\n'
            '  assert(cfg.routes.items[0].method == APP_METHOD_GET);\n'
            '  assert(cfg.routes.items[1].method == APP_METHOD_POST);\n'
            '  assert(cfg.storage.tag == APP_CONFIG_STORAGE_S3);\n'
            '  assert(strcmp(cfg.storage.as.s3.bucket, "uploads") == 0);\n'
            '  assert(cfg.storage.as.s3.has_region == 1 && strcmp(cfg.storage.as.s3.region, "us-east-1") == 0);\n'
            '  assert(cfg.has_env == 1 && cfg.env.count == 1 && strcmp(cfg.env.entries[0].key, "MODE") == 0);\n'
            '  assert(cfg.has_extra == 1 && dcf_int64(dcf_get(cfg.extra, "k")) == 42);\n'
            '  app_free(&cfg);\n'
            '\n'
            '  const char *bad = "name = bad\\nport = 0\\nroutes = []\\nstorage { kind = memory }\\n";\n'
            '  assert(app_parse(bad, strlen(bad), &cfg, &prob) == DCF_DATA);\n'
            '  puts("C_GEN_OK");\n'
            '  return 0;\n'
            '}\n',
            encoding="utf-8",
        )
        c_bin = c_proj / "test_c_gen"
        r_cc = subprocess.run(
            ["cc", "-std=c99", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-g", "-fsanitize=address,undefined",
             "-o", str(c_bin), str(c_proj / "main.c"), "-lm"],
            capture_output=True, text=True,
        )
        assert r_cc.returncode == 0, f"compiling generated C99 header failed:\n{r_cc.stderr}"
        r_crun = subprocess.run([str(c_bin)], capture_output=True, text=True)
        assert r_crun.returncode == 0 and "C_GEN_OK" in r_crun.stdout, f"running generated C99 test failed:\n{r_crun.stderr}"

    print("PASS codegen (dcf gen dyn + dcf gen c compiled & executed under ASan/UBSan)")


def test_refs_and_dot_imports():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "stack.schema.dcf").write_text(
            "inputs: { env: string, storage: size, port: u16, enabled: bool }\n"
            "db: { name: string, storage: size, port: u16, flag: bool, price: string }\n",
            encoding="utf-8",
        )
        (root / "base.dcf").write_text(
            "//@schema ./stack.schema.dcf\n"
            "inputs {\n"
            "  env = dev\n"
            "  storage = 20GB\n"
            "  port = 5432\n"
            "  enabled = true\n"
            "}\n"
            "db {\n"
            '  name = $"${inputs.env}-db-${inputs.port}"\n'
            "  storage = $inputs.storage\n"
            "  port = $inputs.port\n"
            "  flag = $inputs.enabled\n"
            '  price = $"$$100-${inputs.env}"\n'
            "}\n",
            encoding="utf-8",
        )
        # Leading `./` unquoted `extend ./base.dcf` + late-bound override cascading into `$inputs.*` and `$"..."`!
        (root / "prod.dcf").write_text(
            "extend ./base.dcf\n"
            "inputs {\n"
            "  env = prod\n"
            "  storage = 200GB\n"
            "  enabled = false\n"
            "}\n",
            encoding="utf-8",
        )

        # Verify both dcf (Dyn) and dcf-c (C99) agree identically on check, json, and resolve!
        for binary in (DCF, DCF_C):
            r_chk = run(binary, "check", str(root / "prod.dcf"))
            assert r_chk.returncode == 0, f"{binary} check prod.dcf failed: {r_chk.stderr}"
            r_js = run(binary, "json", str(root / "prod.dcf"))
            assert r_js.returncode == 0, f"{binary} json prod.dcf failed: {r_js.stderr}"
            data = json.loads(r_js.stdout)
            assert data["db"]["name"] == "prod-db-5432", data
            assert data["db"]["storage"] == 200_000_000_000, data
            assert data["db"]["port"] == 5432, data
            assert data["db"]["flag"] is False, data
            assert data["db"]["price"] == "$100-prod", data

        # Error cases: cycle, unresolved ref, non-scalar interp
        (root / "cycle.dcf").write_text("a = $b\nb = $a\n", encoding="utf-8")
        (root / "missing.dcf").write_text("a = $nope.key\n", encoding="utf-8")
        (root / "nonscalar.dcf").write_text('t { x = 1 }\ns = $"bad ${t}"\n', encoding="utf-8")
        for binary in (DCF, DCF_C):
            assert run(binary, "json", str(root / "cycle.dcf")).returncode != 0
            assert run(binary, "json", str(root / "missing.dcf")).returncode != 0
            assert run(binary, "json", str(root / "nonscalar.dcf")).returncode != 0

    print("PASS refs ($path, $\"...\", late-bound extend ./path, cycle/missing errors across dcf + dcf-c)")


def test_general_unions_and_open_tables():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        schema_src = (
            "type Ingress = {\n"
            "  host: string min 1\n"
            '  path: string = "/"\n'
            "}\n"
            "\n"
            "type CopyStep = {\n"
            '  kind: "copy"\n'
            "  src: string min 1\n"
            "  dst: string min 1\n"
            "}\n"
            "\n"
            "type RunStep = {\n"
            '  kind: "run"\n'
            "  cmd: string min 1\n"
            "}\n"
            "\n"
            "type TableStep = CopyStep | RunStep\n"
            "type Step = string min 1 | TableStep\n"
            "\n"
            "type FlagEntry = {\n"
            "  enabled: bool = true\n"
            "  note?: string\n"
            "}\n"
            "\n"
            'ingress: string min 1 | Ingress = "localhost/"\n'
            "cmd: string min 1 | [string] min 1\n"
            "port: u16 min 1 | string\n"
            "steps?: [Step]\n"
            "meta: {\n"
            '  env: string = "dev"\n'
            "  ...: string min 1\n"
            "}\n"
            "spec: {\n"
            "  kind: string\n"
            "  ...: any\n"
            "}\n"
            "flags?: {\n"
            "  ...: FlagEntry\n"
            "}\n"
        )
        schema_path = root / "app.schema.dcf"
        schema_path.write_text(schema_src, encoding="utf-8")

        # 1. Valid shorthand form (scalars + open table extras + nested union table)
        short_path = root / "short.dcf"
        short_path.write_text(
            "//@schema ./app.schema.dcf\n"
            'cmd = "echo hi"\n'
            "port = 8080\n"
            "steps = [\n"
            '  "apk add curl",\n'
            '  { kind = copy, src = "./app", dst = "/app" },\n'
            '  { kind = run, cmd = "chmod +x /app" },\n'
            "]\n"
            "meta { team = core, region = us-east }\n"
            'spec { kind = postgres, version = "16", storage = 10GiB, replicas = 2 }\n'
            "flags { dark_mode { note = beta } }\n",
            encoding="utf-8",
        )

        # 2. Valid structured form (Ingress table + list cmd + string port)
        full_path = root / "full.dcf"
        full_path.write_text(
            "//@schema ./app.schema.dcf\n"
            'ingress { host = "api.example.com" }\n'
            'cmd = ["sh", "-c", "echo hi"]\n'
            'port = "8080:80"\n'
            "meta { env = prod }\n"
            "spec { kind = redis }\n",
            encoding="utf-8",
        )

        for binary in (DCF, DCF_C):
            r1 = run(binary, "check", str(short_path))
            assert r1.returncode == 0, f"{binary} check short.dcf failed: {r1.stderr}"
            r2 = run(binary, "check", str(full_path))
            assert r2.returncode == 0, f"{binary} check full.dcf failed: {r2.stderr}"

            j1 = run(binary, "json", str(short_path), "--schema", str(schema_path), "--resolve")
            assert j1.returncode == 0, f"{binary} json --resolve short.dcf failed: {j1.stderr}"
            d1 = json.loads(j1.stdout)
            assert d1["ingress"] == "localhost/", d1
            assert d1["meta"]["env"] == "dev" and d1["meta"]["team"] == "core", d1
            assert d1["spec"]["version"] == "16" and d1["spec"]["replicas"] == 2, d1
            assert d1["flags"]["dark_mode"]["enabled"] is True, d1

            j2 = run(binary, "json", str(full_path), "--schema", str(schema_path), "--resolve")
            assert j2.returncode == 0, f"{binary} json --resolve full.dcf failed: {j2.stderr}"
            d2 = json.loads(j2.stdout)
            assert d2["ingress"] == {"host": "api.example.com", "path": "/"}, d2
            assert d2["cmd"] == ["sh", "-c", "echo hi"], d2
            assert d2["port"] == "8080:80", d2

        # 3. Negative data cases (both dcf and dcf-c must reject)
        bad_cases = [
            ("bad_union_kind.dcf", 'ingress = 123\ncmd = "ok"\nport = 80\nmeta {}\nspec { kind = x }\n'),
            ("bad_union_min.dcf", 'cmd = ""\nport = 80\nmeta {}\nspec { kind = x }\n'),
            ("bad_union_list_min.dcf", 'cmd = []\nport = 80\nmeta {}\nspec { kind = x }\n'),
            ("bad_rest_type.dcf", 'cmd = "ok"\nport = 80\nmeta { extra = 123 }\nspec { kind = x }\n'),
            ("bad_rest_min.dcf", 'cmd = "ok"\nport = 80\nmeta { extra = "" }\nspec { kind = x }\n'),
            ("bad_step_tag.dcf", 'cmd = "ok"\nport = 80\nsteps = [{ kind = nope }]\nmeta {}\nspec { kind = x }\n'),
        ]
        for fname, body in bad_cases:
            p = root / fname
            p.write_text("//@schema ./app.schema.dcf\n" + body, encoding="utf-8")
            for binary in (DCF, DCF_C):
                r = run(binary, "check", str(p))
                assert r.returncode != 0, f"{binary} unexpectedly accepted {fname}"

        # 4. Negative schema cases (both dcf and dcf-c must reject)
        bad_schemas = [
            ("dup_kind.schema.dcf", "x: string | string min 1\n"),
            ("map_and_tbl.schema.dcf", "x: map { string } | { a: string }\n"),
            ("untagged_2tbl.schema.dcf", "x: string | { a: string } | { b: string }\n"),
            ("dup_rest.schema.dcf", "a: string\n...: string\n...: any\n"),
        ]
        for fname, body in bad_schemas:
            p = root / fname
            p.write_text(body, encoding="utf-8")
            for binary in (DCF, DCF_C):
                r = run(binary, "schema", str(p))
                assert r.returncode != 0, f"{binary} unexpectedly accepted bad schema {fname}"

        # 5. Root open table + `extend` overriding `...:`
        (root / "base_open.schema.dcf").write_text("name: string\n...: string\n", encoding="utf-8")
        (root / "ext_open.schema.dcf").write_text("extend ./base_open.schema.dcf\n...: any\n", encoding="utf-8")
        (root / "ext_data.dcf").write_text(
            "//@schema ./ext_open.schema.dcf\nname = ok\nextra_num = 42\n", encoding="utf-8"
        )
        for binary in (DCF, DCF_C):
            r = run(binary, "check", str(root / "ext_data.dcf"))
            assert r.returncode == 0, f"{binary} failed extend open table override: {r.stderr}"

        # 6. fmt --schema round-trip + idempotence, schema --resolve, json-schema, init
        f1 = run(DCF, "fmt", "--schema", str(schema_path))
        assert f1.returncode == 0, f"fmt --schema failed: {f1.stderr}"
        assert "...: string min 1" in f1.stdout and "...: any" in f1.stdout, f1.stdout
        assert "string min 1 | Ingress" in f1.stdout, f1.stdout
        fmt_file = root / "formatted.schema.dcf"
        fmt_file.write_text(f1.stdout, encoding="utf-8")
        f2 = run(DCF, "fmt", "--schema", str(fmt_file))
        assert f2.returncode == 0 and f2.stdout == f1.stdout, "fmt --schema not idempotent on Tier 2 syntax"

        res_s = run(DCF, "resolve", str(root / "ext_open.schema.dcf"), "--schema-file")
        assert res_s.returncode == 0 and "...: any" in res_s.stdout, res_s.stdout

        js = run(DCF, "json-schema", str(schema_path))
        assert js.returncode == 0, f"json-schema failed: {js.stderr}"
        jso = json.loads(js.stdout)
        assert jso["properties"]["meta"]["additionalProperties"] == {"type": "string", "minLength": 1}, jso["properties"]["meta"]
        assert jso["properties"]["spec"]["additionalProperties"] is True, jso["properties"]["spec"]
        assert jso["additionalProperties"] is False, jso
        assert len(jso["properties"]["ingress"]["oneOf"]) == 2, jso["properties"]["ingress"]

        init_out = root / "scaffold.dcf"
        ri = run(DCF, "init", str(schema_path), "-o", str(init_out))
        assert ri.returncode == 0, f"dcf init failed: {ri.stderr}"
        sc_text = init_out.read_text(encoding="utf-8")
        assert "variant table (: )" not in sc_text, sc_text
        assert run(DCF, "check", str(init_out)).returncode == 0, f"init output invalid:\n{sc_text}"

        # 7. LSP hover + completion for general unions and open tables
        data_uri = full_path.as_uri()
        sch_uri = schema_path.as_uri()
        lsp_data_src = (
            "//@schema ./app.schema.dcf\n"
            "ingress {\n"
            "  \n"
            "}\n"
            'cmd = "ok"\n'
            "port = 80\n"
            "meta { extra = ok }\n"
            "spec { kind = pg, custom = 123 }\n"
        )
        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            assert recv_lsp(proc)["id"] == 1
            send_lsp(proc, {"jsonrpc": "2.0", "method": "initialized", "params": {}})
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
                "textDocument": {"uri": data_uri, "languageId": "dcf", "version": 1, "text": lsp_data_src}
            }})
            _ = recv_lsp(proc)  # publishDiagnostics
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": data_uri}, "position": {"line": 1, "character": 2}
            }})
            hover_val = recv_lsp(proc)["result"]["contents"]["value"]
            assert "string | Ingress" in hover_val, hover_val
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": data_uri}, "position": {"line": 2, "character": 2}
            }})
            comp_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "host" in comp_labels and "path" in comp_labels, comp_labels
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
                "textDocument": {"uri": sch_uri, "languageId": "dcf", "version": 1, "text": "name: string\n\n"}
            }})
            _ = recv_lsp(proc)  # publishDiagnostics
            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": sch_uri}, "position": {"line": 1, "character": 0}
            }})
            sch_comp_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "...:" in sch_comp_labels, sch_comp_labels
            send_lsp(proc, {"jsonrpc": "2.0", "id": 5, "method": "shutdown", "params": None})
            assert recv_lsp(proc)["id"] == 5
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
            proc.wait(timeout=5)
            assert proc.returncode == 0
        finally:
            if proc.poll() is None:
                proc.kill()

    print("PASS general type unions + open tables (...: TYPE) across dcf, dcf-c, fmt, resolve, json-schema, init, lsp")


def test_fallback_union_and_lsp_narrowing():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        schema_path = root / "resources.schema.dcf"
        schema_path.write_text(
            'type AwsVpc = {\n'
            '  /// Resource kind for AWS VPC\n'
            '  kind: "aws.vpc"\n'
            '  /// IPv4 CIDR block for the VPC\n'
            '  cidr_block: string\n'
            '  enable_dns_hostnames: bool = true\n'
            '  opts?: {\n'
            '    dns_support?: bool\n'
            '  }\n'
            '}\n'
            'type AwsEc2 = {\n'
            '  /// Resource kind for AWS EC2\n'
            '  kind: "aws.ec2_instance"\n'
            '  /// Amazon Machine Image ID\n'
            '  ami: string\n'
            '  instance_type: string = "t3.micro"\n'
            '  opts?: {\n'
            '    monitoring?: bool\n'
            '  }\n'
            '}\n'
            'type GenericResource = {\n'
            '  kind: string min 1\n'
            '  depends_on?: [string]\n'
            '  ...: any\n'
            '}\n'
            'type Resource = AwsVpc | AwsEc2 | GenericResource\n'
            'resources: map { Resource }\n',
            encoding="utf-8",
        )

        # Fallback-first ordering must work identically
        schema_first = root / "fallback_first.schema.dcf"
        schema_first.write_text(
            'type GenericResource = { kind: string min 1, ...: any }\n'
            'type AwsVpc = { kind: "aws.vpc", cidr_block: string }\n'
            'resources: map { GenericResource | AwsVpc }\n',
            encoding="utf-8",
        )

        # Duplicate fallback arm must be rejected by both dcf and dcf-c
        dup_fallback = root / "dup_fallback.schema.dcf"
        dup_fallback.write_text(
            'type A = { kind: "a", x: i64 }\n'
            'type F1 = { kind: string, ...: any }\n'
            'type F2 = { kind: string, ...: any }\n'
            'item: A | F1 | F2\n',
            encoding="utf-8",
        )

        valid_data = root / "valid.dcf"
        valid_data.write_text(
            '//@schema ./resources.schema.dcf\n'
            'resources {\n'
            '  vpc {\n'
            '    kind = "aws.vpc"\n'
            '    cidr_block = "10.0.0.0/16"\n'
            '  }\n'
            '  web {\n'
            '    kind = "aws.ec2_instance"\n'
            '    ami = "ami-12345"\n'
            '  }\n'
            '  custom {\n'
            '    kind = "acme.widget"\n'
            '    size = 42\n'
            '    nested { ok = true }\n'
            '  }\n'
            '}\n',
            encoding="utf-8",
        )

        bad_known = root / "bad_known.dcf"
        bad_known.write_text(
            '//@schema ./resources.schema.dcf\n'
            'resources {\n'
            '  vpc {\n'
            '    kind = "aws.vpc"\n'
            '    cidr = "10.0.0.0/16"\n'
            '  }\n'
            '}\n',
            encoding="utf-8",
        )

        bad_empty_tag = root / "bad_empty_tag.dcf"
        bad_empty_tag.write_text(
            '//@schema ./resources.schema.dcf\n'
            'resources {\n'
            '  custom {\n'
            '    kind = ""\n'
            '  }\n'
            '}\n',
            encoding="utf-8",
        )

        bad_int_tag = root / "bad_int_tag.dcf"
        bad_int_tag.write_text(
            '//@schema ./resources.schema.dcf\n'
            'resources {\n'
            '  custom {\n'
            '    kind = 42\n'
            '  }\n'
            '}\n',
            encoding="utf-8",
        )

        for label, exe in [("dcf", DCF), ("dcf-c", DCF_C)]:
            r_ok = run(exe, "check", str(valid_data))
            assert r_ok.returncode == 0, f"{label} rejected valid fallback union:\n{r_ok.stderr}"

            r_ff = run(exe, "check", str(valid_data), "--schema", str(schema_first))
            assert r_ff.returncode == 0, f"{label} rejected fallback-first union:\n{r_ff.stderr}"

            r_bad_known = run(exe, "check", str(bad_known))
            assert r_bad_known.returncode != 0, f"{label} swallowed typo in known variant into fallback!"
            assert "cidr_block" in r_bad_known.stderr or "cidr" in r_bad_known.stderr, r_bad_known.stderr

            r_bad_empty = run(exe, "check", str(bad_empty_tag))
            assert r_bad_empty.returncode != 0, f"{label} accepted empty kind against min 1"

            r_bad_int = run(exe, "check", str(bad_int_tag))
            assert r_bad_int.returncode != 0, f"{label} accepted integer kind against string"

            r_dup = run(exe, "check", str(valid_data), "--schema", str(dup_fallback))
            assert r_dup.returncode != 0, f"{label} accepted duplicate fallback arm!"

            # Resolve must apply defaults from the matched tagged variant
            r_res = run(exe, "json", str(valid_data), "--schema", str(schema_path), "--resolve")
            assert r_res.returncode == 0, f"{label} resolve failed:\n{r_res.stderr}"
            doc = json.loads(r_res.stdout)
            assert doc["resources"]["vpc"]["enable_dns_hostnames"] is True, doc
            assert doc["resources"]["web"]["instance_type"] == "t3.micro", doc
            assert doc["resources"]["custom"]["size"] == 42, doc

        # Codegen on fallback union must succeed without empty variant names
        r_gdyn = run(DCF, "gen", "dyn", str(schema_path), "--root", "Stack")
        assert r_gdyn.returncode == 0 and "GenericResource" in r_gdyn.stdout, r_gdyn.stderr
        r_gc = run(DCF, "gen", "c", str(schema_path), "--root", "Stack")
        assert r_gc.returncode == 0 and "generic_resource" in r_gc.stdout, r_gc.stderr

        # LSP tag_key narrowing: completion (keys, kind values, nested tables) + hover
        lsp_path = root / "lsp_stack.dcf"
        lsp_src = (
            '//@schema ./resources.schema.dcf\n'
            'resources {\n'
            '  vpc {\n'
            '    kind = "aws.vpc"\n'
            '    cidr_block = "10.0.0.0/16"\n'
            '    \n'
            '    opts {\n'
            '      \n'
            '    }\n'
            '  }\n'
            '  web {\n'
            '    kind = "aws.ec2_instance"\n'
            '    ami = "ami-999"\n'
            '    \n'
            '    opts {\n'
            '      \n'
            '    }\n'
            '  }\n'
            '  custom {\n'
            '    kind = "acme.widget"\n'
            '    \n'
            '  }\n'
            '}\n'
        )
        lsp_path.write_text(lsp_src, encoding="utf-8")
        lsp_uri = lsp_path.as_uri()

        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            assert recv_lsp(proc)["id"] == 1
            send_lsp(proc, {"jsonrpc": "2.0", "method": "initialized", "params": {}})
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
                "textDocument": {"uri": lsp_uri, "languageId": "dcf", "version": 1, "text": lsp_src}
            }})
            _ = recv_lsp(proc)  # publishDiagnostics

            # 1. Keys inside vpc (line 5) -> AwsVpc fields only
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 5, "character": 4}
            }})
            vpc_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "cidr_block" in vpc_labels and "enable_dns_hostnames" in vpc_labels, vpc_labels
            assert "ami" not in vpc_labels and "instance_type" not in vpc_labels, vpc_labels

            # 2. Nested opts inside vpc (line 7) -> dns_support, NOT monitoring
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 7, "character": 6}
            }})
            vpc_opts = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "dns_support" in vpc_opts and "monitoring" not in vpc_opts, vpc_opts

            # 3. Keys inside web (line 13) -> AwsEc2 fields only
            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 13, "character": 4}
            }})
            web_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "ami" in web_labels and "instance_type" in web_labels, web_labels
            assert "cidr_block" not in web_labels and "enable_dns_hostnames" not in web_labels, web_labels

            # 4. Nested opts inside web (line 15) -> monitoring, NOT dns_support
            send_lsp(proc, {"jsonrpc": "2.0", "id": 5, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 15, "character": 6}
            }})
            web_opts = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "monitoring" in web_opts and "dns_support" not in web_opts, web_opts

            # 5. Keys inside custom (line 20) -> GenericResource fields only
            send_lsp(proc, {"jsonrpc": "2.0", "id": 6, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 20, "character": 4}
            }})
            custom_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "depends_on" in custom_labels, custom_labels
            assert "cidr_block" not in custom_labels and "ami" not in custom_labels, custom_labels

            # 6. Value completion on `kind = ` (line 3, col 11) -> ALL known literal kinds!
            send_lsp(proc, {"jsonrpc": "2.0", "id": 7, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 3, "character": 11}
            }})
            kind_vals = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "aws.vpc" in kind_vals and "aws.ec2_instance" in kind_vals, kind_vals

            # 7. Hover on cidr_block (line 4) and ami (line 12) shows variant-specific docs
            send_lsp(proc, {"jsonrpc": "2.0", "id": 8, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 4, "character": 6}
            }})
            h_vpc = recv_lsp(proc)["result"]["contents"]["value"]
            assert "IPv4 CIDR block for the VPC" in h_vpc, h_vpc

            send_lsp(proc, {"jsonrpc": "2.0", "id": 9, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 12, "character": 5}
            }})
            h_ec2 = recv_lsp(proc)["result"]["contents"]["value"]
            assert "Amazon Machine Image ID" in h_ec2, h_ec2

            # 8. Hover on //@schema shows root fields BEFORE type aliases
            send_lsp(proc, {"jsonrpc": "2.0", "id": 11, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": lsp_uri}, "position": {"line": 0, "character": 12}
            }})
            h_sch = recv_lsp(proc)["result"]["contents"]["value"]
            assert "resources:" in h_sch and "type AwsVpc" in h_sch, h_sch
            assert h_sch.index("resources:") < h_sch.index("type AwsVpc"), h_sch

            # 9. $path and ${...} reference completion
            ref_path = root / "lsp_refs.dcf"
            ref_src = (
                'inputs {\n'
                '  region = "us-east-1"\n'
                '}\n'
                'locals {\n'
                '  servers {\n'
                '    web { size = "t3.small" }\n'
                '  }\n'
                '}\n'
                'resources {\n'
                '  vpc { cidr_block = "10.0.0.0/16" }\n'
                '  srv {\n'
                '    for_each = $locals.\n'
                '  }\n'
                '}\n'
            )
            ref_path.write_text(ref_src, encoding="utf-8")
            ref_uri = ref_path.as_uri()
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
                "textDocument": {"uri": ref_uri, "languageId": "dcf", "version": 1, "text": ref_src}
            }})
            _ = recv_lsp(proc)  # publishDiagnostics

            send_lsp(proc, {"jsonrpc": "2.0", "id": 12, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 11, "character": 23}
            }})
            loc_items = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "servers" in loc_items, loc_items

            ref_src2 = (
                'inputs {\n'
                '  region = "us-east-1"\n'
                '}\n'
                'locals {\n'
                '  servers {\n'
                '    web { size = "t3.small" }\n'
                '  }\n'
                '}\n'
                'resources {\n'
                '  vpc { cidr_block = "10.0.0.0/16" }\n'
                '  srv {\n'
                '    for_each = $locals.servers\n'
                '    reg = "${input.}"\n'
                '    net = "${ref.}"\n'
                '  }\n'
                '}\n'
            )
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
                "textDocument": {"uri": ref_uri, "version": 2},
                "contentChanges": [{"text": ref_src2}],
            }})
            _ = recv_lsp(proc)  # publishDiagnostics

            send_lsp(proc, {"jsonrpc": "2.0", "id": 13, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 12, "character": 19}
            }})
            inp_items = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "region" in inp_items, inp_items

            send_lsp(proc, {"jsonrpc": "2.0", "id": 14, "method": "textDocument/completion", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 13, "character": 17}
            }})
            ref_items = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "vpc" in ref_items, ref_items

            # 10. Hover, Go-to-Definition, and broken-ref warning diagnostics on $path and ${ref.*} / ${input.*}
            ref_src3 = (
                'inputs {\n'
                '  region = "us-east-1"\n'
                '}\n'
                'locals {\n'
                '  servers {\n'
                '    web { size = "t3.small" }\n'
                '  }\n'
                '}\n'
                'resources {\n'
                '  vpc { cidr_block = "10.0.0.0/16" }\n'
                '  srv {\n'
                '    for_each = $locals.servers\n'
                '    reg = "${input.region}"\n'
                '    net = "${ref.vpc.vpc_id}"\n'
                '    bad = "${ref.ghost.id}"\n'
                '  }\n'
                '}\n'
            )
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
                "textDocument": {"uri": ref_uri, "version": 3},
                "contentChanges": [{"text": ref_src3}],
            }})
            diag_msg = recv_lsp(proc)  # publishDiagnostics
            diag_texts = [d["message"] for d in diag_msg["params"]["diagnostics"]]
            assert any('unknown resource reference "ghost"' in m for m in diag_texts), diag_texts

            # Hover on $locals.servers (line 11, col 24)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 15, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 11, "character": 24}
            }})
            h_loc = recv_lsp(proc)["result"]["contents"]["value"]
            assert "t3.small" in h_loc, h_loc

            # Hover on ${ref.vpc.vpc_id} (line 13, col 19)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 16, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 13, "character": 19}
            }})
            h_ref = recv_lsp(proc)["result"]["contents"]["value"]
            assert "10.0.0.0/16" in h_ref, h_ref

            # Go-to-definition on $locals.servers -> line 4 (`servers {`)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 17, "method": "textDocument/definition", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 11, "character": 24}
            }})
            def_loc = recv_lsp(proc)["result"]
            assert def_loc["range"]["start"]["line"] == 4, def_loc

            # Go-to-definition on ${ref.vpc.vpc_id} -> line 9 (`vpc {`)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 18, "method": "textDocument/definition", "params": {
                "textDocument": {"uri": ref_uri}, "position": {"line": 13, "character": 19}
            }})
            def_ref = recv_lsp(proc)["result"]
            assert def_ref["range"]["start"]["line"] == 9, def_ref

            # 11. Find All References & Safe Rename on resources, inputs, locals, and depends_on
            ref_src4 = (
                'inputs {\n'
                '  region = "us-east-1"\n'
                '}\n'
                'locals {\n'
                '  servers {\n'
                '    web { size = "t3.small" }\n'
                '  }\n'
                '}\n'
                'resources {\n'
                '  vpc { cidr_block = "10.0.0.0/16" }\n'
                '  srv {\n'
                '    depends_on = [vpc]\n'
                '    for_each = $locals.servers\n'
                '    reg = "${input.region}"\n'
                '    net = "${ref.vpc.vpc_id}"\n'
                '  }\n'
                '}\n'
            )
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
                "textDocument": {"uri": ref_uri, "version": 4},
                "contentChanges": [{"text": ref_src4}],
            }})
            _ = recv_lsp(proc)  # publishDiagnostics

            # References from `vpc` declaration (line 9, col 3): decl + depends_on (line 11) + ${ref.vpc.vpc_id} (line 14)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 19, "method": "textDocument/references", "params": {
                "textDocument": {"uri": ref_uri},
                "position": {"line": 9, "character": 3},
                "context": {"includeDeclaration": True},
            }})
            vpc_refs = recv_lsp(proc)["result"]
            vpc_lines = sorted(r["range"]["start"]["line"] for r in vpc_refs)
            assert vpc_lines == [9, 11, 14], vpc_refs

            # Rename `vpc` -> `main_vpc` from `${ref.vpc.vpc_id}` usage (line 14, col 19)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 20, "method": "textDocument/rename", "params": {
                "textDocument": {"uri": ref_uri},
                "position": {"line": 14, "character": 19},
                "newName": "main_vpc",
            }})
            ren_ws = recv_lsp(proc)["result"]
            edits = ren_ws["changes"][ref_uri]
            assert sorted(e["range"]["start"]["line"] for e in edits) == [9, 11, 14], edits
            assert all(e["newText"] == "main_vpc" for e in edits), edits

            # Rename `$locals.servers` -> `nodes` (line 12, col 24)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 21, "method": "textDocument/rename", "params": {
                "textDocument": {"uri": ref_uri},
                "position": {"line": 12, "character": 24},
                "newName": "nodes",
            }})
            loc_edits = recv_lsp(proc)["result"]["changes"][ref_uri]
            assert sorted(e["range"]["start"]["line"] for e in loc_edits) == [4, 12], loc_edits

            # 12. `${module.*}` completion, hover, definition, references, rename, and unknown-module warning
            mod_src = (
                'modules {\n'
                '  net { source = "./vpc.dcf", cidr = "10.0.0.0/16" }\n'
                '}\n'
                'resources {\n'
                '  app {\n'
                '    subnet = "${module.net.subnet_id}"\n'
                '    bad = "${module.missing.id}"\n'
                '  }\n'
                '}\n'
            )
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
                "textDocument": {"uri": ref_uri, "version": 5},
                "contentChanges": [{"text": mod_src}],
            }})
            mod_diags = [d["message"] for d in recv_lsp(proc)["params"]["diagnostics"]]
            assert any('unknown module reference "missing"' in m for m in mod_diags), mod_diags

            send_lsp(proc, {"jsonrpc": "2.0", "id": 22, "method": "textDocument/rename", "params": {
                "textDocument": {"uri": ref_uri},
                "position": {"line": 5, "character": 24},
                "newName": "network",
            }})
            mod_edits = recv_lsp(proc)["result"]["changes"][ref_uri]
            assert sorted(e["range"]["start"]["line"] for e in mod_edits) == [1, 5], mod_edits

            send_lsp(proc, {"jsonrpc": "2.0", "id": 10, "method": "shutdown", "params": None})
            assert recv_lsp(proc)["id"] == 10
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
            proc.wait(timeout=5)
            assert proc.returncode == 0
        finally:
            if proc.poll() is None:
                proc.kill()

    print("PASS discriminated union fallback open arm + LSP tag_key narrowing (dcf + dcf-c)")


def test_fragment_schemas_and_reverse_use_lsp():
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        (root / "stack.schema.dcf").write_text(
            "type Res = {\n"
            "  kind: string\n"
            "  host: string\n"
            "  port?: u16\n"
            "}\n"
            "resources: map { Res }\n"
            "policies?: {\n"
            "  strict: bool = false\n"
            "}\n",
            encoding="utf-8",
        )
        (root / "stack.dcf").write_text(
            "//@schema ./stack.schema.dcf\n"
            "resources {\n"
            "  use ./edge.dcf\n"
            "  web {\n"
            "    extend ./base_web.dcf\n"
            "    host = \"10.0.0.2\"\n"
            "  }\n"
            "}\n"
            "policies {\n"
            "  use ./policies.dcf\n"
            "}\n",
            encoding="utf-8",
        )
        base_web = root / "base_web.dcf"
        base_web.write_text(
            "kind = web\n"
            "host = \"10.0.0.2\"\n",
            encoding="utf-8",
        )
        # Fragment WITHOUT //@schema (relies on LSP reverse-use inference)
        edge_file = root / "edge.dcf"
        edge_file.write_text(
            "fw {\n"
            "  kind = firewall\n"
            "  host = \"10.0.0.1\"\n"
            "  bad_key = 99\n"
            "}\n",
            encoding="utf-8",
        )
        # Explicit fragment pointer //@schema ./stack.schema.dcf#policies
        pol_file = root / "policies.dcf"
        pol_file.write_text(
            "//@schema ./stack.schema.dcf#policies\n"
            "strict = true\n",
            encoding="utf-8",
        )
        bad_pol = root / "bad_policies.dcf"
        bad_pol.write_text(
            "//@schema ./stack.schema.dcf#policies\n"
            "unknown_flag = true\n",
            encoding="utf-8",
        )

        # CLI checks with explicit #fragment
        res_ok = run(DCF, "check", str(pol_file))
        assert res_ok.returncode == 0, res_ok.stderr
        res_bad = run(DCF, "check", str(bad_pol))
        assert res_bad.returncode != 0 and "unknown_flag" in res_bad.stderr, res_bad.stderr
        res_cli = run(DCF, "check", "--schema", f"{root / 'stack.schema.dcf'}#resources", str(edge_file))
        assert res_cli.returncode != 0 and "bad_key" in res_cli.stderr, res_cli.stderr

        # LSP reverse-use inference on edge.dcf (no //@schema line!)
        proc = subprocess.Popen(
            [DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE
        )
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            _ = recv_lsp(proc)
            edge_uri = edge_file.as_uri()
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": edge_uri, "languageId": "dcf", "version": 1, "text": edge_file.read_text()}},
            })
            diags = recv_lsp(proc)["params"]["diagnostics"]
            assert any("bad_key" in d["message"] for d in diags), diags

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 2,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": edge_uri}, "position": {"line": 2, "character": 2}},
            })
            labels = [it["label"] for it in recv_lsp(proc)["result"]]
            assert "port" in labels and "host" in labels, labels

            # Reverse-extend inference on base_web.dcf (no //@schema line, imported via `extend` inside `resources.web`)
            bw_uri = base_web.as_uri()
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": bw_uri, "languageId": "dcf", "version": 1, "text": base_web.read_text()}},
            })
            bw_diags = recv_lsp(proc)["params"]["diagnostics"]
            assert len(bw_diags) == 0, bw_diags
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 22,
                "method": "textDocument/completion",
                "params": {"textDocument": {"uri": bw_uri}, "position": {"line": 1, "character": 0}},
            })
            bw_labels = [it["label"] for it in recv_lsp(proc)["result"]]
            assert "port" in bw_labels and "host" in bw_labels, bw_labels

            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "shutdown", "params": None})
            assert recv_lsp(proc)["id"] == 3
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
            proc.wait(timeout=5)
            assert proc.returncode == 0
        finally:
            if proc.poll() is None:
                proc.kill()

    print("PASS fragment schemas (//@schema path#subpath) + LSP reverse-use inference")


def test_security_and_bug_regressions():
    import os
    import shutil
    repo_root = Path(__file__).resolve().parent.parent

    with tempfile.TemporaryDirectory(prefix="dcf-reg-") as tmp:
        d = Path(tmp)

        # 1. dcf fmt must NOT add 2 spaces to multi-line """ strings and must be idempotent.
        blk = d / "block.dcf"
        blk.write_text('desc = """\nhello\n  indented\n\nworld\n"""\n', encoding="utf-8")
        j_before = run(DCF, "json", str(blk), "--typed").stdout
        rf1 = run(DCF, "fmt", str(blk))
        assert rf1.returncode == 0, rf1.stderr
        blk1 = d / "block1.dcf"
        blk1.write_text(rf1.stdout, encoding="utf-8")
        j_after1 = run(DCF, "json", str(blk1), "--typed").stdout
        assert j_before == j_after1, f"fmt corrupted block string:\n{j_before}\nvs\n{j_after1}\nformatted:\n{rf1.stdout}"
        assert run(DCF, "fmt", "--check", str(blk1)).returncode == 0, f"block fmt not idempotent:\n{rf1.stdout}"

        # 2. dcf fmt must preserve $ref and $"..." without expanding them.
        refs = d / "refs.dcf"
        refs.write_text('host = localhost\nurl = $"http://${host}:8080"\ncopy = $host\n', encoding="utf-8")
        r_refs = run(DCF, "fmt", str(refs))
        assert r_refs.returncode == 0, r_refs.stderr
        assert '$host' in r_refs.stdout and '$"http://${host}:8080"' in r_refs.stdout, f"fmt expanded refs:\n{r_refs.stdout}"

        # 3. dcf fmt and dcf resolve --schema-file: quote alias-colliding choices, single choices, bool choices, no duplicate alias limits.
        sch_edge = d / "edge.schema.dcf"
        sch_edge.write_text(
            'type Port = u16 min 1 max 65535\n'
            'type Mode = "Port" | dev\n'
            'p: Port\n'
            'single: "only"\n'
            'flag: true | false\n'
            'm: Mode\n',
            encoding="utf-8",
        )
        for cmd_args in (["fmt", "--schema", str(sch_edge)], ["resolve", "--schema-file", str(sch_edge)]):
            ro = run(DCF, *cmd_args)
            assert ro.returncode == 0, f"{cmd_args} failed: {ro.stderr}"
            out_file = d / f"out_{cmd_args[0]}.schema.dcf"
            out_file.write_text(ro.stdout, encoding="utf-8")
            rc = run(DCF, "schema", str(out_file))
            assert rc.returncode == 0, f"{cmd_args} emitted invalid schema:\n{ro.stdout}\nerr: {rc.stderr}"

        # 4. dcf init caps huge min constraints (no OOM/hang) and slices UTF-8 on codepoint boundary.
        dos_sch = d / "init_dos.schema.dcf"
        dos_sch.write_text(
            'big_s: string min 9999999999\n'
            'big_l: [string min 9999999] min 9999999\n'
            '"日本語キー": string max 3\n',
            encoding="utf-8",
        )
        ri = run(DCF, "init", str(dos_sch))
        assert ri.returncode == 0, ri.stderr
        assert len(ri.stdout) < 100000, f"init output unexpectedly huge: {len(ri.stdout)}"
        ri.stdout.encode("utf-8")  # valid UTF-8

        # 5. dcf prefixes set/rm rejects invalid names, quotes special paths, aborts on corrupt file.
        fake_cfg = d / "cfg"
        env_p = os.environ.copy()
        env_p["XDG_CONFIG_HOME"] = str(fake_cfg)
        bad_p = subprocess.run([DCF, "prefixes", "set", "../evil", "/tmp"], env=env_p, capture_output=True, text=True)
        assert bad_p.returncode != 0, "invalid prefix name must be rejected"
        weird_dir = str(d / 'dir with "quote" and \\slash')
        ok_p = subprocess.run([DCF, "prefixes", "set", "good_1", weird_dir], env=env_p, capture_output=True, text=True)
        assert ok_p.returncode == 0, ok_p.stderr
        reg_file = fake_cfg / "dcf" / "prefixes.dcf"
        assert run(DCF, "check", str(reg_file)).returncode == 0, f"prefixes.dcf invalid:\n{reg_file.read_text()}"
        reg_file.write_text("corrupt = = =\n", encoding="utf-8")
        corrupt_p = subprocess.run([DCF, "prefixes", "set", "other", "/tmp"], env=env_p, capture_output=True, text=True)
        assert corrupt_p.returncode != 0, "corrupt prefixes.dcf must abort instead of wiping"
        assert "corrupt = = =" in reg_file.read_text(encoding="utf-8"), "corrupt prefixes.dcf was wiped!"

        # 6. dcf gen c + dcf gen dyn: non-string one_of, untagged union, open table, has_<name> collision, C99 trigraphs/controls.
        gen_sch = d / "gen_edge.schema.dcf"
        gen_sch.write_text(
            'level: 1 | 2 | 3 = 2\n'
            'flag: true | false = true\n'
            'target: string min 1 | i32\n'
            'has_foo: i32 = 7\n'
            'foo?: i32\n'
            'trigraph: string = "a??/b\\u{01}a"\n'
            'open: { fixed: string, ...: any }\n',
            encoding="utf-8",
        )
        c_dir = d / "c_edge"
        c_dir.mkdir()
        shutil.copy(repo_root / "c" / "dcf.h", c_dir / "dcf.h")
        rgc = run(DCF, "gen", "c", str(gen_sch), "-o", str(c_dir / "edge.h"), "--prefix", "edge")
        assert rgc.returncode == 0, rgc.stderr
        (c_dir / "main.c").write_text(
            '#define DCF_IMPLEMENTATION\n'
            '#include "dcf.h"\n'
            '#include "edge.h"\n'
            '#include <assert.h>\n'
            '#include <stdio.h>\n'
            '#include <string.h>\n'
            'int main(void) {\n'
            '  const char *s1 = "level = 3\\nflag = false\\ntarget = 42\\nfoo = 9\\nopen { fixed = ok, extra = 123 }\\n";\n'
            '  edge_config cfg;\n'
            '  dcf_problem prob;\n'
            '  assert(edge_parse(s1, strlen(s1), &cfg, &prob) == DCF_OK);\n'
            '  assert(cfg.level == EDGE_CONFIG_LEVEL_F_3);\n'
            '  assert(cfg.flag == EDGE_CONFIG_FLAG_FALSE);\n'
            '  assert(cfg.target.tag == EDGE_CONFIG_TARGET_I32 && cfg.target.as.i32 == 42);\n'
            '  assert(cfg.has_foo == 7 && cfg.has_foo2 == 1 && cfg.foo == 9);\n'
            '  assert(strcmp(cfg.trigraph, "a?\\?/b\\001a") == 0);\n'
            '  edge_free(&cfg);\n'
            '  puts("C_EDGE_OK");\n'
            '  return 0;\n'
            '}\n',
            encoding="utf-8",
        )
        r_cc = subprocess.run(
            ["cc", "-std=c99", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-g", "-fsanitize=address,undefined",
             "-o", str(c_dir / "test_edge"), str(c_dir / "main.c"), "-lm"],
            capture_output=True, text=True,
        )
        assert r_cc.returncode == 0, f"compiling generated C edge header failed:\n{r_cc.stderr}"
        r_cr = subprocess.run([str(c_dir / "test_edge")], capture_output=True, text=True)
        assert r_cr.returncode == 0 and "C_EDGE_OK" in r_cr.stdout, r_cr.stderr

        # Also test dcf gen dyn on the same edge schema!
        dyn_bin = os.environ.get("DYN") or shutil.which("dyn")
        if dyn_bin:
            dyn_dir = d / "dyn_edge"
            dyn_dir.mkdir()
            rgd = run(DCF, "gen", "dyn", str(gen_sch), "-o", str(dyn_dir / "edge.dyn"), "--dcf-import", "dcf")
            assert rgd.returncode == 0, rgd.stderr
            shutil.copytree(repo_root / "dyn" / "dcf", dyn_dir / "dcf")
            (dyn_dir / "main.dyn").write_text(
                'use "std/console"\n'
                'fn main() i32 {\n'
                '  region {\n'
                '    cfg := parse_config("level = 3\\nflag = false\\ntarget = 42\\nfoo = 9\\nopen { fixed = ok, extra = 123 }\\n") catch err {\n'
                '      console.eprintln("err: {}", dcf.format_error(err))\n'
                '      return 1\n'
                '    }\n'
                '    if cfg.level != ConfigLevel.V3 { return 2 }\n'
                '    if cfg.flag != ConfigFlag.False { return 3 }\n'
                '    if cfg.has_foo != 7 || cfg.foo == nil || cfg.foo.* != 9 { return 4 }\n'
                '    console.println("DYN_EDGE_OK")\n'
                '    return 0\n'
                '  }\n'
                '}\n',
                encoding="utf-8",
            )
            r_db = subprocess.run([dyn_bin, "run", str(dyn_dir)], capture_output=True, text=True)
            assert r_db.returncode == 0 and "DYN_EDGE_OK" in r_db.stdout, f"generated Dyn edge module failed:\n{r_db.stdout}\n{r_db.stderr}"

        # 7. LSP security, quick-fix, framing, UTF-16, and bounds regressions.
        ws = d / "ws"
        ws.mkdir()
        outside = d / "secret.schema.dcf"
        outside.write_text("secret_key: string\n", encoding="utf-8")
        (ws / "app.schema.dcf").write_text("db: { host: string, port: u16 }\n", encoding="utf-8")
        data_file = ws / "app.dcf"
        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            # Send lowercase content-length with extra whitespace.
            init_body = json.dumps({
                "jsonrpc": "2.0", "id": 1, "method": "initialize",
                "params": {"rootUri": ws.as_uri(), "capabilities": {}},
            }).encode("utf-8")
            proc.stdin.write(f"content-length:   {len(init_body)}  \r\n\r\n".encode("ascii") + init_body)
            proc.stdin.flush()
            resp = recv_lsp(proc)
            assert resp["id"] == 1 and resp["result"]["capabilities"]["positionEncoding"] == "utf-16", resp

            # Path traversal outside workspace must be blocked in //@schema.
            esc_uri = (ws / "esc.dcf").as_uri()
            send_lsp(proc, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": esc_uri, "text": "//@schema ../secret.schema.dcf\nsecret_key = x\n"}},
            })
            pub = recv_lsp(proc)
            assert any("escapes workspace root" in x["message"] for x in pub["params"]["diagnostics"]), pub

            # Directory completion with ../ escaping workspace must return empty.
            send_lsp(proc, {
                "jsonrpc": "2.0", "id": 2, "method": "textDocument/completion",
                "params": {"textDocument": {"uri": esc_uri}, "position": {"line": 0, "character": 13}},
            })
            comp_res = recv_lsp(proc)["result"]
            assert comp_res == [], f"expected empty completion on ../ escape, got {comp_res}"

            # Huge line number (usize::MAX) must not crash or wrap.
            send_lsp(proc, {
                "jsonrpc": "2.0", "id": 3, "method": "textDocument/hover",
                "params": {"textDocument": {"uri": esc_uri}, "position": {"line": 18446744073709551615, "character": 0}},
            })
            assert recv_lsp(proc)["id"] == 3

            # Quick-Fix 2 on single-line `{ host = localhost }` must preserve `host = localhost`!
            qf_uri = data_file.as_uri()
            send_lsp(proc, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": qf_uri, "text": "//@schema app.schema.dcf\ndb = { host = localhost }\n"}},
            })
            pub2 = recv_lsp(proc)
            diags2 = pub2["params"]["diagnostics"]
            assert any('missing required key "port"' in x["message"] for x in diags2), diags2
            send_lsp(proc, {
                "jsonrpc": "2.0", "id": 4, "method": "textDocument/codeAction",
                "params": {
                    "textDocument": {"uri": qf_uri},
                    "range": {"start": {"line": 1, "character": 0}, "end": {"line": 1, "character": 25}},
                    "context": {"diagnostics": diags2},
                },
            })
            acts = recv_lsp(proc)["result"]
            port_acts = [a for a in acts if 'port' in a["title"]]
            assert port_acts, acts
            new_text = port_acts[0]["edit"]["changes"][qf_uri][0]["newText"]
            assert "host = localhost" in new_text and "port =" in new_text, f"Quick-Fix 2 wiped existing field:\n{new_text}"

            # Schema modifier completion must NOT suggest removed `required`.
            sch_uri = (ws / "app.schema.dcf").as_uri()
            send_lsp(proc, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": sch_uri, "text": "x: string \n"}},
            })
            _ = recv_lsp(proc)
            send_lsp(proc, {
                "jsonrpc": "2.0", "id": 5, "method": "textDocument/completion",
                "params": {"textDocument": {"uri": sch_uri}, "position": {"line": 0, "character": 10}},
            })
            mod_labels = {item["label"] for item in recv_lsp(proc)["result"]}
            assert "min" in mod_labels and "required" not in mod_labels, mod_labels

            send_lsp(proc, {"jsonrpc": "2.0", "id": 6, "method": "shutdown", "params": None})
            assert recv_lsp(proc)["id"] == 6
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
            proc.wait(timeout=5)
            assert proc.returncode == 0
        finally:
            if proc.poll() is None:
                proc.kill()

        # Registered $prefix schemas may use relative `../` imports inside the prefix root
        # even when LSP has a different workspace rootUri, while still blocking escapes above it.
        pfx_dir = ws.parent / "prefix_schemas"
        (pfx_dir / "sub").mkdir(parents=True)
        (pfx_dir / "meta.schema.dcf").write_text("label?: string\n", encoding="utf-8")
        (pfx_dir / "sub" / "item.schema.dcf").write_text(
            "type Item = {\n  use ../meta.schema.dcf\n  kind: \"demo.item\"\n  size?: int\n}\n",
            encoding="utf-8",
        )
        (pfx_dir / "stack.schema.dcf").write_text(
            "use ./sub/item.schema.dcf\nitems?: map { Item }\n",
            encoding="utf-8",
        )
        pfx_data = ws / "pfx.dcf"
        pfx_src = "//@schema $demo/stack\nitems {\n  one {\n    kind = \"demo.item\"\n    \n  }\n}\n"
        pfx_data.write_text(pfx_src, encoding="utf-8")
        proc2 = subprocess.Popen(
            [DCF, "lsp", "--schema-prefix", f"demo={pfx_dir}"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        try:
            send_lsp(proc2, {
                "jsonrpc": "2.0", "id": 1, "method": "initialize",
                "params": {"rootUri": ws.as_uri(), "capabilities": {}},
            })
            assert recv_lsp(proc2)["id"] == 1
            send_lsp(proc2, {"jsonrpc": "2.0", "method": "initialized", "params": {}})
            send_lsp(proc2, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": pfx_data.as_uri(), "text": pfx_src}},
            })
            pub_pfx = recv_lsp(proc2)
            assert pub_pfx["params"]["diagnostics"] == [], pub_pfx
            send_lsp(proc2, {
                "jsonrpc": "2.0", "id": 2, "method": "textDocument/completion",
                "params": {"textDocument": {"uri": pfx_data.as_uri()}, "position": {"line": 4, "character": 4}},
            })
            pfx_labels = {item["label"] for item in recv_lsp(proc2)["result"]}
            assert "size" in pfx_labels and "label" in pfx_labels, pfx_labels

            # Unregistered $prefix traversal must NEVER fall back to relative resolution or bypass workspace sandbox.
            bad_pfx_uri = (ws / "bad_pfx.dcf").as_uri()
            send_lsp(proc2, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": bad_pfx_uri, "text": "//@schema $unregistered/../../secret.schema.dcf\nsecret_key = x\n"}},
            })
            pub_bad_pfx = recv_lsp(proc2)
            assert any("escapes workspace root" in x["message"] for x in pub_bad_pfx["params"]["diagnostics"]), pub_bad_pfx

            # Registered $prefix traversal outside prefix dir must also be blocked.
            bad_pfx2_uri = (ws / "bad_pfx2.dcf").as_uri()
            send_lsp(proc2, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": bad_pfx2_uri, "text": "//@schema $demo/../secret.schema.dcf\nsecret_key = x\n"}},
            })
            pub_bad_pfx2 = recv_lsp(proc2)
            assert any("escapes workspace root" in x["message"] for x in pub_bad_pfx2["params"]["diagnostics"]), pub_bad_pfx2

            # Symlink inside workspace pointing outside workspace must be blocked.
            sym_link = ws / "sym_escape.schema.dcf"
            sym_link.symlink_to(outside)
            sym_uri = (ws / "sym_test.dcf").as_uri()
            send_lsp(proc2, {
                "jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": sym_uri, "text": "//@schema sym_escape.schema.dcf\nsecret_key = x\n"}},
            })
            pub_sym = recv_lsp(proc2)
            assert any("escapes workspace root" in x["message"] for x in pub_sym["params"]["diagnostics"]), pub_sym

            # Unknown JSON-RPC method with id must return -32601 error.
            send_lsp(proc2, {"jsonrpc": "2.0", "id": 99, "method": "dcf/nonexistentMethod", "params": {}})
            unk_resp = recv_lsp(proc2)
            assert unk_resp["id"] == 99 and unk_resp.get("error", {}).get("code") == -32601, unk_resp

            send_lsp(proc2, {"jsonrpc": "2.0", "id": 3, "method": "shutdown", "params": None})
            assert recv_lsp(proc2)["id"] == 3
            send_lsp(proc2, {"jsonrpc": "2.0", "method": "exit", "params": None})
            proc2.wait(timeout=5)
            assert proc2.returncode == 0
        finally:
            if proc2.poll() is None:
                proc2.kill()

        # 8. dcf fmt preserves extend vs local key order and avoids duplicating dotted-key comments.
        fmt_dir = d / "fmt_ord"
        fmt_dir.mkdir()
        (fmt_dir / "base.dcf").write_text("a = 1\nb = 2\n", encoding="utf-8")
        (fmt_dir / "ovr.dcf").write_text("c = 3\n", encoding="utf-8")
        ord_file = fmt_dir / "ord.dcf"
        ord_file.write_text("extend base.dcf\na = 10\nextend ovr.dcf\n// dotted note\nd.e = 5\n", encoding="utf-8")
        r_ord = run(DCF, "fmt", str(ord_file))
        assert r_ord.returncode == 0, r_ord.stderr
        pos_a = r_ord.stdout.index("a = 10")
        pos_ovr = r_ord.stdout.index("extend ovr.dcf")
        assert pos_a < pos_ovr, f"dcf fmt flipped extend order:\n{r_ord.stdout}"
        assert r_ord.stdout.count("// dotted note") == 1, f"dcf fmt duplicated dotted comment:\n{r_ord.stdout}"
        ord_fmt = fmt_dir / "ord_fmt.dcf"
        ord_fmt.write_text(r_ord.stdout, encoding="utf-8")
        assert run(DCF, "fmt", "--check", str(ord_fmt)).returncode == 0, f"ord fmt not idempotent:\n{r_ord.stdout}"

        # 9. dcf init produces valid RFC-compliant Email/Host for large min length, and migrate-schema handles 0.2 `type` start.
        long_fmt_sch = d / "long_fmt.schema.dcf"
        long_fmt_sch.write_text("em: string format email min 100\nhst: string format host min 100\n", encoding="utf-8")
        r_li = run(DCF, "init", str(long_fmt_sch))
        assert r_li.returncode == 0, r_li.stderr
        long_fmt_out = d / "long_fmt.dcf"
        long_fmt_out.write_text(r_li.stdout, encoding="utf-8")
        for tool in (DCF, DCF_C):
            rc = run(tool, "check", str(long_fmt_out), "--schema", str(long_fmt_sch))
            assert rc.returncode == 0, f"{tool} rejected long init format:\n{r_li.stdout}\nerr: {rc.stderr}"

        mig02 = d / "v02_type.schema.dcf"
        mig02.write_text("type Port = u16\nport: Port required\n", encoding="utf-8")
        r_mig = run(DCF, "migrate-schema", str(mig02))
        assert r_mig.returncode == 0 and "type Port = u16" in r_mig.stdout, f"migrate-schema failed:\n{r_mig.stderr}\n{r_mig.stdout}"

        # 10. dcf-c enforces $prefix containment (blocks $demo/../secret.schema.dcf).
        c_esc = ws / "c_esc.dcf"
        c_esc.write_text("//@schema $demo/../secret.schema.dcf\nsecret_key = x\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            r_ce = run(tool, "check", "--schema-prefix", f"demo={pfx_dir}", str(c_esc))
            assert r_ce.returncode != 0, f"{tool} allowed $prefix escape!"

    print("PASS security, correctness, and LSP regressions")


def test_ux_diagnostics_and_diff():
    with tempfile.TemporaryDirectory(prefix="dcf-ux-") as tmp:
        d = Path(tmp)
        schema = d / "app.schema.dcf"
        data = d / "bad.dcf"
        good = d / "good.dcf"
        schema.write_text(
            'type Port = u16 min 1 max 65535\n'
            'host: string\n'
            'port: Port = 8080\n'
            'mode: dev | staging | prod = dev\n'
            'storage?: { kind: "local", path: string } | { kind: "s3", bucket: string }\n',
            encoding="utf-8",
        )
        data.write_text(
            "hrot = localhost\n"
            "port = 99999\n"
            "mode = prdo\n"
            "storage { kind = s4, bucket = logs }\n"
            "zzz_unrelated = 1\n",
            encoding="utf-8",
        )
        good.write_text("host = localhost\nport = 8080\nmode = prod\n", encoding="utf-8")

        # 1. Source snippets + carets + Levenshtein suggestions + offending enum echo + overflow dedup
        r = run(DCF, "check", str(data), "--schema", str(schema))
        assert r.returncode == 1
        assert "\x1b[" not in r.stderr, f"unexpected ANSI color on non-TTY stderr:\n{r.stderr}"
        assert 'no rule for key "hrot" — did you mean "host"?' in r.stderr, r.stderr
        assert 'no rule for key "zzz_unrelated"' in r.stderr and 'zzz_unrelated" — did you mean' not in r.stderr, r.stderr
        assert '99999 is out of range for u16' in r.stderr, r.stderr
        assert "above the maximum" not in r.stderr, f"overflow + max should be deduplicated:\n{r.stderr}"
        assert 'expected one of "dev", "staging", "prod", got "prdo" — did you mean "prod"?' in r.stderr, r.stderr
        assert 'expected one of "local", "s3", got "s4" — did you mean "s3"?' in r.stderr, r.stderr
        assert " 2 | port = 99999" in r.stderr and "^~~~~" in r.stderr, f"missing source snippet/caret:\n{r.stderr}"
        # Both dcf and dcf-c must emit only 1 error for port overflow (not 2)
        ovf = d / "ovf.dcf"
        ovf.write_text("host = ok\nport = 99999\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            ro = run(tool, "check", str(ovf), "--schema", str(schema))
            assert ro.returncode == 1
            hdrs = [ln for ln in ro.stderr.splitlines() if ln.startswith(f"{ovf}:")]
            assert len(hdrs) == 1, f"{tool} emitted duplicate overflow+max errors:\n{ro.stderr}"

        # 2. TTY-aware ANSI color gating (CLICOLOR_FORCE vs NO_COLOR)
        env_force = dict(os.environ, CLICOLOR_FORCE="1")
        env_force.pop("NO_COLOR", None)
        rc = subprocess.run([DCF, "check", str(ovf), "--schema", str(schema)], capture_output=True, text=True, env=env_force, timeout=15)
        assert rc.returncode == 1 and "\x1b[" in rc.stderr, f"CLICOLOR_FORCE did not enable ANSI color:\n{rc.stderr}"
        env_nocolor = dict(os.environ, CLICOLOR_FORCE="1", NO_COLOR="1")
        rnc = subprocess.run([DCF, "check", str(ovf), "--schema", str(schema)], capture_output=True, text=True, env=env_nocolor, timeout=15)
        assert rnc.returncode == 1 and "\x1b[" not in rnc.stderr, f"NO_COLOR did not suppress ANSI color:\n{rnc.stderr}"

        # 3. `dcf check --json` and `--diagnostics json` / `--diagnostics=json`
        for flag_args in (["--json"], ["--diagnostics", "json"], ["--diagnostics=json"]):
            rj = run(DCF, "check", str(data), "--schema", str(schema), *flag_args)
            assert rj.returncode == 1 and rj.stderr == "", f"unexpected stderr in json mode {flag_args}:\n{rj.stderr}"
            diags = json.loads(rj.stdout)
            assert isinstance(diags, list) and len(diags) == 6, diags
            for item in diags:
                assert set(item.keys()) == {"file", "line", "col", "path", "message", "severity"}, item
                assert item["file"] == str(data) and item["severity"] == "error", item
            assert any(item["path"] == "port" and "out of range" in item["message"] for item in diags), diags
            assert any(item["path"] == "hrot" and 'did you mean "host"' in item["message"] for item in diags), diags

            rj_ok = run(DCF, "check", str(good), "--schema", str(schema), *flag_args)
            assert rj_ok.returncode == 0 and json.loads(rj_ok.stdout) == [] and rj_ok.stderr == "", (rj_ok.stdout, rj_ok.stderr)

        # Syntax error in --json mode
        syn_bad = d / "syn_bad.dcf"
        syn_bad.write_text('host = "unterminated\n', encoding="utf-8")
        rsyn = run(DCF, "check", str(syn_bad), "--json")
        assert rsyn.returncode == 1 and rsyn.stderr == ""
        syn_diags = json.loads(rsyn.stdout)
        assert len(syn_diags) == 1 and syn_diags[0]["file"] == str(syn_bad) and syn_diags[0]["line"] == 1

        # 4. `dcf fmt --diff`
        messy = d / "messy.dcf"
        orig_messy = "name=chirp\ndb = { host = localhost }\n"
        messy.write_text(orig_messy, encoding="utf-8")
        rd = run(DCF, "fmt", "--diff", str(messy))
        assert rd.returncode == 1, f"expected exit 1 when diff needed, got {rd.returncode}"
        assert f"--- {messy}\n+++ {messy}\n" in rd.stdout, rd.stdout
        assert "@@ " in rd.stdout and "-name=chirp\n" in rd.stdout and "+name = chirp\n" in rd.stdout, rd.stdout
        assert messy.read_text(encoding="utf-8") == orig_messy, "--diff must not modify file"

        clean = d / "clean.dcf"
        clean.write_text("name = chirp\ndb {\n  host = localhost\n}\n", encoding="utf-8")
        rd_ok = run(DCF, "fmt", "--diff", str(clean))
        assert rd_ok.returncode == 0 and rd_ok.stdout == "", (rd_ok.returncode, rd_ok.stdout)

        # --diff --write rejected cleanly
        rd_conflict = run(DCF, "fmt", "--diff", "--write", str(messy))
        assert rd_conflict.returncode == 2

    print("PASS UX diagnostics (snippets, carets, colors, Levenshtein, dedup, --json, fmt --diff)")


def test_lsp_inlay_hints():
    with tempfile.TemporaryDirectory(prefix="dcf-inlay-") as tmp:
        d = Path(tmp)
        schema_path = d / "app.schema.dcf"
        data_path = d / "app.dcf"
        schema_text = (
            "type Port = u16 min 1\n"
            "defaults: {\n"
            "  host: string = localhost\n"
            "  port: Port = 5432\n"
            "}\n"
            "endpoint: string format url\n"
            "host: string\n"
            "port: Port = 8080\n"
            "url: string\n"
        )
        data_text = (
            "//@schema app.schema.dcf\n"
            "defaults {\n"
            "  host = db.internal\n"
            "}\n"
            "endpoint = \"https://api.example.com\"\n"
            "host = $defaults.host\n"
            "port = 9000\n"
            "url = \"http://${defaults.host}:9000\"\n"
        )
        schema_path.write_text(schema_text, encoding="utf-8")
        data_path.write_text(data_text, encoding="utf-8")
        data_uri = data_path.as_uri()
        schema_uri = schema_path.as_uri()

        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"rootUri": d.as_uri()}})
            init_resp = recv_lsp(proc)
            assert init_resp["result"]["capabilities"].get("inlayHintProvider") is True, init_resp

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": data_uri, "languageId": "dcf", "version": 1, "text": data_text}},
            })
            pub = recv_lsp(proc)
            assert pub["params"]["diagnostics"] == [], f"unexpected data diags: {pub}"

            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 2,
                "method": "textDocument/inlayHint",
                "params": {
                    "textDocument": {"uri": data_uri},
                    "range": {"start": {"line": 0, "character": 0}, "end": {"line": 20, "character": 0}},
                },
            })
            hints = recv_lsp(proc)["result"]
            labels = [(h["position"]["line"], h["label"]) for h in hints]
            # 1. defaults block on line 1 shows omitted schema default `port = 5432`
            assert any(ln == 1 and "defaults:" in lbl and "port = 5432" in lbl for ln, lbl in labels), labels
            # 2. endpoint on line 4 shows format hint `: url`
            assert any(ln == 4 and lbl == ": url" for ln, lbl in labels), labels
            # 3. $defaults.host on line 5 shows resolved value `= db.internal`
            assert any(ln == 5 and lbl == "= db.internal" for ln, lbl in labels), labels
            # 4. port on line 6 shows alias hint `: Port`
            assert any(ln == 6 and lbl == ": Port" for ln, lbl in labels), labels
            # 5. ${defaults.host} on line 7 shows resolved value `= db.internal`
            assert any(ln == 7 and lbl == "= db.internal" for ln, lbl in labels), labels

            # Range filtering: asking only for lines 5..5 must exclude line 1 and line 7
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 3,
                "method": "textDocument/inlayHint",
                "params": {
                    "textDocument": {"uri": data_uri},
                    "range": {"start": {"line": 5, "character": 0}, "end": {"line": 5, "character": 50}},
                },
            })
            narrow = recv_lsp(proc)["result"]
            assert all(h["position"]["line"] == 5 for h in narrow) and len(narrow) >= 1, narrow

            # Schema file inlay hints: Port alias usage expands to `= u16 min 1`
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "method": "textDocument/didOpen",
                "params": {"textDocument": {"uri": schema_uri, "languageId": "dcf", "version": 1, "text": schema_text}},
            })
            _ = recv_lsp(proc)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 4,
                "method": "textDocument/inlayHint",
                "params": {
                    "textDocument": {"uri": schema_uri},
                    "range": {"start": {"line": 0, "character": 0}, "end": {"line": 12, "character": 0}},
                },
            })
            sch_hints = recv_lsp(proc)["result"]
            assert any(h["label"] == "= u16 min 1" for h in sch_hints), sch_hints

            send_lsp(proc, {"jsonrpc": "2.0", "id": 5, "method": "shutdown", "params": None})
            assert recv_lsp(proc)["id"] == 5
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
            assert proc.wait(timeout=5) == 0
        finally:
            if proc.poll() is None:
                proc.kill()

    print("PASS lsp inlayHintProvider ($ref, schema aliases/formats/defaults, range filter)")


test_merge_and_resolve()
test_fmt()
test_init()
test_multi_error_and_safe_numbers()
test_json_schema()
test_lsp()
test_hardening()
test_schema_imports_and_multi_schema()
test_freeform_and_any()
test_data_use_and_extend()
test_codegen()
test_refs_and_dot_imports()
test_general_unions_and_open_tables()
test_fallback_union_and_lsp_narrowing()
test_fragment_schemas_and_reverse_use_lsp()
test_security_and_bug_regressions()
test_ux_diagnostics_and_diff()
test_lsp_inlay_hints()
