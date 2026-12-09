#!/usr/bin/env python3
"""Regenerate the freestanding C adapter from apps/ui_logic.rn.

Usage: SINGULARITY=/path/to/singularity python3 tools/generate_ran_ui_logic.py
"""
from __future__ import annotations

import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "apps" / "ui_logic.rn"
OUTPUT = ROOT / "gui" / "src" / "ran_ui_logic.c"
EXPORTS = {
    "point_in_rect": (
        "cos_ran_ui_point_in_rect",
        "int64_t point_x, int64_t point_y, int64_t rect_x, int64_t rect_y, "
        "int64_t rect_width, int64_t rect_height",
        "point_x, point_y, rect_x, rect_y, rect_width, rect_height",
    ),
    "menu_selection_step": (
        "cos_ran_ui_menu_selection_step",
        "int64_t selection, int64_t direction, int64_t item_count",
        "selection, direction, item_count",
    ),
}


def remove_function(code: str, signature: str) -> str:
    search_from = 0
    start = -1
    brace = -1
    while True:
        candidate = code.find(signature, search_from)
        if candidate < 0:
            break
        candidate_brace = code.find("{", candidate + len(signature))
        candidate_semicolon = code.find(";", candidate + len(signature))
        if candidate_brace >= 0 and (candidate_semicolon < 0 or candidate_brace < candidate_semicolon):
            start = candidate
            brace = candidate_brace
            break
        search_from = candidate + len(signature)
    if start < 0:
        raise RuntimeError(f"Singularity output is missing a body for {signature!r}")
    depth = 0
    in_string = False
    escaped = False
    for position in range(brace, len(code)):
        char = code[position]
        if in_string:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                in_string = False
            continue
        if char == '"':
            in_string = True
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                end = position + 1
                while end < len(code) and code[end] == "\n":
                    end += 1
                return code[:start] + code[end:]
    raise RuntimeError(f"Unbalanced generated C body for {signature!r}")


def main() -> int:
    singularity = os.environ.get("SINGULARITY", "singularity")
    with tempfile.TemporaryDirectory(prefix="cos-ran-ui-") as temp_dir:
        emitted = Path(temp_dir) / "ui_logic.c"
        subprocess.run(
            [singularity, "emit-c", str(SOURCE), "-o", str(emitted)],
            check=True,
            cwd=ROOT,
        )
        code = emitted.read_text(encoding="utf-8")

    function_names = re.findall(
        r"(?m)^fn\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(",
        SOURCE.read_text(encoding="utf-8"),
    )
    function_ids = {name: index + 1 for index, name in enumerate(function_names)}
    for source_name in EXPORTS:
        if source_name not in function_ids:
            raise RuntimeError(f"Ran source is missing export {source_name!r}")

    code = remove_function(code, "static double rn_bootstrap_fdiv(")
    code = remove_function(code, "int main(int argc, char **argv)")
    if "main" in function_ids:
        main_id = function_ids["main"]
        code = remove_function(code, f"static void rn_fn_{main_id}(void)")
        code = re.sub(rf"(?m)^static void rn_fn_{main_id}\(void\);\n", "", code)
    code = re.sub(r"(?m)^#include <[^>]+>\n", "", code)
    code = code.replace(
        '#include "ran_runtime.h"\n',
        '#include "ran_runtime.h"\n#include "ran_ui_logic.h"\n',
        1,
    )

    wrappers = ["\n/* Public C ABI generated from Ran UI policy functions. */\n"]
    for source_name, (export_name, arguments, call_arguments) in EXPORTS.items():
        function_id = function_ids[source_name]
        wrappers.append(
            f"int64_t {export_name}({arguments}) "
            f"{{ return rn_fn_{function_id}({call_arguments}); }}\n"
        )
    code += "".join(wrappers)
    OUTPUT.write_text(code, encoding="utf-8")
    print(OUTPUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
