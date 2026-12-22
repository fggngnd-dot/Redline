"""The eight-seat bar "Umineko" (Black-tailed Gull): counter, stools, the wall of bottles,
its little street sign, a pink pay telephone and what stands on the bar.

A Tokyo back-street bar of the early sixties: one thick plank, a padded vinyl elbow roll,
mosaic tile below, regulars' own bottles on lit shelves. Every name and label is invented.
"""
import math

import numpy as np

import fk_bar  # noqa: F401  (its ice)
from fk_art import Art
from fk_geo import PI, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, lathe, pad, place, rad, ring_of, rrect, screw, sphere, spread, sweep, tube
from fk_joinery import pad_profile
from fk_kit import meta, propset
from fk_machines import Z, gull
from fk_surface import SURF, metal, smudge
from tn_common import around_y, decal, jtext, lit_sheet, printed, round_decal, tile, vtext

LEN, SEATS, PITCH = 4.72, 8, 0.56
SURF["bar_mosaic"] = lambda n: tile(n, 0.0250, "#1f5b62", "#a9a292", 0.0022, 0.16, alt="#c9b27a", share=0.16)
SURF["glass_brown"] = lambda n: dict(c=n.mix("#4a2208", "#1c0a03", n.ss(n.noise(n.P, 14, 3), 0.35, 0.7)), r=smudge(n, 0.03, 0.09))
SURF["glass_green"] = lambda n: dict(c=n.mix("#17482f", "#071a11", n.ss(n.noise(n.P, 14, 3), 0.35, 0.7)), r=smudge(n, 0.03, 0.09))
SURF["glass_amber"] = lambda n: dict(c=n.mix("#a8560f", "#5e2605", n.ss(n.noise(n.P, 14, 3), 0.35, 0.7)), r=smudge(n, 0.03, 0.09))
SURF["glass_clear"] = lambda n: dict(c=n.mix("#b9c9c6", "#8fa5a4", n.ss(n.noise(n.P, 14, 3), 0.35, 0.7)), r=smudge(n, 0.03, 0.09))
SURF["foil_red"] = lambda n: metal(n, "#b3262a", (0.25, 0.4))


