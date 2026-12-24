"""Everything bolted onto a period car's body: bumpers, grilles, lamps, trim, plates, running gear and the cabin."""

import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

from shapes import (BODY, CHROME, DARK, GAP, IRON, LAMP, METAL, PLAIN, RUBBER, STAINLESS, UNDER, Mesh, block, curve, frame_at, grid_normals,
                    half_round, lamp, look, plate_box, quads, smooth_path, sweep, tube, turned, unit)

X, Y, Z = np.eye(3)
FELT = look(PLAIN, (0.05, 0.048, 0.045))


def seam(mesh, skin, points, direction, width=0.005, looks=GAP, n=None):
    """A panel gap: a thin dark line laid on the body along points seen from `direction`."""
    P = np.asarray(points, float)
    path = smooth_path(P, n or max(4, int(np.linalg.norm(np.diff(P, axis=0), axis=1).sum() / 0.02)))
    p, q = skin.lay(path, direction)
    if len(p) < 2:
        return
    sweep(mesh, p, q, [(width / 2, 0.0002), (width / 2, 0.0014), (-width / 2, 0.0014), (-width / 2, 0.0002)], looks, cap=False)


def side_line(car, points, x=3.0):
    """(s, y) points as ray origins beside the car's left."""
    return np.array([(x, y, float(car.z(s))) for s, y in points])


def top_line(car, points, y=3.0):
    """(s, x) points as ray origins above the car."""
    return np.array([(x, y, float(car.z(s))) for s, x in points])


def moulding(mesh, skin, car, m, fine=True):
    """A bright strip along the side: points (s, y), its width and how far it stands out, tapered at its ends."""
    P = side_line(car, m["points"])
    path = P if m.get("sharp") else smooth_path(P, max(8, int(np.linalg.norm(np.diff(P, axis=0), axis=1).sum() / (0.02 if fine else 0.06))))
    p, q = skin.lay(path, (-1, 0, 0))
    if len(p) < 3:
        return
    k = np.ones(len(p))
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    for end, d in (("taper_front", run), ("taper_rear", run[-1] - run)):
        t = m.get(end, 0.0)
        if t > 0:
            k = np.minimum(k, 0.12 + 0.88 * np.clip(d / t, 0, 1) ** 0.7)
    w, h = m.get("width", 0.02), m.get("height", 0.010)
    sweep(mesh, p, q, half_round(w, h, 7 if fine else 4), m.get("look", STAINLESS), scale=k)


