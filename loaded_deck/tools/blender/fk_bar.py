"""The bar and what goes with it: counter, stool, tub chair, chandelier, tumbler, bottles.

The look is a 1950s liner's: spun and cast aluminium, channelled leather, etched glass
lit from behind, everything that could slide bolted down. Every label is invented.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import (ISLE, PI, Part, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, hexbolt, lathe, pad, piping, place, rad, ring_of, rrect,
                    screw, sphere, spread, sweep, tube)
from fk_joinery import ccw, deck_flange, inset, rim, rim_open
from fk_kit import meta, propset
from fk_machines import Z, knurl, lit
from fk_surface import SURF, metal, smudge, surf

ETCH, MIST, DEEP = "#eafff6", "#8fe6da", "#06485a"


# --- The counter ----------------------------------------------------------------------------

PANELS = (-1.41, -0.47, 0.47, 1.41)


def art_etched(cache):
    """Four lit panels of etched glass: jellyfish, octopus, seahorse, sailfish."""
    a = Art("etched", -1.65, 0.19, 1.65, 0.89, 8192)
    for i, cx in enumerate(PANELS):
        for k in range(24):
            y0 = 0.20 + 0.68 * k / 24
            t = k / 23
            col = "#%02x%02x%02x" % tuple(int(p + (q - p) * t) for p, q in zip((4, 58, 82), (30, 150, 150)))
            a.rect(cx - 0.19, y0, cx + 0.19, y0 + 0.0290, col)
        for k in range(5):  # shafts of light from above
            x = cx - 0.15 + 0.075 * k
            a.poly([(x, 0.88), (x + 0.028, 0.88), (x + 0.005 - 0.02 * (k - 2), 0.36), (x - 0.012 - 0.02 * (k - 2), 0.36)], "#2fa3a4")
        rng = np.random.default_rng(20 + i)
        for _ in range(11):
            x, y, r = cx + rng.uniform(-0.16, 0.16), rng.uniform(0.26, 0.84), rng.uniform(0.003, 0.009)
            a.ring(x, y, r, 0.0016, MIST, n=28)
        for s in (-1, 1):  # weed at the foot
            for k in range(3):
                x = cx + s * (0.165 - 0.026 * k)
                h = 0.17 - 0.042 * k
                a.line([(x + 0.009 * math.sin(6.5 * q / 14 + k), 0.20 + h * q / 14) for q in range(15)], 0.011, ("#0d6f6d", "#138c80", "#25aa94")[k], taper=lambda t: 1.1 - t)
        a.frame(cx - 0.1755, 0.2155, cx + 0.1755, 0.8645, 0.0024, ETCH, 0.014)
        a.frame(cx - 0.1690, 0.2220, cx + 0.1690, 0.8580, 0.0009, ETCH, 0.010)

    x, y = PANELS[0], 0.640  # jellyfish
    dome = [(x + 0.098 * math.cos(rad(q)), y + 0.092 * math.sin(rad(q))) for q in range(0, 181, 6)]
    hem = [(x - 0.098 + 0.196 * k / 48, y - 0.010 * abs(math.sin(PI * k / 8))) for k in range(49)]
    a.poly(dome + hem[1:-1], MIST)
    for k in range(1, 6):
        q = -1 + k / 3
        a.line([(x + 0.090 * q * math.cos(rad(t)), y + 0.004 + 0.080 * math.sin(rad(t))) for t in range(0, 91, 9)], 0.0022, "#2f9b9b")
    a.line(dome, 0.0045, ETCH)
    a.line(hem, 0.0040, ETCH)
    a.disc(x - 0.040, y + 0.054, 0.013, ETCH, ry=0.006, rot=42)
    for k in range(9):
        q = -1 + k / 4
        L = 0.255 - 0.06 * abs(q) + 0.02 * (k % 2)
        a.line([(x + 0.082 * q + 0.014 * math.sin(3.0 * PI * t / 30 + k * 0.9) * (t / 30), y - 0.004 - L * t / 30) for t in range(31)], 0.0052, ETCH if k % 2 else MIST, taper=lambda t: 1.1 - t)
    for q in (-0.028, 0.004, 0.032):
        a.line([(x + q + 0.011 * math.sin(4.0 * PI * t / 30 + q * 90), y - 0.004 - 0.165 * t / 30) for t in range(31)], 0.0160, ETCH, taper=lambda t: 1.05 - t)

    x, y = PANELS[1], 0.600  # octopus
    for s in (-1, 1):
        for k, (ang, L, curl) in enumerate(((8, 0.175, 2.6), (-22, 0.205, -2.9), (-50, 0.225, 2.7), (-76, 0.245, -2.4))):
            p, h, pts = np.array([x + s * 0.036, y - 0.028]), rad(ang), []
            n = 46
            for j in range(n + 1):
                pts.append(tuple(p))
                t = j / n
                h += curl * (1 if k % 2 == 0 else -1) * (1 if k % 2 == 0 else -1) * (0.9 * math.sin(PI * 1.1 * t) + 5.0 * max(0, t - 0.62)) / n
                p = p + np.array([s * math.cos(h), math.sin(h)]) * L / n * (1.25 - 0.6 * t)
            a.line(pts, 0.026, MIST if k % 2 else ETCH, taper=lambda t: 1.08 - t)
            for j in range(4, 34, 4):
                a.disc(*pts[j], 0.0034 * (1.15 - j / 46), "#1f8f92", n=16)
    a.disc(x, y + 0.075, 0.066, ETCH, ry=0.082)
    a.disc(x, y - 0.012, 0.052, ETCH, ry=0.038)
    for s in (-1, 1):
        a.disc(x + s * 0.027, y + 0.006, 0.0125, DEEP, ry=0.0105)
        a.disc(x + s * 0.027, y + 0.006, 0.0085, ETCH, ry=0.0030)
        a.ring(x + s * 0.027, y + 0.010, 0.017, 0.0026, "#5cc4bb", 20, 160)
    for k in range(7):
        a.disc(x + (k - 3) * 0.013, y + 0.098 + 0.016 * math.cos(k * 1.9), 0.0036, "#5cc4bb", n=16)

    x, y = PANELS[2], 0.545  # seahorse
    t = np.linspace(0, 1, 60)
    spine = []
    p, h = np.array([x + 0.004, y + 0.158]), rad(-128)
    for q in t:
        spine.append(tuple(p))
        turn = (3.0 * (q < 0.20) + 1.6 * (0.2 <= q < 0.45) - 2.0 * (0.45 <= q < 0.62) - 5.2 * (0.62 <= q < 0.8) - 17.0 * (q >= 0.8))
        h += turn / 60
        p = p + np.array([math.cos(h), math.sin(h)]) * 0.47 / 60
    width = lambda q: 0.55 + 1.35 * math.exp(-((q - 0.33) / 0.16) ** 2) if q < 0.45 else max(0.14, 1.32 * (1 - q) ** 0.9 + 0.12)
    a.line(spine, 0.037, ETCH, taper=width)
    sp = np.array(spine)
    tg = np.gradient(sp, axis=0)
    tg /= np.linalg.norm(tg, axis=1, keepdims=True)
    nn = np.stack([-tg[:, 1], tg[:, 0]], axis=1)
    for j in range(5, 48, 3):
        w = 0.0165 * width(j / 59)
        a.line([tuple(sp[j] - nn[j] * w), tuple(sp[j] + tg[j] * 0.004), tuple(sp[j] + nn[j] * w)], 0.0022, "#5cc4bb")
        a.poly([tuple(sp[j] - nn[j] * w - tg[j] * 0.005), tuple(sp[j] - nn[j] * w + tg[j] * 0.005), tuple(sp[j] - nn[j] * (w + 0.008))], ETCH)
    hx, hy = x + 0.012, y + 0.176
    a.disc(hx, hy, 0.034, ETCH, ry=0.028, rot=-20)
    a.line([(hx + 0.020, hy - 0.006), (hx + 0.074, hy - 0.030)], 0.017, ETCH, taper=lambda q: 1.1 - 0.35 * q)
    a.disc(hx + 0.076, hy - 0.031, 0.0085, ETCH)
    a.disc(hx + 0.010, hy + 0.004, 0.0078, DEEP)
    a.disc(hx + 0.012, hy + 0.006, 0.0026, ETCH)
    for k in range(5):
        q = rad(70 + 24 * k)
        a.line([(hx - 0.010, hy + 0.014), (hx - 0.010 + 0.036 * math.cos(q), hy + 0.014 + 0.036 * math.sin(q))], 0.0070, ETCH, taper=lambda t: 1.1 - 0.8 * t)
    j = 22
    for k in range(6):
        c, d = sp[j + k * 2 - 4] - nn[j] * 0.024, -nn[j] * 0.040 + tg[j] * (k - 2.5) * 0.010
        a.line([tuple(c), tuple(c + d)], 0.0065, MIST, taper=lambda t: 1.0 - 0.4 * t)

    x, y = PANELS[3], 0.585  # sailfish, leaping
    c, d = math.cos(rad(38)), math.sin(rad(38))
    P = lambda pts: [(x + p * c - q * d, y + p * d + q * c) for p, q in pts]
    bend = lambda p: -2.0 * p * p
    up = [(-0.135 + 0.235 * k / 20, 0) for k in range(21)]
    half = lambda p: 0.030 * math.sin(PI * min(1, max(0, (p + 0.150) / 0.262)) ** 1.35) ** 0.8 + 0.003
    sail = [(-0.075 + 0.120 * k / 12, bend(-0.075 + 0.120 * k / 12) + half(-0.075 + 0.120 * k / 12) + (0.030 + 0.062 * math.sin(PI * (k / 12) ** 0.8)) * (1.0 if k % 2 else 0.88)) for k in range(13)]
    a.poly(P([(-0.085, bend(-0.085) + 0.010)] + [(0.055, bend(0.055) + 0.010)] + sail[::-1]), MIST)
    for q in sail:
        a.line(P([(q[0] * 0.92, bend(q[0]) + 0.015), q]), 0.0020, "#2f9b9b")
    a.poly(P([(p, bend(p) + half(p)) for p, _ in up] + [(0.195, bend(0.10) - 0.028)] + [(p, bend(p) - half(p)) for p, _ in up[::-1]]), ETCH)
    a.poly(P([(-0.130, bend(-0.13) + 0.006), (-0.205, bend(-0.13) + 0.062), (-0.168, bend(-0.13) - 0.004), (-0.190, bend(-0.13) - 0.074), (-0.130, bend(-0.13) - 0.006)]), ETCH)
    a.poly(P([(0.035, -0.024), (-0.030, -0.092), (0.012, -0.030)]), ETCH)
    a.line(P([(p, bend(p) - 0.004) for p, _ in up[2:-1]]), 0.0022, "#5cc4bb")
    a.disc(*P([(0.082, bend(0.082) + 0.005)])[0], 0.0056, DEEP)
    for k in range(3):
        a.wave(x - 0.150, x + 0.150, 0.300 + 0.024 * k, 0.007, 0.075, 0.0042, (MIST, ETCH, MIST)[k], phase=0.3 * k)
    a.render(cache)


SURF["etched"] = lit("etched", DEEP)


def channel(w, y0, y1, depth, mat):
    """One upright roll of channelled leather, facing +Z."""
    def f(u, v):
        x = 2 * u - 1
        e = min(1.0, min(v, 1 - v) * (y1 - y0) / 0.028)
        return (x * w / 2, y0 + (y1 - y0) * v, depth * (1 - abs(x) ** 2.4) ** 0.62 * math.sqrt(max(0.0, 1 - (1 - e) ** 2)))
    return grid(lambda u, v: f(0.5 - 0.5 * math.cos(PI * u), v if v in (0, 1) else (0.5 - 0.5 * math.cos(PI * v)) * 0.35 + v * 0.65), 8, 14, mat)


def along(run, step, exact=False):
    """Evenly spaced (x, z, heading in degrees, room) down a counter-clockwise run; the heading faces
    outward. exact: keep the step as given, with one spot dead centre."""
    p = np.array(run, float)
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    n = max(1, round(d[-1] / step))
    if exact:
        n = 2 * int((d[-1] / 2 - step / 2) / step) + 1
    out = []
    for i in range(n):
        s = d[-1] / 2 + (i - (n - 1) / 2) * step if exact else d[-1] * (i + 0.5) / n
        at = lambda e: np.array([np.interp(s + e, d, p[:, 0]), np.interp(s + e, d, p[:, 1])])
        t = at(0.004) - at(-0.004)
        out.append((*at(0), math.degrees(math.atan2(t[1], -t[0])), step if exact else d[-1] / n))
    return out


@propset("bar_counter")
def _(cache):
    art_etched(cache)
    L, D, H = 4.80, 0.80, 1.08
    top = ccw(fillet([(L / 2, -D / 2), (L / 2, D / 2), (-L / 2, D / 2), (-L / 2, -D / 2)], [0.03, 0.36, 0.36, 0.03], 12, True))
    bx, z0, z1 = 2.27, -0.36, 0.25
    body = ccw(fillet([(bx, z0), (bx, z1), (-bx, z1), (-bx, z0)], [0.01, 0.25, 0.25, 0.01], 12, True))
    q = np.array(body)
    k = int(np.argmin(np.hypot(q[:, 0] - bx, q[:, 1] - z0 - 0.02)))
    run = body[k:] + body[:k]
    run = [p for p in run if p[1] > z0 + 0.001]  # everything but the barman's side
    p = [extrude(body, 0.86, "lacquer_black", "y", cut=0.6, at=(0, 0.55, 0), dens=0.3), extrude(inset(body, 0.055), 0.13, "bakelite", "y", cut=0.6, at=(0, 0.065, 0), dens=0.5)]
    p += [extrude(top, 0.046, "mahog_x", "y", r=0.012, seg=3, cut=0.6, at=(0, H - 0.023, 0), dens=1.1)]
    p += [rim(top, circle(0.0052, 8, 0.0005, H - 0.0165 - 0.0130 * k), "chrome", step=0.2, dens=0.7) for k in (0, 1)]
    p += [rim(inset(top, 0.085), [(-0.0025, H - 0.001), (0.0025, H - 0.001), (0.0025, H + 0.0004), (-0.0025, H + 0.0004)], "brass", step=0.2, dens=0.8),
          rim(inset(top, 0.094), [(-0.0010, H - 0.001), (0.0010, H - 0.001), (0.0010, H + 0.0004), (-0.0010, H + 0.0004)], "brass", step=0.2, dens=0.5)]
    # Cornice, three steps of aluminium, and the plinth band.
    p += [rim_open(run, fillet([(-0.02, 0.900), (0.026, 0.900), (0.030, 0.912), (0.030, 0.930), (0.046, 0.936), (0.046, 0.960), (0.062, 0.966), (0.062, 1.034), (-0.02, 1.034)], 0.004, 2, True), "alu", step=0.18, dens=0.9),
          rim_open(run, fillet([(-0.02, 0.122), (0.032, 0.122), (0.032, 0.150), (0.026, 0.160), (-0.02, 0.160)], 0.004, 2, True), "alu", step=0.18, dens=0.8), rim_open(run, circle(0.0050, 8, 0.032, 0.136), "brass", step=0.18, dens=0.6)]
    rolls = [channel(0.0640, 0.158, 0.902, 0.026, "leather_ox") for _ in range(5)]
    first = set()
    for i, (x, z, h, w) in enumerate(along(run, 0.94 / 15, exact=True)):  # the panels stand 15 rolls apart
        if z > z1 - 0.004 and any(abs(x - c) < 0.190 for c in PANELS):
            continue
        j = (i * 7) % 5
        m = T(x, 0, z) @ R("y", h) @ S(w / 0.0640, 1, 1)
        p.append(rolls[j].dup(m) if j in first else rolls[j].at(m))
        first.add(j)
    fr = [extrude(rrect(0.416, 0.716, 0.030, 5), 0.032, "alu_cast", "z", r=0.007, seg=3, holes=[rrect(0.362, 0.660, 0.018, 5)], r_back=0), tube([(x, y, 0.0135) for x, y in rrect(0.374, 0.674, 0.022, 5)], 0.0042, "brass", 8, closed=True)]
    fr += spread(screw("brass", 0.0045, 0.0018), [T(sx * 0.1935, sy * y, 0.0158) @ Z @ R("y", 25 * k) for k, (sx, sy, y) in enumerate(((1, 1, 0.31), (-1, 1, 0.31), (-1, -1, 0.31), (1, -1, 0.31), (1, 1, 0.0), (-1, 1, 0.0)))])
    p += spread(fr, [T(c, 0.540, z1 + 0.020) for c in PANELS])
    glow = [extrude(rrect(0.366, 0.664, 0.018, 5, c, 0.540), 0.006, "etched", "z", at=(0, 0, z1 + 0.015), dens=1.9) for c in PANELS]
    tubes = rim_open(run, circle(0.0065, 8, 0.0745, 1.018), "neon_teal", step=0.2, dens=0.35)
    # The foot rail on cast brackets.
    fp = [(x, z) for x, z in run if z > -0.27]
    out_ = lambda d: [tuple(np.array(c)) for c in rim_offset(fp, d)]
    p += [tube([(x, 0.190, z) for x, z in out_(0.112)], 0.0245, "brass", 18, step=0.16, dens=0.9)]
    ends = out_(0.112)
    for (x, z), s in ((ends[0], 1), (ends[-1], -1)):
        p.append(sphere(0.029, "brass_turned", 24, 12, 0.8).at(T(x, 0.190, z)))
    br = [tube([(0, 0.185, 0.112), (0, 0.150, 0.100), (0, 0.115, 0.055), (0, 0.105, 0.0)], 0.0135, "brass", 12, smooth=0.03), lathe([(0.0310, -0.017), (0.0310, 0.017)], "brass_turned", 24, dens=0.7).at(T(0, 0.190, 0.112) @ R("z", 90)),
          lathe([(0.0245, -0.0195), (0.0310, -0.017)][::-1], "brass_turned", 24, dens=0.5).at(T(0, 0.190, 0.112) @ R("z", 90)), lathe(fillet([(0.034, -0.02), (0.034, 0.004), (0.016, 0.012), (0, 0.013)], 0.002, 2), "brass", 24, dens=0.8).at(T(0, 0.105, -0.012) @ Z)]
    ms = [T(x, 0, z) @ R("y", h) for x, z, h, _ in along(fp, 0.80)]
    p += spread(br, ms)
    # The barman's side: a steel rail of cupboards under the slab.
    door = [box(0.530, 0.660, 0.018, "mahog_y", 0.004, cut=0.4, dens=0.8), extrude(rrect(0.430, 0.560, 0.020, 4), 0.006, "panel_ox", "z", r=0.002, at=(0, 0, 0.011), r_back=0, dens=0.7), tube([(x, y, 0.0125) for x, y in rrect(0.438, 0.568, 0.023, 4)], 0.0030, "brass", 8, closed=True, dens=0.7),
            tube([(0.237, -0.055, 0.008), (0.237, -0.055, 0.034), (0.237, 0.055, 0.034), (0.237, 0.055, 0.008)], 0.0048, "chrome", 10, smooth=0.012)]
    p += spread(door, [T(-1.943 + 0.5553 * k, 0.520, z0 - 0.008) @ R("y", 180) for k in range(8)])
    p += [box(2 * bx - 0.04, 0.100, 0.020, "alu_x", 0.004, 2, cut=0.6, at=(0, 0.918, z0 - 0.008), dens=0.7), box(2 * bx - 0.04, 0.050, 0.020, "alu_x", 0.004, 2, cut=0.6, at=(0, 0.150, z0 - 0.008), dens=0.6)]
    trough = fillet([(-0.052, 0.885), (-0.150, 0.885), (-0.154, 0.965), (-0.150, 0.965), (-0.146, 0.889), (-0.052, 0.889)], 0.002, 2, True)
    p += [sweep([(-0.9, 0, z0 + 0.034), (0.9, 0, z0 + 0.034)], [(-o, y) for o, y in trough], "steel", dens=0.6, step=0.4, up=(0, 1, 0))]
    mat_ = [box(0.62, 0.007, 0.115, "rubber_black", 0.003, 2, dens=0.8)] + spread([box(0.60, 0.003, 0.004, "rubber_black", 0.0015, 1, dens=0.4)], [T(0, 0.0045, -0.045 + 0.0113 * k) for k in range(9)])
    p += spread(mat_, [T(x, H + 0.0035, -0.225) for x in (-1.20, 1.20)])
    meta("bar_counter", top_y=H, drinkers="+z", barman="-z", foot_rail_y=0.19)
    meta("bar_counter.glow", about="the four etched panels and the tube under the top: draw glowing")
    return {"bar_counter": p, "bar_counter.glow": glow + [tubes]}


def rim_offset(run, d):
    """An open counter-clockwise run moved outward by d."""
    p = np.array(run, float)
    t = np.gradient(p, axis=0)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    return p + np.stack([t[:, 1], -t[:, 0]], axis=1) * d


# --- Seats --------------------------------------------------------------------------------------

@propset("seats")
def _(cache):
    n = 40
    st = [lathe(fillet([(0.0, 0.0), (0.205, 0.0), (0.205, 0.010), (0.190, 0.018), (0.130, 0.026), (0.075, 0.050), (0.045, 0.095), (0.036, 0.130), (0.036, 0.150)], 0.006, 3), "alu", 48),
          lathe([(0.0355, 0.148), (0.041, 0.150), (0.041, 0.164), (0.0355, 0.166)], "brass", 32, dens=0.8), lathe([(0.033, 0.160), (0.033, 0.640)], "chrome", 32, dens=0.9),
          lathe(fillet([(0.033, 0.560), (0.046, 0.565), (0.046, 0.600), (0.060, 0.625), (0.120, 0.655), (0.165, 0.664), (0.165, 0.670)], 0.005, 3), "alu", 40, dens=0.8)]
    st += spread(hexbolt("steel", 0.0095, 0.007), [R("y", 60 * k + 30) @ T(0.176, 0.0155, 0) for k in range(6)])
    st += [tube([(0.172 * math.cos(2 * PI * k / 48), 0.262, 0.172 * math.sin(2 * PI * k / 48)) for k in range(48)], 0.0115, "chrome", 12, closed=True)]
    arm = [tube([(0.030, 0.262, 0), (0.168, 0.262, 0)], 0.0085, "chrome", 12), lathe([(0.0355, 0.245), (0.044, 0.247), (0.044, 0.277), (0.0355, 0.279)], "chrome_turned", 32, 0, 90, dens=0.8)]
    st += ring_of(arm, 4, 45)
    st += [lathe([(0.176, 0.668), (0.184, 0.668), (0.184, 0.670)] + [(0.184 + 0.0045 * math.sin(PI * (j % 6) / 6), 0.670 + 0.0375 * j / 18) for j in range(1, 18)] + [(0.184, 0.708), (0.178, 0.709)], "chrome_turned", 56), lathe([(0.0, 0.667), (0.178, 0.667)], "steel_dark", 32, dens=0.4)]

    def seat(u, v):  # twelve gores meeting at a button
        a = 2 * PI * u
        g = abs(math.cos(6 * a)) ** 0.35
        t = v
        if t < 0.35:
            q = t / 0.35 * PI / 2
            r, y = 0.176 + 0.016 * math.sin(min(PI, q * 1.55)) - 0.010 * (t / 0.35) ** 3, 0.707 + 0.040 * (1 - math.cos(q))
            r, y = r + 0.003 * (g - 1), y
        else:
            q = (t - 0.35) / 0.65
            r = (0.166 + 0.016 * math.sin(1.55 * PI / 2) + 0.003 * (g - 1)) * (1 - q)
            y = 0.747 + 0.016 * math.sin(PI * min(1.0, q * 1.12) * 0.5 + 0.0) - 0.013 * max(0.0, q - 0.80) / 0.20 + 0.0045 * (g - 1) * min(1, 6 * (1 - q))
        return (r * math.cos(a), y, r * math.sin(a))
    c = grid(seat, 96, 40, "leather_teal", wrap_u=True, flip=True)
    c.uv = [[(ISLE + c.v[i][0], c.v[i][2]) for i in f] if np.mean([c.v[i][1] for i in f]) > 0.744 else w for f, w in zip(c.f, c.uv)]
    st += [c, lathe([(0.013, 0.7475), (0.013, 0.7510), (0.008, 0.7545), (0, 0.7555)], "leather_teal", 20)]
    meta("bar_stool", seat_y=0.76, about="bolted to the deck; the seat turns about y")

    # The tub chair. It faces +z; its back is at -z.
    def back_line(u):
        a = rad(-14 + 208 * u)
        return np.array([0.262 * math.cos(a), 0.010 - 0.252 * math.sin(a)]), np.array([math.cos(a), -math.sin(a) * 1.04])

    def shell(u, v):
        c_, o = back_line(u)
        o = o / np.linalg.norm(o)
        rise = 0.5 - 0.5 * math.cos(2 * PI * min(1, max(0, (u - 0.04) / 0.92)))
        y1 = 0.640 + 0.170 * rise ** 1.15
        y0 = 0.345
        end = min(1.0, min(u, 1 - u) / 0.030)
        e = math.sqrt(max(0.0, 1 - (1 - end) ** 2))
        half = 0.0300 * e
        # Round the padding: up the outside, over the top, down the channelled inside.
        w = v * 4
        g = abs(math.sin(PI * 17 * u)) ** 0.45
        if w < 1.5:
            x, y = half, y0 + (y1 - half - y0) * w / 1.5
        elif w < 2.3:
            q = (w - 1.5) / 0.8 * PI
            x, y = half * math.cos(q), y1 - half + half * math.sin(q)
        elif w < 3.8:
            x, y = -half, y1 - half + (y0 - y1 + half) * (w - 2.3) / 1.5
        else:
            x, y = -half + 2 * half * (w - 3.8) / 0.2, y0
        if 1.9 < w <= 3.8:
            x += -(0.012 * g - 0.004) * min(1.0, (w - 1.9) / 0.5) * e
        lean = (y - y0) * 0.10 * rise
        p_ = c_ + o * (x + lean)
        return (p_[0], y, p_[1])
    vs = [0, 0.12, 0.25, 0.375, 0.41, 0.4444, 0.475, 0.5083, 0.542, 0.575, 0.66, 0.75, 0.85, 0.95, 0.975]
    ch = [grid(lambda u, v: shell(u, vs[int(round(v * len(vs))) % len(vs)]), 136, len(vs), "leather_teal", wrap_v=True, close=True)]
    top_line = [shell(0.012 + 0.976 * k / 60, 0.4444) for k in range(61)]
    ch += [tube([(x, y - 0.001, z) for x, y, z in top_line], 0.0042, "leather_cream", 8, dens=0.8)]
    band = []
    for k in range(2, 59):
        c_, o = back_line(k / 60)
        o = o / np.linalg.norm(o)
        band.append((c_[0] + o[0] * 0.0315, 0.351, c_[1] + o[1] * 0.0315))
    ch += [tube([(x, y + dy, z) for x, y, z in band], 0.0048, "alu", 8, dens=0.8) for dy in (0.0, 0.0115, 0.023)]
    seat_o = fillet([(0.236, 0.245), (-0.236, 0.245), (-0.236, -0.040), (-0.150, -0.205), (0.150, -0.205), (0.236, -0.040)], [0.060, 0.060, 0.12, 0.10, 0.10, 0.12], 7, True)
    ch += [pad(seat_o, 0.088, "leather_teal", 0.012, 0.012, 8, y0=0.380), piping(inset(seat_o, 0.013), 0.4545, 0.0040, "leather_cream")]
    ch += [extrude(inset(seat_o, 0.008), 0.040, "alu", "y", r=0.006, seg=3, at=(0, 0.361, 0), dens=0.8)]
    ch += [extrude(ccw([(0.255 * math.cos(rad(a)), 0.010 - 0.245 * math.sin(rad(a))) for a in range(-10, 191, 10)]), 0.014, "alu", "y", r=0.004, at=(0, 0.345, 0), dens=0.5)]
    leg = [tube([(0.0, 0.345, 0.0), (0.030, 0.012, 0.030)], 0.0165, "alu_y", 16, scale=lambda t: 1.15 - 0.5 * t), lathe(fillet([(0.0, 0.0), (0.0145, 0.0), (0.0145, 0.012), (0.0105, 0.020), (0, 0.020)], 0.002, 2), "rubber_black", 18, dens=0.6).at(T(0.030, 0, 0.030)),
           lathe([(0.0, 0.338), (0.026, 0.338), (0.022, 0.330), (0.018, 0.328)][::-1], "chrome", 20, dens=0.7)]
    ch += spread(leg, [T(0.195, 0, 0.190), T(-0.195, 0, 0.190) @ S(-1, 1, 1), T(-0.175, 0, -0.165) @ S(-1, 1, -1), T(0.175, 0, -0.165) @ S(1, 1, -1)])
    meta("casino_chair", seat_y=0.48, faces="+z")
    return {"bar_stool": st, "casino_chair": ch}


# --- The chandelier --------------------------------------------------------------------------------

TIERS = ((0.565, -0.520, 72, 0.165), (0.400, -0.690, 52, 0.150), (0.240, -0.835, 32, 0.135))  # radius, ring height, rods, their length


@surf("frosted")
def _(n):
    """Lit opal glass, brighter toward the lamps behind it."""
    k = n.ss(n.sin(n.angle(n.z, n.x) * 12.0), -1.0, 1.0)
    return dict(c=n.mix("#ffb562", "#ffe2b0", k), r=0.35)


@surf("crystal")
def _(n):
    return dict(c="#f1f6f4", r=0.04)


@propset("chandelier")
def _(cache):
    p = [lathe(fillet([(0.012, -1.0), (0.012, -0.075), (0.030, -0.066), (0.062, -0.040), (0.105, -0.024), (0.118, -0.018), (0.118, 0.0), (0, 0.0)], 0.004, 3)[-24:], "alu", 48),
         lathe([(0.0125, -0.42), (0.0125, -0.060)], "brass", 20, dens=0.8)]
    p += [lathe(fillet([(0.0, -0.385), (0.030, -0.385), (0.052, -0.360), (0.052, -0.335), (0.034, -0.315), (0.022, -0.300), (0.022, -0.285), (0.0125, -0.275)], 0.005, 3), "brass_turned", 36)]
    p += [lathe(fillet([(0.017, -0.180), (0.024, -0.176), (0.027, -0.165), (0.024, -0.154), (0.017, -0.150), (0.0125, -0.150)], 0.002, 2), "brass_turned", 28)]
    p += spread(screw("brass", 0.0045, 0.0018), [R("y", 90 * k + 45) @ T(0.090, -0.0285, 0) @ R("x", 180) for k in range(4)])
    rods, glow = [], []
    for i, (r, y, n, L) in enumerate(TIERS):
        ring = fillet([(r - 0.020, y - 0.022), (r + 0.006, y - 0.022), (r + 0.012, y - 0.016), (r + 0.012, y - 0.004), (r + 0.018, y), (r + 0.018, y + 0.012), (r + 0.012, y + 0.018), (r - 0.020, y + 0.022)], 0.002, 2)
        p += [lathe(ring + [(r - 0.020, y - 0.022)], "alu", 96, dens=0.9), lathe([(r + 0.0170, y + 0.003), (r + 0.0215, y + 0.006), (r + 0.0170, y + 0.009)], "brass", 96, dens=0.7)]
        up = -0.350 if i == 0 else TIERS[i - 1][1]
        r0 = 0.040 if i == 0 else 0.030
        swan = [(r0 + (r - 0.012 - r0) * t, up + (y + 0.014 - up) * t ** 2.2 + 0.055 * math.sin(PI * t) * (1 - 0.6 * (i > 0)), 0) for t in (k / 14 for k in range(15))]
        p += ring_of([tube(swan, 0.0062, "brass", 8, dens=0.8)], 8 if i == 0 else 6, 11 * i)
        fin = extrude(fillet([(-0.030, 0.0), (0.014, 0.0), (0.030, 0.052), (0.018, 0.060)], [0.002, 0.004, 0.006, 0.006], 3, True), 0.0055, "alu", "z", r=0.0014, dens=0.9)
        p += ring_of([fin.at(T(r + 0.002, y + 0.017, 0))], 24 - 6 * i, 0)
        rod = [lathe([(0.0, -L), (0.0030, -L + 0.001), (0.0078, -L + 0.013), (0.0078, -0.010), (0.0050, -0.004), (0, -0.004)], "crystal", 6, dens=0.7)]
        pin = [lathe([(0.0052, -0.010), (0.0052, -0.0005), (0, 0.001)], "brass", 8, dens=0.4)]
        rods += ring_of(place(rod, T(r - 0.004, y - 0.022, 0)), n)
        p += ring_of(place(pin, T(r - 0.004, y - 0.022, 0)), n)
        glow += [lathe([(r - 0.030, y - 0.022 - L * 0.80), (r - 0.024, y - 0.030)], "frosted", 72, dens=0.8), lathe([(r - 0.030, y - 0.022 - L * 0.80), (r - 0.060, y - 0.022 - L * 0.86), (max(0.0, r - 0.19), y - 0.022 - L * 0.86)][::-1], "frosted", 72, dens=0.6)]
    p += [lathe([(0.0125, -0.98), (0.0125, -0.36)], "brass", 16, dens=0.6), lathe(fillet([(0.0, -1.050), (0.007, -1.046), (0.012, -1.034), (0.008, -1.022), (0.020, -1.010), (0.034, -0.992), (0.034, -0.980), (0.060, -0.972), (0.060, -0.964), (0, -0.962)], 0.003, 3), "brass_turned", 36)]
    meta("chandelier", origin="its hook in the ceiling", hangs=1.05, across=1.18, about="swing it, its .glass and its .glow together about the origin")
    meta("chandelier.glow", about="lit opal glass")
    meta("chandelier.glass", about="crystal rods: draw see-through")
    return {"chandelier": p, "chandelier.glow": glow, "chandelier.glass": rods}


# --- On the bar --------------------------------------------------------------------------------------

def around(n):
    """Metres round a bottle from the middle of its label (which faces +z)."""
    return n.angle(n.x, n.z) * n.max(n.radius(n.x, n.z), 0.02)


def bottle_glass(n, col, deep, level, label, foil_ink="#d8b061"):
    """A filled bottle, painted: dark glass, the drink's level, light pooled in the base, and its paper label."""
    y = n.y
    full = n.ss(y, level + 0.0008, level - 0.0008)
    rim_ = n.ss(n.abs(y - level), 0.0016, 0.0003)
    c = n.mix(n.shade(col, 0.42), deep, full)
    c = n.mix(c, n.shade(deep, 3.6), n.ss(y, 0.040, 0.002) * 0.8 * full)
    c = n.mix(c, n.shade(col, 1.7), rim_ * 0.6)
    ink, cover, foil = n.art(label, around(n), y)
    g = metal(n, "#dcae54", (0.2, 0.3))
    age = n.ss(n.noise(n.P, 34, 5, 0.65), 0.45, 0.8)
    paper = n.mix(ink, n.shade(ink, 0.72), age * 0.5)
    c = n.mix(n.mix(c, paper, cover), g["c"], foil)
    r = n.lerp(n.lerp(smudge(n, 0.03, 0.08), 0.62, cover), g["r"], foil)
    h = cover * 0.00025 + n.noise(n.P, 26, 2) * 0.0002 * (1.0 - cover) + n.noise(n.P, 900, 2) * 0.00002 * cover
    return dict(c=c, r=r, m=foil, h=h, bevel=0.0006)


