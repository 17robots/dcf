#!/usr/bin/env python3
"""Checks that two DCF tools agree on generated and mutated input: the same
output for accepted text, and the same file, line and column for rejected
text. Messages may differ.

Each case is one of:
  json      a mutated corpus file or a generated document (bare words,
            dotted keys), through `json --typed`
  schema    a mutated or generated schema of type lines, through `schema`
  check     generated data against a generated schema, through `check`
  migrate   a mutated 0.1 schema, through `migrate-schema`

usage: tests/differential.py TOOL_A TOOL_B [CASES] [SEED]"""
import random
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
if len(sys.argv) < 3:
    sys.exit(__doc__)
first, second = sys.argv[1], sys.argv[2]
cases = int(sys.argv[3]) if len(sys.argv) > 3 else 2000
rng = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else 1)

data_corpus = [p.read_bytes() for p in sorted(HERE.glob("valid/*.dcf"))] + \
              [p.read_bytes() for p in sorted(HERE.glob("invalid/*.dcf"))] + \
              [p.read_bytes() for p in sorted(HERE.glob("schema/*/data.dcf"))]
schema_corpus = [p.read_bytes() for p in sorted(HERE.glob("schema/*/schema.dcf"))] + \
                [p.read_bytes() for p in sorted(HERE.glob("migrate/*/new.dcf"))]
old_corpus = [p.read_bytes() for p in sorted(HERE.glob("migrate/*/old.dcf"))]
corpus = data_corpus + schema_corpus + old_corpus
pieces = [b"=", b"{", b"}", b"[", b"]", b",", b"\n", b"\r\n", b"\r", b"\"", b"`", b'"""', b"//", b"\\", b"\\u{",
          b"0x", b"-", b"_", b".", b"e", b"1", b"0", b"true", b"key", b" ", b"\t", b"\x00", b"\xff", b"\xe2\x98\x83",
          b"/", b":", b"@", b"+", b"|", b"///", b"a.b", b".5", b"1.2.3", b"http://", b"word", b"required", b"min ",
          b"max ", b"map ", b"map {", b"map [", b"string", b"u8", b"[u16]", b"[u16 min 1]", b": ", b"?: ", b" | ",
          b"= ", b"type ", b"5s", b"100ms", b"64KiB", b"duration", b"size"]

GOOD_WORDS = ["chirp", "GET", "POST", "a", "b.c", "/var/lib", "./x", "../y", ".hidden", ".", "/", "_u", "x86_64-none",
              "user@host", "c++", "localhost:8080", "v1.2.3", "truex", "null", "inf", "yes", "map", "string", "u8",
              "required", "min", "max"]
BAD_WORDS = [".5", "1.2.3", "2026-11-30", "http://x", "a//b", "café", "a|b", "a=b", "-x", "5.", "a\"b"]
KEYS = ["a", "b", "c", "db", "path", "name", "\"q.r\"", "_k", "x1", "\"x-y\"", "port", "routes"]


def mutate(data, pool):
    data = bytearray(data)
    for _ in range(rng.randint(1, 4)):
        choice = rng.random()
        at = rng.randint(0, len(data))
        if choice < 0.4:
            data[at:at] = rng.choice(pieces)
        elif choice < 0.7 and data:
            end = min(len(data), at + rng.randint(1, 4))
            del data[at:end]
        elif data:
            other = rng.choice(pool)
            if other:
                start = rng.randint(0, len(other) - 1)
                data[at:at] = other[start:start + rng.randint(1, 12)]
    return bytes(data)


def number():
    return rng.choice(["0", "1", "-1", "7", "300", "65536", "-129", "1.5", "-0.25", "1e3", "0xff", "1_000",
                       "18446744073709551615", "9223372036854775808", "1e400", "5s", "100ms", "4KiB", "16MiB"])


class Noise:
    """How often a generated piece is wrong on purpose."""
    rate = 0.0


def bad():
    return rng.random() < Noise.rate


def word():
    return rng.choice(BAD_WORDS) if bad() else rng.choice(GOOD_WORDS)


def scalar_value():
    pick = rng.random()
    if pick < 0.45:
        return word()
    if pick < 0.75:
        return number()
    if pick < 0.9:
        return rng.choice(["\"two words\"", "\"\"", "`raw`", "\"esc\\n\""])
    return rng.choice(["true", "false"])


def data_value(depth):
    pick = rng.random()
    if depth < 3 and pick < 0.15:
        return "[" + ", ".join(data_value(depth + 1) for _ in range(rng.randint(0, 3))) + "]"
    if depth < 3 and pick < 0.25:
        return "{ " + ", ".join(data_member(depth + 1, set()) for _ in range(rng.randint(0, 3))) + " }"
    return scalar_value()