def art_bar(cache):
    a = Art("tb_labels", -0.05, -0.05, 0.95, 0.05, 8192)
    say = [("OLD PIER", "WHISKY", "#e9dcb8", "#6b1016"), ("MOGURA", "BLACK LABEL", "#17120f", "#d8b061"), ("KISARAGI", "PLUM WINE", "#f2e9d6", "#7b2448"), ("SEVEN FOGS", "GIN", "#e6efe9", "#0f4a3a"),
           ("CAPTAIN HALE", "RUM", "#14314f", "#f0e6cc"), ("TSUKINAMI", "BRANDY", "#c9a24e", "#2a1208"), ("LANTERN", "BEER", "#f4ead0", "#b5161d"), ("UMINEKO", "HOUSE BLEND", "#0f5a60", "#f0e6cc")]
    for i, (nm, kind, bg, ink) in enumerate(say):
        x = 0.1 * i
        a.rect(x - 0.036, -0.030, x + 0.036, 0.030, bg, 0.003)
        a.frame(x - 0.0335, -0.0275, x + 0.0335, 0.0275, 0.0008, ink, 0.002)
        a.text(nm, x, 0.0165, 0.0090, ink, "deco" if i % 2 else "fat", fit=0.058)
        a.text(kind, x, -0.0205, 0.0052, ink, "sans", spacing=1.15, fit=0.055)
        if i == 7:
            gull(a, x, -0.002, 0.024)
        elif i % 3 == 0:
            a.star(x, -0.002, 0.0095, ink, 5)
        elif i % 3 == 1:
            a.disc(x, -0.002, 0.0095, ink)
            a.disc(x + 0.0032, 0.0002, 0.0080, bg)
        else:
            for k in range(3):
                a.wave(x - 0.020, x + 0.020, -0.007 + 0.005 * k, 0.0014, 0.011, 0.0014, ink)
    a.rect(0.76, -0.046, 0.84, 0.046, "#efe6cf")  # keep-bottle tags, one name each
    for k, nm in enumerate(("田中", "佐藤", "小川", "森", "高橋", "石井")):
        x, y = 0.780 + 0.040 * (k % 2), 0.030 - 0.030 * (k // 2)
        a.rect(x - 0.016, y - 0.0125, x + 0.016, y + 0.0125, "#f6efdc")
        a.frame(x - 0.0145, y - 0.0110, x + 0.0145, y + 0.0110, 0.0006, "#8f1f18")
        jtext(a, nm, x, y, 0.0125, "#17120f", "brush", 1.02)
    a.render(cache)
    b = Art("tb_sign", -0.22, -0.40, 0.22, 0.40, 3072)
    b.rect(-0.22, -0.40, 0.22, 0.40, "#0d3b52")
    for k in range(9):
        b.disc(0.0, 0.215, 0.165 - 0.013 * k, ("#114a63", "#165a72", "#1c6b80", "#26808f", "#3a969b", "#5aaca4", "#83c1ab", "#b1d4b4", "#f2e6b8")[k], n=72)
    gull(b, 0, 0.222, 0.155)
    b.text("BAR", 0, 0.075, 0.050, "#ffd98a", "deco", spacing=1.25)
    vtext(b, "海猫", 0, 0.028, 0.150, "#fff3d0", "brush", 1.05)
    for k in range(3):
        b.wave(-0.19, 0.19, -0.335 - 0.017 * k, 0.0055, 0.076, 0.0055, ("#f2e6b8", "#6cc3b8", "#2f8f99")[k], phase=0.2 * k)
    b.render(cache)
    c = Art("tb_match", -0.03, -0.02, 0.03, 0.02, 1024)
    c.rect(-0.03, -0.02, 0.03, 0.02, "#0d3b52")
    c.text("BAR", -0.018, 0.0095, 0.0048, "#ffd98a", "deco")
    jtext(c, "海猫", -0.012, -0.004, 0.0125, "#fff3d0", "brush")
    gull(c, 0.016, 0.001, 0.017)
    c.render(cache)
    d = Art("tb_dial", -0.045, -0.045, 0.045, 0.045, 1536)
    d.disc(0, 0, 0.045, "#e9e4d6", n=96)
    d.ring(0, 0, 0.0435, 0.0012, "#17120f")
    for k in range(10):
        q = rad(62 + 27.5 * k)
        d.disc(0.0315 * math.cos(q), 0.0315 * math.sin(q), 0.0062, "#fbf8ef", n=32)
        d.text(str((k + 1) % 10), 0.0315 * math.cos(q), 0.0315 * math.sin(q), 0.0062, "#17120f", "sans")
    d.disc(0, 0, 0.0185, "#fbf8ef", n=48)
    d.text("110", 0, 0.006, 0.0050, "#a3201a", "sans")
    d.text("119", 0, -0.005, 0.0050, "#a3201a", "sans")
    d.render(cache)


printed("tb_labels", (0.35, 0.55), grime=0.35)
printed("tb_match", (0.3, 0.5))
printed("tb_dial", (0.08, 0.2))
lit_sheet("tb_sign")


@propset("tb_counter")
def _(cache):
    D, H = 0.54, 1.02
    f = D / 2
    p = [box(LEN, 0.062, D - 0.075, "keyaki_x", 0.006, 3, cut=0.5, at=(0, H - 0.031, -0.0375), dens=1.25)]
    roll = pad_profile(0.084, 0.058, 0)
    p += [sweep([(-LEN / 2 + 0.004, H - 0.046, f - 0.042), (LEN / 2 - 0.004, H - 0.046, f - 0.042)], roll, "vinyl_red", step=0.1), box(LEN, 0.022, 0.088, "keyaki_x", 0.004, 2, cut=0.5, at=(0, H - 0.057, f - 0.042), dens=0.8)]
    p += spread([lathe([(0.0055, -0.0003), (0.0052, 0.0011), (0.0034, 0.0027), (0, 0.0033)], "brass", 10)], [T(-LEN / 2 + 0.04 + 0.04 * k, H - 0.042, f + 0.0005) @ Z for k in range(int((LEN - 0.04) / 0.04))])
    p += [box(LEN - 0.06, 0.830, 0.040, "bar_mosaic", 0.003, 1, cut=0.5, at=(0, 0.550, f - 0.200), dens=1.0), box(LEN - 0.06, 0.135, 0.046, "terrazzo", 0.004, 2, cut=0.5, at=(0, 0.0675, f - 0.200), dens=0.7),
          box(LEN - 0.06, 0.016, 0.050, "brass", 0.003, 1, cut=0.5, at=(0, 0.142, f - 0.199), dens=0.7)]
    p += spread([box(0.050, 0.842, 0.130, "keyaki_y", 0.005, 2, cut=0.45)], [T(-LEN / 2 + 0.055 + (LEN - 0.11) * k / 4, 0.550, f - 0.150) for k in range(5)])
    p += [box(LEN - 0.06, 0.055, 0.030, "keyaki_x", 0.004, 2, cut=0.5, at=(0, 0.940, f - 0.170), dens=0.8)]
    rail = [(-LEN / 2 + 0.10, 0.205, f - 0.040), (LEN / 2 - 0.10, 0.205, f - 0.040)]
    p += [tube(rail, 0.0190, "brass", 16, step=0.3)] + spread([sphere(0.0240, "brass_turned", 20, 10)], [T(*q) for q in rail])
    p += spread([tube([(0, 0.205, f - 0.040), (0, 0.172, f - 0.090), (0, 0.166, f - 0.180)], 0.0105, "brass", 10, smooth=0.02), lathe([(0.026, 0), (0.026, 0.004), (0.012, 0.010), (0, 0.011)], "brass", 20).at(T(0, 0.166, f - 0.181) @ Z)], [T(-1.74 + 1.16 * k, 0, 0) for k in range(4)])
    # Hooks for bags and hats; the barman's side: shelf, sink, ice box.
    hook = [tube([(0, 0.0, 0.0), (0, -0.030, 0.012), (0, -0.044, 0.030), (0, -0.030, 0.044)], 0.0034, "brass", 8, smooth=0.012), lathe([(0.011, 0), (0.010, 0.003), (0, 0.004)], "brass", 14).at(Z)]
    p += spread(hook, [T((k - 3.5) * PITCH, 0.940, f - 0.154) for k in range(8)])
    zb = -D / 2
    p += [box(LEN - 0.10, 0.022, 0.240, "keyaki_x", 0.003, 1, cut=0.5, at=(0, 0.700, zb + 0.150), dens=0.7), box(LEN - 0.10, 0.022, 0.260, "keyaki_x", 0.003, 1, cut=0.5, at=(0, 0.140, zb + 0.150), dens=0.6)]
    p += spread([box(0.024, 0.900, 0.250, "keyaki_y", 0.003, 1, cut=0.45, dens=0.7)], [T(x, 0.500, zb + 0.150) for x in (-LEN / 2 + 0.07, -0.80, 0.80, LEN / 2 - 0.07)])
    p += [box(0.70, 0.460, 0.250, "enamel_white", 0.012, 3, at=(0, 0.390, zb + 0.140), dens=0.8), box(0.300, 0.030, 0.022, "chrome", 0.006, 3, at=(0, 0.540, zb + 0.006))]
    meta("tb_counter", top_y=H, seats=SEATS, seat_x=[round((k - 3.5) * PITCH, 3) for k in range(SEATS)], stools_z=0.50, drinkers="+z", barman="-z")
    # Stool: enamelled column on a cast foot, vinyl drum seat with a chrome band.
    st = [lathe(fillet([(0.0, 0.0), (0.190, 0.0), (0.190, 0.008), (0.170, 0.020), (0.070, 0.038), (0.040, 0.060), (0.034, 0.090), (0.034, 0.110)], 0.006, 3), "cast_iron", 44), lathe([(0.0300, 0.10), (0.0300, 0.660)], "chrome", 28),
          lathe(fillet([(0.030, 0.640), (0.050, 0.645), (0.056, 0.660), (0.130, 0.678), (0.150, 0.684), (0.150, 0.690)], 0.004, 2), "enamel_black", 36),
          lathe([(0.0, 0.689), (0.158, 0.689), (0.163, 0.692), (0.163, 0.703), (0.1605, 0.705), (0.163, 0.707), (0.163, 0.719), (0.158, 0.722)], "chrome_turned", 52)]
    st += [pad(circle(0.158, 52), 0.052, "vinyl_red", 0.010, 0.008, 8, y0=0.7205), lathe([(0.0125, 0.7800), (0.0115, 0.7832), (0.006, 0.7850), (0, 0.7854)], "vinyl_red", 16),
           tube([(0.158 * math.cos(q), 0.7615, 0.158 * math.sin(q)) for q in np.linspace(0, 2 * PI, 53)[:-1]], 0.0034, "vinyl_red", 8, closed=True)]
    st += [tube([(0.152 * math.cos(q), 0.240, 0.152 * math.sin(q)) for q in np.linspace(0, 2 * PI, 45)[:-1]], 0.0090, "chrome", 10, closed=True)] + ring_of([tube([(0.028, 0.240, 0), (0.150, 0.240, 0)], 0.0065, "chrome", 8)], 3)
    meta("tb_stool", seat_y=0.785)
    return {"tb_counter": p, "tb_stool": st}


def bottle(kind):
    """(profile, body radius for the label, label height, cap height)"""
    k = {"whisky": [(0, 0.006), (0.024, 0.003), (0.0375, 0), (0.0395, 0.005), (0.0395, 0.150), (0.0385, 0.172), (0.0260, 0.196), (0.0150, 0.210), (0.0135, 0.262)],
         "round": [(0, 0.006), (0.030, 0.003), (0.0460, 0), (0.0490, 0.006), (0.0490, 0.112), (0.0470, 0.138), (0.0300, 0.166), (0.0160, 0.182), (0.0140, 0.232)],
         "tall": [(0, 0.012), (0.020, 0.004), (0.0345, 0), (0.0370, 0.005), (0.0370, 0.190), (0.0350, 0.212), (0.0220, 0.240), (0.0140, 0.262), (0.0130, 0.306)],
         "beer": [(0, 0.008), (0.020, 0.003), (0.0355, 0), (0.0375, 0.005), (0.0375, 0.165), (0.0350, 0.195), (0.0220, 0.232), (0.0140, 0.262), (0.0130, 0.282)]}[kind]
    return fillet(k, [0] + [0.012] * (len(k) - 2) + [0], 2), max(q[0] for q in k), {"whisky": 0.082, "round": 0.064, "tall": 0.100, "beer": 0.088}[kind], k[-1][1]


@propset("tb_backbar")
def _(cache):
    art_bar(cache)
    W, H, D = 3.40, 2.16, 0.36
    zb = -D / 2
    p = [box(W, 0.80, D, "keyaki_x", 0.006, 2, cut=0.5, at=(0, 0.40, 0), dens=0.55), box(W + 0.05, 0.034, D + 0.04, "keyaki_x", 0.005, 2, cut=0.5, at=(0, 0.817, 0.01), dens=1.0), box(W, 0.075, D + 0.02, "keyaki_x", 0.006, 3, cut=0.5, at=(0, H - 0.0375, 0.005), dens=0.8)]
    door = [box(0.545, 0.62, 0.018, "keyaki_y", 0.003, 1, cut=0.35, dens=0.7), extrude(rrect(0.43, 0.50, 0.004, 1), 0.006, "bar_mosaic", "z", at=(0, 0, 0.0095), dens=0.8), tube([(x, y, 0.0125) for x, y in rrect(0.436, 0.506, 0.006, 2)], 0.0045, "brass", 6, closed=True, dens=0.6), sphere(0.011, "brass_turned", 14, 8).at(T(0.246, 0.05, 0.020))]
    p += spread(door, [T(-1.4125 + 0.565 * k, 0.420, D / 2 + 0.008) for k in range(6)])
    p += spread([box(0.040, H - 0.90, D - 0.06, "keyaki_y", 0.004, 2, cut=0.45, dens=0.8)], [T(x, (H + 0.76) / 2, -0.02) for x in (-W / 2 + 0.02, -W / 6, W / 6, W / 2 - 0.02)])
    p += [box(W - 0.04, H - 0.90, 0.010, "mirror", 0.001, 1, cut=0.6, at=(0, (H + 0.76) / 2, zb + 0.030), dens=0.5)]
    bay = W / 3 - 0.045
    ys = (1.205, 1.560)
    p += spread([box(bay, 0.012, 0.215, "keyaki_x", 0.002, 1, cut=0.5, dens=0.9), box(bay, 0.020, 0.008, "brass", 0.002, 1, cut=0.5, at=(0, 0.004, 0.111), dens=0.6)], [T((i - 1) * (W / 3), y, -0.035) for i in range(3) for y in ys])
    # Bottles: four shapes in four glasses, eight labels; regulars' own wear a name tag.
    rng = np.random.default_rng(64)
    kinds = [("whisky", "glass_amber", 0), ("whisky", "glass_brown", 1), ("round", "glass_brown", 2), ("tall", "glass_clear", 3), ("round", "glass_amber", 4), ("tall", "glass_brown", 5), ("beer", "glass_brown", 6), ("whisky", "glass_green", 7)]
    made = []
    for kind, mat, lab in kinds:
        prof, r, ly, top = bottle(kind)
        b = [lathe(prof, mat, 18, dens=1.1), lathe(fillet([(0.0142, top - 0.030), (0.0160, top - 0.028), (0.0160, top + 0.004), (0, top + 0.006)], 0.0015, 2), ("foil_red", "bakelite", "brass_turned")[lab % 3], 12, dens=0.9)]
        lw = min(0.068, r * 1.7)
        b += [decal("tb_labels", 0.1 * lab - 0.036, -0.030, 0.1 * lab + 0.036, 0.030, w=lw, h=lw * 0.84, dens=3.6, nu=8, fn=around_y(r + 0.0005)).at(T(0, ly, 0))]
        made.append((flat(b), r))
    tags = [decal("tb_labels", 0.780 + 0.040 * (k % 2) - 0.016, 0.030 - 0.030 * (k // 2) - 0.0125, 0.780 + 0.040 * (k % 2) + 0.016, 0.030 - 0.030 * (k // 2) + 0.0125, dens=4.5) for k in range(6)]
    used, tag_n = set(), 0
    for i in range(3):
        for row, y in enumerate((0.834, ys[0] + 0.006, ys[1] + 0.006)):
            for z, back in ((-0.085, 1), (0.010, 0)):
                x = (i - 1) * (W / 3) - bay / 2 + 0.055 + 0.04 * back
                while x < (i - 1) * (W / 3) + bay / 2 - 0.055:
                    k = int(rng.integers(0, 8)) if row != 1 else 7 if back == 0 else int(rng.integers(0, 6))
                    b, r = made[k]
                    if x + r > (i - 1) * (W / 3) + bay / 2 - 0.004:
                        break
                    if row == 0 and back == 0 and abs(x) < 0.30:  # room for the glasses
                        x += 0.1
                        continue
                    m = T(x, y, z + rng.uniform(-0.008, 0.008)) @ R("y", rng.normal(0, 9))
                    p += [q.dup(m) if k in used else q.at(m) for q in b]
                    used.add(k)
                    if row == 1 and back == 0:
                        g = tags[tag_n % 6]
                        gm = m @ T(0, 0.200, 0.034) @ R("x", -28) @ R("z", rng.normal(0, 7))
                        p += [g.at(gm) if tag_n < 6 else g.dup(gm), g.dup(gm @ R("y", 180))]
                        tag_n += 1
                    x += 2 * r + 0.012 + abs(rng.normal(0, 0.010)) + r * 0.2
    glass = [lathe([(0, 0.0), (0.0290, 0.0), (0.0330, 0.004), (0.0365, 0.088), (0.0355, 0.088), (0.0315, 0.010), (0, 0.009)], "glass_clear", 28, dens=0.8)]
    p += spread(glass, [T(-0.20 + 0.082 * a, 0.834, 0.015 + 0.080 * b) for a in range(6) for b in range(2)])
    glow = spread([box(bay - 0.02, 0.010, 0.020, "bulb", 0.003, 1, cut=0.5, dens=0.4)], [T((i - 1) * (W / 3), y - 0.013, zb + 0.060) for i in range(3) for y in (*ys, H - 0.072)])
    meta("tb_backbar", stands="against a wall at its -z side", top_y=0.834)
    meta("tb_backbar.glow", about="shelf lights behind the bottles: draw glowing", lights=[[round((i - 1) * (W / 3), 3), y - 0.013, zb + 0.060] for i in range(3) for y in (*ys, H - 0.072)])
    return {"tb_backbar": p, "tb_backbar.glow": glow}


@propset("tb_things")
def _(cache):
    art_bar(cache)
    # Street sign: a lit box on a bracket. Origin at the wall plate; it hangs out along +x.
    w, h, d = 0.46, 0.84, 0.16
    o = rrect(w, h, 0.03, 5)
    sg = [extrude(o, d, "enamel_black", "z", r=0.006, seg=2, holes=[rrect(w - 0.036, h - 0.036, 0.02, 5)], cut=0.45), box(0.030, 0.340, 0.090, "cast_iron", 0.004, 2, at=(-0.30, 0.10, 0))]
    sg += [tube([(-0.30, y, 0), (-0.20, y, 0)], 0.012, "cast_iron", 10) for y in (0.20, 0.0)] + spread(screw("steel", 0.006, 0.0024), [T(-0.285, 0.10 + s * 0.140, z) @ R("z", -90) for s in (-1, 1) for z in (-0.03, 0.03)])
    sg += [tube([(x, y, s * (d / 2 + 0.001)) for x, y in rrect(w - 0.030, h - 0.030, 0.021, 5)], 0.0045, "chrome", 8, closed=True) for s in (-1, 1)]
    fr = decal("tb_sign", -0.22, -0.40, 0.22, 0.40, w=w - 0.034, h=h - 0.034, dens=1.6).at(T(0, 0, d / 2 - 0.008))
    bk = fr.dup(R("y", 180))
    m = T(0.315, -0.10, 0)
    sg, sg_glow = place(sg, m), [fr.at(m), bk.at(m)]
    meta("tb_sign", origin="its wall plate; it hangs out along +x, readable from both sides", mount_y=2.6)
    meta("tb_sign.glow", about="lit panels: draw glowing")
    # The pink pay telephone of 1959 on: rotary dial, coin slot, no maker's name.
    side = fillet([(-0.115, 0.0), (0.115, 0.0), (0.118, 0.040), (0.052, 0.165), (0.030, 0.190), (-0.070, 0.190), (-0.112, 0.160)], [0.012, 0.012, 0.03, 0.03, 0.02, 0.02, 0.03], 5, True)
    ph = [extrude(side, 0.215, "paint_pink", "x", r=0.012, seg=4, at=(0, 0.008, 0), dens=1.4)]
    lean = math.degrees(math.atan2(0.125, 0.066))
    face = T(0, 0.110, 0.0875) @ R("x", -(90 - lean))
    ph += [q.at(face) for q in (round_decal("tb_dial", 0.0445, dens=2.2).at(T(0, 0, 0.0052)), lathe([(0.066, 0), (0.066, 0.004), (0.0635, 0.005), (0, 0.005)], "paint_pink", 48).at(Z))]
    wheel = extrude(circle(0.0430, 60), 0.0022, "chrome", "z", r=0.0006, seg=1, holes=[circle(0.0068, 20, 0.0315 * math.cos(rad(62 + 27.5 * k)), 0.0315 * math.sin(rad(62 + 27.5 * k))) for k in range(10)] + [circle(0.0175, 32)], at=(0, 0, 0.0085), dens=1.4)
    ph += [wheel.at(face), tube([(0.036, -0.018, 0.009), (0.036, -0.026, 0.013), (0.030, -0.032, 0.010)], 0.0016, "chrome", 8, smooth=0.004).at(face)]
    ph += [box(0.010, 0.026, 0.060, "chrome", 0.003, 2, at=(s * 0.062, 0.205, -0.020)) for s in (-1, 1)]
    ph += [tube([(-0.095, 0.226, -0.020), (0.095, 0.226, -0.020)], 0.0125, "bakelite", 16, scale=lambda t: 1.0 + 0.10 * math.sin(PI * t))] + spread([lathe(fillet([(0.0, -0.020), (0.026, -0.020), (0.030, -0.014), (0.022, 0.010), (0.012, 0.020), (0, 0.022)], 0.004, 3), "bakelite", 28)], [T(s * 0.094, 0.216, -0.020) for s in (-1, 1)])
    ph += [box(0.040, 0.005, 0.016, "chrome", 0.002, 2, at=(0.055, 0.200, 0.012)), box(0.026, 0.0008, 0.0028, "slotblack", 0.0003, 1, at=(0.055, 0.2028, 0.012)), box(0.060, 0.034, 0.006, "chrome", 0.002, 2, at=(0.055, 0.036, 0.1235)), box(0.042, 0.020, 0.0008, "slotblack", 0.0003, 1, at=(0.055, 0.035, 0.1270))]
    cord = [(-0.112 - 0.010 * math.cos(q), 0.040 + 0.150 * t + 0.010 * math.sin(q), -0.020 - 0.055 * math.sin(PI * t)) for t, q in ((k / 220, k * 0.55) for k in range(221))]
    ph += [tube(cord, 0.0021, "bakelite", 6, dens=0.6)] + spread([lathe([(0, 0), (0.012, 0), (0.011, 0.008), (0, 0.009)][::1], "rubber_black", 14)], [T(sx * 0.085, 0, sz * 0.090) for sx in (-1, 1) for sz in (-1, 1)])
    meta("tb_phone", origin="under its middle, on a shelf or counter", about="pink pay telephone: ten-yen coins, dial turns about its middle")
    # On the bar: heavy glass ashtray, house matches, ice pail, soda siphon.
    ash = [lathe(fillet([(0, 0.002), (0.052, 0.0), (0.060, 0.006), (0.062, 0.030), (0.056, 0.033), (0.046, 0.028), (0.040, 0.012), (0, 0.010)], 0.003, 3), "glass_amber", 40)]
    mt = [box(0.0560, 0.0140, 0.0360, "paper", 0.0008, 1), decal("tb_match", -0.028, -0.018, 0.028, 0.018, dens=3.0).at(T(0, 0.0072, 0) @ R("x", -90)), box(0.0562, 0.0110, 0.0004, "charstrip", 0.0001, 1, at=(0, 0, 0.0181), dens=0.6), box(0.0562, 0.0110, 0.0004, "charstrip", 0.0001, 1, at=(0, 0, -0.0181), dens=0.6)]
    mt = place(mt, T(0, 0.0070, 0))
    pail = [lathe(fillet([(0, 0.004), (0.062, 0.004), (0.066, 0.0), (0.070, 0.004), (0.080, 0.130), (0.085, 0.134), (0.083, 0.139), (0.078, 0.136), (0.066, 0.012), (0, 0.010)], 0.002, 2), "alu", 44)] + [lathe([(0.0745, 0.056), (0.0772, 0.058), (0.0772, 0.066), (0.0752, 0.068)], "alu", 44, dens=0.8)]
    pail += [tube([(0.084, 0.126, 0), (0.092, 0.180, 0), (0.0, 0.232, 0), (-0.092, 0.180, 0), (-0.084, 0.126, 0)], 0.0034, "chrome", 8, smooth=0.05)]
    ice = box(0.026, 0.026, 0.026, "ice", 0.003, 2)
    rng = np.random.default_rng(12)
    pail += [(ice.at if k == 0 else ice.dup)(T((0.0, 0.040, -0.036, 0.012, -0.014, 0.034, -0.040)[k], (0.100, 0.096, 0.098, 0.097, 0.099, 0.112, 0.114)[k], (0.0, 0.018, 0.022, 0.048, -0.046, -0.030, -0.018)[k]) @ R("y", rng.uniform(0, 90)) @ R("x", rng.uniform(-25, 25))) for k in range(7)]
    si = [lathe(fillet([(0, 0.004), (0.046, 0.0), (0.050, 0.006), (0.050, 0.175), (0.044, 0.205), (0.024, 0.232), (0.020, 0.250)], 0.012, 4), "glass_clear", 40), lathe(fillet([(0.021, 0.236), (0.026, 0.238), (0.026, 0.262), (0.019, 0.272), (0.019, 0.300), (0.012, 0.308), (0, 0.309)], 0.003, 3), "chrome_turned", 28),
          tube([(0, 0.288, 0.012), (0, 0.292, 0.050), (0, 0.262, 0.066)], 0.0060, "chrome", 12, smooth=0.018), tube([(0, 0.306, -0.004), (0, 0.312, -0.032), (0, 0.262, -0.060)], 0.0048, "chrome", 10, smooth=0.018)]
    for y in range(9):
        si += [tube([(0.0508 * math.cos(q), 0.030 + 0.018 * y, 0.0508 * math.sin(q)) for q in np.linspace(0, 2 * PI, 41)[:-1]], 0.0011, "chrome", 6, closed=True, dens=0.6)]
    si += ring_of([tube([(0.0508, 0.012, 0), (0.0508, 0.180, 0), (0.044, 0.206, 0)], 0.0011, "chrome", 6, dens=0.6)], 14)
    return {"tb_sign": sg, "tb_sign.glow": sg_glow, "tb_phone": ph, "tb_ashtray": ash, "tb_matches": mt, "tb_ice_pail": pail, "tb_siphon": si}


SURF["charstrip"] = lambda n: dict(c="#3a2018", r=0.95, h=n.noise(n.P, 2500, 2) * 0.0001)