SURF["bottle_a"] = lambda n: bottle_glass(n, "#7a3d10", "#4a1a05", 0.205, "label_a")
SURF["bottle_b"] = lambda n: bottle_glass(n, "#1e6b4d", "#0c3a2b", 0.218, "label_b")
SURF["bottle_c"] = lambda n: bottle_glass(n, "#2c1a12", "#120706", 0.170, "label_c")
SURF["liquor"] = lambda n: dict(c=n.mix("#c8660f", "#8a3a06", n.ss(n.y, 0.034, 0.008)), r=0.04)
SURF["tumbler"] = lambda n: dict(c="#eef4f2", r=0.03)
SURF["ice"] = lambda n: dict(c=n.mix("#e9f4f5", "#ffffff", n.ss(n.noise(n.P, 160, 4, 0.6), 0.4, 0.7)), r=0.12, h=n.noise(n.P, 120, 3) * 0.0006)
SURF["wax_red"] = lambda n: dict(c=n.mix("#8c1014", "#5a070a", n.ss(n.noise(n.P, 60, 4), 0.35, 0.7)), r=smudge(n, 0.2, 0.36), h=n.noise(n.vec(n.x * 90, n.y * 22, n.z * 90), 1.0, 3) * 0.0010)
SURF["foil_gold"] = lambda n: metal(n, "#d9ab4c", (0.22, 0.36), pit=0.00012)
SURF["cork"] = lambda n: dict(c=n.mix("#b88a55", "#6e4824", n.ss(n.noise(n.P, 420, 4, 0.7), 0.45, 0.7)), r=0.85, h=n.noise(n.P, 420, 3) * 0.0002)


