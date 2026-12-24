#!/usr/bin/env python3
"""Bakes Springfield, Missouri into the game's map data (assets/maps/).

  streets  US Census Bureau TIGER/Line 2024, Greene County roads (public domain)
           https://www2.census.gov/geo/tiger/TIGER2024/ROADS/tl_2024_29077_roads.zip
  heights  USGS 3D Elevation Program, 1/3 arc-second, n38w094 (public domain)
           https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/13/TIFF/current/n38w094/USGS_13_n38w094.tif

    pip install pyshp rasterio numpy
    python3 tools/springfield/bake_map.py ROADS.shp HEIGHTS.tif

The game's streets stand on a square grid. Springfield was platted on section
lines, a mile apart, so a grid of 16 blocks to the mile (100.58 m, kerb to
kerb and one road) puts its real streets on it with little to move: each of
the plat's main streets is pinned to a grid line below and everything between
is stretched to fit.
"""
import collections
import math
import os
import sys

import numpy as np
import rasterio
import shapefile
from rasterio.windows import from_bounds

PITCH = 1609.344 / 16
LINES = 200  # blocks along each side of the map
LAT, LON = 37.20894, -93.29230  # the middle of Park Central Square
KX, KY = 111320 * math.cos(math.radians(LAT)), 110990
HEIGHT_CELL = 40.0

# Where a street really runs (metres east or south of the square) and the grid line it takes.
PIN_X = [(-10060, -100), (-5030, -50), (-4340, -43), (-3527, -35), (-2951, -29), (-2500, -25), (-1715, -17), (-1172, -12),
         (-880, -9), (-640, -6), (-485, -5), (-374, -4), (-280, -3), (-168, -2), (-80, -1), (5, 0), (94, 1), (215, 2),
         (355, 3), (470, 4), (599, 6), (709, 7), (1020, 10), (1308, 13), (1541, 15), (1829, 18), (2160, 21), (2640, 26),
         (3494, 35), (4264, 42), (5278, 52), (5963, 59), (10060, 100)]
PIN_Z = [(-10060, -100), (-5030, -50), (-4650, -46), (-3560, -35), (-2937, -29), (-2345, -23), (-1999, -20), (-1721, -17),
         (-1142, -11), (-525, -5), (-374, -4), (-270, -3), (-200, -2), (-79, -1), (12, 0), (98, 1), (219, 2), (306, 3),
         (412, 4), (596, 6), (700, 7), (1250, 12), (1430, 14), (1906, 19), (2248, 22), (2914, 29), (3109, 31), (3870, 38),
         (4720, 47), (5400, 54), (5568, 55), (6225, 62), (7100, 71), (7790, 77), (7950, 79), (10060, 100)]


def warp(pins, v):
    return np.interp(v, [p[0] for p in pins], [p[1] * PITCH for p in pins])


def to_game(points):
    p = np.asarray(points, dtype=float)
    return np.stack([warp(PIN_X, (p[:, 0] - LON) * KX), warp(PIN_Z, -(p[:, 1] - LAT) * KY)], axis=1)


def resample(p, step):
    s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
    n = max(int(s[-1] / step), 1)
    at = np.linspace(0, s[-1], n + 1)
    return np.stack([np.interp(at, s, p[:, 0]), np.interp(at, s, p[:, 1])], axis=1)


def simplify(p, eps):
    if len(p) < 3:
        return p
    d = p[-1] - p[0]
    length = np.hypot(*d)
    off = np.abs(d[0] * (p[:, 1] - p[0, 1]) - d[1] * (p[:, 0] - p[0, 0])) / length if length > 1 else np.hypot(*(p - p[0]).T)
    k = int(np.argmax(off))
    if off[k] < eps:
        return np.array([p[0], p[-1]])
    return np.concatenate([simplify(p[:k + 1], eps)[:-1], simplify(p[k:], eps)])


