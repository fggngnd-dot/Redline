"""Builds the landmarks of Tokyo, September 1964, for Loaded Deck.

    blender -b --factory-startup -P make_tokyo_landmarks.py -- <repo>/loaded_deck/assets/models
    ... --only tower,tsukiji_temple     build just these (for looking; writes no model)
    ... --preview <folder>              also render each landmark, near and far
    ... --backfaces                     previews show wrong-way-round faces in magenta
    ... --notextures                    keep the painted surfaces that are already there

Writes tokyo_landmarks.gltf + .bin, landmark_textures/*.jpg and tokyo_landmarks.json
(footprints, places on the map, pivots, sign places). See docs/LANDMARKS.md.

Everything is modelled here by hand, in code, from measured sizes; no scans, no
downloaded models or pictures, and no real brand or emblem on anything.
Axes while building: metres, +x right, +y up, +z the front.
"""
import json
import math
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import landmark_kit as K
from landmark_kit import TAU, Kit, Wall, add, material, math, mix, mul, norm, sub, table

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0])  # Blender takes relative paths its own way
ONLY = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
PREVIEW = argv[argv.index("--preview") + 1] if "--preview" in argv else None

# --- Materials (texture, sRGB tint, roughness, metalness, glow) -----------------
for a in [
    ("tower_orange", "steel", (.93, .30, .13)), ("tower_white", "steel", (.96, .95, .92)), ("steel_grey", "steel", (.60, .65, .64)),
    ("steel_cream", "steel", (.90, .87, .74)), ("steel_dark", None, (.13, .14, .15), .5, .6),
    ("granite", "ashlar", (.93, .90, .84)), ("granite_grey", "ashlar", (.86, .87, .85)), ("temple_stone", "stone", (.86, .77, .64)),
    ("trim_temple", "plaster", (.80, .72, .60)), ("trim_granite", "plaster", (.90, .87, .81)),
    ("cream_tile", "tile", (.97, .93, .83)), ("plaster_white", "plaster", (.98, .97, .94)), ("plaster_grey", "plaster", (.74, .75, .74)),
    ("concrete", "concrete", (.95, .95, .93)), ("brick", "brick", (1, 1, 1)), ("kawara", "kawara", (1, 1, 1)), ("copper", "copper", (1, 1, 1)),
    ("asphalt", "asphalt", (1, 1, 1)), ("ballast", "ballast", (1, 1, 1)), ("paving", "paving", (.95, .95, .95)),
    ("kawara_ridge", None, (.27, .28, .30), .55), ("bronze", None, (.24, .19, .13), .45, .7), ("frame_dark", None, (.15, .15, .15), .5, .3),
    ("frame_white", None, (.86, .85, .80), .6), ("aluminium", None, (.72, .73, .74), .35, .9), ("gold", None, (.83, .62, .26), .3, .9),
    ("lacquer_red", None, (.56, .10, .07), .35), ("lacquer_black", None, (.07, .06, .06), .3), ("wood", None, (.30, .19, .11), .7), ("wood_pale", None, (.62, .47, .31), .7),
    ("cloth_purple", None, (.26, .11, .33), .95), ("cloth_navy", None, (.09, .12, .28), .95), ("cloth_white", None, (.93, .92, .88), .95), ("line_white", None, (.86, .86, .82), .8),
    ("rail", None, (.40, .36, .33), .35, .9), ("rubber", None, (.08, .08, .08), .9), ("carpet", None, (.45, .12, .12), .95), ("floor_pale", None, (.78, .75, .68), .5),
    ("sign_blank", None, (.80, .78, .70), .5), ("glass_dark", None, (.10, .14, .17), .08, .0), ("glass_clear", None, (.50, .66, .68), .04, .0),
    ("lit_warm", None, (1.0, .74, .42), .5, 0, 3.0), ("lit_cool", None, (.86, .95, 1.0), .5, 0, 2.6), ("lit_dim", None, (.80, .50, .26), .5, 0, 1.2),
    ("lit_shop", None, (1.0, .87, .66), .5, 0, 5.0), ("lit_dial", None, (1.0, .97, .86), .5, 0, 5.0), ("lit_lamp", None, (.90, 1.0, .95), .5, 0, 14.0),
    ("lit_bulb", None, (1.0, .84, .55), .5, 0, 14.0), ("lit_red", None, (1.0, .10, .05), .5, 0, 14.0), ("lit_lantern", None, (1.0, .30, .14), .5, 0, 3.5), ("lit_paper", None, (1.0, .86, .62), .5, 0, 3.0),
]:
    material(*a)

INFO = {}


