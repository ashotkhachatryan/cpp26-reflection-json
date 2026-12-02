#!/usr/bin/env python3
"""Writes a translation unit with S structs of M members each, every struct
serialized and deserialized with JsonConvert, to measure compile time."""
import sys

MEMBER_TYPES = ["int", "double", "std::string", "std::vector<int>"]


def generate(structs: int, members: int) -> str:
    lines = [
        "#include <reflect_json/json_convert.hpp>",
        "#include <cstddef>",
        "#include <string>",
        "#include <vector>",
        "using reflect_json::JsonConvert;",
    ]
    for s in range(structs):
        lines.append(f"struct T{s} {{")
        for m in range(members):
            lines.append(f"    {MEMBER_TYPES[m % len(MEMBER_TYPES)]} m{m}{{}};")
        lines.append("};")
    lines.append("int main() {")
    lines.append("    std::size_t n = 0;")
    for s in range(structs):
        lines.append(f"    n += JsonConvert::DeserializeObject<T{s}>(JsonConvert::SerializeObject(T{s}{{}})).m0 == 0;")
    lines.append(f"    return n == {structs} ? 0 : 1;")
    lines.append("}")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: generate.py STRUCTS MEMBERS")
    sys.stdout.write(generate(int(sys.argv[1]), int(sys.argv[2])))
