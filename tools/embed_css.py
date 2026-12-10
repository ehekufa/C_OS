#!/usr/bin/env python3
"""Embed a UTF-8 CSS file as a C++ string literal for the freestanding build."""

from __future__ import annotations

import json
import pathlib
import sys


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: embed_css.py INPUT.css OUTPUT.hpp", file=sys.stderr)
        return 2

    source_path = pathlib.Path(sys.argv[1])
    output_path = pathlib.Path(sys.argv[2])
    css = source_path.read_text(encoding="utf-8")
    if "\0" in css:
        print(f"{source_path}: embedded NUL is not valid CSS", file=sys.stderr)
        return 1
    if len(css.encode("utf-8")) > 8192:
        print(f"{source_path}: built-in stylesheet exceeds 8192 bytes", file=sys.stderr)
        return 1

    output_path.parent.mkdir(parents=True, exist_ok=True)
    escaped = json.dumps(css, ensure_ascii=True)
    output_path.write_text(
        "// Generated from gui/styles/desktop.css; do not edit.\n"
        "#ifndef COS_DESKTOP_STYLESHEET_GENERATED_HPP\n"
        "#define COS_DESKTOP_STYLESHEET_GENERATED_HPP\n"
        f"static const char COS_DESKTOP_STYLESHEET[] = {escaped};\n"
        "#endif\n",
        encoding="ascii",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
