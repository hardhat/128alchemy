#!/usr/bin/env python3
"""Tests for tools/zx0.py (portable ZX0 compressor).

Run:  python tools/test_zx0.py

What is checked:
  1. Round-trip: compress -> decompress (reference decoder, port of the
     C dzx0.c) reproduces the input, for many data shapes, sizes and
     every CLI mode (-q quick, -c classic, -b backwards, +skip).
  2. Fidelity: when the original C tool is available (../zx0/win/zx0.exe
     or ../zx0/src/zx0), its output must be byte-identical to zx0.py.
  3. CLI behavior: output-name inference, -f overwrite rule, and the
     error cases (empty input, skip >= size, existing output, bad flag).

The slow-but-decisive check - byte-identical output for the real
img/gfx_*.zx0 blobs - is done with --project (takes minutes).
"""

from __future__ import annotations

import contextlib
import io
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import zx0

# --- reference decoder (port of src/dzx0.c, the C decompressor) ----------------


def decompress(data: bytes, classic: bool = False) -> bytes:
    """Decompress a ZX0 stream; returns the original bytes.

    Mirrors decompress() from dzx0.c: interlaced Elias gamma bit reader
    with the length backtracked into the offset LSB byte, ring-buffer
    style overlapping copies, end marker 256.
    """
    pos = 0          # input byte position (C: input_index within chunk)
    bit_mask = 0
    bit_value = 0
    backtrack = False
    last_byte = 0
    out = bytearray()
    last_offset = zx0.INITIAL_OFFSET

    def read_byte() -> int:
        nonlocal pos, last_byte
        if pos >= len(data):
            raise ValueError("truncated input")
        last_byte = data[pos]
        pos += 1
        return last_byte

    def read_bit() -> int:
        nonlocal pos, bit_mask, bit_value, backtrack, last_byte
        if backtrack:
            backtrack = False
            return last_byte & 1
        bit_mask >>= 1
        if bit_mask == 0:
            bit_mask = 128
            bit_value = read_byte()
        return 1 if bit_value & bit_mask else 0

    def read_gamma(inverted: bool) -> int:
        value = 1
        while not read_bit():
            value = (value << 1) | (read_bit() ^ inverted)
        return value

    def write_bytes(offset: int, length: int) -> None:
        # C: errors when offset > total output so far; copies may overlap
        # (run-length expansion), one byte at a time.
        if offset > len(out):
            raise ValueError("invalid data in input file")
        start = len(out) - offset
        for k in range(length):
            out.append(out[start + k])

    # C emulates gotos between COPY_LITERALS / COPY_FROM_LAST_OFFSET /
    # COPY_FROM_NEW_OFFSET; "state" 0 = literals, 1 = new offset.
    state = 0
    while True:
        if state == 0:
            # COPY_LITERALS
            length = read_gamma(False)
            for _ in range(length):
                out.append(read_byte())
            if read_bit():
                state = 1
            else:
                # COPY_FROM_LAST_OFFSET
                length = read_gamma(False)
                write_bytes(last_offset, length)
                if read_bit():
                    state = 1
                # else: stay at COPY_LITERALS
        else:
            # COPY_FROM_NEW_OFFSET
            last_offset = read_gamma(not classic)
            if last_offset == 256:
                # end marker: C checks no unread input bytes remain
                if pos != len(data):
                    raise ValueError("input file too long")
                return bytes(out)
            last_offset = last_offset * 128 - (read_byte() >> 1)
            backtrack = True
            length = read_gamma(False) + 1
            write_bytes(last_offset, length)
            state = 0 if not read_bit() else 1

    # unreachable


# --- test data shapes -----------------------------------------------------------


def sample_data() -> list[tuple[str, bytes]]:
    rng = random.Random(128)  # fixed seed: reproducible failures
    # Keep sizes small (<~2 KB) so the whole suite stays fast; the
    # 16 KB game blobs are covered by --project instead.  Sizes above
    # 128 bytes still exercise multi-byte offset coding.
    return [
        ("zeros", bytes(1024)),
        ("one-byte-run", b"A" * 1024),
        ("two-byte-repeat", b"AB" * 512),
        ("random", bytes(rng.randrange(256) for _ in range(1024))),
        ("sparse-random", bytes(rng.choice(b"\x00\x01\x10\x20\xff") for _ in range(1024))),
        ("tiles-like", bytes(rng.choice(b"\x00\x00\x00\x01\x02\x03") for _ in range(2048))),
        ("text", b"the quick brown fox jumps over the lazy dog. " * 20),
        ("tiny", b"\x00"),
        ("tiny2", b"\x41"),
        ("tiny3", b"\x41\x42"),
        ("counter", bytes(i & 0xFF for i in range(1024))),
    ]


