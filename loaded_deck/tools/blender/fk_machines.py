"""The machines: the one-armed bandit (cabinet, lever, three reels) and the coin pusher.

The slot is a cast-front mechanical of the kind that stood on a stand of its own: three
22-stop reels, a jar of coins behind glass, a card of what it pays. The reel strips
are this game's own (loaded_deck/src: Slot). The pusher's bed, shelf, back glass and
side walls sit exactly where loaded_deck/src/TableDice.h (CoinPusher) simulates them.
"""
import json
import math
import os

import numpy as np

from fk_art import Art
from fk_geo import ISLE, PI, Part, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, hexbolt, lathe, place, rad, rrect, screw, sphere, spread, sweep, tube
from fk_joinery import ccw, inset
from fk_kit import meta, propset
from fk_surface import BRASS, SURF, metal, paint, smudge, surf

GOLD, CREAM, RED, NAVY, TEAL, INK = "#d8b061", "#f0e6cc", "#b5161d", "#14314f", "#0f5a60", "#120d0b"


def lit(sheet, base):
    """A back-lit printed glass: the game makes its colour glow."""
    def fn(n):
        c, cover, _ = n.art(sheet, n.x, n.y)
        return dict(c=n.mix(base, c, cover), r=smudge(n, 0.06, 0.14), bevel=0.001)
    return fn


def plate(sheet, base, turn=None):
    """Printed or etched sheet metal under lacquer; foil shows bare brass."""
    def fn(n):
        u, v = turn(n) if turn else (n.x, n.y)
        c, cover, foil = n.art(sheet, u, v)
        g = metal(n, BRASS, (0.14, 0.26), tarnish="#7a5120", tar=0.2)
        c = n.mix(n.mix(base, c, cover), g["c"], foil)
        c = n.mix(c, "#5a4422", n.cavity(0.006) * 0.5)
        return dict(c=c, r=n.lerp(smudge(n, 0.10, 0.22), g["r"], foil), m=foil, h=foil * 0.0002, bevel=0.0008)
    return fn


# --- Reel symbols: one drawing each, used on the strips and on the pay card ------------------

def ships_wheel(a, x, y, s):
    for k in range(8):
        q = rad(45 * k + 22.5)
        c, d = math.cos(q), math.sin(q)
        a.line([(x + c * s * 0.1, y + d * s * 0.1), (x + c * s * 0.5, y + d * s * 0.5)], s * 0.13, INK)
        a.disc(x + c * s * 0.47, y + d * s * 0.47, s * 0.065, INK, n=20)
        a.line([(x + c * s * 0.1, y + d * s * 0.1), (x + c * s * 0.48, y + d * s * 0.48)], s * 0.065, "#c77a1c")
    a.ring(x, y, s * 0.31, s * 0.16, INK)
    a.ring(x, y, s * 0.31, s * 0.105, "#e8a92c")
    a.ring(x, y, s * 0.335, s * 0.022, "#fbe08a", a0=30, a1=190)
    a.disc(x, y, s * 0.155, INK)
    a.disc(x, y, s * 0.12, RED)
    a.star(x, y, s * 0.10, "#fbe08a", 8, 0.45)


def anchor(a, x, y, s):
    for w, col in ((0.19, INK), (0.115, "#1d4f86")):
        e = (w - 0.115) / 2 * s
        a.line([(x, y + s * 0.27), (x, y - s * 0.40)], s * w, col)
        a.ring(x, y + s * 0.36, s * 0.085, s * (w * 0.62), col)
        a.line([(x - s * 0.23 - e, y + s * 0.17), (x + s * 0.23 + e, y + s * 0.17)], s * w * 0.9, col)
        a.line(arc(x, y - s * 0.05, s * 0.35, 200, 340, 24), s * w, col)
        for k in (-1, 1):
            c = (x + k * s * 0.345, y - s * 0.10)
            a.poly([(c[0] - k * (s * 0.13 + e), c[1] - s * 0.045 - e), (c[0] + k * (s * 0.10 + e), c[1] - s * 0.06 - e), (c[0] + k * (s * 0.02 + e * 0.4), c[1] + s * 0.17 + e * 1.6)], col)
    a.line([(x - s * 0.028, y + s * 0.24), (x - s * 0.028, y - s * 0.36)], s * 0.022, "#8fbfe8")


def lemon(a, x, y, s):
    def shape(g):
        q = []
        for i in range(72):
            t = 2 * PI * i / 72
            r = 0.40 + 0.085 * max(0.0, math.cos(t)) ** 14 + 0.06 * max(0.0, -math.cos(t)) ** 14
            q.append(((r * math.cos(t)) * s + g * math.cos(t), (r * 0.74 * math.sin(t)) * s + g * math.sin(t)))
        c, d = math.cos(rad(24)), math.sin(rad(24))
        return [(x + p * c - r * d, y - s * 0.04 + p * d + r * c) for p, r in q]
    a.poly(shape(s * 0.035), INK)
    a.poly(shape(0), "#f2c21c")
    a.poly([(p[0] * 0.80 + (x + s * 0.03) * 0.20, p[1] * 0.80 + (y + s * 0.04) * 0.20) for p in shape(0)], "#fbd83c")
    a.disc(x - s * 0.10, y + s * 0.10, s * 0.10, "#fdf0a0", ry=s * 0.045, rot=30, n=24)
    for w, col in ((0.03, INK), (0.0, "#2f7d3a")):
        q = [(0, 0)] + [(0.26 * t + 0, 0.09 * math.sin(PI * t)) for t in (0.25, 0.5, 0.75)] + [(0.28, 0)] + [(0.26 * t, -0.07 * math.sin(PI * t)) for t in (0.75, 0.5, 0.25)]
        m = np.mean(q, axis=0)
        q = [(p[0] + np.sign(p[0] - m[0]) * w, p[1] + np.sign(p[1] - m[1]) * w) for p in q]
        a.poly([(x + s * (0.16 + p * 0.8 - r * 0.6), y + s * (0.30 + p * 0.25 + r * 0.8)) for p, r in q], col)


def gull(a, x, y, s):
    a.disc(x, y, s * 0.46, INK)
    a.disc(x, y, s * 0.42, "#2f9fb5")
    a.disc(x - s * 0.14, y + s * 0.13, s * 0.13, "#f7d34a", n=32)
    a.wave(x - s * 0.33, x + s * 0.33, y - s * 0.27, s * 0.022, s * 0.165, s * 0.035, "#e9f5f2")
    for w, col, dy in ((0.055, INK, 0.0), (0.0, "#fbfaf4", 0.0)):
        for k in (-1, 1):
            up = [(0.0, 0.02), (0.15, 0.20), (0.32, 0.24), (0.52, 0.10)]
            lo = [(0.36, 0.13), (0.19, 0.06), (0.07, -0.10)]
            q = fillet([(k * p, r) for p, r in up + lo], 0.05, 4, True)
            c = np.mean(q, axis=0)
            a.poly([(x + s * (p + np.sign(p - c[0]) * w * 0.5), y + s * (r + np.sign(r - c[1]) * w * 0.5)) for p, r in q], col)
        a.disc(x + s * 0.01, y - s * 0.035, s * (0.20 + w * 0.6), col, ry=s * (0.085 + w * 0.6), rot=-14, n=32)
        a.disc(x + s * 0.17, y - s * 0.055, s * (0.07 + w * 0.5), col, n=24)
    for k in (-1, 1):
        a.poly([(x + s * k * 0.40, y + s * 0.185), (x + s * k * 0.52, y + s * 0.10), (x + s * k * 0.36, y + s * 0.13)], "#3a4148")
    a.poly([(x + s * 0.225, y - s * 0.035), (x + s * 0.32, y - s * 0.09), (x + s * 0.215, y - s * 0.09)], "#ef9a1f")
    a.disc(x + s * 0.185, y - s * 0.040, s * 0.014, INK, n=12)


