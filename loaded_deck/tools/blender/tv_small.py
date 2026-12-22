"""The two smallest things that move people: a 200 cc scooter and the ship's launch.

No dimensions were found for either in a source we trust, so both are our own estimates:
the scooter from its engine class and 10-inch wheels, the launch as a 13.5 m wooden harbour
passenger boat. The launch's origin is on the waterline amidships, not on the ground.
"""
import math

import numpy as np

import tv_print as pr
from tv_geo import Part, R, S, T, dups, grid, lathe, place, rad, ring_of, sphere, spread, sweep, tube
from tv_kit import vehicle
from tv_parts import (AX, BACK, FRONT, LEFT, Flat, Veh, bench, camber_roof, card, crate, dial, fr, headlamp, loft, pipe, plate, round_lamp, tyre, wall)
from tv_shell import Open, box, bump, curve, half_round, rail, rounded, skin, step
from tv_surface import SURF, decal, paintwork, sheet_glow, use


def warp(p, fn):
    """Bends a part: fn(vertices) -> vertices."""
    if isinstance(p, list):
        return [warp(q, fn) for q in p]
    q = p.copy()
    q.v = fn(np.array(q.v, float))
    return q


@vehicle("scooter", variants=("b",))
def scooter(cache):
    V = Veh("scooter")
    pr.plate_sheet(cache, "scoot", "品", "7-20", w=0.20, h=0.125)
    pr.dial_sheet(cache)
    col = {"": ("#d8d3c1", "#5d8fa0"), "b": ("#d8d3c1", "#9c3a2e")}
    paintwork("scoot", lambda n, var: col[var][1], dirt=0.6, chips=0.5, rust=0.12, low=0.15, high=0.6)
    paintwork("scoot_cream", lambda n, var: col[var][0], dirt=0.6, chips=0.5, rust=0.02, low=0.15, high=0.6)
    use("scoot")
    pr.word_sheet(cache, "usagi", [("Mochi", 0.08, 0.026, 0.032, "#f4f1e8", "script")], 0.16, 0.05, scheme="scoot")
    zf, zr, r, w = 0.665, -0.635, 0.212, 0.092
    # --- body behind the footboard: an egg over the engine
    V.body(loft([(-.935, 0, .545, .02, .03, 2.0), (-.915, 0, .545, .075, .075, 2.0), (-.86, 0, .545, .125, .125, 2.1), (-.74, 0, .54, .165, .170, 2.3), (-.55, 0, .53, .185, .195, 2.5),
                 (-.35, 0, .525, .185, .205, 2.7), (-.19, 0, .52, .175, .205, 2.9), (-.12, 0, .515, .160, .195, 2.9), (-.10, 0, .515, .135, .170, 2.9)], "paint", 24))
    cowl = loft([(-.86, .115, .50, .015, .02), (-.82, .125, .50, .055, .075), (-.70, .150, .49, .075, .125), (-.52, .165, .48, .080, .145), (-.36, .160, .48, .072, .140), (-.24, .145, .48, .050, .105), (-.19, .13, .48, .012, .02)], "paint_scoot_cream", 18, power=2.3)
    V.both(cowl)
    V.both(tube([(.170, .60, -.80), (.226, .585, -.62), (.243, .565, -.45), (.222, .54, -.28), (.180, .52, -.19)], .006, "chrome", 6, smooth=.05, n=3, dens=.6))
    lv = box(.006, .010, .10, "slotblack", r=.002, seg=1, dens=.4)
    V.both(spread(lv, [T(.2445 - .0035 * i * i * .4, .515 - .022 * i, -.50) @ R("z", 6 * i) for i in range(5)]))
    V.body(*[place(card(.13, .041, "sheet_usagi", 0, 0, .16, .05), fr((s * .1885, .665, -.35), (s, .55, 0))) for s in (1, -1)])
    # --- footboard and leg shield
    V.body(box(.40, .035, .44, "paint", r=.014, seg=1, at=(0, .262, .10)), box(.10, .05, .40, "paint", r=.02, seg=1, at=(0, .292, .10)))
    rub = box(.026, .008, .36, "rubber", r=.003, seg=1, dens=.6)
    V.both(spread(rub, [T(x, .283, .10) for x in (.075, .115, .155)]))
    V.both(box(.012, .040, .44, "alu", r=.004, seg=1, at=(.201, .262, .10)))
    hw = curve((.255, .200), (.36, .225), (.52, .265), (.66, .262), (.78, .215), (.855, .13), (.875, .06))
    zc = curve((.255, .325), (.36, .385), (.60, .400), (.875, .330))

    def shield(off):
        def fn(u, v):
            y = .255 + .62 * v
            x = (2 * u - 1) * float(hw(y))
            return x, y, float(zc(y)) - 1.35 * x * x + off
        return fn
    V.body(grid(shield(.010), 14, 12, "paint", dens=1.0), grid(shield(0), 14, 12, "paint", flip=True, dens=.8))
    edge = [shield(.005)(0, v) for v in np.linspace(0, 1, 13)] + [shield(.005)(u, 1) for u in np.linspace(.2, .8, 4)] + [shield(.005)(1, v) for v in np.linspace(1, 0, 13)]
    V.body(tube(edge, .008, "alu", 6, dens=.6))
    # the nose fairing over the steering head, with the horn grille
    V.body(loft([(.30, 0, .70, .10, .17, 2.2), (.40, 0, .70, .098, .165, 2.2), (.455, 0, .69, .080, .135, 2.1), (.485, 0, .68, .045, .080, 2.0), (.495, 0, .675, .012, .02, 2.0)], "paint_scoot_cream", 18))
    V.body(spread(box(.075, .006, .008, "chrome", r=.002, seg=1), [T(0, .60 + .016 * i, .481 + .003 * i) for i in range(5)]))
    round_lamp(V, "amber", (.205, .665, .352), .024, (.35, 0, 1), h=.02, segs=14)
    V.body(box(.24, .15, .09, "paint_scoot_cream", r=.02, seg=1, at=(0, .56, .315)), box(.03, .012, .01, "chrome", r=.003, seg=1, at=(0, .60, .268)))
    # --- seats
    V.body(loft([(-.42, 0, .775, .08, .02), (-.40, 0, .780, .135, .042), (-.26, 0, .775, .150, .050), (-.12, 0, .765, .120, .045), (-.055, 0, .757, .055, .030), (-.04, 0, .755, .02, .012)], "vinyl_black", 18),
           loft([(-.86, 0, .805, .06, .02), (-.84, 0, .810, .115, .042), (-.66, 0, .805, .130, .050), (-.49, 0, .800, .120, .046), (-.46, 0, .795, .07, .02)], "vinyl_black", 18),
           box(.22, .035, .70, "steel_dark", r=.01, seg=1, at=(0, .735, -.45)),
           tube([(-.10, .82, -.445), (-.09, .872, -.440), (.09, .872, -.440), (.10, .82, -.445)], .009, "chrome", 8, smooth=.03, n=3))
    V.seat("driver", 0, .82, -.24)
    V.seat("pillion", 0, .855, -.66)
    # --- tail: carrier, lamp, plate, stand, pipe
    V.both(tube([(.085, .76, -.80), (.095, .775, -1.02), (0, .775, -1.075)], .007, "chrome", 6, smooth=.05, n=3), tube([(.06, .60, -.90), (.08, .77, -.98)], .006, "chrome", 5))
    V.body(spread(tube([(-.085, .778, 0), (.085, .778, 0)], .005, "chrome", 5), [T(0, 0, z) for z in (-.90, -.96, -1.02)]))
    V.body(box(.14, .10, .03, "paint", r=.01, seg=1, at=(0, .625, -.915)))
    round_lamp(V, "tail", (0, .64, -.930), .034, BACK, mirror=False, h=.022, segs=16)
    round_lamp(V, "amber", (.105, .62, -.895), .024, (.3, 0, -1), h=.02, segs=14)
    V.body(plate(fr((0, .475, -.945), (0, .25, -1)), "sheet_plate_scoot", .20, .125), box(.05, .12, .06, "steel_dark", r=.004, seg=1, at=(0, .50, -.905)))
    V.both(tube([(.05, .28, -.28), (.10, .20, -.36), (.13, .125, -.40), (.16, .118, -.41)], .010, "steel_dark", 6, smooth=.03, n=2))
    V.body(box(.20, .16, .34, "chassis", r=.03, seg=1, at=(.02, .30, -.36)), tube([(.055, .212, zr), (.075, .27, -.30)], .022, "chassis", 8), tube([(-.07, .212, zr), (-.08, .30, -.30)], .018, "chassis", 8),
           tube([(-.10, .27, -.20), (-.135, .235, -.34), (-.140, .23, -.50)], .014, "steel_dark", 7, smooth=.04, n=2),
           place(loft([(0, 0, 0, .012, .012), (.02, 0, 0, .040, .040), (.30, 0, 0, .042, .042), (.33, 0, 0, .016, .016), (.40, 0, 0, .014, .014)], "steel_dark", 12), T(-.145, .23, -.48), R("y", 180)),
           tube([(.05, .24, -.02), (.05, .30, .30)], .02, "chassis", 6), tube([(-.05, .24, -.02), (-.05, .30, .30)], .02, "chassis", 6),
           box(.05, .012, .03, "rubber", r=.004, seg=1, at=(-.12, .30, .20)), box(.05, .012, .05, "rubber", r=.004, seg=1, at=(-.14, .33, -.10)))
    # --- everything that turns with the bars
    top, foot = np.array([0, .915, .325]), np.array([0, .47, .545])
    ax = (top - foot) / np.linalg.norm(top - foot)
    st = [tube([tuple(foot), tuple(top)], .026, "steel_dark", 10)]
    a0, a1 = 8, 168

    def guard(rr, tr, off):
        def fn(u, v):
            a, b = rad(a0 + (a1 - a0) * u), math.pi * (v - .5) * 1.12
            q = rr + tr * math.cos(b) + off
            return (tr + off * .5) * math.sin(b) * 1.0, .212 + q * math.sin(a), zf + q * math.cos(a)
        return fn
    st += [grid(guard(.195, .078, 0), 16, 8, "paint_scoot_cream", flip=False), grid(guard(.195, .078, -.004), 16, 6, "paint_scoot_cream", flip=True, dens=.4)]
    for s in (1, -1):
        st += [tube([(s * .030, .50, .530), (s * .088, .44, .565), (s * .090, .235, .60), (s * .070, .212, zf)], .014, "steel_dark", 8, smooth=.05, n=3),
               tube([(s * .092, .43, .595), (s * .088, .245, .650)], .017, "chrome", 8), place(lathe([(.02, 0), (.02, .012), (.011, .016), (.010, .024), (0, .026)], "steel_dark", 8), T(s * .060, .212, zf), R("z", -90 * s))]
    st += [loft([(.235, 0, .960, .05, .03), (.25, 0, .962, .085, .045), (.32, 0, .965, .105, .062), (.385, 0, .962, .100, .080), (.415, 0, .960, .088, .078)], "paint_scoot_cream", 18),
           tube([(-.345, .985, .195), (-.24, .990, .235), (-.10, .975, .30), (.10, .975, .30), (.24, .990, .235), (.345, .985, .195)], .0125, "chrome", 8, smooth=.06, n=3)]
    for s in (1, -1):
        d = np.array([s * .345, .985, .195]) - np.array([s * .24, .990, .235])
        d = d / np.linalg.norm(d)
        e = np.array([s * .345, .985, .195])
        st += [tube([tuple(e - d * .115), tuple(e + d * .008)], .0175, "rubber", 10), tube([tuple(e - d * .13 + [0, 0, .015]), tuple(e - d * .10 + [0, -.004, .050]), tuple(e + d * .01 + [0, -.008, .055])], .0055, "chrome", 6, smooth=.02, n=2),
               tube([(s * .19, .985, .255), (s * .235, 1.09, .245), (s * .250, 1.155, .235)], .005, "chrome", 6, smooth=.05, n=2),
               place(lathe([(.044, -.004), (.046, .004), (.032, .018), (0, .023)], "chrome", 16), fr((s * .255, 1.185, .232), FRONT)), place(lathe([(.044, 0), (0, .001)], "mirror", 16), fr((s * .255, 1.185, .227), (0, .05, -1))),
               tube([(s * .10, .955, .29), (s * .12, .86, .30), (s * .07, .74, .33)], .005, "rubber", 5, smooth=.04, n=2)]
    st += [dial(fr((0, 1.008, .290), (0, 1, -.75)), "sheet_dials", 0, 0, .042)]
    V.add("steering", st)
    V.pivot("steering", top)
    V.facts["steering_axis"] = [round(float(q), 4) for q in ax]
    # the headlamp is steered too, but lamps are one node: it stays with the machine
    headlamp(V, (0, .960, .425), r=.070, deep=.02, mirror=False, segs=24)
    a = w / 2
    rim = .135
    wh = place([tyre(r, w, rim, 32), lathe([(rim + .006, a * .66), (rim - .004, a * .8), (rim - .014, a * .4), (rim - .03, a * .05), (.075, a * .30), (.055, a * .62), (.03, a * .72), (0, a * .74)], "paint_scoot_cream", 28),
                lathe([(0, -a * .74), (.03, -a * .72), (.06, -a * .6), (.062, -a * .2), (rim - .03, -a * .05), (rim - .012, -a * .4), (rim - .004, -a * .8), (rim + .006, -a * .66)], "alu", 28),
                ring_of(place(lathe([(.007, 0), (.006, .007), (0, .008)], "steel_dark", 6), T(.040, a * .67, 0)), 4), ring_of(place(lathe([(1, 0), (0, .001)], "slotblack", 10, dens=.02), T(.098, a * .20, 0), R("z", 24), S(.013, 1, .013)), 8)], AX)
    V.add("wheel_f", place(wh, T(0, r, zf)))
    V.add("wheel_r", dups(wh, T(0, r, zr)))
    V.pivot("wheel_f", (0, r, zf))
    V.pivot("wheel_r", (0, r, zr))
    return V


