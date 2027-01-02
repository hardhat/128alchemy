#!/usr/bin/env python3
"""Portable ZX0 compressor - Python port of zx0 v2.2 by Einar Saukas.

Faithful, behavior-preserving port of the C sources in ../zx0/src
(zx0.c + optimize.c + compress.c + memory.c), so compressed output is
byte-identical to the original tool and decodes with any ZX0 decoder
(for example the dzx0_standard Z80 decoder used by 128alchemy).

Usage (same as the C tool):

    zx0.py [-f] [-c] [-b] [-q] [+skip] input [output.zx0]

      -f      Force overwrite of output file
      -c      Classic file format (v1.*)
      -b      Compress backwards
      -q      Quick non-optimal compression

With no output name, ".zx0" is appended to the input name.  A positive
skip value must be passed as "+n" (same as the C tool): the input is
then compressed starting at byte n.

Only the Python standard library is used, so this runs anywhere Python
runs - no zx0.exe needed.  See tools/test_zx0.py for tests.

Trade-off: the optimal-search optimizer is pure Python, so it is much
slower than the C tool (~1 min per 16 KB blob on a recent laptop, vs
~10 s for the C binary).  The output is identical either way; only
clean builds that regenerate the img/*.zx0 blobs pay this cost.
"""

from __future__ import annotations

import os
import sys

# --- constants (zx0.h / optimize.c / compress.c) -------------------------------

INITIAL_OFFSET = 1

MAX_OFFSET_ZX0 = 32640  # full offset range
MAX_OFFSET_ZX7 = 2176   # "quick" mode (-q) offset range
MAX_SCALE = 50          # progress-dot scaling


def offset_ceiling(index: int, offset_limit: int) -> int:
    """Port of offset_ceiling() from optimize.c."""
    if index > offset_limit:
        return offset_limit
    if index < INITIAL_OFFSET:
        return INITIAL_OFFSET
    return index


def atoi(text: str) -> int:
    """C atoi() semantics: optional whitespace/sign, leading digits only."""
    text = text.lstrip()
    sign = 1
    if text[:1] in ("+", "-"):
        if text[0] == "-":
            sign = -1
        text = text[1:]
    digits = ""
    for ch in text:
        if ch in "0123456789":
            digits += ch
        else:
            break
    return sign * int(digits) if digits else 0


# --- optimizer ------------------------------------------------------------------