def arc(cx, cz, rx, rz, a0, a1, n):
    """Points left to right round a curve; angles in degrees from straight ahead (+z) toward +x."""
    return [(cx + rx * math.sin(math.radians(a0 + (a1 - a0) * i / n)), cz + rz * math.cos(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def rect_path(x0, z0, x1, z1):
    """A box's walls, starting at the front left: front, right, back, left."""
    return [(x0, z1), (x1, z1), (x1, z0), (x0, z0)]


def railing(m, wall, u0, u1, v, h, mat, step=1.5, w=0.0, bars=2, t=.05):
    n = max(1, round((u1 - u0) / step))
    for i in range(n + 1):
        u = u0 + (u1 - u0) * i / n
        m.beam(wall.P(u, v, w), wall.P(u, v + h, w), t, t, mat)
    for b in range(bars):
        y = v + h * (b + 1) / bars
        c = wall.cuts(u0, u1)
        for a, d in zip(c, c[1:]):
            m.beam(wall.P(a, y, w), wall.P(d, y, w), t, t, mat)


def blob(m, c, r, mat, n=10, rings=6):
    """An ellipsoid."""
    prof = [(math.sin(math.pi * i / rings), -math.cos(math.pi * i / rings)) for i in range(rings + 1)]
    P = lambda a, b, y: (c[0] + r[0] * a * math.sin(TAU * b / n), c[1] + r[1] * y, c[2] + r[2] * a * math.cos(TAU * b / n))
    for (a0, y0), (a1, y1) in zip(prof, prof[1:]):
        for k in range(n):
            q = [P(a0, k, y0), P(a0, k + 1, y0), P(a1, k + 1, y1), P(a1, k, y1)]
            if a0 < 1e-6:
                q = [q[0], q[2], q[3]]
            elif a1 < 1e-6:
                q = q[:3]
            m.face(q, mat)


# =============================================================================
# The tower: 333 m, as it stood in 1964 (one deck; the upper one came in 1967).
# =============================================================================
def tower(far):
    k = Kit("tower", far)
    m = k.main
    # Half the spacing of the legs' outer columns by height: 88 m apart on the ground, then
    # read off a 1964 skyline photo and a postcard of about 1965.
    S = table([(0, 44), (4, 41.8), (8, 39.4), (12, 37.0), (17, 33.6), (27, 27.4), (37, 22.4), (43, 20.0), (50, 17.4), (58, 14.9), (72, 12.2), (84, 10.9), (95, 9.9), (105, 9.2), (114, 8.7),
               (130, 8.0), (160, 6.6), (192, 5.4), (223, 4.2), (250, 3.1)])
    # The inside edge of each leg, which bends over into the arch.
    C = table([(0, 37.2), (4, 34.6), (8, 31.4), (12, 27.4), (17, 21.2), (21, 14.6), (24, 8.6), (26, 0)])
    DECK0, DECK1, LATTICE = 118.5, 130.0, 250.0
    BAND = (333.0 - DECK1) / 11  # eleven equal bands above the deck, orange first and last
    paint = lambda y: "tower_orange" if y < DECK1 or int((y - DECK1) / BAND) % 2 == 0 else "tower_white"

    def side(i, a, y, inset=0.0):
        """A point on face i: a across it (-1..1 of half-width S), y up."""
        s = S(y)
        x, z = a, s - inset
        return [(x, y, z), (z, y, -x), (-x, y, -z), (-z, y, x)][i]

    def bar(p, q, w, h=None, up=(0, 1, 0)):
        m.beam(p, q, w, h or w, paint((p[1] + q[1]) / 2), up)

    # Feet: battered concrete blocks.
    for sx in (-1, 1):
        for sz in (-1, 1):
            c = (sx * 42.6, 0, sz * 42.6)
            m.lathe((c[0], -1.0, c[2]), [(4.6, 0), (4.4, 1.8), (3.0, 5.0), (0, 5.0)], 4 if far else 12, "concrete", math.pi / 4, TAU + math.pi / 4)

    levels = [2.5, 6, 9.5, 13, 17, 21.5, 27]
    for i in range(4):
        # Outer columns (one per face corner) from the feet to the deck.
        ys = levels + [35, 43, 50.5, 58, 65, 72, 78, 84, 89.5, 95, 100, 105, 110, 114, 118.5]
        if far:
            ys = [2.5, 9.5, 17, 27, 43, 58, 84, 118.5]
        for a, b in zip(ys, ys[1:]):
            w = 1.7 - .7 * a / 120
            bar(side(i, S(a), a), side(i, S(b), b), w, up=(1, 0, 1))
        # Legs: the inner edge, laced to the column, in both planes of each face.
        ls = levels[::2] if far else levels
        for sg in (-1, 1):
            for a, b in zip(ls, ls[1:]):
                bar(side(i, sg * C(a), a), side(i, sg * C(min(b, 26)), b if b < 26 else 26), .95 if not far else 1.2)
                if a <= 17:
                    bar(side(i, sg * C(a), a), side(i, sg * S(a), a), .5)
                bar(side(i, sg * S(a), a), side(i, sg * C(min(b, 26)), min(b, 26)), .5)
                if not far and a <= 13:
                    mid = (a + b) / 2
                    bar(side(i, sg * (S(mid) + C(mid)) / 2, mid), side(i, sg * C(a), a), .32)
        if not far:
            # The arch's own web: posts and slopes up to the level at 27 m.
            xs = [21.2, 17.8, 14.6, 11.4, 8.6, 5.6, 2.8, 0]
            Y = table(sorted([(C(y), y) for y in (17, 21, 24, 26)]))
            for sg in (-1, 1):
                for a, b in zip(xs, xs[1:]):
                    bar(side(i, sg * b, Y(b)), side(i, sg * b, 27), .3)
                    bar(side(i, sg * a, Y(a)), side(i, sg * b, 27), .3)
        # Across each face.
        cross = [27, 43, 58, 72, 84, 95, 105, 114]
        for a in cross:
            bar(side(i, -S(a), a), side(i, S(a), a), .85 if a < 60 else .6)
            if not far:
                bar(side(i, -S(a), a, 1.4), side(i, S(a), a, 1.4), .35)
                n = max(4, int(S(a) / 2))
                for j in range(n):  # lacing between the pair
                    x0, x1 = -S(a) + 2 * S(a) * j / n, -S(a) + 2 * S(a) * (j + 1) / n
                    bar(side(i, x0, a), side(i, x1, a, 1.4), .2)
        for a, b in zip(cross, cross[1:]):
            s0, s1 = S(a), S(b)
            w = .62 if a < 60 else .45
            if a < 58:  # two wide bays with a star in each half
                bar(side(i, 0, a), side(i, 0, b), w)
                for sg in (-1, 1):
                    h0, h1 = sg * s0 / 2, sg * s1 / 2
                    y = (a + b) / 2
                    sm = S(y)
                    bar(side(i, 0, a), side(i, sg * s1, b), w)
                    bar(side(i, sg * s0, a), side(i, 0, b), w)
                    if not far:
                        bar(side(i, h0, a), side(i, h1, b), .34)
                        bar(side(i, 0, y), side(i, sg * sm, y), .34)
                        bar(side(i, h0, a), side(i, sg * sm, y), .3)
                        bar(side(i, h1, b), side(i, sg * sm, y), .3)
            else:
                bar(side(i, -s0, a), side(i, 0, b), w)
                bar(side(i, s0, a), side(i, 0, b), w)
                if not far:
                    y = (a + b) / 2
                    bar(side(i, 0, a), side(i, 0, b), .34)
                    bar(side(i, -S(y), y), side(i, S(y), y), .28)
                    for sg in (-1, 1):
                        bar(side(i, sg * s0 * .5, a), side(i, sg * s1 * .5, b), .3)
        if not far:
            for a in cross[1:]:  # level bracing, corner to corner of the next face
                bar(side(i, 0, a), side((i + 1) % 4, 0, a), .3)
    if not far:  # each leg's hidden inner corner makes it a true box
        for sx in (-1, 1):
            for sz in (-1, 1):
                for a, b in zip(levels[:5], levels[1:5]):
                    p, q = (sx * C(a), a, sz * C(a)), (sx * C(b), b, sz * C(b))
                    bar(p, q, .8)
                    for u, v in (((sx * C(a), a, sz * S(a)), (sx * C(b), b, sz * S(b))), ((sx * S(a), a, sz * C(a)), (sx * S(b), b, sz * C(b)))):
                        bar(p, u, .32)
                        bar(p, v, .28)

    # The lift shaft from the building's roof to the deck.
    SH = 4.3
    for sx in (-1, 1):
        for sz in (-1, 1):
            m.beam((sx * SH, 17, sz * SH), (sx * SH, DECK0, sz * SH), .5, .5, "tower_orange")
    if far:
        q, n = [(-SH, SH), (SH, SH), (SH, -SH), (-SH, -SH)], 9
        for j in range(n):
            y0, y1 = 17 + (DECK0 - 17) * j / n, 17 + (DECK0 - 17) * (j + 1) / n
            for (ax, az), (bx, bz) in zip(q, q[1:] + q[:1]):
                m.beam((ax, y1, az), (bx, y1, bz), .5, .5, "tower_orange")
                m.beam((ax, y0, az), (bx, y1, bz), .45, .45, "tower_orange")
        m.box((-1.5, 17, -1.5), (1.5, DECK0, 1.5), "steel_grey", "td")
    else:
        n = 26
        for j in range(n):
            y0, y1 = 17 + (DECK0 - 17) * j / n, 17 + (DECK0 - 17) * (j + 1) / n
            q = [(-SH, SH), (SH, SH), (SH, -SH), (-SH, -SH)]
            for (ax, az), (bx, bz) in zip(q, q[1:] + q[:1]):
                m.beam((ax, y1, az), (bx, y1, bz), .28, .28, "tower_orange")
                m.beam((ax, y0, az), (bx, y1, bz), .2, .2, "tower_orange")
            for sx in (-1, 1):  # stairs going round the shaft
                m.beam((sx * (SH + .9), y0, -3.4), (sx * (SH + .9), (y0 + y1) / 2, 3.4), 1.0, .16, "steel_grey")
                m.beam((sx * (SH + .9), (y0 + y1) / 2, 3.4), (sx * (SH + .9), y1, -3.4), 1.0, .16, "steel_grey")
        for x in (-2.3, 0, 2.3):  # three lift cars' guides, and the cars
            for z in (-1.9, 1.9):
                m.beam((x - .95, 17, z), (x - .95, DECK0, z), .14, .14, "steel_grey")
                m.beam((x + .95, 17, z), (x + .95, DECK0, z), .14, .14, "steel_grey")
        for x, y in ((-2.3, 38), (0, 96), (2.3, 71)):
            m.box((x - .85, y, -1.6), (x + .85, y + 2.5, 1.6), "tower_white")
            k.lit.box((x - .7, y + 1.0, -1.63), (x + .7, y + 2.1, 1.63), "lit_warm", "lrtd")
        m.tube([(3.4, 17, 3.4), (3.4, DECK0, 3.4)], .35, "tower_white", 10)  # the pale riser in every old picture

    # The deck: two glazed floors in a square with its corners cut off, leaning out a little.
    def oct_(h, c):
        return [(-h + c, h), (h - c, h), (h, h - c), (h, -h + c), (h - c, -h), (-h + c, -h), (-h, -h + c), (-h, h - c)]
    H = 14.65
    lo, hi = Wall(oct_(13.4, 4.4), True), Wall(oct_(H, 4.8), True)

    def belt(v0, v1, mat, part=m, out=0.0):
        """A band of the leaning wall."""
        f = lambda v: (v - DECK0) / (DECK1 - DECK0)
        for i in range(8):
            a, b = lo.p[i], lo.p[i + 1]
            c, d = hi.p[i], hi.p[i + 1]
            na = lo.n[i]
            nb = lo.n[i + 1]
            P = lambda p, q, n, v: (p[0] + (q[0] - p[0]) * f(v) + n[0] * out, v, p[1] + (q[1] - p[1]) * f(v) + n[1] * out)
            part.face([P(a, c, na, v0), P(b, d, nb, v0), P(b, d, nb, v1), P(a, c, na, v1)], mat)
    belt(118.5, 120.2, "tower_orange")
    belt(120.2, 122.4, "lit_warm", k.lit)
    belt(122.4, 124.9, "tower_orange")
    belt(124.9, 127.4, "lit_warm", k.lit)
    belt(127.4, 130.0, "tower_orange")
    m.flat([(x, z) for x, z in lo.p[:8]], DECK0, "steel_grey", False)
    m.flat([(x, z) for x, z in hi.p[:8]], DECK1, "plaster_white")
    if not far:
        for v0, v1 in ((120.2, 122.4), (124.9, 127.4)):
            for w0, vv0, vv1 in ((.16, v0 - .15, v0), (.16, v1, v1 + .15), (.1, (v0 + v1) / 2 - .05, (v0 + v1) / 2 + .05)):
                belt(vv0, vv1, "tower_orange", m, w0)
            f = lambda v: (v - DECK0) / (DECK1 - DECK0)
            for i in range(8):
                L = math.dist(hi.p[i], hi.p[i + 1])
                n = max(3, round(L / 1.25))
                for j in range(n + 1):
                    p = [tuple(l + (h - l) * f(v) for l, h in zip(mix(lo.p[i], lo.p[i + 1], j / n), mix(hi.p[i], hi.p[i + 1], j / n))) for v in (v0, v1)]
                    m.beam((p[0][0], v0, p[0][1]), (p[1][0], v1, p[1][1]), .13, .2, "tower_orange", (hi.n[i][0], 0, hi.n[i][1]))
        for v in (119.2, 123.2, 124.0, 128.4, 129.4):  # the ribs of its cladding
            belt(v, v + .12, "tower_orange", m, .07)
        railing(m, hi, 0, hi.length, DECK1, 1.2, "tower_white", 1.8, -.4, 3)
        for i in range(8):  # brackets under it
            for t in (.12, .37, .63, .88):
                p = mix(lo.p[i], lo.p[i + 1], t)
                s = 8.6 / max(abs(p[0]), abs(p[1]))
                m.beam((p[0] * s, 113.6, p[1] * s), (p[0] * .97, DECK0, p[1] * .97), .3, .45, "tower_orange")
        m.box((-5, DECK1, -5), (5, DECK1 + 3.4, 5), "tower_white", "d")
        m.box((-6.5, DECK1, 5.2), (-2, DECK1 + 2.2, 7.4), "steel_grey", "d")
    else:
        m.box((-5, DECK1, -5), (5, DECK1 + 3.4, 5), "tower_white", "d")

    # Above it: thirteen bays, two to a band of paint.
    n = 13
    ys = [DECK1 + (LATTICE - DECK1) * j / n for j in range(n + 1)]
    for j, (a, b) in enumerate(zip(ys, ys[1:])):
        for i in range(4):
            s0, s1 = S(a), S(b)
            w = .75 - .3 * j / n
            bar(side(i, s0, a), side(i, s1, b), w, up=(1, 0, 1))
            bar(side(i, -s1, b), side(i, s1, b), .42 if not far else .5)
            bar(side(i, -s0, a), side(i, s1, b), .3 if not far else .4)
            bar(side(i, s0, a), side(i, -s1, b), .3 if not far else .4)
            if not far:
                y = (a + b) / 2
                bar(side(i, -S(y), y), side(i, S(y), y), .22)
                bar(side(i, 0, b), side((i + 1) % 4, 0, b), .2)
        if not far:  # the ladder shaft up the middle
            for sx, sz in ((-1, 1), (1, 1), (1, -1), (-1, -1)):
                m.beam((sx * .9, a, sz * .9), (sx * .9, b, sz * .9), .16, .16, paint((a + b) / 2))
            for t in range(4):
                y = a + (b - a) * (t + .5) / 4
                for p, q in (((-.9, .9), (.9, .9)), ((.9, .9), (.9, -.9)), ((.9, -.9), (-.9, -.9)), ((-.9, -.9), (-.9, .9))):
                    m.beam((p[0], y, p[1]), (q[0], y, q[1]), .1, .1, paint(y))
    if not far:  # relay dishes on corner platforms, as the old pictures show
        for y in (143.0, 149.5, 158.6):
            for i in range(4):
                p = side(i, S(y), y)
                d = norm((p[0], 0, p[2]))
                c = add(p, mul(d, .9))
                m.cbox((c[0], y - .15, c[2]), (2.4, .15, 2.4), paint(y))
                e = add(c, mul(d, .7))
                for a, b, r0, r1 in ((0, .25, .2, .75), (.25, .5, .75, 1.05)):
                    ring = []
                    s = K.cross(d, (0, 1, 0))
                    for r, t in ((r0, a), (r1, b)):
                        ring.append([add(add(e, mul(d, t)), add(mul(s, r * math.cos(TAU * q / 14)), (0, 1.3 + r * math.sin(TAU * q / 14), 0))) for q in range(14)])
                    for q in range(14):
                        r = (q + 1) % 14
                        m.face([ring[0][q], ring[0][r], ring[1][r], ring[1][q]], "tower_white")
                        m.face([ring[0][r], ring[0][q], ring[1][q], ring[1][r]], "tower_white")
    # The riggers' platform at 223 m (glazed in as the upper deck three years later).
    pl = Wall(arc(0, 0, 6.15, 6.15, 0, 360, 8 if far else 16)[:-1], True)
    pl.box(m, 0, pl.length, 222.2, 223.2, -1.6, 0, "tower_orange")
    if not far:
        railing(m, pl, 0, pl.length, 223.2, 1.6, "tower_orange", 1.2, -.1, 3)
        for t in range(8):
            a = TAU * t / 8
            m.beam((3.9 * math.sin(a), 219.5, 3.9 * math.cos(a)), (5.8 * math.sin(a), 222.2, 5.8 * math.cos(a)), .2, .25, "tower_orange")
    # The aerial: 80 m of it.
    for y0, y1, w0, w1 in ((250, 268, 1.5, 1.2), (268, 283, 1.2, 1.0), (283, 302, .9, .7)):
        steps = max(1, round((y1 - y0) / (9 if far else 2.4)))
        for j in range(steps):
            a, b = y0 + (y1 - y0) * j / steps, y0 + (y1 - y0) * (j + 1) / steps
            u, v = w0 + (w1 - w0) * j / steps, w0 + (w1 - w0) * (j + 1) / steps
            q = [(-1, 1), (1, 1), (1, -1), (-1, -1)]
            for (ax, az), (bx, bz) in zip(q, q[1:] + q[:1]):
                bar((ax * u, a, az * u), (ax * v, b, az * v), .3 if not far else .5, up=(1, 0, 1))
                bar((ax * u, a, az * u), (bx * v, b, bz * v), .16)
                bar((ax * v, b, az * v), (bx * v, b, bz * v), .16)
    if far:
        m.box((-1.5, 268, -1.5), (1.5, 283, 1.5), paint(275))
    else:
        for y in [268.6 + 1.5 * j for j in range(10)]:  # dipole panels
            for i in range(4):
                for x in (-.8, .8):
                    p = [(x, y, 1.75), (1.75, y, -x), (-x, y, -1.75), (-1.75, y, x)][i]
                    m.cbox((p[0], y - .55, p[2]), (.9 if i % 2 == 0 else .08, 1.1, .08 if i % 2 == 0 else .9), paint(y))
    m.tube([(0, 302, 0), (0, 318, 0)], .55, paint(310), 6 if far else 12)
    m.tube([(0, 318, 0), (0, 325, 0), (0, 333, 0)], [.28, .22, .1], paint(325), 5 if far else 8, True)
    if not far:
        for y in [303.2 + 1.9 * j for j in range(8)]:  # batwing elements
            for i in range(4):
                d = [(0, 0, 1), (1, 0, 0), (0, 0, -1), (-1, 0, 0)][i]
                a, b, c = add((0, y + .75, 0), mul(d, 1.5)), add((0, y, 0), mul(d, .9)), add((0, y - .75, 0), mul(d, 1.5))
                m.beam(a, b, .08, .08, paint(y))
                m.beam(b, c, .08, .08, paint(y))
                m.beam((0, y + .75, 0), a, .07, .07, paint(y))
                m.beam((0, y - .75, 0), c, .07, .07, paint(y))
    # Red warning lamps.
    for y, r in ((333.1, 0), (302.4, .9), (250.6, 3.2), (224.8, 6.1), (191, 5.5), (160.8, 6.7), (131.4, 14.4), (72, 12.4)):
        for sx, sz in ((1, 1), (-1, -1)) if r else ((0, 0),):
            t = r if r != 14.4 else 11.9
            blob(k.lit, (sx * t, y, sz * t), (.35, .45, .35), "lit_red", 6, 4)

    # The building between the legs: pale, flat, five floors, windows only in the middle.
    BX, BZ, BH = 25.0, 18.0, 17.0
    w = Wall(rect_path(-BX, -BZ, BX, BZ), True)
    ops = []
    for u0, L in ((0, 2 * BX), (2 * BX + 2 * BZ, 2 * BX)):
        for fl in range(4):
            for j in range(5):
                a = u0 + L / 2 - 9.5 + 3.8 * j
                ops.append(dict(at=(a + .2, a + 3.6, 4.6 + 3.1 * fl, 6.9 + 3.1 * fl), depth=.7, bars=(3, 1), lit=.55))
        for j in range(6):
            a = u0 + L / 2 - 14.4 + 4.8 * j
            ops.append(dict(at=(a + .3, a + 4.5, .15, 3.4), depth=1.0, bars=(3, 1), glass="lit_shop"))
    for u0 in (2 * BX, 4 * BX + 2 * BZ):
        for fl in range(5):
            for j in range(3):
                ops.append(dict(at=(u0 + 6 + 9 * j, u0 + 9 + 9 * j, 1.4 + 3.1 * fl, 3.0 + 3.1 * fl), depth=.3, bars=(2, 1), lit=.4))
    w.facade(k, 0, w.length, 0, BH, "plaster_grey", ops)
    m.flat(w.outline(), BH - (0 if far else .9), "concrete")
    if not far:
        w.box(m, 0, w.length, BH - .9, BH, -.35, 0, "plaster_grey")
        for u0 in (0, 2 * BX + 2 * BZ):
            for fl in range(5):
                w.box(m, u0 + BX - 9.7, u0 + BX + 9.7, 4.0 + 3.1 * fl, 4.45 + 3.1 * fl, 0, .55, "plaster_white")
            w.box(m, u0 + 9, u0 + 41, 3.55, 3.85, 0, 3.0, "concrete")
            k.lit.box((-15.5, 3.5, BZ + .4), (15.5, 3.54, BZ + 2.6), "lit_cool", "fblrt") if u0 == 0 else None
        m.box((-6, BH - .9, -7), (6, BH + 2.6, 7), "plaster_grey", "d")
        for x, z in ((15, -8), (15, 0), (-14, 6), (-18, -9)):
            m.box((x - 1.6, BH - .9, z - 1.2), (x + 1.6, BH + .9, z + 1.2), "steel_grey", "d")

    # Strings of bulbs down the edges: for feast nights only (nightly lighting began in 1965).
    if not far:
        b = k.part("bulbs")
        for i in range(4):
            y = 4.0
            while y < 250:
                if not 117 < y < 131:
                    p = side(i, S(y), y)
                    q = add(p, mul(norm((p[0], 0, p[2])), 1.0 if y < 118 else .5))
                    blob(b, q, (.16, .16, .16), "lit_bulb", 4, 2)
                y += 2.5
    INFO["tower"] = dict(
        what="The 333 m broadcast tower, as in 1964: the main deck only", footprint=[92, 92], outline=[[-46, 46], [46, 46], [46, -46], [-46, -46]], height=333,
        place=dict(x=-1771.0, z=1437.9, yaw=-31.7, sure="surveyed"),
        clear=dict(note="Open ground under the arches: only the feet and this building stand on it", building=[-BX, -BZ, BX, BZ], feet=[[42.6, 42.6], [-42.6, 42.6], [42.6, -42.6], [-42.6, -42.6]], foot_radius=4.6),
        notes=["The deck's floors are at 120 and 125 m above the ground; the famous '150 m' is not the height above the ground.",
               "tower.bulbs: strings of lamps on the edges, for a festival look only. On an ordinary night in 1964 the tower was dark but for its deck and the red lamps."])
    return k


# =============================================================================
# The department store with the clock, on the main crossing (built 1932).
# =============================================================================
def clock_store(far):
    k = Kit("clock_store", far, 41)
    m = k.main
    # The real plot, north up: two street fronts joined by a curve on the crossing.
    cx, cz, r = 1.85, 1.0, 14.6
    left, right = (-21.6, -.3), (21.6, .3)
    curve = [(-6.0, 13.6), (-4.0, 14.6), (-1.9, 15.2), (.3, 15.6), (2.5, 15.6), (4.7, 15.3), (6.8, 14.7), (8.8, 13.7), (10.7, 12.5)]
    street = Wall([left] + curve + [right])
    party = Wall([right, (-2.7, -21.4), left])
    L1, L2, LT = street.s[1], street.s[9], street.length
    TOP = 28.0
    bays = []  # (u0, u1) of each bay of windows
    for a, b, n in ((0, L1, 5), (L1, L2, 5), (L2, LT, 4)):
        for i in range(n):
            bays.append((a + (b - a) * i / n, a + (b - a) * (i + 1) / n))
    # Street level: show windows between broad stone piers.
    g, mz, up, top = [], [], [], []
    for i, (a, b) in enumerate(bays):
        c, w = (a + b) / 2, b - a
        if i in (0, len(bays) - 1):  # tall arched doors at the two ends
            g.append(dict(at=(c - 1.15, c + 1.15, .1, 4.4), shape="arch", depth=.9, bars=(2, 2), glass="lit_warm", frame="bronze"))
        else:
            g.append(dict(at=(a + .55, b - .55, .55 if i != 7 else .05, 4.1), depth=.8, bars=(2 if i != 7 else 4, 1), glass="lit_shop", frame="bronze"))
        for s in (-1, 1):
            x = c + s * w * .21
            hw = w * .15
            mz.append(dict(at=(x - hw, x + hw, 5.9, 7.7), depth=.35, bars=(2, 1), lit=.65, frame="bronze"))
            for f in range(4):
                up.append(dict(at=(x - hw, x + hw, 10.3 + 3.55 * f, 12.7 + 3.55 * f), depth=.4, bars=(2, 2), lit=.3, frame="bronze"))
        for s in (-1, 0, 1):
            x = c + s * w * .27
            top.append(dict(at=(x - w * .1, x + w * .1, 24.6, 26.5), shape="arch" if 5 <= i <= 9 else "rect", depth=.45, bars=(1, 1), lit=.3, frame="bronze"))
    street.facade(k, 0, LT, 0, 5.1, "granite", g)
    street.facade(k, 0, LT, 5.1, 8.6, "granite", mz)
    street.facade(k, 0, LT, 8.6, 24.0, "granite", up)
    street.facade(k, 0, LT, 24.0, TOP, "granite", top)
    corn = [(0, 0), (.18, .1), (.25, .3), (.55, .45), (.7, .7), (.7, .85), (0, 1.0)]
    if far:
        for v in (4.7, 8.4, 23.6, 27.6):
            street.box(m, 0, LT, v, v + .7, 0, .5, "trim_granite", True, True, True)
    else:
        street.box(m, 0, LT, 0, .5, 0, .12, "granite_grey")
        street.moulding(m, 0, LT, 4.55, [(0, 0), (.15, .08), (.3, .3), (.3, .5), (0, .6)], "trim_granite")
        street.moulding(m, 0, LT, 8.3, corn, "trim_granite")
        street.moulding(m, 0, LT, 23.45, [(a * .7, b * .8) for a, b in corn], "trim_granite")
        street.moulding(m, 0, LT, 27.0, [(a * 1.7, b * 1.25) for a, b in corn], "trim_granite")
        u = .3
        while u < LT:  # dentils under the main cornice, and the row of carved studs along the gutter
            street.box(m, u, u + .28, 27.05, 27.5, 0, .55, "trim_granite")
            street.box(m, u + .05, u + .23, 28.25, 28.55, .55, .75, "trim_granite")
            u += .62
        for i, (a, b) in enumerate(bays):
            c, w = (a + b) / 2, b - a
            # Pilasters from the balcony to the attic, with moulded base and head.
            for x in ([a] if i else [a + .5]) + ([b - .5] if i == len(bays) - 1 else []):
                street.box(m, x - .45, x + .45, 9.3, 23.45, 0, .34, "granite")
                street.box(m, x - .27, x + .27, 10.4, 22.2, .34, .42, "granite")
                street.moulding(m, x - .55, x + .55, 9.3, [(0, 0), (.55, 0), (.55, .5), (.42, .7), (0, .7)], "trim_granite")
                street.moulding(m, x - .5, x + .5, 22.4, [(0, 0), (.42, .05), (.6, .35), (.62, .8), (0, .82)], "trim_granite")
                blob(m, street.P(x, 24.05, .1), (.42, .5, .42), "trim_granite", 8, 5)  # carved roundel
            street.box(m, c - .2, c + .2, 9.3, 23.45, 0, .16, "granite")
            for f in range(4):  # bronze panels between the floors
                for s in (-1, 1):
                    x, hw = c + s * w * .21, w * .15
                    if f:
                        street.box(m, x - hw, x + hw, 9.25 + 3.55 * f, 10.2 + 3.55 * f, 0, .07, "bronze")
                        street.box(m, x - hw + .15, x + hw - .15, 9.4 + 3.55 * f, 10.05 + 3.55 * f, .07, .12, "bronze")
                    street.box(m, x - hw - .08, x + hw + .08, 10.18 + 3.55 * f, 10.32 + 3.55 * f, 0, .16, "trim_granite")
            # A low iron balcony at each window of the second floor.
            street.box(m, a + .5, b - .5, 5.62, 5.8, 0, .5, "trim_granite")
            railing(m, street, a + .6, b - .6, 5.8, .75, "bronze", .22, .42, 2, .04)
            if 0 < i < len(bays) - 1:  # lamps on the piers
                p = street.P(a, 6.6, .55)
                street.box(m, a - .07, a + .07, 6.4, 6.5, 0, .55, "bronze")
                k.lit.lathe((p[0], 6.5, p[2]), [(0, 0), (.13, .05), (.17, .55), (0, .62)], 8, "lit_warm")
    # Party walls and a plain back.
    party.facade(k, 0, party.length, 0, TOP, "plaster_grey", [dict(at=(4 + 5.2 * i, 5.4 + 5.2 * i, 4 + 3.6 * f, 5.6 + 3.6 * f), depth=.2, lit=.25, bars=(2, 1), minor=True) for i in range(11) for f in range(6)])
    plan = street.outline() + [(-2.7, -21.4)]
    m.flat(plan, TOP, "concrete")
    rim = Wall(plan, True)
    rim.box(m, 0, rim.length, TOP, TOP + 1.1, -.45, 0, "granite", bottom=False)
    # The curved attic under the clock.
    att = Wall(arc(cx, cz, 12.2, 12.2, -38, 38, 10))
    att.box(m, 0, att.length, TOP, TOP + 2.2, -6, 0, "granite", bottom=False)
    if not far:
        att.moulding(m, 0, att.length, TOP + 1.7, [(a * .8, b * .7) for a, b in corn], "trim_granite")
        for u in (1.2, att.length - 1.2):  # urns
            p = att.P(u, 0, -1.2)
            m.lathe((p[0], TOP + 2.2, p[2]), [(.45, 0), (.45, .2), (.2, .4), (.55, .9), (.6, 1.3), (.35, 1.5), (0, 1.7)], 12, "trim_granite")
    # The clock tower: square, corners cut, four dials.
    tz, Y, h, c = 6.6, TOP + 2.2, 3.0, .8
    o = [(cx - h + c, tz + h), (cx + h - c, tz + h), (cx + h, tz + h - c), (cx + h, tz - h + c), (cx + h - c, tz - h), (cx - h + c, tz - h), (cx - h, tz - h + c), (cx - h, tz + h - c)]
    t = Wall(o, True)
    dial_y, dial_r = Y + 5.55, 1.2
    ops = []
    for i in range(4):
        a, b = t.s[2 * i], t.s[2 * i + 1]
        u = (a + b) / 2
        ops.append(dict(at=(u - .95, u + .95, Y + .9, Y + 3.7), depth=.5, bars=(6, 7), bar=.05, glass="lacquer_black", frame="bronze"))
    t.facade(k, 0, t.length, Y, Y + 8.0, "granite", ops)
    m.flat(o, Y + 8.0, "granite")
    if far:
        for i in range(4):
            u = (t.s[2 * i] + t.s[2 * i + 1]) / 2
            for r, w, mesh, mt in ((dial_r + .3, .08, m, "bronze"), (dial_r, .12, k.lit, "lit_dial")):
                mesh.face([t.P(u + r * math.cos(TAU * q / 16), dial_y + r * math.sin(TAU * q / 16), w) for q in range(16)], mt)
        t.box(m, 0, t.length, Y + 7.6, Y + 8.3, 0, .5, "trim_granite")
    else:
        t.moulding(m, 0, t.length, Y, [(0, 0), (.4, 0), (.4, .5), (.2, .8), (0, .8)], "trim_granite")
        t.moulding(m, 0, t.length, Y + 7.3, [(a * 1.0, b * .9) for a, b in corn], "trim_granite")
        t.box(m, 0, t.length, Y + 8.0, Y + 8.6, -.4, 0, "granite", bottom=False)
        for i in range(4):
            u = (t.s[2 * i] + t.s[2 * i + 1]) / 2
            P = lambda x, y, w, u=u: t.P(u + x, dial_y + y, w)
            ring = lambda r, n=48: [(r * math.cos(TAU * q / n), r * math.sin(TAU * q / n)) for q in range(n)]
            k.lit.face([P(x, y, .12) for x, y in ring(dial_r)], "lit_dial")
            for r0, r1, w0, w1, mt in ((1.2, 1.2, .0, .3, "bronze"), (1.2, 1.42, .3, .3, "bronze"), (1.42, 1.5, .3, 0, "bronze")):
                A, B = ring(r0), ring(r1)
                for q in range(48):
                    n = (q + 1) % 48
                    f = [P(*A[q], w0), P(*B[q], w1), P(*B[n], w1), P(*A[n], w0)]
                    m.face(f if r1 > r0 else f[::-1], mt)
            for q in range(60):  # minute marks, longer at the hours
                a = TAU * q / 60
                l, wd = (.26, .05) if q % 5 == 0 else (.09, .014)
                d, s = (math.sin(a), math.cos(a)), (math.cos(a), -math.sin(a))
                pts = [(d[0] * r + s[0] * e, d[1] * r + s[1] * e) for r, e in ((1.1 - l, -wd), (1.1 - l, wd), (1.1, wd), (1.1, -wd))]
                m.face([P(x, y, .135) for x, y in pts], "lacquer_black")
            for s in (-1, 1):  # half columns either side
                p = t.P(u + s * 1.75, 0, .12)
                m.lathe((p[0], Y + .8, p[2]), [(.3, 0), (.3, .2), (.22, .35), (.2, 5.6), (.32, 5.8), (.32, 6.1), (0, 6.1)], 10, "trim_granite")
    # Hands: drawn once, for the front dial, at twelve; the game turns and repeats them.
    dials = [[round(v, 3) for v in t.P((t.s[2 * i] + t.s[2 * i + 1]) / 2, dial_y, .16)] for i in range(4)]
    if not far:
        for name, l, wd, dz in (("hand_hour", .68, .075, 0), ("hand_minute", 1.0, .05, .03)):
            hnd = k.part(name, tuple(dials[0]))
            x, y, z = dials[0]
            z += dz
            hnd.face([(x - wd * .6, y - .2, z), (x + wd * .6, y - .2, z), (x + wd, y + l * .7, z), (x, y + l, z), (x - wd, y + l * .7, z)], "lacquer_black")
    # Cupola and spike.
    n = 8 if far else 20
    m.lathe((cx, Y + 8.0, tz), [(1.9, 0), (1.9, .5), (1.5, .7), (1.35, 1.2), (.9, 1.7), (.35, 2.0), (.3, 2.4), (.42, 2.6), (.2, 2.9), (.09, 3.2), (.05, 6.6), (0, 6.8)], n, "copper")
    if not far:
        for x, z in ((-12, 0), (-6, -8), (9, -3)):
            m.box((x - 2, TOP, z - 1.5), (x + 2, TOP + 2.4, z + 1.5), "plaster_grey", "d")
    INFO["clock_store"] = dict(
        what="Granite department store with a clock tower, on the main crossing", footprint=[43.2, 37.0], outline=plan, height=round(Y + 14.8, 1), roof=TOP,
        place=dict(x=-.5, z=-9.7, yaw=0, sure="surveyed"), clock=dict(dials=dials, yaws=[0, 90, 180, 270], radius=dial_r),
        signs=[])
    return k


# =============================================================================
# The glass cylinder on the corner (opened January 1963).
# =============================================================================
def glass_cylinder(far):
    k = Kit("glass_cylinder", far, 63)
    m = k.main
    R, n = 6.6, 16 if far else 48
    floors, y = [], 0.0
    for h in (4.2, 3.4, 3.3, 3.3, 3.3, 3.3, 3.3, 3.3, 3.3):
        floors.append((y, h))
        y += h
    BODY = y  # 30.7: under the old 31 m limit
    wall = Wall(arc(0, 0, R, R, 0, 360, n)[:-1], True)
    core = Wall(arc(0, 0, 2.5, 2.5, 0, 360, 10 if far else 24)[:-1], True)
    core.rect(m, 0, core.length, 0, BODY, 0, "plaster_white")
    for i, (y, h) in enumerate(floors):
        lit = i < 7
        if far:
            wall.rect(k.lit if lit else k.glass, 0, wall.length, y + .5, y + h, 0, ["lit_shop", "lit_warm", "lit_cool"][min(i, 1) + (i % 2 if i else 0)] if lit else "glass_dark")
            wall.rect(m, 0, wall.length, y, y + .5, .02, "aluminium")
            continue
        # Each floor hangs off the core: slab, glowing ceiling, carpet.
        if y:
            wall.box(m, 0, wall.length, y - .32, y, -.6, -.12, "plaster_white")
            m.lathe((0, y - .32, 0), [(2.5, 0), (R - .6, 0)][::-1], 48, "plaster_white")
        m.lathe((0, y + .02, 0), [(R - .15, 0), (2.5, 0)], 48, ["floor_pale", "carpet", "wood_pale"][i % 3])
        if lit:
            for r in (3.4, 5.0):
                k.lit.lathe((0, y + h - .36, 0), [(r + .35, 0), (r, 0)], 48, "lit_shop" if i < 2 else ["lit_warm", "lit_cool"][i % 2])
        # Something on every floor: counters, racks, tables.
        c = 9 if i in (1, 2, 3, 4) else 6
        for j in range(c):
            a = TAU * (j + .5 * (i % 2)) / c
            x, z = 4.5 * math.sin(a), 4.5 * math.cos(a)
            if i == 0 and abs(math.degrees(a) - 180) > 140:
                continue
            if i in (0, 1):
                m.lathe((x, y, z), [(.55, 0), (.55, .9), (0, .9)], 12, "wood_pale")
                m.lathe((x, y + .9, z), [(.12, 0), (.2, .35), (.13, .6), (.1, .7), (.09, .85), (0, .95)], 8, ["cloth_navy", "lacquer_red", "cloth_white"][j % 3])
            elif i in (2, 3, 4):  # clothes rails
                s = (math.cos(a), -math.sin(a))
                p, q = (x - s[0] * .8, y + 1.5, z - s[1] * .8), (x + s[0] * .8, y + 1.5, z + s[1] * .8)
                m.beam(p, q, .04, .04, "aluminium")
                for t in range(9):
                    e = mix(p, q, (t + .5) / 9)
                    m.cbox((e[0], y + .55, e[2]), (.28, .95, .28), ["cloth_navy", "lacquer_red", "cloth_white", "cloth_purple", "wood_pale"][(t * 3 + j) % 5])
            else:  # tea room tables
                m.lathe((x, y, z), [(.3, 0), (.04, .06), (.04, .68), (.5, .7), (.5, .74), (0, .74)], 14, "wood")
                for t in range(3):
                    b = a + TAU * t / 3
                    m.cbox((x + .8 * math.sin(b), y, z + .8 * math.cos(b)), (.38, .45, .38), "carpet")
        # The glass: tall curved panes in slim aluminium, a white blind band at the head.
        door = i == 0
        for j in range(24):
            u0, u1 = wall.length * j / 24, wall.length * (j + 1) / 24
            if door and j in (0, 23):
                continue
            wall.rect(k.glass, u0, u1, y + .08, y + h - .3, 0, "glass_clear", True)
            wall.box(m, u0 - .035, u0 + .035, y, y + h, -.06, .1, "aluminium")
        wall.box(m, 0, wall.length, y + h - .42, y + h + .02, -.1, .12, "aluminium")
        wall.box(m, 0, wall.length, y + .95, y + 1.0, -.03, .05, "aluminium")
        if i in (2, 4, 6):
            for j in range(0, 24, 3):  # half-drawn blinds
                u0, u1 = wall.length * j / 24, wall.length * (j + 2) / 24
                wall.rect(m, u0, u1, y + h - 1.3 - .3 * (j % 2), y + h - .42, -.2, "cloth_white")
                wall.rect(k.lit, u0, u1, y + h - 1.3 - .3 * (j % 2), y + h - .42, -.19, "lit_dim")
    if not far:  # awning over the door, revolving door
        wall.box(m, wall.length - 3.0, wall.length - .01, 2.95, 3.1, 0, 1.6, "aluminium")
        wall.box(m, .01, 3.0, 2.95, 3.1, 0, 1.6, "aluminium")
        for a in range(4):
            b = TAU * a / 4 + .4
            k.glass.beam((0, .1, 5.7), (1.2 * math.sin(b), .1, 5.7 + 1.2 * math.cos(b)), .03, .03, "glass_clear")
            m.beam((1.2 * math.sin(b), 0, 5.7 + 1.2 * math.cos(b)), (1.2 * math.sin(b), 2.6, 5.7 + 1.2 * math.cos(b)), .06, .06, "bronze")
        m.lathe((0, 2.6, 5.7), [(1.3, 0), (1.3, .3), (0, .3)], 20, "bronze")
    # The collar at the top, wider than the shaft.
    m.lathe((0, BODY, 0), [(R, 0), (R + .95, .5), (R + 1.05, .7), (R + 1.05, 2.9), (R + .8, 3.2), (0, 3.2)], n, "aluminium")
    if not far:
        cr = Wall(arc(0, 0, R + 1.06, R + 1.06, 0, 360, 48)[:-1], True)
        for j in range(48):
            cr.box(m, cr.length * j / 48 - .04, cr.length * j / 48 + .04, BODY + .7, BODY + 2.9, 0, .1, "steel_grey")
        for q in range(24):
            a = TAU * q / 24
            blob(k.lit, ((R + .95) * math.sin(a), BODY + .42, (R + .95) * math.cos(a)), (.12, .12, .12), "lit_bulb", 6, 4)
    # The roof sign: a drum of steel lattice for neon, left blank for the game's own.
    D0, D1, r = BODY + 3.2, 48.0, 6.3
    q = Wall(arc(0, 0, r, r, 0, 360, n)[:-1], True)
    if far:
        q.rect(m, 0, q.length, D0, D1, 0, "sign_blank")
        m.flat(q.outline(), D1, "sign_blank")
    else:
        drum = Wall(arc(0, 0, r - .7, r - .7, 0, 360, 48)[:-1], True)
        drum.rect(m, 0, drum.length, D0, D1 - .6, 0, "sign_blank")
        m.flat(drum.outline(), D1 - .6, "sign_blank")
        for j in range(24):
            u = q.length * j / 24
            m.beam(q.P(u, D0), q.P(u, D1), .12, .12, "aluminium")
            for v in (D0 + 1.5, D0 + 6, D0 + 10.5):
                m.beam(q.P(u, v), q.P(u, v, -.75), .07, .07, "aluminium")
        for v in [D0 + .2 + (D1 - D0 - .3) * i / 9 for i in range(10)]:
            q.box(m, 0, q.length, v, v + .08, -.04, .04, "aluminium")
        rows = 9
        for i in range(rows):  # diagonal net
            for j in range(24):
                a, b = D0 + .2 + (D1 - D0 - .3) * i / rows, D0 + .2 + (D1 - D0 - .3) * (i + 1) / rows
                u0, u1 = q.length * j / 24, q.length * (j + 1) / 24
                m.beam(q.P(u0, a), q.P(u1, b), .04, .04, "aluminium")
        m.tube([(0, D1 - .6, 0), (0, D1 + 3, 0)], .05, "steel_grey", 6)
    # The service block behind it.
    sb = Wall(rect_path(-4.2, -8.6, 4.2, -5.2), True)
    sb.rect(m, 0, sb.length, 0, BODY - 1, 0, "plaster_grey")
    m.flat(sb.outline(), BODY - 1, "concrete")
    INFO["glass_cylinder"] = dict(
        what="Nine floors of glass round a core, with a drum for a neon sign on top", footprint=[13.2, 15.2], outline=[[round(x, 2), round(z, 2)] for x, z in arc(0, 0, R, R, 0, 360, 16)[:-1]] , height=48, roof=round(D0, 1),
        place=dict(x=-35.0, z=41.6, yaw=140, sure="surveyed spot; turned to face the crossing"),
        signs=[dict(name="drum", at=[0, round((D0 + D1) / 2, 2), r + .1], size=[2 * r, round(D1 - D0, 1)], round=r + .1, note="wrap neon round the drum, any side")])
    return k


# =============================================================================
# The round-fronted theatre (built 1933).
# =============================================================================
def round_theatre(far):
    k = Kit("round_theatre", far, 33)
    m = k.main
    X, ZB, ZC, ZF, TOP = 21.0, -31.0, 9.0, 31.0, 28.0
    front = arc(0, ZC, X, ZF - ZC, -90, 90, 12 if far else 40)
    wall = Wall([(-X, ZB)] + front + [(X, ZB)])
    back = Wall([(X, ZB), (-X, ZB)])
    LS, LC, LT = wall.s[1], wall.s[-2], wall.length  # the curve runs from LS to LC
    # 1. Street: a run of shops and doors under a long canopy; a loggia of tall piers on the left flank.
    ops = []
    n = 14
    for i in range(n):
        a, b = LS + (LC - LS) * i / n, LS + (LC - LS) * (i + 1) / n
        door = i in (5, 6, 7, 8)
        ops.append(dict(at=(a + .45, b - .45, .05 if door else .7, 3.9), depth=2.0 if door else .7, bars=(4 if door else 2, 1), glass="lit_shop", frame="bronze"))
    for i in range(5):  # loggia
        a = 9 + 4.6 * i
        ops.append(dict(at=(a + .7, a + 3.9, .1, 15.0), depth=2.4, bars=(2, 5), lit=.8, glow=["lit_warm"], frame="bronze", minor=False))
    for i in range(8):
        a = LC + 3 + 4.4 * i
        for v in (1.2, 5.4, 9.2, 13.0):
            ops.append(dict(at=(a, a + 1.5, v, v + 2.1), depth=.3, bars=(2, 2), lit=.3, frame="frame_white"))
    for v in (1.2, 5.4, 9.2, 13.0):
        for a in (3.0, 6.0, 33.5, 36.8):
            ops.append(dict(at=(a, a + 1.5, v, v + 2.1), depth=.3, bars=(2, 2), lit=.3, frame="frame_white"))
    # 2. The pairs of tall slits round the drum.
    pairs = 11
    for i in range(pairs):
        c = LS + (LC - LS) * (i + .5) / pairs
        for s in (-1, 1):
            ops.append(dict(at=(c + s * .85 - .5, c + s * .85 + .5, 7.8, 16.4), shape="ogee", depth=.55, bars=(1, 6), lit=.55, glow=["lit_warm", "lit_dim"], frame="bronze"))
    wall.facade(k, 0, LT, 0, 17.0, "cream_tile", ops)
    # 3. Two rows of portholes all the way along.
    ops = []
    n = 84
    for i in range(n):
        c = LT * (i + .5) / n
        for v in (18.0, 19.8):
            ops.append(dict(at=(c - .55, c + .55, v, v + 1.1), shape="round", depth=.4, lit=.35, frame="bronze", bar=.05, minor=i % 2 == 0))
    wall.facade(k, 0, LT, 17.0, 21.6, "cream_tile", ops)
    # 4. The gallery: fins with windows deep between them, and a toothed head.
    ops = []
    for i in range(n):
        a, b = LT * i / n, LT * (i + 1) / n
        ops.append(dict(at=(a + .42, b - .42, 22.6, 26.6), depth=.9, bars=(1, 3), lit=.4, frame="bronze", minor=i % 2 == 1))
    wall.facade(k, 0, LT, 21.6, TOP, "cream_tile", ops)
    if far:
        wall.box(m, 0, LT, 21.4, 22.0, 0, .6, "cream_tile")
        wall.box(m, LS, LC, 4.4, 5.1, 0, 2.8, "plaster_white")
        k.lit.lathe((0, 0, 0), [], 3, "lit_shop")
    else:
        wall.moulding(m, 0, LT, 21.3, [(0, 0), (.35, .15), (.45, .4), (.45, .65), (0, .8)], "cream_tile")
        wall.moulding(m, 0, LT, 17.1, [(0, 0), (.14, .05), (.14, .2), (0, .25)], "cream_tile")
        for i in range(n + 1):
            u = min(max(LT * i / n, .3), LT - .3)
            wall.box(m, u - .26, u + .26, 22.1, TOP + .45, 0, .55, "cream_tile")
            wall.moulding(m, u - .36, u + .36, TOP - .75, [(.5, 0), (.75, .35), (.75, 1.2), (.3, 1.45), (-.2, 1.45)], "cream_tile")
            wall.box(m, u - .12, u + .12, 21.6, 22.1, 0, .3, "cream_tile")
        for i in range(pairs):  # a rib between each slit and the next
            c = LS + (LC - LS) * (i + .5) / pairs
            wall.box(m, c - .13, c + .13, 7.2, 16.9, 0, .22, "cream_tile")
            wall.box(m, c - 1.6, c + 1.6, 7.25, 7.6, 0, .35, "cream_tile")
        # The canopy: thin edge, lamps along it, light on the pavement side.
        wall.box(m, LS - .5, LC + .5, 4.55, 4.75, 0, 3.0, "plaster_white")
        wall.box(m, LS - .5, LC + .5, 4.4, 5.05, 2.9, 3.05, "aluminium")
        w = wall
        c = w.cuts(LS, LC)
        for a, b in zip(c, c[1:]):
            k.lit.face([w.P(a, 4.53, .9), w.P(b, 4.53, .9), w.P(b, 4.53, 1.4), w.P(a, 4.53, 1.4)], "lit_shop")
        u = LS
        while u < LC:
            blob(k.lit, w.P(u, 4.72, 3.1), (.07, .07, .07), "lit_bulb", 6, 4)
            u += .45
        # Loggia piers.
        for i in range(6):
            a = 9 + 4.6 * i
            wall.box(m, a - .55, a + .55, 0, 15.2, 0, .5, "cream_tile")
        wall.box(m, 8.2, 32.8, 15.2, 16.2, 0, .7, "cream_tile")
        # Poster frames: empty, for the game's own film posters.
        for u in (LS + 14.0, LC - 14.0):
            wall.box(m, u - 2.3, u + 2.3, 7.6, 16.6, .3, .5, "wood")
            wall.rect(m, u - 2.15, u + 2.15, 7.75, 16.45, .52, "sign_blank")
        mid = (LS + LC) / 2
        wall.box(m, mid - 7.5, mid + 7.5, 5.6, 9.6, .45, .75, "steel_dark")  # the great sign over the doors
        wall.rect(m, mid - 7.3, mid + 7.3, 5.8, 9.4, .77, "sign_blank")
    back.facade(k, 0, back.length, 0, TOP, "cream_tile", [dict(at=(3 + 6 * i, 4.4 + 6 * i, 3 + 4 * f, 5 + 4 * f), depth=.2, bars=(2, 2), lit=.2, minor=True) for i in range(6) for f in range(6)])
    plan = wall.outline()
    m.flat(plan, TOP - .5, "concrete")
    # The drum over the hall, set back, and the fly tower at the back.
    d = Wall([(-X + 3.5, ZB + 14)] + arc(0, ZC, X - 3.5, ZF - ZC - 3.5, -90, 90, 10 if far else 32) + [(X - 3.5, ZB + 14)], True)
    d.rect(m, 0, d.length, TOP - .5, 31.0, 0, "cream_tile")
    m.flat(d.outline(), 31.0, "concrete")
    m.box((-X + 1, TOP - .5, ZB + .5), (X - 1, 34.0, ZB + 14.5), "cream_tile", "d")
    # The frame of the roof sign: a curved steel stand, blank.
    f = Wall(arc(0, ZC, X - 2.6, ZF - ZC - 2.6, -62, 62, 10 if far else 28))
    f.box(m, 0, f.length, 28.6, 33.4, -.25, 0, "sign_blank")
    if not far:
        c = 22
        for i in range(c + 1):
            u = f.length * i / c
            m.beam(f.P(u, TOP - .5, -.5), f.P(u, 33.4, -.4), .14, .14, "steel_dark")
            m.beam(f.P(u, TOP - .5, -.3), f.P(u, 33.4, -.4), .1, .1, "steel_dark")
        for v in (28.6, 33.3):
            f.box(m, 0, f.length, v, v + .12, -.3, .12, "steel_dark")
        for x, z in ((-8, -6), (6, -10), (10, 4)):
            m.box((x - 2, 31, z - 1.5), (x + 2, 33, z + 1.5), "steel_grey", "d")
        m.tube([(12, 34, ZB + 8), (12, 43, ZB + 8)], .09, "steel_grey", 6)
    INFO["round_theatre"] = dict(
        what="Picture palace and revue theatre with a great round front", footprint=[42, 62], outline=plan, height=34, roof=TOP,
        place=dict(x=-186, z=-212, yaw=60, sure="near: the site has been rebuilt; put the round end on the Sukiyabashi crossing"),
        signs=[dict(name="roof band", at=[0, 31.0, round(ZF - 2.5, 2)], size=[round(f.length, 1), 4.8], curve="ellipse 18.5 x 19.5 m about (0, 9), 62 degrees each way"),
               dict(name="over the doors", at=[0, 7.6, ZF + .8], size=[14.6, 3.6]), dict(name="posters", size=[4.3, 8.7], note="two, 14 m along the curve from each end")])
    return k


# --- Tiled roofs ---------------------------------------------------------------
def tiled_roof(k, c, X, Z, y0, rise, tg, turn=0, lift=.55, wall_in=2.0, gable_deep=.9, back=True):
    """A hip-and-gable roof, tiles, ridges, rafters and all. c: (x, z) of its middle. The ridge
    runs along its own z; turn=1 turns it to run along x. X, Z: half its size at the eaves.
    tg: how far up the gable starts."""
    m, far = k.main, k.far
    T = (lambda x, y, z: (c[0] + x, y, c[1] + z)) if not turn else (lambda x, y, z: (c[0] + z, y, c[1] - x))
    hx = lambda t: X * (1 - t)
    hz = lambda t: Z - X * min(t, tg)
    yy = lambda t, s: y0 + rise * (.62 * t + .38 * t * t) + lift * abs(s) ** 7 * (1 - t) ** 3
    ts = [0, tg, 1] if far else [0, tg * .33, tg * .66, tg, tg + (1 - tg) * .33, tg + (1 - tg) * .66, 1]
    ns = 2 if far else 12
    ss = [-1 + 2 * i / ns for i in range(ns + 1)]
    if not far:
        ss = [-1, -.97, -.9, -.78, -.6, -.3, 0, .3, .6, .78, .9, .97, 1]
    ends = (1, -1) if back else (1,)
    for sg in (1, -1):  # the two long slopes
        S = lambda t, s: T(sg * hx(t), yy(t, s), sg * -s * hz(t))
        for t0, t1 in zip(ts, ts[1:]):
            for s0, s1 in zip(ss, ss[1:]):
                q = [S(t0, s0), S(t0, s1), S(t1, s1), S(t1, s0)]
                m.face(q, "kawara", [(-a * hz(b), b * X * 1.12) for b, a in ((t0, s0), (t0, s1), (t1, s1), (t1, s0))])
    for sg in ends:  # the hips front and back
        F = lambda t, s: T(sg * s * hx(t), yy(t, s), sg * hz(t))
        lower = [t for t in ts if t <= tg]
        for t0, t1 in zip(lower, lower[1:]):
            for s0, s1 in zip(ss, ss[1:]):
                m.face([F(t0, s0), F(t0, s1), F(t1, s1), F(t1, s0)], "kawara", [(a * hx(b), b * X * 1.12) for b, a in ((t0, s0), (t0, s1), (t1, s1), (t1, s0))])
        # The gable: white wall, lattice, bargeboards and pendant.
        up = [t for t in ts if t >= tg]
        z = hz(tg) - gable_deep
        G = lambda x, y, zz: T(sg * x, y, sg * zz)
        prof = [(hx(t), yy(t, 0)) for t in up]
        m.face([G(-x, y, z) for x, y in prof[:1]] + [G(x, y, z) for x, y in prof] + [G(-x, y, z) for x, y in prof[-2:0:-1]], "plaster_white")
        m.face([G(-hx(tg), yy(tg, 0), z), G(hx(tg), yy(tg, 0), z), G(hx(tg), yy(tg, 0), hz(tg)), G(-hx(tg), yy(tg, 0), hz(tg))][::-1], "kawara_ridge")
        if not far:
            for a, b in zip(prof, prof[1:]):
                for s in (-1, 1):
                    for w, d, zz, mt in ((.62, .16, hz(tg) - .02, "plaster_white"), (.16, .22, hz(tg) + .02, "kawara_ridge")):
                        o = .42 if w > .3 else .06
                        m.beam(G(s * a[0], a[1] - o, zz), G(s * b[0], b[1] - o, zz), d, w, mt)
                    # Tiles laid across the edge, over the bargeboard.
                    m.tube([G(s * a[0], a[1] + .12, hz(tg) - .35), G(s * b[0], b[1] + .12, hz(tg) - .35)], .15, "kawara_ridge", 6)
            base, apex = yy(tg, 0), yy(1, 0)
            for i in range(1, 8):  # upright lattice in the gable
                x = -hx(tg) + 2 * hx(tg) * i / 8
                t = 1 - abs(x) / X
                top = yy(t, 0) - .9
                if top > base + .3:
                    m.beam(G(x, base, z + .05), G(x, top, z + .05), .14, .1, "plaster_white")
            for v in (.28, .55):
                y = base + (apex - base) * v
                t = next(t / 200 for t in range(200) if yy(t / 200, 0) >= y)
                m.beam(G(-hx(t) + .5, y, z + .08), G(hx(t) - .5, y, z + .08), .16, .24, "plaster_white")
            blob(m, G(0, apex - 1.35, hz(tg) + .05), (.42, .55, .12) if not turn else (.12, .55, .42), "plaster_white", 10, 6)
            for s in (-1, 1):
                blob(m, G(s * .42, apex - 1.15, hz(tg) + .05), (.32, .3, .1) if not turn else (.1, .3, .32), "plaster_white", 8, 5)
            blob(m, G(0, apex - 1.3, hz(tg) + .16), (.13, .13, .08) if not turn else (.08, .13, .13), "gold", 8, 5)
    # The eave's edge and white underside.
    rim = []
    for s in ss:
        rim.append(T(s * hx(0), yy(0, s), hz(0)))
    for s in ss[1:]:
        rim.append(T(hx(0), yy(0, s), -s * hz(0)))
    for s in ss[1:]:
        rim.append(T(-s * hx(0), yy(0, s), -hz(0)))
    for s in ss[1:-1]:
        rim.append(T(-hx(0), yy(0, s), s * hz(0)))
    mid = T(0, 0, 0)
    fi = (X - wall_in) / X
    fj = (Z - wall_in) / Z
    for a, b in zip(rim, rim[1:] + rim[:1]):
        d = (0, -.34, 0)
        a2, b2 = add(a, d), add(b, d)
        m.face([a2, b2, b, a], "kawara_ridge")
        I = lambda p: (mid[0] + (p[0] - mid[0]) * (fi if not turn else fj), y0 + .25, mid[2] + (p[2] - mid[2]) * (fj if not turn else fi))
        m.face([I(a), I(b), b2, a2], "plaster_white")
    if far:
        m.beam(T(0, yy(1, 0) + .3, hz(1)), T(0, yy(1, 0) + .3, -hz(1)), .5, .9, "kawara_ridge", caps=True)
        return
    # Rows of rolls between the pans, with a round end at the eave.
    P = .45
    for sg in (1, -1):
        n = int(Z / P)
        for i in range(-n, n + 1):
            z = i * P
            tm = min(1.0, (Z - abs(z)) / X)
            if tm <= .03:
                continue
            tm = 1.0 if tm >= tg else tm
            seq = [t for t in (0, .08, tg * .5, tg, .7, 1) if t < tm - .02] + [tm]
            pts = [T(sg * hx(t), yy(t, z / hz(t) if t < tg else 0) + .05, z) for t in seq]
            for a, b in zip(pts, pts[1:]):
                m.beam(a, b, .16, .13, "kawara")
            e = norm(sub(pts[0], pts[1]))
            m.tube([pts[0], add(pts[0], mul(e, .07))], .105, "kawara_ridge", 8, True)
            if i % 2 == 0:  # a rafter under it
                q = T(sg * (X - wall_in), y0 + .16, z)
                p = add(pts[0], (0, -.48, 0))
                m.beam(p, q, .13, .15, "plaster_white", caps=True)
    for sg in ends:
        n = int(X / P)
        for i in range(-n, n + 1):
            x = i * P
            tm = min(tg, 1 - abs(x) / X)
            if tm <= .03:
                continue
            seq = [t for t in (0, .08, tg * .5) if t < tm - .02] + [tm]
            pts = [T(x, yy(t, x / hx(t)) + .05, sg * hz(t)) for t in seq]
            for a, b in zip(pts, pts[1:]):
                m.beam(a, b, .16, .13, "kawara")
            e = norm(sub(pts[0], pts[1]))
            m.tube([pts[0], add(pts[0], mul(e, .07))], .105, "kawara_ridge", 8, True)
            if i % 2 == 0:
                m.beam(add(pts[0], (0, -.48, 0)), T(x, y0 + .16, sg * (Z - wall_in)), .13, .15, "plaster_white", caps=True)
    # Ridges: the main one in courses, the hips and gable edges lower, each with an end tile.
    top = yy(1, 0)
    for w, h, y in ((.62, .3, .05), (.5, .3, .35), (.4, .25, .62)):
        m.beam(T(0, top + y + h / 2 - .1, hz(1) + .1), T(0, top + y + h / 2 - .1, -hz(1) - .1), w, h - .05, "kawara_ridge", caps=True)
    m.tube([T(0, top + .92, hz(1) + .2), T(0, top + .92, -hz(1) - .2)], .16, "kawara_ridge", 8, True)

    def demon(x, y, z, s, a):
        """An end tile: a shield with two horns and a boss."""
        p = lambda u, v, w: T(*((x + u * a[1] + w * a[0]), y + v, (z - u * a[0] + w * a[1])))
        pts = [(-.55, -.35), (.55, -.35), (.62, .1), (.42, .55), (.5, 1.0), (.2, .75), (0, 1.15), (-.2, .75), (-.5, 1.0), (-.42, .55), (-.62, .1)]
        F = [p(u * s, v * s, .12 * s) for u, v in pts]
        B = [p(u * s, v * s, -.12 * s) for u, v in pts]
        m.face(F, "kawara_ridge")
        m.face(B[::-1], "kawara_ridge")
        for i in range(len(F)):
            j = (i + 1) % len(F)
            m.face([F[j], F[i], B[i], B[j]], "kawara_ridge")
        blob(m, p(0, .2 * s, .14 * s), (.26 * s,) * 3, "kawara_ridge", 8, 6)
    for sg in (1, -1):
        demon(0, top + .55, sg * (hz(1) + .25), 1.15, (0, sg))
    for sg in ends:
        for s in (1, -1):
            pts = [T(s * hx(t), yy(t, 1) + .16, sg * hz(t)) for t in (.03, tg * .33, tg * .66, tg)]
            m.tube(pts, .19, "kawara_ridge", 8, True)
            r = .7071
            demon(s * hx(.03), yy(.03, 1) + .3, sg * hz(.03), .55, (s * r, sg * r))
            pts = [T(s * hx(t), yy(t, 0) + .14, sg * (hz(tg) - .75)) for t in (tg, tg + (1 - tg) * .33, tg + (1 - tg) * .66, .98)]
            m.tube(pts, .17, "kawara_ridge", 8, True)
            demon(s * hx(tg), yy(tg, 0) + .25, sg * (hz(tg) - .6), .6, (0, sg))


def pent_roof(k, x0, x1, z0, z1, y0, y1):
    """A single tiled slope along the front: high at z0, low at z1."""
    m = k.main
    L = math.hypot(z1 - z0, y1 - y0)
    m.face([(x0, y0, z1), (x1, y0, z1), (x1, y1, z0), (x0, y1, z0)], "kawara", [(x0, 0), (x1, 0), (x1, L), (x0, L)])
    m.box((x0, y0 - .22, z0), (x1, y0 - .02, z1), "plaster_white", "")
    m.face([(x0, y0 - .02, z0), (x0, y0 - .02, z1), (x0, y1, z0)], "plaster_white")
    m.face([(x1, y0 - .02, z1), (x1, y0 - .02, z0), (x1, y1, z0)], "plaster_white")
    if k.far:
        return
    d = norm((0, y0 - y1, z1 - z0))
    x = math.ceil(x0 / .45) * .45
    while x < x1:
        a, b = (x, y1 + .05, z0), (x, y0 + .05, z1)
        m.beam(a, b, .16, .13, "kawara")
        m.tube([b, add(b, mul(d, .07))], .105, "kawara_ridge", 8, True)
        m.beam((x + .2, y0 - .3, z0), (x + .2, y0 - .3, z1 - .1), .12, .14, "plaster_white", caps=True)
        x += .45
    m.tube([(x0, y1 + .1, z0 + .1), (x1, y1 + .1, z0 + .1)], .17, "kawara_ridge", 8, True)


# =============================================================================
# The kabuki theatre (the house of 1951, white, in the old castle style).
# =============================================================================
def kabuki_theatre(far):
    k = Kit("kabuki_theatre", far, 51)
    m = k.main
    WH, RD, BK = "plaster_white", "lacquer_red", "lacquer_black"
    win = lambda x0, x1, y0, y1, **o: dict(dict(at=(x0, x1, y0, y1), depth=.35, bars=(4, 2), bar=.06, lit=.7, glow=["lit_warm", "lit_dim"], frame="wood"), **o)
    # Two gabled wings either side of a set-back middle.
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 8.0, sx * 21.0))
        w = Wall([(x0, 8), (x0, 24.5), (x1, 24.5), (x1, 8)])
        a = 16.5
        ops = [win(a + 1.8 + 5.0 * i, a + 6.2 + 5.0 * i - 1.2, y, y + 2.0) for i in range(2) for y in (5.9, 9.8)]
        ops += [win(a + 1.8 + 5.0 * i, a + 5.0 + 5.0 * i, 1.3, 3.4, glass="lit_paper") for i in range(2)]
        for u in (4.0, 9.0):
            for y in (5.9, 9.8):
                ops.append(win(u, u + 2.4, y, y + 2.0))
                ops.append(win(a + 13 + u, a + 15.4 + u, y, y + 2.0))
        w.facade(k, 0, w.length, 0, 14.6, WH, ops)
        tiled_roof(k, ((x0 + x1) / 2, 15.6), 8.9, 11.2, 14.4, 7.0, .42, wall_in=2.4, back=False)
        if not far:
            f = lambda a0, a1, y0, y1, z0, z1, mt: m.box((min(sx * a0, sx * a1), y0, 24.5 + z0), (max(sx * a0, sx * a1), y1, 24.5 + z1), mt)
            for a in (8.15, 12.3, 16.7, 20.85):  # round columns standing out of the wall, brackets above
                m.lathe((sx * a, 0, 24.6), [(.55, 0), (.55, .35), (.40, .5), (.38, 12.9), (.5, 13.1), (.5, 13.3)], 14, WH)
                for j, (l, y) in enumerate(((.9, 13.2), (1.5, 13.55), (2.1, 13.9))):
                    f(a - .16, a + .16, y, y + .28, 0, l, WH)
                    f(a - l * .55, a + l * .55, y, y + .24, .1 + .3 * j, .38 + .3 * j, WH)
            for y in (5.0, 8.7, 12.6):
                f(8, 21, y, y + .38, 0, .22, WH)
            f(8.6, 20.4, 9.0, 9.2, .2, 1.5, WH)  # the balcony and its red rail
            r = Wall([(min(sx * 8.7, sx * 20.3), 25.9), (max(sx * 8.7, sx * 20.3), 25.9)])
            railing(m, r, 0, r.length, 9.2, .95, RD, .7, 0, 3, .09)
            for u in [i * r.length / 5 for i in range(6)]:
                p = r.P(u, 9.2)
                m.lathe(p, [(.1, 0), (.1, 1.1), (.16, 1.2), (.1, 1.4), (0, 1.5)], 8, RD)
            # Tall banners, blank but for bands: the game letters them.
            b0, b1 = sorted((sx * 9.0, sx * 10.8))
            m.box((b0, 4.9, 26.3), (b1, 13.4, 26.36), "cloth_navy")
            m.box((b0 + .2, 5.3, 26.36), (b1 - .2, 11.4, 26.38), "cloth_white", "b")
            m.beam((b0 - .15, 13.4, 26.33), (b1 + .15, 13.4, 26.33), .08, .08, "wood")
    c = Wall([(-8, 22.5), (8, 22.5)])
    ops = [win(x + 8 - 1.25, x + 8 + 1.25, y, y + 2.0) for x in (-5.4, 0, 5.4) for y in (6.4, 9.8)]
    ops.append(dict(at=(3.2, 12.8, .3, 4.6), depth=2.2, bars=(6, 1), glass="lit_warm", frame="wood", bar=.12))
    c.facade(k, 0, 16, 0, 14.0, WH, ops)
    tiled_roof(k, (0, 14.6), 10.2, 14.5, 13.8, 5.4, .55, turn=1, lift=.1, wall_in=2.4)
    if not far:
        for x in (-7.6, -2.7, 2.7, 7.6):
            m.lathe((x, 5, 22.65), [(.36, 0), (.34, 7.7), (.46, 7.9), (.46, 8.2)], 14, WH)
        for y in (5.3, 8.9, 12.6):
            m.box((-8, y, 22.5), (8, y + .36, 22.75), WH)
        for i in range(17):  # a row of red paper lanterns under the eaves
            x = -7.2 + .9 * i
            k.lit.lathe((x, 12.05, 23.5), [(.12, 0), (.27, .12), (.3, .38), (.27, .62), (.12, .75)], 10, "lit_lantern")
            m.lathe((x, 11.98, 23.5), [(0, 0), (.13, 0), (.13, .08)], 8, BK)
            m.lathe((x, 12.8, 23.5), [(.13, 0), (.13, .08), (0, .08)], 8, BK)
        m.beam((-7.8, 12.95, 23.5), (7.8, 12.95, 23.5), .06, .06, "wood")
    # The porch with its bow-shaped gable.
    PW, zf = 6.6, 29.2

    def bow(x):
        t = abs(x) / PW
        return 6.1 + 2.35 * (.5 + .5 * math.cos(math.pi * min(t * 1.22, 1))) + .45 * max(0, t - .72) / .28
    n = 8 if far else 36
    xs = [-PW + 2 * PW * i / n for i in range(n + 1)]
    for a, b in zip(xs, xs[1:]):
        m.face([(a, bow(a), zf), (b, bow(b), zf), (b, bow(b), 22.5), (a, bow(a), 22.5)], "kawara", [(a, 0), (b, 0), (b, 6.7), (a, 6.7)])
        m.face([(a, bow(a) - .75, zf - .1), (b, bow(b) - .75, zf - .1), (b, bow(b), zf), (a, bow(a), zf)], WH)
        m.face([(a, bow(a) - .75, zf - .35), (b, bow(b) - .75, zf - .35), (b, bow(b) - .75, zf - .1), (a, bow(a) - .75, zf - .1)], WH)
        m.face([(b, bow(b) - .7, 22.5), (b, bow(b) - .7, zf - .35), (a, bow(a) - .7, zf - .35), (a, bow(a) - .7, 22.5)][::-1], "wood")
        if not far:
            m.beam((a, bow(a) - .12, zf + .04), (b, bow(b) - .12, zf + .04), .1, .2, "gold")
            m.beam((a, bow(a) + .07, zf + .02), (b, bow(b) + .07, zf + .02), .24, .18, "kawara_ridge")
    for x in (-PW + .6, PW - .6):
        m.box((x - .3, 0, 28.0), (x + .3, 5.7, 28.6), "wood", "td")
        m.box((x - .45, 0, 27.85), (x + .45, .5, 28.75), "granite_grey", "d")
    m.box((-PW + .3, 5.2, 28.0), (PW - .3, 5.8, 28.5), "wood")
    if not far:
        x = -PW + .23
        while x < PW:
            m.beam((x, bow(x) + .06, zf), (x, bow(x) + .06, 22.5), .16, .13, "kawara")
            m.tube([(x, bow(x) + .06, zf), (x, bow(x) + .06, zf + .1)], .105, "kawara_ridge", 8, True)
            x += .45
        m.tube([(0, bow(0) + .3, 22.6), (0, bow(0) + .3, zf + .1)], .24, "kawara_ridge", 10, True)
        blob(m, (0, bow(0) + .75, zf + .05), (.6, .6, .2), "kawara_ridge", 10, 6)
        blob(m, (0, bow(0) - 1.05, zf), (.8, .42, .12), "gold", 12, 6)
        for s in (-1, 1):
            blob(m, (s * 2.9, bow(2.9) - .65, zf + .02), (.55, .2, .1), "gold", 10, 5)
        # The hanging curtain, crest left as a plain ring (invented, not the house's own).
        for i in range(24):
            a, b = -5.5 + 11 * i / 24, -5.5 + 11 * (i + 1) / 24
            za, zb = 28.1 + .12 * math.sin(i * 1.9), 28.1 + .12 * math.sin((i + 1) * 1.9)
            ya, yb = 3.6 + .9 * abs(a) / 5.5 * 0, 3.6
            m.face([(a, ya, za), (b, yb, zb), (b, 5.2, zb), (a, 5.2, za)], "cloth_purple")
            m.face([(b, yb, zb), (a, ya, za), (a, 5.2, za), (b, 5.2, zb)], "cloth_purple")
        for x in (-2.8, 2.8):
            for r0, r1 in ((.52, .62), (0.0, .2)):
                N = 20
                for i in range(N):
                    a, b = TAU * i / N, TAU * (i + 1) / N
                    q = [(x + r0 * math.cos(a), 4.4 + r0 * math.sin(a), 28.26), (x + r1 * math.cos(a), 4.4 + r1 * math.sin(a), 28.26), (x + r1 * math.cos(b), 4.4 + r1 * math.sin(b), 28.26), (x + r0 * math.cos(b), 4.4 + r0 * math.sin(b), 28.26)]
                    m.face(q if r0 else q[:3], "cloth_white")
        for i in range(9):
            x = -4.4 + 1.1 * i
            k.lit.lathe((x, 5.95, 28.3), [(.12, 0), (.25, .1), (.28, .32), (.25, .54), (.12, .64)], 10, "lit_lantern")
        for i in range(3):
            m.box((-5.6 - .3 * (2 - i), 0, 22.5), (5.6 + .3 * (2 - i), .15 * (i + 1), 28.0 + .35 * (2 - i)), "granite_grey", "db")
        # The drum turret above the porch: cloth-wrapped, spears across the front.
        m.box((-1.6, 9.0, 24.2), (1.6, 10.9, 26.6), "cloth_purple")
        m.box((-1.75, 10.9, 24.05), (1.75, 11.05, 26.75), "wood")
        for s in (-1, 1):
            m.beam((-2.3, 9.4 + .5 * (s > 0), 26.75), (2.3, 9.9 - .5 * (s > 0) + .4, 26.75), .06, .06, "wood")
        m.lathe((0, 9.95, 26.62), [], 3, "cloth_white")
        m.box((-1.7, 8.4, 24.1), (1.7, 9.0, 26.7), "wood")
    # The long low front: tiled eave, picture boards, ticket windows.
    for x0, x1 in ((-31, -PW - .2), (PW + .2, 31)):
        pent_roof(k, x0, x1, 24.6 if abs(x0 + x1) < 60 else 22, 28.2, 3.9, 5.2)
        w = Wall([(x0, 26.6), (x1, 26.6)])
        L = x1 - x0
        n = 9
        w.facade(k, 0, L, 0, 3.8, WH, [win(L * i / n + .35, L * (i + 1) / n - .35, .9, 3.2, glass="lit_paper", bars=(5, 3)) for i in range(n)])
        if not far:
            w.box(m, 0, L, 0, .6, 0, .1, "granite_grey")
            for i in range(n + 1):
                u = min(max(L * i / n, .15), L - .15)
                w.box(m, u - .12, u + .12, 0, 3.8, 0, .16, "wood")
    # Low side houses with their own roofs, and the plain bulk of the hall behind.
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 21.0, sx * 31.0))
        w = Wall([(x0, 24.0), (x1, 24.0)])
        w.facade(k, 0, 10, 3.8, 10.4, WH, [win(1.2 + 3.1 * i, 3.0 + 3.1 * i, 6.2, 8.4) for i in range(3)])
        s = Wall([(sx * 31, 24), (sx * 31, -26)] if sx > 0 else [(-31, -26), (-31, 24)])
        s.facade(k, 0, 50, 0, 10.4, WH, [win(3 + 6 * i, 5.4 + 6 * i, y, y + 2) for i in range(8) for y in (1.6, 6.2)])
        m.flat([(x0, 24), (x1, 24), (x1, -26), (x0, -26)], 10.4, "concrete")
        pent_roof(k, x0, x1, 22.0, 25.5, 10.2, 12.0)
    hall = Wall(rect_path(-24, -12, 24, 10), True)
    hall.rect(m, 0, hall.length, 8, 19.0, 0, WH)
    m.flat(hall.outline(), 19.0, "concrete")
    fly = Wall(rect_path(-24, -30, 24, -12), True)
    fly.facade(k, 0, fly.length, 0, 23.0, WH, [win(70 + 6 * i, 72 + 6 * i, 2 + 4 * f, 4 + 4 * f, minor=True, lit=.3) for i in range(7) for f in range(4)])
    m.flat(fly.outline(), 23.0, "concrete")
    m.box((-31, 0, -30), (-24, 9, -26), WH, "d")
    m.box((24, 0, -30), (31, 9, -26), WH, "d")
    if not far:
        for y, w in ((19.0, hall), (23.0, fly)):
            w.box(m, 0, w.length, y - .5, y + .4, -.3, .25, WH)
        for x in (-14, -5, 5, 14):
            m.box((x - 1.5, 19, -4), (x + 1.5, 20.6, 0), "steel_grey", "d")
    INFO["kabuki_theatre"] = dict(
        what="The kabuki theatre, white plaster under great tiled gables (the house of 1951)", footprint=[62, 60], outline=[[-31, 30], [31, 30], [31, -30], [-31, -30]], height=23, roof=21.5,
        place=dict(x=272, z=194, yaw=-53, sure="surveyed front line, middle estimated"),
        signs=[dict(name="banners", at=[[-9.9, 9.2, 26.4], [9.9, 9.2, 26.4]], size=[1.4, 6.1], note="upright lettering on the white field"),
               dict(name="picture boards", at=[0, 2.0, 26.7], note="nine lit paper panels each side of the porch")])
    return k


