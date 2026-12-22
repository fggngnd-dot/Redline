"""The dice den under the railway arches: the cloth-covered mats, the cane cup and its two
dice, wooden tallies, cushions, a charcoal brazier, a crate for a table, one bare lamp.

Cho-han as played in such rooms: dealer and caller face each other across a long white
cloth pinned over borderless mats (about 60 cm by 3.5 m), players kneel down both sides.
Sizes follow period descriptions; the cup follows cane cups still sold for the game.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import PI, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, lathe, pad, place, rad, ring_of, rrect, sphere, spread, tube
from fk_kit import meta, propset
from fk_surface import SURF, smudge, surf
from tn_common import around_y, decal, jtext, pp, printed, vtext

INK, VERMILION = "#17120f", "#a3201a"
MAT = (3.52, 0.88, 0.055)  # two mats end to end


@surf("kasuri")
def _(n):
    """Indigo cushion cotton with white ikat crosses, their edges feathered by the dye."""
    fz = (n.noise(n.vec(n.x * 260, n.z * 40, 0), 1.0, 2) - 0.5) * 0.006
    fw = (n.noise(n.vec(n.x * 40, n.z * 260, 3), 1.0, 2) - 0.5) * 0.006
    a, b = pp(n, n.x + 0.035, 0.07), pp(n, n.z + 0.035, 0.07)
    one = n.ss(a + fz * 0.3, 0.0040, 0.0025) * n.ss(b + fz, 0.0155, 0.0125)
    two = n.ss(b + fw * 0.3, 0.0040, 0.0025) * n.ss(a + fw, 0.0155, 0.0125)
    weave = n.sin(n.x * 4200) * n.sin(n.z * 4200 + n.y * 4200)
    c = n.mix(n.shade("#16264a", n.ss(n.noise(n.P, 6, 4), 0.3, 0.7, 0.75, 1.25)), "#cfd3cf", n.max(one, two) * 0.9)
    c = n.mix(n.shade(c, n.ss(weave, -1, 1, 0.86, 1.10)), "#0b1020", n.cavity(0.02) * 0.6)
    return dict(c=c, r=0.9, h=weave * 0.00006, bevel=0.002)


PIPS = {  # face normal -> (the two axes across it, pip places)
    1: ("y", 1, ((0, 0),)), 6: ("y", -1, tuple((x * 0.0036, z * 0.0021) for x in (-1, 1) for z in (-2, 0, 2))),
    2: ("z", 1, ((-0.0032, -0.0032), (0.0032, 0.0032))), 5: ("z", -1, ((0, 0), (0.0036, 0.0036), (-0.0036, 0.0036), (0.0036, -0.0036), (-0.0036, -0.0036))),
    3: ("x", 1, ((0, 0), (0.0036, 0.0036), (-0.0036, -0.0036))), 4: ("x", -1, tuple((a * 0.0033, b * 0.0033) for a in (-1, 1) for b in (-1, 1)))}
DIE = 0.0150


@surf("die_bone")
def _(n):
    ink, red = None, None
    for k, (ax, sg, at) in PIPS.items():
        a, b, nn = {"x": (n.y, n.z, n.nx), "y": (n.x, n.z, n.ny), "z": (n.x, n.y, n.nz)}[ax]
        face = n.ss(nn * sg, 0.80, 0.95)
        r = 0.0029 if k == 1 else 0.00125
        for p, q in at:
            d = n.ss(n.radius(a - p, b - q), r, r * 0.86) * face
            if k == 1:
                red = d
            else:
                ink = d if ink is None else n.max(ink, d)
    grain = n.noise(n.vec(n.x * 420, n.y * 60, n.z * 420), 1.0, 3)
    c = n.mix("#eadfbf", "#cdb888", n.ss(grain, 0.45, 0.75))
    c = n.mix(n.mix(c, "#15110f", ink), "#b31b17", red)
    return dict(c=c, r=n.lerp(smudge(n, 0.16, 0.3), 0.5, n.max(ink, red)), h=n.max(ink, red) * -0.00035, bevel=0.0004)


def art_den(cache):
    # Tallies: brushed amounts on cedar, a house mark burnt in at the head.
    a = Art("tally", -0.02, -0.055, 0.32, 0.055, 4096)
    for i, (word, col) in enumerate((("百円", INK), ("五百円", INK), ("千円", VERMILION), ("壱万円", VERMILION))):
        x = 0.085 * i
        a.rect(x - 0.0175, -0.050, x + 0.0175, 0.050, ("#d8b27a", "#cfa56a", "#e2c08a", "#b9824a")[i])
        for k in range(9):
            a.line([(x - 0.0175 + 0.0039 * k + 0.0005 * math.sin(q * 0.8 + k + i), -0.050 + 0.005 * q) for q in range(21)], 0.0005 + 0.0003 * (k % 3), "#b98a4c")
        a.ring(x, 0.0365, 0.0085, 0.0013, "#5b2a12")
        a.text("月", x, 0.0365, 0.0092, "#5b2a12", "brush")
        vtext(a, word, x, 0.0235, 0.0215 if len(word) == 3 else 0.027, col, "brush", 1.02)
    a.render(cache)
    b = Art("crate", -0.24, -0.15, 0.24, 0.15, 2048)
    b.rect(-0.24, -0.15, 0.24, 0.15, "#b98d55")
    b.ring(-0.135, 0.0, 0.062, 0.007, "#23201c")
    b.wave(-0.185, -0.085, -0.018, 0.007, 0.034, 0.006, "#23201c")
    b.disc(-0.135, 0.018, 0.020, "#8f1f18")
    jtext(b, "月波", 0.075, -0.003, 0.070, "#23201c", "jpfat", 1.12)
    jtext(b, "清酒十本入", 0.075, -0.107, 0.034, "#23201c", "jp", 1.15)
    jtext(b, "東京 月島", 0.075, 0.101, 0.030, "#23201c", "jp", 1.15)
    b.render(cache)


printed("tally", (0.4, 0.6), h=0.0)
printed("crate", (0.55, 0.75), grime=0.45, h=0.0)


@propset("den_mat")
def _(cache):
    L, W, H = MAT
    p = spread([box(L / 2 - 0.004, H, W, "tatami", 0.006, 2, cut=0.45)], [T(-L / 4, H / 2, 0), T(L / 4, H / 2, 0)])
    rng = np.random.default_rng(8)
    ph = rng.uniform(0, 6, 9)

    def cloth(u, v):
        x, z = (u - 0.5) * (L - 0.16), (v - 0.5) * 0.61
        e = min(1.0, min(u, 1 - u) * 60, min(v, 1 - v) * 26)  # flat where it is pinned
        w = 0.0011 * math.sin(3.1 * x + ph[0]) * math.sin(9 * z + ph[1]) + 0.0007 * math.sin(11 * x + 6 * z + ph[2])
        for k in range(3):  # pulls that run from the pins
            d = z - 0.25 * math.sin(1.1 * x + ph[3 + k]) * (k - 1) + 0.12 * (k - 1)
            w += 0.0022 * math.exp(-(d / 0.010) ** 2) * (0.5 + 0.5 * math.sin(2.2 * x + ph[6 + k]))
        return (x, H + 0.0022 + max(0.0, w + 0.0012) * e, z)
    p += [grid(cloth, 150, 48, "cotton", flip=True, dens=1.15)]
    pin = [tube([(-0.026, -0.012, 0), (-0.026, 0.0042, 0), (0.026, 0.0042, 0), (0.026, -0.012, 0)], 0.0021, "cast_iron", 8, smooth=0.004, n=3)]
    ms = [T(x, H, s * 0.292) @ R("y", 0) for x in np.linspace(-1.55, 1.55, 6) for s in (-1, 1)] + [T(s * 1.668, H, z) @ R("y", 90) for s in (-1, 1) for z in (-0.2, 0.0, 0.2)]
    p += spread(pin, ms)
    meta("den_mat", top_y=H + 0.003, cloth=[L - 0.16, 0.61], dealer="kneels at -z in the middle, the caller opposite at +z", players="down both long sides",
         about="mats with the white cloth pinned over them; drop the dice on top_y")
    return {"den_mat": p}


@propset("den_things")
def _(cache):
    art_den(cache)
    # The cup stands mouth down, as it does once it has been slammed: origin at the middle of its mouth.
    coil = []
    n = 22
    for k in range(n):
        t = k / (n - 1)
        r = 0.0600 - 0.0085 * t - 0.0120 * max(0.0, t - 0.86) / 0.14
        coil.append((r, 0.0025 + 0.0043 * k))
    prof = []
    for r, y in coil:
        prof += [(r - 0.0006, y - 0.00215), (r + 0.0014, y - 0.0012), (r + 0.0020, y), (r + 0.0014, y + 0.0012)]
    top = coil[-1][1]
    lid = []
    for k in range(9):
        r = 0.0385 - 0.0045 * k
        lid += [(r + 0.0020, top + 0.0023), (r, top + 0.0040), (max(0.0, r - 0.0020), top + 0.0025)]
    cup = [lathe(prof + lid, "rattan", 60, dens=2.2), lathe([(q[0] - 0.0052, q[1]) for q in coil[::-1]] + [(0.0560, 0.0), (0.0600, 0.0), (0.0612, 0.0015)], "rattan", 48, dens=1.3),
           lathe([(0.0, top - 0.013), (0.020, top - 0.012), (0.036, top - 0.006), (0.0385, top - 0.001)][::-1], "cotton", 32, dens=1.0)]
    cup += [tube([((0.0622) * math.cos(q), 0.0035, 0.0622 * math.sin(q)) for q in np.linspace(0, 2 * PI, 49)[:-1]], 0.0026, "rattan", 8, closed=True, dens=1.4)]
    meta("den_cup", origin="the middle of its open mouth, standing mouth down", mouth_radius=0.056, inside_height=round(top - 0.012, 4), about="woven cane, padded inside at the closed end so the dice bounce; turn it over to shake")
    die = [box(DIE, DIE, DIE, "die_bone", 0.0017, 4, dens=5.0)]
    meta("den_die", origin="its middle", size=DIE, faces={"+y": 1, "-y": 6, "+z": 2, "-z": 5, "+x": 3, "-x": 4}, about="opposite faces add to seven; the one is red")
    tags = {}
    for i, v in enumerate((100, 500, 1000, 10000)):
        x = 0.085 * i
        body = box(0.0350, 0.1000, 0.0064, "hinoki_y", 0.0012, 2, dens=1.2)
        fr = decal("tally", x - 0.0163, -0.0485, x + 0.0163, 0.0485, dens=3.0).at(T(0, 0, 0.00325))
        bk = decal("tally", x - 0.0163, -0.0485, x + 0.0163, 0.0485, dens=3.0).dup(T(0, 0, -0.00325) @ R("y", 180))
        bk.src = fr.src
        tags[f"den_tally_{v}"] = place([body, fr, bk], T(0, 0.0032, 0), R("x", -90))
        meta(f"den_tally_{v}", yen=v, size=[0.035, 0.0064, 0.10], origin="under its middle, lying flat, face up")
    # The cushion.
    o = rrect(0.55, 0.59, 0.065, 6)
    cu = [pad(o, 0.066, "kasuri", 0.022, 0.016, 12)]
    tie = [tube([(0, 0.092, 0), (0.012 * math.cos(q), 0.096, 0.012 * math.sin(q)), (0.030 * math.cos(q), 0.0875, 0.030 * math.sin(q))], 0.0011, "cotton", 6, smooth=0.006, dens=0.6) for q in np.linspace(0.3, 0.3 + 2 * PI, 9)[:-1]]
    cu += tie
    tas = [tube([(0, 0, 0), (0.012 + 0.008 * math.sin(k), -0.004, 0.006 * (k - 2)), (0.040, -0.018, 0.009 * (k - 2))], 0.0012, "cotton", 6, smooth=0.01, dens=0.6) for k in range(5)]
    cu += spread(tas, [T(sx * 0.262, 0.034, sz * 0.282) @ R("y", -math.degrees(math.atan2(sz, sx))) for sx in (-1, 1) for sz in (-1, 1)])
    meta("den_cushion", seat_y=0.085)
    return {"den_cup": cup, "den_die": die, **tags, "den_cushion": cu}


@propset("den_room")
def _(cache):
    art_den(cache)
    # Brazier: glazed jar, ash, live charcoal, an iron trivet and kettle.
    jar = [lathe(fillet([(0.0, 0.012), (0.110, 0.012), (0.110, 0.0), (0.130, 0.0), (0.136, 0.020), (0.186, 0.090), (0.196, 0.170), (0.186, 0.226), (0.192, 0.240), (0.184, 0.248), (0.170, 0.246), (0.164, 0.232), (0.172, 0.170), (0.168, 0.150)], 0.008, 3), "porcelain_blue", 72),
           grid(lambda u, v: (0.170 * v * math.cos(2 * PI * u), 0.186 + 0.020 * math.exp(-(v / 0.45) ** 2) - 0.004 * math.sin(5 * PI * u) ** 2 * v + 0.004 * v ** 6, 0.170 * v * math.sin(2 * PI * u)), 48, 12, "ash", wrap_u=True, flip=True)]
    rng = np.random.default_rng(3)
    coal = []
    for k in range(9):
        q = k * 2.4
        c = lathe([(0.0, -0.030), (0.0125, -0.030), (0.0140, -0.012), (0.0130, 0.010), (0.0135, 0.030), (0, 0.030)], "charcoal", 9, dens=0.9)
        coal.append((c, T(0.036 * math.cos(q), 0.212 + 0.010 * (k % 3), 0.036 * math.sin(q)) @ R("y", rng.uniform(0, 360)) @ R("z", 62 + rng.uniform(-14, 20))))
    glow = [c.at(m) for c, m in coal]
    trivet = [tube([(0.088 * math.cos(q), 0.262, 0.088 * math.sin(q)) for q in np.linspace(0, 2 * PI, 37)[:-1]], 0.0052, "cast_iron", 8, closed=True)]
    trivet += ring_of([tube([(0.060, 0.266, 0), (0.088, 0.264, 0), (0.100, 0.215, 0), (0.104, 0.175, 0)], 0.0050, "cast_iron", 8, smooth=0.012)], 3, 20)
    ket = [lathe(fillet([(0.0, 0.0), (0.060, 0.0), (0.092, 0.020), (0.102, 0.058), (0.086, 0.094), (0.052, 0.110), (0.046, 0.116), (0.040, 0.116), (0.040, 0.108)], 0.010, 4), "cast_iron", 48),
           lathe(fillet([(0.0405, 0.112), (0.044, 0.118), (0.030, 0.126), (0.010, 0.128), (0.007, 0.133), (0.0125, 0.141), (0.009, 0.148), (0, 0.149)], 0.003, 3), "cast_iron", 32), tube([(0.084, 0.052, 0), (0.118, 0.074, 0), (0.132, 0.104, 0)], 0.0125, "cast_iron", 12, smooth=0.02, scale=lambda t: 1.25 - 0.5 * t)]
    ket += [tube([(0, 0.098, 0.070), (0, 0.150, 0.092), (0, 0.232, 0.060), (0, 0.232, -0.060), (0, 0.150, -0.092), (0, 0.098, -0.070)], 0.0048, "cast_iron", 8, smooth=0.045)]
    ket += [p for row in range(4) for p in ring_of([sphere(0.0030, "cast_iron", 8, 4, 0.5).at(T(0.1012 - 0.0006 * (row - 1) ** 2, 0.046 + 0.0095 * row, 0))], 40, 4.5 * row)]
    jar += place(trivet + ket[:0]) + place(ket, T(0, 0.2705, 0), R("y", 35))
    jar += [tube([(0.120, 0.196, 0.055), (0.158, 0.330, 0.105)], 0.0022, "brass_old", 6), tube([(0.126, 0.196, 0.048), (0.166, 0.330, 0.095)], 0.0022, "brass_old", 6)]  # fire tongs
    meta("den_brazier.glow", about="live charcoal: draw glowing, dull red to orange")
    # Crate: the boards nailed on corner posts, open at the top.
    W, D, H = 0.52, 0.36, 0.32
    cr = spread([box(W, 0.090, 0.012, "sugi_x", 0.0015, 1)], [T(0, 0.052 + 0.104 * k, s * (D / 2 - 0.006)) for k in range(3) for s in (1, -1)])
    cr += spread([box(0.012, 0.090, D - 0.026, "sugi_z", 0.0015, 1)], [T(s * (W / 2 - 0.022), 0.052 + 0.104 * k, 0) for k in range(3) for s in (1, -1)])
    cr += spread([box(0.030, H - 0.010, 0.030, "sugi_y", 0.002, 1)], [T(sx * (W / 2 - 0.045), H / 2 - 0.005, sz * (D / 2 - 0.028)) for sx in (-1, 1) for sz in (-1, 1)])
    cr += spread([box(W - 0.03, 0.010, 0.080, "sugi_x", 0.0015, 1)], [T(0, 0.012, (k - 1.5) * 0.086) for k in range(4)])
    cr += [decal("crate", -0.24, -0.15 + 0.104 * k + 0.0, 0.24, -0.15 + 0.104 * k + 0.086, dens=1.2).at(T(0, 0.052 + 0.104 * k, D / 2 + 0.0005)) for k in range(3)]
    nail = lathe([(0.0030, -0.0004), (0.0028, 0.0006), (0, 0.0009)], "cast_iron", 8, dens=0.7)
    cr += spread([nail], [T(sx * (W / 2 - 0.040 + 0.012 * j), 0.030 + 0.104 * k + 0.044 * j, D / 2) @ R("x", 90) for sx in (-1, 1) for k in range(3) for j in (0, 1)])
    meta("den_crate", top_y=H, about="open sake crate; stand it on its side or lay a board across for a table")
    # A lamp on a cloth-covered flex. Origin where the flex leaves the ceiling.
    lp = [tube([(0, 0, 0), (0.004, -0.40, 0.002), (0, -0.86, 0)], 0.0032, "cloth_dark", 8, step=0.1), lathe(fillet([(0.0, 0.0), (0.030, -0.002), (0.034, -0.016), (0.012, -0.026), (0, -0.026)][::-1], 0.003, 2), "bakelite", 24)]
    lp += [lathe(fillet([(0.018, -0.935), (0.020, -0.900), (0.016, -0.868), (0.006, -0.858), (0, -0.858)], 0.003, 3), "bakelite", 28)]
    lp += [lathe([(0.150, -1.000), (0.1515, -0.997), (0.150, -0.990), (0.118, -0.962), (0.062, -0.935), (0.026, -0.918), (0.0205, -0.905)], "enamel_green", 56), lathe([(0.0205, -0.908), (0.026, -0.921), (0.062, -0.938), (0.118, -0.965), (0.150, -1.000)], "enamel_white", 56)]
    lp_glow = [lathe([(0.0, -1.012), (0.014, -1.009), (0.026, -0.996), (0.030, -0.978), (0.026, -0.958), (0.014, -0.936), (0.0125, -0.925)], "bulb", 28)]
    meta("den_lamp", origin="its flex at the ceiling", hangs=1.012, light_at=[0, -0.985, 0], about="swing it and its .glow about the origin when a train passes")
    return {"den_brazier": jar, "den_brazier.glow": glow, "den_crate": cr, "den_lamp": lp, "den_lamp.glow": lp_glow}


SURF["charcoal"] = lambda n: dict(c=n.mix("#ff6a18", "#2a0a04", n.ss(n.noise(n.P, 90, 4, 0.65), 0.42, 0.62)), r=0.9)