def bell(a, x, y, s):
    prof = [(0.07, 0.40), (0.15, 0.34), (0.205, 0.20), (0.225, 0.0), (0.27, -0.16), (0.37, -0.28), (0.37, -0.33)]
    prof = fillet(prof, 0.05, 4)
    for g, col in ((0.04, INK), (0.0, "#e3a126")):
        a.disc(x, y - s * 0.355, s * (0.075 + g), col, n=28)
        a.ring(x, y + s * 0.43, s * 0.045, s * (0.035 + g * 1.2), col, n=24)
        q = [(p + g, r + (g if r > 0.3 else -g if r < -0.3 else 0)) for p, r in prof]
        a.poly([(x + s * p, y + s * r) for p, r in q] + [(x - s * p, y + s * r) for p, r in q[::-1]], col)
    a.poly([(x - s * p * 0.72, y + s * r) for p, r in prof if -0.24 < r < 0.34] + [(x - s * p * 0.42, y + s * r) for p, r in prof[::-1] if -0.24 < r < 0.34], "#fbe08a")
    a.line([(x - s * 0.245, y - s * 0.10), (x + s * 0.245, y - s * 0.10)], s * 0.05, RED)
    a.line([(x - s * 0.35, y - s * 0.30), (x + s * 0.35, y - s * 0.30)], s * 0.018, "#8a5410")


def cherry(a, x, y, s):
    top = (x + s * 0.10, y + s * 0.38)
    fr = ((x - s * 0.19, y - s * 0.15), (x + s * 0.20, y - s * 0.21))
    for w, col in ((0.095, INK), (0.045, "#3c7a2c")):
        for c in fr:
            mid = ((c[0] + top[0]) / 2 + s * 0.05, (c[1] + top[1]) / 2 + s * 0.05)
            a.line(fillet([c, mid, top], s * 0.3, 8), s * w, col)
    for g, col in ((0.03, INK), (0.0, "#3b9142")):
        q = [(0.0, 0.0), (0.12, 0.10 + g), (0.27, 0.10 + g), (0.40 + g, 0.0), (0.27, -0.07 - g), (0.12, -0.08 - g)]
        a.poly(fillet([(top[0] + s * p * 0.95, top[1] - s * 0.02 + s * r - s * p * 0.25) for p, r in q], s * 0.08, 4, True), col)
    for c in fr:
        a.disc(*c, s * 0.225, INK)
        a.disc(*c, s * 0.19, "#c8141c")
        a.disc(c[0] + s * 0.03, c[1] - s * 0.03, s * 0.13, "#dc2a2c")
        a.disc(c[0] - s * 0.07, c[1] + s * 0.075, s * 0.05, "#ffc9c0", ry=s * 0.032, rot=40, n=20)


def blank(a, x, y, s):
    for k in (-1, 0, 1):
        a.wave(x - s * (0.42 - abs(k) * 0.14), x + s * (0.42 - abs(k) * 0.14), y + k * s * 0.13, s * 0.025, s * 0.14, s * 0.026, "#b79a5c")


SYMBOLS = {"W": ships_wheel, "C": cherry, "B": bell, "G": gull, "L": lemon, "A": anchor, "o": blank}
STRIPS = ("W o A o C o G o L o B o A o C o G o L o B o", "W o G o L o A o B o C o G o A o L o C o B o", "W o L o B o G o A o C o L o G o A o C o B o")
REEL_R, REEL_W, STOPS = 0.130, 0.066, 22
REEL_X, REEL_Y, REEL_Z = (-0.075, 0.0, 0.075), 1.16, -0.005
LEVER = (0.236, 1.10, -0.02)


@surf("sheet_reels")
def _(n):
    c, cover, _ = n.art("reels", n.u, n.v)
    paper = n.mix("#fbf4e0", "#ece0c0", n.ss(n.noise(n.P, 22, 4), 0.35, 0.75))
    c = n.mix(paper, c, cover * n.ss(n.noise(n.P, 900, 2), 0.2, 0.4, 0.86, 1.0))
    c = n.mix(c, "#6d5636", n.ss(n.noise(n.P, 60, 5, 0.7), 0.62, 0.8) * 0.25)
    return dict(c=c, r=smudge(n, 0.34, 0.5), h=n.noise(n.P, 700, 2) * 0.00002)


def reel_tiles():
    """One curved patch of the strip for each symbol, front and centre (stop 0)."""
    h = 2 * PI / STOPS
    out = {}
    for i, k in enumerate(SYMBOLS):
        v, f, uv = [], [], []
        for j in range(5):
            a = h * (j / 4 - 0.5)
            for x in (-0.031, 0.031):
                v.append((x, REEL_R * math.sin(a), REEL_R * math.cos(a)))
        for j in range(4):
            f.append((2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2))
            w = [REEL_R * h * (q / 4 - 0.5) for q in (j, j + 1)]
            uv.append(((0.1 * i - 0.031, w[0]), (0.1 * i + 0.031, w[0]), (0.1 * i + 0.031, w[1]), (0.1 * i - 0.031, w[1])))
        out[k] = Part(v, f, uv, "sheet_reels", 1.0)
    return out


@propset("slot_parts")
def _(cache):
    a = Art("reels", -0.035, -0.02, 0.635, 0.02, 8192)
    for i, fn in enumerate(SYMBOLS.values()):
        fn(a, 0.1 * i, 0.0, 0.0365)
    a.render(cache)
    tiles, used = reel_tiles(), set()
    drum = place([lathe([(0.030, -0.030), (0.121, -0.030), (0.1235, -0.0335), (0.1315, -0.0335), (0.1322, -0.0325), (0.1315, -0.0312), (0.1290, -0.0310), (0.1290, 0.0310),
                         (0.1315, 0.0312), (0.1322, 0.0325), (0.1315, 0.0335), (0.1235, 0.0335), (0.121, 0.030), (0.030, 0.030)], "alu", 44, dens=0.35),
                  lathe([(0.0, -0.036), (0.012, -0.036), (0.012, -0.034), (0.030, -0.030)], "steel", 20, dens=0.4), lathe([(0.030, 0.030), (0.012, 0.034), (0.012, 0.036), (0, 0.036)], "steel", 20, dens=0.4)], R("z", 90))
    nodes = {}
    for r, strip in enumerate(STRIPS):
        parts = []
        for i, k in enumerate(strip.split()):
            m = R("x", -360.0 * i / STOPS)
            parts.append(tiles[k].dup(m) if k in used else tiles[k].at(m))
            used.add(k)
        nodes[f"slot_reel_{r + 1}"] = parts + (drum if r == 0 else dups(drum))
        meta(f"slot_reel_{r + 1}", origin="on the axle", turns_about="x", stops=STOPS, strip=strip.split(), sits_at=[REEL_X[r], REEL_Y, REEL_Z],
             about="turning by +i * 360/22 degrees about x brings stop i to the front", letters={"W": "wheel", "C": "cherry", "B": "bell", "G": "gull", "L": "lemon", "A": "anchor", "o": "blank"})
    nodes["slot_reel"] = [p.dup(T()) for p in nodes["slot_reel_1"]]
    meta("slot_reel", about="the same as slot_reel_1", sits_at=[REEL_X[0], REEL_Y, REEL_Z])
    hub = place([lathe(fillet([(0.0, -0.020), (0.046, -0.020), (0.046, -0.012), (0.040, -0.006), (0.034, 0.0), (0.034, 0.010), (0.026, 0.017), (0.020, 0.030), (0.012, 0.036), (0, 0.037)], 0.002, 3), "chrome_turned", 44)], R("z", -90))
    arm = tube([(0.018, 0.0, 0.0), (0.022, 0.030, 0.0), (0.046, 0.085, 0.0), (0.050, 0.330, 0.0)], 0.0105, "chrome", 18, smooth=0.05, step=0.04, scale=lambda t: 1.15 - 0.4 * t, n=8)
    top = [lathe(fillet([(0.0, 0.0), (0.0105, 0.0), (0.0125, 0.004), (0.0125, 0.010), (0.0095, 0.014), (0, 0.015)], 0.001, 2), "brass_turned", 24).at(T(0.050, 0.318, 0)), sphere(0.0235, "bakelite_red", 32, 16).at(T(0.050, 0.352, 0))]
    boss = spread(screw("steel", 0.0035, 0.0014), [R("x", 90 * k + 45) @ T(-0.0125, 0.0405, 0) @ R("z", -90) for k in range(4)])
    nodes["slot_lever"] = flat([hub, arm, top, boss])
    meta("slot_lever", origin="on its pivot", sits_at=list(LEVER), turns_about="x", pull_degrees=70, about="positive turns about x bring the knob down toward the player")
    return nodes


# --- The slot's cabinet -------------------------------------------------------------------