def ring_buoy(R0=.30, t=.055, n=28, m=10):
    """A canvas-covered cork lifebuoy facing +Y, with its red quarters and grab line."""
    out = []
    for k in range(8):
        a, b = k * math.tau / 8, (k + 1) * math.tau / 8

        def fn(u, v, a=a, b=b):
            th, ph = a + (b - a) * u, -math.tau * v
            q = R0 + t * math.cos(ph)
            return q * math.cos(th), t * .8 * math.sin(ph), q * math.sin(th)
        out.append(grid(fn, max(2, n // 8), m, "buoy_red" if k % 2 else "canvas_white", wrap_v=True))
    for k in range(4):
        a = k * math.tau / 4 + math.tau / 16
        q = [((R0 + t + .012 + .02 * math.sin(math.pi * s)) * math.cos(a + s * math.tau / 4), 0, (R0 + t + .012 + .02 * math.sin(math.pi * s)) * math.sin(a + s * math.tau / 4)) for s in np.linspace(0, 1, 5)]
        out.append(tube(q, .008, "rope", 5, dens=.5))
    return out


@vehicle("harbour_launch", variants=("b",))
def launch(cache):
    V = Veh("harbour_launch")
    pr.dial_sheet(cache)
    col = {"": "#22453b", "b": "#1f2f45"}
    paintwork("launch", lambda n, var: col[var], dirt=0.5)
    paintwork("launch_white", lambda n, var: "#d9d4c4", dirt=0.35, chips=0.45, rust=0.12, low=.6, high=1.6)
    paintwork("launch_buff", lambda n, var: "#b9935c", dirt=0.35, chips=0.4, rust=0.15, low=.6, high=2.2)
    use("launch_white")
    SURF["buoy_red"] = (lambda n: dict(c=n.mix("#a3281d", "#6b2a20", n.ss(n.noise(n.P, 18, 4), .4, .75)), r=.75, h=n.noise(n.P, 400, 2) * .0003))
    pr.word_sheet(cache, "boat_name", [("第三千鳥丸", 0.55, 0.13, 0.17, "#efe9d6", "fat", {"fit": 0.98})], 1.10, 0.26, scheme="launch")
    pr.word_sheet(cache, "boat_port", [("千鳥丸", 0.45, 0.17, 0.12, "#efe9d6", "fat", {"fit": 0.6}), ("東 京", 0.45, 0.05, 0.07, "#efe9d6", "jp")], 0.90, 0.26, scheme="launch")
    pr.word_sheet(cache, "boat_board", [lambda a: a.frame(0.02, 0.02, 1.18, 0.20, 0.006, "#7c2a1e", r=0.02), ("沖の客船ゆき", 0.6, 0.11, 0.115, "#7c2a1e", "fat", {"fit": 1.04})], 1.20, 0.22, scheme="launch_white")
    for nm, c in (("nav_red", "#ff2a1c"), ("nav_green", "#19e08a"), ("nav_white", "#fff0cf")):
        SURF[nm] = lambda n, c=c: dict(c=c, r=0.3)

    # --- the hull. s: -1 at the stern .. 1 at the stem; h: 0 at the keel .. 1 at the rail
    Lh, B = 6.75, 1.60
    rail_y = curve((-1, .98), (-.6, .88), (-.1, .86), (.4, 1.00), (.75, 1.24), (1, 1.50))
    keel_y = curve((-1, -.10), (-.86, -.42), (-.62, -.74), (0, -.80), (.6, -.78), (.80, -.66), (.92, -.36), (1, .10))

    def hull(s, h, off=0.0):
        y0, y1 = float(keel_y(s)), float(rail_y(s))
        y = y0 + (y1 - y0) * h
        f = max(0.0, s)
        full = 1.9 + 1.3 * h  # the bow is sharp below and flares above
        plan = (1 - f ** full) if s >= 0 else 1 - (.16 + .20 * (1 - h)) * abs(s) ** 2.6
        sec = (1 - (1 - h) ** 2.6) ** .62
        keelfade = 1 - .5 * step(-s, .55, 1.0) * (1 - h)
        x = max(.035, B * plan * sec * keelfade * (.93 + .07 * h)) + off
        z = s * Lh - .55 * f ** 3 * (1 - h)
        return x, y, z
    ss = np.concatenate([np.linspace(-1, .4, 15), np.linspace(.4, 1, 14)[1:]])
    H = lambda t, h, off=0.0: hull(float(np.interp(t, np.linspace(0, 1, len(ss)), ss)), h, off)
    V.both(grid(lambda u, v: H(u, v), len(ss) - 1, 11, "hull_planks", flip=True))
    # transom
    n = 10
    tr = [hull(-1, k / n) for k in range(n + 1)]
    V.both(Part([(x, y, z) for x, y, z in tr] + [(0, y, z) for x, y, z in tr], [(k, k + n + 1, k + n + 2, k + 1) for k in range(n)],
                [[(tr[k][0], tr[k][1]), (0, tr[k][1]), (0, tr[k + 1][1]), (tr[k + 1][0], tr[k + 1][1])] for k in range(n)], "hull_planks"))
    # inside of the bulwark, the capping rail, two rubbing strakes and the keel
    deck_y = lambda s: float(rail_y(s)) - .30

    def bulwark(u, v):
        s = float(np.interp(u, np.linspace(0, 1, len(ss)), ss))
        h1 = 1 - .32 / (float(rail_y(s)) - float(keel_y(s)))
        x, y, z = hull(s, h1 + (1 - h1) * v, 0)
        return max(.012, x - .05), y, z - (.06 if s > .97 else 0) + (.05 if s < -.99 else 0)
    V.both(grid(bulwark, len(ss) - 1, 2, "paint"))
    V.both(tube([hull(s, 1, -.02) for s in ss], .045, "varnish_z", 8, dens=.8), tube([hull(s, .68, .015) for s in ss[:-1]], .034, "black_enamel", 6, dens=.5))
    V.body(tube([(-hull(-1, 1)[0] + .02, hull(-1, 1)[1], -Lh), (hull(-1, 1)[0] - .02, hull(-1, 1)[1], -Lh)], .045, "varnish_x", 8, dens=.8))
    st = [hull(1, h) for h in np.linspace(0, 1, 7)]
    kl = [hull(s, 0) for s in np.linspace(-.80, .97, 14)]
    V.body(sweep([(0, y - .05, z) for x, y, z in kl] + [(0, y, z + .03) for x, y, z in st] + [(0, st[-1][1] + .10, st[-1][2] + .05)], [(-.045, -.05), (.045, -.05), (.045, .05), (-.045, .05)], "hull_planks", up=(1, 0, 0), dens=.7))

    # --- deck with an opening for the cabin and the after well
    def edge_x(z, d=.055):
        lo, hi = -1.0, 1.0
        for _ in range(30):
            m = (lo + hi) / 2
            h1 = 1 - .30 / (float(rail_y(m)) - float(keel_y(m)))
            if hull(m, h1)[2] < z:
                lo = m
            else:
                hi = m
        return max(.01, hull(lo, h1)[0] - d), deck_y(lo)
    zs = np.concatenate([np.linspace(-Lh + .05, 3, 14), np.linspace(3, Lh - .22, 12)[1:]])
    ex = [edge_x(z) for z in zs]
    ey = curve(*[(z, e[1]) for z, e in zip(zs, ex)])
    dk = lambda u, v: np.stack([u, np.vectorize(lambda a, b: float(ey(-b)) + .05 * (1 - (a / 1.6) ** 2))(u, v), -np.asarray(v, float)], axis=-1)
    loop = [(0, -zs[0])] + [(e[0], -z) for z, e in zip(zs, ex)] + [(0, -zs[-1])]
    cx, z0, z1, zw = 1.08, 3.05, -2.60, -5.55
    hole = [(-.02, -z0), (cx, -z0), (cx, -zw), (-.02, -zw)]
    V.both(skin(dk, loop[::-1], "deck_teak", holes=[hole], pts=[(a, -b) for a in (.35, .7, 1.2) for b in np.linspace(-6, 6, 13)], seg=.5))
    fl = .02
    V.body(box(2 * cx, .03, z0 - zw, "deck_teak", r=.002, seg=1, at=(0, fl - .015, (z0 + zw) / 2)))
    # well sides below the deck
    for a, b in (((cx, z0), (cx, zw)),):
        F = Flat(b, a)
        V.both(skin(F.fn, [(0, fl), (F.L, fl), (F.L, .76), (0, .60)], "varnish_z", seg=1.0))
    F = Flat((0, zw), (cx, zw))
    V.both(skin(F.fn, [(0, fl), (cx, fl), (cx, .66), (0, .72)], "varnish_x", seg=1.0))
    V.both(box(.05, .05, z1 - zw, "varnish_z", r=.012, seg=1, at=(cx, .66, (z1 + zw) / 2)))
    # --- passenger cabin
    top = 1.98
    n = 5
    gap = (1.15 - z1) / n
    side = [(.10 + gap * i, 1.02, gap * (i + 1) - .10, 1.66) for i in range(n)]
    wall(V, (cx, 1.15), (cx, z1), .50, top, side, "paint", "varnish_y", r=.06, tw=.05, trim="varnish_z")
    wall(V, (cx, z1), (0, z1), .50, top, [(.12, 1.02, .62, 1.66)], "paint", "varnish_y", r=.05, tw=.04, trim="varnish_z", door=(.72, fl, cx + .02, 1.80))
    camber_roof(V, cx + .10, 1.25, z1 - .12, top, .10, "canvas_white", "varnish_x", rim="varnish_z")
    # --- wheelhouse, a step higher
    wt = 2.32
    wx = .98
    wall(V, (wx, z0), (wx, 1.05), .55, wt, [(.10, 1.30, .92, 2.02)], "varnish_z", "varnish_y", r=.05, tw=.045, trim="varnish_z", door=(1.04, .60, 1.74, 2.06))
    wall(V, (0, z0 + .001), (wx, z0 + .001), .55, wt, [(.05, 1.30, .46, 2.02), (.53, 1.30, .92, 2.02)], "varnish_x", "varnish_y", r=.05, tw=.045, trim="varnish_x")
    wall(V, (wx, 1.05), (0, 1.05), top - .02, wt, [], "varnish_x", "varnish_y")
    camber_roof(V, wx + .14, z0 + .28, .95, wt, .08, "canvas_white", "varnish_x", rim="varnish_z")
    # helm, to starboard
    hx = -.38
    V.body(box(2 * wx - .10, .42, .34, "varnish_x", r=.012, seg=1, at=(0, 1.02, z0 - .20)), box(2 * wx - .10, 1.0, .05, "varnish_y", r=.004, seg=1, at=(0, .52, z0 - .10), dens=.5))
    for i, x in enumerate((hx - .20, hx + .22, hx + .36)):
        V.body(dial(fr((x, 1.10, z0 - .372), BACK), "sheet_dials", .1 * (i + 1), 0, .05))
    V.body(place([lathe([(.10, 0), (.10, .05), (.085, .09), (.085, .12), (.075, .125), (.073, .115), (0, .115)], "brass", 20), place(card(.13, .13, "sheet_dials", .3, 0, .1, .1), T(0, .117, 0))], T(hx, 1.23, z0 - .18)))
    V.body(place([lathe([(.075, 0), (.05, .02), (.035, .05), (.035, .62), (.05, .64)], "brass", 16), place(lathe([(.11, -.05), (.12, -.03), (.12, .03), (.11, .05), (0, .05)], "brass", 22), T(0, .74, 0), R("z", 90)),
                  tube([(.07, .74, 0), (.075, .90, .04)], .010, "brass", 8), sphere(.018, "black_plastic", 8, 6).move(.075, .905, .042)], T(.32, .57, z0 - .62)))
    V.body(box(2 * wx - .04, .03, z0 - 1.05, "deck_teak", r=.002, seg=1, at=(0, .555, (z0 + 1.05) / 2)))
    hub = (hx, 1.16, z0 - .44)
    M = fr(hub, BACK)
    hw = [place(tube([(.27 * math.cos(k * math.tau / 28), 0, .27 * math.sin(k * math.tau / 28)) for k in range(28)], .020, "varnish_x", 8, closed=True), M), place(lathe([(.06, -.03), (.065, 0), (.055, .025), (.02, .035), (0, .036)], "brass", 18), M)]
    sp = place([lathe([(.012, .05), (.018, .12), (.012, .20), (.016, .25)], "varnish_y", 8), lathe([(.014, .285), (.012, .31), (.019, .36), (.014, .40), (0, .405)], "varnish_y", 8)], R("x", 90))
    hw.append(place(ring_of(sp, 8), M))
    V.add("steering", hw)
    V.pivot("steering", hub)
    V.facts["steering_axis"] = [0, 0, -1]
    V.body(tube([(hx, 1.16, z0 - .43), (hx, 1.10, z0 - .30)], .03, "brass", 10))
    V.body(place(lathe([(.16, 0), (.17, .03), (.16, .05), (0, .055)], "vinyl_red", 18), T(hx, 1.05, z0 - 1.12)), tube([(hx, .57, z0 - 1.12), (hx, 1.05, z0 - 1.12)], .028, "brass", 10))
    V.seat("driver", hx, 1.12, z0 - 1.10)
    # --- cabin seats down each side, straps of light overhead
    for s in (1, -1):
        for a, b in ((1.00, z1 + .10), (z1 - .20, zw + .10)):
            L = a - b
            V.body(place(bench(L, .42, "vinyl_blue" if a > 0 else "varnish_z", back=.46, y=.28, h=.12, r=.03), T(s * (cx - .23), fl, (a + b) / 2), R("y", -90 * s)), box(.36, .28, L - .06, "varnish_z", r=.004, seg=1, at=(s * (cx - .34), fl + .14, (a + b) / 2), dens=.5))
    for i in range(5):
        V.seat("rider", .64, .46, .7 - i * .75)
        V.seat("rider", -.64, .46, .7 - i * .75)
    lampd = lathe([(.075, 0), (.070, -.03), (.04, -.055), (0, -.062)][::-1], "interior_lamp", 16)
    lampr = lathe([(.095, -.004), (.09, -.014), (.076, -.012)][::-1], "brass", 16)
    for x, y, z in ((0, top + .06, .3), (0, top + .06, -.8), (0, top + .06, -1.9), (0, wt + .05, 2.1)):
        V.add("glow", place(lampd, T(x, y, z)))
        V.body(place(lampr, T(x, y, z)))
    V.body(spread(box(2 * cx - .02, .05, .05, "varnish_x", r=.006, seg=1, dens=.5), [T(0, top - .01, z) for z in (-.3, -1.4)]))
    # --- after awning on posts
    ya = 2.02
    V.both(spread(tube([(0, .60, 0), (0, ya, 0)], .022, "galv", 8), [T(cx + .14, 0, z) for z in (z1 - .9, z1 - 1.9, zw - .10)]))

    def awn(u, v):
        x = (2 * u - 1) * (cx + .22)
        z = z1 - .08 + (zw - .28 - z1 + .08) * v
        sag = .035 * math.sin(math.pi * ((v * 3) % 1.0))
        return x, ya + .16 * (1 - (abs(2 * u - 1)) ** 2) - sag, z
    V.body(grid(awn, 8, 12, "canvas", flip=False), grid(lambda u, v: tuple(np.array(awn(u, v)) - [0, .006, 0]), 8, 12, "canvas", flip=True, dens=.5))
    val = lambda s: (lambda u, v: (s * (cx + .225), ya - .13 * v * (.72 + .28 * abs(math.sin(u * math.pi * 7))) + .0, z1 - .08 + (zw - .20 - z1) * u))
    for s in (1, -1):
        V.body(grid(val(s), 28, 1, "canvas", flip=s > 0), grid(val(s), 28, 1, "canvas", flip=s < 0, dens=.5))
    V.body(tube([(-cx - .14, ya, zw - .10), (0, ya + .16, zw - .10), (cx + .14, ya, zw - .10)], .018, "galv", 6, smooth=.3, n=3))
    # --- names
    pz = 4.65
    P0 = np.array(hull(pz / Lh, .82))
    e = np.array(hull((pz + .3) / Lh, .82)) - np.array(hull((pz - .3) / Lh, .82))
    for s in (1, -1):
        def nm(u, v, s=s):
            q = hull((pz + .52 * (1 - 2 * u) * s) / Lh, .74 + .165 * v, .008)
            return q[0] * s, q[1], q[2]
        g = grid(nm, 6, 2, "sheet_boat_name", flip=False)
        b = Part(g.v, g.f, [[(0, 0)] * len(q) for q in g.f], g.mat, 1.0)
        # read left to right from outside on both bows
        lookup = {}
        for i in range(7):
            for j in range(3):
                lookup[tuple(np.round(nm(i / 6, j / 2), 5))] = (i / 6 * 1.10, j / 2 * .26)
        b.uv = [[lookup[tuple(np.round(g.v[k], 5))] for k in q] for q in g.f]
        V.body(b)
    V.body(place(card(1.10, .318, "sheet_boat_port", 0, 0, .90, .26), fr((0, .66, -Lh - .008), BACK)))
    for s in (1, -1):
        V.body(place([box(1.24, .26, .025, "varnish_z", r=.008, seg=1, at=(0, 0, 0)), place(card(1.20, .22, "sheet_boat_board"), fr((0, 0, .017), FRONT))], T(s * (cx + .10), 2.20, -.55), R("y", 90 * s)))
        V.body(spread(box(.03, .16, .03, "varnish_y", r=.004, seg=1), [T(s * (cx + .08), 2.05, z) for z in (-.10, -1.0)]))
    # --- on deck
    V.body(box(1.0, .12, .85, "varnish_x", r=.02, seg=1, at=(0, .83, 3.95)), spread(box(.05, .02, .80, "brass", r=.004, seg=1), [T(x, .90, 3.95) for x in (-.3, 0, .3)]))
    bitt = [box(.12, .42, .12, "varnish_y", r=.015, seg=1, at=(0, .21, 0)), tube([(-.16, .28, 0), (.16, .28, 0)], .018, "galv", 8)]
    V.body(place(bitt, T(0, float(ey(5.35)) + .03, 5.35)))
    V.both(place(bitt, T(.80, float(ey(-6.2)), -6.2)))
    coil = [tube([(q * math.cos(t), .025 + .045 * k, q * math.sin(t)) for t in np.linspace(0, math.tau, 18)[:-1]], .022, "rope", 6, closed=True, dens=.6) for k, q in ((0, .20), (0, .155), (1, .19), (1, .145), (2, .175))]
    V.body(place(coil, T(.45, float(ey(5.0)) + .03, 5.0)), place(coil, T(0, float(ey(-6.2)) + .05, -6.2)))
    # anchor on chocks
    V.body(place([tube([(0, 0, -.45), (0, 0, .40)], .022, "galv", 8), tube([(-.30, 0, .18), (-.16, 0, .36), (0, 0, .42), (.16, 0, .36), (.30, 0, .18)], .022, "galv", 7, smooth=.1, n=3), tube([(0, -.02, -.36), (0, .30, -.36)], .014, "galv", 6),
                  *[place(box(.10, .012, .12, "galv", r=.004, seg=1), T(s * .29, 0, .21), R("y", 35 * s)) for s in (1, -1)]], T(-.38, float(ey(4.9)) + .07, 4.95), R("y", 12)))
    # cowl ventilators
    cow = [lathe([(.085, 0), (.075, .02), (.070, .30)], "paint", 14), place(lathe([(.070, 0), (.085, .06), (.135, .15), (.145, .17), (.138, .165), (.07, .03), (0, .02)], "paint", 16), T(0, .30, 0), R("x", 62))]
    V.both(place(cow, T(.72, float(ey(3.5)) + .03, 3.55)))
    # fenders: old tyres on ropes
    ty = place(tyre(.27, .13, .165, 18), R("z", 90))
    for z in (-3.9, -1.3, 1.2):
        s0 = z / Lh
        x, y, _ = hull(s0, .66)
        V.both(place(ty, T(x + .085, y - .02, z), R("z", 6)), tube([(x + .06, y + .22, z), (hull(s0, 1)[0] + .03, float(rail_y(s0)) + .03, z), (hull(s0, 1)[0] - .08, float(rail_y(s0)) - .05, z)], .012, "rope", 6, dens=.6))
    rb = ring_buoy()
    V.both(place(rb, T(cx + .045, .84, z1 + .42) @ R("z", -90) @ S(.82)))
    # grab rails on the roof, handrail forward
    V.both(tube([(.62, top + .06, 1.0), (.62, top + .13, .9), (.62, top + .13, z1 + .1), (.62, top + .06, z1)], .014, "varnish_z", 6))
    hr = [(edge_x(z)[0] - .02, float(rail_y(z / Lh)) + .42, z) for z in (3.4, 4.2, 5.0, 5.7, 6.2)]
    V.both(tube([(hr[0][0], hr[0][1] - .42, 3.2)] + hr + [(0, hr[-1][1] + .04, 6.45)], .014, "galv", 7, smooth=.15, n=2), *[tube([(p[0], p[1] - .46, p[2]), p], .012, "galv", 6) for p in hr[1:]])
    # boathook and oars on the cabin roof
    V.body(tube([(.30, top + .13, .8), (.34, top + .13, -2.4)], .017, "varnish_z", 6), tube([(.34, top + .13, -2.4), (.34, top + .12, -2.52), (.40, top + .12, -2.50)], .010, "brass", 6), box(.55, .09, 1.5, "canvas", r=.03, seg=1, at=(-.15, top + .145, -.9)))
    # exhaust, horn, searchlight, mast and running lights
    V.body(tube([(-.42, top, .62), (-.42, 2.62, .62), (-.42, 2.72, .54)], .055, "steel_dark", 10, smooth=.05, n=3), lathe([(.10, 0), (.085, .05), (.06, .06)], "brass", 14).move(-.42, top + .05, .62))
    V.body(place(lathe([(.012, 0), (.014, .20), (.03, .30), (.065, .36), (.062, .355), (0, .20)], "brass", 14), T(.40, wt + .12, 2.65), R("x", 90)))
    V.body(tube([(0, wt + .06, 2.95), (0, wt + .20, 2.95)], .02, "brass", 8))
    headlamp(V, (0, wt + .30, 3.03), r=.115, deep=.13, rim="brass", mirror=False, segs=24)
    V.body(place(lathe([(0, -.17), (.09, -.155), (.137, -.12)], "brass", 24), fr((0, wt + .30, 3.03), FRONT)))
    mz = 1.35
    V.body(tube([(0, wt, mz), (0, 4.05, mz - .10)], .035, "varnish_y", 8), tube([(-.42, 3.45, mz - .06), (.42, 3.45, mz - .06)], .016, "varnish_x", 6), tube([(0, 3.98, mz - .10), (0, .98 + 1.2, zw)], .005, "steel_dark", 4), tube([(0, 3.98, mz - .10), (0, 1.62, 6.55)], .005, "steel_dark", 4))
    V.both(tube([(.02, 3.40, mz - .06), (wx, wt, mz - .4)], .005, "steel_dark", 4))
    V.add("glow", place(lathe([(.045, 0), (.05, .05), (.045, .10)], "nav_white", 12), T(0, 3.62, mz + .02)))
    V.body(place([lathe([(.058, -.02), (.058, 0), (0, 0)], "brass", 12), lathe([(.058, .10), (.045, .135), (0, .15)], "brass", 12)], T(0, 3.62, mz + .02)))
    for s, m in ((1, "nav_red"), (-1, "nav_green")):
        q = T(s * (wx + .10), 2.12, 2.80)
        V.body(place([box(.12, .02, .26, "black_enamel", r=.003, seg=1, at=(0, -.09, 0)), box(.016, .24, .30, "black_enamel", r=.003, seg=1, at=(-s * .05, .03, -.02)), lathe([(.045, .07), (.035, .10), (0, .11)], "brass", 12), lathe([(0, -.08), (.045, -.08), (.045, -.06)], "brass", 12)], q))
        V.add("glow", place(lathe([(.038, -.06), (.042, .005), (.038, .07)], m, 12), q))
        V.facts["lamps"].append({"kind": m, "at": [round(s * (wx + .10), 3), 2.12, 2.80], "facing": [s * .7, 0, .7]})
    V.facts["lamps"].append({"kind": "nav_white", "at": [0, 3.67, round(mz + .02, 3)], "facing": [0, 0, 1]})
    # --- screw and rudder
    blade = []
    for q in (0, 120, 240):
        def bl(u, v):
            rr = .06 + .24 * u
            wd = .13 * math.sin(math.pi * (.12 + .80 * u)) ** .7
            a = (v - .5) * wd
            pt = rad(62 - 30 * u)
            return a * math.cos(pt) , rr, a * math.sin(pt)
        b = [grid(bl, 6, 4, "bronze"), grid(bl, 6, 4, "bronze", flip=True, dens=.6)]
        blade += place(b, R("z", q))
    blade += place(lathe([(0, -.14), (.03, -.11), (.055, -.03), (.055, .07), (.04, .08)], "bronze", 14), R("x", 90))
    sc = (0, -.46, -5.62)
    V.add("screw", place(blade, T(*sc)))
    V.pivot("screw", sc)
    V.facts["screw_axis"] = [0, 0, 1]
    V.body(tube([(0, -.46, -5.55), (0, -.42, -4.4)], .035, "bronze", 8, dens=.5))
    V.add("rudder", box(.05, .78, .50, "hull_planks", r=.015, seg=1, at=(0, -.40, -6.22)), tube([(0, -.75, -6.00), (0, .10, -6.00)], .03, "galv", 8))
    V.pivot("rudder", (0, 0, -6.00))
    return V
