"""Put a make's badge, wheel cap or model lettering onto a car being built. Needs only numpy.

    import sys; sys.path.insert(0, 'tools/badges')
    import badges
    badges.place(part, 'garland', 1972, 'nose', centre, normal, up, width=0.09)
    badges.place(part, 'garland', 1972, 'word', centre, normal, up, width=0.22, text='Stockyard Bull')

part: either tools/cars/build_car.py's Part (vertex/tri) or tools/cars/oneoffs' kit Part (raw).
kind: 'nose' or 'tail' (the make's badge for that year's era), 'cap' (wheel centre cap),
'hub' (steering-wheel horn button, the same disc), 'word' (model lettering; give text).
centre: where the badge's back touches the body; normal: out of the body; up: roughly up on the
badge (it is made square to normal); width: metres across.
The meshes are in assets/cars/badges/<make>.badges, built by tools/badges/build.py.
Returns False (and adds nothing) if the make, era or lettering isn't there.
"""
import os
import struct
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PACKS = os.environ.get("REDLINE_BADGE_PACKS") or os.path.join(os.path.dirname(os.path.dirname(HERE)), "assets", "cars", "badges")
_cache = {}


def era_of(year):
    return 'classic' if year < 1946 else 'chrome' if year < 1970 else 'plastic' if year < 1990 else 'jewel' if year < 2015 else 'flat'


def load(make):
    """{name: (P, N, C, M, UV, T)} for a make, or {} if it has no pack."""
    if make in _cache:
        return _cache[make]
    out = {}
    path = os.path.join(PACKS, make + '.badges')
    if os.path.exists(path):
        with open(path, 'rb') as f:
            assert f.read(8) == b'RLBADGE2', path
            n, = struct.unpack('<I', f.read(4))
            for _ in range(n):
                ln, = struct.unpack('<I', f.read(4))
                name = f.read(ln).decode()
                v, ic, packed = struct.unpack('<III', f.read(12))
                raw = zlib.decompress(f.read(packed))
                o = 0

                def take(dt, count, width):
                    nonlocal o
                    a = np.frombuffer(raw, dtype=dt, count=count * width, offset=o).reshape(count, width) if width > 1 else \
                        np.frombuffer(raw, dtype=dt, count=count, offset=o)
                    o += a.nbytes
                    return a
                P = take('<f4', v, 3).astype(np.float64)
                N = take('<i2', v, 3).astype(np.float64) / 32767.0
                C = take('<u2', v, 3).astype(np.float64) / 65535.0
                M = take('<u2', v, 1).astype(np.int64)
                UV = take('<f4', v, 2).astype(np.float64)
                T = take('<u4', ic // 3, 3).astype(np.int64)
                out[name] = (P, N, C, M, UV, T)
    _cache[make] = out
    return out


def names(make):
    return sorted(load(make).keys())


def _pick(make, year, kind, text):
    pack = load(make)
    if kind == 'word':
        best = None
        for name in pack:
            if not name.startswith('word-'):
                continue
            _, y, t = name.split('-', 2)
            if t.lower() == (text or '').lower():
                d = abs(int(y) - year)
                if best is None or d < best[0]:
                    best = (d, name)
        return pack[best[1]] if best else None
    prefix = 'cap-' if kind in ('cap', 'hub') else 'badge-'
    want = era_of(year)
    order = ['classic', 'chrome', 'plastic', 'jewel', 'flat']
    # The era asked for, else the nearest one the make had.
    for e in sorted(order, key=lambda e: abs(order.index(e) - order.index(want))):
        if prefix + e in pack:
            return pack[prefix + e]
    return None


def mesh(make, year, kind, text=None):
    """The raw mesh (P, N, C, M, UV, T) in badge units (1 wide, z out), or None."""
    return _pick(make, year, kind, text)


def place(part, make, year, kind, centre, normal, up, width, text=None, paint=None):
    m = _pick(make, year, kind, text)
    if m is None:
        return False
    P, N, C, M, UV, T = m
    n = np.asarray(normal, dtype=np.float64)
    n = n / np.linalg.norm(n)
    u = np.asarray(up, dtype=np.float64)
    u = u - n * np.dot(u, n)
    u = u / np.linalg.norm(u)
    r = np.cross(u, n)  # right as you look at the badge
    B = np.stack([r, u, n], axis=1)  # badge (x, y, z) -> world
    Pw = np.asarray(centre, dtype=np.float64) + (P * width) @ B.T
    Nw = N @ B.T
    # Group by look (material, colour, roughness) so kits that take one look per chunk can too.
    keys = np.concatenate([M[:, None].astype(np.float64), np.round(C, 4), np.round(UV[:, :1], 3)], axis=1)
    if hasattr(part, 'raw'):
        tri_key = keys[T[:, 0]]
        uniq, inv = np.unique(tri_key, axis=0, return_inverse=True)
        inv = inv.reshape(-1)
        for gi, k in enumerate(uniq):
            tris = T[inv == gi]
            used, remap = np.unique(tris.reshape(-1), return_inverse=True)
            lk = (int(k[0]), tuple(paint if (paint is not None and int(k[0]) == 11) else k[1:4]), float(k[4]), 0.0)
            part.raw(Pw[used], Nw[used], remap.reshape(-1, 3), lk)
    else:
        base = part.count()
        for i in range(len(Pw)):
            col = tuple(C[i]) if not (paint is not None and M[i] == 11) else tuple(paint)
            part.vertex(Pw[i], Nw[i], (int(M[i]), col, (float(UV[i, 0]), 0.0)))
        for a, b, c in T:
            part.tri(base + a, base + b, base + c)
    return True