def art_slot(cache):
    a = Art("paycard", -0.125, -0.065, 0.125, 0.065, 4096)
    a.rect(-0.125, -0.065, 0.125, 0.065, "#0a2c33")
    a.frame(-0.1205, -0.0605, 0.1205, 0.0605, 0.0012, GOLD, 0.004)
    a.frame(-0.1180, -0.0580, 0.1180, 0.0580, 0.0004, GOLD, 0.003)
    a.text("THE  HOUSE  PAYS", 0, 0.0485, 0.0080, GOLD, "deco", spacing=1.15)
    a.line([(0, 0.040), (0, -0.054)], 0.0005, GOLD)
    rows = [("WWW", "5000"), ("CCC", "1000"), ("BBB", "200"), ("GGG", "100"), ("LLL", "50"), ("AAA", "25"), ("CC", "10"), ("C", "2")]
    for i, (sy, pay) in enumerate(rows):
        x0, y = -0.115 + 0.119 * (i // 4), 0.0295 - 0.0245 * (i % 4)
        for j, k in enumerate(sy):
            a.rect(x0 + j * 0.0235, y - 0.0105, x0 + j * 0.0235 + 0.0222, y + 0.0105, CREAM, 0.0016)
            SYMBOLS[k](a, x0 + j * 0.0235 + 0.0111, y, 0.0185)
        a.text(pay, x0 + 0.110, y, 0.0125, "#ff5a3c" if i == 0 else CREAM, "fat", align="r", fit=0.034)
    a.render(cache)

    b = Art("slot_top", -0.17, 1.44, 0.17, 1.69, 3072)
    b.rect(-0.17, 1.44, 0.17, 1.69, "#7a0d12")
    b.rays(0, 1.52, 0.02, 0.28, 30, "#c8321e", 0, 180, 0.5)
    b.text("JACKPOT", 0, 1.5735, 0.032, "#ffe9b0", "deco", spacing=1.08, fit=0.235)
    b.text("5000", 0, 1.6245, 0.034, "#ffcf4a", "fat", fit=0.082)
    for k in (-1, 1):
        b.star(k * 0.058, 1.6245, 0.010, "#ffe9b0", 5)
        b.star(k * 0.132, 1.5735, 0.0075, "#ffcf4a", 5)
    b.wave(-0.150, 0.150, 1.5415, 0.0028, 0.030, 0.0026, "#ffcf4a")
    b.render(cache)

    c = Art("slot_badge", -0.065, -0.065, 0.065, 0.065, 2048)
    c.disc(0, 0, 0.065, "#0a2c33", n=96)
    c.ring(0, 0, 0.060, 0.0022, GOLD, foil=1)
    c.ring(0, 0, 0.0385, 0.0010, GOLD, foil=1)
    c.text("FATHOM CLUB", 0, 0.0490, 0.0105, GOLD, "deco", bend=0.0490, spacing=1.2, foil=1)
    c.text("S.S. BELLWETHER", 0, -0.0490, 0.0080, GOLD, "deco", bend=-0.0490, spacing=1.2, foil=1)
    for k in (-1, 1):
        c.star(k * 0.049, 0, 0.0045, GOLD, 5, foil=1)
    for k in range(8):
        q = rad(45 * k)
        c.line([(0.007 * math.cos(q), 0.007 * math.sin(q)), (0.034 * math.cos(q), 0.034 * math.sin(q))], 0.0034, GOLD, foil=1)
        c.disc(0.0335 * math.cos(q), 0.0335 * math.sin(q), 0.0027, GOLD, foil=1, n=20)
    c.ring(0, 0, 0.0220, 0.0046, GOLD, foil=1)
    c.disc(0, 0, 0.0085, GOLD, foil=1)
    c.disc(0, 0, 0.0040, "#7a0d12")
    c.render(cache)


SURF["paycard"] = plate("paycard", "#0a2c33", lambda n: (n.x, n.y - 1.327))
SURF["slot_badge"] = plate("slot_badge", "#0a2c33", lambda n: (n.x, n.y - 0.43))
SURF["slot_top"] = lit("slot_top", "#7a0d12")
SURF["neon_red"] = lambda n: dict(c="#ff3b22", r=0.2)
SURF["neon_teal"] = lambda n: dict(c="#2ff0dc", r=0.2)
SURF["neon_amber"] = lambda n: dict(c="#ffab3a", r=0.2)


# --- Coins: one struck house dollar, used wherever money shows --------------------------------

COIN_R, COIN_E = 0.01905, 0.0012  # radius and half thickness (38.1 x 2.4 mm)
JAR = {"x": 0.094, "floor": 0.914, "top": 1.004, "back_z": 0.112, "back_top_z": 0.086, "glass_z": 0.1470, "coins": 70}


def coin(mat, segs=36, dens=8.0):
    """A dollar: reeded edge, raised rim, sunken field. Its obverse faces +Y, its reverse -Y."""
    r, e = COIN_R, COIN_E
    return lathe([(0, -e * 0.78), (r * 0.900, -e * 0.78), (r * 0.925, -e), (r * 0.985, -e), (r, -e * 0.75), (r, e * 0.75), (r * 0.985, e), (r * 0.925, e), (r * 0.900, e * 0.78), (0, e * 0.78)], mat, segs, dens=dens)


def at_rest(name):
    """Where settle_coins.py's physics left the coins of one container."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "coins_at_rest.json"), encoding="utf-8") as fh:
        return [np.vstack([np.array(m, float).reshape(3, 4), [0, 0, 0, 1]]) for m in json.load(fh)[name]]


def jar_walls(tall=0.0):
    """The jar behind the oval window: a floor and a leaning back that slide the coins against the glass.
    tall: extra height, for pouring coins in."""
    x, y0, y1, zb, zt, zg = (JAR[k] for k in ("x", "floor", "top", "back_z", "back_top_z", "glass_z"))
    y1 += tall
    w = [extrude([(zb, y0), (zt, 1.004), (zt, y1), (zt - 0.003, y1), (zt - 0.003, 1.003), (zb - 0.003, y0 - 0.003), (0.1302, y0 - 0.003), (0.1302, y0)], 2 * x, "jar_wall", "x", dens=0.5)]
    w += [box(0.003, y1 - y0 + 0.006, 0.050, "jar_wall", 0.0005, 1, at=(k * (x + 0.0015), (y0 + y1) / 2, 0.1055), dens=0.5) for k in (-1, 1)]
    if tall:  # the cabinet's front with its oval hole, and the glass
        w += [extrude(rrect(0.24, 0.12, 0.002, 1, 0, 0.955), 0.022, "jar_wall", "z", holes=[JAR_HOLE], at=(0, 0, 0.141)), box(0.24, 0.12, 0.004, "jar_wall", 0.0005, 1, at=(0, 0.955, JAR["glass_z"] + 0.002)),
              box(0.24, tall, 0.004, "jar_wall", 0.0005, 1, at=(0, 1.004 + tall / 2, 0.132))]
    return w


JAR_HOLE = rrect(0.176, 0.070, 0.034, 8, 0, 0.955)


def payout_cup():
    cup = lathe(fillet([(0.0, -0.040), (0.030, -0.040), (0.056, -0.026), (0.070, 0.004), (0.074, 0.018), (0.0765, 0.021), (0.0735, 0.0225), (0.069, 0.017), (0.060, -0.006), (0.040, -0.024), (0, -0.030)], 0.006, 3), "chrome", 48, dens=0.9)
    return place([cup], T(0, 0.812, 0.158), S(1.5, 1, 1.05))[0]


def scoop_sheet(thick=0.004):
    """The pusher's tray: polished on top, plated below."""
    scoop = lambda u, v: ((u - 0.5) * 0.392, 0.532 + 0.052 * (2 * v - 1) ** 2 * (1 if v < 0.5 else 0.72) + 0.012 * (2 * u - 1) ** 8, 0.170 + 0.235 * v)
    return [grid(scoop, 24, 16, "bed_steel", flip=True), grid(lambda u, v: tuple(np.array(scoop(u, v)) - (0, thick, 0)), 24, 16, "chrome"), tube([scoop(i / 24, 1.0) for i in range(25)], 0.0065, "chrome", 10)]


def art_dollar(cache):
    """The house dollar's relief. Brightness is height: field 0, letters and devices up to 1."""
    a = Art("dollar_obv", -0.0195, -0.0195, 0.0195, 0.0195, 2048)
    a.disc(0, 0, 0.0195, "#000000", n=128)
    H = lambda h: "#%02x%02x%02x" % ((round(255 * (1.055 * h ** (1 / 2.4) - 0.055 if h > 0.0031308 else 12.92 * h)),) * 3)
    for k in range(96):  # dentils inside the rim
        q = 2 * PI * k / 96
        a.disc(0.01662 * math.cos(q), 0.01662 * math.sin(q), 0.00034, H(0.55), n=12)
    a.text("FATHOM CLUB", 0, 0.01345, 0.00265, H(0.75), "fat", bend=0.01345, spacing=1.22)
    a.text("ONE DOLLAR", 0, -0.01345, 0.00265, H(0.75), "fat", bend=-0.01345, spacing=1.22)
    for s in (-1, 1):
        a.star(s * 0.01480, 0.0, 0.00125, H(0.8), 5)
    a.ring(0, 0, 0.01130, 0.00022, H(0.45))
    for k in range(8):  # the ship's wheel: turned spokes with grips
        q = rad(45 * k + 22.5)
        c, d = math.cos(q), math.sin(q)
        P = lambda r: (r * c, r * d)
        a.line([P(0.0018), P(0.0100)], 0.00080, H(0.55))
        a.line([P(0.0018), P(0.0100)], 0.00036, H(0.80))
        a.line([P(0.0078), P(0.0101)], 0.00135, H(0.70), taper=lambda t: 0.62 + 0.55 * math.sin(PI * min(1.0, t * 1.05)))
        a.disc(*P(0.0101), 0.00052, H(0.85), n=20)
    for w, h in ((0.00230, 0.50), (0.00170, 0.72), (0.00085, 0.95)):
        a.ring(0, 0, 0.00640, w, H(h))
    for k in range(16):
        q = rad(22.5 * k)
        a.disc(0.0064 * math.cos(q), 0.0064 * math.sin(q), 0.00022, H(0.4), n=12)
    for r, h in ((0.00235, 0.6), (0.00180, 0.85), (0.00085, 0.5), (0.00050, 1.0)):
        a.disc(0, 0, r, H(h), n=40)
    a.render(cache)

    b = Art("dollar_rev", -0.0195, -0.0195, 0.0195, 0.0195, 2048)
    b.disc(0, 0, 0.0195, "#000000", n=128)
    for k in range(96):
        q = 2 * PI * k / 96
        b.disc(0.01662 * math.cos(q), 0.01662 * math.sin(q), 0.00034, H(0.55), n=12)
    b.text("S.S. BELLWETHER", 0, 0.01345, 0.00240, H(0.75), "fat", bend=0.01345, spacing=1.16)
    b.text("GOOD FOR ONE PLAY", 0, -0.01365, 0.00185, H(0.7), "sans", bend=-0.01365, spacing=1.25)
    b.rays(0.0, -0.0018, 0.0052, 0.0108, 17, H(0.22), 8, 172, 0.45)
    # The liner seen from her bow quarter, dressed with smoke, over a cut sea.
    b.poly([(-0.0103, 0.0010), (-0.0092, -0.0036), (0.0078, -0.0036), (0.0108, 0.0018)], H(0.62))
    b.line([(-0.0101, 0.0008), (0.0106, 0.0016)], 0.00045, H(0.90))
    b.line([(-0.0096, -0.0021), (0.0090, -0.0019)], 0.00022, H(0.35))
    b.poly([(-0.0074, 0.0009), (0.0066, 0.0014), (0.0058, 0.0029), (-0.0068, 0.0026)], H(0.74))
    b.poly([(-0.0056, 0.0026), (0.0049, 0.0029), (0.0041, 0.0042), (-0.0050, 0.0040)], H(0.86))
    for k in range(13):
        b.disc(-0.0082 + 0.00132 * k, -0.0007 + 0.00004 * k, 0.00026, H(0.25), n=12)
    for k in range(9):
        b.disc(-0.0060 + 0.00135 * k, 0.00185 + 0.00003 * k, 0.00022, H(0.40), n=12)
    for x in (-0.0033, 0.0, 0.0031):
        b.poly([(x - 0.00095, 0.0041), (x + 0.00090, 0.0041), (x + 0.00055, 0.0077), (x - 0.00130, 0.0076)], H(0.95))
        b.line([(x - 0.00120, 0.0069), (x + 0.00062, 0.0070)], 0.00035, H(0.45))
    b.line([(0.0062, 0.0015), (0.0061, 0.0082)], 0.00030, H(0.7))
    b.line([(-0.0070, 0.0010), (-0.0072, 0.0076)], 0.00030, H(0.7))
    for k in range(4):
        w = 0.0108 - 0.0010 * k
        b.wave(-w, w, -0.0046 - 0.00115 * k, 0.00030, 0.0027, 0.00042, H(0.72 - 0.1 * k), phase=0.3 * k)
    b.text("1951", 0, -0.0098, 0.0019, H(0.75), "fat", spacing=1.15)
    b.render(cache)


def struck(col, tarnish, wear, tone=1.0, met=0.88):
    """Struck metal. Dirt stays in the lettering, the high spots are rubbed bright, the field keeps its bag marks."""
    def fn(n):
        k = n.m("ROUND", n.u / ISLE)  # 0 the reverse, 1 the edge, 2 the obverse
        u = n.u - k * ISLE
        front, back = n.ss(k, 1.4, 1.6), n.ss(k, 0.6, 0.4)
        edge = 1.0 - front - back
        ho, _, _ = n.art("dollar_obv", u, n.v * -1.0)
        hr, _, _ = n.art("dollar_rev", u, n.v)
        g = lambda q: n.m("ADD", q, 0.0)
        h = g(ho) * front + g(hr) * back
        q = n.vec(u, n.v, k * 0.1)
        rim = n.ss(n.radius(u, n.v), COIN_R * 0.905, COIN_R * 0.925) * (1.0 - edge)
        low = (1.0 - n.ss(h, 0.0, 0.5)) * (1.0 - rim) * (1.0 - edge)
        near = n.ss(n.noise(q, 260.0, 4, 0.65), 0.35, 0.7)
        c = n.mix(col, tarnish, n.clamp(low * (0.30 + 0.45 * wear) + near * 0.35 * wear))
        nicks = n.ss(n.vor(q, 420.0), 0.10, 0.02) * n.ss(n.noise(q, 150.0, 1), 0.55, 0.65)
        scr = n.ss(n.noise(n.vec(u * 2300 + n.v * 900, n.v * 170 - u * 420, k), 1.0, 1), 0.70, 0.76)
        reed = n.ss(n.sin(u / COIN_R * 132.0), -0.5, 0.5) * edge
        c = n.mix(c, n.shade(tarnish, 0.45), (1.0 - reed) * edge * 0.75)
        c = n.shade(c, tone * n.lerp(0.86, 1.10, n.max(n.ss(h, 0.2, 0.9), rim)))
        r = n.lerp(0.36 + 0.10 * wear, 0.17 + 0.05 * wear, n.max(n.ss(h, 0.3, 0.9), rim)) + scr * 0.10 + near * 0.06
        return dict(c=c, r=r, m=met, h=h * (0.00020 - 0.00006 * wear) + reed * 0.00016 - nicks * 0.00005 - scr * 0.00001, bevel=0.00012)
    return fn


SURF["sheet_gold_new"] = struck("#f6cb6a", "#8a5a1c", 0.2, met=0.55)
SURF["sheet_gold_worn"] = struck("#e8b85c", "#7d5422", 1.0, met=0.55)
SURF["sheet_silver_new"] = struck("#e4e4df", "#7c776c", 0.2)
SURF["sheet_silver_worn"] = struck("#cfcdc4", "#6a6356", 1.0, 0.95)
SURF["jar_wall"] = lambda n: paint(n, "#efe3c6", (0.16, 0.28), chips=0.05)  # white enamel throws the lamp back onto the coins


def knurl(mat="brass_turned", r=0.013):
    return [lathe(fillet([(0, 0), (r * 1.25, 0), (r * 1.25, 0.002), (r, 0.004), (r, 0.013), (r * 0.8, 0.016), (0, 0.0165)], 0.0008, 2), mat, 24)]




Z = R("x", 90)  # stands a thing turned about Y so that it faces the player


@propset("slot_cabinet")
def _(cache):
    art_slot(cache)
    art_dollar(cache)
    y0 = 0.745
    shape = [(0.215, y0)] + arc(0, 1.34, 0.215, 0, 180, 32, ry=0.16) + [(-0.215, y0)]
    shape = fillet(shape, [0.02] + [0] * 33 + [0.02], 4, True)
    p = [extrude(shape, 0.34, "enamel_teal", "z", r=0.010, seg=3, holes=[rrect(0.262, 0.262, 0.01, 3, 0, REEL_Y + 0.004), rrect(0.194, 0.098, 0.004, 3, 0, 0.9585)], at=(0, 0, -0.04), cut=0.3),
         extrude(inset(shape, 0.014), 0.010, "steel_dark", "z", r=0.002, seg=1, at=(0, 0, -0.211), dens=0.4),
         extrude(rrect(0.266, 0.266, 0.01, 3, 0, REEL_Y + 0.004), 0.004, "slotblack", "z", at=(0, 0, -0.17), dens=0.3)]
    # The cast front, with its three windows and the jar of coins.
    wins = [rrect(0.064, 0.112, 0.007, 4, x, REEL_Y) for x in REEL_X]
    jar = JAR_HOLE
    p += [extrude(inset(shape, 0.013), 0.022, "alu_cast", "z", r=0.004, seg=3, holes=wins + [jar], at=(0, 0, 0.141), r_back=0, cut=0.3, dens=1.2)]
    p += spread([tube([(px, py, 0.153) for px, py in rrect(0.071, 0.119, 0.010, 5)], 0.0045, "chrome", 10, closed=True, dens=1.1)], [T(x, REEL_Y, 0) for x in REEL_X])
    p += [tube([(px, py, 0.153) for px, py in rrect(0.183, 0.077, 0.0375, 8, 0, 0.955)], 0.0045, "brass", 10, closed=True, dens=1.1)]
    # The jar: coins that physics poured in, two states of wear; a lamp along its top.
    p += jar_walls()
    fresh, worn = coin("sheet_gold_new"), coin("sheet_gold_worn")
    p += [(worn if i % 5 in (1, 3) else fresh).dup(m) for i, m in enumerate(at_rest("jar") + at_rest("cup"))]
    # Pointers at the pay line, and the casting's own streamlining round the windows.
    tri = fillet([(0.0, 0.009), (0.015, 0.0), (0.0, -0.009)], 0.0015, 2, True)
    p += spread([extrude(tri, 0.006, "bakelite_red", "z", r=0.0015)], [T(-0.1295, REEL_Y, 0.154), T(0.1295, REEL_Y, 0.154) @ R("y", 180)])
    fin = lambda w, h: box(w, h, 0.012, "chrome", 0.0045, 3)
    for k, w in enumerate((0.150, 0.110, 0.070)):
        p += spread([fin(0.008, w)], [T(s * (0.153 + 0.0145 * k), REEL_Y - 0.035 - 0.004 * k, 0.154) for s in (-1, 1)])
    p += spread([box(0.262, 0.0055, 0.008, "chrome", 0.0025, 2)], [T(0, y, 0.1535) for y in (1.0855, 1.0755, 1.0655)])
    for k, w in enumerate((0.066, 0.054, 0.042)):  # stepped wings either side of the jar
        p += spread([box(w, 0.0085, 0.011, "chrome", 0.004, 3)], [T(s * (0.190 - w / 2), 0.977 - 0.021 * k, 0.154) for s in (-1, 1)])
    # What it pays, behind a brass frame.
    p += [box(0.250, 0.130, 0.004, "paycard", 0.0008, 1, at=(0, 1.327, 0.1535), dens=2.2), tube([(px, py + 1.327, 0.1545) for px, py in rrect(0.254, 0.134, 0.006, 4)], 0.0038, "brass", 8, closed=True)]
    p += spread(screw("brass", 0.0032, 0.0013), [T(sx * 0.1215, 1.327 + sy * 0.0615, 0.1565) @ Z @ R("y", 33 * k) for k, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1)))])
    # Coin entry on the right, the attendant's lock on the left.
    p += place([lathe(fillet([(0.027, 0.0), (0.027, 0.004), (0.021, 0.008), (0.017, 0.013), (0, 0.0135)], 0.0015, 3), "chrome_turned", 36), box(0.0036, 0.0008, 0.024, "slotblack", 0.0003, 1, at=(0, 0.0134, 0)),
                box(0.010, 0.003, 0.030, "brass", 0.0012, at=(0.0085, 0.0145, 0)), box(0.010, 0.003, 0.030, "brass", 0.0012, at=(-0.0085, 0.0145, 0))], T(0.168, 1.240, 0.152), Z)
    p += place([lathe(fillet([(0.020, 0.0), (0.020, 0.004), (0.014, 0.008), (0.0125, 0.012), (0, 0.0125)], 0.0015, 3), "chrome_turned", 32), box(0.0022, 0.0008, 0.013, "slotblack", 0.0003, 1, at=(0, 0.0124, 0))], T(-0.168, 1.240, 0.152), Z)
    p += place([lathe(fillet([(0.024, 0), (0.024, 0.004), (0.018, 0.009), (0.010, 0.0105), (0.008, 0.015), (0, 0.016)], 0.0015, 3), "brass_turned", 36)], T(0, 1.434, 0.152), Z)
    # The payout: a mouth, and a cast cup under it.
    p += [tube([(px, py, 0.1525) for px, py in rrect(0.104, 0.036, 0.016, 5, 0, 0.877)], 0.004, "chrome", 10, closed=True), extrude(rrect(0.102, 0.034, 0.015, 5, 0, 0.877), 0.003, "slotblack", "z", at=(0, 0, 0.1525), dens=0.3)]
    p += [payout_cup()]
    # Side: speed-lines and a boss for the lever; a louvred back.
    p += spread([box(0.007, 0.0085, 0.30, "chrome", 0.0034, 2)], [T(s * 0.2155, y, -0.04) for s in (-1, 1) for y in (0.800, 0.822, 0.844)])
    p += place([lathe(fillet([(0.062, 0), (0.062, 0.004), (0.052, 0.008), (0.048, 0.0085)], 0.0015, 2), "alu_cast", 44), lathe([(0.049, 0.0075), (0, 0.0078)], "steel_dark", 24, dens=0.4)], T(0.2145, LEVER[1], LEVER[2]), R("z", -90))
    p += spread([box(0.18, 0.006, 0.010, "steel_dark", 0.0025, 1, dens=0.4).at(R("x", 25))], [T(0, 0.92 + 0.022 * k, -0.217) for k in range(8)])
    # The stand.
    p += [extrude(rrect(0.42, 0.40, 0.032, 6), 0.62, "enamel_teal", "y", cut=0.3, at=(0, 0.42, -0.03)),
          extrude(rrect(0.452, 0.432, 0.045, 6), 0.026, "alu", "y", r=0.006, seg=3, at=(0, 0.736, -0.03)), extrude(rrect(0.440, 0.420, 0.040, 6), 0.010, "chrome", "y", r=0.004, seg=2, at=(0, 0.714, -0.03)),
          extrude(rrect(0.480, 0.460, 0.05, 6), 0.075, "enamel_black", "y", r=0.008, seg=3, at=(0, 0.0375, -0.02)), extrude(rrect(0.486, 0.466, 0.052, 6), 0.012, "alu", "y", r=0.004, seg=2, at=(0, 0.062, -0.02)),
          extrude(rrect(0.440, 0.420, 0.042, 6), 0.016, "alu", "y", r=0.005, seg=2, at=(0, 0.083, -0.03))]
    p += spread([box(0.0125, 0.600, 0.016, "chrome", 0.006, 3, dens=0.9)], [T(s * x, 0.402, 0.170) for s in (-1, 1) for x in (0.137, 0.1535, 0.170)])
    p += [extrude(rrect(0.236, 0.540, 0.020, 5), 0.012, "enamel_ox", "z", r=0.003, at=(0, 0.402, 0.172), r_back=0, cut=0.3), tube([(px, py + 0.402, 0.1775) for px, py in rrect(0.222, 0.526, 0.014, 4)], 0.0022, "brass", 8, closed=True)]
    p += place([lathe([(0.071, 0.0), (0.071, 0.004), (0.068, 0.0065), (0.064, 0.0045)], "brass_turned", 56)], T(0, 0.43, 0.178), Z) + [lathe([(0.0645, 0.0), (0.0645, 0.0045), (0, 0.0045)], "slot_badge", 56, dens=2.2).at(T(0, 0.43, 0.178) @ Z)]
    p += place(knurl(), T(0.088, 0.300, 0.178), Z) + place([box(0.0016, 0.0006, 0.010, "slotblack", 0.0002, 1)], T(0.088, 0.300, 0.1946), Z)
    hinge = [tube([(0, -0.030, 0), (0, 0.030, 0)], 0.0055, "brass", 12), box(0.020, 0.054, 0.003, "brass", 0.001, at=(0.012, 0, -0.002))]
    p += spread(hinge, [T(-0.120, y, 0.180) for y in (0.22, 0.585)])
    p += spread(hexbolt("steel", 0.010, 0.007), [T(sx * 0.215, 0.074, -0.02 + sz * 0.205) @ R("y", 20 * k) for k, (sx, sz) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1)))])
    # The lit top.
    # It stands clear behind the neon, its lettering well above the crown of the arch.
    st = [(0.165, 1.40), (0.165, 1.582), (0.135, 1.582), (0.135, 1.6120), (0.088, 1.6120), (0.088, 1.6430), (0.066, 1.6430), (0.066, 1.667)]
    st = ccw(st + [(-x, y) for x, y in st[::-1]])
    p += [extrude(st, 0.074, "alu_cast", "z", r=0.003, at=(0, 0, 0.055))]
    crown = [(x, y, 0.1005) for x, y in arc(0, 1.34, 0.2165, 38, 142, 30, ry=0.1615)]
    p += [tube(crown, 0.0036, "chrome", 10, step=0.06, dens=0.9)]
    glow = [extrude(inset(st, 0.0075), 0.006, "slot_top", "z", r=0.0015, seg=1, at=(0, 0, 0.0935), r_back=0, dens=1.8)]
    path = [(0.2215, 0.862, 0.1165)] + [(x, y, 0.1165) for x, y in arc(0, 1.34, 0.2215, 0, 180, 40, ry=0.1665)] + [(-0.2215, 0.862, 0.1165)]
    glow += [tube(path, 0.0048, "neon_red", 10, step=0.08, dens=0.5)]
    p += spread([lathe(fillet([(0, -0.012), (0.0085, -0.012), (0.0085, 0.010), (0.0055, 0.013), (0, 0.013)], 0.001, 2), "brass", 16)], [T(s * 0.2215, 0.858, 0.1165) for s in (-1, 1)])
    glow += [tube([(-0.085, 1.0005, 0.1235), (0.085, 1.0005, 0.1235)], 0.0030, "neon_amber", 8, dens=0.5)]
    glow += [tube([(px, py, 0.1535) for px, py in rrect(0.1690, 0.0630, 0.0310, 8, 0, 0.955)], 0.0024, "neon_amber", 8, closed=True, dens=0.5)]
    pane = spread([box(0.0645, 0.1125, 0.0016, "pane", 0.0004, 1)], [T(x, REEL_Y, 0.1462) for x in REEL_X]) + [extrude(jar, 0.0016, "pane", "z", at=(0, 0, 0.1482))]
    meta("slot_cabinet", reels=[[x, REEL_Y, REEL_Z] for x in REEL_X], lever=list(LEVER), payout_cup=[0, 0.80, 0.18], jar_lamp={"at": [0, 0.997, 0.126], "size": [0.17, 0.008], "colour": [1.0, 0.80, 0.52], "watts": 0.8, "back": 15, "about": "a small warm light inside the jar, pointing down and a little back: without it the coins sit in the dark"}, coin_entry=[0.168, 1.24, 0.166],
         window_lamp={"at": [0, 0.955, 0.225], "size": [0.13, 0.050], "colour": [1.0, 0.80, 0.52], "watts": 0.30, "back": 90, "about": "stands in for the lit tube round the coin window: a soft light straight back onto the coins"})
    meta("slot_cabinet.glass", about="the windows: draw see-through")
    meta("slot_cabinet.glow", about="the lit top and the neon: draw glowing")
    meta("slot_coin", origin="its middle", about="the coin in the jar and the cup; lies flat, obverse up, its axis is y")
    meta("slot_coin_worn", origin="its middle", about="the same, long in use")
    # The loose coins come first and bake in the open: every coin in the jar shares their texture.
    return {"slot_coin": [fresh], "slot_coin_worn": [worn], "slot_cabinet": p, "slot_cabinet.glow": glow, "slot_cabinet.glass": pane}


