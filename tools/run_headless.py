#!/usr/bin/env python3
"""Run the 128alchemy headless console tests and report pass/fail.

Each script in tests/ is resolved (@tokens -> addresses from bin/128alch.map
and src/game.c) into a scratch dir, piped to zeal-headless --console, and the
log is scanned for failed checks.  A test passes when the run reaches its
final `quit` ("[CONSOLE] Quit") with no memory mismatch and no console parser
errors.

    python tools/run_headless.py              # every test
    python tools/run_headless.py combine      # just combine
    python tools/run_headless.py --timeout 300 scroll

Logs and screenshots stay in the scratch dir (printed at the end) for
inspection.  Exit code 0 = all passed.
"""

from __future__ import annotations

import argparse
import re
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


def find_tests(names: list[str]) -> list[Path]:
    tests_dir = ROOT / "tests"
    if names:
        return [tests_dir / f"{n}_headless.txt" for n in names]
    return sorted(tests_dir.glob("*_headless.txt"))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Resolve, run and report the headless console tests."
    )
    ap.add_argument("names", nargs="*", help="test names, e.g. combine help recipes scroll")
    ap.add_argument(
        "--emu",
        type=Path,
        default=ROOT.parent / "Zeal-NativeEmulator" / "build-win64" / "zeal-headless.exe",
    )
    ap.add_argument(
        "--rom",
        type=Path,
        default=ROOT.parent / "Zeal-8-bit-OS" / "build" / "os_with_romdisk.img",
    )
    ap.add_argument("--bin", type=Path, default=ROOT / "bin" / "128alch.bin")
    ap.add_argument("--map", type=Path, default=ROOT / "bin" / "128alch.map")
    ap.add_argument("--src", type=Path, default=ROOT / "src" / "game.c")
    ap.add_argument("--timeout", type=int, default=600, help="seconds per test")
    ap.add_argument("--workdir", type=Path, help="scratch dir (default: fresh temp dir)")
    args = ap.parse_args(argv)

    # Normalize all path arguments to absolute: `make test` (and any other
    # caller) may pass repo-relative paths, but the emulator runs with cwd
    # set to the per-test scratch dir, where relative paths would resolve
    # against the wrong directory.
    for attr in ("emu", "rom", "bin", "map", "src"):
        setattr(args, attr, getattr(args, attr).resolve())

    for p, what in ((args.emu, "emulator"), (args.rom, "OS image"), (args.bin, "game binary")):
        if not p.exists():
            sys.exit(f"error: {what} not found: {p}")
    if not args.map.exists():
        sys.exit(f"error: link map not found: {args.map} - run make first")

    # Staleness warning: any source newer than the binary means the tests
    # would run against an older build.
    bin_mtime = args.bin.stat().st_mtime
    stale = [p for p in (ROOT / "src").iterdir() if p.stat().st_mtime > bin_mtime]
    if stale:
        print("warning: sources newer than the binary - rebuild before trusting results:")
        for p in stale:
            print(f"  {p}")

    table = resolve_tests.build_table(args.map, args.src)

    work = args.workdir or Path(tempfile.mkdtemp(prefix="alch-headless-"))
    work.mkdir(parents=True, exist_ok=True)

    scripts = find_tests(args.names)
    if not scripts:
        sys.exit("error: no test scripts found")

    failures = 0
    for script in scripts:
        name = script.stem.replace("_headless", "")
        resolved = resolve_tests.resolve_text(script.read_text(encoding="utf-8"), table)
        script_path = work / f"{name}_resolved.txt"
        script_path.write_text(resolved, encoding="utf-8")

        log_path = work / f"{name}.log"
        status = "PASS"
        problems: list[str] = []
        try:
            with open(script_path, "rb") as sin, open(log_path, "wb") as slog:
                proc = subprocess.run(
                    [str(args.emu), "--console", "--rom", str(args.rom), "--uprog", str(args.bin)],
                    stdin=sin,
                    stdout=slog,
                    stderr=subprocess.STDOUT,
                    cwd=work,
                    timeout=args.timeout,
                )
        except subprocess.TimeoutExpired:
            status = "FAIL"
            problems = ["emulator timed out"]
        else:
            text = ANSI_RE.sub("", log_path.read_text(encoding="utf-8", errors="replace"))
            problems = FAIL_RE.findall(text)
            if DONE_MARKER not in text:
                problems.append("run did not reach '[CONSOLE] Quit'")
            if problems:
                status = "FAIL"

        mark = "PASS" if status == "PASS" else "FAIL"
        print(f"{name:<10} {mark}  log: {log_path}")
        if problems:
            failures += 1
            for p in problems[:5]:
                print(f"    {p}")
            if len(problems) > 5:
                print(f"    ... and {len(problems) - 5} more")

    print(f"\nscratch dir: {work}")
    print(f"{len(scripts) - failures}/{len(scripts)} tests passed")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