# =============================================================================
# The temple at Tsukiji (1934): Indian vault, stone-faced, green copper.
# =============================================================================
def vault(k, c, R, z0, z1, y, tip, thick, detail, legs=0.0):
    """A half-barrel with a pointed crown, its round end facing +z. c: x of the middle."""
    m = k.main
    n = 8 if k.far else detail

    def P(r, i):  # from the right foot over the crown to the left foot
        a = math.pi * i / n
        e = max(0, 1 - abs(i - n / 2) / (n * .12)) ** 1.6 * tip
        return (c + r * math.cos(a), y + legs + r * math.sin(a) + e * r / R)
    roof = [(c + R, y)] * bool(legs) + [P(R, i) for i in range(n + 1)] + [(c - R, y)] * bool(legs)
    k0 = 0.0
    for a, b in zip(roof, roof[1:]):
        L = math.dist(a, b)
        m.face([(a[0], a[1], z1), (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1)], "copper", [(z1, k0), (z0, k0), (z0, k0 + L), (z1, k0 + L)])
        k0 += L
    # The stone face, stepped inward ring by ring to a sunk tympanum.
    rings = [(R + .25, 0.0), (R + .25, .35), (R * .90, .35), (R * .90, .1), (R * .80, .1), (R * .80, -.25), (R * .68, -.25), (R * .68, -.6)]
    if k.far:
        rings = [(R + .2, 0), (R + .2, .3), (R * .72, .3), (R * .72, -.5)]
    prof = lambda r: [(c + r, y)] * bool(legs) + [P(r, i) for i in range(n + 1)] + [(c - r, y)] * bool(legs)
    for (r0, w0), (r1, w1) in zip(rings, rings[1:]):
        A, B = prof(r0), prof(r1)
        for i in range(len(A) - 1):
            m.face([(*A[i], z1 + w0), (*A[i + 1], z1 + w0), (*B[i + 1], z1 + w1), (*B[i], z1 + w1)], "trim_temple")
    T = prof(rings[-1][0])
    m.face([(*p, z1 + rings[-1][1]) for p in T], "temple_stone")
    m.face([(*p, z0) for p in roof][::-1], "temple_stone")
    return P