def art_labels(cache):
    from fk_machines import anchor, gull
    a = Art("label_a", -0.12, 0.0, 0.12, 0.30, 2048)  # Old Barometer: a square whisky
    a.rect(-0.034, 0.050, 0.034, 0.152, "#efe2c0", 0.003)
    a.frame(-0.0315, 0.0525, 0.0315, 0.1495, 0.0009, "#5a0f16", 0.002)
    a.frame(-0.0300, 0.0540, 0.0300, 0.1480, 0.0003, "#5a0f16", 0.002)
    a.text("OLD", 0, 0.1400, 0.0060, "#5a0f16", "deco", spacing=1.3)
    a.text("Barometer", 0, 0.1270, 0.0100, "#5a0f16", "script", fit=0.052)
    a.ring(0, 0.0980, 0.0160, 0.0012, "#b8862c", foil=1)
    a.ring(0, 0.0980, 0.0125, 0.0004, "#5a0f16")
    for k in range(9):
        q = rad(-30 + 30 * k)
        a.line([(0.0125 * math.cos(q), 0.0980 + 0.0125 * math.sin(q)), (0.0142 * math.cos(q), 0.0980 + 0.0142 * math.sin(q))], 0.0005, "#5a0f16")
    a.line([(-0.0030, 0.0925), (0.0070, 0.1080)], 0.0012, "#b5161d", taper=lambda t: 1.3 - t)
    a.disc(0, 0.0980, 0.0015, "#120d0b", n=20)
    a.text("BLENDED WHISKY", 0, 0.0740, 0.0045, "#120d0b", "deco", fit=0.054)
    a.text("STORMS OFTEN, FAIR SELDOM", 0, 0.0660, 0.0025, "#120d0b", "sans", spacing=1.1)
    a.text("AGED 12 YEARS AT SEA", 0, 0.0600, 0.0028, "#5a0f16", "sans", spacing=1.1)
    a.rect(-0.024, 0.0265, 0.024, 0.0415, "#5a0f16", 0.002)
    a.text("40% VOL.   75 CL", 0, 0.0340, 0.0036, "#efe2c0", "sans", spacing=1.1)
    a.render(cache)

    b = Art("label_b", -0.12, 0.0, 0.12, 0.33, 2048)  # Gull's Breath: a tall gin
    b.disc(0, 0.112, 0.036, "#f3efe2", ry=0.050)
    b.line([(0.0335 * math.cos(2 * PI * k / 72), 0.112 + 0.0475 * math.sin(2 * PI * k / 72)) for k in range(72)], 0.0010, "#b8862c", closed=True, foil=1)
    gull(b, 0, 0.130, 0.036)
    b.text("GULL'S", 0, 0.1035, 0.0078, "#14314f", "deco", fit=0.050)
    b.text("BREATH", 0, 0.0930, 0.0078, "#14314f", "deco", fit=0.052)
    b.text("LONDON DRY-ISH GIN", 0, 0.0838, 0.0030, "#0d6b3f", "sans", spacing=1.1)
    b.text("SHARP. SALTY. LOUD.", 0, 0.0785, 0.0023, "#14314f", "sans", spacing=1.1)
    b.rect(-0.12, 0.0205, 0.12, 0.0265, "#b8862c", foil=1)
    b.render(cache)

    c = Art("label_c", -0.15, 0.0, 0.15, 0.27, 2048)  # Ballast: a navy rum in a squat bottle
    c.rect(-0.050, 0.030, 0.050, 0.118, "#14314f", 0.004)
    c.frame(-0.047, 0.033, 0.047, 0.115, 0.0011, "#d8b061", 0.003, foil=1)
    c.text("BALLAST", 0, 0.1015, 0.0120, "#f0e6cc", "deco", fit=0.080)
    c.text("NAVY RUM", 0, 0.0420, 0.0072, "#d8b061", "deco", spacing=1.2, foil=1)
    anchor(c, 0, 0.0715, 0.034)
    for k in (-1, 1):
        c.text(("KEEPS YOU", "")[0] if k < 0 else "UPRIGHT", k * 0.0300, 0.0715, 0.0050, "#f0e6cc", "sans", fit=0.024)
        for j in (-1, 1):
            c.wave(k * 0.0300 - 0.013, k * 0.0300 + 0.013, 0.0715 + j * 0.0075, 0.0011, 0.0087, 0.0008, "#d8b061", foil=1)
    c.render(cache)