def fresh_key(used):
    key = rng.choice(KEYS)
    if key in used and not bad():
        key = f"k{len(used)}_{rng.randint(0, 999)}"
    used.add(key)
    return key


def data_member(depth, used):
    key = fresh_key(used)
    if rng.random() < 0.25:
        # Dotted: reuse a prefix sometimes, so dotted tables spread.
        key = rng.choice(["t", "t.u", key]) + "." + key
    if depth < 3 and rng.random() < 0.2:
        sep = rng.choice([" ", " = "])
        return key + sep + "{ " + ", ".join(data_member(depth + 1, set()) for _ in range(rng.randint(0, 3))) + " }"
    return key + rng.choice([" = ", "=", " =  "]) + data_value(depth)


def document():
    Noise.rate = rng.choice([0.0, 0.0, 0.05, 0.3])
    used = set()
    lines = [data_member(0, used) for _ in range(rng.randint(1, 8))]
    return ("\n".join(lines) + rng.choice(["\n", "", "\n// end\n"])).encode()


# ------------------------------------------------------------ schemas and data that fit them

INTEGERS = ["int", "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "isize", "usize"]
FLOATS = ["float", "f64", "f32"]
DURATIONS = ["10ms", "100ms", "500ms", "1s", "5s", "1m"]
SIZES = ["64B", "4KiB", "64KiB", "1MiB", "16MiB"]


def gen_inner_modifiers(inner):
    modifiers = []
    if inner[0] == "scalar" and inner[1] == "duration":
        if rng.random() < 0.35:
            modifiers.append("min " + ("10ms" if not bad() else rng.choice(["5s", "10", "x"])))
        if rng.random() < 0.35:
            modifiers.append("max " + ("1m" if not bad() else rng.choice(["1ms", "10"])))
    elif inner[0] == "scalar" and inner[1] == "size":
        if rng.random() < 0.35:
            modifiers.append("min " + ("64B" if not bad() else rng.choice(["1MiB", "10", "x"])))
        if rng.random() < 0.35:
            modifiers.append("max " + ("16MiB" if not bad() else rng.choice(["1B", "10"])))
    elif inner[0] == "scalar" and inner[1] in INTEGERS + FLOATS or inner[0] in ("list", "map") or \
            inner[0] == "scalar" and inner[1] == "string" or bad():
        if rng.random() < 0.35:
            modifiers.append("min " + ("0" if not bad() else rng.choice(["5", "x", "-1", "5s"])))
        if rng.random() < 0.35:
            modifiers.append("max " + ("100" if not bad() else rng.choice(["0", "2.5", "4KiB"])))
    if bad():
        modifiers.append(rng.choice(["required", "= 1", "?", "bogus"]))
    rng.shuffle(modifiers)
    return modifiers


def gen_type(depth):
    pick = rng.random()
    if depth < 3 and pick < 0.12:
        return ("table", gen_members(depth + 1, rng.randint(0, 3)))
    if depth < 3 and pick < 0.22:
        item = gen_type(depth + 1)
        return ("list", item, gen_inner_modifiers(item))
    if depth < 3 and pick < 0.3:
        value = gen_type(depth + 1)
        return ("map", value, gen_inner_modifiers(value))
    if pick < 0.45:
        kind = rng.choice(["word", "word", "int", "float", "bool", "duration", "size"])
        count = rng.randint(1, 4)
        if kind == "word":
            values = rng.sample(GOOD_WORDS[:16] + ["\"quoted\"", "`raw`"], count)
            if count == 1 and not values[0][0] in "\"`":
                values = ["\"" + values[0] + "\""]
        elif kind == "int":
            values = [str(v) for v in rng.sample(range(-5, 50), count)]
        elif kind == "float":
            values = [f"{v}.5" for v in rng.sample(range(0, 20), count)]
        elif kind == "duration":
            values = rng.sample(DURATIONS, min(count, len(DURATIONS)))
        elif kind == "size":
            values = rng.sample(SIZES, min(count, len(SIZES)))
        else:
            values = rng.sample(["true", "false"], min(count, 2))
            if len(values) == 1:
                values.append(values[0])
        if bad():
            values.append(rng.choice(["1", "x", "true", "2.5", "5s"]))
        return ("choice", kind, values)
    return ("scalar", rng.choice(["string", "bool", "duration", "size"] + INTEGERS + FLOATS) if not bad() else
            rng.choice(["text", "list", "table", "true"]))


FORMATS = ["url", "email", "ip", "ipv4", "ipv6", "host", "hostport", "semver", "date", "rfc3339", "uuid"]


def gen_members(depth, count):
    used = set()
    members = []
    for _ in range(count):
        key = fresh_key(used)
        t = gen_type(depth)
        optional = rng.random() < 0.4
        default = None
        if not optional and rng.random() < 0.35 or (optional and bad()):
            default = gen_value(t, 2)
        modifiers = []
        if bad() and rng.random() < 0.2:
            modifiers.append("required")
        if t[0] == "scalar" and t[1] == "duration":
            if rng.random() < 0.35:
                modifiers.append("min " + ("10ms" if not bad() else rng.choice(["5s", "10"])))
            if rng.random() < 0.35:
                modifiers.append("max " + ("1m" if not bad() else rng.choice(["1ms", "10"])))
        elif t[0] == "scalar" and t[1] == "size":
            if rng.random() < 0.35:
                modifiers.append("min " + ("64B" if not bad() else rng.choice(["1MiB", "10"])))
            if rng.random() < 0.35:
                modifiers.append("max " + ("16MiB" if not bad() else rng.choice(["1B", "10"])))
        elif t[0] == "scalar" and t[1] in INTEGERS + FLOATS or t[0] in ("list", "map") or \
                t[0] == "scalar" and t[1] == "string" or bad():
            if rng.random() < 0.4:
                modifiers.append("min " + ("0" if not bad() else rng.choice(["5", "x", "-1", "5s"])))
            if rng.random() < 0.4:
                modifiers.append("max " + ("100" if not bad() else rng.choice(["0", "2.5", "4KiB"])))
        if (t[0] == "scalar" and t[1] == "string" and rng.random() < 0.25) or (bad() and rng.random() < 0.1):
            modifiers.append("format " + (rng.choice(FORMATS) if not bad() else rng.choice(["bogus", "123"])))
        rng.shuffle(modifiers)
        doc = rng.choice(["Doc.", "Two☃", ""]) if rng.random() < 0.2 else None
        members.append((key, t, optional, default, modifiers, doc))
    return members


def render_type(t, indent):
    if t[0] == "scalar":
        return t[1]
    if t[0] == "choice":
        return rng.choice([" | ", "|", " |\n" + indent + "  "]).join(t[2])
    if t[0] == "list":
        mods = (" " + " ".join(t[2])) if t[2] else ""
        return "[" + render_type(t[1], indent) + mods + "]"
    if t[0] == "map":
        mods = (" " + " ".join(t[2])) if t[2] else ""
        if bad():
            return rng.choice(["map " + render_type(t[1], indent), "map [" + render_type(t[1], indent) + mods + "]"])
        key_part = ""
        if rng.random() < 0.3:
            key_part = " (string " + rng.choice(["min 1 max 32", "format host", "format ipv4"]) + ")"
        return "map" + key_part + rng.choice([" ", " ", ""]) + "{ " + render_type(t[1], indent) + mods + " }"
    if not t[1]:
        return "{}"
    inner = indent + "  "
    if rng.random() < 0.12:
        tag2 = "s3" if not bad() else "local"
        return '{ kind: "local", path: string } | { kind: "' + tag2 + '", bucket: string }'
    return "{\n" + render_members(t[1], inner) + indent + "}"


def render_members(members, indent):
    out = ""
    for key, t, optional, default, modifiers, doc in members:
        if doc is not None:
            out += indent + "/// " + doc + "\n"
            if bad():
                out += "\n"
        q = "?" if optional else ""
        line = indent + key + q + rng.choice([": ", ":", " : "]) + render_type(t, indent)
        if default is not None:
            line += " = " + default
        if modifiers:
            line += " " + " ".join(modifiers)
        out += line + rng.choice(["\n", "\n", "\n\n", "\n// c\n", ",\n"])
    return out


def gen_value(t, depth):
    if bad():
        return scalar_value()
    if t[0] == "choice":
        return rng.choice(t[2])
    if t[0] == "scalar":
        name = t[1]
        if name == "string":
            return rng.choice(GOOD_WORDS + ["\"two words\"", "`raw`"])
        if name == "bool":
            return rng.choice(["true", "false"])
        if name == "duration":
            return rng.choice(DURATIONS)
        if name == "size":
            return rng.choice(SIZES)
        if name in INTEGERS:
            return str(rng.randint(0, 100))
        if name in FLOATS:
            return rng.choice(["1.5", "2", "0.25", "99"])
        return word()
    if t[0] == "list":
        return "[" + ", ".join(gen_value(t[1], depth + 1) for _ in range(rng.randint(0, 3))) + "]"
    if t[0] == "map":
        used = set()
        return "{ " + ", ".join(render_data_member(fresh_key(used), t[1], depth + 1, "")
                                for _ in range(rng.randint(0, 3))) + " }"
    present = [m for m in t[1] if (not m[2] and m[3] is None) or rng.random() < 0.6 or bad()]
    return "{ " + ", ".join(render_data_member(m[0], m[1], depth + 1, "") for m in present) + " }"


def render_data_member(key, t, depth, prefix):
    value = gen_value(t, depth)
    if value.startswith("{"):
        return prefix + key + rng.choice([" ", " = "]) + value
    return prefix + key + " = " + value


def gen_data(members):
    lines = []
    for key, t, optional, default, modifiers, doc in members:
        is_req = not optional and default is None
        if not is_req and rng.random() < 0.3 and not bad():
            continue
        if t[0] == "table" and t[1] and rng.random() < 0.4:
            for inner in t[1]:
                if (not inner[2] and inner[3] is None) or rng.random() < 0.6:
                    lines.insert(rng.randint(0, len(lines)), render_data_member(inner[0], inner[1], 1, key + "."))
            continue
        lines.insert(rng.randint(0, len(lines)), render_data_member(key, t, 0, ""))
    if bad():
        lines.append(fresh_key(set()) + " = 1")
    return ("\n".join(lines) + "\n").encode()


def schema_and_data():
    Noise.rate = rng.choice([0.0, 0.0, 0.0, 0.03, 0.15])
    prefix = ""
    if rng.random() < 0.35:
        prefix = "type Port = u16 min 1\ntype Tag = string min 1 max 32\n"
    members = gen_members(0, rng.randint(1, 6))
    text = prefix + render_members(members, "")
    if bad():
        text += "/// dangling\n"
    return text.encode(), gen_data(members)


def outcome(tool, arguments, paths):
    run = subprocess.run([tool] + arguments, capture_output=True, timeout=30)
    if run.returncode == 0:
        return ("ok", run.stdout)
    line = run.stderr.decode("utf-8", "replace").splitlines()[0] if run.stderr else ""
    for path in paths:
        if line.startswith(path + ":"):
            rest = line[len(path) + 1:].split(":")
            return ("error", path, ":".join(rest[:2]), run.returncode)
    return ("error", line, run.returncode)


disagreements = 0
counts = {}
with tempfile.TemporaryDirectory(prefix="dcf-diff-") as directory:
    data_path = str(Path(directory) / "case.dcf")
    schema_path = str(Path(directory) / "case.schema.dcf")
    for number_ in range(cases):
        pick = rng.random()
        if pick < 0.3:
            mode, data = "json", mutate(rng.choice(corpus), corpus)
        elif pick < 0.5:
            mode, data = "json", document()
            if rng.random() < 0.3:
                data = mutate(data, data_corpus)
        elif pick < 0.62:
            mode, data = "schema", mutate(rng.choice(schema_corpus), schema_corpus)
        elif pick < 0.75:
            mode, data = "schema", schema_and_data()[0]
            if rng.random() < 0.3:
                data = mutate(data, schema_corpus)
        elif pick < 0.93:
            mode = "check"
            schema, data = schema_and_data()
            Path(schema_path).write_bytes(schema)
        else:
            mode, data = "migrate", mutate(rng.choice(old_corpus), old_corpus)
        counts[mode] = counts.get(mode, 0) + 1
        Path(data_path).write_bytes(data)
        if mode == "json":
            arguments = ["json", data_path, "--typed"]
        elif mode == "schema":
            arguments = ["schema", data_path]
        elif mode == "check":
            arguments = ["check", data_path, "--schema", schema_path]
        else:
            arguments = ["migrate-schema", data_path]
        paths = [data_path, schema_path]
        a, b = outcome(first, arguments, paths), outcome(second, arguments, paths)
        if a != b:
            disagreements += 1
            if disagreements <= 10:
                extra = f"\n  schema: {Path(schema_path).read_bytes()!r}" if mode == "check" else ""
                print(f"DISAGREE case {number_} ({mode}): {data!r}{extra}\n  {first}: {a}\n  {second}: {b}")
summary = ", ".join(f"{counts[m]} {m}" for m in sorted(counts))
print(f"{cases - disagreements}/{cases} agree ({summary})")
sys.exit(1 if disagreements else 0)
