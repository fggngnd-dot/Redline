"""Everything bolted to a Tokyo vehicle: wheels, lamps, seats, plates, mirrors; and
`Veh`, which collects a vehicle's nodes while it is being built.

A `spot` is a 4x4 frame on a surface: +Y out of it, +Z up along it.
"""
import math

import numpy as np

from tv_geo import grid as grid_
from tv_geo import (ISLE, PI, Part, R, S, T, arc, dups, extrude, flat, hexbolt, lathe, mirror_x, place, rad, ring_of,
                    rrect, spread, sweep, tube)
from tv_shell import Cap, Open, box, grid_pts, half_round, inside, rail, ring3, rounded, seg_dist, skin, strip


class Veh:
    def __init__(self, name):
        self.name = name
        self.nodes = {}
        self.pivots = {}
        self.facts = {"lamps": [], "seats": []}

    def add(self, node, *items):
        self.nodes.setdefault(f"{self.name}_{node}", []).extend(flat(list(items)))

    def body(self, *items):
        self.add("body", *items)

    def both(self, *items):
        """On this side and mirrored on the other."""
        self.add("body", mirror_x(list(items)))

    def pivot(self, node, p):
        self.pivots[f"{self.name}_{node}"] = tuple(float(q) for q in p)

    def lamp(self, kind, items, at, facing, mirror=True):
        items = flat(items)
        self.add("lamps", mirror_x(items) if mirror else items)
        for s in ((1, -1) if mirror else (1,)):
            self.facts["lamps"].append({"kind": kind, "at": [round(float(at[0]) * s, 3), round(float(at[1]), 3), round(float(at[2]), 3)], "facing": [facing[0] * s, facing[1], facing[2]]})

    def seat(self, who, x, y, z):
        self.facts["seats"].append({"who": who, "hip": [round(x, 3), round(y, 3), round(z, 3)]})

    def window(self, tub, loop, closed=True, trim="chrome", tw=0.02, th=0.008, depth=0.028, mirror=True, glass=True, pane=None, seg=0.09, frame="paint", sink=0.010):
        """Finishes an opening: its cut edge, bright trim and pane. Open loops end on the centre line."""
        out = []
        p, n = ring3(tub.fn, loop, 0.0, seg, closed)
        out.append(strip(p, p - n * depth, frame, closed))
        if trim:
            out.append(rail(p, n, half_round(tw, th, 3), trim, closed, dens=0.6))
        self.add("body", mirror_x(out) if mirror else out)
        if glass:
            self.pane(tub, pane or loop, sink, mirror, seg)

    def pane(self, tub, loop, sink=0.010, mirror=True, seg=0.12):
        us = [q[0] for q in loop]
        vs = [q[1] for q in loop]
        pts = [(u, v) for u in tub.columns(0.2, 12) for v in np.linspace(min(vs), max(vs), 4)[1:-1] if min(us) < u < max(us)]
        g = [skin(tub.fn, loop, "glass", pts=pts, off=-sink, seg=max(0.14, seg), clear=0.03),
             skin(tub.fn, loop, "glass", pts=pts, off=-sink - 0.004, seg=max(0.14, seg), clear=0.03, flip=True)]
        self.add("glass", mirror_x(g) if mirror else g)


def fr(p, n, up=(0, 1, 0)):
    """A frame at p: +Y along n, +Z toward `up`."""
    n = np.array(n, float) / np.linalg.norm(n)
    up = np.array(up, float) - n * float(np.dot(up, n))
    up /= np.linalg.norm(up)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = np.cross(n, up), n, up, p
    return m


FRONT, BACK, LEFT, RIGHT = (0, 0, 1), (0, 0, -1), (1, 0, 0), (-1, 0, 0)


def card(w, h, mat, u0=0.0, v0=0.0, su=None, sv=None, dens=1.0):
    """A flat picture facing +Y, read the right way round from outside; (u0, v0) is its corner on the sheet."""
    su, sv = su or w, sv or h
    v = [(w / 2, 0, -h / 2), (-w / 2, 0, -h / 2), (-w / 2, 0, h / 2), (w / 2, 0, h / 2)]
    return Part(v, [(0, 1, 2, 3)], [[(u0, v0), (u0 + su, v0), (u0 + su, v0 + sv), (u0, v0 + sv)]], mat, dens)


def lid(w, d, h, mat, r=0.01, seg=1, dens=1.0):
    """A block standing on a surface."""
    return box(w, h, d, mat, r=r, seg=seg, cut=9, at=(0, h / 2, 0), dens=dens)


# --- Wheels ----------------------------------------------------------------------------

AX = R("z", -90)  # turns a lathe's +Y to +X: the outer face of a wheel on the vehicle's left


def tyre(r, w, rim, segs=28, band=None):
    """A cross-ply tyre: round shoulders, tall sidewalls."""
    h = r - rim
    a = w / 2
    prof = [(rim, -a * 0.70), (rim + h * 0.18, -a * 0.90), (rim + h * 0.50, -a * 1.0), (rim + h * 0.80, -a * 0.90), (r - h * 0.05, -a * 0.70)]
    side = lathe([prof[0], prof[2], prof[4]], "tyre", segs, dens=0.6)
    face = lathe([prof[-1], (r, -a * 0.42), (r + 0.002, 0), (r, a * 0.42), (prof[-1][0], -prof[-1][1])], "tread", segs, dens=0.8)
    outer = lathe([(q[0], -q[1]) for q in prof[::-1]], "tyre", segs, dens=1.0)
    out = [side, face, outer]
    if band:
        q0, q1 = rim + h * 0.22, rim + h * band
        out.append(lathe([(q1, a * (0.985 if band > 0.45 else 0.97) + 0.0025), ((q0 + q1) / 2, a * 0.975 + 0.004), (q0, a * 0.915 + 0.003)], "whitewall", segs, dens=0.8))
    return out


