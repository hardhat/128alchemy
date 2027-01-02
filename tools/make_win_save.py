#!/usr/bin/env python3
"""Generate a 128alchemy save file that is one element short of the win,
for testing the victory song (or any late-game combine) interactively.

The save holds every element except the one named by --missing (default
"wire", id 101 - the result of electricity + metal, the final recipe in
the table).  Boot the game with this save loaded, combine those two
ingredients and count goes 101 -> 102: the win banner appears and the
30 s victory song plays (uninterruptible - sound.c ignores every
sound_play() request while it runs).

Save file format (src/save.c, version 1):

    magic "128A" | version(1) | count | element ids | 16-bit LE checksum

The checksum is the 16-bit sum of all preceding bytes; save_valid() also
rejects ids >= 102, so this generator mirrors both rules before writing.

Usage:
    python tools/make_win_save.py                 # writes ./winsave
    python tools/make_win_save.py -o H:/winsave   # somewhere the guest can see
    python tools/make_win_save.py --missing mud   # any other element

The guest takes the save NAME as a launch parameter (1-11 chars):

    128alch winsave     # looks for "winsave" in the current directory,
                        # then H:/, then B:/  (save.c save_init)

Use a name of your own so a real save is not clobbered.  (Naming the
output 128alch.sav would replace the default slot; the game backs up
whatever is on disk the first time it saves, but only AFTER the
overwrite - the old file is gone by then.)

End-to-end proof without audio:  python tools/verify_win_save.py
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME_C = ROOT / "src" / "game.c"

# Mirrors save.c: SAVE_MAGIC / SAVE_VERSION / SAVE_MAX_COUNT.
MAGIC = b"128A"
VERSION = 1
MAX_COUNT = 102


def parse_tables() -> tuple[dict[str, int], dict[str, tuple[str, str]]]:
    """name->id for elements[], and result->(e1,e2) for recipes[],
    parsed from src/game.c (the tables are the only {string,int} /
    {string,string,string} brace lists in the file, but we anchor to
    the declarations anyway so unrelated code can never confuse us)."""
    src = GAME_C.read_text(encoding="utf-8")
    elements_src = re.search(
        r"const Element elements\[\]\s*=\s*\{(.*?)\};", src, re.DOTALL
    ).group(1)
    recipes_src = re.search(
        r"const Recipe recipes\[\]\s*=\s*\{(.*?)\};", src, re.DOTALL
    ).group(1)
    elements = {
        m.group(1): int(m.group(2))
        for m in re.finditer(r'\{"([^"]+)",\s*(\d+)\}', elements_src)
    }
    recipes = {
        m.group(1): (m.group(2), m.group(3))
        for m in re.finditer(r'\{"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"\}', recipes_src)
    }
    return elements, recipes


def build_save(ids: list[int]) -> bytes:
    data = bytearray(MAGIC)
    data.append(VERSION)
    data.append(len(ids))
    data.extend(ids)
    checksum = sum(data) & 0xFFFF
    data.append(checksum & 0xFF)
    data.append(checksum >> 8)
    return bytes(data)


def validate(data: bytes, ids: list[int]) -> None:
    """Mirror of save.c save_valid() + the id-list we intended to write."""
    assert MAGIC == data[:4], "bad magic"
    assert 8 <= len(data) <= 4 + 1 + 1 + MAX_COUNT + 2, "bad size"
    assert data[4] == VERSION, "bad version"
    assert len(data) == 6 + len(ids) + 2, "count/size mismatch"
    assert all(0 <= i < MAX_COUNT for i in ids), "id out of range"
    assert sum(data[:-2]) & 0xFFFF == (data[-2] | (data[-1] << 8)), "bad checksum"


def slot_of(element_id: int, missing_id: int) -> int:
    """Inventory row (0-based) an element id occupies in the generated
    save: ids ascend from 0 with `missing_id` skipped."""
    return element_id if element_id < missing_id else element_id - 1


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Generate a one-element-short save for victory-sound testing."
    )
    ap.add_argument("-o", "--output", type=Path, default=ROOT / "winsave",
                    help="output file (default: ./winsave)")
    ap.add_argument("--missing", default="wire",
                    help="element to leave out: name (default: wire) or id 0-101")
    args = ap.parse_args(argv)

    elements, recipes = parse_tables()

    # Resolve --missing: a bare number is an id, anything else a name.
    if args.missing.isdigit():
        missing_id = int(args.missing)
        if not 0 <= missing_id < MAX_COUNT:
            sys.exit(f"error: id {missing_id} out of range 0-{MAX_COUNT - 1}")
        missing_name = next(n for n, i in elements.items() if i == missing_id)
    else:
        if args.missing not in elements:
            sys.exit(f"error: unknown element {args.missing!r}")
        missing_id = elements[args.missing]
        missing_name = args.missing

    if missing_name not in recipes:
        sys.exit(f"error: {missing_name} is not any recipe's result - it is not "
                 f"the last element of a winning path (try 'wire')")
    e1, e2 = recipes[missing_name]

    ids = [i for i in range(MAX_COUNT) if i != missing_id]
    assert len(ids) == MAX_COUNT - 1
    data = build_save(ids)
    validate(data, ids)

    args.output.write_bytes(data)

    print(f"wrote {args.output} ({len(data)} bytes, {len(ids)} elements, "
          f"missing {missing_name} id {missing_id})")
    print(f"winning combine: {e1} + {e2} -> {missing_name}")
    print(f"in this save's inventory (name order): "
         f"{e1} is row {slot_of(elements[e1], missing_id) + 1}, "
         f"{e2} is row {slot_of(elements[e2], missing_id) + 1} (1-based)")
    print(f"launch: 128alch {args.output.name}   "
          f"(name must be 1-11 chars; save.c rejects longer)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
