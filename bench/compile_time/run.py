#!/usr/bin/env python3
"""Measures how long the serializer takes to compile for generated types.

Each case generates S structs of M members, compiles the file at the given
optimization level with GCC trunk, and reports wall time and peak memory.
A case over its budget makes the script fail, unless --report is given.

    bench/compile_time/run.py                  # all cases
    bench/compile_time/run.py --check          # only cases with a budget
    bench/compile_time/run.py --report         # all cases, never fails
"""
import argparse
import os
import pathlib
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).parent))
from generate import generate  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
# REFLECT_JSON_BENCH_CXX names another compiler.
COMPILER = pathlib.Path(os.environ.get("REFLECT_JSON_BENCH_CXX", pathlib.Path.home() / "opt" / "gcc-trunk" / "bin" / "g++"))

# (structs, members, optimization, budget in seconds or None)
CASES = [
    (1, 10, "-O0", None),
    (1, 100, "-O0", None),
    (1, 400, "-O0", 12.0),
    (50, 10, "-O0", 26.0),
    (50, 50, "-O0", None),
    (1, 400, "-O2", None),
]


def compile_case(structs: int, members: int, optimization: str) -> tuple[float, float]:
    with tempfile.TemporaryDirectory() as work:
        source = pathlib.Path(work) / "generated.cpp"
        source.write_text(generate(structs, members))
        command = [str(COMPILER), "-std=c++26", "-freflection", optimization, f"-I{ROOT / 'include'}", "-c",
                   str(source), "-o", str(pathlib.Path(work) / "generated.o")]
        # A fresh Python process runs the compiler, so its RUSAGE_CHILDREN
        # peak (KiB on Linux) belongs to this compile alone.
        measure = ("import resource, subprocess, sys; "
                   "r = subprocess.run(sys.argv[1:], capture_output=True, text=True); "
                   "sys.stderr.write(r.stderr); "
                   "print(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss); "
                   "sys.exit(r.returncode)")
        start = time.monotonic()
        result = subprocess.run([sys.executable, "-c", measure, *command], capture_output=True, text=True)
        elapsed = time.monotonic() - start
        if result.returncode != 0:
            sys.exit(f"compile failed for {structs} x {members}:\n{result.stderr[:4000]}")
        return elapsed, int(result.stdout.strip()) / 1024


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--check", action="store_true", help="run only budgeted cases and fail if over budget")
    modes.add_argument("--report", action="store_true", help="run all cases and mark those over budget, but never fail")
    args = parser.parse_args()
    if not COMPILER.exists():
        sys.exit(f"compiler not found: {COMPILER}")

    failed = False
    print(f"{'structs x members':>18} {'opt':>4} {'time':>8} {'peak RAM':>10} {'budget':>8}")
    for structs, members, optimization, budget in CASES:
        if args.check and budget is None:
            continue
        elapsed, peak_mb = compile_case(structs, members, optimization)
        over = budget is not None and elapsed > budget
        failed |= over
        budget_text = f"{budget:.0f} s" if budget is not None else "-"
        mark = "  OVER" if over else ""
        print(f"{structs:>8} x {members:<7} {optimization:>4} {elapsed:>6.1f} s {peak_mb:>7.0f} MB {budget_text:>8}{mark}")
    return 1 if failed and not args.report else 0


if __name__ == "__main__":
    sys.exit(main())