def stupa_tower(k, x, z, y, s):
    """A bell-shaped tower on a square base."""
    m = k.main
    n = 8 if k.far else 24
    m.box((x - 3.6 * s, y, z - 3.6 * s), (x + 3.6 * s, y + 1.2 * s, z + 3.6 * s), "trim_temple", "d")
    m.box((x - 3.1 * s, y + 1.2 * s, z - 3.1 * s), (x + 3.1 * s, y + 2.9 * s, z + 3.1 * s), "temple_stone", "d")
    m.lathe((x, y + 2.9 * s, z), [(a * s, b * s) for a, b in ((3.1, 0), (3.1, .35), (2.6, .5), (2.6, .9), (2.75, 1.0), (2.75, 1.25), (2.3, 1.4))], 8 if k.far else 16, "trim_temple")
    m.lathe((x, y + 4.3 * s, z), [(a * s, b * s) for a, b in ((2.3, 0), (2.2, 1.0), (2.05, 2.4), (1.75, 3.6), (1.2, 4.5), (.75, 4.9), (.9, 5.1), (.9, 5.4), (.5, 5.6))], n, "temple_stone")
    m.lathe((x, y + 9.9 * s, z), [(a * s, b * s) for a, b in ((.5, 0), (.62, .3), (.3, .7), (.5, .95), (.24, 1.3), (.36, 1.5), (.12, 1.9), (.05, 3.0), (0, 3.1))], 6 if k.far else 14, "copper")
    if k.far:
        return
    for i in range(4):  # an arched opening each way, a small stupa on each corner
        d = [(0, 1), (1, 0), (0, -1), (-1, 0)][i]
        w = Wall([(x + d[0] * 2.35 * s - d[1] * -1 * -.95 * s, z + d[1] * 2.35 * s - d[0] * .95 * s * -1), (x + d[0] * 2.35 * s + d[1] * .95 * s, z + d[1] * 2.35 * s - d[0] * .95 * s)])
        w.facade(k, 0, w.length, y + 4.4 * s, y + 7.6 * s, "trim_temple", [dict(at=(.4 * s, w.length - .4 * s, y + 4.7 * s, y + 7.3 * s), shape="ogee", depth=.3, glass="lacquer_black", frame=None)])
        w.box(m, 0, w.length, y + 7.6 * s, y + 7.8 * s, -1.0 * s, .15, "trim_temple")
        for u, e in ((0, 0), (w.length, 0)):
            p = w.P(u, 0)
            m.beam((p[0], y + 4.3 * s, p[2]), (p[0], y + 7.7 * s, p[2]), .22 * s, .22 * s, "trim_temple")
        q = [(1, 1), (1, -1), (-1, -1), (-1, 1)][i]
        m.lathe((x + q[0] * 2.75 * s, y + 2.9 * s, z + q[1] * 2.75 * s), [(a * s, b * s) for a, b in ((.42, 0), (.42, .2), (.36, .3), (.33, .7), (.16, 1.0), (.2, 1.1), (.05, 1.5), (0, 1.7))], 10, "trim_temple")


