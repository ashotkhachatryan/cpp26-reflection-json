#!/usr/bin/env python3
"""Line coverage report for the `coverage` preset, using GCC's own gcov.

Run it after `cmake --build --preset coverage`. It clears old counters,
runs the tests, then prints line coverage per source file.

    scripts/coverage.py                      library sources (src/, include/)
    scripts/coverage.py --paths tests/       any other folders
    scripts/coverage.py --fail-under 90      exit 1 below 90% in total
"""

import argparse
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def find_gcov(build_dir: pathlib.Path) -> str:
    """Use the gcov that belongs to the compiler the preset was built with."""
    # A toolchain file sets the compiler, so it is recorded here, not in the cache.
    for info in build_dir.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"):
        match = re.search(r'^set\(CMAKE_CXX_COMPILER "(.+)"\)$', info.read_text(), re.MULTILINE)
        if match:
            break
    else:
        return "gcov"
    compiler = pathlib.Path(match.group(1))
    gcov = compiler.with_name(compiler.name.replace("g++", "gcov"))
    return str(gcov) if gcov.exists() else "gcov"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", default=str(ROOT / "build" / "coverage"))
    parser.add_argument("--paths", nargs="+", default=["src/", "include/"],
                        help="report files under these folders (relative to the repo)")
    parser.add_argument("--fail-under", type=float, default=None,
                        help="exit with status 1 if total coverage is below this percent")
    parser.add_argument("--no-run", action="store_true",
                        help="report existing counters without running the tests")
    args = parser.parse_args()

    build_dir = pathlib.Path(args.build_dir).resolve()
    if not (build_dir / "CMakeCache.txt").exists():
        sys.exit(f"{build_dir} is not configured; run: cmake --preset coverage && "
                 "cmake --build --preset coverage")

    if not args.no_run:
        for counters in build_dir.rglob("*.gcda"):
            counters.unlink()
        subprocess.run(["ctest", "--preset", "coverage"], cwd=ROOT, check=True,
                       stdout=subprocess.DEVNULL)

    gcov = find_gcov(build_dir)
    # (file, line) -> executed? A line is covered if any instantiation ran it.
    lines: dict[tuple[str, int], bool] = {}
    for counters in sorted(build_dir.rglob("*.gcda")):
        if "_deps" in counters.parts:
            continue
        result = subprocess.run([gcov, "--json-format", "--stdout", str(counters)],
                                cwd=counters.parent, capture_output=True, text=True,
                                check=True)
        for document in result.stdout.splitlines():
            for entry in json.loads(document)["files"]:
                path = pathlib.Path(entry["file"])
                if not path.is_absolute():
                    path = (counters.parent / path).resolve()
                try:
                    relative = path.relative_to(ROOT).as_posix()
                except ValueError:
                    continue  # system and toolchain headers
                if not relative.startswith(tuple(args.paths)):
                    continue
                for line in entry["lines"]:
                    key = (relative, line["line_number"])
                    lines[key] = lines.get(key, False) or line["count"] > 0

    if not lines:
        print(f"No covered source files under: {' '.join(args.paths)}")
        return 0

    per_file: dict[str, list[int]] = {}
    for (name, _), hit in lines.items():
        counts = per_file.setdefault(name, [0, 0])
        counts[0] += hit
        counts[1] += 1

    width = max(len(name) for name in per_file)
    print(f"{'File':<{width}}  {'Lines':^11}  {'Cover':>7}")
    for name, (hit, total) in sorted(per_file.items()):
        print(f"{name:<{width}}  {hit:>5}/{total:<5}  {100 * hit / total:6.1f}%")
    hit = sum(h for h, _ in per_file.values())
    total = sum(t for _, t in per_file.values())
    percent = 100 * hit / total
    print(f"{'Total':<{width}}  {hit:>5}/{total:<5}  {percent:6.1f}%")

    if args.fail_under is not None and percent < args.fail_under:
        print(f"Coverage {percent:.1f}% is below {args.fail_under}%")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
