#!/usr/bin/env python3
"""Save-feature scenario for 128alchemy: three emulator runs sharing one
host dir mounted as H:, with host-side verification of the save files.

The single-run tests/ runner (run_headless.py) cannot express these checks -
a save scenario needs state to survive between emulator runs, and the proof
lives in files on the host, not in the guest's memory:

  phase 1 (save-fresh):   fresh boot (no save on H:) -> discover pressure
                          (air+air).  The discovery hook writes
                          128alch.sav (5 elements); no .bak exists yet.
  phase 2 (reload+rotate): boot again -> the 5-element primary loads.
                          Discover steam (water+fire): the re-save rotates
                          the old file into 128alch.sav.bak and writes the
                          6-element save to the primary.
  phase 3 (bak fallback):  the driver corrupts the primary on the host, then
                          boots.  The corrupt file fails validation, so the
                          game loads the .bak copy (5 elements) - and neither
                          file is rewritten (the run ends at `quit`, which
                          bypasses the guest exit path, and no discovery
                          happens).

Why `quit` and not a natural ESC exit: the console's `quit` sets
quit_requested and exits the emulator without running the guest's exit path,
so these phases verify discovery-time saves only.  The exit-path final save
(game_save() in main) is covered by the manual interactive test list.

Requires a HostFS-capable ROM (default.img); make test-save passes it via
HOSTFS_ROM.  The plain `make test` ROM (os_with_romdisk.img) has no guest
HostFS support - that is the no-writable-drive warning path, already covered
by the six-test battery.

    python tools/run_save_test.py            # all three phases
    make test-save

Logs, resolved scripts and the H: tree stay in the scratch dir (printed at
the end) for inspection.  Exit code 0 = all phases passed.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import resolve_tests

ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[a-zA-Z]")
FAIL_RE = re.compile(r"Memory 0x[0-9A-Fa-f]+: expected|Invalid byte|Uncaught|Traceback")
DONE_MARKER = "[CONSOLE] Quit"

SAVE_NAME = "128alch.sav"
BAK_NAME = "128alch.sav.bak"

# Fresh-boot seed (game.c): air water earth fire.
SEED_IDS = [0x00, 0x62, 0x17, 0x1D]
PRESSURE = 0x42  # air + air
STEAM = 0x53     # water + fire


def save_problems(path: Path, count: int, ids: list[int]) -> list[str]:
    """Validate one save file against the expected state; [] = all good."""
    if not path.exists():
        return [f"{path.name}: missing"]
    data = path.read_bytes()
    problems: list[str] = []
    if data[:4] != b"128A":
        problems.append(f"{path.name}: bad magic {data[:4]!r}")
    if len(data) != 6 + count + 2:
        problems.append(f"{path.name}: size {len(data)}, expected {6 + count + 2}")
        return problems  # offsets below would be meaningless
    if data[4] != 1:
        problems.append(f"{path.name}: version {data[4]}, expected 1")
    if data[5] != count:
        problems.append(f"{path.name}: count {data[5]}, expected {count}")
    got_ids = list(data[6 : 6 + count])
    if got_ids != ids:
        problems.append(f"{path.name}: ids {[hex(i) for i in got_ids]}, expected {[hex(i) for i in ids]}")
    checksum = sum(data[:-2]) & 0xFFFF
    stored = data[-2] | (data[-1] << 8)
    if checksum != stored:
        problems.append(f"{path.name}: checksum 0x{stored:04X}, computed 0x{checksum:04X}")
    return problems


def run_phase(
    args: argparse.Namespace,
    work: Path,
    hostfs: Path,
    table: dict[str, int],
    script_name: str,
    log_name: str,
    log_need: list[str],
    log_forbid: list[str],
) -> tuple[list[str], str]:
    """Resolve + run one console script; return (problems, cleaned log text)."""
    script = ROOT / "tests" / script_name
    resolved = resolve_tests.resolve_text(script.read_text(encoding="utf-8"), table)
    resolved_path = work / f"{log_name}_resolved.txt"
    resolved_path.write_text(resolved, encoding="utf-8")

    log_path = work / f"{log_name}.log"
    problems: list[str] = []
    try:
        with open(resolved_path, "rb") as sin, open(log_path, "wb") as slog:
            subprocess.run(
                [
                    str(args.emu), "--console",
                    "--rom", str(args.rom),
                    "--hostfs", str(hostfs),
                    "--uprog", str(args.bin),
                ],
                stdin=sin,
                stdout=slog,
                stderr=subprocess.STDOUT,
                cwd=work,
                timeout=args.timeout,
            )
    except subprocess.TimeoutExpired:
        problems.append(f"{script_name}: emulator timed out")

    text = ANSI_RE.sub("", log_path.read_text(encoding="utf-8", errors="replace")) if log_path.exists() else ""
    problems += FAIL_RE.findall(text)
    if DONE_MARKER not in text:
        problems.append(f"{script_name}: run did not reach '[CONSOLE] Quit'")
    for needle in log_need:
        if needle not in text:
            problems.append(f"{script_name}: log missing {needle!r}")
    for needle in log_forbid:
        if needle in text:
            problems.append(f"{script_name}: log contains forbidden {needle!r}")
    return problems, text


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Run the save-feature scenario (3 phases, one H: tree).")
    ap.add_argument(
        "--emu",
        type=Path,
        default=ROOT.parent / "Zeal-NativeEmulator" / "build-win64" / "zeal-headless.exe",
    )
    default_rom = Path(os.environ.get("APPDATA", "")) / ".zeal8bit" / "roms" / "default.img"
    ap.add_argument("--rom", type=Path, default=default_rom, help="HostFS-capable ROM image")
    ap.add_argument("--bin", type=Path, default=ROOT / "bin" / "128alch.bin")
    ap.add_argument("--map", type=Path, default=ROOT / "bin" / "128alch.map")
    ap.add_argument("--timeout", type=int, default=600, help="seconds per phase")
    ap.add_argument("--workdir", type=Path, help="scratch dir (default: fresh temp dir)")
    args = ap.parse_args(argv)

    for attr in ("emu", "rom", "bin", "map"):
        setattr(args, attr, getattr(args, attr).resolve())

    for p, what in ((args.emu, "emulator"), (args.rom, "HostFS ROM"), (args.bin, "game binary")):
        if not p.exists():
            sys.exit(f"error: {what} not found: {p}")
    if not args.map.exists():
        sys.exit(f"error: link map not found: {args.map} - run make first")

    table = resolve_tests.build_table(args.map, ROOT / "src" / "game.c")

    work = args.workdir or Path(tempfile.mkdtemp(prefix="alch-save-"))
    work.mkdir(parents=True, exist_ok=True)
    hostfs = work / "hostfs"
    # Fresh H: tree per scenario run: phase 1 must see "no save" to start
    # from the seed.  A leftover tree would silently change what the phase
    # verifies.
    if hostfs.exists():
        shutil.rmtree(hostfs)
    hostfs.mkdir()

    all_problems: list[tuple[str, list[str]]] = []

    # ---- phase 1: fresh boot, discover pressure, autosave ----------------
    problems, _ = run_phase(
        args, work, hostfs, table, "save_phase1.txt", "phase1",
        log_need=[
            "Save: location H:/128alch.sav (H: fallback)",  # cwd (A:) probe failed, H: won
            "Save: no valid save - starting fresh",
            "Save: wrote H:/128alch.sav (5 elements)",
        ],
        log_forbid=["no writable location"],
    )
    # Host side: the 5-element save exists; no .bak yet (nothing to back up).
    problems += save_problems(hostfs / SAVE_NAME, 5, SEED_IDS + [PRESSURE])
    if (hostfs / BAK_NAME).exists():
        problems.append(f"{BAK_NAME}: should not exist after the first save")
    all_problems.append(("phase1 save-fresh", problems))

    # ---- phase 2: reload the primary, discover steam, rotate to .bak ----
    problems, _ = run_phase(
        args, work, hostfs, table, "save_phase2.txt", "phase2",
        log_need=[
            "Save: loaded 5 elements",
            "Save: wrote H:/128alch.sav (6 elements)",
        ],
        log_forbid=["(from .bak)", "no valid save", "no writable location"],
    )
    problems += save_problems(hostfs / SAVE_NAME, 6, SEED_IDS + [PRESSURE, STEAM])
    problems += save_problems(hostfs / BAK_NAME, 5, SEED_IDS + [PRESSURE])
    all_problems.append(("phase2 reload+rotate", problems))

    # ---- phase 3: corrupt the primary, boot, expect the .bak fallback ----
    primary = hostfs / SAVE_NAME
    if not primary.exists():
        # Phase 2 failed to leave a primary; there is nothing to corrupt.
        all_problems.append(("phase3 bak-fallback", [f"{SAVE_NAME}: missing - phase 2 did not produce a save"]))
    else:
        corrupted = b"\x00\x00\x00\x00" + primary.read_bytes()[4:]  # kill the magic
        primary.write_bytes(corrupted)
        problems, _ = run_phase(
            args, work, hostfs, table, "save_phase3.txt", "phase3",
            log_need=[
                # The in-guest `expect mem @game.count 0x05` is the real
                # proof the .bak loaded (a fresh start is count=4 and fails).
                "Save: loaded 5 elements (from .bak)",
            ],
            log_forbid=["Save: wrote", "no valid save", "no writable location"],
        )
        # Nothing was rewritten: the corrupt primary stays corrupt (a failed
        # load must not destroy it) and the .bak is still the valid old save.
        if primary.read_bytes() != corrupted:
            problems.append(f"{SAVE_NAME}: was rewritten during the fallback boot")
        problems += save_problems(hostfs / BAK_NAME, 5, SEED_IDS + [PRESSURE])
        all_problems.append(("phase3 bak-fallback", problems))

    failures = 0
    for name, problems in all_problems:
        mark = "PASS" if not problems else "FAIL"
        print(f"{name:<22} {mark}")
        if problems:
            failures += 1
            for p in problems[:5]:
                print(f"    {p}")
            if len(problems) > 5:
                print(f"    ... and {len(problems) - 5} more")

    print(f"\nscratch dir: {work}  (H: tree: {hostfs})")
    print(f"{len(all_problems) - failures}/{len(all_problems)} save phases passed")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