def optimize(data: bytes, input_size: int, skip: int, offset_limit: int) -> tuple:
    """Port of optimize() from optimize.c.

    Runs the dynamic-programming LZ77 parse and returns the optimal final
    block as a (bits, index, offset, chain) tuple; chain links back to the
    previous block, down to the fake sentinel block (index = skip-1).
    """
    # C line 57: allocation ceiling for the per-offset arrays.
    ceiling = offset_ceiling(input_size - 1, offset_limit)

    # calloc'd per-offset state; None stands for the C NULL pointers.
    last_literal: list = [None] * (ceiling + 1)
    last_match: list = [None] * (ceiling + 1)
    match_length: list = [0] * (ceiling + 1)
    # optimal[index] holds the best (bits, index, offset, chain) block tuple
    # ending at `index`, or None for the C NULL.
    optimal: list = [None] * input_size
    best_length: list = [0] * input_size

    # elias_gamma_bits() table: bits = 1; while (value >>= 1) bits += 2
    egamma = [1] * (input_size + 1)
    for v in range(2, input_size + 1):
        egamma[v] = egamma[v >> 1] + 2

    # start with fake block: allocate(-1, skip-1, INITIAL_OFFSET, NULL)
    fake = (-1, skip - 1, INITIAL_OFFSET, None)
    last_match[INITIAL_OFFSET] = fake

    if input_size > 2:
        best_length[2] = 2

    sys.stdout.write("[")

    dots = 2
    for index in range(skip, input_size):
        best_length_size = 2
        max_offset = offset_ceiling(index, offset_limit)
        b = data[index]
        first = index == skip  # C: "index != skip && index >= offset && ..."
        # NOTE: for index >= 1 the loop bound max_offset <= index, so the
        # C "index >= offset" test is always true here; index == 0 only
        # happens with skip == 0, where "first" already forces literals.
        for offset in range(1, max_offset + 1):
            if first or b != data[index - offset]:
                # --- mismatch (or first index): copy literals ---
                if match_length[offset]:
                    match_length[offset] = 0
                lm = last_match[offset]
                if lm is not None:
                    length = index - lm[1]
                    bits = lm[0] + 1 + egamma[length] + length * 8
                    blk = (bits, index, 0, lm)
                    last_literal[offset] = blk
                    cur = optimal[index]
                    if cur is None or cur[0] > bits:
                        optimal[index] = blk
            else:
                # --- match: data[index] == data[index-offset] ---
                # copy from last offset?
                ll = last_literal[offset]
                if ll is not None:
                    length = index - ll[1]
                    bits = ll[0] + 1 + egamma[length]
                    blk = (bits, index, offset, ll)
                    last_match[offset] = blk
                    cur = optimal[index]
                    if cur is None or cur[0] > bits:
                        optimal[index] = blk
                # copy from new offset?
                match_length[offset] += 1
                ml = match_length[offset]
                if ml > 1:
                    if best_length_size < ml:
                        # C: bits = optimal[index-best_length[k]]->bits
                        #      + elias_gamma_bits(best_length[k]-1)
                        prev_len = best_length[best_length_size]
                        bits = optimal[index - prev_len][0] + egamma[prev_len - 1]
                        while True:
                            best_length_size += 1
                            # C: bits2 = optimal[index-best_length_size]->bits
                            #    + elias_gamma_bits(best_length_size-1)
                            # (the counter itself is the distance, not best_length[])
                            bits2 = optimal[index - best_length_size][0] + egamma[best_length_size - 1]
                            if bits2 <= bits:
                                best_length[best_length_size] = best_length_size
                                bits = bits2
                            else:
                                best_length[best_length_size] = best_length[best_length_size - 1]
                            if best_length_size >= ml:
                                break
                    length = best_length[ml]
                    bits = optimal[index - length][0] + 8 + egamma[(offset - 1) // 128 + 1] + egamma[length - 1]
                    lm = last_match[offset]
                    if lm is None or lm[1] != index or lm[0] > bits:
                        blk = (bits, index, offset, optimal[index - length])
                        last_match[offset] = blk
                        cur = optimal[index]
                        if cur is None or cur[0] > bits:
                            optimal[index] = blk

        # C: if (index*MAX_SCALE/input_size > dots) { printf("."); fflush; }
        if index * MAX_SCALE // input_size > dots:
            sys.stdout.write(".")
            sys.stdout.flush()
            dots += 1

    sys.stdout.write("]\n")
    return optimal[input_size - 1]


# --- bit writer ------------------------------------------------------------------


def compress(data: bytes, input_size: int, skip: int, final: tuple,
             backwards_mode: bool, invert_mode: bool) -> tuple:
    """Port of compress() from compress.c.

    Encodes the parse from optimize() into a ZX0 stream.  Returns
    (output_bytes, delta), mirroring the C output_size/delta out-params.
    """
    output_size = (final[0] + 25) // 8
    out = bytearray(output_size)

    # C un-reverses the block chain in place; collect it head-first instead.
    # chain[0] is the fake sentinel (index = skip-1), tokens start at [1].
    chain: list = []
    blk = final
    while blk is not None:
        chain.append(blk)
        blk = blk[3]
    chain.reverse()

    # diff invariant (C): output bytes allocated so far - input consumed -
    # output bytes written; delta tracks its maximum (reported by the CLI).
    diff = output_size - input_size + skip
    delta = 0
    input_index = skip
    output_index = 0
    bit_mask = 0
    bit_index = 0
    backtrack = True
    last_offset = INITIAL_OFFSET

    def write_byte(value: int) -> None:
        nonlocal output_index, diff
        out[output_index] = value
        output_index += 1
        diff -= 1

    def write_bit(value: int) -> None:
        nonlocal output_index, bit_mask, bit_index, backtrack
        if backtrack:
            # C: output_data[output_index-1] |= 1  (first token is always a
            # literal run with value 0, so output_index-1 >= 0 here)
            if value:
                out[output_index - 1] |= 1
            backtrack = False
        else:
            if not bit_mask:
                bit_mask = 128
                bit_index = output_index
                write_byte(0)
            if value:
                out[bit_index] |= bit_mask
            bit_mask >>= 1

    def write_interlaced_elias_gamma(value: int, backwards: bool, invert: bool) -> None:
        # C: for (i = 2; i <= value; i <<= 1);  i >>= 1;
        i = 2
        while i <= value:
            i <<= 1
        i >>= 1
        while True:
            i >>= 1
            if not i:
                break
            write_bit(backwards)
            write_bit((not (value & i)) if invert else (value & i))
        write_bit(not backwards)

    prev = chain[0]
    for blk in chain[1:]:
        length = blk[1] - prev[1]
        prev = blk
        offset = blk[2]
        if offset == 0:
            # copy literals indicator
            write_bit(0)
            write_interlaced_elias_gamma(length, backwards_mode, False)
            # C: for (i = 0; i < length; i++) { write_byte(input_data[...]); read_bytes(1, delta); }
            for _ in range(length):
                write_byte(data[input_index])
                input_index += 1
                diff += 1
                if diff > delta:
                    delta = diff
        elif offset == last_offset:
            # copy from last offset indicator
            write_bit(0)
            write_interlaced_elias_gamma(length, backwards_mode, False)
            # C: read_bytes(length, delta)
            input_index += length
            diff += length
            if diff > delta:
                delta = diff
        else:
            # copy from new offset indicator
            write_bit(1)
            # copy from new offset MSB
            write_interlaced_elias_gamma((offset - 1) // 128 + 1, backwards_mode, invert_mode)
            # copy from new offset LSB
            if backwards_mode:
                write_byte(((offset - 1) % 128) << 1)
            else:
                write_byte((127 - (offset - 1) % 128) << 1)
            # copy from new offset length (bit backtracked into the LSB byte)
            backtrack = True
            write_interlaced_elias_gamma(length - 1, backwards_mode, False)
            # C: read_bytes(length, delta)
            input_index += length
            diff += length
            if diff > delta:
                delta = diff
            last_offset = offset

    # end marker
    write_bit(1)
    write_interlaced_elias_gamma(256, backwards_mode, invert_mode)

    return bytes(out), delta


def compress_file(data: bytes, skip: int = 0, quick: bool = False,
                  classic: bool = False, backwards: bool = False) -> bytes:
    """Convenience wrapper: compress a bytes object, mirroring the CLI flags."""
    if not data:
        raise ValueError("Empty input")
    if skip >= len(data):
        raise ValueError("Skipping entire input")
    limit = MAX_OFFSET_ZX7 if quick else MAX_OFFSET_ZX0
    if backwards:
        data = data[::-1]
    final = optimize(data, len(data), skip, limit)
    out, _delta = compress(data, len(data), skip, final,
                           backwards, not classic and not backwards)
    if backwards:
        out = out[::-1]
    return out


# --- CLI (port of main() from zx0.c) ---------------------------------------------


def main(argv: list[str] | None = None) -> int:
    if argv is None:
        argv = sys.argv[1:]

    print("ZX0 v2.2: Optimal data compressor by Einar Saukas")

    # process optional parameters (C: while (*argv[i] == '-' || *argv[i] == '+'))
    skip = 0
    forced_mode = False
    quick_mode = False
    backwards_mode = False
    classic_mode = False
    i = 0
    n = len(argv)
    while i < n and (argv[i].startswith("-") or argv[i].startswith("+")):
        arg = argv[i]
        if arg == "-f":
            forced_mode = True
        elif arg == "-c":
            classic_mode = True
        elif arg == "-b":
            backwards_mode = True
        elif arg == "-q":
            quick_mode = True
        else:
            # C: else if ((skip = atoi(argv[i])) <= 0) -> error
            value = atoi(arg)
            if value <= 0:
                sys.stderr.write(f"Error: Invalid parameter {arg}\n")
                return 1
            skip = value
        i += 1

    # determine output filename
    if n == i + 1:
        input_name = argv[i]
        output_name = input_name + ".zx0"
    elif n == i + 2:
        input_name = argv[i]
        output_name = argv[i + 1]
    else:
        sys.stderr.write(
            f"Usage: {sys.argv[0]} [-f] [-c] [-b] [-q] input [output.zx0]\n"
            "  -f      Force overwrite of output file\n"
            "  -c      Classic file format (v1.*)\n"
            "  -b      Compress backwards\n"
            "  -q      Quick non-optimal compression\n"
        )
        return 1

    # open input file
    try:
        with open(input_name, "rb") as ifp:
            input_data = ifp.read()
    except OSError:
        sys.stderr.write(f"Error: Cannot access input file {input_name}\n")
        return 1

    input_size = len(input_data)
    if input_size == 0:
        sys.stderr.write(f"Error: Empty input file {input_name}\n")
        return 1

    # validate skip against input size
    if skip >= input_size:
        sys.stderr.write(f"Error: Skipping entire input file {input_name}\n")
        return 1

    # check output file (C: fopen(output_name, "rb") != NULL)
    if not forced_mode and os.path.exists(output_name):
        sys.stderr.write(f"Error: Already existing output file {output_name}\n")
        return 1

    # conditionally reverse input file
    if backwards_mode:
        input_data = input_data[::-1]

    # generate output file
    offset_limit = MAX_OFFSET_ZX7 if quick_mode else MAX_OFFSET_ZX0
    final = optimize(input_data, input_size, skip, offset_limit)
    output, delta = compress(input_data, input_size, skip, final,
                             backwards_mode, not classic_mode and not backwards_mode)

    # conditionally reverse output file
    if backwards_mode:
        output = output[::-1]

    # write output file (C creates it before compressing; errors surface the same)
    try:
        with open(output_name, "wb") as ofp:
            ofp.write(output)
    except OSError:
        sys.stderr.write(f"Error: Cannot create output file {output_name}\n")
        return 1

    # done!
    partial = " partially" if skip else ""
    backwards = " backwards" if backwards_mode else ""
    print(f"File{partial} compressed{backwards} from {input_size - skip} to {len(output)} bytes! (delta {delta})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