def bumper(mesh, car, end, b, level):
    """A pressed, chromed bumper: a spring-steel blade with a rolled face, wrapped round the corners, its
    brackets, and upright guards."""
    n = (44, 20, 18)[level]
    x = np.linspace(-1, 1, n + 1)
    half = b["half_width"]
    wrap = b["wrap"]
    # Seen from above: nearly straight, then round the corner and back along the side.
    a = np.abs(x)
    px = np.sign(x) * np.where(a < 0.78, a / 0.78 * (half - 0.10), half - 0.10 * (1 - np.sin(np.clip((a - 0.78) / 0.11, 0, 1) * math.pi / 2)))
    back = b.get("bow", 0.05) * np.clip(a / 0.78, 0, 1) ** 2 + np.where(a > 0.78, 0.10 * (1 - np.cos(np.clip((a - 0.78) / 0.11, 0, 1) * math.pi / 2)), 0) \
        + np.clip((a - 0.89) / 0.11, 0, 1) * wrap
    s = b.get("face", 0.0) + back
    y0 = b["y"]
    dip = b.get("dip", 0.0) * np.exp(-((px / b.get("dip_width", 0.3)) ** 2))
    path = np.column_stack([px, y0 - dip, (car.L * 0.5 - s) if end > 0 else (-car.L * 0.5 + s)])
    t = unit(np.gradient(path, axis=0))
    out = unit(np.cross(t, Y))
    if out[len(out) // 2, 2] * end < 0:
        out = -out
    h = b["height"]
    # A pressed section: rolled lips top and bottom, a full face, a crease where the light breaks.
    sec = b.get("section") or [(-0.50, -0.028), (-0.50, -0.006), (-0.42, 0.006), (-0.20, 0.016), (0.0, 0.020), (0.16, 0.016),
                               (0.24, 0.008), (0.34, 0.010), (0.44, 0.004), (0.50, -0.008), (0.50, -0.028)]
    if level:
        sec = sec[::2]
    prof = [(p * h, q) for p, q in sec]
    k = np.ones(len(path))
    k[0] = k[-1] = 0.8
    sweep(mesh, path, out, prof, CHROME, cap=False, scale=k)
    if level < 2:  # its bare back
        sweep(mesh, path - out * 0.004, -out, [(-p, 0.0) for p, _ in prof], look(METAL, (0.35, 0.34, 0.33), 0.5), cap=False, scale=k)
    zf = car.L * 0.5 * end
    for g in b.get("guards", []):
        yb, yt = g.get("low", y0 - h * 0.62), g["high"]
        gy = 0.5 * (yb + yt)
        sg = b.get("face", 0.0) + b.get("bow", 0.05) * (g["x"] / half) ** 2
        for sx in (1, -1):
            c = np.array([sx * g["x"], gy, zf - end * (sg - 0.022)])
            block(mesh, c, (g.get("w", 0.034), 0.5 * (yt - yb), g.get("d", 0.05)), CHROME, round_=0.55, nu=(20, 10, 6)[level], nv=(12, 6, 4)[level])
            if g.get("bullet"):  # the pointed bumper bullets of the big cars
                r, l = g["bullet"]
                p = [(r, -0.06), (r, 0.0)] + [(r * math.cos(u), l * math.sin(u)) for u in np.linspace(0.2, math.pi / 2, (9, 5, 3)[level])]
                turned(mesh, c + [0, 0.5 * (yt - yb) * g.get("bullet_up", 0.55), end * 0.03], (0, 0.0, end), p, CHROME, (28, 14, 8)[level])
    if b.get("bar"):  # an over-rider bar between the guards
        g = b["guards"][0]
        yy = b["bar"]
        path = smooth_path([(-g["x"], yy, zf - end * 0.0), (0, yy + 0.004, zf + end * 0.012), (g["x"], yy, zf)], 16)
        tube(mesh, path, 0.013, CHROME, (12, 6, 4)[level])
    if level == 0:
        for sx in (1, -1):  # the brackets back to the frame, and the bumper bolts' domed heads
            plate_box(mesh, (sx * 0.36, y0, zf - end * (b.get("face", 0) + 0.14)), (X, Y, Z), (0.006, 0.03, 0.12), UNDER)
            for xb in (0.30, 0.62):
                sg = b.get("face", 0.0) + b.get("bow", 0.05) * (xb / half) ** 2
                turned(mesh, (sx * xb, y0 - 0.10 * h, zf - end * (sg - 0.017)), (0, 0, end), [(0.013, -0.002), (0.012, 0.004), (0.007, 0.0075), (0.0, 0.0085)], CHROME, 14)


def headlight(mesh, car, h, level):
    """A 7 inch sealed beam: the body's own bucket, the chrome trim ring and the fluted glass."""
    sides = (48, 20, 10)[level]
    c = np.array([h["x"], h["y"], float(car.z(h["s"]))])
    axis = unit(np.array([h.get("out", 0.0), h.get("up", 0.0), 1.0]))
    right, up, out = frame_at(axis)
    r = h.get("ring", 0.118)
    hood = h.get("visor", 0.0)
    a = 2 * math.pi * np.arange(sides) / sides
    ring = right[None] * np.cos(a)[:, None] + up[None] * np.sin(a)[:, None]
    lid = hood * np.clip(np.sin(a) + 0.25, 0, 1.25) ** 1.5 / 1.4  # the eyebrow: the top edge reaches further forward
    # The fender's own rim round the lamp, from inside the body out to its rolled edge.
    prof = [(r + 0.012, -h.get("deep", 0.16)), (r + 0.012, -0.045), (r + 0.010, -0.018), (r + 0.004, -0.005), (r - 0.004, 0.0), (r - 0.009, -0.006),
            (r - 0.010, -0.03)]
    G = np.array([c + ring * p[0] + out * (p[1] + (lid[:, None] if k >= 1 else 0)) for k, p in enumerate(prof)])
    N = grid_normals(G, True)
    if np.einsum("ijk,ijk->ij", N[:3], np.broadcast_to(ring, G[:3].shape)).sum() < 0:
        N = -N
    quads(mesh, G, N, None, [h.get("look", BODY)], None, True)
    ring_look = CHROME
    turned(mesh, c - out * 0.012, axis, [(r - 0.008, -0.03), (r - 0.009, -0.004), (r - 0.013, 0.004), (r - 0.020, 0.004), (0.090, -0.004), (0.088, -0.012)],
           ring_look, sides)
    lens = [(0.0888 * math.sin(t), -0.012 + 0.026 * (math.cos(t) - math.cos(1.25)) / (1 - math.cos(1.25))) for t in np.linspace(1.25, 0, (8, 4, 3)[level])]
    lens = [(0.0888 * math.sin(t) / math.sin(1.25), z) for t, (_, z) in zip(np.linspace(1.25, 0, len(lens)), lens)]
    turned(mesh, c - out * 0.012, axis, lens, lamp(0), sides)
    if level == 0:
        # The lens's moulded flutes: thin raised ribs, and the three aiming bumps every sealed beam has.
        for k in range(-6, 7):
            x = k * 0.0125
            hh = math.sqrt(max(0.082 ** 2 - x * x, 0))
            yy = np.linspace(-hh, hh, 9)
            rr = np.sqrt(x * x + yy * yy) / 0.0888
            zz = -0.024 + 0.026 * np.clip(1 - rr ** 2, 0, 1) ** 0.75 + 0.0006
            path = c + right * x + up * yy[:, None] + out * zz[:, None]
            sweep(mesh, path, np.tile(out, (9, 1)), half_round(0.003, 0.0014, 4), lamp(0, 0.82), cap=False)
        for k in range(3):
            t = math.pi / 2 + k * 2 * math.pi / 3
            turned(mesh, c + (right * math.cos(t) + up * math.sin(t)) * 0.076 - out * 0.012, axis, [(0.004, -0.004), (0.004, 0.003), (0.0, 0.004)], lamp(0, 0.9), 8)


def small_lamp(mesh, centre, axis, size, kind, level, bezel=0.010, up=(0, 1, 0)):
    """A round or oval lamp in a chrome bezel. size: (half across, half up, how far the lens domes out)."""
    sides = (32, 14, 8)[level]
    w, h, d = size
    r = max(w, h)
    sq = (w / r, h / r)
    turned(mesh, centre, axis, [(r + bezel, -0.04), (r + bezel, 0.0), (r + bezel * 0.6, 0.007), (r, 0.006), (r - 0.002, 0.0)], CHROME, sides, sq, up)
    n = (6, 3, 2)[level]
    turned(mesh, centre, axis, [(r * math.cos(t), d * math.sin(t)) for t in np.linspace(0, math.pi / 2, n + 1)], lamp(kind), sides, sq, up)
    if level == 0 and kind == 1:  # the lens's moulded rings
        for f in (0.45, 0.72):
            turned(mesh, np.asarray(centre) + unit(axis) * (d * math.sqrt(1 - f * f)), axis, [(r * f + 0.002, -0.001), (r * f, 0.0016), (r * f - 0.002, -0.001)],
                   lamp(kind, 0.8), sides, sq, up)


def tail_light(mesh, car, t, level):
    """A tail lamp standing in the end of the rear fender: chrome housing, red lens, sometimes a clear one under it."""
    c = np.array([t["x"], t["y"], -float(car.L * 0.5 - t["s"])])
    axis = (t.get("out", 0.0), t.get("up", 0.0), -1.0)
    small_lamp(mesh, c, axis, t["size"], 1, level, t.get("bezel", 0.012))
    if "reverse" in t:
        w, h, d, dy = t["reverse"]
        small_lamp(mesh, c + np.array([0, -dy, t.get("reverse_s", 0.0)]), axis, (w, h, d), 2, level, 0.007)


def in_box(x0, x1, y0, y1, p=6.0):
    """A test for a squarish opening with rounded corners."""
    cx, cy, rx, ry = 0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (x1 - x0), 0.5 * (y1 - y0)
    return lambda x, y: (np.abs((x - cx) / rx) ** p + np.abs((y - cy) / ry) ** p) < 1.0


def loop_path(car, x0, x1, y0, y1, p=6.0, n=96, off=0.0):
    a = 2 * math.pi * np.arange(n + 1) / n
    c, s = np.cos(a), np.sin(a)
    x = 0.5 * (x0 + x1) + 0.5 * (x1 - x0) * np.sign(c) * np.abs(c) ** (2 / p)
    y = 0.5 * (y0 + y1) + 0.5 * (y1 - y0) * np.sign(s) * np.abs(s) ** (2 / p)
    return np.column_stack([x, y, car.z(car.s0 + car.face(1, x, y)) + off])


def grille(mesh, car, g, level):
    """The opening in the nose and what fills it. Returns the hole to cut."""
    x0, x1, y0, y1 = -g["half"], g["half"], g["low"], g["high"]
    p = g.get("p", 6.0)
    kind = g["kind"]
    face = lambda x, y, back=0.0: np.array([x, y, float(car.z(car.s0 + car.face(1, x, y))) - back])
    lk = g.get("look", CHROME)
    n = (96, 40, 20)[level]
    # The dark behind it, with the radiator core's fins.
    loop = loop_path(car, x0, x1, y0, y1, p, n)
    mid = loop[:-1].mean(axis=0) - [0, 0, 0.11]
    back = loop - [0, 0, 0.13]
    G = np.stack([loop, back])
    N = np.broadcast_to(unit(mid - loop) * [1, 1, 0], G.shape)
    quads(mesh, G, N, None, [DARK])
    pts = np.vstack([mid, back])
    mesh.add(pts, np.tile(Z, (len(pts), 1)), [(0, 1 + k, 2 + k) for k in range(n)], look(PLAIN, (0.03, 0.03, 0.03)))
    # The surround.
    w = g.get("surround", 0.024)
    if w:
        sweep(mesh, loop, np.tile(Z, (len(loop), 1)) + 0, half_round(w, w * 0.55, (7, 5, 3)[level]), g.get("surround_look", lk), cap=False)
    inside = in_box(x0, x1, y0, y1, p)

    def bar(path, width, deep, back=0.012, lk_=lk):
        """A thin plated strip, edge on, following the nose."""
        q = np.array([face(x, y, back) for x, y in path if inside(np.array(x), np.array(y))])
        if len(q) >= 2:
            sweep(mesh, q, np.tile(Z, (len(q), 1)), [(width / 2, -deep), (width / 2, -0.002), (width / 4, 0.0), (-width / 4, 0.0), (-width / 2, -0.002), (-width / 2, -deep)], lk_)

    m = (24, 10, 6)[level]
    if kind in ("eggcrate", "bars", "teeth"):
        ny, nx = g.get("rows", 0), g.get("columns", 0)
        if level == 2:
            ny, nx = min(ny, 3), 0
        for k in range(1, ny + 1):
            y = y0 + (y1 - y0) * k / (ny + 1)
            bar([(x, y) for x in np.linspace(x0, x1, m * 3)], g.get("bar", 0.006), 0.035)
        for k in range(1, nx + 1):
            x = x0 + (x1 - x0) * k / (nx + 1)
            bar([(x, y) for y in np.linspace(y0, y1, m)], g.get("bar", 0.006), 0.035, 0.014)
        for y, w_, d_ in g.get("big_bars", []):
            q = np.array([face(x, y, -0.006) for x in np.linspace(x0 * 1.0, x1 * 1.0, m * 2)])
            sweep(mesh, q, np.tile(Z, (len(q), 1)), half_round(w_, d_, (9, 5, 3)[level]), CHROME)
    if "spinner" in g:  # one big chrome bullet in the middle of a bar
        y, r, l = g["spinner"]
        c = face(0, y, 0.02)
        prof = [(r * 1.28, -0.02), (r * 1.28, 0.0), (r * 1.18, 0.012), (r * 1.02, 0.010)]
        turned(mesh, c, Z, prof, CHROME, (40, 18, 10)[level])
        turned(mesh, c, Z, [(r * math.cos(t) ** 0.8, 0.008 + l * math.sin(t)) for t in np.linspace(0, math.pi / 2, (12, 6, 4)[level])], CHROME, (40, 18, 10)[level])
    for l in g.get("lamps", []):  # the parking lamps in its ends
        for sx in (1, -1):
            c = face(l["x"], l["y"], l.get("back", 0.0)) * [sx, 1, 1]
            ax = unit(np.array([sx * l.get("out", 0.0), 0, 1.0]))
            small_lamp(mesh, c, ax, l["size"], 3, level, 0.008)
    return inside


# --- Plates: Missouri's 1949-54 issue, white on maroon, renewed with a sticker for 1955 ---

def plate(mesh, centre, normal, seed, level, state="MISSOURI", ground=(0.25, 0.035, 0.05), letters=(0.80, 0.79, 0.74)):
    from build_car import FONT_5X7
    right, up, out = frame_at(normal)
    c = np.asarray(centre, float)
    maroon, white = look(PLAIN, ground), look(PLAIN, letters)
    w, h = 0.1525, 0.076
    plate_box(mesh, c, (right, up, out), (w, h, 0.0012), maroon)
    if level:
        plate_box(mesh, c + out * 0.0014, (right, up, out), (w * 0.72, h * 0.36, 0.0004), look(PLAIN, (0.45, 0.32, 0.32)))
        return
    for sx, sy, hx, hy in ((0, 1, w - 0.006, 0.0014), (0, -1, w - 0.006, 0.0014), (1, 0, 0.0014, h - 0.006), (-1, 0, 0.0014, h - 0.006)):
        plate_box(mesh, c + right * sx * (w - 0.007) + up * sy * (h - 0.007) + out * 0.0016, (right, up, out), (hx, hy, 0.0008), white)

    def text(t, y, size, adv):
        px, py = size * 0.62 / 5, size / 7
        x0 = -0.5 * adv * (len(t) - 1) - 2.5 * px
        for k, ch in enumerate(t):
            for r, row in enumerate(FONT_5X7.get(ch, FONT_5X7[" "])):
                i = 0
                while i < 5:
                    if row[i] != "1":
                        i += 1
                        continue
                    j = i
                    while j < 5 and row[j] == "1":
                        j += 1
                    plate_box(mesh, c + right * (x0 + k * adv + 0.5 * (i + j) * px) + up * (y + size / 2 - (r + 0.5) * py) + out * 0.0018, (right, up, out),
                              (0.5 * (j - i) * px + 0.0003, 0.5 * py + 0.0002, 0.0010), white)
                    i = j

    rng = np.random.default_rng(seed)
    n = "%06d" % int(rng.integers(100000, 999999))
    text(state, 0.046, 0.021, 0.0205)
    text(n[:3] + "-" + n[3:], -0.016, 0.068, 0.039)
    for sx in (1, -1):  # its bolts
        for sy in (1, -1):
            turned(mesh, c + right * sx * 0.089 + up * sy * 0.064 + out * 0.0012, out, [(0.006, 0), (0.005, 0.003), (0, 0.004)], STAINLESS, 10)


# --- Handles, mirror, wipers, aerial, ornament ---

def door_handle(mesh, skin, car, s, y, level):
    """A chrome pull with a push button, on its two feet."""
    p, n = skin.hit((3, y, float(car.z(s))), (-1, 0, 0))
    if p is None:
        return
    path = smooth_path([p + n * 0.006 + Z * 0.085, p + n * 0.032 + Z * 0.055, p + n * 0.037, p + n * 0.032 - Z * 0.055, p + n * 0.006 - Z * 0.075], 14 if level == 0 else 6)
    sweep(mesh, path, np.tile(n, (len(path), 1)), [(0.011, -0.004), (0.011, 0.002), (0.006, 0.006), (-0.006, 0.006), (-0.011, 0.002), (-0.011, -0.004)], CHROME, True)
    if level == 0:
        turned(mesh, p + n * 0.004 + Z * 0.088, n, [(0.019, -0.006), (0.018, 0.003), (0.013, 0.006), (0.012, 0.004)], CHROME, 24)
        turned(mesh, p + n * 0.004 + Z * 0.088, n, [(0.011, 0.0), (0.011, 0.010), (0.008, 0.013), (0.0, 0.014)], CHROME, 20)
        turned(mesh, p + n * 0.003 - Z * 0.078, n, [(0.013, -0.006), (0.012, 0.003), (0.0, 0.006)], CHROME, 18)


def mirror(mesh, skin, car, m, level):
    """One round mirror on the driver's door: all most cars had, and that as an extra."""
    p, n = skin.hit((3, m["y"], float(car.z(m["s"]))), (-1, 0, 0)) if "x" not in m else skin.hit((m["x"], 3, float(car.z(m["s"]))), (0, -1, 0))
    if p is None:
        return
    head = p + np.array([0.10, 0.115, 0.0])
    turned(mesh, p, n, [(0.022, -0.006), (0.020, 0.004), (0.010, 0.010)], CHROME, 18)
    tube(mesh, smooth_path([p, p + n * 0.05 + Y * 0.02, head - Y * 0.02, head + Z * 0.02], 8), 0.0065, CHROME, 8)
    r = 0.056
    turned(mesh, head, Z, [(r, -0.004), (r, 0.004), (r * 0.8, 0.022), (r * 0.4, 0.034), (0, 0.037)], CHROME, 28)
    turned(mesh, head, -Z, [(r, 0.0), (r - 0.003, 0.006), (r - 0.005, 0.004)], CHROME, 28)
    turned(mesh, head - Z * 0.003, -Z, [(r - 0.004, 0.0), (0, 0.0005)], look(METAL, (0.8, 0.82, 0.85), 0.03), 28)


def wipers(mesh, car, s, x_list, y, length, slope):
    """Vacuum wipers, parked along the foot of the windscreen."""
    for x in x_list:
        base = np.array([x, y, float(car.z(s))])
        turned(mesh, base, unit(np.array([0, 1.0, 0.5])), [(0.014, -0.01), (0.013, 0.008), (0.008, 0.016), (0, 0.018)], CHROME, 14)
        tip = base + np.array([-length * 0.62, 0.05, -0.05 * slope - 0.03])
        tube(mesh, [base + Y * 0.012, 0.5 * (base + tip) + Y * 0.018, tip], 0.0032, STAINLESS, 6)
        a, b = tip + np.array([length * 0.5, -0.012, 0.012]), tip + np.array([-length * 0.45, 0.012, -0.03])
        tube(mesh, [a, tip, b], 0.0028, STAINLESS, 5)
        tube(mesh, [a - Y * 0.006, tip - Y * 0.006, b - Y * 0.006], 0.0035, RUBBER, 5)


def aerial(mesh, skin, car, s, x, height=0.75):
    p, n = skin.hit((x, 3, float(car.z(s))), (0, -1, 0))
    if p is None:
        return
    turned(mesh, p, Y, [(0.016, -0.006), (0.015, 0.006), (0.008, 0.02), (0.004, 0.024)], CHROME, 14)
    d = unit(np.array([0.03, 1.0, -0.16]))
    tube(mesh, [p, p + d * height * 0.34], 0.0034, CHROME, 6)
    tube(mesh, [p + d * height * 0.33, p + d * height * 0.68], 0.0024, CHROME, 6)
    tube(mesh, [p + d * height * 0.67, p + d * height], 0.0015, CHROME, 5)
    turned(mesh, p + d * height, d, [(0.0035, -0.003), (0.0035, 0.002), (0, 0.004)], CHROME, 8)


def ornament(mesh, skin, car, o, level):
    """The bonnet ornament: a chrome dart with swept wings (our own, nobody's trademark)."""
    p, n = skin.hit((0, 3, float(car.z(o["s"]))), (0, -1, 0))
    if p is None:
        return
    L = o.get("length", 0.30)
    m = (18, 8, 5)[level]
    t = np.linspace(0, 1, m + 1)
    body = p + np.column_stack([0 * t, 0.028 + 0.022 * t, L * (0.45 - t)])
    tube(mesh, body, 0.017 * np.sin(np.clip(t * 0.94 + 0.03, 0, 1) * math.pi) ** 0.6 + 0.001, CHROME, (12, 8, 5)[level])
    block(mesh, p + [0, 0.008, L * 0.05], (0.010, 0.02, L * 0.26), CHROME, round_=0.6)
    if o.get("wings", True):
        for sx in (1, -1):
            w = np.linspace(0, 1, 7)
            q = p + np.column_stack([sx * (0.008 + w * o.get("span", 0.085)), 0.036 + 0.018 * w, L * (0.20 - 0.62 * w ** 1.2)])
            sweep(mesh, q, np.tile(Y, (7, 1)), [(0.020, -0.001), (0.0, 0.0055), (-0.020, -0.001), (0.0, -0.003)], CHROME, True, scale=1 - 0.75 * w)


def letters(mesh, skin, car, text, end, y, height, lk=CHROME, spacing=1.15, depth=0.004):
    """The maker's name in separate chrome block letters across the nose or tail."""
    from build_car import FONT_5X7
    px = height / 7
    adv = 6 * px * spacing
    x0 = -0.5 * adv * (len(text) - 1)
    for k, ch in enumerate(text):
        x = (x0 + k * adv) * (1 if end < 0 else 1)
        o = np.array([-x if end < 0 else x, y, end * 5.0])
        o[0] = x * (1 if end > 0 else -1)
        p, n = skin.hit(o, (0, 0, -end))
        if p is None:
            continue
        n = unit(n * [0.3, 1, 1])
        right, up, out = frame_at(n)
        for r, row in enumerate(FONT_5X7.get(ch, FONT_5X7[" "])):
            i = 0
            while i < 5:
                if row[i] != "1":
                    i += 1
                    continue
                j = i
                while j < 5 and row[j] == "1":
                    j += 1
                plate_box(mesh, p + right * ((0.5 * (i + j) - 2.5) * px) + up * ((3 - r) * px) + out * depth * 0.5, (right, up, out),
                          (0.5 * (j - i) * px, 0.5 * px, depth * 0.5), lk)
                i = j


# --- Under the car ---

def running_gear(mesh, car, level):
    """The frame rails, engine and gearbox, propeller shaft, live rear axle on leaf springs, exhaust and tank."""
    sp = car.spec
    y = sp["body"]["floor_y"]
    zf, zr = float(car.z(car.front_axle)), float(car.z(car.rear_axle))
    R = sp["wheel_radius"]
    sides = 12 if level == 0 else 6
    for sx in (1, -1):
        rail = smooth_path([(sx * 0.42, y + 0.10, zf + sp['front_overhang'] - 0.30), (sx * 0.42, y + 0.03, zf), (sx * 0.50, y - 0.045, zf - 0.7), (sx * 0.52, y - 0.045, zr + 0.6),
                            (sx * 0.47, y + 0.06, zr), (sx * 0.47, y + 0.06, zr - 0.70)], 24 if level == 0 else 8)
        sweep(mesh, rail, np.tile(-Y, (len(rail), 1)), [(0.032, -0.06), (0.032, 0.03), (-0.032, 0.03), (-0.032, -0.06)], UNDER)
        # Leaf springs and shocks at the back.
        if level == 0:
            for k in range(4):
                l = 0.66 - 0.14 * k
                t = np.linspace(-1, 1, 11)
                leaf = np.column_stack([np.full(11, sx * 0.55), R - 0.06 - 0.008 * k + 0.05 * t * t * (l / 0.66) ** 2, zr + t * l])
                sweep(mesh, leaf, np.tile(-Y, (11, 1)), [(0.022, -0.003), (0.022, 0.003), (-0.022, 0.003), (-0.022, -0.003)], IRON)
            tube(mesh, [(sx * 0.50, R - 0.04, zr - 0.05), (sx * 0.40, R + 0.24, zr - 0.02)], 0.024, UNDER, 10)
            # Front: lower arm and coil.
            plate_box(mesh, (sx * 0.52, R - 0.10, zf), (X, Y, Z), (0.15, 0.012, 0.10), UNDER)
            t = np.linspace(0, 1, 60)
            coil = np.column_stack([sx * 0.50 + 0.055 * np.cos(t * 12 * math.pi), R - 0.08 + 0.26 * t, zf + 0.055 * np.sin(t * 12 * math.pi)])
            tube(mesh, coil, 0.007, UNDER, 5)
    tube(mesh, [(-sp["track_rear"] / 2 + 0.05, R, zr), (sp["track_rear"] / 2 - 0.05, R, zr)], 0.038, IRON, sides)
    block(mesh, (0, R, zr), (0.13, 0.14, 0.14), IRON, round_=0.9, nu=16 if level == 0 else 8)
    tube(mesh, [(0, R + 0.01, zr + 0.13), (0, y - 0.02, zf - 0.95)], 0.032, IRON, sides)
    block(mesh, (0, y - 0.02, zf - 0.72), (0.14, 0.12, 0.28), IRON, round_=0.5)      # gearbox
    block(mesh, (0, y - 0.03, zf - 0.15), (0.13, 0.10, 0.34), UNDER, round_=0.4)      # the sump
    ex = sp.get("exhaust", (0.44, 0.06))
    ty = y - 0.02
    path = smooth_path([(-0.24, ty, zf - 0.3), (-0.30, ty - 0.03, zf - 1.0), (-0.36, ty - 0.03, zr + 0.9), (-0.36, ty - 0.02, zr + 0.45), (-0.36, R + 0.16, zr),
                        (-ex[0], ty - 0.02, zr - 0.45), (-ex[0], ty - 0.05, -car.L / 2 + ex[1])], 40 if level == 0 else 12)
    tube(mesh, path, 0.023, IRON, sides, cap=False)
    turned(mesh, path[-1], unit(path[-1] - path[-2]), [(0.020, -0.05), (0.018, -0.001)], DARK, 12)
    block(mesh, (-0.36, ty - 0.03, zr + 0.95), (0.10, 0.065, 0.28), IRON, round_=0.6)    # the silencer
    if not sp.get("tank_in_cab"):
        block(mesh, (0.05, y - 0.02, zr - 0.72), (0.34, 0.08, 0.24), UNDER, round_=0.25)  # the tank


def wheel_wells(mesh, car):
    """Dark inner walls and arch tops behind the wheels are the body's own folds; the splash shield ahead of the firewall."""
    z = float(car.z(car.spec["cabin"]["belt"][0][0])) + 0.05
    w = car.b["half_width_max"] * 0.52
    plate_box(mesh, (0, 0.55, z + 0.2), (X, Y, Z), (w, 0.25, 0.01), UNDER)


# --- The cabin ---

def bench(mesh, centre, half_width, height, cloth, piping, level, back=0.52, lean=13.0, two_tone=None):
    """A sprung bench seat: a deep cushion and back, pleated, with piped edges."""
    c = np.asarray(centre, float)
    a = math.radians(lean)
    up, fwd = np.array([0, math.cos(a), -math.sin(a)]), np.array([0, math.sin(a), math.cos(a)])
    nu, nv = ((40, 14), (16, 8), (8, 4))[level]
    side = two_tone or cloth
    block(mesh, c + [0, -0.085, 0.20], (half_width, 0.095, 0.27), cloth, round_=0.28, nu=nu, nv=nv)
    b = c + np.array([0, -0.02, -0.09])
    block(mesh, b + up * back * 0.5, (half_width, back * 0.5, 0.085), side, (X, up, fwd), 0.28, nu, nv)
    block(mesh, c + [0, -0.22, 0.17], (half_width * 0.9, 0.08, 0.20), FELT, round_=0.2, nu=8, nv=4)
    if level == 0:
        # The pleated middle panels: rounded ribs side by side, front to back and up the backrest.
        n = int(half_width * 2 / 0.062)
        for k in range(n):
            x = -half_width * 0.90 + half_width * 1.8 * (k + 0.5) / n
            t = np.linspace(0, 1, 7)
            path = np.column_stack([np.full(7, x), c[1] + 0.004 + 0.006 * np.sin(t * math.pi), c[2] - 0.02 + 0.44 * t])
            sweep(mesh, path, np.tile(Y, (7, 1)), half_round(0.056, 0.008, 5), cloth)
            p = b + up * (0.07 + (back - 0.17) * t)[:, None] + fwd * 0.083 + X * x
            sweep(mesh, p, np.tile(fwd, (7, 1)), half_round(0.056, 0.008, 5), cloth)
        for f in (1.0,):
            top = [b + up * (back - 0.005) + X * x * half_width * 0.95 + fwd * 0.045 for x in np.linspace(-1, 1, 12)]
            tube(mesh, top, 0.005, piping, 6)
            front = [c + np.array([x * half_width * 0.96, -0.012, 0.463]) for x in np.linspace(-1, 1, 12)]
            tube(mesh, front, 0.005, piping, 6)


def cabin(mesh, car, level):
    """Door cards, floor, benches, dash, wheel, pedals and column shift."""
    sp = car.spec
    g = sp["cabin"]
    i = sp["interior"]
    cloth, trim, metal = i["cloth"], i["trim"], i["dash"]
    piping = i.get("piping", trim)
    floor = i["floor_y"]
    loop = car.belt_loop(0.0, 100 if level == 0 else 36)
    inner = car.belt_loop(0.075, 100 if level == 0 else 36)
    # The window sills, then the door cards down to the floor.
    n = len(loop)
    low = inner.copy()
    low[:, 1] = floor
    mid1, mid2 = inner.copy(), inner.copy()
    mid1[:, 1] = inner[:, 1] * 0.6 + floor * 0.4
    mid2[:, 1] = inner[:, 1] * 0.55 + floor * 0.45
    G = np.stack([loop + [0, 0.006, 0], inner + [0, 0.004, 0], inner - [0, 0.03, 0], mid1, mid2, low])
    c = loop.mean(axis=0)
    N = grid_normals(G, True)
    want = (c - G) * [1, 0, 1]
    if np.einsum("ijk,ijk->ij", N[2:], want[2:]).sum() < 0:
        N = -N
    N[0:2] = Y
    which = np.zeros((5, n), int)
    which[3] = 1
    which[4] = 2
    quads(mesh, G, N, which, [metal, piping, trim] if level == 0 else [metal, trim, trim], None, True)
    zc = c[2]
    pts = np.vstack([[0, floor, zc], low])
    mesh.add(pts, np.tile(Y, (n + 1, 1)), [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)], i.get("carpet", FELT))
    if level == 2:
        return
    hip = np.array(i["driver"], float)
    zs = float(car.z(hip[2]))
    w = i["seat_half"]
    bench(mesh, (0, hip[1] - 0.06, zs - 0.07), w, 0, cloth, piping, level, i.get("back", 0.50), two_tone=i.get("cloth2"))
    if "rear" in i:
        bench(mesh, (0, i["rear"][1] - 0.06, float(car.z(i["rear"][2])) - 0.07), i.get("rear_half", w), 0, cloth, piping, level, i.get("back", 0.50) + 0.03, 18.0, i.get("cloth2"))
    if "shelf" in i:  # the parcel shelf (or a wagon's load floor)
        s0, s1, y, hw = i["shelf"]
        plate_box(mesh, (0, y, 0.5 * float(car.z(s0) + car.z(s1))), (X, Y, Z), (hw, 0.012, 0.5 * abs(s1 - s0)), i.get("shelf_look", trim))
    # The dash: a painted steel panel, the instrument hood, a chrome strip, radio and glovebox.
    d = i["dash_at"]
    zd, yd = float(car.z(d[0])), d[1]
    hw = d[2]
    m = (40, 16)[level]
    x = np.linspace(-hw, hw, m + 1)
    zz = zd + 0.05 * (np.abs(x) / hw) ** 2.2 * -1.0
    prof = [(0.055, 0.010), (0.045, -0.012), (0.012, -0.016), (-0.012, -0.012), (-0.05, -0.030), (-0.14, -0.022), (-0.19, 0.0), (-0.20, 0.05)]
    G = np.array([np.column_stack([x, np.full(m + 1, yd + py), zz + pz]) for py, pz in prof])
    # Its top runs forward to the foot of the windscreen.
    ahead = loop[loop[:, 2] > zd - 0.1]
    ahead = ahead[np.argsort(ahead[:, 0])]
    foot = np.column_stack([x, np.interp(x, ahead[:, 0], ahead[:, 1]) + 0.004, np.maximum(np.interp(x, ahead[:, 0], ahead[:, 2]) - 0.035, zz + 0.012)])
    G = np.concatenate([foot[None], (0.5 * (foot + G[0]) + [0, 0.012, 0])[None], G])
    N = grid_normals(G)
    if N[6, m // 2, 2] > 0:
        N = -N
    quads(mesh, G, N, None, [metal])
    drv = hip[0]
    # Instruments: a round speedometer with small dials beside it, in a hooded pod.
    pod = np.array([drv, yd + 0.0, zd - 0.022 - 0.05 * (drv / hw) ** 2.2])
    look_back = unit(np.array([0, 0.28, -1.0]))
    r = 0.082
    turned(mesh, pod, look_back, [(r + 0.035, -0.05), (r + 0.030, 0.012), (r + 0.016, 0.024), (r + 0.006, 0.020), (r, 0.004)], metal, 40 if level == 0 else 14, (1.35, 1.0))
    turned(mesh, pod, look_back, [(r + 0.010, 0.022), (r + 0.004, 0.026), (r - 0.002, 0.018)], CHROME, 40 if level == 0 else 14, (1.35, 1.0))
    turned(mesh, pod + look_back * 0.006, look_back, [(r, 0.0), (0, 0.0005)], look(PLAIN, i.get("dial", (0.03, 0.035, 0.04))), 32 if level == 0 else 12, (1.35, 1.0))
    if level == 0:
        right, up, out = frame_at(look_back)
        ink = look(PLAIN, (0.86, 0.84, 0.74))
        for k in range(12):  # the speedometer's marks, 0 to 110 across the top
            t = math.radians(200 - 20 * k)
            v = right * math.cos(t) * 1.3 + up * math.sin(t)
            p = pod + look_back * 0.0075
            tube(mesh, [p + v * 0.060, p + v * (0.074 if k % 2 == 0 else 0.069)], 0.0011, ink, 4)
        t = math.radians(200)
        v = right * math.cos(t) * 1.3 + up * math.sin(t)
        tube(mesh, [pod + look_back * 0.009, pod + look_back * 0.009 + v * 0.062], [0.0016, 0.0006], look(PLAIN, (0.75, 0.12, 0.05)), 5)
        turned(mesh, pod + look_back * 0.007, look_back, [(0.008, 0), (0.007, 0.004), (0, 0.005)], CHROME, 14)
        for sx in (-1, 1):  # fuel and temperature
            q = pod + look_back * 0.0075 + right * sx * 0.045 - up * 0.040
            turned(mesh, q, look_back, [(0.018, 0.0), (0.0175, 0.002), (0.016, 0.0005), (0, 0.0006)], look(PLAIN, (0.05, 0.05, 0.055)), 20)
            tube(mesh, [q + look_back * 0.002, q + look_back * 0.002 + up * 0.012 + right * 0.006 * sx], 0.0007, ink, 4)
        # The chrome strip right across, the radio with its grille and two knobs, the clock, the glovebox button.
        strip = np.column_stack([x, np.full(m + 1, yd - 0.055), zz - 0.030])
        sweep(mesh, strip, np.tile(-Z, (m + 1, 1)), half_round(0.022, 0.006, 6), CHROME)
        rc = np.array([0.0, yd - 0.005, zd - 0.030])
        plate_box(mesh, rc, (X, Y, Z), (0.10, 0.036, 0.008), CHROME)
        plate_box(mesh, rc + [0, 0.008, -0.0085], (X, Y, Z), (0.062, 0.013, 0.001), look(PLAIN, (0.62, 0.55, 0.36)))
        for k in range(9):
            plate_box(mesh, rc + [-0.052 + 0.013 * k, 0.008, -0.0098], (X, Y, Z), (0.0006, 0.007 if k % 2 else 0.010, 0.0003), DARK)
        for k in range(5):
            plate_box(mesh, rc + [-0.044 + 0.022 * k, -0.021, -0.012], (X, Y, Z), (0.009, 0.006, 0.005), look(PLAIN, (0.78, 0.74, 0.62)))
        for sx in (-1, 1):
            turned(mesh, rc + [sx * 0.083, 0.0, -0.008], -Z, [(0.013, 0), (0.012, 0.016), (0.009, 0.019), (0, 0.020)], look(PLAIN, (0.78, 0.74, 0.62)), 18)
        turned(mesh, (-drv, yd + 0.005, zd - 0.032), -Z, [(0.040, -0.01), (0.038, 0.004), (0.034, 0.002), (0, 0.0025)], look(PLAIN, (0.05, 0.05, 0.05)), 28)
        turned(mesh, (-drv, yd + 0.005, zd - 0.032), -Z, [(0.043, -0.01), (0.041, 0.006), (0.036, 0.004)], CHROME, 28)
        turned(mesh, (-drv, yd - 0.085, zd - 0.030), -Z, [(0.011, 0), (0.010, 0.009), (0, 0.010)], CHROME, 16)
        for k, xk in enumerate((-0.20, -0.16, 0.16, 0.205)):  # lights, wipers, lighter, choke
            turned(mesh, (xk, yd - 0.085, zd - 0.026), -Z, [(0.006, 0), (0.006, 0.012), (0.012, 0.014), (0.010, 0.022), (0, 0.024)], look(PLAIN, (0.78, 0.74, 0.62)), 14)
    # Steering wheel: a big thin rim, a deep hub with a chrome horn ring, the column and its shift lever.
    c = np.array([hip[0], i["wheel"][1], float(car.z(i["wheel"][0]))])
    axis = unit(np.array([0, 0.52, -1.0]))
    right, up, out = frame_at(axis)
    plastic = i.get("wheel_look", look(PLAIN, (0.72, 0.68, 0.56)))
    R = i.get("wheel_radius", 0.222)
    k = 48 if level == 0 else 16
    a = 2 * math.pi * np.arange(k + 1) / k
    rim = c + (right * np.cos(a)[:, None] + up * np.sin(a)[:, None]) * R
    tube(mesh, rim, 0.0125, plastic, 10 if level == 0 else 5, cap=False)
    for sx in (1, -1):
        tube(mesh, [c - out * 0.045, c + right * sx * 0.10 - out * 0.03 - up * 0.01, c + right * sx * (R - 0.004) - up * 0.02], [0.016, 0.011, 0.009], plastic, 8)
    turned(mesh, c - out * 0.05, axis, [(0.050, -0.05), (0.052, 0.0), (0.042, 0.022), (0.030, 0.030), (0, 0.034)], plastic, 28)
    turned(mesh, c - out * 0.05, axis, [(0.030, 0.029), (0.027, 0.036), (0, 0.039)], CHROME, 24)
    if level == 0:
        t = math.pi * (1.0 + np.linspace(-0.02, 1.02, 25))
        ring = c - out * 0.024 + (right * np.cos(t)[:, None] + up * np.sin(t)[:, None]) * R * 0.66
        tube(mesh, np.vstack([c - out * 0.02 + right * 0.04 * -1, ring, c - out * 0.02 + right * 0.04]), 0.0042, CHROME, 6)
    foot = np.array([hip[0], floor + 0.18, zd + 0.12])
    tube(mesh, [c - out * 0.06, foot], 0.024, metal, 12)
    lever = c - out * 0.14
    tube(mesh, smooth_path([lever, lever - right * -0.0 + X * -0.12 + Y * 0.02, lever + X * -0.20 + Y * 0.045], 8), 0.0055, CHROME, 6)
    turned(mesh, lever + X * -0.20 + Y * 0.045, unit(np.array([-1.0, 0.3, 0])), [(0.008, -0.004), (0.012, 0.008), (0.009, 0.022), (0, 0.026)], plastic, 14)
    if level == 0:
        # Pedals through the floor: clutch, brake, and the long accelerator.
        for xp in ((0.15, 0.03) if sp.get("clutch", True) else (0.06,)):
            q = np.array([hip[0] + xp, floor + 0.13, zd + 0.06])
            block(mesh, q, (0.036, 0.030, 0.008), RUBBER, (X, unit(np.array([0, 1, 0.5])), unit(np.array([0, -0.5, 1]))), 0.3)
            tube(mesh, [q, q + np.array([0, -0.12, 0.10])], 0.008, UNDER, 6)
        q = np.array([hip[0] - 0.14, floor + 0.07, zd + 0.06])
        block(mesh, q, (0.026, 0.095, 0.007), RUBBER, (X, unit(np.array([0, 1, 0.9])), unit(np.array([0, -0.9, 1]))), 0.3)
        # Door furniture: armrests, window winders and door pulls, on every door.
        half = Mesh()
        for s in i["doors"]:
            z = float(car.z(s))
            k = int(np.argmin(np.abs(inner[: len(inner) // 2, 2] - z)))
            q = inner[k]
            x = q[0]
            block(half, (x - 0.03, hip[1] + 0.13, z - 0.12), (0.04, 0.028, 0.17), piping, round_=0.35)
            for dz, dy, l, drop in ((0.18, 0.18, 0.09, -0.8), (0.02, 0.24, 0.085, 0.15)):
                p = np.array([x, hip[1] + dy, z + dz])
                turned(half, p, -X, [(0.022, -0.004), (0.020, 0.008), (0.011, 0.014), (0.009, 0.026)], CHROME, 18)
                e = p + np.array([-0.032, drop * l, -l * math.sqrt(max(1 - drop * drop, 0))])
                tube(half, [p + [-0.024, 0, 0], e], [0.007, 0.005], CHROME, 8)
                if drop < 0:
                    turned(half, e, -X, [(0.010, 0), (0.011, 0.014), (0.007, 0.024), (0, 0.026)], plastic, 12)
        mesh.both_sides(half)
        # The mirror in the middle of the windscreen, sun visors, dome lamp.
        mz, my = float(car.z(i["mirror"][0])), i["mirror"][1]
        block(mesh, (0, my, mz), (0.095, 0.026, 0.010), CHROME, round_=0.4)
        plate_box(mesh, (0, my, mz - 0.0105), (X, Y, Z), (0.084, 0.019, 0.0005), look(METAL, (0.8, 0.82, 0.85), 0.03))
        tube(mesh, [(0, my + 0.02, mz + 0.005), (0, my + 0.07, mz + 0.03)], 0.006, CHROME, 8)
        for sx in (1, -1):
            block(mesh, (sx * 0.34, my + 0.055, mz - 0.10), (0.20, 0.008, 0.075), look(PLAIN, g["headliner"][1]), (X, unit(np.array([0, 1, 0.12])), unit(np.array([0, -0.12, 1]))), 0.25)


# --- The pickup's bed ---

def stepside_bed(s0, s1, half, floor, top, wood):
    """A stepside box: pressed steel sides with a rolled rail, stake pockets, a plank floor with steel skid
    strips, a chained tailgate and a running board between the cab and each fender."""
    def add(mesh, car, skin, level):
        z0, z1 = float(car.z(s0)), float(car.z(s1))
        zc, hl = 0.5 * (z0 + z1), 0.5 * (z0 - z1)
        h = 0.5 * (top - floor)
        for sx in (1, -1):
            plate_box(mesh, (sx * half, floor + h, zc), (X, Y, Z), (0.012, h, hl), BODY)
            tube(mesh, [(sx * (half + 0.012), top, z0), (sx * (half + 0.012), top, z1)], 0.026, BODY, (14, 8, 5)[level])
            if level == 0:
                for yy in (floor + 0.10, floor + 0.30):  # the pressed swages
                    q = np.array([(sx * (half + 0.012), yy, z) for z in np.linspace(z0 - 0.06, z1 + 0.06, 12)])
                    sweep(mesh, q, np.tile(X * sx, (12, 1)), half_round(0.05, 0.010, 7), BODY)
                for f in (0.06, 0.5, 0.94):
                    plate_box(mesh, (sx * (half + 0.018), floor + h, z0 - f * 2 * hl), (X, Y, Z), (0.020, h, 0.028), BODY)
        plate_box(mesh, (0, floor + h, z0 - 0.012), (X, Y, Z), (half, h, 0.012), BODY)
        plate_box(mesh, (0, floor + h - 0.01, z1 + 0.012), (X, Y, Z), (half - 0.01, h - 0.01, 0.014), BODY)  # the tailgate
        tube(mesh, [(-half + 0.02, top - 0.02, z1), (half - 0.02, top - 0.02, z1)], 0.016, BODY, (10, 6, 4)[level])
        plate_box(mesh, (0, floor - 0.02, zc), (X, Y, Z), (half, 0.018, hl), wood)
        if level == 0:
            n = 8
            for k in range(n - 1):
                x = -half + 2 * half * (k + 1) / n
                plate_box(mesh, (x, floor + 0.001, zc), (X, Y, Z), (0.014, 0.003, hl - 0.03), STAINLESS)
            for sx in (1, -1):  # the tailgate's chains, and hinges
                t = np.linspace(0, 1, 24)
                p = np.column_stack([np.full(24, sx * (half + 0.012)), top - 0.03 - 0.10 * np.sin(t * math.pi), z1 + 0.22 * (1 - t) - 0.02])
                tube(mesh, p, 0.005, STAINLESS, 5)
                turned(mesh, (sx * (half - 0.08), floor + 0.02, z1 - 0.012), X, [(0.0, -0.05), (0.016, -0.05), (0.016, 0.05), (0, 0.05)], UNDER, 10)
        # Steps ahead of the fenders.
        for sx in (1, -1):
            for a, b in ((s0 + 0.02, car.rear_axle - 0.42),):
                za, zb = float(car.z(a)), float(car.z(b))
                block(mesh, (sx * (half + 0.13), 0.47, 0.5 * (za + zb)), (0.125, 0.022, 0.5 * (za - zb)), UNDER, round_=0.12, nu=12, nv=6)
    return add


def running_boards(points, apron):
    """Boards between the fenders, rubber-ribbed, with a bright edge; and the apron that closes the nose under the
    radiator, between the front fenders: (s, half width, bottom, top)."""
    def add(mesh, car, skin, level):
        s, w, low, high = apron
        block(mesh, (0, 0.5 * (low + high), float(car.z(s + 0.17))), (w, 0.5 * (high - low), 0.05), BODY, round_=0.3, nu=20, nv=8)
        for sx in (1, -1):  # and the cheeks beside the grille
            block(mesh, (sx * (w + 0.30) * 0.5, 0.5 * (low + high), float(car.z(s + 0.05))), ((w - 0.30) * 0.5, 0.5 * (high - low), 0.10), BODY, round_=0.5, nu=20, nv=10)
        for sx in (1, -1):
            for s0, s1, x0, x1, y in points:
                za, zb = float(car.z(s0)), float(car.z(s1))
                block(mesh, (sx * 0.5 * (x0 + x1), y, 0.5 * (za + zb)), (0.5 * (x1 - x0), 0.024, 0.5 * (za - zb)), RUBBER, round_=0.15, nu=12, nv=6)
                if level == 0:
                    for k in range(6):
                        x = x0 + 0.04 + (x1 - x0 - 0.07) * k / 5
                        plate_box(mesh, (sx * x, y + 0.0245, 0.5 * (za + zb)), (X, Y, Z), (0.006, 0.003, 0.5 * (za - zb) - 0.04), RUBBER)
                    tube(mesh, [(sx * (x1 + 0.001), y + 0.006, za - 0.01), (sx * (x1 + 0.001), y + 0.006, zb + 0.01)], 0.008, STAINLESS, 8)
    return add