def find_c_tool() -> str | None:
    """Locate the original C zx0 binary, if any is around."""
    candidates = [
        ROOT.parent / "zx0" / "win" / "zx0.exe",
        ROOT.parent / "zx0" / "src" / "zx0",
    ]
    for p in candidates:
        if p.exists():
            return str(p)
    return None


# --- tests -----------------------------------------------------------------------


FAILURES: list[str] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    status = "PASS" if ok else "FAIL"
    print(f"{name:<44} {status}" + (f"  {detail}" if detail else ""))
    if not ok:
        FAILURES.append(name)


def run_cli(args: list[str], expect_ok: bool = True) -> tuple[int, str, str]:
    proc = subprocess.run(
        [sys.executable, str(ROOT / "tools" / "zx0.py"), *args],
        capture_output=True, text=True,
    )
    return proc.returncode, proc.stdout, proc.stderr


def quiet_compress(data: bytes, **kwargs) -> bytes:
    """compress_file with the optimizer's progress dots suppressed."""
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        return zx0.compress_file(data, **kwargs)


def test_roundtrips() -> None:
    for name, data in sample_data():
        # default mode
        comp = quiet_compress(data)
        try:
            ok = decompress(comp) == data
        except ValueError:
            ok = False
        check(f"roundtrip default: {name}", ok)

        # quick mode (-q): smaller offset search, still valid ZX0
        comp = quiet_compress(data, quick=True)
        try:
            ok = decompress(comp) == data
        except ValueError:
            ok = False
        check(f"roundtrip -q:      {name}", ok)

        # classic mode (-c): no inverted gamma coding
        comp = quiet_compress(data, classic=True)
        try:
            ok = decompress(comp, classic=True) == data
        except ValueError:
            ok = False
        check(f"roundtrip -c:      {name}", ok)

        # NOTE: backwards mode (-b) is not round-trip tested here: the
        # stream is only decodable by a *backwards* decoder (the PC dzx0.c
        # has none), so it is covered by the C-tool fidelity test instead.


def test_backwards_fidelity() -> None:
    """-b output must match the C tool (only portable check available)."""
    tool = find_c_tool()
    if tool is None:
        print("backwards (-b) fidelity:        SKIP  (no ../zx0 binary found)")
        return
    rng = random.Random(42)
    cases = {
        "b-zeros": bytes(500),
        "b-random": bytes(rng.randrange(256) for _ in range(500)),
        "b-pattern": (b"zeal\x00\x01\x02" * 100),
    }
    with tempfile.TemporaryDirectory() as tmp:
        for name, data in cases.items():
            src = Path(tmp) / f"{name}.bin"
            src.write_bytes(data)
            proc = subprocess.run([tool, "-b", "-f", str(src)], capture_output=True)
            c_out = Path(str(src) + ".zx0").read_bytes() if proc.returncode == 0 else b""
            py_out = quiet_compress(data, backwards=True)
            same = c_out and c_out == py_out
            check(f"byte-identical -b: {name}", same,
                  f"(C {len(c_out)}B vs py {len(py_out)}B)" if not same else "")
            os.remove(Path(str(src) + ".zx0"))


def test_skip() -> None:
    data = b"HEADER!" + bytes((i * 31 + 7) & 0xFF for i in range(2000))
    skip = 7
    comp = zx0.compress_file(data, skip=skip)
    check("roundtrip +skip", decompress(comp) == data[skip:])
    # CLI form: "+7" is the C tool's skip syntax
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "payload.bin"
        src.write_bytes(data)
        rc, out, err = run_cli(["+7", str(src)])
        ok = rc == 0 and "partially" in out
        check("cli +skip accepted", ok, err.strip() if not ok else "")