def lion(k, x, y, z, s, mat="trim_temple"):
    """A seated stone beast with folded wings, looking +z."""
    m = k.main
    b = lambda c, r, n=10, q=6: blob(m, (x + c[0] * s, y + c[1] * s, z + c[2] * s), tuple(v * s for v in r), mat, n, q)
    b((0, .55, -.35), (.42, .55, .55))
    b((0, .85, .05), (.38, .62, .40))
    b((0, 1.45, .20), (.42, .40, .38), 12, 7)
    b((0, 1.38, .52), (.22, .20, .22))
    for i in range(9):  # mane
        a = math.pi * (-.15 + 1.3 * i / 8)
        b((.40 * math.cos(a), 1.45 + .38 * math.sin(a), .12), (.13, .13, .16), 6, 4)
    for sx in (-1, 1):
        m.tube([(x + sx * .24 * s, y + .9 * s, z + .30 * s), (x + sx * .26 * s, y + .06 * s, z + .42 * s)], [.13 * s, .11 * s], mat, 8, True)
        b((sx * .26, .09, .52), (.14, .10, .20), 8, 4)
        b((sx * .38, .25, -.05), (.17, .22, .42), 8, 5)
        b((sx * .30, 1.80, .10), (.09, .13, .06), 6, 4)
        for i in range(4):
            m.beam((x + sx * .36 * s, y + (.95 - .1 * i) * s, z + (.05 - .08 * i) * s), (x + sx * .52 * s, y + (1.45 - .24 * i) * s, z + (-.62 - .06 * i) * s), .06 * s, .17 * s, mat, caps=True)


