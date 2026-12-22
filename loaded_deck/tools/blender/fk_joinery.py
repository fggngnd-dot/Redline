"""Joinery shared by the Fathom Club's tables: mouldings, padded rails, fluted
pedestals bolted to the deck, chip racks and money slots."""
import math

import numpy as np

from fk_geo import (ISLE, PI, R, S, T, area2, box, circle, dups, extrude, fillet, flat, frame, hexbolt, lathe, offset2, place, rad, rrect, screw, spread,
                    sweep, tube)
from fk_surface import SURF, paint

CHIP_R = 0.0205  # tubes and grooves for a 39.7 mm (1 9/16 in) chip

SURF["panel_ox"] = lambda n: paint(n, "#4d0d13", (0.08, 0.2), chips=0.2)


def ccw(q):
    q = [tuple(p) for p in q]
    return q if area2(q) > 0 else q[::-1]


def inset(o, d):
    return [tuple(p) for p in offset2(np.array(ccw(o)), d)]


def rim(outline, prof, mat, closed=True, **kw):
    """Runs a moulding round an (x, z) outline; the profile is (outward, up)."""
    pts = ccw(outline)
    return sweep([(x, 0, z) for x, z in pts], [(-o, u) for o, u in prof], mat, closed=closed, **kw)


def rim_open(run, prof, mat, **kw):
    """The same along part of a counter-clockwise outline."""
    return sweep([(x, 0, z) for x, z in run], [(-o, u) for o, u in prof], mat, closed=False, **kw)


def fluted(rx, rz, n, depth, k=5):
    """An oval column's outline with n scooped flutes."""
    out = []
    for i in range(n * k):
        t = 2 * PI * i / (n * k)
        d = depth * math.sin(PI * (i % k) / k)
        out.append(((rx - d) * math.cos(t), (rz - d) * math.sin(t)))
    return out


def pedestal(rx, rz, y1, n=28, mat="enamel_teal"):
    """A fluted, streamlined column on a spun aluminium foot, bolted to the deck."""
    m = S(rx, 1, rz)
    foot = lathe(fillet([(1.0, 0.0), (1.62, 0.0), (1.62, 0.012), (1.50, 0.020), (1.30, 0.032), (1.14, 0.055), (1.06, 0.085), (1.06, 0.100), (0.98, 0.104)], 0.006, 3), "alu", 56, dens=0.9)
    band = lathe([(0.99, 0.104), (1.045, 0.106), (1.045, 0.122), (0.99, 0.124)], "brass", 56, dens=0.8)
    col = extrude(fluted(rx, rz, n, 0.011), y1 - 0.104 - 0.05, mat, "y", at=(0, (y1 + 0.054) / 2, 0), dens=0.8)
    cap = lathe(fillet([(0.99, y1 - 0.052), (1.05, y1 - 0.050), (1.05, y1 - 0.036), (1.12, y1 - 0.030), (1.30, y1 - 0.008), (1.30, y1)], 0.004, 2), "alu", 56, dens=0.8)
    # The spun pieces were drawn one unit wide: their patches of texture shrink with them.
    round_ = []
    for p in (foot, band, cap):
        q = p.at(m)
        k = math.sqrt(rx * rz)
        q.uv = [tuple((round(c[0] / ISLE) * ISLE + (c[0] - round(c[0] / ISLE) * ISLE) * k, c[1] * k) for c in f) for f in q.uv]
        round_.append(q)
    bolts = spread(hexbolt("steel", 0.010, 0.007),
                   [T(rx * 1.55 * math.cos(2 * PI * (j + 0.5) / 8), 0.013, rz * 1.55 * math.sin(2 * PI * (j + 0.5) / 8)) @ R("y", 17 * j) for j in range(8)])
    return [round_, col, bolts]