def car_wheel(r, w, rim, paint, cap="chrome", capr=0.6, slots=10, segs=28, band=None):
    a = w / 2
    rc = rim * capr
    dish = lathe([(rim + 0.008, a * 0.66), (rim - 0.002, a * 0.75), (rim - 0.012, a * 0.45), (rim - 0.020, a * 0.02),
                  (rim * 0.80, a * 0.10), (rim * 0.72, a * 0.30), (rc * 0.98, a * 0.34)], paint, segs, dens=1.0)
    out = [tyre(r, w, rim, segs, band), dish,
           lathe([(0.0, -a * 0.25), (rim * 0.75, -a * 0.25), (rim - 0.01, -a * 0.2), (rim, -a * 0.72)][::1], "chassis", segs // 2, dens=0.4)]
    if cap:
        out.append(lathe([(rc, a * 0.30), (rc * 1.02, a * 0.42), (rc * 0.93, a * 0.56), (rc * 0.80, a * 0.58), (rc * 0.72, a * 0.53), (rc * 0.45, a * 0.68),
                          (0, a * 0.75)], cap, 20, dens=1.2))
    if slots:
        s = lathe([(1, 0), (0, 0.0)], "slotblack", 7, dens=0.05)
        out.append(ring_of(place(s, T(0, a * 0.215, rim * 0.765), R("x", 22), S(rim * 0.13, 1, rim * 0.042)), slots))
    out.append(place(lathe([(0.0035, 0), (0.0035, 0.028), (0, 0.030)], "rubber", 6, dens=0.4), T(rim * 0.9, a * 0.10, 0), R("z", -25)))
    return place(out, AX)


def truck_wheel(r, w, rim, paint, dual=0.0, segs=36, nuts=8, front=True):
    """A disc wheel with a locking ring. dual: distance between twin tyres."""
    a = w / 2
    out = [tyre(r, w, rim, segs)]
    if front:
        prof = [(rim + 0.012, a * 0.62), (rim + 0.010, a * 0.76), (rim - 0.012, a * 0.76), (rim - 0.020, a * 0.40), (rim - 0.028, a * 0.10), (rim * 0.78, a * 0.55), (rim * 0.62, a * 0.80), (rim * 0.36, a * 0.80)]
        hub = [(rim * 0.36, a * 0.80), (rim * 0.33, a * 1.05), (rim * 0.24, a * 1.12), (0, a * 1.12)]
        ny, nr = a * 0.80, rim * 0.50
    else:
        prof = [(rim + 0.012, a * 0.62), (rim + 0.010, a * 0.76), (rim - 0.012, a * 0.76), (rim - 0.022, a * 0.40), (rim - 0.030, -a * 0.55), (rim * 0.72, -a * 0.80), (rim * 0.36, -a * 0.80)]
        hub = [(rim * 0.36, -a * 0.80), (rim * 0.34, a * 0.35), (rim * 0.26, a * 0.45), (0, a * 0.45)]
        ny, nr = -a * 0.80, rim * 0.52
    out += [lathe(prof, paint, segs, dens=0.9), lathe(hub, "steel_dark", 20, dens=0.8)]
    out.append(ring_of(place(hexbolt("steel_dark", rim * 0.055, 0.018), T(nr, ny, 0)), nuts))
    s = lathe([(rim * 0.10, 0.0015), (0, 0.002)], "slotblack", 12, dens=0.4)
    if front:
        out.append(ring_of(place(s, T(rim * 0.72, a * 0.655, 0), R("z", -32)), 6, 30))
    out.append(lathe([(0.0, -a * 0.5), (rim * 0.8, -a * 0.5), (rim - 0.005, -a * 0.72)], "chassis", segs // 2, dens=0.35))
    out = place(out, AX)
    if dual:
        inner = place([tyre(r, w, rim, segs), lathe([(0.0, -a * 0.5), (rim - 0.005, -a * 0.6)], "chassis", segs // 2, dens=0.35)], AX)
        out = place(out, T(dual / 2, 0, 0)) + place(inner, T(-dual / 2, 0, 0))
    return out


def put_wheels(V, master, spots):
    """spots: {"fl": (x, y, z), ...}; +X ones show the outer face to +X, the others are mirrored."""
    first = True
    for k, p in spots.items():
        m = T(*p) @ (S(1, 1, 1) if p[0] >= 0 else S(-1, 1, 1))
        items = place(master, m) if first else dups(master, m)
        V.add("wheel_" + k, items)
        V.pivot("wheel_" + k, p)
        first = False


# --- Lamps -----------------------------------------------------------------------------

def headlamp(V, p, r=0.09, n=FRONT, rim="chrome", mirror=True, deep=0.03, segs=28, hood=0.0):
    M = fr(p, n)
    bez = [lathe([(r * 1.20, -deep), (r * 1.19, 0.004), (r * 1.10, 0.014 + hood), (r * 1.01, 0.012 + hood), (r * 0.985, -0.004)], rim, segs, dens=1.0),
           lathe([(r * 0.99, 0.0), (r * 0.75, -r * 0.42), (0, -r * 0.55)], "reflector", segs, dens=0.6)]
    V.add("body", mirror_x(place(bez, M)) if mirror else place(bez, M))
    V.lamp("head", place(lathe([(r * 0.99, 0.0), (r * 0.8, 0.010), (r * 0.45, 0.018), (0, 0.021)], "lamp_head", segs - 4), M), p, list(n), mirror)


def round_lamp(V, kind, p, r, n, rim="chrome", mirror=True, h=0.018, segs=18):
    M = fr(p, n)
    b = place(lathe([(r * 1.25, -0.02), (r * 1.22, 0.004), (r * 1.05, 0.009), (r * 0.98, 0.0)], rim, segs, dens=0.8), M)
    V.add("body", mirror_x(b) if mirror else b)
    V.lamp(kind, place(lathe([(r, -0.002), (r * 0.98, h * 0.4), (r * 0.7, h * 0.85), (0, h)], "lamp_" + kind, segs), M), p, list(n), mirror)


def bar_lamp(V, kind, p, w, h, n, d=0.018, rim="chrome", mirror=True, r=0.012, turn=0.0):
    M = fr(p, n) @ R("y", turn)
    b = [place(extrude(rrect(w + 0.018, h + 0.018, r + 0.009, 3), 0.024, rim, axis="y", r=0.004, seg=1, dens=0.8), M, T(0, -0.004, 0))]
    V.add("body", mirror_x(b) if mirror else b)
    lens = extrude(rrect(w, h, r, 3), d + 0.01, "lamp_" + kind, axis="y", r=0.007, seg=2, r_back=0.0)
    V.lamp(kind, place(lens, M, T(0, d / 2 + 0.002, 0)), p, list(n), mirror)


# --- Fittings ------------------------------------------------------------------------------

def plate(M, mat, w=0.33, h=0.165):
    """A number plate: pressed sheet, two bolts."""
    return place([extrude(rrect(w, h, 0.012, 3), 0.003, "alu", axis="y", dens=0.4), place(card(w - 0.004, h - 0.004, mat, 0.002, 0.002), T(0, 0.0022, 0)),
                  spread(lathe([(0.007, 0), (0.006, 0.004), (0, 0.005)], "steel_dark", 8, dens=0.6), [T(q * w * 0.27, 0.002, h * 0.38) for q in (-1, 1)])], M)


def handle(M, w=0.13, mat="chrome"):
    """A pull door handle with its button and keyhole."""
    return place([box(w, 0.012, 0.015, mat, r=0.007, seg=1, at=(0, 0.024, 0)), box(0.014, 0.024, 0.012, mat, r=0.003, seg=1, at=(-w / 2 + 0.012, 0.010, 0)),
                  lathe([(0.013, 0), (0.013, 0.018), (0.009, 0.021), (0, 0.022)], mat, 10, dens=0.8).move(w / 2 + 0.004)], M)


def fender_mirror(p, h=0.13, r=0.05, mat="chrome", back=0.0):
    """Japan's law put mirrors out on the wings. Stands on the wing at p, its glass looking back."""
    x, y, z = p
    head = (x + 0.012, y + h, z - back)
    return [tube([(x, y - 0.01, z), (x, y + h * 0.45, z - back * 0.3), head], 0.006, mat, 6, smooth=0.03, n=2, dens=0.7),
            place(lathe([(0.012, 0), (0.014, 0.006), (0.008, 0.012), (0.006, 0.014)], mat, 10, dens=0.6), T(x, y - 0.004, z)),
            place(lathe([(r * 0.95, -0.006), (r, 0.004), (r * 0.7, 0.028), (0, 0.037)], mat, 14), fr(head, FRONT)),
            place(lathe([(r * 0.95, 0.0), (0, 0.001)], "mirror", 18, dens=0.7), fr((head[0], head[1], head[2] - 0.006), (0.06, 0.06, -1)))]


def arm_mirror(a, head, w=0.12, h=0.20, mat="black_enamel"):
    """A lorry's mirror on its bent arm."""
    return [tube([a, (head[0], a[1] + 0.02, head[2]), head], 0.008, "steel_dark", 6, smooth=0.05, n=2, dens=0.7),
            box(w, h, 0.022, mat, r=0.01, seg=1, cut=9, at=head),
            place(card(w - 0.014, h - 0.014, "mirror"), fr((head[0], head[1], head[2] - 0.0115), BACK))]


def wipers(tub, spots, length=0.30, mat="chrome"):
    """spots: [(u at the pivot, v, lean degrees)]. Arms lie on the glass."""
    out = []
    for u, v, lean in spots:
        a = rad(lean)
        q = [(u + math.sin(a) * length * t, v + math.cos(a) * length * t) for t in np.linspace(0, 1, 5)]
        uu, sg = np.abs([k[0] for k in q]), np.sign([k[0] + 1e-9 for k in q])
        vv = np.array([k[1] for k in q])
        p = tub.fn(uu, vv) + __import__("tv_shell").normals(tub.fn, uu, vv) * np.array([0.012, 0.022, 0.018, 0.012, 0.010])[:, None]
        p[:, 0] *= sg
        out.append(tube([tuple(k) for k in p], 0.0032, mat, 5, dens=0.6))
        c, d = p[-1], p[-1] - p[-3]
        d = d / np.linalg.norm(d)
        out.append(tube([tuple(c - d * length * 0.55 + [0, 0, 0.002]), tuple(c + d * length * 0.18)], 0.0042, "rubber", 5, dens=0.5))
        b = p[0]
        out.append(place(lathe([(0.012, -0.01), (0.011, 0.01), (0, 0.013)], mat, 10, dens=0.6), fr(tuple(b), (0, 0.4, 1))))
    return out


def bench(w, d, mat, back=0.52, lean=14, y=0.0, h=0.17, r=0.05, cover=None, dens=0.6, bw=None):
    """A bench seat, front edge toward +Z, standing on y; the cushion's back edge at z = 0."""
    out = [box(w, h, d, mat, r=r, seg=2, cut=9, at=(0, y + h / 2, d / 2), dens=dens)]
    bw = bw or w
    bk = box(bw, back, 0.13, mat, r=r, seg=2, cut=9, at=(0, back / 2, 0), dens=dens)
    M = T(0, y + h * 0.72, 0.0) @ R("x", -lean)
    out.append(place(bk, M))
    if cover:
        out += place([box(bw * 0.94, back * 0.62, 0.142, cover, r=r, seg=2, cut=9, at=(0, back * 0.70, 0), dens=dens)], M)
    return flat(out)


def steering(V, hub, r=0.20, tilt=28, foot=None, mat="black_plastic", spokes=2, horn="chrome", rim=0.011):
    """A thin-rimmed wheel; `tilt` degrees back from upright-facing. Its own node, so it can turn."""
    a = rad(tilt)
    n = (0, math.sin(a), -math.cos(a))  # toward the driver
    M = fr(hub, n)
    w = [place(tube([(r * math.cos(k * math.tau / 24), 0, r * math.sin(k * math.tau / 24)) for k in range(24)], rim, mat, 5, closed=True, dens=0.8), M),
         place(lathe([(0.045, -0.03), (0.042, -0.004), (0.03, 0.008), (0, 0.011)], mat, 16, dens=0.8), M)]
    for i in range(spokes):
        t = math.pi * 2 * i / spokes + (0 if spokes == 2 else math.pi / 2)
        w.append(place(tube([(0.03 * math.cos(t), -0.012, 0.03 * math.sin(t)), (r * math.cos(t), 0, r * math.sin(t))], 0.0075, mat, 6, dens=0.6), M))
    if horn:
        w.append(place(tube([(r * 0.62 * math.cos(q), -0.004, r * 0.62 * math.sin(q)) for q in np.linspace(math.pi * 1.0, math.pi * 2.0, 9)], 0.004, horn, 5, dens=0.6), M))
    V.add("steering", w)
    V.pivot("steering", hub)
    V.facts["steering_axis"] = [round(q, 4) for q in n]
    foot = foot or (hub[0], hub[1] - 0.45, hub[2] + 0.62)
    V.body(tube([tuple(np.array(hub) - np.array(n) * 0.02), foot], 0.022, "dash_grey", 10, dens=0.5))


def dial(M, sheet_mat, u0, v0, r=0.05):
    """A gauge from the dials sheet."""
    return place([lathe([(r * 1.12, -0.004), (r * 1.10, 0.008), (r * 1.0, 0.010), (r * 0.98, 0.001)], "chrome", 18, dens=0.8),
                  place(card(r * 2, r * 2, sheet_mat, u0, v0, 0.10, 0.10), T(0, 0.001, 0))], M)


def pipe(pts, r, mat, sides=8, smooth=0.05, n=3, **kw):
    return tube(pts, r, mat, sides, smooth=smooth, n=n, dens=kw.pop("dens", 0.7), **kw)


def bumper(tub, y, u0, u1, h=0.11, out=0.05, depth=0.03, mat="chrome", seg=0.09, drop=0.0):
    """A blade bumper that follows the body from u0 to u1, held `out` metres clear."""
    q = np.linspace(u0, u1, max(4, int((u1 - u0) / seg)))
    p, _ = tub.fn(q, np.full(len(q), y)), None
    n = np.column_stack([tub._pn(q, np.full(len(q), y))[:, 0], np.zeros(len(q)), tub._pn(q, np.full(len(q), y))[:, 1]])
    if u0 == 0:
        n[0] = (0, 0, 1)
    if u1 >= tub.L - 1e-6:
        n[-1] = (0, 0, -1)
    p = p.copy()
    p[:, 1] = y + drop * np.linspace(0, 1, len(q)) ** 2
    pr = Open([(-h / 2, 0), (-h / 2, depth * 0.35), (-h * 0.28, depth * 0.9), (0, depth), (h * 0.28, depth * 0.9), (h / 2, depth * 0.35), (h / 2, 0)])
    return rail(p + n * out, n, pr, mat, dens=0.9)


def underside(tub, y, wheels, mat="under", zlim=None):
    """The floor seen from below, with the wheel wells left out. wheels: [(z0, z1, x inner)]."""
    us = np.linspace(0, tub.L, 60)
    e = tub._plan(us, np.full(60, float(y)))
    loop = [(q[0] * 0.985, q[1]) for q in e]
    fn = lambda a, b: np.stack([a, np.full(np.shape(a), float(y)), b], axis=-1)
    holes = [[(xi, z0), (3.0, z0), (3.0, z1), (xi, z1)] for z0, z1, xi in wheels]
    return skin(fn, loop[::-1], mat, holes=holes, seg=0.6, dens=0.3)


def arch_line(tub, zc, yc, r, sill, n=18, flat_top=0.0):
    """A wheel arch as an open (u, v) line, from the rear foot over the top to the front foot."""
    a0 = math.asin(max(-1.0, min(1.0, (yc - sill + 0.012) / r))) if yc > sill else 0.0
    out = []
    for i in range(n + 1):
        t = -a0 + (PI + 2 * a0) * i / n
        z, y = zc - r * math.cos(t), yc + r * math.sin(t) * (1 - flat_top)
        out.append((tub.uz(z, y), y))
    return out


def arch_hole(line):
    return list(line) + [(line[-1][0], line[-1][1] - 0.3), (line[0][0], line[0][1] - 0.3)]


def wheelhouse(tub, line, xin, lip=0.022, paint="paint", mat="under", trim=None):
    """The rolled lip of an arch and the dark well behind it."""
    q = np.array(line)
    p, n = ring3(tub.fn, line, 0.0, 9.0, False)
    a = p - n * lip
    b = a.copy()
    b[:, 0] = xin
    out = [strip(p, a, paint), strip(a, b, mat, dens=0.5)]
    m = len(b)
    out.append(Part(b, [tuple(range(m))], [[(k[2], k[1]) for k in b]], mat, 0.4))
    if trim:
        out.append(rail(p, n, half_round(0.014, 0.006, 3), trim, dens=0.6))
    return out


def rivets(fn, pts, r=0.005, mat="paint"):
    from tv_shell import normals
    q = np.array(pts, float)
    p, n = fn(q[:, 0], q[:, 1]), normals(fn, q[:, 0], q[:, 1])
    return spread(lathe([(r, 0), (r * 0.7, r * 0.55), (0, r * 0.7)], mat, 6, dens=0.6), [fr(a, b, (0, 1, 0.01)) for a, b in zip(p, n)])


def patch(tub, z, y, w, h):
    """The outline of a painted sign on the flank. Cut it out of the body and let `badge` fill it, so no edge shows."""
    uc = tub.uz(z, y)
    c = [(uc - w / 2, y - h / 2), (uc + w / 2, y - h / 2), (uc + w / 2, y + h / 2), (uc - w / 2, y + h / 2)]
    out = []
    for i, n in enumerate((6, max(1, math.ceil(h / 0.11))) * 2):
        a, b = c[i], c[(i + 1) % 4]
        out += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n)]
    return out


def badge(V, tub, sheet, z, y, w, h, su, sv, sides=(1, -1)):
    """The same words on both flanks, part of the panel and reading the right way on each."""
    uc = tub.uz(z, y)
    pts = [(uc + w * (i / 6 - 0.5), y + h * (j / 4 - 0.5)) for i in range(1, 6) for j in range(1, 4)]
    for s in sides:
        def uv(q, s=s):
            a = (q[:, 0] - uc) / w * s + 0.5
            return np.column_stack([a * su, ((q[:, 1] - y) / h + 0.5) * sv])
        p = skin(tub.fn, patch(tub, z, y, w, h), sheet, seg=9.0, uv=uv, pts=pts, clear=0.004)
        V.body(p if s > 0 else p.at(S(-1, 1, 1)))


def sign(tub, sheet, y, w, h, su, sv, lift=0.0012, u0=0.0, v0=0.0, rear=False):
    """Words on the middle of the nose (or tail), as a flat card just proud of it."""
    z = float(tub._plan(tub.L if rear else 0.0, y)[1])
    return place(card(w, h, sheet, u0, v0, su, sv), fr((0, y, z - lift if rear else z + lift), BACK if rear else FRONT))


# --- One-piece bodies ---------------------------------------------------------------------

def bent(loop, us, closed=True):
    """The loop with extra points where its level edges cross the body's columns, so they follow a corner."""
    out = []
    m = len(loop)
    for i in range(m if closed else m - 1):
        a, b = loop[i], loop[(i + 1) % m]
        out.append(a)
        if abs(b[0] - a[0]) > 0.05:
            k = [u for u in us if min(a[0], b[0]) + 0.02 < u < max(a[0], b[0]) - 0.02]
            out += [(u, a[1] + (b[1] - a[1]) * (u - a[0]) / (b[0] - a[0])) for u in (k if b[0] > a[0] else k[::-1])]
    return out if closed else out + [loop[-1]]


def dome_y(x, z, rim, W, y0, crown):
    """Height of an even dome over the outline `rim`: its slope at the edge carries on from the shoulder."""
    x, z = np.broadcast_arrays(np.asarray(x, float), np.asarray(z, float))
    d = seg_dist(np.column_stack([np.abs(x).ravel(), z.ravel()]), rim[:-1], rim[1:]).reshape(x.shape)
    return y0 + crown * (1 - (1 - np.minimum(1.0, d / W)) ** 2.4)


def shellbox(V, tub, sill, rows, holes=(), grooves=(), crown=(), du=0.2, bend=11, mat="paint", roof="roof_paint", inner="headlining",
             sides=None, seg=0.14, nr=4, inner_from=None, roof_step=(0.25, 0.5), w=0.008, depth=0.012, lattice_du=None, turn_half=False):
    """Skin, roof and lining of a body that is one tub from sill to roof. sides: None = mirrored;
    or a pair of hole lists (+X side, -X side). turn_half: the -X half is the +X half turned round (a tram)."""
    us = tub.columns(du, bend)
    rings = [[(u, float(tub.vfil(u)) + (float(tub.vtop(u)) - float(tub.vfil(u))) * i / nr) for u in us] for i in range(nr)]
    tight = [u for a, u, b in zip(us, us[1:], us[2:]) if b - a < 0.7 * 2 * du]

    def bands(hs):
        """The creases and other heights as fixed edges along the body, broken at the holes."""
        out = []
        for y in rows:
            uu = np.unique(np.concatenate([us, np.linspace(0, tub.L, int(tub.L / 0.06))]))
            q = np.column_stack([uu, np.full(len(uu), y)])
            ok = np.ones(len(uu), bool)
            for h in hs:
                ok &= ~inside(q, h)
                ok &= seg_dist(q, h, list(h[1:]) + [h[0]]) > 0.025
            keep = set(np.round(us, 6))
            run = []
            for u, o in zip(list(uu) + [None], list(ok) + [False]):
                if o:
                    run.append(u)
                elif run:
                    if run[-1] - run[0] > 0.1:
                        out.append([(a, y) for a in run if a in (run[0], run[-1]) or round(a, 6) in keep])
                    run = []
        return out

    def ribs(hs, lo):
        """The columns round the corners as fixed edges, broken where they would cross a hole."""
        out = []
        for u in tight:
            v = np.linspace(lo + 0.03, float(tub.vfil(u)) - 0.01, 60)
            q = np.column_stack([np.full(60, u), v])
            ok = np.ones(60, bool)
            for h in hs:
                ok &= ~inside(q, h)
                ok &= seg_dist(q, h, list(h[1:]) + [h[0]]) > 0.03
            k = 0
            while k < 60:
                if not ok[k]:
                    k += 1
                    continue
                m = k
                while m + 1 < 60 and ok[m + 1]:
                    m += 1
                if v[m] - v[k] > 0.08:
                    mid = [y for y in rows if v[k] + 0.03 < y < v[m] - 0.03]
                    out.append([(u, v[k])] + [(u, y) for y in mid] + [(u, v[m])])
                k = m + 1
        return out

    def half(hs, gs):
        hs = [bent(h, us) for h in hs]
        out = [skin(tub.fn, tub.shell_loop(sill, us), mat, holes=hs, grooves=gs, pts=tub.lattice(us, rows, 0), w=w, depth=depth, seg=seg, clear=0.022, lines=rings + bands(hs) + ribs(hs, sill))]
        if inner:
            lo = sill if inner_from is None else inner_from
            out.append(skin(tub.fn, tub.shell_loop(lo, us, vmax=float(tub.vtop(us).min()) - 0.012), inner, holes=hs, off=-0.035, flip=True, seg=seg * 1.6, pts=tub.lattice(us[::3], [], 2), dens=0.4))
        return out
    if isinstance(crown, (int, float)):  # an even dome that high, leaving the shoulder at its own slope
        e = tub.fn(us, tub.vtop(us))
        y0 = float(e[:, 1].mean())
        rim = [(q[0], q[2]) for q in e]
        W = e[:, 0].max()
        cap = Cap(tub, us, ring=0)
        cap.y = lambda x, z: dome_y(x, z, rim, W, y0, crown)
    else:
        cap = Cap(tub, us, extra=crown, ring=0.08)
    lp = cap.loop()
    z0, z1, W = -lp[0][1], -lp[-1][1], max(q[0] for q in lp)
    near = [k for k in (0.06, 0.16, 0.32, 0.55, 0.85) if k < (z0 - z1) * 0.4]
    m0, m1 = z0 - near[-1], z1 + near[-1]
    n = max(1, round((m0 - m1) / max(roof_step[1], 0.2)))
    zz = [z0 - k for k in near] + [m0 + (m1 - m0) * i / n for i in range(1, n)] + [z1 + k for k in near[::-1]]
    lp = lp + [(0.0, -z) for z in zz[::-1]]
    g = [(x * W, -z) for x in (0.25, 0.5, 0.75, 0.9) for z in zz]
    top = [skin(cap.fn, lp, roof, pts=g, seg=seg)]
    if inner:
        top.append(skin(cap.fn, lp, inner, pts=g, off=-0.045, flip=True, seg=seg, dens=0.4))
    if turn_half:
        a = half(holes, grooves) + top
        V.body(a, dups(a, R("y", 180)))
    elif sides is None:
        V.both(half(holes, grooves), top)
    else:
        V.body(half(sides[0], grooves), place(half(sides[1], grooves), S(-1, 1, 1)))
        V.both(top)
    return cap, us


def loft(stations, mat, n=16, flip=False, caps=True, dens=1.0, power=2.6):
    """A closed tube through superellipses: [(z, x, y, half-width, half-height[, power])], front to back or back to front."""
    st = sorted(stations, key=lambda q: q[0])
    rows = []
    for s in st:
        z, cx, cy, a, b = s[:5]
        p = 2.0 / (s[5] if len(s) > 5 else power)
        t = np.arange(n) * math.tau / n
        c, k = np.cos(t), np.sin(t)
        rows.append(np.column_stack([cx + a * np.sign(c) * np.abs(c) ** p, cy + b * np.sign(k) * np.abs(k) ** p, np.full(n, z)]))
    from tv_geo import grid, outward
    m = len(rows)
    q = grid(lambda u, v: rows[int(round(v * (m - 1)))][int(round(u * n)) % n], n, m - 1, mat, wrap_u=True, dens=dens)
    f, uv = list(q.f), list(q.uv)
    if caps:
        v = q.v
        for k, row in enumerate((rows[0], rows[-1])):
            idx = [int(np.argmin(np.linalg.norm(v - r, axis=1))) for r in row]
            if len(set(idx)) >= 3:
                idx = idx if k else idx[::-1]
                f.append(tuple(idx))
                uv.append([(ISLE * (k + 1) + v[i][0], v[i][1]) for i in idx])
    f, uv = outward(q.v, f, uv)
    return Part(q.v, f, uv, mat, dens)


# --- Lorry bodies --------------------------------------------------------------------------

def gate(L, h, mat="paint", ribs=5, t=0.03):
    """A pressed-steel drop side, L long, standing on y = 0, outer face to +Z."""
    out = [box(L, h, t, mat, r=0.003, seg=1, at=(0, h / 2, 0)),
           box(L, 0.045, t + 0.022, mat, r=0.008, seg=1, at=(0, h - 0.022, 0)), box(L, 0.045, t + 0.022, mat, r=0.008, seg=1, at=(0, 0.022, 0))]
    rib = box(0.055, h - 0.08, 0.02, mat, r=0.008, seg=1)
    out += spread(rib, [T(-L / 2 + 0.03 + (L - 0.06) * i / (ribs - 1), h / 2, t / 2 + 0.008) for i in range(ribs)])
    return out


def latch():
    """A gate's drop pin and handle, facing +Z."""
    return [box(0.05, 0.13, 0.02, "steel_dark", r=0.007, seg=1), tube([(0, 0.02, 0.012), (0.012, 0.02, 0.04), (0.012, -0.10, 0.045)], 0.008, "steel_dark", 5, dens=0.5)]


def lorry_bed(V, z0, z1, half, y, h, mat="paint", ribs=6, head=0.0, cross=6, split=1):
    """A timber floor inside steel drop sides; z0 the front end. y: top of the floor."""
    L, zm = z0 - z1, (z0 + z1) / 2
    V.body(box(2 * half - 0.02, 0.035, L - 0.02, "bed_boards", r=0.003, seg=1, at=(0, y - 0.018, zm), dens=0.8))
    V.both(box(0.05, 0.10, L, "chassis", r=0.008, seg=1, at=(half - 0.03, y - 0.085, zm), dens=0.5))
    c = box(2 * half - 0.06, 0.07, 0.06, "chassis", r=0.003, seg=1, dens=0.4)
    V.body(spread(c, [T(0, y - 0.07, z0 - 0.1 - (L - 0.2) * i / (cross - 1)) for i in range(cross)]))
    k = L / split
    side = gate(k - 0.02, h, mat, ribs)
    sides = spread(side, [T(half, y - 0.02, z0 - k * (i + 0.5)) @ R("y", 90) for i in range(split)])
    V.both(sides)
    end = gate(2 * half - 0.06, h, mat, ribs - 1)
    V.body(place(end, T(0, y - 0.02, z1), R("y", 180)))
    V.body(place(gate(2 * half - 0.06, h + head, mat, ribs - 1), T(0, y - 0.02, z0)))
    lt = latch()
    V.both(spread(lt, [T(half + 0.03, y + h * 0.72, z) @ R("y", 90) for z in (z1 + 0.05, *([zm] if split > 1 else []), z0 - 0.05)]))
    # hinges and rope hooks under the edge
    hk = tube([(0, 0, 0), (0.05, -0.02, 0), (0.045, -0.07, 0)], 0.007, "steel_dark", 5, dens=0.4)
    n = max(3, int(L / 0.75))
    V.both(spread(hk, [T(half, y - 0.10, z0 - L * (i + 0.5) / n) for i in range(n)]))


def ladder_frame(V, z0, z1, half, y, h=0.16, cross=4):
    L, zm = z0 - z1, (z0 + z1) / 2
    V.both(box(0.07, h, L, "chassis", r=0.008, seg=1, at=(half, y, zm), dens=0.5))
    V.body(spread(box(2 * half, h * 0.6, 0.07, "chassis", r=0.003, seg=1, dens=0.3), [T(0, y, z0 - 0.2 - (L - 0.4) * i / (cross - 1)) for i in range(cross)]))


def leaf_axle(V, z, y, half, track, frame_y, L=1.1, drive=True, dual=False):
    """An axle on leaf springs."""
    V.body(tube([(-track, y, z), (track, y, z)], 0.045 if drive else 0.035, "chassis", 8, dens=0.4))
    if drive:
        V.body(place(loft([(-0.17, 0, 0, 0.05, 0.05), (-0.13, 0, 0, 0.13, 0.13), (0, 0, 0, 0.17, 0.17), (0.12, 0, 0, 0.12, 0.12), (0.20, 0, 0, 0.05, 0.05)], "chassis", 12, dens=0.4), T(0, y, z)))
        V.body(tube([(0, y, z + 0.18), (0, frame_y, z + 1.9)], 0.035, "chassis", 8, dens=0.3))
    for i in range(4):
        q = L / 2 * (1 - i * 0.22)
        V.both(sweep([(half, y + 0.07 + i * -0.014 + 0.09 * (t / (L / 2)) ** 2, z + t) for t in np.linspace(-q, q, 5)], [(-0.03, -0.006), (0.03, -0.006), (0.03, 0.006), (-0.03, 0.006)], "steel_dark", dens=0.4))
    V.both(tube([(half, y + 0.02, z), (half, frame_y, z)], 0.02, "chassis", 6, dens=0.3))


def mudguard(r, w, a0, a1, mat="black_enamel", n=8):
    """A curved guard over a wheel, centred on the axle at the origin, w wide along x."""
    q = [(0, r * math.sin(rad(a0 + (a1 - a0) * i / n)), -r * math.cos(rad(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
    a = np.array(q) + [-w / 2, 0, 0]
    b = np.array(q) + [w / 2, 0, 0]
    return [strip(a, b, mat, dens=0.6), strip(a * [1, 0.99, 0.99], b * [1, 0.99, 0.99], mat, dens=0.4, flip=True)]


def crate(w=0.62, h=0.17, d=0.40):
    """A wooden fish box: boards with gaps, open slats on the lid."""
    out = [box(w - 0.02, h - 0.02, d - 0.02, "slotblack", r=0.001, seg=1, at=(0, h / 2, 0), dens=0.2)]
    for y in (h * 0.26, h * 0.74):
        out += [box(w, h * 0.42, d, "crate_wood", r=0.001, seg=1, at=(0, y, 0))]
    lid_ = box(w, 0.012, d * 0.28, "crate_wood", r=0.001, seg=1)
    return flat(out + spread(lid_, [T(0, h + 0.005, z) for z in (-d * 0.35, 0, d * 0.35)]))


# --- Flat walls: cabins and saloons ----------------------------------------------------------

class Flat:
    """An upright plane from a to b (plan points x, z). Walk front to back along the vehicle's
    left side (or from the middle outward across its front) and the outer face is the one outside."""

    def __init__(self, a, b):
        self.a = np.array([a[0], 0.0, a[1]])
        d = np.array([b[0] - a[0], 0.0, b[1] - a[1]])
        self.L = float(np.linalg.norm(d))
        self.d = d / self.L

    def fn(self, u, v):
        u, v = np.broadcast_arrays(np.asarray(u, float), np.asarray(v, float))
        return self.a + self.d * u[..., None] + np.array([0, 1.0, 0]) * v[..., None]

    def columns(self, du=0.2, bend=12):
        return np.array([])


def wall(V, a, b, y0, y1, windows, out, inner, t=0.04, r=0.05, trim="chrome", tw=0.03, th=0.014, door=None, mirror=True, sink=0.02):
    """A wall with glazed windows [(u0, v0, u1, v1)] and maybe an open doorway, on both sides of the vehicle."""
    F = Flat(a, b)
    ws = [rounded([(p[0], p[1]), (p[2], p[1]), (p[2], p[3]), (p[0], p[3])], r, 2) for p in windows]
    loop = [(0, y0), (F.L, y0), (F.L, y1), (0, y1)]
    holes = list(ws)
    if door:
        d = [(door[0], door[1]), (min(door[2], F.L), door[1]), (min(door[2], F.L), door[3]), (door[0], door[3])]
        if door[2] >= F.L:  # the doorway runs to the end of the wall
            loop = [(0, y0), (d[0][0], y0), (d[0][0], d[3][1]), (F.L, d[3][1]), (F.L, y1), (0, y1)]
        elif door[1] <= y0 + 0.06:
            loop = [(0, y0), (d[0][0], y0), d[3], d[2], (d[1][0], y0), (F.L, y0), (F.L, y1), (0, y1)]
        else:
            holes.append(d)
    q = [skin(F.fn, loop, out, holes=holes, seg=1.0), skin(F.fn, loop, inner, holes=holes, seg=1.0, off=-t, flip=True, dens=0.6)]
    if mirror:
        V.both(q)
    else:
        V.body(q)
    for w in ws:
        V.window(F, w, trim=trim, tw=tw, th=th, depth=t, mirror=mirror, seg=0.9, frame=out, sink=sink)
    return F


def camber_roof(V, w, z0, z1, y, c, mat, under, rim=None, t=0.03, n=6):
    """A cambered roof 2w wide from z0 (front) to z1."""
    f = lambda k: (lambda u, v: ((2 * u - 1) * w, y + k + c * (1 - (2 * u - 1) ** 2), z0 + (z1 - z0) * v))
    top, bot = grid_(f(t), 2 * n, 2, mat), grid_(f(0), 2 * n, 2, under, flip=True, dens=0.6)
    V.body(top, bot)
    m = rim or mat
    e = Open([(-t * 0.8, 0), (-t * 0.8, 0.016), (t * 0.4, 0.016), (t * 0.4, 0)])
    pf = [f(t / 2)(i / (2 * n), 0) for i in range(2 * n + 1)]
    pb = [f(t / 2)(1 - i / (2 * n), 1) for i in range(2 * n + 1)]
    ends = [(np.array(pf), (0, 0, 1.0)), (np.array(pb), (0, 0, -1.0)), (np.array([(w, y + t / 2, z0), (w, y + t / 2, z1)]), (1.0, 0, 0)), (np.array([(-w, y + t / 2, z1), (-w, y + t / 2, z0)]), (-1.0, 0, 0))]
    for p, nn in ends:
        V.body(rail(p, np.tile(np.array(nn), (len(p), 1)), e, m, dens=0.6))