def test_fidelity_vs_c_tool() -> None:
    tool = find_c_tool()
    if tool is None:
        print("fidelity vs C tool:             SKIP  (no ../zx0 binary found)")
        return
    rng = random.Random(99)
    cases = {
        "small-zeros": bytes(500),
        "small-random": bytes(rng.randrange(256) for _ in range(500)),
        "pattern": (b"zeal\x00\x01\x02" * 100),
        "medium": bytes(rng.choice(b"\x00\x01\x02\x03\x80\xff") for _ in range(1500)),
    }
    with tempfile.TemporaryDirectory() as tmp:
        for name, data in cases.items():
            src = Path(tmp) / f"{name}.bin"
            src.write_bytes(data)
            # C tool
            proc = subprocess.run([tool, "-f", str(src)], capture_output=True)
            c_out = Path(str(src) + ".zx0").read_bytes() if proc.returncode == 0 else b""
            # python port
            py_out = quiet_compress(data)
            same = c_out and c_out == py_out
            check(f"byte-identical vs C: {name}", same,
                  f"(C {len(c_out)}B vs py {len(py_out)}B)" if not same else "")
            os.remove(Path(str(src) + ".zx0"))


def test_cli_behavior() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)

        # output-name inference: input.x -> input.x.zx0
        src = tmp / "data.bin"
        src.write_bytes(b"\x00" * 100 + b"\x01" * 100)
        rc, out, err = run_cli([str(src)])
        check("cli infers .zx0 name", rc == 0 and (tmp / "data.bin.zx0").exists(), err.strip())

        # explicit output name
        dst = tmp / "out.zx0"
        rc, _, err = run_cli([str(src), str(dst)])
        check("cli explicit output", rc == 0 and dst.exists(), err.strip())

        # existing output without -f must fail
        rc, _, err = run_cli([str(src), str(dst)])
        check("cli refuses existing output", rc == 1 and "Already existing" in err)

        # -f overwrites
        rc, _, err = run_cli(["-f", str(src), str(dst)])
        check("cli -f overwrites", rc == 0)

        # empty input
        empty = tmp / "empty.bin"
        empty.write_bytes(b"")
        rc, _, err = run_cli([str(empty)])
        check("cli rejects empty input", rc == 1 and "Empty input" in err)

        # skip >= size (src is 200 bytes)
        rc, _, err = run_cli(["+200", str(src)])
        check("cli rejects full skip", rc == 1 and "Skipping entire" in err)

        # invalid parameter
        rc, _, err = run_cli(["-z", str(src)])
        check("cli rejects bad flag", rc == 1 and "Invalid parameter" in err)

        # missing arguments -> usage
        rc, _, err = run_cli([])
        check("cli prints usage", rc == 1 and "Usage:" in err)


def test_project_blobs() -> None:
    """The decisive check: byte-identical output for the real game images."""
    img = ROOT / "img"
    tool = find_c_tool()
    if tool is None:
        print("project blobs fidelity:         SKIP  (no ../zx0 binary found)")
        return
    for name in ("gfx_aa", "gfx_ab", "gfx_ac", "gfx_ad"):
        src = img / name
        ref = img / f"{name}.zx0"
        if not src.exists():
            print(f"project blob {name}:            SKIP  (missing)")
            continue
        data = src.read_bytes()
        # the checked-in .zx0 must decode to the source (sanity of the reference)
        try:
            ok_ref = decompress(ref.read_bytes()) == data
        except ValueError:
            ok_ref = False
        check(f"checked-in {name}.zx0 decodes", ok_ref)
        py_out = quiet_compress(data)
        proc = subprocess.run([tool, "-f", str(src)], capture_output=True)
        c_out = Path(str(src) + ".zx0").read_bytes()
        check(f"project {name} == C tool", py_out == c_out == ref.read_bytes(),
              f"(C {len(c_out)}B, py {len(py_out)}B)")
        os.remove(Path(str(src) + ".zx0"))


def main(argv: list[str] | None = None) -> int:
    global FAILURES
    argv = argv if argv is not None else sys.argv[1:]
    project = "--project" in argv

    print("== zx0.py tests ==")
    test_roundtrips()
    test_skip()
    test_backwards_fidelity()
    test_fidelity_vs_c_tool()
    test_cli_behavior()
    if project:
        test_project_blobs()

    print()
    if FAILURES:
        print(f"{len(FAILURES)} failure(s): {', '.join(FAILURES)}")
        return 1
    print("all tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