# --- The coin pusher ------------------------------------------------------------------------

BED = (0.0, 0.90, 0.06)  # the simulation's origin in the cabinet
HW, BACK, EDGE, SHELF_T, STROKE, GUT = 0.27, -0.30, 0.10, 0.022, 0.055, 0.03


def art_pusher(cache):
    a = Art("tide_sign", -0.40, 1.545, 0.40, 1.745, 4096)
    a.rect(-0.40, 1.545, 0.40, 1.745, "#07333c")
    a.rays(0, 1.50, 0.05, 0.50, 44, "#0f5963", 0, 180, 0.5)
    a.text("High Tide", 0, 1.660, 0.074, "#ffd56a", "script")
    for k in range(3):
        a.wave(-0.385, 0.385, 1.602 - 0.015 * k, 0.0065, 0.077, 0.0052, ("#eafff8", "#59dcd0", "#1fa3a5")[k], phase=0.2 * k)
    for s in (-1, 1):
        for q, r in ((0.275, 0.018), (0.325, 0.013), (0.362, 0.009)):
            a.star(s * q, 1.668, r, "#ff6a3c", 5)
    a.render(cache)

    # The back scene: the Bellwether climbing a sea under the moon.
    b = Art("tide_scene", -0.40, 0.90, 0.40, 1.50, 4096)
    b.rect(-0.40, 0.90, 0.40, 1.50, "#0a1d3a")
    for k in range(7):
        b.disc(0.20, 1.36, 0.30 - 0.034 * k, ("#0c2444", "#0f2d50", "#13385d", "#19466c", "#22587c", "#2f6d8d", "#3f839d")[k], n=96)
    b.disc(0.20, 1.36, 0.060, "#ffe9a8", n=72)
    for x, y, r in ((0.215, 1.375, 0.012), (0.180, 1.345, 0.016), (0.205, 1.330, 0.007)):
        b.disc(x, y, r, "#f2d488", n=24)
    rng = np.random.default_rng(5)
    for _ in range(46):
        x, y = rng.uniform(-0.39, 0.39), rng.uniform(1.24, 1.49)
        if math.hypot(x - 0.20, y - 1.36) > 0.10:
            b.star(x, y, rng.uniform(0.002, 0.0055), "#e8f0ff", 4, 0.28)
    for s, y in ((-1, 1.41), (1, 1.27)):
        for k in range(3):
            b.wave(s * 0.24 - 0.12 + 0.03 * k, s * 0.24 + 0.12 - 0.01 * k, y - 0.012 * k, 0.003, 0.12, 0.004, "#5a7f9d")

    def swell(y, amp, length, phase, col, crest):
        pts = [(-0.40 + 0.80 * i / 160, 0) for i in range(161)]
        f = lambda x: y + amp * (math.sin(2 * PI * (x / length + phase)) + 0.28 * math.sin(4 * PI * (x / length + phase) + 0.9))
        top = [(x, f(x)) for x, _ in pts]
        b.poly([(-0.40, 0.90), (0.40, 0.90)] + top[::-1], col)
        b.line(top, 0.0042, crest)
    swell(1.165, 0.022, 0.36, 0.1, "#0e4a63", "#2f8ea2")
    c, d = math.cos(rad(11)), math.sin(rad(11))
    ship = lambda pts: [(-0.115 + p * c - q * d, 1.165 + p * d + q * c) for p, q in pts]
    b.poly(ship([(-0.175, 0.0), (0.150, 0.0), (0.205, 0.056), (-0.190, 0.048)]), "#0b0d12")
    b.poly(ship([(-0.186, 0.034), (0.186, 0.0385), (0.205, 0.056), (-0.190, 0.048)]), "#f2ead6")
    b.poly(ship([(-0.140, 0.050), (0.120, 0.052), (0.105, 0.074), (-0.130, 0.072)]), "#f2ead6")
    b.poly(ship([(-0.105, 0.072), (0.085, 0.074), (0.072, 0.092), (-0.095, 0.090)]), "#dccfae")
    for x in (-0.065, -0.005, 0.050):
        b.poly(ship([(x - 0.016, 0.088), (x + 0.016, 0.088), (x + 0.008, 0.148), (x - 0.024, 0.146)]), "#c4281e")
        b.poly(ship([(x - 0.0215, 0.128), (x + 0.0110, 0.129), (x + 0.008, 0.148), (x - 0.024, 0.146)]), "#0b0d12")
    for k in range(15):
        q = ship([(-0.150 + k * 0.0215, 0.022)])[0]
        b.disc(*q, 0.0036, "#ffc95a", n=14)
        if k < 11:
            q = ship([(-0.120 + k * 0.0215, 0.062)])[0]
            b.disc(*q, 0.0032, "#ff9f3a", n=14)
    b.line(ship([(0.125, 0.074), (0.122, 0.165)]), 0.0026, "#0b0d12")
    b.line(ship([(-0.110, 0.09), (-0.113, 0.160)]), 0.0026, "#0b0d12")
    b.line(ship([(0.200, 0.056), (0.122, 0.165), (-0.113, 0.160), (-0.188, 0.048)]), 0.0011, "#f2ead6")
    swell(1.135, 0.030, 0.47, 0.42, "#0c5f70", "#5fd0c8")
    swell(1.070, 0.026, 0.34, 0.15, "#0f7a80", "#a8f0e0")
    swell(1.005, 0.020, 0.27, 0.55, "#12949a", "#eafff8")
    b.render(cache)

    p = Art("tide_belly", -0.31, 0.12, 0.31, 0.46, 2048)
    p.frame(-0.300, 0.130, 0.300, 0.450, 0.0030, GOLD, 0.02, foil=1)
    p.frame(-0.293, 0.137, 0.293, 0.443, 0.0010, GOLD, 0.016, foil=1)
    p.rays(0, 0.18, 0.115, 0.275, 25, "#7c1a1f", 4, 176, 0.5)
    for k in range(3):
        p.ring(0, 0.18, 0.105 - 0.012 * k, 0.0022, GOLD, 0, 180, foil=1)
    p.text("WINS  OVER  THE  EDGE", 0, 0.402, 0.0180, GOLD, "deco", foil=1, spacing=1.1)
    for k in range(4):
        p.wave(-0.27, 0.27, 0.172 - 0.0085 * k, 0.0036, 0.0415, 0.0022, GOLD, phase=0.25 * k, foil=1)
    p.render(cache)


