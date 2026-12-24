#!/usr/bin/env python3
"""Drops the slivers from RLCARPK3 car packs: triangles whose stored (16-bit) points collapse to no area.

    python3 tools/cars/repair_pack3.py PACK [PACK ...]

A pack's points are kept as 16-bit steps across its box, so a thin triangle (a hem, a bolt head's edge) can
end up with all three points on one line once stored: it draws nothing, but it fails the read-back check
(tools/cars/check_pack.py) and has no usable normal. tools/cars/newset/convert.py drops them as it writes;
the Collection's packs (tools/cars/oneoffs) came out before that. Everything else in the file is kept byte for
byte: only each mesh's triangle list is rewritten. Run it again and nothing changes.
"""
import struct
import sys
import zlib

import numpy as np


def planes_dec(b, n, size, dt):
    return np.cumsum(np.frombuffer(b, np.uint8).reshape(size, n).T.copy().view(dt).ravel(), dtype=dt)


def planes_enc(a, dt):
    a = np.asarray(a).astype(dt)
    d = np.diff(a, prepend=np.zeros(1, a.dtype)).astype(dt)
    return d.view(np.uint8).reshape(-1, d.dtype.itemsize).T.tobytes()


def repair(path):
    data = open(path, "rb").read()
    assert data[:8] == b"RLCARPK3", path
    count = struct.unpack_from("<I", data, 8)[0]
    at, out, dropped = 12, [data[:12]], 0
    for _ in range(count):
        n = struct.unpack_from("<I", data, at)[0]
        name = data[at:at + 4 + n]
        nv, ni = struct.unpack_from("<II", data, at + 4 + n)
        box = data[at + 12 + n:at + 36 + n]
        lo, ex = np.frombuffer(box, "<f4", 3, 0), np.frombuffer(box, "<f4", 3, 12)
        z = struct.unpack_from("<I", data, at + 36 + n)[0]
        raw = zlib.decompress(data[at + 40 + n:at + 40 + n + z])
        at += 40 + n + z
        tri_at = nv * (6 + 4 + 3 + 1 + 8)  # points, normals, colours, material, uv: then the triangles
        P = np.stack([planes_dec(raw[2 * k * nv:2 * (k + 1) * nv], nv, 2, "<u2") for k in range(3)], 1) / 65535 * ex + lo
        T = planes_dec(raw[tri_at:], ni, 4, "<u4").reshape(-1, 3)
        a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
        keep = np.linalg.norm(np.cross(b - a, c - a), axis=1) >= 1e-12
        if keep.all():
            body = raw
        else:
            dropped += int((~keep).sum())
            T = T[keep]
            body = raw[:tri_at] + planes_enc(T.ravel(), "<u4")
        zz = zlib.compress(body, 9) if body is not raw else data[at - z:at]
        out.append(name + struct.pack("<II", nv, T.size) + box + struct.pack("<I", len(zz)) + zz)
    assert at == len(data), path
    if dropped:
        open(path, "wb").write(b"".join(out))
    return dropped


if __name__ == "__main__":
    for p in sys.argv[1:]:
        print("%-80s %d slivers dropped" % (p, repair(p)))
