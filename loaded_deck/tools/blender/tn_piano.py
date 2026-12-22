"""The Bellwether's ballroom grand: a 1.80 m mahogany baby grand that can get loose and slide.

Case size follows a real 5 ft 11 in grand (147 cm wide); the plate, strings, pins,
dampers, 88 keys, pedals and casters are all modelled, because in a storm the lid flies open.
The maker, "Thorne & Hale", is invented.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import PI, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, lathe, pad, place, rad, rrect, screw, spread, sweep, tube
from fk_joinery import ccw, inset
from fk_kit import meta, propset
from fk_surface import SURF, metal, smudge
from tn_common import decal, printed

W, L = 1.47, 1.80
X1, Z0, Z1 = W / 2, -L / 2, L / 2  # the pianist sits at +z; bass and hinges at -x
Y0, Y1 = 0.640, 0.985  # underside and top of the rim
LID_Y = Y1 + 0.004

SURF["plate_gold"] = lambda n: dict(c=n.mix("#c08f3c", "#7d5720", n.cavity(0.03)), r=smudge(n, 0.30, 0.44), m=0.85, h=n.noise(n.P, 500, 3) * 0.00005, bevel=0.0025)
SURF["spruce"] = lambda n: SURF["hinoki_z"](n)
SURF["string"] = lambda n: metal(n, "#b9bec2", (0.2, 0.32), dirty=0.3)
SURF["string_bass"] = lambda n: metal(n, "#b87348", (0.28, 0.42), dirty=0.3)
SURF["felt_red"] = lambda n: dict(c=n.shade("#8a1420", n.ss(n.noise(n.P, 800, 2), 0.3, 0.7, 0.75, 1.2)), r=0.96, h=n.noise(n.P, 800, 2) * 0.0002)
SURF["felt_white"] = lambda n: dict(c=n.shade("#d8d2c2", n.ss(n.noise(n.P, 800, 2), 0.3, 0.7, 0.8, 1.1)), r=0.96, h=n.noise(n.P, 800, 2) * 0.0002)
SURF["key_white"] = lambda n: dict(c=n.mix("#f1ead6", "#d5c496", n.ss(n.noise(n.P, 9, 4), 0.42, 0.78)), r=smudge(n, 0.12, 0.26), h=None, bevel=0.0008)
SURF["key_black"] = lambda n: dict(c=n.mix("#0b0908", "#1d1512", n.ss(n.noise(n.P, 60, 3), 0.4, 0.7)), r=smudge(n, 0.2, 0.36), bevel=0.0009)


def bez(a, b, c, d, n):
    t = np.linspace(0, 1, n + 1)[:, None]
    a, b, c, d = (np.array(q, float) for q in (a, b, c, d))
    return [tuple(q) for q in (1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t * t * c + t ** 3 * d]


def case_line(z_front):
    """The rim's outside from the treble front corner round the tail to the bass front corner (x, z)."""
    q = [(X1, z_front), (X1, 0.22)]
    q += bez((X1, 0.22), (X1, -0.16), (0.30, -0.12), (0.17, -0.46), 16)[1:]
    q += bez((0.17, -0.46), (0.07, -0.74), (-0.08, Z0), (-0.36, Z0), 12)[1:]
    q += bez((-0.36, Z0), (-0.60, Z0), (-X1, Z0 + 0.06), (-X1, -0.62), 9)[1:]
    return q + [(-X1, z_front)]


def art_piano(cache):
    a = Art("gp_name", -0.20, -0.030, 0.20, 0.030, 3072)
    a.rect(-0.20, -0.030, 0.20, 0.030, "#1c0906")
    a.text("Thorne & Hale", 0, 0.004, 0.0215, "#d9a950", "script", foil=1, fit=0.26)
    a.text("LONDON", 0, -0.0190, 0.0058, "#d9a950", "deco", foil=1, spacing=1.6)
    a.render(cache)


printed("gp_name", (0.06, 0.16), grime=0.0)


