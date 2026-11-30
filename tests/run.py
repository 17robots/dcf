#!/usr/bin/env python3
"""Runs the DCF conformance suite against one implementation's command-line
tool. The tool must provide the dcf commands:

  TOOL json FILE --typed          typed JSON on stdout, exit 0
  TOOL check FILE [--schema S]    exit 0, or exit 1 with FILE:LINE:COLUMN: ...
                                  on stderr (the schema's path when the
                                  schema is at fault)
  TOOL migrate-schema FILE        a DCF 0.1 schema as 0.2 type lines on
                                  stdout, or exit 1 with FILE:LINE:COLUMN: ...

usage: tests/run.py TOOL [TOOL ARGS...]"""
import json
import math
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = sys.argv[1:]
if not TOOL:
    sys.exit(__doc__)


def run(*arguments):
    return subprocess.run(TOOL + list(arguments), capture_output=True, timeout=30)


def same(expected, actual):
    if isinstance(expected, dict) and set(expected) == {"type", "value"} and isinstance(expected["value"], str):
        if not (isinstance(actual, dict) and actual.get("type") == expected["type"]):
            return False
        if expected["type"] == "float":
            return math.isclose(float(expected["value"]), float(actual["value"]), rel_tol=0, abs_tol=0) or \
                float(expected["value"]) == float(actual["value"])
        return expected["value"] == actual.get("value")
    if isinstance(expected, dict):
        return isinstance(actual, dict) and list(expected) == list(actual) and \
            all(same(expected[k], actual[k]) for k in expected)
    if isinstance(expected, list):
        return isinstance(actual, list) and len(expected) == len(actual) and \
            all(same(e, a) for e, a in zip(expected, actual))
    return expected == actual


def position(stderr, path):
    """LINE:COLUMN from the first line that starts with path."""
    for line in stderr.decode("utf-8", "replace").splitlines():
        if line.startswith(str(path) + ":"):
            rest = line[len(str(path)) + 1:].split(":")
            if len(rest) >= 2:
                return f"{rest[0]}:{rest[1]}"
    return None


failures = []
count = 0
for case in sorted((HERE / "valid").glob("*.dcf")):
    count += 1
    result = run("json", str(case), "--typed")
    expected = json.loads(case.with_suffix(".json").read_text())
    if result.returncode != 0:
        failures.append(f"valid/{case.name}: exit {result.returncode}: {result.stderr.decode(errors='replace').strip()}")
        continue
    try:
        actual = json.loads(result.stdout)
    except json.JSONDecodeError as err:
        failures.append(f"valid/{case.name}: output is not JSON: {err}")
        continue
    if not same(expected, actual):
        failures.append(f"valid/{case.name}: got {json.dumps(actual, ensure_ascii=False)}")

for case in sorted((HERE / "invalid").glob("*.dcf")):
    count += 1
    result = run("check", str(case))
    wanted = case.with_suffix(".error").read_text().strip()
    found = position(result.stderr, case)
    if result.returncode != 1 or found != wanted:
        failures.append(f"invalid/{case.name}: want {wanted}, got exit {result.returncode} at {found}: "
                        f"{result.stderr.decode(errors='replace').strip()}")

for directory in sorted(p for p in (HERE / "schema").iterdir() if p.is_dir()):
    count += 1
    schema = directory / "schema.dcf"
    data = directory / "data.dcf"
    wanted = (directory / "expect").read_text().strip()
    result = run("check", str(data), "--schema", str(schema))
    message = result.stderr.decode(errors="replace").strip()
    if wanted == "ok":
        if result.returncode != 0:
            failures.append(f"schema/{directory.name}: want ok, got: {message}")
        continue
    which, where = wanted.split()
    found = position(result.stderr, schema if which == "schema" else data)
    if result.returncode != 1 or found != where:
        failures.append(f"schema/{directory.name}: want {which} {where}, got exit {result.returncode}: {message}")

for directory in sorted(p for p in (HERE / "migrate").iterdir() if p.is_dir()):
    count += 1
    old = directory / "old.dcf"
    result = run("migrate-schema", str(old))
    message = result.stderr.decode(errors="replace").strip()
    if (directory / "expect").exists():
        wanted = (directory / "expect").read_text().strip()
        found = position(result.stderr, old)
        if result.returncode != 1 or found != wanted:
            failures.append(f"migrate/{directory.name}: want {wanted}, got exit {result.returncode} at {found}: {message}")
        continue
    wanted = (directory / "new.dcf").read_bytes()
    if result.returncode != 0 or result.stdout != wanted:
        failures.append(f"migrate/{directory.name}: exit {result.returncode}: {message}\n"
                        f"{result.stdout.decode(errors='replace')}")
        continue
    # The converted schema must read as a 0.2 schema.
    check = run("schema", str(directory / "new.dcf"))
    if check.returncode != 0:
        failures.append(f"migrate/{directory.name}: new.dcf does not read: {check.stderr.decode(errors='replace').strip()}")

for failure in failures:
    print("FAIL", failure)
print(f"{count - len(failures)}/{count} passed")
sys.exit(1 if failures else 0)