def chip_rack(n, length, mat="alu"):
    """A bank of round-bottomed tubes for chips lying on edge; top at y 0, tubes run along z."""
    p = 0.0455
    w = n * p + 0.012
    pts = [(-w / 2, -0.030), (w / 2, -0.030), (w / 2, 0.0)]
    for i in range(n - 1, -1, -1):
        c = -n * p / 2 + (i + 0.5) * p
        pts += [(c + CHIP_R * math.cos(rad(a)), 0.001 + CHIP_R * math.sin(rad(a))) for a in range(-3, -178, -14)]
    pts.append((-w / 2, 0.0))
    body = extrude(pts, length, mat, "z", r=0.0006, seg=1)
    ends = spread([box(w + 0.016, 0.040, 0.008, "mahog_x", 0.0025)], [T(0, -0.013, s * (length / 2 + 0.004)) for s in (1, -1)])
    sides = spread([box(0.008, 0.040, length, "mahog_z", 0.0025)], [T(s * (w / 2 + 0.004), -0.013, 0) for s in (-1, 1)])
    div = spread([box(w, 0.0016, 0.0012, "brass", 0.0004, 1, dens=0.8)], [T(0, 0.0006, -length / 2 + length * i / 5) for i in range(1, 5)])
    return [body, ends, sides, div]


def drop_slot():
    """The money slot: a nickel plate let into the felt, its paddle standing in it."""
    plate = extrude(rrect(0.150, 0.052, 0.008), 0.003, "chrome", "y", r=0.0008, holes=[rrect(0.092, 0.010, 0.004, 3)], at=(0, 0.0008, 0))
    dark = box(0.090, 0.001, 0.009, "slotblack", 0.0002, 1, at=(0, -0.0006, 0))
    screws = spread(screw("steel", 0.0032, 0.0012), [T(x, 0.0023, z) @ R("y", 40 * i) for i, (x, z) in enumerate([(-0.066, 0.017), (0.066, 0.017), (-0.066, -0.017), (0.066, -0.017)])])
    return [plate, dark, screws, box(0.074, 0.085, 0.0032, "bakelite", 0.0012, at=(0, 0.036, 0)), box(0.034, 0.016, 0.012, "bakelite", 0.004, at=(0, 0.082, 0))]


def drop_box():
    """The steel box that hangs under the slot, with its two locks."""
    lock = place([lathe([(0.013, 0), (0.013, 0.004), (0.011, 0.006), (0, 0.006)], "brass_turned", 24), box(0.0016, 0.0006, 0.008, "slotblack", 0.0002, 1, at=(0, 0.006, 0))], R("x", -90))
    return [box(0.17, 0.26, 0.15, "enamel_black", 0.008), box(0.176, 0.018, 0.156, "chrome", 0.003, at=(0, 0.112, 0)), spread(lock, [T(-0.04, 0.05, -0.0755), T(0.04, 0.05, -0.0755)]),
            tube([(-0.04, -0.03, -0.075), (-0.04, -0.03, -0.105), (0.04, -0.03, -0.105), (0.04, -0.03, -0.075)], 0.0045, "chrome", 10, smooth=0.012)]


def nail_line(path, step, mat="brass"):
    """Upholstery nails along a run of (point, outward normal)."""
    head = lathe([(0.0052, -0.0003), (0.0050, 0.0010), (0.0034, 0.0025), (0, 0.0031)], mat, 10, dens=0.9)
    ms, left = [], step / 2
    for (a, na), (b, nb) in zip(path, path[1:]):
        a, b = np.array(a, float), np.array(b, float)
        L = np.linalg.norm(b - a)
        while left <= L:
            ms.append(frame(a + (b - a) * (left / L), na))
            left += step
        left -= L
    return spread([head], ms)


def edge_nails(run, y, step=0.030, out=0.0012):
    """Nails along the outer face of a counter-clockwise (x, z) run."""
    path = []
    for i, p in enumerate(run):
        a, b = run[max(0, i - 1)], run[min(len(run) - 1, i + 1)]
        t = np.array([b[0] - a[0], b[1] - a[1]])
        t /= np.linalg.norm(t)
        path.append(((p[0] + t[1] * out, y, p[1] - t[0] * out), (t[1], 0, -t[0])))
    return nail_line(path, step)


def pad_profile(w, h, y):
    p = [(-w / 2, 0), (-w / 2 - 0.001, h * 0.30), (-w * 0.44, h * 0.68), (-w * 0.27, h * 0.93), (0, h), (w * 0.27, h * 0.93), (w * 0.44, h * 0.68), (w / 2 + 0.001, h * 0.30), (w / 2, 0)]
    return [(o, u + y) for o, u in fillet(p, 0.012, 2)]