def squarish(prof, mat, power, segs=64, dens=1.0):
    """A turned bottle whose body is squared off: `power` gives the corner sharpness at each height."""
    pr = np.array(prof, float)
    n = len(pr)

    def f(u, v):
        r, y = pr[int(round(v * (n - 1)))]
        a = 2 * PI * u
        k = power(y)
        c, s = math.cos(a), math.sin(a)
        q = (abs(c) ** k + abs(s) ** k) ** (-1.0 / k) if r > 0 else 0
        return (r * q * c, y, r * q * s)
    return grid(f, segs, n - 1, mat, wrap_u=True, flip=True, dens=dens)


@propset("glassware")
def _(cache):
    art_labels(cache)
    # Tumbler: a heavy base, a band of cut diamonds, a fire-polished lip.
    def cut(u, v):
        a = 2 * PI * u
        y = 0.090 * v
        r = 0.0345 + 0.0065 * v
        if 0.10 < v < 0.62:
            t = (v - 0.10) / 0.52
            d = abs(((u * 16 + t * 2.5) % 1) - 0.5) + abs(((u * 16 - t * 2.5) % 1) - 0.5)
            r -= 0.0017 * abs(1 - d) * min(1.0, 8 * min(t, 1 - t))
        return (r * math.cos(a), y, r * math.sin(a))
    glass = [grid(cut, 96, 30, "tumbler", wrap_u=True, flip=True), lathe([(0.0410, 0.090), (0.0405, 0.0908), (0.0398, 0.0905), (0.0393, 0.0890), (0.0325, 0.0170), (0.0290, 0.0130), (0, 0.0125)], "tumbler", 48),
             lathe([(0.0, 0.0012), (0.0290, 0.0012), (0.0320, 0.0), (0.0345, 0.0)][:], "tumbler", 48)]
    glass[2].f, glass[2].uv = [q[::-1] if _up(glass[2], q) else q for q in glass[2].f], [w[::-1] if _up(glass[2], q) else w for q, w in zip(glass[2].f, glass[2].uv)]
    liquid = [lathe([(0.0, 0.0130), (0.0288, 0.0135), (0.0321, 0.0172), (0.0342, 0.0400), (0.0338, 0.0396), (0.0, 0.0394)], "liquor", 40)]
    cube = box(0.0235, 0.0235, 0.0235, "ice", 0.0032, 2)
    ice = [cube.at(T(-0.0070, 0.0330, 0.0050) @ R("y", 24) @ R("x", 12)), cube.dup(T(0.0130, 0.0355, -0.0095) @ R("y", 63) @ R("z", 17))]
    meta("whisky_glass", origin="bottom centre", liquid_y=0.0394, about="draw see-through")
    meta("whisky_glass.liquid", about="the drink; tilt its top with the ship if you like")

    a_ = fillet([(0.0, 0.004), (0.020, 0.002), (0.0385, 0.0), (0.0400, 0.006), (0.0400, 0.030), (0.0400, 0.110), (0.0400, 0.168), (0.0385, 0.186), (0.0290, 0.204), (0.0165, 0.216), (0.0145, 0.226), (0.0140, 0.250), (0.0175, 0.252), (0.0175, 0.262), (0.0140, 0.264)], 0.05, 4)
    a = [squarish(a_, "bottle_a", lambda y: 5.0 if y < 0.180 else max(2.0, 5.0 - (y - 0.180) * 95), dens=1.7), lathe(fillet([(0.0142, 0.258), (0.0155, 0.260), (0.0155, 0.264), (0.0200, 0.266), (0.0200, 0.290), (0.0185, 0.293), (0, 0.294)], 0.001, 2), "bakelite", 32),
         lathe([(0.0146, 0.2285), (0.0152, 0.229), (0.0150, 0.2475), (0.0144, 0.248)], "foil_gold", 32), lathe([(0.0201, 0.2700), (0.0206, 0.2710), (0.0206, 0.2740), (0.0201, 0.2750)], "brass", 32, dens=0.8)]
    b_ = fillet([(0.0, 0.010), (0.020, 0.004), (0.0330, 0.0), (0.0365, 0.004), (0.0365, 0.020), (0.0365, 0.100), (0.0365, 0.190), (0.0355, 0.206), (0.0270, 0.230), (0.0155, 0.248), (0.0135, 0.262), (0.0130, 0.290), (0.0155, 0.292), (0.0155, 0.300), (0.0130, 0.301)], 0.06, 4)
    b = [lathe(b_, "bottle_b", 56, dens=1.7), lathe(fillet([(0.0143, 0.262), (0.0143, 0.285), (0.0168, 0.291), (0.0168, 0.303), (0.0150, 0.305), (0, 0.3055)], 0.001, 2), "foil_gold", 36), lathe([(0.0144, 0.268), (0.0150, 0.269), (0.0144, 0.270)], "wax_red", 32, dens=0.7)]
    c_ = fillet([(0.0, 0.010), (0.030, 0.004), (0.0520, 0.0), (0.0575, 0.006), (0.0575, 0.024), (0.0575, 0.110), (0.0565, 0.132), (0.0500, 0.152), (0.0350, 0.168), (0.0205, 0.176), (0.0165, 0.186), (0.0155, 0.206), (0.0190, 0.209), (0.0190, 0.218), (0.0155, 0.220)], 0.06, 4)
    c = [lathe(c_, "bottle_c", 64, dens=1.7)]

    def wax(u, v):  # dipped wax that ran down the neck
        a = 2 * PI * u
        run = 0.196 - 0.014 * (0.5 + 0.5 * math.sin(5 * a + 0.7)) ** 2 - 0.007 * (0.5 + 0.5 * math.sin(9 * a)) ** 3
        pr = [(0.0158, run), (0.0174, run + 0.001), (0.0172, 0.203), (0.0206, 0.2075), (0.0208, 0.2190), (0.0188, 0.2230), (0.0130, 0.2245), (0.0, 0.2245)]
        r, y = pr[int(round(v * 7))]
        return (r * math.cos(a), y, r * math.sin(a))
    c += [grid(wax, 56, 7, "wax_red", wrap_u=True, flip=True), lathe(fillet([(0.0118, 0.2240), (0.0122, 0.242), (0.0105, 0.2445), (0, 0.2450)], 0.001, 2), "cork", 28)]
    ear = tube([(0.0165, 0.198, 0), (0.0390, 0.206, 0), (0.0440, 0.184, 0), (0.0405, 0.163, 0)], 0.0056, "bottle_c", 12, smooth=0.013)
    c += [ear]
    for nm, t in (("bottle_a", "Old Barometer whisky"), ("bottle_b", "Gull's Breath gin"), ("bottle_c", "Ballast navy rum")):
        meta(nm, origin="bottom centre", label_faces="+z", about=t)
    return {"whisky_glass": glass, "whisky_glass.liquid": liquid, "whisky_glass.ice": ice, "bottle_a": a, "bottle_b": b, "bottle_c": c}


def _up(p, q):
    a, b, c = p.v[q[0]], p.v[q[1]], p.v[q[2]]
    return np.cross(b - a, c - a)[1] > 0
