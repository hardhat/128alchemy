#!/usr/bin/env python3
"""Checks the song tables in src/sound.c against src/sound.h.

Three failure modes the compiler cannot catch:
  1. Song.length is uint8_t - a note array longer than 255 entries wraps
     to zero and the song silently never plays.
  2. Each effect has a target duration agreed with the user (see the
     "Sound effects" section of todo.md); a mis-edited note value would
     shift the song off its spec.
  3. The songs[] table is indexed by the SOUND_* IDs in sound.h - if the
     table order and the defines drift apart, sounds play the wrong tune.

The checker parses the NOTE()/REST()/FADE_NOTE() entries of every
static const Note <name>_notes[] table, sums durations (FADE_NOTE =
4x64 ms), and cross-references the songs[] table order against the
sound.h IDs (convention: SOUND_MOVE_CURSOR -> move_cursor_notes).

Run:  python tools/check_songs.py
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOUND_C = ROOT / "src" / "sound.c"
SOUND_H = ROOT / "src" / "sound.h"

# Agreed durations in ms (todo.md, Sound effects); tolerance 10%.
TARGETS = {
    "move_cursor": 250,     # 0.25 s blip
    "slot_a": 250,          # 0.25 s clack
    "slot_b": 250,          # 0.25 s clack, higher
    "recipe_success": 2000, # 2 s discovery fanfare
    "known_recipe": 150,    # very short chirp
    "recipe_fail": 500,     # 0.5 s buzz
    "victory": 30000,       # 30 s victory song
}
TOLERANCE = 0.10
MAX_ENTRIES = 255  # Song.length is uint8_t


def strip_comments(text: str) -> str:
    return re.sub(r"//[^\n]*", "", text)


def parse_note_arrays(src: str) -> dict[str, tuple[int, int]]:
    """name -> (entry_count, total_duration_ms) for each Note table."""
    songs: dict[str, tuple[int, int]] = {}
    for match in re.finditer(
        r"static const Note (\w+)\[\] = \{(.*?)\};", src, re.DOTALL
    ):
        name, body = match.group(1), strip_comments(match.group(2))
        count = 0
        total = 0
        for entry in re.finditer(
            r"NOTE\(FREQ_\w+,\s*(\d+),\s*VOL_\d+\)"
            r"|REST\((\d+)\)"
            r"|FADE_NOTE\((\w+)\)",
            body,
        ):
            note, rest, fade = entry.groups()
            if fade is not None:
                count += 4  # FADE_NOTE expands to four 64 ms notes
                total += 256
            elif rest is not None:
                count += 1
                total += int(rest)
            else:
                count += 1
                total += int(note)
        songs[name.removesuffix("_notes")] = (count, total)
    return songs


def parse_song_table(src: str) -> list[str]:
    """Array names referenced by songs[], in table order (None for the
    slot-0 placeholder)."""
    table = re.search(r"static const Song songs\[\] = \{(.*?)\};", src, re.DOTALL)
    if table is None:
        raise SystemExit("sound.c: songs[] table not found")
    names: list[str | None] = []
    for entry in re.finditer(r"\{([^}]*)\}", strip_comments(table.group(1))):
        fields = [f.strip() for f in entry.group(1).split(",")]
        if len(fields) < 2 or "NULL" in fields[1]:
            names.append(None)  # placeholder slot
        else:
            names.append(fields[1].removesuffix("_notes"))
    return names


def parse_sound_ids(src: str) -> dict[str, int]:
    """ID name -> numeric value for each #define SOUND_<name> <n>."""
    return {
        match.group(1): int(match.group(2))
        for match in re.finditer(r"#define\s+SOUND_(\w+)\s+(\d+)", src)
    }


def main() -> int:
    src = SOUND_C.read_text(encoding="utf-8")
    header = SOUND_H.read_text(encoding="utf-8")
    arrays = parse_note_arrays(src)
    table = parse_song_table(src)
    ids = parse_sound_ids(header)
    failures: list[str] = []

    # 1. Every array: entry count fits uint8_t, duration near its target.
    for name, (count, total) in sorted(arrays.items()):
        if name not in TARGETS:
            failures.append(f"{name}: no target duration in TARGETS")
            continue
        if count > MAX_ENTRIES:
            failures.append(f"{name}: {count} entries > {MAX_ENTRIES} (uint8_t length)")
        target = TARGETS[name]
        low, high = target * (1 - TOLERANCE), target * (1 + TOLERANCE)
        status = "ok" if low <= total <= high else "OFF SPEC"
        if status == "OFF SPEC":
            failures.append(f"{name}: {total} ms, target {target} ms")
        print(f"  {name:<16} {count:>3} entries  {total:>6} ms  "
              f"(target {target:>5} ms)  {status}")

    # 2. songs[] order matches the sound.h IDs (SOUND_X_N -> x_n_notes),
    #    and every defined ID exists in the table.
    if table and table[0] is not None:
        failures.append("songs[0] should be the NULL placeholder")
    for id_name, value in sorted(ids.items(), key=lambda kv: kv[1]):
        expected = id_name.lower()
        if value < 1 or value >= len(table):
            failures.append(f"SOUND_{id_name}={value} out of songs[] range "
                            f"(table has {len(table)} slots)")
            continue
        actual = table[value]
        if actual != expected:
            failures.append(f"SOUND_{id_name}={value} -> songs[{value}] is "
                            f"{actual!r}, expected {expected!r}")
        elif actual not in arrays:
            failures.append(f"SOUND_{id_name}: songs[{value}] references "
                            f"missing table {actual}_notes")
    # Reverse direction: no array left unreachable by an ID.
    covered = {table[v].lower() for v in range(1, len(table)) if table[v]}
    for name in arrays:
        if name not in covered:
            failures.append(f"{name}_notes: not referenced by any SOUND_ ID")

    if failures:
        print("FAIL:")
        for failure in failures:
            print(f"  {failure}")
        return 1
    print(f"all {len(arrays)} songs check out "
          f"({len(table) - 1} IDs, tables within uint8_t, durations on spec)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