def split_run(outline, right, left):
    """Cuts a closed outline at the points nearest `right` and `left`: (front run, back run)."""
    q = ccw(outline)
    near = lambda c: min(range(len(q)), key=lambda i: math.dist(q[i], c))
    a = near(right)
    q = q[a:] + q[:a]
    b = min(range(len(q)), key=lambda i: math.dist(q[i], left))
    return q[:b + 1], q[b:] + [q[0]]


def table_body(outline, y, skirt, panel="panel_ox"):
    """The built-up edge under a felt top: lacquered apron, brass and aluminium banding."""
    apron = rim(outline, fillet([(-0.10, y - 0.012), (-0.10, y - 0.060), (-0.012, y - 0.060), (0.0, y - 0.050), (0.0, y - 0.014), (-0.004, y - 0.008), (-0.03, y - 0.004)], 0.004, 2, True), "mahog_u", step=0.14)
    cove = rim(outline, fillet([(-0.10, y - 0.060), (-0.016, y - 0.060), (-0.020, y - 0.070), (-0.045, y - 0.082), (-0.10, y - 0.082)], 0.003, 2, True), "brass", step=0.14, dens=0.7)
    y1 = y - 0.082 - skirt
    frieze = rim(outline, [(-0.10, y - 0.082), (-0.050, y - 0.082), (-0.050, y1), (-0.10, y1)], panel, step=0.14, dens=0.9)
    # Three speed-lines, the mark of every streamlined thing of the time.
    lines = [rim(outline, circle(0.0042, 8, -0.050, y - 0.082 - skirt * (0.32 + 0.18 * k)), "alu", step=0.14, dens=0.6) for k in range(3)]
    foot = rim(outline, fillet([(-0.10, y1 + 0.004), (-0.044, y1 + 0.004), (-0.042, y1 - 0.004), (-0.050, y1 - 0.012), (-0.10, y1 - 0.012)], 0.003, 2, True), "alu", step=0.14, dens=0.7)
    under = extrude(inset(outline, 0.09), 0.012, "enamel_black", "y", cut=0.5, at=(0, y1 - 0.002, 0), dens=0.25)
    return [apron, cove, frieze, lines, foot, under]


def felt_top(outline, y, mat):
    """The cloth: only its top face, cut into patches."""
    c = extrude(outline, 0.010, mat, "y", cut=0.32, at=(0, y - 0.005, 0))
    keep = [i for i, q in enumerate(c.f) if min(c.v[a][1] for a in q) > y - 1e-6]
    c.f, c.uv = [c.f[i] for i in keep], [c.uv[i] for i in keep]
    return c


def rail_and_lip(outline, y, right, left, leather, h):
    """Padding round the players' sides, bare lacquered wood where the dealer works."""
    front, back = split_run(inset(outline, 0.047), right, left)
    outer, _ = split_run(outline, right, left)
    out = [rim_open(front, pad_profile(0.092, h, y - 0.008), leather, step=0.12)]
    for p, w in ((front[0], front[1]), (front[-1], front[-2])):
        ang = math.degrees(math.atan2(-(w[1] - p[1]), w[0] - p[0]))
        out += place([box(0.012, h + 0.006, 0.100, "brass", 0.004, at=(-0.004, y - 0.008 + h / 2, 0))], T(p[0], 0, p[1]), R("y", ang))
    out.append(rim_open(back, fillet([(-0.044, y - 0.008), (0.046, y - 0.008), (0.046, y + 0.006), (0.036, y + 0.011), (-0.034, y + 0.011), (-0.044, y + 0.002)], 0.004, 2, True), "mahog_u", step=0.12))
    out += edge_nails(outer, y - 0.006)
    return out


def deck_flange(x, z, y=0.0):
    return lathe([(0.03, y), (0.03, y + 0.006), (0.012, y + 0.016), (0, y + 0.018)], "brass", 20, dens=0.6).at(T(x, 0, z))