SURF["tide_sign"] = lit("tide_sign", "#07333c")
SURF["tide_scene"] = lit("tide_scene", "#0a1d3a")


@surf("tide_belly")
def _(n):
    d = SURF["enamel_ox"](n)
    c, cover, foil = n.art("tide_belly", n.x, n.y)
    g = metal(n, BRASS, (0.14, 0.26), tarnish="#7a5120", tar=0.2)
    d["c"] = n.mix(n.mix(d["c"], c, cover * 0.9), g["c"], foil)
    d["m"] = n.max(d["m"], foil)
    d["r"] = n.lerp(d["r"], g["r"], foil)
    return d


@surf("bed_steel")
def _(n):
    """Polished steel, scored front to back by years of sliding silver."""
    d = metal(n, "#c3c7ca", (0.10, 0.24), n.x, 0.16, tarnish="#8d8a82", tar=0.25)
    k = n.ss(n.noise(n.vec(n.x * 900, n.z * 9, 0), 1.0, 2), 0.66, 0.74)
    d["r"] = d["r"] + k * 0.18
    d["c"] = n.mix(d["c"], "#8f9397", k * 0.5)
    return d


@propset("pusher_cabinet")
def _(cache):
    art_pusher(cache)
    art_dollar(cache)
    bx, by, bz = BED
    W = 0.43
    side = [(-0.36, 0.0), (0.31, 0.0), (0.33, 0.12), (0.33, 0.78), (0.385, 0.845), (0.385, 0.895), (0.345, 0.930), (0.290, 1.490), (0.345, 1.535), (0.345, 1.755), (0.250, 1.86), (-0.36, 1.86)]
    side = fillet(side, [0.02, 0.02, 0.04, 0.05, 0.03, 0.02, 0.02, 0.03, 0.03, 0.05, 0.08, 0.05], 5, True)
    port = (0.020, 1.225, 0.125)
    p = spread([extrude(side, 0.028, "enamel_teal", "x", r=0.006, seg=3, holes=[circle(port[2], 40, port[0], port[1])], cut=0.4)], [T(W - 0.014, 0, 0), T(-W + 0.014, 0, 0)])
    # Portholes in the sides: a brass ring, eight bolts.
    ring = [lathe(fillet([(0.118, -0.004), (0.118, 0.010), (0.124, 0.014), (0.140, 0.012), (0.150, 0.006), (0.150, 0.0)][::-1], 0.002, 3), "brass_turned", 56, dens=0.9)] + spread(hexbolt("brass", 0.0055, 0.0045), [R("y", 45 * k + 22.5) @ T(0.137, 0.0105, 0) for k in range(8)])
    p += spread(ring, [T(s * W, port[1], port[0]) @ R("z", -90 * s) for s in (1, -1)])
    p += spread([box(0.010, 0.011, 0.62, "chrome", 0.0045, 2, cut=0.35)], [T(s * W, y, -0.012) for s in (1, -1) for y in (0.660, 0.688, 0.716)])
    p += spread([tube([(0, y, z) for z, y in side], 0.0062, "chrome", 8, closed=True, step=0.3, dens=0.7)], [T(W - 0.001, 0, 0), T(-W + 0.001, 0, 0)])
    # The front below: a belly panel, the payout mouth, a kick plate.
    iw = 2 * W - 0.056
    mouth = rrect(0.40, 0.120, 0.045, 7, 0, 0.590)
    p += [extrude(rrect(iw, 0.660, 0.002, 1, 0, 0.450), 0.020, "enamel_teal", "z", holes=[mouth], at=(0, 0, 0.315), cut=0.35), box(iw, 0.110, 0.020, "alu_x", 0.004, at=(0, 0.065, 0.316)),
          extrude(rrect(0.62, 0.34, 0.03, 5, 0, 0.29), 0.010, "tide_belly", "z", r=0.003, at=(0, 0, 0.329), r_back=0, cut=0.4, dens=1.4), tube([(px, py, 0.327) for px, py in rrect(0.41, 0.130, 0.05, 7, 0, 0.590)], 0.0085, "brass", 12, closed=True)]
    p += [sweep([(-0.205, 0.590, 0), (0.205, 0.590, 0)], fillet([(-0.18, 0.055), (-0.18, 0.062), (-0.325, 0.062), (-0.325, 0.055)], 0.001, 1, True), "steel_dark", dens=0.4)]
    # The tray: a long scoop of polished steel standing out of the mouth.
    p += scoop_sheet() + [box(0.40, 0.14, 0.004, "jar_wall", 0.001, 1, at=(0, 0.60, 0.166), dens=0.5)]
    fresh, worn = coin("sheet_silver_new"), coin("sheet_silver_worn")
    p += [(worn if i % 2 else fresh).dup(m) for i, m in enumerate(at_rest("tray"))]
    # The ledge the player leans on: coin slot, aiming wheel, button.
    p += [extrude(fillet([(0.300, 0.775), (0.330, 0.775), (0.385, 0.842), (0.385, 0.896), (0.345, 0.930), (0.318, 0.930), (0.318, 0.900), (0.300, 0.900)], [0, 0.03, 0.03, 0.02, 0.01, 0.002, 0, 0], 4, True), iw, "alu_x", "x", cut=0.4)]
    lean = math.degrees(math.atan2(0.040, 0.034))
    face = lambda x, up=0.0: T(x, 0.913, 0.365) @ R("x", lean) @ T(0, up, 0)
    p += place([lathe(fillet([(0.030, -0.004), (0.030, 0.004), (0.024, 0.008), (0.021, 0.008)], 0.001, 2), "chrome_turned", 36)], face(0.0))
    p += place([box(0.070, 0.006, 0.034, "chrome", 0.002), box(0.046, 0.0008, 0.0042, "slotblack", 0.0003, 1, at=(0, 0.0031, 0))] + spread(screw("brass", 0.0026, 0.001), [T(-0.029, 0.003, 0), T(0.029, 0.003, 0)]), face(-0.20, 0.001))
    knob = [lathe(fillet([(0.030, -0.004), (0.030, 0.003), (0.020, 0.007), (0.012, 0.009), (0.012, 0.020), (0.024, 0.022), (0.0265, 0.025), (0.0265, 0.034), (0.024, 0.037), (0, 0.038)], 0.001, 2), "bakelite", 40)]
    knob += spread([box(0.003, 0.010, 0.0035, "ivory", 0.0008, 1)], [R("y", 30 * k) @ T(0.0262, 0.0295, 0) for k in range(12)])
    p += place(knob, face(0.20))
    # Inside: the polished bed, its brass lip, the walls, and the dark below.
    p += [extrude([(-HW, bz + BACK), (HW, bz + BACK), (HW, bz + EDGE), (-HW, bz + EDGE)], 0.014, "bed_steel", "y", r=0.0012, seg=1, at=(0, by - 0.007, 0), cut=0.28, dens=1.2, r_back=0),
          box(2 * HW, 0.040, 0.006, "brass", 0.002, at=(0, by - 0.0225, bz + EDGE - 0.0035))]
    wz0, wz1 = -0.300, bz + GUT
    wall = [box(0.128, 0.200, wz1 - wz0, "enamel_ox", 0.004, 2, at=(HW + 0.064, by - 0.020, (wz0 + wz1) / 2), dens=0.8), box(0.006, 0.090, wz1 - wz0 - 0.004, "chrome", 0.002, 1, at=(HW + 0.0031, by + 0.040, (wz0 + wz1) / 2)),
            tube([(HW + 0.004, by + 0.0855, wz0 + 0.01), (HW + 0.004, by + 0.0855, wz1 - 0.004), (HW + 0.004, by - 0.06, wz1 - 0.004)], 0.0055, "brass", 10, smooth=0.012),
            box(0.004, 0.130, 0.190, "brass", 0.0015, 1, at=(HW + 0.0021, by - 0.0665, wz1 + 0.095)), box(0.126, 0.004, 0.225, "steel_dark", 0.001, 1, dens=0.4).at(T(HW + 0.064, by - 0.130, wz1 + 0.10) @ R("x", 14))]
    p += flat(wall) + dups(wall, S(-1, 1, 1))
    p += [box(2 * HW, 0.004, 0.160, "steel", 0.001, 1, dens=0.6).at(T(0, by - 0.118, bz + EDGE + 0.066) @ R("x", -18)), box(iw, 0.004, 0.64, "slotblack", 0.001, 1, at=(0, by - 0.155, 0.0), dens=0.25)]
    # A brass chute across the top of the back glass, where the coins come down.
    p += spread([tube([(-0.400, by + 0.142, 0), (0.400, by + 0.142, 0)], 0.0055, "brass", 10, step=0.3, dens=0.9)], [T(0, 0, bz - 0.160), T(0, 0, bz - 0.112)])
    p += spread([box(0.0035, 0.045, 0.046, "brass", 0.001, 1, dens=0.8)], [T(-0.24 + 0.048 * k, by + 0.142, bz - 0.136) for k in range(11)])
    p += spread([box(0.010, 0.29, 0.010, "chrome", 0.002, 2)], [T(s * (HW + 0.006), by + 0.155, bz - 0.175) for s in (-1, 1)])
    # Backing, roof, sign box.
    p += [box(iw, 1.80, 0.014, "steel_dark", 0.003, 1, at=(0, 0.935, -0.335), dens=0.4), box(iw, 0.014, 0.60, "enamel_black", 0.003, 1, at=(0, 1.846, -0.045), dens=0.4),
          box(iw, 0.012, 0.62, "enamel_cream", 0.003, 1, at=(0, 1.520, -0.010), dens=0.5)]
    p += [extrude(rrect(iw, 0.222, 0.004, 1, 0, 1.645), 0.016, "alu_cast", "z", holes=[rrect(0.756, 0.184, 0.02, 5, 0, 1.645)], at=(0, 0, 0.330)), tube([(px, py, 0.339) for px, py in rrect(0.762, 0.190, 0.023, 5, 0, 1.645)], 0.0048, "brass", 8, closed=True),
          box(iw, 0.012, 0.012, "chrome", 0.004, 2, at=(0, 1.502, 0.296))]
    roof = fillet([(0.336, 1.752), (0.345, 1.756), (0.250, 1.860), (0.240, 1.852)], 0.004, 2, True)
    p += [extrude(roof, iw, "enamel_teal", "x", cut=0.4)]
    p += spread([box(0.16 - 0.03 * k, 0.012, 0.012, "chrome", 0.005, 2) for k in range(1)], [T(0, 1.782 + 0.020 * k, 0.327 - 0.0183 * k) for k in range(4)])
    sock = spread(hexbolt("steel", 0.011, 0.008), [T(sx * 0.30, 0.125, 0.3265) @ Z for sx in (-1, 1)])
    p += sock
    glow = [extrude(rrect(0.750, 0.178, 0.018, 5, 0, 1.645), 0.006, "tide_sign", "z", at=(0, 0, 0.327), cut=0.4, dens=1.3), extrude(rrect(0.800, 0.600, 0.001, 1, 0, 1.200), 0.006, "tide_scene", "z", at=(0, 0, -0.318), cut=0.4, dens=1.2)]
    glow += place([lathe(fillet([(0.0205, 0.002), (0.0205, 0.012), (0.016, 0.0175), (0, 0.019)], 0.002, 3), "neon_red", 32)], face(0.0))
    glow += spread([tube([(-0.385, 1.496, 0), (0.385, 1.496, 0)], 0.0065, "neon_amber", 10, step=0.3, dens=0.5)], [T(0, 0, 0.255)])
    glow += spread([tube([(0, 0.955, 0.3385), (0, 1.480, 0.2870)], 0.0055, "neon_teal", 10, step=0.3, dens=0.5)], [T(s * 0.392, 0, 0) for s in (-1, 1)])
    tilt = math.degrees(math.atan2(0.055, 0.560))
    glass = [box(iw - 0.034, 0.566, 0.004, "pane", 0.001, 1, dens=0.6).at(T(0, 1.212, 0.3165) @ R("x", -tilt)), box(2 * HW, 0.290, 0.006, "pane", 0.001, 1, dens=0.6, at=(0, by + SHELF_T + 0.0012 + 0.145, bz - 0.175))]
    glass += spread([lathe([(0.119, 0.0), (0.119, 0.004), (0, 0.004)], "pane", 40, dens=0.6)], [T(s * (W - 0.004), port[1], port[0]) @ R("z", -90 * s) for s in (1, -1)])
    shelf = [box(2 * HW - 0.002, SHELF_T - 0.0004, 0.24, "bed_steel", 0.0012, 1, dens=1.2, cut=0.28), box(2 * HW - 0.004, 0.0055, 0.0022, "brass", 0.0008, 1, at=(0, 0.004, 0.1201))]
    meta("pusher_cabinet", bed_origin=list(BED), bed_y=by, bed={"half_width": HW, "back_z": BACK, "win_edge_z": EDGE, "walls_end_z": GUT, "back_glass_z": -0.175, "about": "measured from bed_origin"},
         shelf_home=[0, by + SHELF_T / 2, round(bz - 0.165, 4)], shelf_stroke=STROKE, coin_radius=COIN_R, coin_thickness=2 * COIN_E, button=[0, 0.925, 0.375], payout_tray=[0, 0.55, 0.30],
         tray_lamp={"at": [0, 0.640, 0.225], "size": [0.30, 0.010], "colour": [1.0, 0.80, 0.52], "watts": 0.35, "back": 0, "about": "a small warm light under the roof of the payout mouth, pointing down"})
    meta("pusher_cabinet.shelf", origin="its middle", sits_at=[0, by + SHELF_T / 2, round(bz - 0.165, 4)], slides="+z by up to shelf_stroke")
    meta("pusher_cabinet.glass", about="front, back and porthole panes: draw see-through")
    meta("pusher_cabinet.glow", about="sign, scene, tubes and button: draw glowing")
    meta("pusher_coin", origin="its middle", about="lies flat: its axis is y")
    meta("pusher_coin_worn", origin="its middle", about="the same, long in use: mix the two on the bed")
    return {"pusher_coin": [fresh], "pusher_coin_worn": [worn], "pusher_cabinet": p, "pusher_cabinet.shelf": shelf, "pusher_cabinet.glow": glow, "pusher_cabinet.glass": glass}