def main():
    roads, heights = sys.argv[1:3]
    out = os.path.join(os.path.dirname(__file__), '..', '..', 'assets', 'maps')
    os.makedirs(out, exist_ok=True)
    half = LINES // 2
    strips = collections.defaultdict(lambda: collections.defaultdict(lambda: [0.0, 9]))
    freeways = []
    for sr in shapefile.Reader(roads).iterShapeRecords():
        name, kind = sr.record['FULLNAME'], sr.record['MTFCC']
        p = to_game(sr.shape.points)
        if np.abs(p).min() > half * PITCH or not name:
            continue
        if kind == 'S1100':
            freeways.append((name, p))
            continue
        if kind not in ('S1200', 'S1400'):
            continue
        rank = 1 if kind == 'S1200' else 2
        if name.startswith(('US Hwy', 'State', 'I-', 'Old US', 'Farm Rd', 'Co Rd')):
            rank += 0.5  # the street's own name first
        # Walk it from corner to corner of the grid, so streets that meet still meet. A corner is left only
        # when the street is well on its way to another one: no zigzag where one runs between two lines.
        at = None
        for q in resample(p, 5.0) / PITCH:
            if at is None:
                at = np.round(q).astype(int)
                continue
            while np.abs(q - at).max() > 0.62:
                axis = int(np.argmax(np.abs(q - at)))
                step = 1 if q[axis] > at[axis] else -1
                line, i = int(at[1 - axis]), int(at[axis]) + min(step, 0)
                if abs(line) < half and -half <= i < half:
                    t = strips[(axis, line, i)][name]
                    t[0] += 1
                    t[1] = min(t[1], rank)
                at[axis] += step
    # The street on each stretch: the most important one there, by its own name.
    lines = collections.defaultdict(list)
    for (axis, line, i), names in strips.items():
        name = min(names, key=lambda k: (names[k][1], -names[k][0], k))
        lines[(axis, line)].append((i, 1 if min(v[1] for v in names.values()) < 2 else 2, name))
    with open(os.path.join(out, 'springfield.txt'), 'w', newline='\n') as f:
        f.write('# Springfield, Missouri: its streets on the game\'s grid. Made by tools/springfield/bake_map.py from\n'
                '# US Census Bureau TIGER/Line 2024 (public domain). Line 0 is Park Central Square, + east and south.\n'
                '# street AXIS(x = runs east-west) LINE FROM TO CLASS(1 = highway or expressway) NAME: blocks FROM..TO-1\n'
                '# freeway NAME | x z, x z, ... (metres from the square)\n')
        count = 0
        for (axis, line), runs in sorted(lines.items()):
            runs.sort()
            k = 0
            while k < len(runs):
                j = k
                while j + 1 < len(runs) and runs[j + 1][0] == runs[j][0] + 1 and runs[j + 1][1:] == runs[k][1:]:
                    j += 1
                f.write(f'street {"xz"[axis]} {line} {runs[k][0]} {runs[j][0] + 1} {runs[k][1]} {runs[k][2]}\n')
                count += j + 1 - k
                k = j + 1
        for name, p in freeways:
            p = simplify(p, 12.0)
            f.write(f'freeway {name} | ' + ', '.join(f'{a:.0f} {b:.0f}' for a, b in p) + '\n')
    print(count, 'stretches of street,', len(freeways), 'freeway pieces')

    # Heights in decimetres above the square, every 40 m, west to east then north to south.
    n = int(LINES * PITCH / HEIGHT_CELL) + 1
    inv = [(np.array([p[1] * PITCH for p in pins]), np.array([p[0] for p in pins])) for pins in (PIN_X, PIN_Z)]
    g = -half * PITCH + np.arange(n) * HEIGHT_CELL
    lon = LON + np.interp(g, *inv[0]) / KX
    lat = LAT - np.interp(g, *inv[1]) / KY
    with rasterio.open(heights) as d:
        w = from_bounds(lon.min() - 0.01, lat.min() - 0.01, lon.max() + 0.01, lat.max() + 0.01, d.transform)
        a = d.read(1, window=w).astype(np.float32)
        t = d.window_transform(w)
    r = 2  # average over about the cell: no noise, and nothing for the game's 8 m grid to alias
    k = np.pad(a, r, mode='edge')
    a = sum(k[r + y:r + y + a.shape[0], r + x:r + x + a.shape[1]] for y in range(-r, r + 1) for x in range(-r, r + 1)) / (2 * r + 1) ** 2
    col, row = (lon - t.c) / t.a - 0.5, (lat - t.f) / t.e - 0.5
    c0, r0 = col.astype(int), row.astype(int)
    u, v = (col - c0)[None, :], (row - r0)[:, None]
    grid = ((a[np.ix_(r0, c0)] * (1 - u) + a[np.ix_(r0, c0 + 1)] * u) * (1 - v) + (a[np.ix_(r0 + 1, c0)] * (1 - u) + a[np.ix_(r0 + 1, c0 + 1)] * u) * v)
    base = grid[n // 2, n // 2]
    print('heights', n, 'square', round(float(base), 1), 'm,', round(float(grid.min() - base), 1), 'to', round(float(grid.max() - base), 1))
    with open(os.path.join(out, 'springfield.heights'), 'wb') as f:
        f.write(np.array([n], '<i4').tobytes() + np.round((grid - base) * 10).astype('<i2').tobytes())


if __name__ == '__main__':
    main()
