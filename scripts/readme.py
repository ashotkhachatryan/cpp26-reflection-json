#!/usr/bin/env python3
"""Copies the parts of examples/samples.cpp into README.md.

A part lies between `// [name]` and `// [end]`. In the README it follows a
line `<!-- sample: name -->`. With --check, nothing is written, and the script
fails if the README is out of date or leaves a part out.
"""
import pathlib
import re
import sys
import textwrap

ROOT = pathlib.Path(__file__).resolve().parents[1]
source = (ROOT / "examples/samples.cpp").read_text()
parts = {name: textwrap.dedent(code).strip()
         for name, code in re.findall(r"^ *// \[([a-z ]+)\]\n(.*?)^ *// \[end\]$", source, re.S | re.M) if name != "end"}
readme = ROOT / "README.md"
old = readme.read_text()
used = re.findall(r"<!-- sample: (.*?) -->", old)
if set(used) != set(parts):
    sys.exit(f"parts and README differ: {sorted(set(used) ^ set(parts))}")
new = re.sub(r"<!-- sample: (.*?) -->\n(```cpp\n.*?\n```\n)?",
             lambda m: f"<!-- sample: {m[1]} -->\n```cpp\n{parts[m[1]]}\n```\n", old, flags=re.S)
if "--check" in sys.argv:
    sys.exit("README.md is out of date; run scripts/readme.py" if new != old else 0)
readme.write_text(new)
