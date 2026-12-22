"""The cabaret "Yako" (Night Light): half-round stage with its bulbs, the drape behind it,
tufted booths, lamp tables, the mirror ball, bandstand, drum kit, microphone and rose columns.

After the big Ginza houses of the time: red everywhere, bare bulbs, mirrors, artificial
roses, a house band on the stand. The house, its band and every sign are invented.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import PI, Part, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, lathe, place, rad, ring_of, rrect, sphere, spread, sweep, tube
from fk_joinery import ccw
from fk_kit import meta, propset
from fk_machines import Z
from fk_surface import SURF, metal, smudge, surf, wood
from tn_common import behind, decal, jtext, pp, printed, round_decal, velvet

RS, HS = 2.60, 0.50  # the stage


@surf("parquet")
def _(n):
    """Maple blocks laid basket fashion, scuffed by heels and drum spurs."""
    s = 0.30
    cx, cz = n.m("FLOOR", n.x / s), n.m("FLOOR", n.z / s)
    odd = n.m("PINGPONG", cx + cz, 1.0)
    fx, fz = n.x - cx * s, n.z - cz * s
    a, b = n.lerp(n.x, n.z, odd), n.lerp(fz, fx, odd)
    k = n.m("FLOOR", b / (s / 4))
    q = n.noise(n.vec(cx * 3.1 + k * 0.37, cz * 2.3 + odd, k * 1.9), 1.7, 0)
    d = wood(n, a + q * 9.0, b, n.y, "#c98d4a", "#8a5526", (0.14, 0.34))
    joint = n.max(n.ss(pp(n, b, s / 4), 0.0011, 0.0005), n.ss(n.min(pp(n, n.x, s), pp(n, n.z, s)), 0.0011, 0.0005))
    c = n.shade(d["c"], n.ss(q, 0.3, 0.7, 0.80, 1.15))
    scuff = n.ss(n.noise(n.vec(n.x * 9 + n.z * 4, n.z * 34, 0), 1.0, 4, 0.7), 0.62, 0.74)
    c = n.mix(n.mix(c, "#d8b98c", scuff * 0.22), "#1c0f07", joint * 0.8)
    return dict(c=c, r=d["r"] + scuff * 0.18 + joint * 0.3, h=joint * -0.0005, bevel=0.0012)


SURF["quilt_gold"] = lambda n: metal(n, "#d6a243", (0.22, 0.4), tarnish="#7a5120", tar=0.35)
SURF["sparkle_red"] = lambda n: dict(c=n.mix("#8e0c16", "#ff6a5a", n.ss(n.m("ADD", n.vor(n.P, 900.0, out="Color"), 0.0), 0.72, 0.95) * 0.7), r=smudge(n, 0.08, 0.18), m=0.45, bevel=0.001)
SURF["drumskin"] = lambda n: dict(c=n.mix("#ece3cd", "#a89a7a", n.ss(n.noise(n.P, 9, 5, 0.65), 0.5, 0.8) * 0.7), r=0.6, h=n.noise(n.P, 90, 3) * 0.0001)
SURF["cymbal"] = lambda n: metal(n, "#d0a046", (0.16, 0.3), n.radius(n.x, n.z), 0.35, tarnish="#6e4a1c", tar=0.4)
SURF["rose"] = lambda n: dict(c=n.mix("#c4142a", "#5a0510", n.cavity(0.014)), r=0.8, h=n.noise(n.P, 200, 3) * 0.0002)
SURF["leaf"] = lambda n: dict(c=n.mix("#23573a", "#0f2d1e", n.ss(n.noise(n.P, 60, 3), 0.35, 0.7)), r=0.62)
SURF["shade_rose"] = lambda n: dict(c=n.mix("#ff8f70", "#ffc79a", n.ss(n.abs(n.sin(n.angle(n.z, n.x) * 12.0)), 0.1, 0.9)), r=0.6)
SURF["bulb_dim"] = SURF["bulb"]


def pleated(g, deep):
    """Splits each square of a buttoned surface along its pleat, so the pleats run clean. deep: 1 if pleats lie farther from the y axis, -1 if nearer."""
    f, uv = [], []
    for q, w in zip(g.f, g.uv):
        r = [deep * math.hypot(g.v[k][0], g.v[k][2]) for k in q]
        for t in ((0, 1, 2), (0, 2, 3)) if r[0] + r[2] >= r[1] + r[3] else ((1, 2, 3), (1, 3, 0)):
            f.append(tuple(q[k] for k in t))
            uv.append(tuple(w[k] for k in t))
    return Part(g.v, f, uv, g.mat, g.dens)


def art_cabaret(cache):
    a = Art("cb_front", -0.30, -0.45, 0.30, 0.45, 2048)
    a.rect(-0.30, -0.45, 0.30, 0.45, "#6d0914")
    a.rays(0, -0.45, 0.10, 1.2, 26, "#8f121c", 0, 180, 0.5)
    a.frame(-0.275, -0.425, 0.275, 0.425, 0.010, "#d8b061", 0.03, foil=1)
    a.frame(-0.258, -0.408, 0.258, 0.408, 0.003, "#d8b061", 0.022, foil=1)
    a.disc(0.02, 0.175, 0.128, "#f3dc9a", n=72)
    a.disc(0.065, 0.200, 0.112, "#7d0d18", n=72)
    for x, y, r in ((0.10, 0.25, 0.022), (0.15, 0.17, 0.014), (0.07, 0.15, 0.010)):
        a.star(x, y, r, "#f3dc9a", 5)
    a.text("The", 0, -0.035, 0.042, "#f3dc9a", "script")
    a.text("NIGHT LIGHTS", 0, -0.115, 0.062, "#f3dc9a", "deco", fit=0.47)
    jtext(a, "夜光楽団", 0, -0.225, 0.072, "#f3dc9a", "jpfat", 1.12)
    a.text("ORCHESTRA", 0, -0.330, 0.030, "#d8b061", "deco", spacing=1.35, foil=1)
    a.render(cache)
    b = Art("cb_kick", -0.29, -0.29, 0.29, 0.29, 1536)
    b.disc(0, 0, 0.29, "#efe5cc", n=96)
    b.ring(0, 0, 0.245, 0.006, "#8f121c")
    b.text("NIGHT LIGHTS", 0, 0.180, 0.044, "#8f121c", "fat", bend=0.180, spacing=1.12)
    jtext(b, "夜光", 0, -0.015, 0.132, "#17120f", "brush", 1.02)
    b.text("GINZA", 0, -0.185, 0.036, "#8f121c", "fat", bend=-0.180, spacing=1.3)
    b.render(cache)


printed("cb_front", (0.12, 0.26))
printed("cb_kick", (0.5, 0.7), grime=0.4)


@propset("cb_stage")
def _(cache):
    # Half round, straight side at the back (-z). Origin: middle of the back edge, floor level.
    half = [(RS * math.cos(rad(q)), RS * math.sin(rad(q))) for q in np.linspace(0, 180, 73)]
    deck = ccw(half + [(-RS, -0.02), (RS, -0.02)])
    p = [extrude(deck, 0.040, "parquet", "y", r=0.004, seg=1, at=(0, HS - 0.020, 0), cut=0.9, dens=0.95, r_back=0)]
    run = [(x, z) for x, z in half]
    ring = lambda r0, prof, mat, **kw: sweep([(r0 * math.cos(rad(q)), 0, r0 * math.sin(rad(q))) for q in np.linspace(0, 180, 91)], prof, mat, up=(0, 1, 0), **kw)
    p += [ring(RS, fillet([(-0.03, HS - 0.030), (0.028, HS - 0.030), (0.034, HS - 0.016), (0.028, HS + 0.004), (-0.03, HS + 0.003)], 0.004, 2, True), "brass", dens=0.6), ring(RS, fillet([(-0.03, 0.02), (0.020, 0.02), (0.020, 0.045), (-0.03, 0.055)], 0.003, 2, True), "brass", dens=0.5)]

    def quilt(u, v):  # padded front, diamond stitched
        q = PI * u
        y = 0.05 + (HS - 0.085) * v
        a, b = u * 54, v * 3
        puff = 0.024 * (abs(math.sin(PI * (a + b))) * abs(math.sin(PI * (a - b)))) ** 0.75 * min(1.0, 12 * min(v, 1 - v))
        r = RS - 0.026 + puff
        return (r * math.cos(q), y, r * math.sin(q))
    p += [grid(quilt, 324, 18, "velvet_red", dens=0.55, flip=False)]
    # The front must face outward.
    if np.dot(np.cross(p[-1].v[p[-1].f[0][1]] - p[-1].v[p[-1].f[0][0]], p[-1].v[p[-1].f[0][2]] - p[-1].v[p[-1].f[0][0]]), p[-1].v[p[-1].f[0][0]] * (1, 0, 1)) < 0:
        p[-1] = grid(quilt, 324, 18, "velvet_red", dens=0.55, flip=True)
    p[-1] = pleated(p[-1], -1)
    cup = [lathe(fillet([(0.030, -0.004), (0.032, 0.006), (0.026, 0.010), (0.018, 0.004)], 0.002, 2), "brass_turned", 20, dens=0.7)]
    bulb = [lathe([(0.0140, 0.0), (0.0200, 0.012), (0.0225, 0.026), (0.0180, 0.040), (0.0090, 0.048), (0, 0.050)], "bulb", 16, dens=0.5)]
    ms = [T((RS + 0.030) * math.cos(rad(q)), HS - 0.014, (RS + 0.030) * math.sin(rad(q))) @ R("y", 90 - q) @ Z for q in np.linspace(3, 177, 45)]
    p += spread(cup, ms)
    glow = spread(bulb, ms)
    # A step at each side of the front, brass nosed.
    for s in (-1, 1):
        m = R("y", 90 - (90 - 38 * s)) @ T(0, 0, RS)
        p += [box(0.90, 0.25, 0.34, "velvet_dark", 0.010, 2, cut=0.5, dens=0.6).at(m @ T(0, 0.125, 0.150)), box(0.92, 0.030, 0.36, "parquet", 0.005, 2, cut=0.5, dens=0.8).at(m @ T(0, 0.262, 0.155)), box(0.93, 0.024, 0.014, "brass", 0.004, 2, cut=0.5, dens=0.6).at(m @ T(0, 0.264, 0.336))]
    meta("cb_stage", origin="middle of its straight back edge", top_y=HS, radius=RS, steps_at_degrees=[-38, 38])
    meta("cb_stage.glow", about="footlight bulbs: draw glowing, or chase them in thirds")
    return {"cb_stage": p, "cb_stage.glow": glow}


@propset("cb_drape")
def _(cache):
    W, H = 5.40, 3.30
    rng = np.random.default_rng(17)
    ph = rng.uniform(0, 6, 4)

    def fold(u, v, k=1.0):
        x = (u - 0.5) * W
        a = x * 2 * PI / 0.165 + 0.55 * math.sin(2.3 * x + ph[0]) + 0.35 * math.sin(5.1 * x + ph[1] + 2 * v)
        deep = 0.028 + 0.030 * (1 - v) + 0.010 * math.sin(1.7 * x + ph[2])
        return (x + 0.018 * math.sin(2 * a) * (1 - v), 0.02 + (H - 0.02) * v, k * deep * math.sin(a))
    p = [grid(lambda u, v: fold(u, v), 460, 10, "velvet_red", dens=0.62)]
    # Swags across the top, bullion fringe on each.
    n = 6
    sw = W / n

    def swag(u, v):
        x = (u - 0.5) * sw
        drop = (1 - (2 * u - 1) ** 2)
        y = H + 0.05 - v * (0.16 + 0.40 * drop)
        return (x, y, 0.085 + 0.055 * math.sin(PI * v) * (0.4 + drop) + 0.016 * math.sin(v * 2 * PI * 5) * (0.35 + 0.65 * drop) * min(1, 6 * v))
    s = [grid(swag, 28, 40, "velvet_dark", flip=True, dens=0.7)]
    s = [q if np.cross(q.v[q.f[600][1]] - q.v[q.f[600][0]], q.v[q.f[600][2]] - q.v[q.f[600][0]])[2] > 0 else grid(swag, 28, 40, "velvet_dark", dens=0.7) for q in s]
    edge = [swag(k / 28, 1.0) for k in range(29)]
    s += [tube(edge, 0.0100, "gold_braid", 8, dens=0.9)]
    strand = lathe([(0, -0.085), (0.0040, -0.084), (0.0032, -0.040), (0.0040, 0.0)], "gold_braid", 4, dens=0.6)
    e = np.array(edge)
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(e, axis=0), axis=1))])
    s += spread([strand], [T(*[float(np.interp(q, d, e[:, k])) for k in range(3)]) for q in np.arange(0.006, d[-1], 0.0105)])
    p += spread(s, [T((k - (n - 1) / 2) * sw, 0, 0) for k in range(n)])
    tail = [grid(lambda u, v: ((u - 0.5) * 0.20 * (1 + 0.35 * v), H + 0.05 - 0.80 * v * (1 - 0.25 * abs(2 * u - 1)), 0.115 + 0.020 * math.sin(u * 6 * PI)), 24, 14, "velvet_dark", dens=0.7)]
    if np.cross(tail[0].v[tail[0].f[100][1]] - tail[0].v[tail[0].f[100][0]], tail[0].v[tail[0].f[100][2]] - tail[0].v[tail[0].f[100][0]])[2] < 0:
        tail = [Part(tail[0].v, [q[::-1] for q in tail[0].f], [q[::-1] for q in tail[0].uv], "velvet_dark", 0.7)]
    ros = [lathe(fillet([(0.052, 0), (0.052, 0.008), (0.036, 0.016), (0.030, 0.026), (0.012, 0.034), (0, 0.035)], 0.004, 3), "gold_braid", 28)]
    p += spread(flat([tail, place(ros, T(0, H + 0.00, 0.140), Z)]), [T((k - n / 2) * sw, 0, 0) for k in range(n + 1)])
    p += [box(W + 0.20, 0.12, 0.20, "velvet_dark", 0.02, 3, cut=0.8, at=(0, H + 0.075, 0.02), dens=0.5), tube([(-W / 2 - 0.10, H + 0.02, 0.128), (W / 2 + 0.10, H + 0.02, 0.128)], 0.011, "gold_braid", 8, step=0.5, dens=0.6)]
    meta("cb_drape", origin="bottom middle", size=[W, H + 0.135], about="hangs behind cb_stage; one-sided, put it near the wall")
    return {"cb_drape": p}


@propset("cb_seating")
def _(cache):
    # Booth: a deep-buttoned horseshoe for six, open toward +z.
    a0, a1 = -28, 208
    N = 22  # buttons round the back

    def at(u, r, y):
        q = rad(a0 + (a1 - a0) * u)
        return (r * math.cos(q), y, -r * math.sin(q))

    def tuft(u, v):  # pleats run corner to corner between the buttons, each diamond stuffed full
        A, B = u * N, v * 3
        a, b = abs(math.sin(PI * (A + B / 2))), abs(math.sin(PI * (A - B / 2)))
        k = min(1.0, max(0.0, (B - 2.3) / 0.7))
        k = k * k * (3 - 2 * k)  # smooth out under the roll
        return 0.042 * (a * b) ** 0.75 * (1 - k) + 0.028 * k

    def back(u, v):
        end = min(1.0, min(u, 1 - u) / 0.018)
        e = math.sqrt(max(0.0, 1 - (1 - end) ** 2))
        if v < 2 / 3 + 1e-9:  # the tufted inside, from the seat up
            t = v * 1.5
            return at(u, 1.075 - (0.030 + tuft(u, t)) * e + 0.05 * t, 0.40 + 0.56 * t)
        if v < 8 / 9 + 1e-9:  # the roll over the top
            t = (v - 2 / 3) * 4.5 * PI
            return at(u, 1.125 + 0.028 - 0.058 * math.cos(t) * e - 0.028 * (1 - t / PI), 0.96 + 0.062 * math.sin(t) * (0.3 + 0.7 * e))
        t = (v - 8 / 9) * 9
        return at(u, 1.153 + 0.058 * e * (1 - t) + 0.02 * t, 0.96 - 0.10 * t)
    g = grid(back, 352, 36, "velvet_red", dens=0.95)
    i = 176 * 36 + 10
    f = g.f[i]
    if np.cross(g.v[f[1]] - g.v[f[0]], g.v[f[2]] - g.v[f[0]])[2] < 0:  # the inside of the back must face the table
        g = grid(back, 352, 36, "velvet_red", dens=0.95, flip=True)
    b = [pleated(g, 1)]
    btn = lathe([(0.013, 0.0), (0.012, 0.004), (0.006, 0.0065), (0, 0.007)], "velvet_dark", 10, dens=0.7)
    ms = []
    for j in range(1, 3):
        for k in range(N):
            u = (k + 0.5 * (j % 2)) / N
            if 0.02 < u < 0.98:
                x, y, z = at(u, 1.075 - 0.032 + 0.05 * j / 3, 0.40 + 0.56 * j / 3)
                ms.append(T(x, y, z) @ R("y", (a0 + (a1 - a0) * u) + 180) @ R("z", -90))
    b += spread([btn], ms)

    def seat(u, v):
        end = min(1.0, min(u, 1 - u) / 0.016)
        e = math.sqrt(max(0.0, 1 - (1 - end) ** 2))
        prof = [(1.06, 0.452), (0.95, 0.462), (0.80, 0.466), (0.66, 0.462), (0.585, 0.448), (0.553, 0.420), (0.552, 0.385), (0.570, 0.340)]
        r, y = prof[int(round(v * 7))]
        crease = 0.010 * math.exp(-(((u * 6) % 1 - 0.0) / 0.03) ** 2) + 0.010 * math.exp(-(((u * 6) % 1 - 1.0) / 0.03) ** 2)
        return at(u, r, 0.34 + (y - 0.34) * (0.6 + 0.4 * e) - crease)
    q = grid(seat, 180, 7, "velvet_red", dens=0.95)
    f = q.f[90 * 7 + 2]
    if np.cross(q.v[f[1]] - q.v[f[0]], q.v[f[2]] - q.v[f[0]])[1] < 0:
        q = grid(seat, 180, 7, "velvet_red", dens=0.95, flip=True)
    b.append(q)
    path = lambda r, y, k0=0.0, k1=1.0, n=60: [at(k0 + (k1 - k0) * k / n, r, y) for k in range(n + 1)]
    wall = lambda r, y0, y1, mat, out, dens=0.8: sweep(path(r, 0), [(-0.010, y0), (0.010, y0), (0.010, y1), (-0.010, y1)], mat, dens=dens)
    b += [wall(1.168, 0.06, 0.88, "keyaki_u", 1), wall(0.590, 0.09, 0.345, "velvet_dark", -1, 0.7), wall(0.600, 0.0, 0.09, "brass", -1, 0.6), wall(1.160, 0.0, 0.07, "brass", 1, 0.5)]
    for u in (0.0, 1.0):
        c = np.array(at(u, 0.86, 0))
        ang = a0 + (a1 - a0) * u
        b += [box(0.62, 0.40, 0.030, "keyaki_y", 0.006, 2, cut=0.4, dens=0.8).at(T(c[0], 0.20, c[2]) @ R("y", ang)), box(0.170, 1.04, 0.032, "keyaki_y", 0.010, 3, cut=0.4, dens=0.8).at(T(*at(u, 1.115, 0.52)) @ R("y", ang))]
    b += [tube(path(1.170, 0.900, n=90), 0.0085, "gold_braid", 8, dens=0.8), tube(path(0.560, 0.372, n=90), 0.0055, "gold_braid", 8, dens=0.8)]
    meta("cb_booth", seat_y=0.46, opens="+z", seats=6, table_at=[0, 0, 0], outside_radius=1.21)
    # Lamp table: marble in a brass rim, a pleated rose shade.
    t = [lathe(fillet([(0, 0.0), (0.215, 0.0), (0.215, 0.010), (0.190, 0.020), (0.060, 0.040), (0.032, 0.080), (0.026, 0.120), (0.026, 0.560), (0.036, 0.600), (0.110, 0.622), (0.110, 0.628)], 0.008, 3), "cast_iron", 44), lathe([(0.0265, 0.300), (0.034, 0.306), (0.034, 0.330), (0.0265, 0.336)], "brass_turned", 32, dens=0.7),
         lathe([(0.0, 0.628), (0.352, 0.628)], "keyaki_x", 56, dens=0.4), lathe([(0.351, 0.6525), (0.0, 0.6525)], "marble", 64, dens=1.2), lathe(fillet([(0.350, 0.626), (0.359, 0.628), (0.361, 0.640), (0.359, 0.652), (0.350, 0.6532)], 0.002, 2), "brass", 72)]
    lz = -0.0
    t += place([lathe(fillet([(0, 0), (0.052, 0.0), (0.052, 0.006), (0.030, 0.014), (0.012, 0.026), (0.0085, 0.050), (0.014, 0.075), (0.0085, 0.100), (0.0085, 0.165)], 0.004, 3), "brass_turned", 32)], T(0, 0.6525, lz))
    shade = [grid(lambda u, v: ((0.082 - 0.036 * v + 0.0022 * math.sin(2 * PI * u * 40)) * math.cos(2 * PI * u), 0.118 + 0.098 * v, (0.082 - 0.036 * v + 0.0022 * math.sin(2 * PI * u * 40)) * math.sin(2 * PI * u)), 160, 5, "shade_rose", wrap_u=True, flip=True, dens=0.8)]
    glow = place(shade, T(0, 0.6525, lz))
    t += place([lathe([(0.0835, 0.114), (0.0865, 0.118), (0.0835, 0.122)], "gold_braid", 56, dens=0.8), lathe([(0.0465, 0.213), (0.0490, 0.216), (0.0465, 0.219)], "gold_braid", 40, dens=0.8)], T(0, 0.6525, lz))
    meta("cb_table", top_y=0.653, about="stands inside cb_booth or alone")
    meta("cb_table.glow", about="lamp shade: draw glowing; hostesses change its colour to call a waiter")
    return {"cb_booth": b, "cb_table": t, "cb_table.glow": glow}


@propset("cb_show")
def _(cache):
    art_cabaret(cache)
    # Mirror ball: about 2,000 real facets, each set a hair out of true. Origin at its middle.
    RB, s = 0.300, 0.0225
    rng = np.random.default_rng(6)
    tile_ = Part([(-0.5, -0.5, 0), (0.5, -0.5, 0), (0.5, 0.5, 0), (-0.5, 0.5, 0)], [(0, 1, 2, 3)], [((0, 0), (0.021, 0), (0.021, 0.021), (0, 0.021))], "mirror", 8.0)
    ball, first = [sphere(RB - 0.003, "slotblack", 40, 24, 0.25)], True
    rows = int(PI * RB / s)
    for j in range(1, rows):
        la = PI * j / rows - PI / 2
        n = max(6, int(2 * PI * RB * math.cos(la) / s))
        w = 2 * PI * RB * math.cos(la) / n - 0.0012
        for k in range(n):
            m = R("y", 360.0 * (k + 0.5 * (j % 2)) / n) @ R("x", -math.degrees(la)) @ T(0, 0, RB) @ R("x", rng.normal(0, 0.6)) @ R("y", rng.normal(0, 0.6)) @ S(w, s - 0.0012, 1)
            ball.append(tile_.at(m) if first else tile_.dup(m))
            first = False
    ball += [lathe(fillet([(0.052, 0.292), (0.052, 0.306), (0.030, 0.314), (0.012, 0.320), (0.012, 0.350), (0, 0.352)], 0.003, 2), "chrome_turned", 28), tube([(0, 0.35, 0), (0, 0.62, 0)], 0.0045, "chrome", 8), lathe(fillet([(0.0, 0.62), (0.055, 0.62), (0.060, 0.626), (0.060, 0.690), (0.0, 0.692)], 0.004, 2), "enamel_black", 32)]
    meta("cb_mirrorball", origin="the ball's middle; the motor box above touches the ceiling at +0.692", radius=RB, turns_about="y", about="aim two or three spotlights at it and scatter their reflections")
    # Bandstand front, music on top; a microphone of the time.
    st = [extrude(fillet([(-0.30, 0.0), (0.30, 0.0), (0.33, 0.82), (0.0, 0.93), (-0.33, 0.82)], [0.02, 0.02, 0.05, 0.3, 0.05], 6, True), 0.026, "enamel_ox", "z", r=0.006, seg=2, at=(0, 0.02, 0), cut=0.4), decal("cb_front", -0.285, -0.435, 0.285, 0.435, w=0.555, h=0.80, dens=1.3).at(T(0, 0.445, 0.0136))]
    st += [box(0.58, 0.020, 0.26, "enamel_ox", 0.004, 2, at=(0, 0.80, -0.130)).at(T()), box(0.56, 0.34, 0.012, "enamel_ox", 0.004, 2).at(T(0, 0.945, -0.160) @ R("x", -22)), box(0.44, 0.31, 0.0015, "paper", 0.0004, 1).at(T(0.01, 0.955, -0.1505) @ R("x", -22) @ R("z", 2)), box(0.56, 0.018, 0.040, "brass", 0.004, 2, at=(0, 0.806, -0.090))]
    st += [box(0.024, 0.80, 0.24, "enamel_ox", 0.004, 1, cut=0.4, at=(s_ * 0.275, 0.41, -0.120), dens=0.6) for s_ in (-1, 1)]
    meta("cb_bandstand", faces="+z", about="put five or six in a row; player sits at -z")
    mic = [lathe(fillet([(0, 0), (0.135, 0.0), (0.140, 0.008), (0.120, 0.024), (0.040, 0.034), (0.016, 0.050), (0.013, 0.080)], 0.006, 3), "cast_iron", 44), lathe([(0.0115, 0.06), (0.0115, 0.86)], "chrome", 20), lathe(fillet([(0.0115, 0.84), (0.0170, 0.845), (0.0170, 0.885), (0.0110, 0.892), (0.0085, 0.895), (0.0085, 1.42), (0, 1.42)], 0.002, 2), "chrome", 24)]
    hw, hh, hd = 0.0345, 0.062, 0.0300

    def shell(u, v):
        q, t = 2 * PI * u, -1 + 2 * v
        k = (1 - abs(t) ** 3.2) ** 0.36
        rib = 1 - 0.055 * (abs(math.sin(q * 9)) < 0.45) * (abs(t) < 0.80)
        return (hw * k * rib * math.cos(q), hh * t, hd * k * rib * math.sin(q))
    head = [grid(shell, 108, 26, "chrome", wrap_u=True, flip=True, dens=1.3), box(0.0750, 0.0135, 0.0660, "chrome", 0.006, 3), box(0.012, 0.128, 0.0665, "chrome", 0.005, 3)]
    head += [tube([(-0.043, 0.0, 0), (-0.043, -0.052, 0), (0, -0.082, 0), (0.043, -0.052, 0), (0.043, 0.0, 0)], 0.0052, "chrome", 10, smooth=0.025)] + spread([lathe([(0.0095, -0.004), (0.0095, 0.006), (0, 0.007)], "chrome_turned", 16)], [T(sx * 0.043, 0, 0) @ R("z", -90 * sx) for sx in (-1, 1)])
    mic += place(head, T(0, 1.500, 0), R("x", -14))
    mic += [tube([(0, 1.42, -0.012), (0.012, 1.10, -0.024), (0.016, 0.40, -0.022), (0.05, 0.02, -0.10), (0.30, 0.006, -0.32), (0.55, 0.006, -0.30)], 0.0036, "rubber_black", 8, smooth=0.12, dens=0.6)]
    meta("cb_mic", mouth_y=1.50, faces="+z is away from the singer")
    return {"cb_mirrorball": ball, "cb_bandstand": st, "cb_mic": mic}


@propset("cb_drums")
def _(cache):
    art_cabaret(cache)
    # Shells in red sparkle, calf heads. The drummer sits at -z.
    def drum(r, h, head_top=True, head_bottom=True, lugs=8, skin="drumskin"):
        q = [lathe([(r, -h / 2 + 0.018), (r, h / 2 - 0.018)], "sparkle_red", 64, dens=0.9)]
        hoop = [(r - 0.004, 0.020), (r + 0.007, 0.018), (r + 0.007, -0.014), (r + 0.001, -0.016)][::-1]
        hp = lathe(hoop + [(r - 0.006, 0.012)], "chrome", 64, dens=0.7)
        q += [hp.at(T(0, h / 2, 0)), hp.dup(T(0, -h / 2, 0) @ S(1, -1, 1)), lathe([(r - 0.003, h / 2 + 0.012), (0, h / 2 + 0.012)], skin, 48)]
        rod = [tube([(r + 0.013, -h / 2 + 0.004, 0), (r + 0.013, h / 2 - 0.004, 0)], 0.0030, "chrome", 8, dens=0.6), box(0.014, min(0.060, h * 0.4), 0.016, "chrome", 0.004, 2, at=(r + 0.007, 0, 0), dens=0.8), lathe([(0, 0.0), (0.0052, 0.0), (0.0052, 0.007), (0, 0.008)], "chrome", 8, dens=0.6).at(T(r + 0.013, h / 2 + 0.002, 0)), box(0.012, 0.010, 0.018, "chrome", 0.003, 1, at=(r + 0.010, h / 2 - 0.004, 0), dens=0.6)]
        return q + ring_of(rod, lugs, 11)
    kick = drum(0.290, 0.36, lugs=10)
    k = place(kick, T(0, 0.305, 0.05), R("x", 90)) + [round_decal("cb_kick", 0.284, dens=1.2).at(T(0, 0.305, 0.05 + 0.180 + 0.0128))]
    k += [tube([(s * 0.27, 0.22, 0.12), (s * 0.40, 0.008, 0.22)], 0.0065, "chrome", 8) for s in (-1, 1)]
    k += [box(0.085, 0.008, 0.26, "chrome", 0.003, 2).at(T(0.0, 0.050, -0.30) @ R("x", -14)), tube([(0, 0.06, -0.185), (0, 0.24, -0.165)], 0.0045, "chrome", 8), sphere(0.030, "felt_grey", 18, 10, 0.8).at(T(0, 0.262, -0.160))]
    k += place(drum(0.178, 0.150, lugs=8), T(-0.36, 0.665, -0.30), R("x", -6)) + place(drum(0.205, 0.40, lugs=8), T(0.44, 0.46, -0.30), R("x", -4)) + place(drum(0.165, 0.230, lugs=6), T(0.10, 0.80, 0.02), R("x", -14))
    k += [tube([(0.10, 0.60, 0.05), (0.10, 0.70, 0.05)], 0.0110, "chrome", 12)]
    tri = lambda x, z, top, spread_=0.24, y=0.30: [tube([(x, 0.06, z), (x, top, z)], 0.0095, "chrome", 12)] + [tube([(x, y, z), (x + spread_ * math.cos(q), 0.010, z + spread_ * math.sin(q))], 0.0062, "chrome", 8) for q in (0.4, 2.5, 4.6)] + [lathe([(0, 0), (0.012, 0), (0.012, 0.018), (0, 0.022)], "rubber_black", 10, dens=0.5).at(T(x + spread_ * math.cos(q), 0, z + spread_ * math.sin(q))) for q in (0.4, 2.5, 4.6)]
    k += tri(-0.36, -0.30, 0.585, 0.20, 0.26) + tri(-0.62, -0.06, 0.86) + tri(0.42, 0.12, 1.12, 0.26, 0.42) + tri(-0.46, 0.26, 1.18, 0.26, 0.42)
    k += [tube([(0.44 + 0.215 * math.cos(q), 0.008, -0.30 + 0.215 * math.sin(q)), (0.44 + 0.215 * math.cos(q), 0.42, -0.30 + 0.215 * math.sin(q))], 0.0055, "chrome", 8) for q in (0.5, 2.6, 4.7)]
    cym = lambda r: [lathe([(0.006, 0.030), (0.030, 0.026), (0.048, 0.012), (0.060, 0.010), (r * 0.7, 0.004), (r, -0.008), (r, -0.0092), (r * 0.7, 0.0025), (0.060, 0.0085), (0.046, 0.0100), (0.028, 0.0240), (0.006, 0.028)][::-1], "cymbal", 64), lathe([(0.0, 0.028), (0.013, 0.028), (0.013, 0.038), (0, 0.039)], "felt_grey", 14, dens=0.6), lathe([(0.0, 0.036), (0.006, 0.036), (0.006, 0.056), (0, 0.058)], "chrome", 10, dens=0.6)]
    c1, c2, hat = cym(0.255), cym(0.205), cym(0.178)
    k += place(c1, T(0.42, 1.12, 0.12), R("x", -9), R("z", 7)) + place(c2, T(-0.46, 1.18, 0.26), R("x", -12), R("z", -9)) + place(hat, T(-0.62, 0.865, -0.06)) + dups(hat[:1], T(-0.62, 0.856, -0.06) @ S(1, -1, 1))
    k += [lathe(fillet([(0, 0.455), (0.150, 0.455), (0.165, 0.475), (0.160, 0.505), (0.120, 0.516), (0, 0.514)], 0.012, 4), "vinyl_red", 40).at(T(0.02, 0, -0.68))] + [q.at(T(0.02, 0, -0.68)) for q in tri(0, 0, 0.456, 0.20, 0.26)]
    k += [tube([(-0.44, 0.757, -0.38), (-0.25, 0.762, -0.17)], 0.0068, "hinoki_x", 8, scale=lambda t: 1.05 - 0.35 * t), tube([(-0.40, 0.757, -0.40), (-0.27, 0.764, -0.14)], 0.0068, "hinoki_x", 8, scale=lambda t: 1.05 - 0.35 * t)]
    meta("cb_drums", drummer="sits at -z", about="one piece")
    return {"cb_drums": k}


SURF["felt_grey"] = lambda n: dict(c=n.shade("#8d8a80", n.ss(n.noise(n.P, 700, 2), 0.3, 0.7, 0.75, 1.15)), r=0.95, h=n.noise(n.P, 700, 2) * 0.0003)


@propset("cb_column")
def _(cache):
    # A mirrored column with artificial roses wound up it.
    H, r = 3.20, 0.170
    p = [lathe(fillet([(0, 0), (0.250, 0.0), (0.250, 0.060), (0.215, 0.085), (0.200, 0.130), (r + 0.010, 0.150)], 0.008, 3), "quilt_gold", 56, dens=0.8), lathe(fillet([(r + 0.010, H - 0.170), (0.200, H - 0.150), (0.215, H - 0.105), (0.270, H - 0.060), (0.270, H)], 0.008, 3), "quilt_gold", 56, dens=0.8), lathe([(r - 0.006, 0.14), (r - 0.006, H - 0.16)], "slotblack", 32, dens=0.12)]
    N, step = 24, 0.045
    w = 2 * r * math.tan(PI / N) - 0.0016
    pane = Part([(-w / 2, -step / 2 + 0.0008, 0), (w / 2, -step / 2 + 0.0008, 0), (w / 2, step / 2 - 0.0008, 0), (-w / 2, step / 2 - 0.0008, 0)], [(0, 1, 2, 3)], [((0, 0), (w, 0), (w, step), (0, step))], "mirror", 5.0)
    rng = np.random.default_rng(2)
    first = True
    for j in range(int((H - 0.32) / step)):
        for k in range(N):
            m = R("y", 360 * k / N) @ T(0, 0.160 + step * (j + 0.5), r) @ R("x", rng.normal(0, 0.35)) @ R("y", rng.normal(0, 0.35))
            p.append(pane.at(m) if first else pane.dup(m))
            first = False

    def petal(open_, size, twist):
        def f(u, v):
            q = (u - 0.5) * 2.3
            rr = size * (0.20 + open_ * v ** 1.2) * (1 + 0.10 * math.sin(6 * u + twist) * v)
            return (rr * math.cos(q), size * (0.95 * v ** 0.8 - 0.34 * open_ * v ** 3), rr * math.sin(q))
        return grid(f, 5, 3, "rose", dens=1.4)
    ro = []
    for ring, (n, o, s_) in enumerate(((3, 0.12, 0.034), (4, 0.42, 0.037), (5, 0.85, 0.040))):
        for k in range(n):
            q = petal(o, s_, k * 1.7).at(R("y", 360 * k / n + 31 * ring))
            ro += [q, behind(q, 0.0004)]
    leaf = grid(lambda u, v: (0.030 + 0.062 * u, 0.004 + 0.012 * math.sin(PI * u) - 0.02 * u * u, 0.036 * (v - 0.5) * math.sin(PI * min(1, u * 0.94 + 0.05)) ** 0.7), 4, 2, "leaf", flip=True)
    ro += [leaf.at(R("y", 20)), leaf.dup(R("y", 155)), leaf.dup(R("y", 265)), behind(leaf.at(R("y", 20)), 0.0004)]
    ms = []
    for k in range(48):
        t = k / 47
        q = 2 * PI * 3.1 * t
        y = 0.24 + (H - 0.50) * t + 0.02 * math.sin(k * 2.1)
        ms.append(R("y", math.degrees(q)) @ T(0, y, r + 0.012) @ R("x", 90 - 22) @ R("y", k * 77) @ S(0.88 + 0.30 * ((k * 7) % 5) / 4))
    p += spread(ro, ms)
    p += [tube([((r + 0.012) * math.sin(2 * PI * 3.1 * t), 0.24 + (H - 0.50) * t, (r + 0.012) * math.cos(2 * PI * 3.1 * t)) for t in np.linspace(0, 1, 150)], 0.0075, "leaf", 7, dens=0.7)]
    meta("cb_column", height=H, about="stretch no more than a few per cent; add a ceiling block for taller rooms")
    return {"cb_column": p}
