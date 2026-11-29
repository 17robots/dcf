#!/usr/bin/env python3
"""Mutates the conformance corpus and checks that two DCF tools agree: the
same typed JSON for accepted text, and the same line:column for rejected
text. Messages may differ.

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

corpus = [p.read_bytes() for p in sorted(HERE.glob("*/*.dcf"))] + \
         [p.read_bytes() for p in sorted(HERE.glob("schema/*/*.dcf"))]
pieces = [b"=", b"{", b"}", b"[", b"]", b",", b"\n", b"\r\n", b"\r", b"\"", b"`", b'"""', b"//", b"\\", b"\\u{",
          b"0x", b"-", b"_", b".", b"e", b"1", b"0", b"true", b"key", b" ", b"\t", b"\x00", b"\xff", b"\xe2\x98\x83"]


def mutate(data):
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
            other = rng.choice(corpus)
            if other:
                start = rng.randint(0, len(other) - 1)
                data[at:at] = other[start:start + rng.randint(1, 12)]
    return bytes(data)


def outcome(tool, path):
    run = subprocess.run([tool, "json", path, "--typed"], capture_output=True, timeout=30)
    if run.returncode == 0:
        return ("ok", run.stdout)
    line = run.stderr.decode("utf-8", "replace").splitlines()[0] if run.stderr else ""
    rest = line[len(path) + 1:].split(":") if line.startswith(path + ":") else []
    return ("error", ":".join(rest[:2]) if len(rest) >= 2 else line, run.returncode)


disagreements = 0
with tempfile.TemporaryDirectory(prefix="dcf-diff-") as directory:
    path = str(Path(directory) / "case.dcf")
    for number in range(cases):
        data = mutate(rng.choice(corpus))
        Path(path).write_bytes(data)
        a, b = outcome(first, path), outcome(second, path)
        if a != b:
            disagreements += 1
            if disagreements <= 10:
                print(f"DISAGREE case {number}: {data!r}\n  {first}: {a}\n  {second}: {b}")
print(f"{cases - disagreements}/{cases} agree")
sys.exit(1 if disagreements else 0)
