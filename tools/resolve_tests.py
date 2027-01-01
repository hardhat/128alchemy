#!/usr/bin/env python3
"""Resolve @token memory addresses in headless console test scripts.

The tests/*_headless.txt console scripts used to hardcode addresses from
bin/128alch.map, and those addresses shift on every rebuild (code growth in
any linked file moves _TEXT and with it every data symbol).  They now carry
tokens instead:

    @game               the `game` struct (symbol _game in the link map)
    @game.count         a struct field; offsets are parsed from src/game.c
    @game+13            a byte offset from a symbol (inventory slot 13)
    @pad1               any other linker symbol (leading underscore stripped)

tools/resolve_tests.py expands every token against the current link map and
struct layout before a test run, so test scripts never go stale:

    python tools/resolve_tests.py             # write build/tests/*_headless.txt
    python tools/resolve_tests.py --print     # resolved text on stdout
    python tools/resolve_tests.py --table     # dump the token table and exit

tools/run_headless.py does resolve + run + report in one step.  Unknown
tokens are a hard error, so a renamed/removed symbol fails loudly instead
of resolving to a stale address.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

FIELD_TYPES = {
    "uint8_t": 1,
    "int8_t": 1,
    "bool": 1,
    "char": 1,
    "uint16_t": 2,
    "int16_t": 2,
}

# Struct fields every test relies on.  The resolver fails loudly if game.c
# stops defining them, so a struct edit cannot silently misplace every
# @game.* token.
REQUIRED_FIELDS = (
    "inventory",
    "count",
    "old_active",
    "active",
    "top",
    "ingredient_a",
    "ingredient_b",
    "last_result",
    "combine_failed",
)

SYM_LINE_RE = re.compile(r"^\s*([0-9A-Fa-f]{8})\s+([A-Za-z_][A-Za-z0-9_]*)\s")
FIELD_LINE_RE = re.compile(
    r"^\s*(uint8_t|int8_t|uint16_t|int16_t|bool|char)\s+"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[\s*(\d+)\s*\])?\s*;"
)
TOKEN_RE = re.compile(r"@([A-Za-z_][A-Za-z0-9_.]*)(?:\+(\d+)|-(\d+))?")


def load_map_symbols(map_path: Path) -> dict[str, int]:
    """Symbol name (leading underscores stripped) -> virtual address."""
    syms: dict[str, int] = {}
    text = map_path.read_text(encoding="utf-8", errors="replace")
    for line in text.splitlines():
        m = SYM_LINE_RE.match(line)
        if m:
            key = m.group(2).lstrip("_")
            syms.setdefault(key, int(m.group(1), 16))
    return syms


def parse_struct_fields(c_path: Path, struct_name: str = "Game") -> dict[str, int]:
    """Field name -> byte offset, parsed from the struct definition in C."""
    text = c_path.read_text(encoding="utf-8")
    m = re.search(r"struct\s+" + struct_name + r"\s*\{(.*?)\}\s*\w+\s*;", text, re.S)
    if not m:
        sys.exit(f"error: struct {struct_name} not found in {c_path}")
    fields: dict[str, int] = {}
    offset = 0
    for line in m.group(1).splitlines():
        fm = FIELD_LINE_RE.match(line)
        if not fm:
            continue
        size = FIELD_TYPES[fm.group(1)]
        n = int(fm.group(3)) if fm.group(3) else 1
        fields[fm.group(2)] = offset
        offset += size * n
    missing = [f for f in REQUIRED_FIELDS if f not in fields]
    if missing:
        sys.exit(f"error: struct Game is missing fields: {', '.join(missing)}")
    return fields


def build_table(map_path: Path, src_path: Path) -> dict[str, int]:
    """token name -> absolute address."""
    syms = load_map_symbols(map_path)
    fields = parse_struct_fields(src_path)
    base = syms.get("game")
    if base is None:
        sys.exit(f"error: no _game symbol in {map_path}")
    table = dict(syms)
    for name, off in fields.items():
        table["game." + name] = base + off
    return table


def resolve_text(text: str, table: dict[str, int]) -> str:
    """Expand every @token on command lines; comment lines pass through.

    The console parser only treats lines starting with '#' as comments, so
    the resolver mirrors that: comment lines are prose for humans and are
    never scanned or rewritten.  Unknown tokens on command lines abort with
    the offending line numbers.
    """
    lines = text.splitlines()
    unknown: dict[str, list[int]] = {}
    for lineno, line in enumerate(lines, 1):
        if line.startswith("#"):
            continue
        for m in TOKEN_RE.finditer(line):
            if m.group(1) not in table:
                unknown.setdefault(m.group(1), []).append(lineno)
    if unknown:
        for name, linenos in sorted(unknown.items()):
            print(
                f"error: unknown token @{name} (lines {', '.join(map(str, linenos))})",
                file=sys.stderr,
            )
        sys.exit(2)

    def repl(m: re.Match) -> str:
        addr = table[m.group(1)]
        delta = int(m.group(2) or 0) - int(m.group(3) or 0)
        return f"0x{addr + delta:04X}"

    resolved = [
        line if line.startswith("#") else TOKEN_RE.sub(repl, line)
        for line in lines
    ]
    return "\n".join(resolved) + ("\n" if text.endswith("\n") else "")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Resolve @token addresses in headless console test scripts."
    )
    ap.add_argument(
        "files",
        nargs="*",
        help="console scripts to resolve (default: tests/*_headless.txt)",
    )
    ap.add_argument("--map", type=Path, default=ROOT / "bin" / "128alch.map")
    ap.add_argument("--src", type=Path, default=ROOT / "src" / "game.c")
    ap.add_argument("--out", type=Path, help="output dir (default: build/tests)")
    ap.add_argument("--print", action="store_true", help="resolved text to stdout")
    ap.add_argument("--table", action="store_true", help="dump the token table and exit")
    args = ap.parse_args(argv)

    table = build_table(args.map, args.src)

    if args.table:
        for name in sorted(table):
            print(f"@{name:<26} 0x{table[name]:04X}")
        return 0

    files = (
        [Path(f) for f in args.files]
        if args.files
        else sorted((ROOT / "tests").glob("*_headless.txt"))
    )

    if args.print:
        for f in files:
            print(resolve_text(f.read_text(encoding="utf-8"), table), end="")
        return 0

    out = args.out or ROOT / "build" / "tests"
    out.mkdir(parents=True, exist_ok=True)
    for f in files:
        dest = out / f.name
        dest.write_text(resolve_text(f.read_text(encoding="utf-8"), table), encoding="utf-8")
        print(f"resolved {f.name} -> {dest}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