def tsukiji_temple(far):
    k = Kit("tsukiji_temple", far, 34)
    m = k.main
    ST, TR = "temple_stone", "trim_temple"
    # Middle block 36 wide; wings out to 87; the hall runs back behind.
    ZF, HB, POD = 21.0, 16.4, 4.8
    corn = [(0, 0), (.2, .1), (.3, .45), (.65, .6), (.8, .95), (.8, 1.2), (.2, 1.3), (0, 1.3)]
    mid = Wall([(-18, -34), (-18, 13), (-14, 13), (-14, 17), (14, 17), (14, 13), (18, 13), (18, -34)])
    u = mid.s  # corners
    ops = []
    for a in (u[3] + 1.4, u[4] - 6.6):  # great windows beside the porch
        ops.append(dict(at=(a + .4, a + 4.8, 6.6, 12.6), shape="ogee", depth=.7, bars=(4, 5), lit=.9, glow=["lit_dim", "lit_warm"], frame="bronze"))
        ops.append(dict(at=(a + 1.6, a + 3.6, 1.4, 3.2), depth=.4, bars=(2, 1), lit=.4))
    for a in (u[1] + .9, u[5] + .9):
        ops.append(dict(at=(a, a + 2.2, 6.8, 11.4), shape="ogee", depth=.5, bars=(2, 4), lit=.6, glow=["lit_dim"], frame="bronze"))
    for s0 in (0, u[6]):  # the hall's sides
        for i in range(8):
            a = s0 + 3 + 5.4 * i
            ops.append(dict(at=(a, a + 2.6, 11.6, 14.6), shape="ogee", depth=.4, bars=(2, 2), lit=.5, glow=["lit_dim"], frame="bronze"))
    # The doors behind the porch: three, tall.
    for i in range(3):
        c = u[3] + 14 + 4.4 * (i - 1)
        ops.append(dict(at=(c - 1.55, c + 1.55, POD + .1, POD + 5.8), shape="ogee", depth=1.0, bars=(4, 4), glass="lit_warm", frame="wood", bar=.1))
    mid.facade(k, 0, mid.length, 0, HB, ST, ops)
    plan = mid.outline()
    m.flat(plan, HB, "concrete")
    m.face([(18, 0, -34), (-18, 0, -34), (-18, HB, -34), (18, HB, -34)], ST)
    if far:
        mid.box(m, 0, mid.length, HB - .9, HB + .9, -.6, .7, TR)
        mid.box(m, 0, mid.length, POD - .5, POD, 0, .35, TR)
    else:
        mid.moulding(m, 0, mid.length, HB - 1.3, corn, TR)
        mid.box(m, 0, mid.length, HB, HB + 1.5, -.5, -.1, ST)
        mid.moulding(m, 0, mid.length, POD - .7, [(0, 0), (.25, .1), (.35, .35), (.35, .6), (0, .7)], TR)
        mid.box(m, 0, mid.length, 0, .7, 0, .3, TR)
        L = mid.length
        s = u[1]
        while s < u[6]:  # brackets under the cornice; a rail of small arches on the parapet
            mid.box(m, s + .1, s + .42, HB - 1.6, HB - .7, 0, .55, TR)
            mid.box(m, s + .1, s + .5, HB + .2, HB + 1.2, -.1, .02, TR)
            s += .9
        mid.box(m, u[1], u[6], HB + 1.5, HB + 1.75, -.65, .1, TR)
        for a in (u[2] + .6, u[3] + .6, u[3] + 7.0, u[4] - 7.0, u[4] - .6, u[5] + .6, u[2] - .6, u[5] - .6 + 0):  # eight-sided columns with cushion heads
            p = mid.P(a, 0, .25)
            m.lathe((p[0], POD, p[2]), [(.75, 0), (.75, .5), (.5, .8), (.46, 5.0), (.6, 5.15), (.6, 5.4), (.46, 5.5), (.44, 8.6), (.7, 9.0), (.85, 9.5), (.6, 9.8), (.9, 10.1), (.9, 10.3)], 8, TR, math.pi / 8, TAU + math.pi / 8)
        for i in range(8):  # buttress strips down the sides
            for s0 in (0, u[6]):
                mid.box(m, s0 + 1.2 + 5.4 * i, s0 + 2.0 + 5.4 * i, 0, HB - 1.3, 0, .4, TR)
    # Porch: four columns, flat beam, and a small vault of its own over the middle.
    zp = 23.5
    m.box((-9.6, 0, 17), (9.6, POD, zp), ST, "db")
    m.flat([(-9.6, zp), (9.6, zp), (9.6, 17), (-9.6, 17)], POD + .01, "paving")
    for x in (-8.6, -4.3, 4.3, 8.6):
        prof = [(.8, 0), (.8, .5), (.55, .8), (.5, 4.6), (.75, 4.9), (.55, 5.1), (.95, 5.7), (.95, 6.1)]
        m.lathe((x, POD, zp - 1.0), prof if not far else [(.6, 0), (.6, 6.1)], 8, TR, math.pi / 8, TAU + math.pi / 8)
        if not far:
            m.box((x - 1.5, POD + 6.1, zp - 1.5), (x + 1.5, POD + 6.5, zp - .5), TR)
    m.box((-9.9, POD + 6.5, 17), (9.9, POD + 8.2, zp), ST, "b")
    pw = Wall([(-9.9, 17), (-9.9, zp), (9.9, zp), (9.9, 17)])
    pw.moulding(m, 0, pw.length, POD + 7.4, [(a * .8, b * .8) for a, b in corn], TR) if not far else None
    vault(k, 0, 3.6, 15, zp + .1, POD + 8.2, .9, .4, 24, .5)
    m.lathe((0, POD + 8.2 + 5.0, zp - .1), [(.25, 0), (.35, .25), (.15, .5), (.05, 1.4), (0, 1.5)], 8, "copper")
    # The great stair with its curling walls and four stone beasts.
    n = 6 if far else 26
    run = 9.4
    for i in range(n):
        y = POD * (1 - i / n)
        m.box((-6.4, 0, zp + run * i / n), (6.4, y, zp + run * (i + 1) / n), "granite_grey", "dblr")
    for sx in (-1, 1):
        prof = [(zp, POD + 1.1), (zp + 1.5, POD + .9), (zp + 4, POD - .9), (zp + 7, 2.1), (zp + 9, 1.3), (zp + 10.4, 1.25)]
        x0, x1 = sorted((sx * 6.4, sx * 7.3))
        side_ = [(z, 0) for z in (zp, zp + 10.4)] + [(z, y) for z, y in prof[::-1]]
        m.face([(x1, y, z) for z, y in side_][::-1], ST)
        m.face([(x0, y, z) for z, y in side_], ST)
        for (z0, y0), (z1, y1) in zip(prof, prof[1:]):
            m.face([(x0, y1, z1), (x1, y1, z1), (x1, y0, z0), (x0, y0, z0)], TR)
        m.face([(x0, 0, zp + 10.4), (x1, 0, zp + 10.4), (x1, 1.25, zp + 10.4), (x0, 1.25, zp + 10.4)], TR)
        for x, y, z, s in ((sx * 6.85, 1.25, zp + 9.6, 1.0), (sx * 6.85, POD + 1.05, zp + .5, .85)):
            if not far:
                m.cbox((x, y, z), (1.1, .35, 1.6), TR)
                lion(k, x, y + .35, z, s)
    # The great vault over the middle.
    P = vault(k, 0, 8.3, -26, 13.6, HB + 1.0, 1.9, .6, 40, 1.6)
    yv = HB + 1.0 + 1.6
    if not far:
        for i in range(17):  # ribs of the lotus fan on its face
            a = math.pi * (i + .5) / 17
            p0, p1 = (2.4 * math.cos(a), yv + 2.4 * math.sin(a), 13.15), (5.5 * math.cos(a), yv + 5.5 * math.sin(a), 13.15)
            m.beam(p0, p1, .3, .3, TR, (0, 0, 1))
            blob(m, p1, (.42, .42, .16), TR, 8, 4)
        for i in range(9):  # a lotus in low relief at its heart
            a = math.pi * i / 8
            blob(m, (1.25 * math.cos(a), yv + .35 + 1.25 * math.sin(a), 13.1), (.55 + .3 * abs(math.sin(a)), .45 + .5 * math.sin(a), .22), TR, 8, 5)
        blob(m, (0, yv + .7, 13.15), (.7, .7, .3), TR, 12, 6)
        m.box((-8.8, HB + .2, 12.6), (8.8, yv - 1.5, 14.0), TR)
        for sx in (-1, 1):
            m.lathe((sx * 10.0, HB + 1.5, 13.4), [(.8, 0), (.8, .5), (.65, .7), (.6, 1.6), (.3, 2.1), (.4, 2.3), (.1, 3.0), (0, 3.4)], 14, TR)
        for z in (9, 3.4, -2.2, -7.8, -13.4, -19, -24.6):  # little finials along the ridge
            m.lathe((0, yv + 8.3 + 1.75, z), [(.22, 0), (.3, .2), (.1, .45), (.2, .65), (.04, 1.3), (0, 1.35)], 8, "copper")
    m.lathe((0, yv + 9.9, 13.2), [(.5, 0), (.75, .35), (.35, .8), (.6, 1.1), (.28, 1.6), (.42, 1.85), (.14, 2.4), (.07, 4.5), (0, 4.9)], 6 if far else 16, "copper")
    # Wings: two floors, square windows between short columns, and the bell and drum towers.
    HW = 10.6
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 18.0, sx * 43.5))
        w = Wall([(x0, -6), (x0, 11), (x1, 11), (x1, -6)])
        a = 17.0
        ops, porch = [], a + (25.5 - 13.5 if sx < 0 else 13.5)
        for i in range(7):
            c = a + 1.85 + 3.63 * i
            ops.append(dict(at=(c - 1.05, c + 1.05, 5.9, 8.5), shape="ogee" if i % 2 == 0 else "rect", depth=.45, bars=(3, 3), lit=.35, frame="frame_dark"))
            if abs(c - porch) > 3.1:
                ops.append(dict(at=(c - .85, c + .85, 1.7, 3.6), depth=.35, bars=(2, 2), lit=.25, frame="frame_dark"))
        ops.append(dict(at=(porch - 1.4, porch + 1.4, .3, 3.5), depth=.8, bars=(4, 1), glass="lit_warm", frame="wood"))
        for e in (0, a + 25.5):
            for i in range(3):
                ops.append(dict(at=(e + 2.2 + 5 * i, e + 4.2 + 5 * i, 5.9, 8.5), depth=.4, bars=(3, 3), lit=.3))
        w.facade(k, 0, w.length, 0, HW, ST, ops)
        m.flat([(x0, 11), (x1, 11), (x1, -6), (x0, -6)], HW, "concrete")
        m.face([(x1, 0, -6), (x0, 0, -6), (x0, HW, -6), (x1, HW, -6)], ST)
        if far:
            w.box(m, 0, w.length, HW - .6, HW + .6, -.4, .5, TR)
            w.box(m, 0, w.length, 4.3, 4.8, 0, .3, TR)
        else:
            w.moulding(m, 0, w.length, HW - 1.1, [(p * .85, q * .85) for p, q in corn], TR)
            w.box(m, 0, w.length, HW, HW + .9, -.45, -.05, ST)
            w.moulding(m, 0, w.length, 4.3, [(0, 0), (.22, .1), (.3, .3), (.3, .5), (0, .6)], TR)
            w.box(m, 0, w.length, 0, .8, 0, .28, TR)
            for i in range(8):
                p = w.P(min(max(a + 3.63 * i + .03, a + .4), a + 25.1), 0, .15)
                m.lathe((p[0], 4.9, p[2]), [(.45, 0), (.45, .3), (.32, .5), (.3, 3.4), (.48, 3.7), (.48, 4.0), (.36, 4.2), (.55, 4.6)], 8, TR, math.pi / 8, TAU + math.pi / 8)
            s = a
            while s < a + 25.4:
                w.box(m, s + .1, s + .4, HW - 1.35, HW - .6, 0, .45, TR)
                s += .85
        # Small porch with its own copper vault.
        px = w.P(porch, 0)[0]
        for s in (-1, 1):
            m.box((px + s * 2.3 - .4, 0, 11), (px + s * 2.3 + .4, 3.6, 13.6), ST, "db")
        m.box((px - 2.9, 3.6, 11), (px + 2.9, 4.1, 13.8), TR, "b")
        vault(k, px, 2.3, 11, 13.8, 4.1, .4, .3, 18)
        stupa_tower(k, sx * 36.0, 4.0, HW, 1.0)
    INFO["tsukiji_temple"] = dict(
        what="The Buddhist temple at Tsukiji: Indian vault, bell and drum towers, stone facing and green copper (1934)", footprint=[87, 68], outline=[[-43.5, 11], [-18, 11], [-18, 13], [-14, 17], [-7.3, 33.9], [7.3, 33.9], [14, 17], [18, 13], [18, 11], [43.5, 11], [43.5, -6], [18, -6], [18, -34], [-18, -34], [-18, -6], [-43.5, -6]], height=34, roof=HB,
        place=dict(x=654.9, z=561.3, yaw=-135.7, sure="surveyed"), notes=["Leave the forecourt open: a paved yard of about 87 x 60 m in front."])
    return k


# =============================================================================
# The lifting bridge over the Sumida (1940; it still opened in 1964).
# =============================================================================
def lift_bridge(far):
    k = Kit("lift_bridge", far, 40)
    k.floor = None
    m = k.main
    G, GR = "steel_grey", "granite_grey"
    XL, XP, XE = 25.8, 37.0, 123.0  # half the opening span; back of the pier; the shore
    ROAD, WALK = 8.4, 12.4  # half-widths: carriageway, outside of the footways
    WATER = -5.5
    # --- The arch spans.
    RISE, n = 13.0, 14
    for sx in (-1, 1):
        X = lambda t: sx * (XP + (XE - XP) * t)
        Yb = lambda t: -1.0 + (RISE + 1.0) * 4 * t * (1 - t)  # underside of the rib
        deep = lambda t: 1.7 + 1.9 * abs(2 * t - 1) ** 2.2
        a, b = sorted((X(0), X(1)))
        m.box((a, -.35, -ROAD), (b, 0, ROAD), "asphalt", "dlr")
        m.box((a, -.7, -WALK), (b, -.35, WALK), "concrete")
        for s in (-1, 1):
            z0, z1 = sorted((s * (ROAD + 1.35), s * WALK))
            m.box((a, -.35, z0), (b, .18, z1), "paving", "d")
            zr = s * (ROAD + .75)
            N = 10 if far else 28
            for i in range(N):
                t0, t1 = i / N, (i + 1) / N
                p = [(X(t0), Yb(t0)), (X(t1), Yb(t1)), (X(t1), Yb(t1) + deep(t1)), (X(t0), Yb(t0) + deep(t0))]
                if sx < 0:
                    p = [p[1], p[0], p[3], p[2]]
                for zz, fl in ((zr + .45, False), (zr - .45, True)):
                    q = [(x, y, zz) for x, y in p]
                    m.face(q[::-1] if fl else q, G)
                m.face([(p[3][0], p[3][1], zr + .55), (p[2][0], p[2][1], zr + .55), (p[2][0], p[2][1], zr - .55), (p[3][0], p[3][1], zr - .55)], G)
                m.face([(p[0][0], p[0][1], zr - .55), (p[1][0], p[1][1], zr - .55), (p[1][0], p[1][1], zr + .55), (p[0][0], p[0][1], zr + .55)], G)
                if not far:  # flange lips and web stiffeners
                    for y in (0, 3):
                        o = p[y]
                        o2 = p[1 if y == 0 else 2]
                        for e in (-1, 1):
                            m.beam((o[0], o[1], zr + e * .5), (o2[0], o2[1], zr + e * .5), .12, .16, G)
                    for e in (-1, 1):
                        m.beam((p[0][0], p[0][1], zr + e * .47), (p[3][0], p[3][1], zr + e * .47), .1, .14, G)
            for i in range(1, n):  # hangers
                t = i / n
                y = Yb(t)
                if y > .8:
                    m.beam((X(t), -.4, zr), (X(t), y + .1, zr), .32, .42, G)
            m.box((a, -1.9, zr - .4), (b, -.35, zr + .4), G)  # the tie
            r = Wall([(a, s * (WALK - .15)), (b, s * (WALK - .15))])
            if far:
                r.box(m, 0, r.length, .18, 1.2, -.05, .05, G)
            else:
                railing(m, r, 0, r.length, .18, 1.05, G, .45, 0, 2, .06)
                r.box(m, 0, r.length, 1.2, 1.3, -.09, .09, G)
                kr = Wall([(a, s * ROAD), (b, s * ROAD)])
                kr.box(m, 0, kr.length, -.0, .3, -.15, .15, GR)
                for i in range(n):  # lamp standards on the parapet
                    if i % 3 == 1:
                        x = X((i + .5) / n)
                        m.lathe((x, .18, s * (WALK - .4)), [(.22, 0), (.22, .4), (.1, .6), (.07, 4.2), (.14, 4.3)], 8, "bronze")
                        k.lit.lathe((x, 4.48, s * (WALK - .4)), [(.1, 0), (.28, .2), (.28, .45), (0, .7)], 10, "lit_warm")
        # Between the ribs overhead: struts and crosses, high enough for a tram and its wires.
        idx = [i for i in range(n + 1) if Yb(i / n) > 6.2]
        for i in idx:
            y = Yb(i / n) + .6
            m.beam((X(i / n), y, -ROAD - .75), (X(i / n), y, ROAD + .75), .5, .7, G)
            if i + 1 in idx and not far:
                y1 = Yb((i + 1) / n) + .6
                for e in (-1, 1):
                    m.beam((X(i / n), y, -e * (ROAD + .7)), (X((i + 1) / n), y1, e * (ROAD + .7)), .25, .3, G)
        if not far:  # floor beams, stringers and brackets under the footways
            for i in range(n * 2 + 1):
                x = X(min(max(i / (2 * n), .004), .996))
                m.beam((x, -1.25, -ROAD - .7), (x, -1.25, ROAD + .7), .35, 1.1, G)
                for s in (-1, 1):
                    m.beam((x, -1.5, s * (ROAD + 1.1)), (x, -.8, s * (WALK - .1)), .16, .3, G)
            for z in (-6, -3, 0, 3, 6):
                m.beam((a, -.95, z), (b, -.95, z), .25, .5, G)
        # Shore end.
        a, b = sorted((sx * XE, sx * (XE + 2.5)))
        m.box((a - .5, WATER - 4, -WALK - 1), (b, -.36, WALK + 1), GR, "d")
        for s in (-1, 1):
            m.box((a, -.36, s * WALK - .9), (b, 2.6, s * WALK + .9), GR, "d")
            m.lathe(((a + b) / 2, 2.6, s * WALK), [(1.1, 0), (1.1, .25), (.5, .5), (.45, .9), (0, 1.1)], 8 if far else 16, GR)

        # --- The great pier with its round noses, and the two keepers' houses.
        a, b = sorted((sx * XL, sx * XP))
        c = (a + b) / 2
        hw = (b - a) / 2
        out = Wall(arc(c, 13.2, hw, 4.6, -90, 90, 6 if far else 16) + arc(c, -13.2, hw, 4.6, 90, 270, 6 if far else 16), True)
        out.rect(m, 0, out.length, WATER - 4, -.4, 0, GR)
        out.box(m, 0, out.length, WATER - 4, WATER + .8, 0, .9, "concrete")
        m.flat(out.outline(), -.4, "concrete")
        out.box(m, 0, out.length, -1.0, -.4, 0, .45, GR)
        for z0, z1 in ((13.2 - 4.4, 18.0), (-18.0, -13.2 + 4.4)):  # stone parapet round each nose
            pts = arc(c, 13.2, hw - .25, 4.35, -90, 90, 6 if far else 16) if z0 > 0 else arc(c, -13.2, hw - .25, 4.35, 90, 270, 6 if far else 16)
            w = Wall(pts)
            w.box(m, 0, w.length, -.4, 1.05, -.35, 0, GR)
            if not far:
                w.box(m, 0, w.length, 1.05, 1.22, -.42, .08, GR)
                q = .4
                while q < w.length:
                    out_ = w.P(q, 0)
                    w.box(m, q, q + .35, -1.35, -.95, .0, .55, GR)
                    q += .8
        m.box((a, -.4, ROAD), (b, .18, 13.3), "paving", "db")
        m.box((a, -.4, -13.3), (b, .18, -ROAD), "paving", "df")
        back0, back1 = sorted((sx * 31.4, sx * XP))
        m.box((back0, -.4, -ROAD), (back1, 0, ROAD), "asphalt", "d")
        for s in (-1, 1):
            hx0, hx1 = sorted((sx * 31.2, sx * 36.4))
            z0, z1 = sorted((s * 9.9, s * 14.9))
            H = 9.6
            w = Wall(rect_path(hx0, z0, hx1, z1), True)
            ops = []
            for i in range(4):
                u0, l = w.s[i], w.s[i + 1] - w.s[i]
                for j in (-1, 1):
                    x = u0 + l / 2 + j * .95
                    ops.append(dict(at=(x - .65, x + .65, 5.4, 7.6), shape="arch", rise=.45, depth=.3, bars=(2, 2), lit=.6, frame="frame_white"))
                if i in (1, 3):  # the footway runs through the ground floor
                    ops.append(dict(at=(u0 + 1.1, u0 + l - 1.1, .19, 3.3), depth=.5, glass="lacquer_black", frame=None))
                else:
                    ops.append(dict(at=(u0 + l / 2 - .4, u0 + l / 2 + .4, 1.4, 2.6), depth=.3, bars=(1, 1), lit=.5, frame="frame_white"))
            w.facade(k, 0, w.length, -.4, H, GR, ops)
            m.flat(w.outline(), H, "concrete")
            if far:
                w.box(m, 0, w.length, H - .5, H + .4, -.3, .35, GR)
            else:
                w.moulding(m, 0, w.length, H - .7, [(0, 0), (.15, .1), (.4, .4), (.4, .7), (0, .75)], GR)
                w.box(m, 0, w.length, H, H + .8, -.35, 0, GR)
                w.box(m, 0, w.length, 4.4, 4.7, 0, .14, GR)
                m.box((hx0 + .6, H, z0 + .6), (hx1 - .6, H + .5, z1 - .6), "brick", "d")
                # Real passage: the dark panel is a cut-through lined in stone.
                for f in (0, 1):
                    p = w.P(w.s[1 + 2 * f] + 2.5, 3.0, -.6)
                    blob(k.lit, (p[0], 3.0, p[2]), (.14, .1, .14), "lit_warm", 8, 4)
                # Traffic signal and siren.
                xx = sx * 31.0
                m.beam((xx, 5.0, s * 9.6), (xx, 5.0, s * 8.2), .1, .1, "steel_dark")
                m.box((xx - .2, 4.4, s * 8.4 - .18), (xx + .2, 5.4, s * 8.4 + .18), "steel_dark")
                blob(k.lit, (xx + sx * .22, 5.15, s * 8.4), (.08, .12, .12), "lit_red", 8, 4)
    # --- The two leaves: each its own part, hinged at the pier.
    PIV = 28.6
    for name, sx in (("leaf_w", -1), ("leaf_e", 1)):
        L = k.part(name, (sx * PIV, -1.1, 0.0))
        x_in, x_out = sx * .04, sx * 31.35
        a, b = sorted((x_in, x_out))
        L.box((a, -.3, -ROAD), (b, 0, ROAD), "asphalt")
        L.box((a, -.45, -ROAD - .1), (b, -.3, ROAD + .1), G)
        for s in (-1, 1):
            z0, z1 = sorted((s * (ROAD + .5), s * WALK))
            f0, f1 = sorted((x_in, sx * XL))
            L.box((f0, -.2, z0), (f1, .18, z1), "paving")
            r = Wall([(f0, s * (WALK - .15)), (f1, s * (WALK - .15))])
            if far:
                r.box(L, 0, r.length, .18, 1.2, -.05, .05, G)
            else:
                railing(L, r, 0, r.length, .18, 1.05, G, .45, 0, 2, .06)
                r.box(L, 0, r.length, 1.2, 1.3, -.09, .09, G)
            kz0, kz1 = sorted((s * ROAD, s * (ROAD + .5)))
            L.box((a, -.3, kz0), (b, .32, kz1), G)
            for z in (s * 8.0, s * 3.0) if not far else (s * 8.0,):  # main girders, shallow at the tip, deep at the hinge
                N = 3 if far else 10
                D = lambda t: .9 + 2.7 * t ** 1.5
                for i in range(N):
                    t0, t1 = i / N, (i + 1) / N
                    q = [(sx * (.1 + 28.5 * t0), -.45), (sx * (.1 + 28.5 * t1), -.45)]
                    pts = [(q[0][0], q[0][1] - D(t0)), (q[1][0], q[1][1] - D(t1)), q[1], q[0]]
                    if sx < 0:
                        pts = [pts[1], pts[0], pts[3], pts[2]]
                    L.face([(x, y, z + .25) for x, y in pts], G)
                    L.face([(x, y, z - .25) for x, y in pts][::-1], G)
                    L.face([(pts[0][0], pts[0][1], z - .4), (pts[1][0], pts[1][1], z - .4), (pts[1][0], pts[1][1], z + .4), (pts[0][0], pts[0][1], z + .4)], G)
                    if not far:
                        for e in (-1, 1):
                            L.beam((pts[0][0], pts[0][1], z + e * .3), (pts[3][0], pts[3][1], z + e * .3), .1, .14, G)
        # The tail and its weight, inside the pier.
        a, b = sorted((sx * 29.6, sx * 31.3))
        L.box((a, -4.0, -7.6), (b, -.46, 7.6), "concrete")
        if not far:
            for i in range(11):  # cross girders, crosses between them, brackets for the footways
                t = (i + .1) / 10.2
                x = sx * (.3 + 28 * t)
                d = .7 + 1.8 * t ** 1.5
                L.beam((x, -.45 - d / 2, -7.8), (x, -.45 - d / 2, 7.8), .22, d, G)
                if i < 10:
                    x1 = sx * (.3 + 28 * (i + 1.1) / 10.2)
                    for z0, z1 in ((-7.8, -3), (-3, 3), (3, 7.8)):
                        L.beam((x, -1.0, z0), (x1, -1.0, z1), .14, .14, G)
                        L.beam((x, -1.0, z1), (x1, -1.0, z0), .14, .14, G)
                if abs(x) < XL:
                    for s in (-1, 1):
                        L.beam((x, -1.1, s * 8.2), (x, -.3, s * (WALK - .1)), .14, .26, G)
            for z in (-6, -4.5, -1.5, 0, 1.5, 4.5, 6):
                L.beam((x_in, -.62, z), (sx * 28.4, -.62, z), .16, .32, G)
            for z in (-2.2, -.75, .75, 2.2):  # tram rails
                p, q = sorted((x_in, x_out))
                L.box((p, 0, z - .035), (q, .012, z + .035), "rail", "d")
            if sx > 0:  # the arched frame that carried the tram wires over the gap
                pts = [(2.2, 0, -8.7), (2.2, 5.2, -8.7), (2.2, 6.3, -8.0), (2.2, 6.7, -6.8), (2.2, 6.7, 6.8), (2.2, 6.3, 8.0), (2.2, 5.2, 8.7), (2.2, 0, 8.7)]
                L.tube(pts, .22, G, 10)
    if not far:
        for z in (-2.2, -.75, .75, 2.2):
            for sx in (-1, 1):
                p, q = sorted((sx * 31.4, sx * XE))
                m.box((p, 0, z - .035), (q, .012, z + .035), "rail", "d")
    for sx in (-1, 1):  # lamps for ships
        for s in (-1, 1):
            blob(k.lit, (sx * XL, -1.6, s * 13.2), (.2, .25, .2), "lit_red", 6, 4)
    INFO["lift_bridge"] = dict(
        what="The double-leaf lifting bridge between two tied arches (1940)", footprint=[251, 36], outline=[[-125.5, 13.4], [125.5, 13.4], [125.5, -13.4], [-125.5, -13.4]], height=13,
        place=dict(x=892.2, z=1030.8, yaw=-53.1, sure="surveyed"),
        leaves=dict(axis="z", pivots=dict(leaf_w=[-PIV, -1.1, 0], leaf_e=[PIV, -1.1, 0]), open_degrees=70, seconds=70, turn=dict(leaf_w="+", leaf_e="-"), note="turn about +z, right-handed; leaf_e turns by minus the angle"),
        notes=["y = 0 is the road. The piers go down to -9.5: water is meant to lie at about -5.5.", "The bridge runs along x. Roadway 16.8 m between kerbs, two tram tracks, a footway each side.", "The keepers' ground-floor passages are painted black, not walkable; walkers pass between the house and the rib."])
    return k


