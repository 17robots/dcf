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
                "params": {"textDocument": {"uri": data_uri}, "contentChanges": [{"text": "name = ok\nmode = dev\n"}]},
            })
            _ = recv_lsp(proc)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 11,
                "method": "textDocument/definition",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 0, "character": 1}},
            })
            data_defn = recv_lsp(proc)
            assert data_defn["result"]["uri"] == schema_uri, f"bad data->schema defn: {data_defn}"

            # Hovering value after `=` returns null (not field lookup)
            send_lsp(proc, {
                "jsonrpc": "2.0",
                "id": 12,
                "method": "textDocument/hover",
                "params": {"textDocument": {"uri": data_uri}, "position": {"line": 1, "character": 8}},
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

        # 4. LSP: `//@schema off` suppresses sibling schema.dcf; `any` produces 0 diagnostics & appears in schema completions
        proc = subprocess.Popen([DCF, "lsp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send_lsp(proc, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "initialized", "params": {}})

            # Without `//@schema off`, a file in the same dir picks up sibling `schema.dcf` and flags missing `required_key`
            plain = d / "plain.dcf"
            plain.write_text("anything = 1\n", encoding="utf-8")
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": plain.as_uri(), "languageId": "dcf", "version": 1, "text": "anything = 1\n"}}})
            pub_plain = recv_lsp(proc)
            assert len(pub_plain["params"]["diagnostics"]) > 0, pub_plain

            # With `//@schema off`, sibling `schema.dcf` is ignored -> 0 diagnostics!
            send_lsp(proc, {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                            "params": {"textDocument": {"uri": free_off.as_uri(), "languageId": "dcf", "version": 1,
                                                        "text": free_off.read_text(encoding="utf-8")}}})
            pub_off = recv_lsp(proc)
            assert pub_off["params"]["diagnostics"] == [], pub_off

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


def test_data_use_imports():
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
        (d / "base.dcf").write_text(
            "name = chirp\n"
            "port = 8080\n"
            "database {\n"
            "  use shared/db.dcf\n"
            "}\n"
            "cache {\n"
            "  enabled = true\n"
            "  ttl = 5m\n"
            "}\n",
            encoding="utf-8",
        )
        (d / "prod.schema.dcf").write_text(
            "name: string\n"
            "port: u16 min 1\n"
            "region: string\n"
            "database: { host: string, port: u16, pool: u16 }\n"
            "backup_db: { host: string, port: u16, pool: u16 }\n"
            "cache: { enabled: bool, ttl: duration }\n"
            "routes: [{ method: GET | POST, path: string }]\n"
            "use: bool\n"
            "mode: string\n"
            "modes: [string]\n",
            encoding="utf-8",
        )
        prod = d / "prod.dcf"
        prod.write_text(
            "//@schema prod.schema.dcf\n"
            "use base.dcf\n"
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
            "mode = use\n"
            "modes = [use, skip]\n",
            encoding="utf-8",
        )

        # 1. Both dcf and dcf-c check + json must agree identically on merged values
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
            assert obj["use"] is True and obj["mode"] == "use" and obj["modes"] == ["use", "skip"]
            outputs.append(obj)
        assert outputs[0] == outputs[1]

        # 2. Same-file duplicate local key must still error (even when overriding an imported key)
        dup_local = d / "dup_local.dcf"
        dup_local.write_text("use base.dcf\nport = 1\nport = 2\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            r = run(tool, "check", str(dup_local))
            assert r.returncode != 0, f"{tool} should reject duplicate local key after use"

        # 3. Missing file & circular import errors
        missing = d / "missing.dcf"
        missing.write_text("use nope.dcf\n", encoding="utf-8")
        (d / "cyc_a.dcf").write_text("use cyc_b.dcf\na = 1\n", encoding="utf-8")
        (d / "cyc_b.dcf").write_text("use cyc_a.dcf\nb = 2\n", encoding="utf-8")
        for tool in (DCF, DCF_C):
            rm = run(tool, "check", str(missing))
            assert rm.returncode != 0, f"{tool} should error on missing data use"
            rc = run(tool, "check", str(d / "cyc_a.dcf"))
            assert rc.returncode != 0 and "circular" in rc.stderr, f"{tool} should report circular import:\n{rc.stderr}"

        # 4. `dcf fmt` preserves `use`, keeps only local overrides, and is idempotent
        rf = run(DCF, "fmt", str(prod))
        assert rf.returncode == 0, rf.stderr
        assert "use base.dcf\n" in rf.stdout, rf.stdout
        assert 'use "dir with space/extra.dcf"\n' in rf.stdout, rf.stdout
        assert "backup_db = use shared/db.dcf\n" in rf.stdout, rf.stdout
        assert "  use routes/health.dcf\n" in rf.stdout, rf.stdout
        assert "name = chirp" not in rf.stdout, f"fmt should not inline imported keys:\n{rf.stdout}"
        assert "enabled = true" not in rf.stdout, f"fmt should not inline untouched imported nested keys:\n{rf.stdout}"
        prod_fmt = d / "prod_fmt.dcf"
        prod_fmt.write_text(rf.stdout, encoding="utf-8")
        assert run(DCF, "fmt", "--check", str(prod_fmt)).returncode == 0, f"data use fmt not idempotent:\n{rf.stdout}"
        assert json.loads(run(DCF, "json", str(prod_fmt)).stdout) == outputs[0]

        # 5. LSP: 0 diagnostics with schema + go-to-definition on root & value `use` + local-only document symbols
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

            # Definition on `use base.dcf` (line 1)
            send_lsp(proc, {"jsonrpc": "2.0", "id": 2, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": prod.as_uri()}, "position": {"line": 1, "character": 6}}})
            def_base = recv_lsp(proc)
            assert def_base["result"]["uri"] == (d / "base.dcf").as_uri(), def_base

            # Definition on `backup_db = use shared/db.dcf` (line 9)
            backup_line = next(i for i, ln in enumerate(prod_text.splitlines()) if ln.startswith("backup_db"))
            send_lsp(proc, {"jsonrpc": "2.0", "id": 3, "method": "textDocument/definition",
                            "params": {"textDocument": {"uri": prod.as_uri()}, "position": {"line": backup_line, "character": 16}}})
            def_db = recv_lsp(proc)
            assert def_db["result"]["uri"] == (d / "shared" / "db.dcf").as_uri(), def_db

            # Document symbols should not include untouched imported `name` or `region`
            send_lsp(proc, {"jsonrpc": "2.0", "id": 4, "method": "textDocument/documentSymbol",
                            "params": {"textDocument": {"uri": prod.as_uri()}}})
            syms = recv_lsp(proc)
            sym_names = {s["name"] for s in syms["result"]}
            assert "port" in sym_names and "backup_db" in sym_names and "name" not in sym_names, sym_names

            send_lsp(proc, {"jsonrpc": "2.0", "id": 5, "method": "shutdown", "params": None})
            _ = recv_lsp(proc)
            send_lsp(proc, {"jsonrpc": "2.0", "method": "exit", "params": None})
        finally:
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    print("PASS data use imports (dcf + dcf-c + overlay overrides + value/list use + fmt + lsp)")


test_merge_and_resolve()
test_fmt()
test_init()
test_multi_error_and_safe_numbers()
test_json_schema()
test_lsp()
test_hardening()
test_schema_imports_and_multi_schema()
test_freeform_and_any()
test_data_use_imports()
