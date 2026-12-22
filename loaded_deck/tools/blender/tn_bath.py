"""The neighbourhood bathhouse (sento), Tokyo style: door curtains, shoe lockers with wooden
keys, the keeper's high desk between the two sides, cane baskets, a weighing machine, an
island of taps, the tiled bath, pails and stools, and the painted Fuji over it all.

From research: the Tokyo keeper's desk stands about 1.3 m high, bath rims about 42 cm;
old tap islands carry no mirrors; pails are 225 mm across. Every advertisement is invented.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import PI, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, lathe, place, rad, ring_of, rrect, screw, sphere, spread, sweep, tube
from fk_joinery import ccw
from fk_kit import meta, propset
from fk_machines import Z
from fk_surface import SURF, X, smudge, surf
import tn_den  # noqa: F401  (its indigo cushion cloth)
from tn_common import behind, decal, jtext, printed, round_decal, tile

SURF["tile_white"] = lambda n: tile(n, 0.108, "#dfe3dc", "#8d8775", 0.0026, 0.05)
SURF["tile_blue"] = lambda n: tile(n, 0.0360, "#2c6f9a", "#a7aa9f", 0.0026, 0.20, alt="#7fb4c4", share=0.35)
SURF["tile_floor"] = lambda n: tile(n, 0.0360, "#8fa7a4", "#6f6a5c", 0.0028, 0.14, (0.2, 0.4), alt="#c4b48e", share=0.2)
SURF["tile_rim"] = lambda n: tile(n, 0.072, "#1d4f6e", "#8d9488", 0.0026, 0.14)
KANJI = "一二三四五六七八九十"


def num(k):
    """1-99 in Japanese numerals."""
    t, u = divmod(k, 10)
    return ("" if t == 0 else ("" if t == 1 else KANJI[t - 1]) + "十") + (KANJI[u - 1] if u else "")


@surf("staves")
def _(n):
    """Cedar pail staves: straight grain, a joint every twentieth of the way round."""
    a = n.angle(n.z, n.x)
    q = n.m("FLOOR", a * (20 / (2 * PI)))
    k = n.noise(n.vec(q * 3.7 + 0.5, 0.5, 0.5), 1.31, 0)
    joint = n.ss(n.m("PINGPONG", a, PI / 20), 0.0, 0.010)
    grain = n.noise(n.vec(a * 26, n.y * 6 + q * 3, n.radius(n.x, n.z) * 40), 1.0, 3, 0.6)
    flat_ = n.ss(n.abs(n.ny), 0.7, 0.9)
    c = n.mix("#d3a56a", "#a06f38", n.ss(grain, 0.35, 0.7))
    c = n.shade(c, n.ss(k, 0.3, 0.7, 0.86, 1.10))
    c = n.mix(n.shade(c, 0.35), c, n.max(joint, flat_))
    c = n.mix(c, "#4b4132", n.ss(n.noise(n.P, 22, 5, 0.6) + n.cavity(0.02) * 0.3, 0.60, 0.85) * 0.6)
    return dict(c=c, r=smudge(n, 0.42, 0.66), h=n.max(joint, flat_) * 0.0006 + grain * 0.0002, bevel=0.0012)


def art_mural(cache):
    a = Art("bh_mural", -2.7, 0.0, 2.7, 2.2, 8192)
    P = lambda t, c0, c1: "#%02x%02x%02x" % tuple(int(p + (q - p) * t) for p, q in zip(c0, c1))
    for k in range(44):  # sky, laid on in brushed bands
        t = k / 43
        y0 = 0.62 + 1.58 * t
        a.rect(-2.7, y0, 2.7, y0 + 0.040, P(t, (214, 236, 236), (38, 122, 188)))
    rng = np.random.default_rng(39)
    for cx, cy, s in ((-1.95, 1.80, 1.0), (1.75, 1.92, 1.15), (2.35, 1.45, 0.7), (-0.95, 2.02, 0.6), (-2.45, 1.32, 0.6)):
        for col, dy, g in (("#b9d6e2", -0.035, 1.02), ("#ffffff", 0.0, 1.0), ("#fdfaf0", 0.018, 0.72)):
            for k in range(9):
                x = (k - 4) * 0.105 * s
                a.disc(cx + x, cy + dy * s, (0.150 - 0.022 * abs(k - 4)) * s * g, col, ry=(0.075 - 0.011 * abs(k - 4)) * s * g, n=36)
    # Fuji.
    f = lambda x: 0.72 + 1.20 * math.exp(-abs(x - 0.15) / 0.62) if abs(x - 0.15) > 0.13 else 0.72 + 1.20 * math.exp(-0.13 / 0.62) + 0.016 * math.cos((x - 0.15) * 48)
    xs = np.linspace(-2.4, 2.7, 220)
    a.poly([(-2.4, 0.60)] + [(x, f(x)) for x in xs] + [(2.7, 0.60)], "#3f6fa6")
    a.poly([(0.15, 0.60)] + [(x, f(x) - 0.004) for x in np.linspace(0.18, 2.7, 110)] + [(2.7, 0.60)], "#2f588e")
    for k in range(64):  # gullies, fanning out from the summit between the slopes
        t = -0.94 + 1.88 * (k + rng.uniform(0.2, 0.8)) / 64
        top, foot = rng.uniform(1.30, 1.66), rng.uniform(0.80, 1.05)
        wide = lambda y: -0.62 * math.log((y - 0.72) / 1.20)
        pts = [(0.15 + t * wide(y) + 0.006 * math.sin(40 * y + k), y) for y in np.linspace(top, foot, 14)]
        col = ("#7ba6cd", "#2f5f9c", "#5d8bbb")[k % 3] if t < 0 else ("#1f4474", "#41699d", "#244b7c")[k % 3]
        a.line(pts, rng.uniform(0.008, 0.017), col, taper=lambda q: 0.15 + 1.6 * q * (1 - q) + 0.35 * (1 - q))
    snow = [(x, f(x)) for x in np.linspace(-0.42, 0.72, 90)]
    low = []
    for k in range(27):
        x = 0.72 - 1.14 * k / 26
        low.append((x, f(x) - (0.0 if k in (0, 26) else (0.30 if k % 2 else 0.12) * (1 - abs(k - 13) / 15) + rng.uniform(-0.02, 0.02))))
    a.poly(snow + low, "#f7faf8")
    a.poly([(x, f(x) - 0.006) for x in np.linspace(0.20, 0.72, 40)] + [(x, y + 0.02) for x, y in low if x > 0.20], "#c5dbe8")
    # Far shore, sea, nearer capes.
    a.poly([(-2.7, 0.60)] + [(x, 0.74 + 0.075 * math.sin(2.1 * x + 1) + 0.035 * math.sin(6.3 * x)) for x in np.linspace(-2.7, 2.7, 160)] + [(2.7, 0.60)], "#5f9a8c")
    a.poly([(-2.7, 0.58)] + [(x, 0.67 + 0.040 * math.sin(3.4 * x) + 0.022 * math.sin(11 * x)) for x in np.linspace(-2.7, 2.7, 200)] + [(2.7, 0.58)], "#2f7a5c")
    for k in range(32):
        t = k / 31
        a.rect(-2.7, 0.62 - 0.62 * (k + 1) / 32, 2.7, 0.62 - 0.62 * k / 32 + 0.002, P(t, (150, 214, 214), (18, 96, 140)))
    for k in range(150):
        x, y = rng.uniform(-2.65, 2.6), rng.uniform(0.02, 0.60)
        w = 0.05 + 0.16 * (0.62 - y)
        a.wave(x, min(2.7, x + w * rng.uniform(0.8, 1.6)), y, 0.0045 + 0.004 * (0.6 - y), w * 0.6, 0.0065 + 0.006 * (0.6 - y), ("#e9f7f3", "#7fcaca", "#2b86a6")[k % 3])
    for x, y, s in ((-1.25, 0.47, 1.0), (-0.72, 0.53, 0.62), (1.05, 0.50, 0.75)):  # sails
        a.poly([(x - 0.085 * s, y), (x + 0.095 * s, y + 0.004), (x + 0.065 * s, y - 0.030 * s), (x - 0.062 * s, y - 0.030 * s)], "#5b3521")
        a.poly([(x - 0.045 * s, y + 0.012 * s), (x + 0.058 * s, y + 0.012 * s), (x + 0.050 * s, y + 0.185 * s), (x - 0.036 * s, y + 0.178 * s)], "#fbf6e6")
        for j in (1, 2):
            a.line([(x + (-0.045 + 0.034 * j) * s, y + 0.012 * s), (x + (-0.036 + 0.029 * j) * s, y + 0.180 * s)], 0.004 * s, "#cbbf9f")

    def pine(x, y, h, lean):
        tr = [(x + lean * t * t * h, y + h * t) for t in np.linspace(0, 1, 9)]
        a.line(tr, 0.050 * h, "#4a2b1a", taper=lambda t: 1.3 - 0.9 * t)
        a.line([(px + 0.008 * h, py) for px, py in tr], 0.014 * h, "#8a5a37", taper=lambda t: 1.2 - 0.9 * t)
        for j, (t, side, w) in enumerate(((0.45, 1, 0.42), (0.58, -1, 0.46), (0.70, 1, 0.40), (0.82, -1, 0.34), (0.93, 1, 0.28), (1.02, 0, 0.26))):
            cx, cy = x + lean * t * t * h + side * w * 0.55 * h, y + t * h
            a.line([(x + lean * t * t * h, cy - 0.05 * h), (cx, cy - 0.01 * h)], 0.022 * h, "#4a2b1a", taper=lambda q: 1.2 - 0.6 * q)
            for col, dy, g in (("#14402c", -0.020, 1.05), ("#1f6a3f", 0.0, 1.0), ("#4d9a55", 0.022, 0.62)):
                for q in range(5):
                    a.disc(cx + (q - 2) * w * 0.22 * h, cy + dy * h + 0.012 * h * (q % 2), w * 0.20 * h * g, col, ry=0.052 * h * g, n=28)
    a.poly([(-2.7, 0.0), (-2.7, 0.52), (-2.45, 0.50), (-2.2, 0.40), (-2.02, 0.26), (-1.72, 0.17), (-1.45, 0.10), (-1.25, 0.0)], "#6b5a45")
    a.poly([(-2.7, 0.36), (-2.7, 0.55), (-2.45, 0.53), (-2.2, 0.43), (-2.02, 0.29), (-1.85, 0.22), (-2.1, 0.27), (-2.4, 0.38)], "#3f7f49")
    a.poly([(2.7, 0.0), (2.7, 0.42), (2.48, 0.38), (2.30, 0.25), (2.05, 0.14), (1.85, 0.0)], "#6b5a45")
    a.poly([(2.7, 0.30), (2.7, 0.45), (2.48, 0.41), (2.30, 0.28), (2.12, 0.18), (2.4, 0.27)], "#3f7f49")
    for q in ((-2.38, 0.46, 1.05, 0.30), (-2.62, 0.50, 0.85, 0.12), (-2.08, 0.30, 0.62, 0.42), (2.55, 0.36, 0.80, -0.32)):
        pine(*q)
    for k in range(30):  # foam where the rocks meet the water
        t = (k // 2) / 14
        x = -2.00 + 0.76 * t if k % 2 else 1.84 + 0.50 * t
        y = float(np.interp(x, [-2.02, -1.72, -1.45, -1.25], [0.26, 0.17, 0.10, 0.0]) if k % 2 else np.interp(x, [1.85, 2.05, 2.30, 2.48], [0.0, 0.14, 0.25, 0.38]))
        a.disc(x + (0.010 if k % 2 else -0.010), y, 0.022 + 0.010 * (k % 3), "#f4fbf8", ry=0.012, n=20)
    a.text("39.9.3", 2.45, 0.045, 0.034, "#f4efe0", "sans")
    a.render(cache)


def art_bath(cache):
    n = Art("bh_noren", -0.9, -0.35, 2.9, 0.35, 6144)
    for i, (bg, word, col) in enumerate((("#1a2c5a", "男", "#f2ead6"), ("#a3201a", "女", "#f2ead6"))):
        x = 2.0 * i
        n.rect(x - 0.9, -0.35, x + 0.9, 0.35, bg)
        n.text("ゆ", x - 0.02, -0.015, 0.40, col, "brush")
        for s in (-1, 1):
            n.disc(x + s * 0.61, -0.02, 0.150, col)
            n.text(word, x + s * 0.61, -0.02, 0.165, bg, "brush")
        n.rect(x - 0.9, 0.255, x + 0.9, 0.262, col)
        for k in range(18):
            n.wave(x - 0.9 + 0.1 * k, x - 0.8 + 0.1 * k, -0.305, 0.010, 0.1, 0.006, col)
    n.render(cache)
    t = Art("bh_plates", -0.03, -0.02, 0.57, 0.22, 4096)
    for k in range(30):
        x, y = 0.06 * (k % 9 if k < 27 else k - 27), 0.20 - 0.05 * (k // 9)
        t.rect(x - 0.026, y - 0.019, x + 0.026, y + 0.019, "#e8cf9c")
        jtext(t, num(k + 1), x, y, 0.024 if k < 10 or k % 10 == 9 else 0.0165, "#1c1410", "brush", 0.95)
    t.render(cache)
    # Boards under the mural and round the changing room: all invented.
    b = Art("bh_ads", -0.45, -0.20, 2.25, 0.20, 8192)
    ads = (("#f2e6c4", "#a3201a", "カモメ石鹸", "お肌すべすべ"), ("#0f5a60", "#f6ecd0", "月波酒店", "駅前 配達いたします"), ("#d9a13a", "#17120f", "丸山歯科", "橋のたもと"))
    for i, (bg, ink, big, small) in enumerate(ads):
        x = 0.9 * i
        b.rect(x - 0.43, -0.185, x + 0.43, 0.185, bg)
        b.frame(x - 0.415, -0.170, x + 0.415, 0.170, 0.006, ink)
        jtext(b, big, x + 0.02, 0.040, 0.130 if len(big) == 5 else 0.150, ink, "jpfat", 1.04)
        jtext(b, small, x, -0.105, 0.052, ink, "jp", 1.10)
    b.render(cache)
    d = Art("bh_scale", -0.16, -0.16, 0.16, 0.16, 2048)
    d.disc(0, 0, 0.16, "#f1ead6", n=96)
    d.ring(0, 0, 0.150, 0.003, "#17120f")
    for k in range(121):
        q = rad(90 - 3 * k)
        L = 0.020 if k % 10 == 0 else 0.013 if k % 5 == 0 else 0.008
        if k < 120:
            d.line([((0.146 - L) * math.cos(q), (0.146 - L) * math.sin(q)), (0.146 * math.cos(q), 0.146 * math.sin(q))], 0.0018 if k % 10 == 0 else 0.0009, "#17120f")
            if k % 10 == 0:
                d.text(str(k), 0.112 * math.cos(q), 0.112 * math.sin(q), 0.013, "#a3201a" if k == 0 else "#17120f", "sans")
    d.text("KG", 0, 0.055, 0.016, "#17120f", "sans")
    jtext(d, "貫目 廃止", 0, -0.052, 0.013, "#17120f", "jp")
    d.render(cache)


printed("bh_mural", (0.32, 0.5), grime=0.10, h=0.0, bump=lambda n: n.noise(n.vec(n.u * 30, n.v * 90, 0), 1.0, 3) * 0.0006)
printed("bh_noren", (0.85, 0.95), grime=0.15, h=0.0, bump=lambda n: (n.sin(n.u * 3600) + n.sin(n.v * 3600)) * 0.00005)
printed("bh_plates", (0.45, 0.65))
printed("bh_ads", (0.14, 0.3), grime=0.3)
printed("bh_scale", (0.1, 0.2))


@propset("bh_mural")
def _(cache):
    art_mural(cache)
    W, H = 5.4, 2.2
    p = [decal("bh_mural", -2.7 + 0.9 * i, 1.1 * j, -2.7 + 0.9 * (i + 1), 1.1 * (j + 1), dens=1.0).at(T(-2.25 + 0.9 * i, 0.55 + 1.1 * j, 0.020)) for i in range(6) for j in range(2)]
    p += [box(W, H, 0.030, "sugi_x", 0.003, 1, cut=0.9, at=(0, H / 2, 0.0045), dens=0.12)]
    p += [box(W + 0.12, 0.060, 0.045, "sugi_x", 0.004, 2, cut=0.9, at=(0, y, 0.012), dens=0.5) for y in (-0.030, H + 0.030)] + spread([box(0.060, H, 0.045, "sugi_y", 0.004, 2, cut=0.9, dens=0.5)], [T(s * (W / 2 + 0.030), H / 2, 0.012) for s in (-1, 1)])
    meta("bh_mural", origin="bottom middle of the picture, back against the wall", size=[W, H], hang_y=2.0, about="painted Fuji for the wall over the baths")
    return {"bh_mural": p}


@propset("bh_front")
def _(cache):
    art_bath(cache)
    out = {}
    # Door curtains: five panels on a bamboo pole. Origin: middle of the pole.
    for i, nm in enumerate(("bh_noren_men", "bh_noren_women")):
        p = []
        for k in range(5):
            x0 = -0.86 + 0.344 * k
            sway = 0.4 + 0.5 * math.sin(k * 2.3 + i)

            def hang(x, y, sway=sway, k=k):
                t = 0.5 - y / 0.66
                return (x * (1 - 0.05 * t), y, 0.016 * t * math.sin(x * 34 + k * 1.7) + 0.020 * t * t * sway)
            c = decal("bh_noren", 2.0 * i + x0, -0.35, 2.0 * i + x0 + 0.340, 0.31, nu=14, nv=16, fn=hang, dens=1.5).at(T(x0 + 0.170, -0.350, 0.017))
            p += [c, behind(c)]
            loop = tube([(0, 0.0205 * math.cos(q), 0.0205 * math.sin(q)) for q in np.linspace(0, 2 * PI, 15)[:-1]], 0.0016, "cotton", 6, closed=True, dens=0.5).at(S(9, 1, 1))
            p += spread([loop], [T(x0 + 0.040 + 0.087 * j, 0, 0) for j in range(4)])
        p += [tube([(-0.95, 0, 0), (0.95, 0, 0)], 0.0145, "satin_x", 14, step=0.2, scale=None)] + spread([lathe([(0.0145, -0.004), (0.0162, 0), (0.0145, 0.004)], "satin_y", 14, dens=0.6)], [T(-0.8 + 0.32 * j, 0, 0) @ R("z", 90) for j in range(6)])
        meta(nm, origin="the middle of its pole", hangs=0.68, about="cloth: sway it about the pole")
        out[nm] = p
    # Shoe lockers: five by six doors, each with its numbered wooden key.
    cw, ch, D, base = 0.230, 0.200, 0.34, 0.10
    W, H = 6 * cw, 5 * ch
    k = [box(W + 0.05, 0.030, D + 0.02, "keyaki_x", 0.004, 2, cut=0.5, at=(0, base + H + 0.030, 0), dens=0.8), box(W + 0.02, base, D - 0.05, "keyaki_x", 0.004, 1, cut=0.5, at=(0, base / 2, -0.02), dens=0.6), box(W, H, 0.012, "sugi_x", 0.002, 1, cut=0.6, at=(0, base + H / 2 + 0.01, -D / 2 + 0.012), dens=0.3)]
    k += spread([box(0.020, H + 0.02, D - 0.02, "keyaki_y", 0.002, 1, cut=0.5, dens=0.6)], [T(-W / 2 + cw * i, base + H / 2 + 0.01, 0) for i in range(7)]) + spread([box(cw - 0.020, 0.018, D - 0.03, "keyaki_x", 0.002, 1, dens=0.5)], [T(-W / 2 + cw * (i + 0.5), base + ch * j + 0.010, 0) for j in range(6) for i in range(6)])
    door = [box(cw - 0.026, ch - 0.026, 0.016, "keyaki_x", 0.002, 2, dens=0.9), box(0.022, 0.034, 0.005, "brass", 0.001, 1, at=(cw / 2 - 0.036, 0, 0.0095)), box(0.0044, 0.020, 0.0008, "slotblack", 0.0002, 1, at=(cw / 2 - 0.036, 0, 0.0123), dens=0.5)]
    door += [box(0.030, 0.012, 0.004, "brass", 0.001, 1, at=(-cw / 2 + 0.030, s * 0.055, 0.0090), dens=0.7) for s in (-1, 1)]
    tag = box(0.040, 0.062, 0.0075, "hinoki_y", 0.0012, 1, dens=0.8)
    first = True
    for q in range(30):
        i, j = q % 6, 4 - q // 6
        m = T(-W / 2 + cw * (i + 0.5), base + ch * (j + 0.5) + 0.010, D / 2 - 0.010)
        k += place(door, m) if first else dups(door, m)
        px, py = 0.06 * (q % 9 if q < 27 else q - 27), 0.20 - 0.05 * (q // 9)
        k.append(decal("bh_plates", px - 0.026, py - 0.019, px + 0.026, py + 0.019, dens=1.8).at(m @ T(-0.020, 0.0, 0.0085)))
        if q % 7 != 3:  # some keys are out with their owners
            tm = m @ T(cw / 2 - 0.036, -0.004, 0.030) @ R("z", (q * 37 % 13) - 6)
            k.append(tag.at(tm) if first else tag.dup(tm))
        first = False
    meta("bh_lockers", stands="against a wall at its -z side", doors=30, about="shoe lockers; missing wooden keys mean a locker in use")
    out["bh_lockers"] = k
    return out


@propset("bh_bandai")
def _(cache):
    art_bath(cache)
    # The keeper sits up here and looks both ways: x- men, x+ women, customers come past from +z.
    W, D, H = 1.10, 0.92, 1.30
    p = []
    for s in (-1, 1):
        p += place([box(D - 0.10, H - 0.12, 0.022, "hinoki_y", 0.002, 1, cut=0.4, dens=0.7)], T(s * (W / 2 - 0.022), H / 2, 0), R("y", 90))
    fr = [box(W - 0.10, H - 0.12, 0.022, "hinoki_y", 0.002, 1, cut=0.4, at=(0, H / 2, D / 2 - 0.022), dens=0.8)]
    p += fr + spread([box(0.075, H, 0.075, "keyaki_y", 0.006, 3, cut=0.45, dens=0.8)], [T(sx * (W / 2 - 0.0375), H / 2, sz * (D / 2 - 0.0375)) for sx in (-1, 1) for sz in (-1, 1)])
    p += [box(W - 0.14, 0.075, 0.032, "keyaki_x", 0.004, 2, cut=0.45, at=(0, y, D / 2 - 0.020), dens=0.8) for y in (0.10, 0.70, 1.262)]
    p += spread([box(D - 0.14, 0.075, 0.032, "keyaki_x", 0.004, 2, cut=0.45, dens=0.7)], [T(s * (W / 2 - 0.020), y, 0) @ R("y", 90 * s) for s in (-1, 1) for y in (0.10, 0.70, 1.262)])
    p += [box(W + 0.10, 0.036, 0.300, "keyaki_x", 0.007, 3, cut=0.45, at=(0, H + 0.018, D / 2 - 0.110), dens=1.3)] + spread([box(0.300, 0.036, D - 0.20, "keyaki_z", 0.007, 3, cut=0.45, dens=1.1)], [T(s * (W / 2 - 0.100), H + 0.018, -0.14) for s in (-1, 1)])
    p += [box(W - 0.16, 0.024, D - 0.12, "hinoki_x", 0.003, 1, cut=0.5, at=(0, 0.74, -0.03), dens=0.6)]  # the floor they sit on
    p += [box(0.52, 0.050, 0.50, "kasuri", 0.022, 4, cut=0.2, at=(0, 0.778, -0.10), dens=1.0)]
    p += spread([box(0.34, 0.030, 0.150, "hinoki_x", 0.003, 1, dens=0.7)], [T(0, 0.225 + 0.245 * k, -D / 2 - 0.060 + 0.0 * k) for k in range(2)]) + spread([box(0.026, 0.60, 0.170, "hinoki_y", 0.003, 1, dens=0.6)], [T(s * 0.182, 0.30, -D / 2 - 0.060) for s in (-1, 1)])
    # Rails so nobody leans in, a money tray, soap and folded towels for sale, a price board.
    p += spread([tube([(0, 0, D / 2 - 0.05), (0, 0.17, D / 2 - 0.05), (0, 0.17, -D / 2 + 0.06), (0, 0, -D / 2 + 0.06)], 0.0125, "brass", 12, smooth=0.05)], [T(s * (W / 2 + 0.015), H + 0.036, 0) for s in (-1, 1)])
    p += place([box(0.240, 0.006, 0.150, "ebony_x", 0.002, 1), *[box(0.240, 0.020, 0.008, "ebony_x", 0.002, 1, at=(0, 0.010, s * 0.071)) for s in (-1, 1)], *[box(0.008, 0.020, 0.150, "ebony_z", 0.002, 1, at=(s * 0.116, 0.010, 0)) for s in (-1, 1)]], T(0.02, H + 0.039, D / 2 - 0.10))
    yen = lathe([(0, 0), (0.0112, 0), (0.0117, 0.0004), (0.0117, 0.0012), (0.0112, 0.0016), (0, 0.0016)], "copper", 20)
    p += spread([yen], [T(0.02 + x, H + 0.0422 + 0.0017 * k, D / 2 - 0.10 + z) for x, z, n in ((-0.06, 0.02, 4), (-0.03, -0.022, 1), (0.04, 0.015, 6), (0.072, -0.02, 2)) for k in range(n)])
    tw = box(0.170, 0.016, 0.095, "cotton", 0.007, 3, dens=0.9)
    p += spread([tw], [T(-0.36, H + 0.045 + 0.0165 * k, D / 2 - 0.10) @ R("y", (k * 53 % 7) - 3) for k in range(5)])
    p += spread([box(0.078, 0.028, 0.050, "soapbox", 0.002, 1)], [T(0.36 + 0.082 * (k % 2) - 0.04, H + 0.0505 + 0.0285 * (k // 2), D / 2 - 0.10) for k in range(4)])
    p += [decal("bh_ads", -0.43, -0.185, 0.43, 0.185, w=0.70, h=0.30, dens=1.2).at(T(0, 0.955, D / 2 - 0.0095)), box(0.72, 0.32, 0.004, "keyaki_x", 0.001, 1, at=(0, 0.955, D / 2 - 0.0118), dens=0.5)]
    meta("bh_bandai", keeper_sits_y=0.80, top_y=H + 0.036, mens_side="-x", womens_side="+x", about="customers pass on both sides; the dividing wall runs back from its -z side")
    return {"bh_bandai": p}


SURF["soapbox"] = lambda n: dict(c=n.mix("#e9dcb8", "#b5161d", n.ss(n.abs(n.sin(n.x * 160.0)), 0.80, 0.84)), r=0.6)


@propset("bh_wash")
def _(cache):
    art_bath(cache)
    L, W, H = 3.24, 0.36, 0.54
    b = [box(L, H - 0.030, W - 0.036, "tile_white", 0.004, 2, cut=0.5, at=(0, (H - 0.03) / 2, 0), dens=0.8), box(L + 0.036, 0.036, W + 0.036, "tile_rim", 0.010, 3, cut=0.5, at=(0, H - 0.012, 0), dens=1.0), box(L + 0.03, 0.072, W + 0.05, "tile_rim", 0.008, 2, cut=0.5, at=(0, 0.036, 0), dens=0.6)]
    b += [box(L + 0.02, 0.018, 0.012, "steel", 0.003, 1, cut=0.6, at=(0, 0.335, s * (W / 2 - 0.013)), dens=0.4) for s in (-1, 1)]
    b += [box(L + 0.35, 0.012, W + 0.90, "tile_floor", 0.002, 1, cut=0.6, at=(0, 0.002, 0), dens=0.6)]
    # Push taps in pairs: press the lever and a pailful comes. Red hot, blue cold.
    tap = [lathe([(0.030, 0), (0.030, 0.004), (0.022, 0.010), (0.015, 0.012), (0.015, 0.045)], "chrome", 28), lathe(fillet([(0, -0.030), (0.0125, -0.030), (0.0135, -0.010), (0.0225, -0.004), (0.0225, 0.034), (0.016, 0.042), (0.011, 0.044), (0.011, 0.056)], 0.003, 3), "chrome", 28).at(T(0, 0.056, 0) @ R("x", -90))]
    tap = [q.at(Z) for q in tap]
    tap += [tube([(0, -0.028, 0.056), (0, -0.045, 0.062), (0, -0.062, 0.074)], 0.0098, "chrome", 14, smooth=0.01)]
    lever = lambda col: [lathe(fillet([(0, 0.056), (0.0235, 0.056), (0.0255, 0.060), (0.0255, 0.068), (0.020, 0.074), (0, 0.076)], 0.002, 3), "chrome_turned", 28).at(T(0, 0, 0.056)), lathe([(0.0125, 0.0752), (0.0110, 0.0770), (0, 0.0774)], col, 20).at(T(0, 0, 0.056))]
    hot, cold = flat([tap, lever("bakelite_red")]), lever("cap_blue")
    ms = []
    for s in (0, 180):
        for k in range(5):
            ms.append(R("y", s) @ T(-1.28 + 0.64 * k, 0.415, W / 2 - 0.018))
    b += spread(hot, [m @ T(-0.062, 0, 0) for m in ms]) + dups(tap, ms[0] @ T(0.062, 0, 0)) + place(cold, ms[0] @ T(0.062, 0, 0))
    for m in ms[1:]:
        b += dups(tap + cold, m @ T(0.062, 0, 0))
    meta("bh_taps", taps=[[round(-1.28 + 0.64 * k, 2), 0.415, s * 0.216] for s in (1, -1) for k in range(5)], about="five wash places a side; water falls from 7 cm in front of each pair", floor="has its own apron of floor tile: sink it 8 mm")
    # Pail and stool, cedar.
    pail = [lathe([(0.0, 0.010), (0.094, 0.010), (0.096, 0.0), (0.1055, 0.0), (0.1125, 0.115), (0.1115, 0.1165), (0.1015, 0.1165), (0.1005, 0.115), (0.0940, 0.022), (0.0, 0.021)], "staves", 60, dens=1.3)]
    pail += [lathe([(q - 0.0005, y), (q + 0.0014, y + 0.0008), (q + 0.0016, y + 0.0098), (q + 0.0002, y + 0.0106)], "copper", 60, dens=0.9) for q, y in ((0.1072, 0.018), (0.1112, 0.084))]
    meta("bh_pail", holds_to_y=0.105)
    st = [extrude(rrect(0.290, 0.190, 0.010, 3), 0.028, "hinoki_x", "y", r=0.005, seg=3, at=(0, 0.206, 0), cut=0.3)] + spread([box(0.024, 0.194, 0.168, "hinoki_y", 0.004, 2, dens=0.9).at(R("z", -4))], [T(0.108, 0.097, 0), T(-0.108, 0.097, 0) @ R("y", 180)]) + [box(0.200, 0.040, 0.022, "hinoki_x", 0.003, 1, at=(0, 0.110, 0), dens=0.8)]
    meta("bh_stool", seat_y=0.22)
    # Cane basket for clothes, and the weighing machine.
    pr = []
    for k in range(17):
        r, y = 0.215 + 0.035 * (k / 16) ** 0.8, 0.010 + 0.0095 * k
        pr += [(r + 0.0010, y - 0.0045), (r + 0.0045, y), (r + 0.0010, y + 0.0045)]
    inn = [(q[0] - 0.0100, q[1]) for q in pr[::-3]]
    sq = S(1.22, 1, 0.86)
    bk = [lathe(pr, "rattan", 64, dens=1.3).at(sq), lathe(inn + [(0.0, 0.010)], "rattan", 48, dens=0.8).at(sq), lathe([(0.0, 0.0035), (0.215, 0.0035), (0.216, 0.006)], "rattan", 40, dens=0.5).at(sq)]
    rim = [(0.252 * 1.22 * math.cos(q), 0.170, 0.252 * 0.86 * math.sin(q)) for q in np.linspace(0, 2 * PI, 73)[:-1]]
    bk += [tube([(x, y + 0.0055 * math.sin(j * 1.05 + o), z) for j, (x, y, z) in enumerate(rim)], 0.0062, "rattan", 8, closed=True, dens=0.9) for o in (0, PI)]
    sc = [lathe([(0.026, 0.10), (0.026, 1.18)], "enamel_white", 28), box(0.36, 0.075, 0.46, "enamel_white", 0.018, 4, at=(0, 0.0475, 0.08)), box(0.30, 0.006, 0.36, "rubber_black", 0.002, 1, at=(0, 0.088, 0.10)),
          lathe(fillet([(0.026, 0.080), (0.060, 0.082), (0.058, 0.110), (0.034, 0.150), (0.026, 0.170)], 0.006, 3), "chrome", 32).at(T(0, 0, 0))]
    sc = [q.at(T(0, 0, -0.11)) if i in (0, 3) else q for i, q in enumerate(sc)]
    head = [lathe(fillet([(0, -0.045), (0.110, -0.045), (0.168, -0.030), (0.182, 0.0), (0.182, 0.030), (0.174, 0.036), (0.166, 0.034), (0.163, 0.024)], 0.006, 3), "enamel_white", 64), lathe([(0.1765, 0.030), (0.1835, 0.034), (0.1765, 0.0395), (0.166, 0.0365)], "chrome", 64, dens=0.8),
            round_decal("bh_scale", 0.1625, dens=1.6, scale=0.98).at(T(0, 0.0245, 0) @ R("x", -90))]
    head += [extrude([(-0.0035, -0.030), (0.0035, -0.030), (0.0012, 0.130), (-0.0012, 0.130)], 0.0012, "bakelite_red", "y", at=(0, 0.0275, 0)).at(R("y", 180)), lathe([(0.009, 0.026), (0.009, 0.031), (0, 0.032)], "chrome_turned", 18)]
    sc += place(head, T(0, 1.345, -0.100), Z)
    meta("bh_scale", platform_y=0.091, dial=[0, 1.345, -0.07])
    return {"bh_taps": b, "bh_pail": pail, "bh_stool": st, "bh_basket": bk, "bh_scale": sc}


SURF["cap_blue"] = lambda n: dict(c=n.mix("#123f8c", "#0a2454", n.ss(n.noise(n.P, 60, 3), 0.4, 0.7)), r=smudge(n, 0.1, 0.22))


@propset("bh_tub")
def _(cache):
    art_bath(cache)
    # Two baths side by side against the back wall: a wide warm one, a small very hot one.
    W, D, H, rim = 3.96, 1.62, 0.42, 0.144
    outer = [(-W / 2, -D / 2), (W / 2, -D / 2), (W / 2, D / 2), (-W / 2, D / 2)]
    A = [(-W / 2 + rim, -D / 2 + 0.036), (0.72, -D / 2 + 0.036), (0.72, D / 2 - rim), (-W / 2 + rim, D / 2 - rim)]
    B = [(0.72 + rim, -D / 2 + 0.036), (W / 2 - rim, -D / 2 + 0.036), (W / 2 - rim, D / 2 - rim), (0.72 + rim, D / 2 - rim)]
    rd = lambda q: fillet(q, 0.03, 4, True)
    p = [extrude(fillet(outer, [0.004, 0.004, 0.05, 0.05], 5, True), 0.050, "tile_rim", "y", r=0.016, seg=4, holes=[rd(A), rd(B)], at=(0, H - 0.025, 0), cut=0.6, dens=1.0, r_back=0)]
    p += [box(W - 0.02, H - 0.040, 0.030, "tile_white", 0.003, 1, cut=0.6, at=(0, (H - 0.04) / 2, D / 2 - 0.020), dens=0.8)] + spread([box(D - 0.04, H - 0.040, 0.030, "tile_white", 0.003, 1, cut=0.6, dens=0.7)], [T(s * (W / 2 - 0.020), (H - 0.04) / 2, 0) @ R("y", 90 * s) for s in (-1, 1)])
    p += [box(W + 0.20, 0.072, 0.108, "tile_rim", 0.012, 3, cut=0.6, at=(0, 0.036, D / 2 + 0.030), dens=0.8)]
    for q in (A, B):
        x0, x1, z0, z1 = q[0][0], q[1][0], q[0][1], q[2][1]
        cx, cz, w, d = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
        p += [box(w + 0.02, 0.020, d + 0.02, "tile_blue", 0.002, 1, cut=0.6, at=(cx, 0.012, cz), dens=0.8), box(w + 0.01, H - 0.04, 0.020, "tile_blue", 0.002, 1, cut=0.6, at=(cx, (H - 0.04) / 2, z1 + 0.008), dens=0.7), box(w + 0.01, H + 0.10, 0.020, "tile_blue", 0.002, 1, cut=0.6, at=(cx, (H + 0.10) / 2, z0 - 0.008), dens=0.8),
              box(0.020, H - 0.04, d + 0.01, "tile_blue", 0.002, 1, cut=0.6, at=(x0 - 0.008, (H - 0.04) / 2, cz), dens=0.6), box(0.020, H - 0.04, d + 0.01, "tile_blue", 0.002, 1, cut=0.6, at=(x1 + 0.008, (H - 0.04) / 2, cz), dens=0.6),
              box(w, 0.180, 0.260, "tile_blue", 0.008, 2, cut=0.6, at=(cx, 0.100, z1 - 0.130), dens=0.8)]
        # Lion-less spout: hot water comes in through a plain bronze pipe over a carved stone.
        p += [tube([(cx, H + 0.24, z0 + 0.0), (cx, H + 0.24, z0 + 0.09), (cx, H + 0.16, z0 + 0.13)], 0.024, "brass_old", 18, smooth=0.05), lathe([(0.044, 0), (0.044, 0.006), (0.030, 0.012), (0.024, 0.014)], "brass_old", 28).at(T(cx, H + 0.24, z0 + 0.004) @ Z)]
        p += [box(0.36, 0.36, 0.045, "marble", 0.010, 3, at=(cx, H + 0.23, z0 - 0.012), dens=0.9)]
        p += [lathe([(0.030, 0.0), (0.030, 0.006), (0.013, 0.008), (0.013, 0.050)], "brass", 20).at(T(cx + 0.115, H + 0.30, z0 + 0.010) @ Z)] + [tube([(cx + 0.115 + 0.026 * math.cos(q), H + 0.30 + 0.026 * math.sin(q), z0 + 0.058) for q in np.linspace(0, 2 * PI, 25)[:-1]], 0.0050, "bakelite_red", 8, closed=True), tube([(cx + 0.090, H + 0.30, z0 + 0.058), (cx + 0.140, H + 0.30, z0 + 0.058)], 0.0036, "brass", 8)]
    # Rails to step in by, and the wall behind up to the picture.
    p += spread([tube([(0, 0.0, 0.0), (0, 0.42, 0.0), (0, 0.42, -0.44), (0, -0.20, -0.44)], 0.0160, "chrome", 14, smooth=0.10)], [T(x, H - 0.01, D / 2 - 0.06) for x in (-0.60, 1.42)])
    p += [box(W + 0.02, 0.62, 0.024, "tile_white", 0.003, 1, cut=0.6, at=(0, H + 0.29, -D / 2 - 0.004), dens=0.7)]
    water = [grid(lambda u, v, q=q: (q[0][0] + (q[1][0] - q[0][0]) * u, H - 0.036, q[0][1] + (q[2][1] - q[0][1]) * v), 6, 6, "bathwater", flip=True, dens=0.4) for q in (A, B)]
    meta("bh_tub", rim_y=H, stands="against the back wall at its -z side", baths={"warm": [A[0], A[2]], "hot": [B[0], B[2]]}, bench_y=0.19, about="under bh_mural")
    meta("bh_tub.water", water_y=H - 0.036, about="flat water sheets: draw see-through, ripple and steam them")
    return {"bh_tub": p, "bh_tub.water": water}


SURF["bathwater"] = lambda n: dict(c="#8fd0cc", r=0.05)