# =============================================================================
# A bay of the brick railway viaduct (1910), and what goes under it.
# =============================================================================
def brick_viaduct(far):
    k = Kit("brick_viaduct", far, 10)
    k.bay = 5.0
    m = k.main
    HL, HWD, R, SP, RISE, RAIL = 5.0, 8.4, 4.0, 2.1, 2.75, 6.6  # half length, half width, half the arch, springing, rise, rail level
    n = 8 if far else 24
    pts = [(R * math.cos(math.pi * i / n), SP + RISE * math.sin(math.pi * i / n)) for i in range(n + 1)]  # right to left
    DECK = RAIL - .55
    for s in (1, -1):
        z = s * HWD
        F = lambda x, y, w=0.0: (s * x, y, z + s * w)
        # Piers and the wall over the arch.
        m.face([F(-HL, 0), F(-R, 0), F(-R, SP), F(-HL, SP)], "brick", [(-HL, 0), (-R, 0), (-R, SP), (-HL, SP)])
        m.face([F(R, 0), F(HL, 0), F(HL, SP), F(R, SP)], "brick", [(R, 0), (HL, 0), (HL, SP), (R, SP)])
        for a, b in ((-HL, -R), (R, HL)):
            m.face([F(a, SP), F(b, SP), F(b, DECK), F(a, DECK)], "brick", [(a, SP), (b, SP), (b, DECK), (a, DECK)])
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            m.face([F(x1, y1), F(x0, y0), F(x0, DECK), F(x1, DECK)], "brick", [(x1, y1), (x0, y0), (x0, DECK), (x1, DECK)])
        # Parapet and cornice.
        w = Wall([(-HL, HWD), (HL, HWD)] if s > 0 else [(HL, -HWD), (-HL, -HWD)])
        w.box(m, 0, 10, DECK, 7.3, -.45, 0, "brick", ends=False, bottom=False)
        w.box(m, 0, 10, 7.3, 7.5, -.55, .12, "granite_grey", ends=False)
        w.box(m, 0, 10, 5.75, 6.0, 0, .22, "granite_grey", ends=False)
        if not far:
            for i in range(40):  # brick teeth under the cornice
                if i % 2 == 0:
                    w.box(m, .25 * i, .25 * i + .23, 5.45, 5.75, 0, .14, "brick", bottom=True, top=False)
            w.box(m, 0, 10, 5.33, 5.45, 0, .07, "brick", ends=False)
            # The arch ring: three rows of headers standing proud, stone springers and key.
            N = 44
            for i in range(N):
                a, b = math.pi * i / N, math.pi * (i + 1) / N
                e = lambda t, r, wd: F((R + r) * math.cos(t), SP + (RISE + r) * math.sin(t), wd)
                m.face([e(a, 0, .09), e(a, .7, .09), e(b, .7, .09), e(b, 0, .09)], "brick", [(0, R * a), (.7, R * a), (.7, R * b), (0, R * b)])
                m.face([e(a, .7, .09), e(a, .7, 0), e(b, .7, 0), e(b, .7, .09)], "brick")
                m.face([e(b, 0, .09), e(b, 0, 0), e(a, 0, 0), e(a, 0, .09)], "brick")
            q = [(-.22, SP + RISE - .05), (.22, SP + RISE - .05), (.32, SP + RISE + .85), (-.32, SP + RISE + .85)]
            m.face([F(x, y, .2) for x, y in q], "granite_grey")
            for i in range(4):
                a, b = q[i], q[(i + 1) % 4]
                m.face([F(*b, .2), F(*a, .2), F(*a, 0), F(*b, 0)], "granite_grey")
            for u0, u1 in ((0, 1.08), (8.92, 10)):
                w.box(m, u0, u1, SP - .3, SP + .02, 0, .16, "granite_grey", True)
                w.box(m, u0, u1, 0, .55, 0, .14, "granite_grey", True)
            # A stone roundel on the half pier at each end, so two bays make a whole one.
            for c, a0, a1 in ((-HL, -90, 90), (HL, 90, 270)):
                M = 12
                for r0, r1, w0, w1 in ((.62, .62, 0, .16), (.62, .46, .16, .16), (.46, .40, .16, .08), (.40, 0, .08, .08)):
                    for i in range(M):
                        t0, t1 = math.radians(a0 + (a1 - a0) * i / M), math.radians(a0 + (a1 - a0) * (i + 1) / M)
                        e = lambda t, r, wd: F(c + r * math.cos(t), 4.25 + r * math.sin(t), wd)
                        m.face([e(t0, r0, w0), e(t1, r0, w0), e(t1, r1, w1), e(t0, r1, w1)] if r1 else [e(t0, r0, w0), e(t1, r0, w0), e(t0, 0, w1)], "granite_grey")
            r = Wall(w.p)
            railing(m, r, .625, 9.375, 7.5, .85, "steel_dark", 1.25, -.2, 2, .05)
            m.tube([F(-HL + .35, 0, .25), F(-HL + .35, 5.6, .25), F(-HL + .35, 6.05, 0)], .07, "steel_dark", 8)
    # Inside: the vault and the pier faces.
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        L0 = math.atan2(y0 - SP, x0) * R
        L1 = math.atan2(y1 - SP, x1) * R
        m.face([(x1, y1, HWD), (x1, y1, -HWD), (x0, y0, -HWD), (x0, y0, HWD)], "brick", [(L1, HWD), (L1, -HWD), (L0, -HWD), (L0, HWD)])
    m.face([(R, 0, -HWD), (R, 0, HWD), (R, SP, HWD), (R, SP, -HWD)], "brick")
    m.face([(-R, 0, HWD), (-R, 0, -HWD), (-R, SP, -HWD), (-R, SP, HWD)], "brick")
    # On top: ballast, sleepers, four tracks of 1067 mm gauge.
    m.face([(-HL, DECK + .3, HWD - .45), (HL, DECK + .3, HWD - .45), (HL, DECK + .3, -HWD + .45), (-HL, DECK + .3, -HWD + .45)], "ballast")
    for c in (-5.7, -1.9, 1.9, 5.7):
        for g in (-.5335 - .033, .5335 + .033):
            m.box((-HL, RAIL - .15, c + g - .033), (HL, RAIL, c + g + .033), "rail", "lrd")
        if not far:
            for i in range(16):
                m.cbox((-HL + .3125 + .625 * i, RAIL - .32, c), (.22, .17, 2.1), "wood", "d")
    # Closes the last bay of a run, at +x.
    k.part("end").box((HL, 0, -HWD), (HL + .45, 7.3, HWD), "brick", "t")
    k.part("end").box((HL - .05, 7.3, -HWD - .12), (HL + .55, 7.5, HWD + .12), "granite_grey")
    if not far:
        # Every third bay or so: a steel portal for the overhead wires.
        p = k.part("mast")
        for s in (-1, 1):
            for dx in (-.25, .25):
                for dz in (-.2, .2):
                    p.beam((dx, DECK + .2, s * (HWD - .8) + dz), (dx * .8, 14.2, s * (HWD - .8) + dz), .1, .1, "steel_dark")
            for i in range(10):
                y = DECK + .5 + .75 * i
                for dz in (-.2, .2):
                    p.beam((-.25, y, s * (HWD - .8) + dz), (.25, y + .75, s * (HWD - .8) + dz), .06, .06, "steel_dark")
        for dx in (-.2, .2):
            for y in (13.2, 14.1):
                p.beam((dx, y, -HWD + .6), (dx, y, HWD - .6), .1, .1, "steel_dark")
        for i in range(20):
            z = -HWD + .8 + (2 * HWD - 1.6) * i / 20
            for dx in (-.2, .2):
                p.beam((dx, 13.2 if i % 2 else 14.1, z), (dx, 14.1 if i % 2 else 13.2, z + (2 * HWD - 1.6) / 20), .06, .06, "steel_dark")
        for c in (-5.7, -1.9, 1.9, 5.7):
            p.lathe((0, 12.6, c), [(.04, 0), (.12, .08), (.05, .16), (.12, .24), (.05, .32), (.12, .4), (.04, .6)], 10, "cloth_white")
        wires = k.part("wires")  # contact and carrying wires, one bay long
        for c in (-5.7, -1.9, 1.9, 5.7):
            wires.beam((-HL, RAIL + 5.1, c), (HL, RAIL + 5.1, c), .03, .03, "steel_dark")
            wires.beam((-HL, RAIL + 5.95, c), (HL, RAIL + 5.95, c), .03, .03, "steel_dark")
            for x in (-3.75, -1.25, 1.25, 3.75):
                wires.beam((x, RAIL + 5.1, c), (x, RAIL + 5.95, c), .015, .015, "steel_dark")
        # A bar built into the arch: timber front, sliding doors, short curtain, lantern.
        b, L = k.part("shop"), k.part("shop.lit")
        z = HWD - 1.3
        inside = [(R - .02, 0), (R - .02, SP)] + [(x * .995, y - .02) for x, y in pts] + [(-R + .02, SP), (-R + .02, 0)]
        head = 2.35
        up = [(x, y) for x, y in inside if y > head]
        t = next(i for i, (x, y) in enumerate(inside) if y > head)
        b.face([(-3.95, head, z), (3.95, head, z)] + [(x, y, z) for x, y in up], "wood")
        for i in range(-5, 6):  # boards
            x = i * .7
            y = SP + RISE * math.sqrt(max(0, 1 - (x / R) ** 2)) - .05
            b.beam((x, head, z + .03), (x, y, z + .03), .05, .05, "wood_pale")
        b.box((-3.95, head - .18, z - .1), (3.95, head + .06, z + .14), "wood")
        for x in (-3.9, -1.75, 0, 1.75, 3.9):
            b.box((x - .08, 0, z - .08), (x + .08, head, z + .1), "wood")
        for x0, x1, dz in ((-3.82, -1.83, 0), (-1.67, -.08, .04), (.08, 1.67, 0), (1.83, 3.82, .04)):
            zz = z - .03 + dz
            L.face([(x0, .75, zz), (x1, .75, zz), (x1, head - .2, zz), (x0, head - .2, zz)], "lit_paper")
            b.box((x0, 0, zz - .02), (x1, .75, zz + .02), "wood_pale")
            for i in range(1, 5):
                x = x0 + (x1 - x0) * i / 5
                b.beam((x, .75, zz + .02), (x, head - .2, zz + .02), .03, .03, "wood")
            for y in (.75, 1.15, 1.55, 1.95):
                b.beam((x0, y, zz + .02), (x1, y, zz + .02), .03, .03, "wood")
        for i in range(5):  # the short curtain, in five leaves
            x0 = -1.65 + .66 * i
            zz = z + .22 + .03 * (i % 2)
            q = [(x0, head - .75, zz), (x0 + .62, head - .75, zz), (x0 + .62, head - .1, zz), (x0, head - .1, zz)]
            b.face(q, "cloth_navy")
            b.face(q[::-1], "cloth_navy")
        b.beam((-1.8, head - .08, z + .23), (1.8, head - .08, z + .23), .04, .04, "wood_pale")
        b.box((-2.4, head + .25, z + .08), (2.4, head + 1.05, z + .16), "wood_pale")
        b.box((-2.3, head + .32, z + .16), (2.3, head + .98, z + .18), "sign_blank", "b")
        L.lathe((-2.95, 1.35, z + .45), [(.13, 0), (.24, .1), (.27, .4), (.24, .7), (.13, .8)], 12, "lit_lantern")
        b.lathe((-2.95, 1.28, z + .45), [(0, 0), (.14, 0), (.14, .08)], 10, "lacquer_black")
        b.lathe((-2.95, 2.14, z + .45), [(.14, 0), (.14, .08), (0, .08)], 10, "lacquer_black")
        b.beam((-2.95, 2.2, z + .45), (-2.95, 2.4, z + .1), .03, .03, "steel_dark")
        for i in range(3):  # stacked beer crates by the door
            b.cbox((3.0, .30 * i, z + .55), (.46, .28, .36), ["wood_pale", "lacquer_red", "wood_pale"][i])
        b.face([(-3.9, 0, -HWD + 1.2), (-3.9, SP, -HWD + 1.2)] + [(x * .99, y, -HWD + 1.2) for x, y in pts[::-1]] + [(3.9, 0, -HWD + 1.2)], "wood")
    INFO["brick_viaduct"] = dict(
        what="One bay of the red-brick railway viaduct (1910): four tracks over a shallow arch", footprint=[10, 16.8], outline=[[-5, 8.4], [5, 8.4], [5, -8.4], [-5, -8.4]], height=8.35, repeat=10.0,
        rail_level=RAIL, track_centres=[-5.7, -1.9, 1.9, 5.7], gauge=1.067, arch=dict(clear=8.0, springing=SP, crown=round(SP + RISE, 2)),
        place=dict(note="Repeat every 10 m along x; on a bend turn each bay a little and overlap the ends."),
        notes=["brick_viaduct.shop + .shop.lit: a bar front that fits in the arch, facing +z; turn it 180 degrees for the other side.", "brick_viaduct.mast every third bay; brick_viaduct.wires every bay.",
               "brick_viaduct.end: the wall that closes a run, at +x of the last bay; turn it 180 degrees for the other end.",
               "Sizes of the arch and deck are estimates from photographs, not from drawings."],
        signs=[dict(name="over the bar", at=[0, 3.0, 7.29], size=[4.6, .66])])
    return k


