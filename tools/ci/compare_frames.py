#!/usr/bin/env python3
"""Compares two screenshots (BMP, 24 or 32 bits) of the same scene.

Used by the Windows CI to check that a renderer feature that should not
change the picture (GPU cluster culling, virtual geometry G2) draws the same
frame as the path it replaces. Prints the PSNR, how many pixels differ
clearly, and where (an 8 x 8 grid), and writes a difference image.

    compare_frames.py a.bmp b.bmp [diff.bmp] [--fail-over PERCENT]

Exits 1 only with --fail-over, when more than PERCENT of the pixels differ.
"""
import math
import struct
import sys


def read_bmp(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] != b"BM":
        raise ValueError(f"{path}: not a BMP")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    if bpp not in (24, 32):
        raise ValueError(f"{path}: {bpp} bits per pixel")
    step = bpp // 8
    stride = (width * step + 3) & ~3
    bottom_up = height > 0
    height = abs(height)
    rows = []
    for y in range(height):
        src = (height - 1 - y) if bottom_up else y
        start = offset + src * stride
        row = data[start:start + width * step]
        if step == 4:  # drop alpha
            row = bytes(b for i, b in enumerate(row) if i % 4 != 3)
        rows.append(row)
    return width, height, rows


def write_bmp(path, width, height, rows):
    stride = (width * 3 + 3) & ~3
    pad = b"\0" * (stride - width * 3)
    body = b"".join(rows[height - 1 - y] + pad for y in range(height))
    header = struct.pack("<2sIHHI", b"BM", 54 + len(body), 0, 0, 54)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(body), 2835, 2835, 0, 0)
    with open(path, "wb") as f:
        f.write(header + info + body)


def main(argv):
    args = [a for a in argv[1:] if not a.startswith("--")]
    fail_over = None
    if "--fail-over" in argv:
        fail_over = float(argv[argv.index("--fail-over") + 1])
        args = [a for a in args if a != argv[argv.index("--fail-over") + 1]]
    if len(args) < 2:
        print(__doc__)
        return 2
    wa, ha, a = read_bmp(args[0])
    wb, hb, b = read_bmp(args[1])
    if (wa, ha) != (wb, hb):
        print(f"::warning::sizes differ: {wa}x{ha} vs {wb}x{hb}")
        return 1 if fail_over is not None else 0
    grid = [[0] * 8 for _ in range(8)]
    squared = 0
    clear = 0
    diff_rows = []
    for y in range(ha):
        ra, rb = a[y], b[y]
        out = bytearray(wa * 3)
        gy = y * 8 // ha
        for x in range(wa):
            i = x * 3
            d0 = abs(ra[i] - rb[i])
            d1 = abs(ra[i + 1] - rb[i + 1])
            d2 = abs(ra[i + 2] - rb[i + 2])
            squared += d0 * d0 + d1 * d1 + d2 * d2
            m = max(d0, d1, d2)
            if m > 32:
                clear += 1
                grid[gy][x * 8 // wa] += 1
            v = min(255, m * 4)
            out[i] = out[i + 1] = out[i + 2] = v
        diff_rows.append(bytes(out))
    pixels = wa * ha
    mse = squared / (pixels * 3)
    psnr = 99.0 if mse == 0 else 10 * math.log10(255 * 255 / mse)
    share = 100.0 * clear / pixels
    print(f"{args[0]} vs {args[1]}: PSNR {psnr:.1f} dB, {clear} pixels ({share:.3f}%) differ by more than 32 levels")
    cell = pixels / 64
    for gy in range(8):
        print("  " + " ".join(f"{100.0 * grid[gy][gx] / cell:5.1f}" for gx in range(8)))
    if len(args) > 2:
        write_bmp(args[2], wa, ha, diff_rows)
    if share > 0.5:
        print(f"::warning::{args[0]} and {args[1]} differ in {share:.2f}% of the pixels (PSNR {psnr:.1f} dB)")
    if fail_over is not None and share > fail_over:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