@propset("gp_case")
def _(cache):
    art_piano(cache)
    out = case_line(0.62)
    th = 0.052
    # Outer rim: a lacquered ribbon with a softly rounded top edge.
    p = [sweep([(x, 0, z) for x, z in out], fillet([(0, Y0), (0, Y1), (th, Y1), (th, Y0)], [0.003, 0.006, 0.006, 0.003], 3, True), "mahog_u", dens=1.0)]
    m = p[0].v
    if m[:, 0].max() > X1 + 0.01:  # sweep's sideways must run into the case, not out of it
        p = [sweep([(x, 0, z) for x, z in out], fillet([(0, Y0), (0, Y1), (-th, Y1), (-th, Y0)], [0.003, 0.006, 0.006, 0.003], 3, True), "mahog_u", dens=1.0)]
    # Cheeks: they step down in a curve beside the keys.
    ck = fillet([(0.615, Y0), (0.895, Y0), (0.895, 0.795), (0.835, 0.815), (0.800, 0.900), (0.735, Y1 - 0.030), (0.690, Y1), (0.615, Y1)], [0, 0.012, 0.035, 0.05, 0.07, 0.05, 0.03, 0], 6, True)
    p += spread([extrude(ck, th, "mahog_z", "x", r=0.005, seg=3)], [T(s * (X1 - th / 2), 0, 0) for s in (1, -1)])
    p += [box(W - 2 * th, 0.050, 0.330, "mahog_x", 0.004, 2, cut=0.5, at=(0, Y0 + 0.025, 0.725), dens=0.8), box(W - 2 * th - 0.002, 0.030, 0.026, "mahog_x", 0.006, 3, cut=0.5, at=(0, Y0 + 0.065, 0.878), dens=1.0)]
    inner = ccw([(x, z) for x, z in inset(ccw(out), th - 0.004)])
    p += [extrude(inner, 0.010, "spruce", "y", cut=0.6, at=(0, 0.780, 0), dens=0.55)]
    p += [tube([(x, 0.800, z) for x, z in inset(ccw(out), th + 0.006)[1:-1]], 0.012, "mahog_u", 6, dens=0.4)]
    # Beams below.
    p += [box(0.075, 0.10, 1.10, "mahog_z", 0.004, 1, cut=0.6, at=(x, 0.700, z), dens=0.4) for x, z in ((-0.42, -0.10), (0.0, -0.02))] + [box(1.34, 0.09, 0.075, "mahog_x", 0.004, 1, cut=0.6, at=(0, 0.700, 0.50), dens=0.4)]
    # Iron plate: webbed, bronzed, five struts.
    pl = inset(ccw(out), 0.075)
    pl = [(x, min(z, 0.475)) for x, z in pl]
    pl = [q for i, q in enumerate(pl) if math.dist(q, pl[i - 1]) > 1e-4]
    ins = np.array(inset(ccw(out), 0.175))
    back = lambda x: max(float(np.interp(x, *zip(*sorted((q[0], q[1]) for q in ins if q[1] < 0.22)))), Z0 + 0.19) + 0.02
    holes = []
    xs = [-0.555, -0.330, -0.115, 0.115, 0.335, 0.555]
    for a, b in zip(xs, xs[1:]):
        a, b = a + 0.021, b - 0.021
        n = 7
        top = 0.235
        far = [(b + (a - b) * k / n, back(b + (a - b) * k / n)) for k in range(n + 1)]
        far = [(x, min(z, top - 0.06)) for x, z in far]
        holes.append(fillet([(a, top), *far[::-1], (b, top)], 0.018, 3, True))
    p += [extrude(pl, 0.012, "plate_gold", "y", r=0.003, seg=2, holes=holes, at=(0, 0.832, 0), cut=0.6, dens=0.9)]
    for x in xs[1:-1]:
        p += [box(0.024, 0.040, 0.345 - back(x) - 0.06, "plate_gold", 0.008, 3, cut=0.6, at=(x, 0.856, (0.345 + back(x) - 0.06) / 2), dens=0.9)]
    p += [box(1.24, 0.030, 0.030, "plate_gold", 0.010, 3, cut=0.6, at=(0, 0.850, 0.262), dens=0.8)]
    p += spread(screw("steel", 0.008, 0.004), [T(x, 0.838, z) @ R("y", 40 * i) for i, (x, z) in enumerate([(-0.60, 0.43), (-0.2, 0.445), (0.2, 0.445), (0.60, 0.43), (0.60, 0.20), (-0.61, -0.1), (-0.61, -0.5), (0.36, -0.02), (0.12, -0.30)])])
    # Strings: wound bass crossing over plain steel; pins in rows; dampers on their wires.
    st = tube([(0, 0, 0), (0, 0, 1)], 1.0, "string", 4, caps=False, dens=0.02)
    bs = tube([(0, 0, 0), (0, 0, 1)], 1.0, "string_bass", 5, caps=False, dens=0.02)
    st.uv = [[(u * 0.4, v * 0.004) for u, v in q] for q in st.uv]
    bs.uv = [[(u * 0.4, v * 0.004) for u, v in q] for q in bs.uv]
    st.dens = bs.dens = 1.0

    def run(proto, a, b, r, first):
        a, b = np.array(a, float), np.array(b, float)
        d = b - a
        Ln = float(np.linalg.norm(d))
        m = T(*a) @ R("y", math.degrees(math.atan2(d[0], d[2]))) @ R("x", -math.degrees(math.asin(d[1] / Ln))) @ S(r, r, Ln)
        return proto.at(m) if first else proto.dup(m)
    far_t = lambda x: back(x) - 0.035
    tre = np.linspace(0.600, -0.300, 64)
    for i, x in enumerate(tre):
        xe = x - 0.02 - 0.10 * (i / 63)
        ze = max(far_t(min(0.60, xe)), Z0 + 0.15)
        p += [run(st, (x + e, 0.8615, 0.405), (xe + e, 0.8515, ze), 0.00055 + 0.0002 * i / 63, i == 0 and e == 0) for e in ((0, 0.0042) if i % 2 else (0,))]
    for i in range(20):
        t = i / 19
        a, b = (-0.595 + 0.245 * t, 0.8760, 0.405), (-0.330 + 0.34 * t, 0.8660, Z0 + 0.155 + 0.10 * t + (0.10 * max(0, t - 0.6) / 0.4))
        p.append(run(bs, a, b, 0.0024 - 0.0010 * t, i == 0))
    pin = [lathe([(0.0034, -0.004), (0.0034, 0.022), (0.0028, 0.024), (0, 0.024)], "string", 6, dens=0.8)]
    p += spread(pin, [T(-0.605 + 1.215 * (k + 0.5 * (j % 2)) / 74, 0.838, 0.418 + 0.013 * j) for j in range(3) for k in range(74)])
    dam = [box(0.0095, 0.018, 0.034, "key_black", 0.001, 1, dens=0.7), box(0.0085, 0.010, 0.038, "felt_white", 0.001, 1, at=(0, -0.014, 0), dens=0.7), tube([(0, 0.008, 0.012), (0, 0.022, 0.018)], 0.0011, "string", 5, dens=0.4)]
    p += spread(dam, [T(-0.590 + 0.0165 * k, 0.8840 - (0.004 if k > 16 else -0.004), 0.300) for k in range(67) if min(abs(-0.590 + 0.0165 * k - q) for q in xs[1:-1]) > 0.017])
    p += [box(1.20, 0.014, 0.014, "felt_red", 0.003, 1, cut=0.6, at=(0, 0.8500, 0.376), dens=0.6)]
    # Keys.
    kw = 0.0235
    x0 = -kw * 26
    wh = box(kw - 0.0011, 0.020, 0.150, "key_white", 0.0016, 2, dens=1.0)
    wm = [T(x0 + kw * (k + 0.5), 0.7280, 0.787) for k in range(52)]
    p += spread([wh], wm)
    side = fillet([(-0.047, 0.0), (0.047, 0.0), (0.0405, 0.0125), (-0.047, 0.0125)], [0, 0.001, 0.003, 0.001], 2, True)
    bl = extrude(side, 0.0100, "key_black", "x", r=0.0014, seg=2, dens=1.2)
    bm = []
    for k in range(51):  # A0 is the first white key; a black key follows every white but B and E
        if (k + 5) % 7 not in (2, 6):
            bm.append(T(x0 + kw * (k + 1), 0.7375, 0.762))
    p += spread([bl], bm)
    p += [box(kw * 52 + 0.004, 0.004, 0.008, "felt_red", 0.001, 1, cut=0.6, at=(0, 0.7385, 0.7125), dens=0.6)]
    p += spread([box((W - 2 * th - kw * 52) / 2 - 0.002, 0.046, 0.165, "mahog_z", 0.008, 3, dens=0.9)], [T(s * (kw * 26 + (W - 2 * th - kw * 52) / 4), 0.7385, 0.790) for s in (1, -1)])
    # Fallboard, stood open, with the name in gold; the shelf and desk behind it.
    fb = fillet([(0.708, 0.738), (0.716, 0.742), (0.690, 0.835), (0.668, 0.889), (0.656, 0.888), (0.676, 0.826)], 0.008, 3, True)
    p += [extrude(fb, W - 2 * th - 0.004, "mahog_x", "x", r=0.002, seg=1, cut=0.5, dens=1.0)]
    nm = decal("gp_name", -0.20, -0.030, 0.20, 0.030, dens=2.2)
    a = np.array([0, 0.742, 0.716]); b = np.array([0, 0.835, 0.690])
    lean = math.degrees(math.atan2(a[2] - b[2], b[1] - a[1]))
    p += [nm.at(T(0, 0.790, 0.7034) @ R("x", -lean))]
    p += [box(W - 2 * th - 0.004, 0.020, 0.200, "mahog_x", 0.004, 2, cut=0.5, at=(0, 0.900, 0.560), dens=0.9)]
    desk = [extrude(fillet([(-0.36, 0), (0.36, 0), (0.345, 0.175), (0.24, 0.215), (0.10, 0.205), (0, 0.235), (-0.10, 0.205), (-0.24, 0.215), (-0.345, 0.175)], [0.01, 0.01, 0.03, 0.05, 0.05, 0.05, 0.05, 0.05, 0.03], 5, True), 0.013, "mahog_x", "z", r=0.003, seg=2, cut=0.5, dens=1.0,
                    holes=[fillet([(s * 0.05, 0.050), (s * 0.27, 0.050), (s * 0.26, 0.150), (s * 0.05, 0.160)], 0.022, 4, True) for s in (-1, 1)]), box(0.72, 0.010, 0.034, "mahog_x", 0.003, 2, cut=0.5, at=(0, 0.004, 0.020))]
    p += place(desk, T(0, 0.914, 0.610), R("x", -20))
    # Legs, casters, lyre.
    leg = [extrude(rrect(0.125, 0.125, 0.012, 3), 0.055, "mahog_x", "y", r=0.006, seg=2, at=(0, 0.612, 0))]
    sec = [(0.050, 0.585), (0.055, 0.560), (0.053, 0.480), (0.034, 0.120), (0.040, 0.108), (0.040, 0.092), (0.026, 0.086)]
    leg += [lathe([(r, y) for r, y in sec[::-1]], "mahog_y", 8, dens=1.0).at(R("y", 22.5))]
    leg += [lathe([(0.036, 0.086), (0.041, 0.090), (0.041, 0.110), (0.037, 0.114)], "brass_turned", 28, dens=0.8), box(0.012, 0.050, 0.030, "brass", 0.003, 2, at=(0.021, 0.060, 0.014)), box(0.012, 0.050, 0.030, "brass", 0.003, 2, at=(-0.021, 0.060, 0.014)), box(0.054, 0.012, 0.034, "brass", 0.004, 2, at=(0, 0.083, 0.010))]
    whl = lathe(fillet([(0.0, -0.014), (0.026, -0.014), (0.0300, -0.010), (0.0300, 0.010), (0.026, 0.014), (0, 0.014)], 0.003, 3), "brass_turned", 32)
    leg += [whl.at(T(0, 0.030, 0.018) @ R("z", 90)), tube([(-0.029, 0.030, 0.018), (0.029, 0.030, 0.018)], 0.0060, "steel", 10)]
    feet = [(-0.62, 0.68), (0.62, 0.68), (-0.33, -0.66)]
    p += spread(leg, [T(x, 0, z) @ R("y", a) for (x, z), a in zip(feet, (12, -9, 150))])
    ly = [tube([(s * 0.050, 0.640, 0), (s * 0.075, 0.520, 0), (s * 0.052, 0.340, 0), (s * 0.085, 0.235, 0)], 0.0145, "mahog_y", 12, smooth=0.09) for s in (-1, 1)]
    ly += [box(0.255, 0.070, 0.105, "mahog_x", 0.012, 3, at=(0, 0.200, 0)), box(0.16, 0.026, 0.060, "mahog_x", 0.006, 2, at=(0, 0.632, 0))] + spread([tube([(0, 0.235, -0.012), (0, 0.640, -0.012)], 0.0036, "brass", 8)], [T(0.022 * k, 0, 0) for k in (-1, 0, 1)])
    ped = extrude(fillet([(-0.013, -0.05), (0.013, -0.05), (0.015, 0.075), (0.021, 0.115), (0.0, 0.135), (-0.021, 0.115), (-0.015, 0.075)], [0, 0, 0.02, 0.012, 0.02, 0.012, 0.02], 4, True), 0.0085, "brass", "y", r=0.003, seg=3)
    ly += spread([ped], [T(0.070 * k, 0.184, 0.035) @ R("x", 5) for k in (-1, 0, 1)])
    ly += spread([tube([(0, 0.255, -0.05), (0, 0.560, -0.330), (0, 0.655, -0.350)], 0.0065, "brass", 8, smooth=0.05)], [T(s * 0.06, 0, 0) for s in (-1, 1)])
    p += place(ly, T(0, 0, 0.545))
    meta("grand_piano", pianist="sits at +z facing -z; bass and the lid's hinges at -x", size=[W, L, 1.02], mass_kg=280, centre_of_mass=[0.0, 0.74, 0.02], wheels=[[x, 0.0, z] for x, z in feet], wheel_radius=0.030,
         about="slides on three brass casters: use three contact points with little rolling friction (about 0.02) until a wheel is chocked; tips only if one caster drops or hits a step", keyboard_y=0.738)

    # Lid, modelled shut in place of the case, but with its own origin on the hinge line.
    big = [(x + (0.010 if x > 0 else -0.004 if x < -X1 + 0.01 else 0.0), z - 0.010 * (z < -0.5)) for x, z in case_line(0.405)]
    hinge = (-X1 + 0.004, LID_Y + 0.004, 0.0)
    main_ = [extrude(ccw(big), 0.020, "mahog_z", "y", r=0.006, seg=3, cut=0.6, at=(0, LID_Y + 0.010, 0), dens=0.85)]
    flap = [extrude(rrect(W + 0.006, 0.290, 0.010, 3), 0.018, "mahog_x", "y", r=0.006, seg=3, cut=0.6, dens=0.85)]
    main_ += place(flap, T(0.003, LID_Y + 0.0305, 0.255))  # the front flap folded back on the lid
    main_ += spread([tube([(-0.05, 0, 0), (0.05, 0, 0)], 0.0055, "brass", 10)], [T(x, LID_Y + 0.0215, 0.403) for x in (-0.60, -0.2, 0.2, 0.60)])
    main_ += spread([tube([(0, 0, -0.05), (0, 0, 0.05)], 0.0060, "brass", 10), box(0.040, 0.003, 0.094, "brass", 0.001, 1, at=(0.022, -0.0045, 0))], [T(hinge[0], hinge[1] + 0.001, z) for z in (0.22, -0.18, -0.52)])
    main_ += [box(0.036, 0.008, 0.050, "mahog_z", 0.003, 2, at=(X1 - 0.19, LID_Y - 0.006, 0.02))]
    back_ = T(-hinge[0], -hinge[1], -hinge[2])
    meta("grand_piano.lid", origin="on the hinge line", sits_at=[round(q, 4) for q in hinge], turns_about="z", open_degrees=38, about="positive turns about z open it toward the audience at +x; let it bang in the storm")
    ang = rad(38)
    sock = np.array([X1 - 0.19 - hinge[0], -0.010])
    tip = np.array([hinge[0] + sock[0] * math.cos(ang) - sock[1] * math.sin(ang), hinge[1] + sock[0] * math.sin(ang) + sock[1] * math.cos(ang)])
    foot = np.array([X1 - 0.075, Y1 - 0.045])
    stick = [tube([(0, 0, 0), (tip[0] - foot[0], tip[1] - foot[1], 0)], 0.0088, "mahog_y", 12, scale=lambda t: 1.0 - 0.25 * t), lathe([(0, -0.012), (0.012, -0.012), (0.012, 0.018), (0.009, 0.022)], "brass", 16, dens=0.8)]
    meta("grand_piano.prop", origin="its pivot on the rim", sits_at=[round(float(foot[0]), 4), round(float(foot[1]), 4), 0.02], about="lid stick, drawn standing for the open lid; hide it or lay it down when the lid is shut")
    # Bench: buttoned leather on tapered legs.
    o = rrect(0.76, 0.35, 0.018, 4)
    bn = [pad(rrect(0.76, 0.35, 0.050, 6), 0.066, "leather_black", 0.010, 0.010, 10, y0=0.430), extrude(o, 0.060, "mahog_x", "y", r=0.005, seg=2, at=(0, 0.402, 0), cut=0.4)] + spread([lathe([(0.017, 0.0), (0.027, 0.380)], "mahog_y", 8).at(R("y", 22.5)), lathe([(0.0, 0.0), (0.018, 0.0), (0.019, 0.022), (0.0175, 0.024)], "brass", 16, dens=0.7)], [T(sx * 0.335, 0, sz * 0.135) for sx in (-1, 1) for sz in (-1, 1)])
    bn += spread([lathe([(0.009, 0.0), (0.008, 0.003), (0, 0.005)], "leather_black", 12)], [T(-0.24 + 0.16 * k, 0.5045, z) for k in range(4) for z in (-0.06, 0.06)])
    bn += spread([lathe([(0.0, -0.030), (0.022, -0.030), (0.026, -0.026), (0.026, -0.008), (0.012, -0.004), (0.010, 0.010)], "bakelite", 24)], [T(s * 0.385, 0.402, 0) @ R("z", 90 * s) for s in (-1, 1)])
    meta("piano_bench", seat_y=0.505, stands_at=[0, 0, 1.12])
    return {"grand_piano": p, "grand_piano.lid": place(main_, back_), "grand_piano.prop": stick, "piano_bench": bn}