# =============================================================================
# Raised expressways: the steel-girder kind of 1962-64, and the Ginza kind of
# 1959 whose road is the roof of a long row of shops.
# =============================================================================
def road_top(k, HL, y, HW, median=True):
    """Road, lines, kerbs, parapets with a pipe rail."""
    m = k.main
    m.face([(-HL, y, HW - .45), (HL, y, HW - .45), (HL, y, -HW + .45), (-HL, y, -HW + .45)], "asphalt")
    for s in (-1, 1):
        a, b = sorted((s * HW, s * (HW - .3)))
        c, d = sorted((s * (HW - .3), s * (HW - .75)))
        m.box((-HL, y - .5, a), (HL, y + .75, b), "concrete", "lr")
        m.box((-HL, y, c), (HL, y + .22, d), "concrete", "lrd")
        if not k.far:
            r = Wall([(-HL, s * (HW - .15)), (HL, s * (HW - .15))])
            n = round(HL)
            for i in range(n):
                x = -HL + 1 + 2 * i
                m.beam((x, y + .75, s * (HW - .15)), (x, y + 1.1, s * (HW - .15)), .08, .1, "aluminium")
            m.tube([(-HL, y + 1.12, s * (HW - .15)), (HL, y + 1.12, s * (HW - .15))], .05, "aluminium", 8)
            z = s * (HW - 1.05)
            m.face([(-HL, y + .012, z + .07), (HL, y + .012, z + .07), (HL, y + .012, z - .07), (-HL, y + .012, z - .07)], "line_white")
            z = s * (HW - .45 + (.5 if median else 0)) / 2
            for i in range(int(2 * HL / 6)):
                x = -HL + 6 * i + 1.5
                m.face([(x, y + .012, z + .07), (x + 3, y + .012, z + .07), (x + 3, y + .012, z - .07), (x, y + .012, z - .07)], "line_white")
    if median:
        m.box((-HL, y, -.35), (HL, y + .25, .35), "concrete", "lrd")
        if not k.far:
            n = round(HL)
            for i in range(n):
                x = -HL + 1 + 2 * i
                m.beam((x, y + .25, 0), (x, y + .8, 0), .1, .1, "steel_cream")
            for s in (-1, 1):
                m.beam((-HL, y + .7, s * .09), (HL, y + .7, s * .09), .05, .3, "steel_cream")


def highway_lamp(k, x, y, z, s):
    m = k.main
    m.tube([(x, y, z), (x, y + 7.2, z), (x, y + 8.2, z - s * .5), (x, y + 8.6, z - s * 1.6)], [.1, .07, .06, .05], "steel_cream", 8)
    m.box((x - .15, y + 8.5, min(z - s * 1.5, z - s * 2.3)), (x + .15, y + 8.68, max(z - s * 1.5, z - s * 2.3)), "aluminium")
    a, b = sorted((z - s * 1.6, z - s * 2.25))
    k.lit.box((x - .11, y + 8.44, a), (x + .11, y + 8.5, b), "lit_lamp", "t")


def expressway(far):
    k = Kit("expressway", far, 62)
    k.bay = 15.0
    m = k.main
    HL, HW, ROAD = 15.0, 8.2, 9.0
    road_top(k, HL, ROAD, HW)
    m.box((-HL, ROAD - .28, -HW + .3), (HL, ROAD - .02, HW - .3), "concrete", "lrt")
    zs = (-6.9, -4.14, -1.38, 1.38, 4.14, 6.9)
    top, deep = ROAD - .28, 1.5
    for z in zs:
        if far:
            m.box((-HL, top - deep, z - .2), (HL, top, z + .2), "steel_cream", "lrt")
            continue
        for x0, x1 in ((-HL, -.06), (.06, HL)):
            e = "l" if x0 < -1 else "r"
            m.box((x0, top - deep, z - .02), (x1, top, z + .02), "steel_cream", "td" + e)
            m.box((x0, top - deep - .03, z - .2), (x1, top - deep, z + .2), "steel_cream", e)
            m.box((x0, top - .03, z - .17), (x1, top, z + .17), "steel_cream", "t" + e)
        for i in range(20):  # web stiffeners
            x = -14.25 + 1.5 * i
            for s in (-1, 1):
                m.box((x - .012, top - deep, z + min(s * .02, s * .16)), (x + .012, top - .03, z + max(s * .02, s * .16)), "steel_cream", "td")
    if not far:
        for i in range(6):  # cross frames
            x = -12.5 + 5 * i
            for a, b in zip(zs, zs[1:]):
                m.beam((x, top - .2, a), (x, top - deep + .15, b), .09, .09, "steel_cream")
                m.beam((x, top - .2, b), (x, top - deep + .15, a), .09, .09, "steel_cream")
                m.beam((x, top - deep + .12, a), (x, top - deep + .12, b), .09, .09, "steel_cream")
        m.box((-.06, ROAD + .0, -HW + .75), (.06, ROAD + .015, HW - .75), "rail", "d")  # expansion joint
        for z in zs:
            for x in (-.45, .45):
                m.cbox((x, top - deep - .23, z), (.4, .2, .45), "steel_dark")
    # The hammerhead pier in the middle of the bay.
    cap = top - deep - .23
    A = [(-7.6, cap - .9), (-1.6, cap - 2.0), (1.6, cap - 2.0), (7.6, cap - .9), (7.6, cap), (-7.6, cap)]
    m.face([(1.0, y, z) for z, y in A][::-1], "concrete")
    m.face([(-1.0, y, z) for z, y in A], "concrete")
    for (z0, y0), (z1, y1) in zip(A, A[1:] + A[:1]):
        m.face([(-1.0, y0, z0), (-1.0, y1, z1), (1.0, y1, z1), (1.0, y0, z0)][::-1], "concrete")
    col = Wall(arc(0, 0, 1.0, 1.6, 0, 360, 8 if far else 28)[:-1], True)
    col.rect(m, 0, col.length, -.6, cap - 1.9, 0, "concrete")
    m.box((-2.2, -.6, -2.6), (2.2, .12, 2.6), "concrete", "d")
    if not far:
        m.tube([(1.12, .1, .9), (1.12, cap - 2.2, .9), (1.12, cap - 1.2, 3.0), (1.12, cap + .2, 7.0)], .08, "steel_dark", 8)
        for s in (-1, 1):  # yellow and black at bumper height, as painted boards
            for i in range(5):
                m.box((s * 1.02 - .03, .5 + .28 * i, -.55), (s * 1.02 + .03, .64 + .28 * i, .55), "gold" if i % 2 else "rubber")
        for x in (-7.5, 7.5):
            for s in (-1, 1):
                highway_lamp(k, x, ROAD + .75, s * (HW - .15), s)
    INFO["expressway"] = dict(
        what="30 m of the raised expressway of 1962-64: steel girders on concrete hammerhead piers", footprint=[30, 16.4], outline=[[-15, 8.2], [15, 8.2], [15, -8.2], [-15, -8.2]], height=round(ROAD + 9.4, 1), repeat=30.0, road_level=ROAD, clear_below=round(cap - .9, 1),
        ground=dict(note="Only the pier touches the ground", pier=[-2.2, -2.6, 2.2, 2.6]), place=dict(note="Repeat every 30 m along x. Two lanes each way."),
        notes=["Width, span and height are typical of the time, not one surveyed bay."])
    return k


def expressway_shops(far):
    k = Kit("expressway_shops", far, 59)
    k.bay = 6.0
    m = k.main
    HL, HW, ROAD = 6.0, 8.2, 8.0
    road_top(k, HL, ROAD, HW, False)
    if not far:
        m.face([(-HL, ROAD + .013, .07), (HL, ROAD + .013, .07), (HL, ROAD + .013, -.07), (-HL, ROAD + .013, -.07)], "line_white")
    for s in (1, -1):
        w = Wall([(-HL, HW - .9), (HL, HW - .9)] if s > 0 else [(HL, -HW + .9), (-HL, -HW + .9)])
        ops = []
        for b in (0, 6):
            ops.append(dict(at=(b + .55, b + 5.45, .12, 2.75), depth=.5, bars=(4, 1), glass="lit_shop", frame="aluminium"))
            ops.append(dict(at=(b + .55, b + 5.45, 4.75, 6.5), depth=.25, bars=(4, 1), lit=.6, glow=["lit_cool", "lit_cool", "lit_warm"], frame="aluminium"))
        w.facade(k, 0, 12, 0, 7.5, "cream_tile", ops)
        m.box((-HL, 7.2, min(s * (HW - .9), s * HW)), (HL, 7.5, max(s * (HW - .9), s * HW)), "concrete", "lrt")
        if far:
            continue
        w.box(m, 0, 12, 3.0, 3.18, 0, 1.3, "aluminium", ends=False)  # the awning, tubes of light under it
        for b in (0, 6):
            w.box(k.lit, b + .8, b + 5.2, 2.93, 2.98, .5, .6, "lit_cool")
            w.box(m, b + .5, b + 5.5, 3.3, 4.3, 0, .2, "steel_dark")
            w.rect(m, b + .56, b + 5.44, 3.36, 4.24, .21, "sign_blank")
        for u in (0, 6, 12):  # half columns at the ends, a whole one between
            a, b = max(0, u - .38), min(12, u + .38)
            w.box(m, a, b, 0, 7.5, 0, .28, "concrete", ends=True, bottom=False)
        w.box(m, 0, 12, 0, .12, -.4, .1, "granite_grey", ends=False)
        for b in (0, 6):
            w.box(m, b + 3.9, b + 4.7, 4.75, 5.35, .05, .5, "steel_grey")  # a window cooler
    if not far:
        highway_lamp(k, 0, ROAD + .75, HW - .15, 1)
    k.part("end").box((HL, 0, -HW + .9), (HL + .3, ROAD - .5, HW - .9), "concrete", "l")  # closes the last bay of a run, at +x
    k.part("end").box((HL, ROAD - .5, -HW), (HL + .3, ROAD + .75, HW), "concrete")
    INFO["expressway_shops"] = dict(
        what="12 m of the 1959 road round Ginza: two floors of shops with the road on their roof", footprint=[12, 16.4], outline=[[-6, 8.2], [6, 8.2], [6, -8.2], [-6, -8.2]], height=round(ROAD + 9.4, 1), repeat=12.0, road_level=ROAD,
        place=dict(note="Repeat every 12 m along x, for the line that follows the old moat round Ginza (Tokyo Expressway on the map)."),
        signs=[dict(name="shop fronts", at=[[-3, 3.8, 7.52], [3, 3.8, 7.52]], size=[4.88, .88], note="and the same on the -z side")],
        notes=["A bonus beside the plain expressway: this is the kind that really circles Ginza.", "expressway_shops.end: the wall that closes a run, at +x of the last bay; turn it 180 degrees for the other end.", "Width and height are typical, not one surveyed bay."])
    return k


BUILD = [tower, clock_store, glass_cylinder, round_theatre, kabuki_theatre, tsukiji_temple, lift_bridge, brick_viaduct, expressway, expressway_shops]


# --- Looking at it -------------------------------------------------------------
def shade(folder):
    """Blender materials for the previews, the same as the game file's."""
    out = {}
    for name, (tex, c, rough, metal, glow) in K.MATS.items():
        b = bpy.data.materials.new(name)
        b.use_nodes = True
        nt = b.node_tree
        p = nt.nodes["Principled BSDF"]
        p.inputs["Base Color"].default_value = (*K.lin(c), 1)
        p.inputs["Roughness"].default_value = rough
        p.inputs["Metallic"].default_value = metal
        if name == "glass_clear":
            p.inputs["Alpha"].default_value = .18
        if tex:
            img = lambda kind, cs: (lambda n: (setattr(n, "image", bpy.data.images.load(os.path.abspath(f"{folder}/{tex}_{kind}.jpg"), check_existing=True)), setattr(n.image.colorspace_settings, "name", cs), n)[2])(nt.nodes.new("ShaderNodeTexImage"))
            mx = nt.nodes.new("ShaderNodeMix")
            mx.data_type, mx.blend_type = "RGBA", "MULTIPLY"
            mx.inputs[0].default_value = 1
            mx.inputs[7].default_value = (*K.lin(c), 1)
            nt.links.new(img("albedo", "sRGB").outputs[0], mx.inputs[6])
            nt.links.new(mx.outputs[2], p.inputs["Base Color"])
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nt.links.new(img("normal", "Non-Color").outputs[0], nm.inputs["Color"])
            nt.links.new(nm.outputs[0], p.inputs["Normal"])
            sp = nt.nodes.new("ShaderNodeSeparateColor")
            nt.links.new(img("arm", "Non-Color").outputs[0], sp.inputs[0])
            nt.links.new(sp.outputs[1], p.inputs["Roughness"])
        if glow:
            p.inputs["Emission Color"].default_value = (*K.lin(c), 1)
            p.inputs["Emission Strength"].default_value = glow * .5
        if "--backfaces" in argv:
            geo, em, ms = (nt.nodes.new("ShaderNode" + t) for t in ("NewGeometry", "Emission", "MixShader"))
            em.inputs[0].default_value, em.inputs[1].default_value = (1, 0, 1, 1), 4
            end = nt.nodes["Material Output"]
            for x, y in ((geo.outputs["Backfacing"], ms.inputs[0]), (p.outputs[0], ms.inputs[1]), (em.outputs[0], ms.inputs[2]), (ms.outputs[0], end.inputs[0])):
                nt.links.new(x, y)
        out[name] = b
    return out


VIEWS = {  # eye, look at (game axes), lens
    "tower": [((230, 60, 330), (0, 150, 0), 24), ((75, 2, 95), (0, 40, 0), 20), ((30, 140, 45), (0, 124, 0), 26)],
    "clock_store": [((6, 2, 70), (0, 19, 0), 24), ((14, 34, 36), (2, 33, 6), 30), ((-34, 2, 30), (-8, 7, 8), 24)],
    "glass_cylinder": [((16, 2, 44), (0, 23, 0), 22), ((8, 2, 20), (0, 6, 0), 24)],
    "round_theatre": [((-62, 3, 66), (0, 14, 6), 24), ((12, 2, 58), (0, 13, 20), 26)],
    "kabuki_theatre": [((8, 3, 74), (0, 10, 20), 26), ((22, 16, 48), (8, 13, 22), 30), ((-6, 2, 44), (0, 5, 26), 24)],
    "tsukiji_temple": [((-14, 4, 100), (0, 13, 10), 26), ((26, 6, 52), (0, 14, 16), 26), ((14, 3, 44), (4, 5, 28), 28)],
    "lift_bridge": [((60, 22, 130), (0, 0, 0), 24), ((20, 4, 60), (30, 2, 10), 24), ((70, 3, 4), (20, 3, 0), 22)],
    "brick_viaduct": [((9, 2, 22), (0, 4, 6), 26), ((14, 13, 18), (0, 6, 0), 30)],
    "expressway": [((24, 2, 24), (0, 7, 0), 24), ((20, 18, 20), (0, 9, 0), 28)],
    "expressway_shops": [((12, 2, 24), (0, 5, 4), 26)],
}


def preview(objects, folder):
    os.makedirs(folder, exist_ok=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for t in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = t
            prefs.get_devices()
            for d in prefs.devices:
                d.use = d.type != "CPU"
            sc.cycles.device = "GPU"
            break
        except TypeError:
            pass
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "AgX"
    sc.render.resolution_x, sc.render.resolution_y = 1280, 860
    w = bpy.data.worlds.new("dusk")
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (.30, .40, .58, 1)
    bg.inputs[1].default_value = .75
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color = 2.6, .02, (1, .86, .70)
    sun.rotation_euler = (math.radians(52), 0, math.radians(-38))
    sc.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.clip_end = 5000
    sc.collection.objects.link(cam)
    sc.camera = cam
    from mathutils import Vector
    me = bpy.data.meshes.new("ground")
    me.from_pydata([(-3000, -3000, 0), (3000, -3000, 0), (3000, 3000, 0), (-3000, 3000, 0)], [], [(0, 1, 2, 3)])
    gm = bpy.data.materials.new("ground")
    gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.10, .10, .11, 1)
    me.materials.append(gm)
    ground = bpy.data.objects.new("ground", me)
    sc.collection.objects.link(ground)
    for name, views in VIEWS.items():
        for far in (False, True):
            mine = [o for o in objects if o.name.split(".")[0] == name + ("_far" if far else "") and "bulbs" not in o.name]
            if not mine:
                continue
            for o in objects:
                o.hide_render = o not in mine
            ground.location.z = -5.5 if name == "lift_bridge" else -.02
            (ex, ey, ez), at0, lens0 = views[0]
            behind = ((-ex, ey * 2 + 8, -ez), at0, lens0)
            for i, (eye, at, lens) in enumerate(views[:1] if far else views + [behind]):
                E, A = Vector((eye[0], -eye[2], eye[1])), Vector((at[0], -at[2], at[1]))
                cam.location = E
                cam.rotation_euler = (A - E).to_track_quat("-Z", "Y").to_euler()
                cam.data.lens = lens
                sc.render.filepath = os.path.join(folder, f"{name}{'_far' if far else ''}_{i}.png")
                bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tex = os.path.join(OUT, "landmark_textures")
    if "--notextures" not in argv:
        K.paint_textures(tex)
    g, objects = K.Gltf(), []
    mats = shade(tex) if PREVIEW else {}
    for fn in BUILD:
        if ONLY and fn.__name__ not in ONLY:
            continue
        for far in (False, True):
            k = fn(far)
            print(f"LANDMARK {fn.__name__}: {K.face_out(k)} faces given a second side; then from outside", *K.look_round(k))
            base = k.name + ("_far" if far else "")
            for part, mesh in k.parts.items():
                if not mesh.f:
                    continue
                name = base + ("." + part if part else "")
                me = K.to_blender(name, mesh)
                g.node(name, me, k.pivot.get(part))
                if PREVIEW:
                    for n in me["materials"]:
                        me.materials.append(mats[n])
                    o = bpy.data.objects.new(name, me)
                    bpy.context.scene.collection.objects.link(o)
                    objects.append(o)
            if not far:
                near_info = INFO[k.name]
                near_info["parts"] = {n: g.stats[n] for n in g.stats if n.split(".")[0] == k.name}
            else:
                INFO[k.name] = near_info
                near_info["far"] = {n: g.stats[n] for n in g.stats if n.split(".")[0] == base}
        near, away = (sum(p["triangles"] for p in INFO[fn.__name__][q].values()) for q in ("parts", "far"))
        print(f"LANDMARK {fn.__name__:18s} near {near:7d}  far {away:6d}")
    if not ONLY:
        g.save(os.path.join(OUT, "tokyo_landmarks.gltf"))
        rd = lambda v: [rd(x) for x in v] if isinstance(v, (list, tuple)) else round(v, 3) if isinstance(v, float) else {a: rd(b) for a, b in v.items()} if isinstance(v, dict) else v
        doc = dict(units="metres; +x right, +y up, +z front; origin on the ground at the middle",
                   place="x, z: city position of the origin. yaw: degrees about +y; the front (+z) then looks along (sin yaw, cos yaw) in (x, z)",
                   outline="(x, z) round the ground plan in the landmark's own axes", landmarks={n: rd(v) for n, v in INFO.items()})
        with open(os.path.join(OUT, "tokyo_landmarks.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(doc, f, indent=1)
        print("wrote", len(g.bin) / 1e6, "MB")
    if PREVIEW:
        preview(objects, PREVIEW)


main()
