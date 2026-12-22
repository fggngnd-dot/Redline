"""The city's bus and its tram, both in cream with a maroon band.

Livery and layout follow the municipal fleet of 1959-68 (cream with a red band to match the
trams, front and centre doors, the conductor just behind the centre door). The sizes
(bus 10.2 x 2.45 x 3.0 m, tram 12.3 x 2.2 m, 1372 mm gauge) are our estimates from vehicles of
the type; the operator, its crest and all numbers are invented. Destinations are real places.
"""
import math

import numpy as np

import tv_print as pr
from tv_geo import R, S, T, dups, flat, lathe, place, spread, tube
from tv_kit import vehicle
from tv_parts import (AX, BACK, FRONT, Flat, Veh, arch_hole, arch_line, arm_mirror, badge, bent, patch, bumper, card, dial, fr,
                      handle, headlamp, pipe, plate, put_wheels, round_lamp, shellbox, steering, truck_wheel, underside, wheelhouse, wipers)
from tv_shell import Tub, box, bump, half_round, outline, rail, ring3, rounded, skin, strip
from tv_surface import SURF, paintwork, sheet_glow, use

CREAM, MAROON = "#ddd0ab", "#7d2323"


def crest(a, x, y, r, col):
    """The invented City Transport mark: a plover over two waves in a ring."""
    a.ring(x, y, r * .93, r * .14, col)
    a.line([(x - r * .55, y + r * .12), (x - r * .15, y + r * .38), (x, y + r * .10), (x + r * .15, y + r * .38), (x + r * .55, y + r * .12)], r * .13, col)
    for k in (0, 1):
        a.line([(x + r * (-.55 + .11 * i), y - r * (.18 + .26 * k) + r * .07 * math.sin(i * 1.26)) for i in range(11)], r * .09, col)


def blind(cache, name, items, w, h, dark=False):
    """A back-lit destination blind."""
    bg = "#1b1b1a" if dark else "#f4ead0"
    pr.word_sheet(cache, name, [lambda a: a.rect(0, 0, w, h, bg)] + items, w, h, base=bg)
    sheet_glow(name, name, bg)


def pull(mat="cream_plastic"):
    """A strap hanger: webbing loop and ring, hung from y = 0."""
    return [box(.022, .16, .004, "canvas_white", r=.0005, seg=1, at=(0, -.08, 0), dens=.6), tube([(.045 * math.sin(k * math.tau / 7), -.20 + .045 * math.cos(k * math.tau / 7), 0) for k in range(7)], .006, mat, 3, closed=True, dens=.6)]


def seat2(w, mat="vinyl_green"):
    """A bus seat for two on tube legs, facing +Z, its back at z = 0."""
    return [box(w, .10, .42, mat, r=.03, seg=1, cut=9, at=(0, .40, .21), dens=.6), place(box(w, .52, .07, mat, r=.03, seg=1, cut=9, at=(0, .26, 0), dens=.6), T(0, .42, -.01), R("x", -10)),
            tube([(-w / 2 + .03, .86, -.10), (-w / 2 + .03, .965, -.115), (w / 2 - .03, .965, -.115), (w / 2 - .03, .86, -.10)], .013, "chrome", 5, dens=.6),
            tube([(w / 2 - .06, 0, .32), (w / 2 - .06, .36, .32)], .014, "steel_dark", 5, dens=.4), tube([(w / 2 - .06, 0, .06), (w / 2 - .06, .36, .06)], .014, "steel_dark", 5, dens=.4)]


def leaf_door(V, tub, z0, z1, y0, y1, depth, put, leaves=2, frame="paint", low=.42):
    """A folding door shut in its opening: glazed leaves set `depth` in. put: adds parts for one side."""
    L = z0 - z1
    k = L / leaves
    x = float(tub.fn(np.array([tub.uz((z0 + z1) / 2, 1.2)]), np.array([1.2]))[0][0]) - depth
    glass = []
    for i in range(leaves):
        F = Flat((x, z0 - k * i - .006), (x, z0 - k * (i + 1) + .006))
        w = [rounded([(.07, y0 + low), (F.L - .07, y0 + low), (F.L - .07, y1 - .10), (.07, y1 - .10)], .04, 2), rounded([(.07, y0 + .10), (F.L - .07, y0 + .10), (F.L - .07, y0 + low - .08), (.07, y0 + low - .08)], .03, 1)]
        lp = [(0, y0 + .01), (F.L, y0 + .01), (F.L, y1 - .01), (0, y1 - .01)]
        put(skin(F.fn, lp, frame, holes=w[:1], seg=2.0), skin(F.fn, lp, frame, holes=w[:1], off=-.03, flip=True, seg=2.0, dens=.6))
        t = Veh("t")
        t.window(F, w[0], trim="rubber", tw=.022, th=.008, depth=.03, mirror=False, seg=.9, frame=frame)
        put(*t.nodes["t_body"])
        glass += t.nodes["t_glass"]
        put(rail(*ring3(F.fn, w[1], 0, .9), half_round(.012, .005, 2), frame, True, dens=.4), box(.012, y1 - y0 - .06, .03, "rubber", r=.003, seg=1, at=(x + .006, (y0 + y1) / 2, z0 - k * (i + 1)), dens=.4))
    h = tube([(x + .004, y0 + .62, z0 - k * leaves / 2 + .05), (x + .035, y0 + .66, z0 - k * leaves / 2 + .05), (x + .035, y0 + .98, z0 - k * leaves / 2 + .05), (x + .004, y0 + 1.02, z0 - k * leaves / 2 + .05)], .010, "chrome", 6)
    put(h)
    return glass


@vehicle("city_bus", variants=("b",))
def bus(cache):
    V = Veh("city_bus")
    pr.plate_sheet(cache, "bus", "品 2", "14-06", commercial=True)
    pr.dial_sheet(cache)
    band = {"": MAROON, "b": "#27506b"}

    def livery(n, var):
        lower = n.ss(n.y, .955, .960) * n.ss(n.y, 1.245, 1.240)
        c = n.mix(CREAM, band[var], lower)
        c = n.mix(c, band[var], n.ss(n.y, .485, .480))
        return c
    paintwork("bus", livery, dirt=.8, chips=.4, rust=.15, high=1.15, rivets=((.44, .90, 1.30, 2.50), .075))
    paintwork("bus_band", lambda n, var: band[var], dirt=.6, chips=.4, rust=.1, high=1.15)
    paintwork("bus_cream", lambda n, var: CREAM, dirt=.6, chips=.3, rust=.1, high=1.0)
    paintwork("bus_roof", lambda n, var: "#d3c8a8", dirt=.6, chips=.2, rust=.1, low=1.0, high=3.2)
    use("bus")
    SURF["roof_paint"] = SURF["paint_bus_roof"]
    pr.word_sheet(cache, "bus_side", [("東 京 市 街 交 通", .80, .075, .095, "#efe6c8", "jp", {"fit": 1.5})], 1.60, .15, scheme="bus_band")
    pr.word_sheet(cache, "bus_no", [("A-214", .20, .05, .062, "#7d2323", "sans", {"spacing": 1.15})], .40, .10, scheme="bus_cream")
    pr.word_sheet(cache, "bus_crest", [lambda a: crest(a, .15, .15, .135, "#7d2323")], .30, .30, scheme="bus_cream")
    pr.word_sheet(cache, "bus_door", [("入口", .11, .05, .055, "#7d2323", "jp")], .22, .10, scheme="bus_cream")
    pr.word_sheet(cache, "bus_exit", [("出口", .11, .05, .055, "#7d2323", "jp")], .22, .10, scheme="bus_cream")
    blind(cache, "blind_front", [("5", .15, .125, .17, "#8f1f16", "sans"), ("銀座 四丁目", .74, .125, .135, "#1c1b19", "fat", {"fit": .84})], 1.24, .25)
    blind(cache, "blind_side", [("新橋", .13, .09, .075, "#1c1b19", "fat"), ("銀座", .40, .09, .095, "#8f1f16", "fat"), ("築地", .67, .09, .075, "#1c1b19", "fat")], .80, .18)
    blind(cache, "blind_rear", [("5  築 地", .30, .09, .11, "#1c1b19", "fat", {"fit": .5})], .60, .18)

    def ol(z, w, rf=.36, bow=.13):
        return outline(z, -z, w, w, w, rf, .30, bow, .07, zm=0)
    zF, zR, ay, ar = 2.90, -2.30, .50, .585
    tub = Tub([(.38, ol(5.02, 1.175)), (.60, ol(5.08, 1.215)), (.95, ol(5.10, 1.225)), (1.30, ol(5.09, 1.225)), (1.85, ol(5.03, 1.212)), (2.35, ol(4.94, 1.190)), (2.66, ol(4.86, 1.170))],
              2.865, r=.30, turn=76, ref=1.0, relief=lambda x, y, z: .007 * (bump(y, .957, .012) + bump(y, 1.243, .012)))
    uz = tub.uz
    v = lambda z, y: (uz(z, y), y)
    sill = .39
    arF = arch_line(tub, zF, ay, ar, sill, 14)
    arR = arch_line(tub, zR, ay, ar, sill, 14)
    y0, y1 = 1.36, 2.16
    rect = lambda a, b, lo=y0, hi=y1, r=.06: rounded([v(a, lo), v(b, lo), v(b, hi), v(a, hi)], r, 2)
    # wind-screens: two panes with a pillar between them, blind box above
    uA = tub.ux(1.02, 1.8)
    ws = rounded([(.035, 1.34), (uA, 1.36), (uA, 2.22), (.035, 2.24)], .07, 3)
    bl = [(0, 2.345), (.63, 2.345), (.63, 2.575), (0, 2.575)]
    rw = rounded([(tub.ux(.95, 1.5, True), 1.44), (tub.L - .05, 1.44), (tub.L - .05, 2.12), (tub.ux(.95, 1.5, True), 2.12)], .07, 3)
    rb = [(tub.L - .32, 2.29), (tub.L, 2.29), (tub.L, 2.46), (tub.L - .32, 2.46)]
    us = tub.columns(1.2, 13)
    ws, bl, rw = bent(ws, us), bent(bl, us, False), bent(rw, us)
    dF, dC = (4.60, 3.80), (.42, -.58)
    dy = 2.24
    door = lambda d: [v(d[0], .43), v(d[1], .43), v(d[1], dy), v(d[0], dy)]
    left = [(3.52, 2.74), (2.62, 1.74), (1.62, .74), (-.90, -1.72), (-1.84, -2.68), (-2.80, -3.64), (-3.76, -4.58)]
    right = [(4.62, 3.92), (3.72, 2.82), (2.70, 1.80), (1.68, .78), (.66, -.24), (-.36, -1.26), (-1.38, -2.28), (-2.40, -3.30), (-3.42, -4.32)]
    common = [arch_hole(arF), arch_hole(arR), ws, [(-.02, 2.345)] + bl[1:-1] + [(-.02, 2.575)], rw, rb[:1] + [(tub.L + .02, 2.29), (tub.L + .02, 2.46)] + rb[3:]]
    side_b = [v(3.40, 2.30), v(2.66, 2.30), v(2.66, 2.45), v(3.40, 2.45)]
    hl = common + [door(dF), door(dC)] + [rect(*q) for q in left] + [side_b] + [patch(tub, *q) for q in ((-1.13, 1.10, .98, .092), (-3.90, .72, .40, .10), (1.95, .72, .26, .26), (-.76, 1.60, .20, .09), (3.66, 1.60, .20, .09))]
    hr = common + [rect(*q) for q in right] + [patch(tub, *q) for q in ((.30, 1.10, 1.60, .15), (-3.90, .72, .40, .10), (1.95, .72, .26, .26))]
    # the engine lid and its louvres are at the back, flaps along the skirt
    grooves = [[(tub.L, 1.32), (tub.ux(.80, 1.0, True), 1.32), (tub.ux(.80, 1.0, True), .52), (tub.L, .52)], [v(1.55, .43), v(1.55, .88), v(.80, .88), v(.80, .43)], [v(-3.10, .43), v(-3.10, .88), v(-4.20, .88), v(-4.20, .43)]]
    shellbox(V, tub, sill, (.60, .930, .957, .984, 1.216, 1.243, 1.270, 1.31, 2.2, 2.6), hl, grooves, crown=.125, du=1.2, bend=13, nr=4, sides=(hl, hr), seg=1.6, inner_from=1.22, roof_step=(.4, 1.3), w=.009)
    # lining below the windows (the wheel arches keep the shell's own lining off the floor)
    for s, gaps in ((1, (dF, dC)), (-1, ())):
        cuts = [4.75] + [q for g in gaps for q in g] + [-4.95]
        for a, b in zip(cuts[::2], cuts[1::2]):
            low = [(a, .80)]
            for q in (zF, zR):
                if b < q < a:
                    low += [(min(a, q + .64), .80), (min(a, q + .64), 1.12), (max(b, q - .64), 1.12), (max(b, q - .64), .80)]
            low = [k for i, k in enumerate(low) if i == 0 or k != low[i - 1]] + ([(b, .80)] if low[-1] != (b, .80) else [])
            q = skin(tub.fn, [v(*k) for k in low] + [v(b, 1.24), v(a, 1.24)], "varnish_z", off=-.035, flip=True, seg=1.4, dens=.5)
            V.body(place(q, S(-1, 1, 1)) if s < 0 else q)

    def on(s, loop, **kw):
        t = Veh("t")
        t.window(tub, loop, mirror=False, seg=.8, **kw)
        for nm, it in t.nodes.items():
            V.add(nm[2:], place(it, S(-1, 1, 1)) if s < 0 else it)
    for s, row in ((1, left), (-1, right)):
        for i, q in enumerate(row):
            on(s, rect(*q), trim="alu", tw=.022, th=.008, depth=.035)
            # two sashes: the top one drops
            ym = 1.86
            a = [v(q[0] - .02, ym), v(q[1] + .02, ym)]
            p, n = ring3(tub.fn, a, -.012, 1.5, False)
            b = rail(p, n, half_round(.030, .012, 2, .012), "alu", dens=.5)
            V.body(place(b, S(-1, 1, 1)) if s < 0 else b)
    V.window(tub, ws, trim="rubber", tw=.036, th=.012, seg=.3)
    V.window(tub, rw, trim="rubber", tw=.032, th=.011, seg=.3)
    for lp, sh, wd, hh, rear in ((bl, "sheet_blind_front", 1.24, .23, False), (rb, "sheet_blind_rear", .60, .17, True)):
        V.window(tub, lp, closed=False, trim="rubber", tw=.022, th=.008, seg=.5, depth=.05) if not rear else V.window(tub, [rb[1], rb[0], rb[3], rb[2]][::-1], closed=False, trim="rubber", tw=.022, th=.008, seg=.5, depth=.05)
        yy = (lp[0][1] + lp[-1][1]) / 2
        z = float(tub._plan(tub.L if rear else 0, yy)[1])
        if rear:
            V.add("glow", place(card(wd, hh, sh, 0, .005, .60, .17), fr((0, yy, z + .045), BACK)))
        else:
            zc = float(tub._plan(.62, yy)[1])
            V.add("glow", place(card(wd, hh, sh, 0, .01, 1.24, .23), fr((0, yy, min(z, zc) - .035), FRONT)))
        V.body(box(wd + .02, hh + .06, .10, "headlining", r=.004, seg=1, at=(0, yy, (z + .125) if rear else (min(z, zc) - .125)), dens=.4))
    on(1, side_b, trim="rubber", tw=.016, th=.006, depth=.04)
    xb = float(tub._plan(uz(3.03, 2.37), 2.37)[0])
    V.add("glow", place(card(.74, .155, "sheet_blind_side", .03, .012, .74, .155), fr((xb - .038, 2.375, 3.03), (1, 0, 0))))
    V.body(box(.10, .20, .80, "headlining", r=.008, seg=1, at=(xb - .10, 2.375, 3.03), dens=.4))
    # doors
    for d, leaves in ((dF, 2), (dC, 2)):
        V.add("glass", leaf_door(V, tub, d[0], d[1], .43, dy, .07, V.body, leaves, "paint_bus_cream", low=.75))
        p, n = ring3(tub.fn, door(d), 0, .8)
        V.body(strip(p, p - n * .13, "paint", True), box(.42, .02, d[0] - d[1] - .02, "alu", r=.003, seg=1, at=(.98, .445, (d[0] + d[1]) / 2)), box(.03, .33, d[0] - d[1], "black_enamel", r=.002, seg=1, at=(.78, .62, (d[0] + d[1]) / 2), dens=.4))
    badge(V, tub, "sheet_bus_side", -1.13, 1.10, .98, .092, 1.60, .15, sides=(1,))
    badge(V, tub, "sheet_bus_side", .30, 1.10, 1.60, .15, 1.60, .15, sides=(-1,))
    badge(V, tub, "sheet_bus_no", -3.90, .72, .40, .10, .40, .10)
    badge(V, tub, "sheet_bus_crest", 1.95, .72, .26, .26, .30, .30, sides=(1,))
    badge(V, tub, "sheet_bus_crest", 1.95, .72, .26, .26, .30, .30, sides=(-1,))
    badge(V, tub, "sheet_bus_door", -.76, 1.60, .20, .09, .22, .10, sides=(1,))
    badge(V, tub, "sheet_bus_exit", 3.66, 1.60, .20, .09, .22, .10, sides=(1,))
    for lp in (arF, arR):
        V.both(wheelhouse(tub, lp, .60, lip=.035, trim="rubber"))
    V.both(underside(tub, .42, [(q - ar - .02, q + ar + .02, .60) for q in (zF, zR)]))
    # --- the face
    pz = lambda x, y, rear=False: float(tub._plan(tub.ux(x, y, rear), y)[1])
    headlamp(V, (.80, .80, pz(.80, .80) + .006), r=.095, deep=.06, n=(.12, 0, 1), segs=22)
    round_lamp(V, "amber", (.93, 1.10, pz(.93, 1.10) + .002), .045, (.35, 0, 1), h=.025, segs=14)
    V.body(place([lathe([(.155, -.02), (.155, .008), (.138, .016), (.130, .008)], "chrome", 24), lathe([(.135, .006), (0, .008)], "paint_bus_cream", 24), place(card(.186, .186, "sheet_bus_crest", 0, 0, .30, .30), T(0, .010, 0))], fr((0, 1.10, 5.097), FRONT)))
    V.both(rail(*ring3(tub.fn, [(.18, 1.10), (tub.ux(.84, 1.10), 1.10)], 0, .2, False), half_round(.035, .014, 3), "chrome", dens=.6))
    for i in range(5):
        V.both(rail(*ring3(tub.fn, [(0, .68 + .05 * i), (tub.ux(.55, .7), .68 + .05 * i)], 0, .3, False), half_round(.022, .014, 2), "chrome" if i in (0, 4) else "alu", dens=.5))
    V.both(bumper(tub, .50, 0, uz(4.55, .5), h=.17, out=.07, depth=.045, seg=.14, mat="paint_bus_band"), bumper(tub, .50, uz(-4.6, .5), tub.L, h=.17, out=.06, depth=.04, seg=.14, mat="paint_bus_band"))
    V.body(plate(fr((-.52, .50, 5.185), (-.06, 0, 1)), "sheet_plate_bus"))
    V.both(arm_mirror((1.06, 2.28, 4.80), (1.33, 1.95, 4.98), .16, .30))
    V.body(place(arm_mirror((0, 0, 0), (.18, -.10, .30), .13, .13), T(.70, 2.30, 4.90)))
    V.body(wipers(tub, [(-.62, 1.33, 20), (.38, 1.33, 20)], .52))
    # --- the tail: louvred engine lid, lamps, ladder
    zt = pz(.3, .9, True)
    V.both(spread(box(.52, .012, .022, "paint", r=.003, seg=1, dens=.5), [T(.32, y, zt - .008) @ R("x", 25) for y in np.linspace(.60, .90, 8)]))
    for y, k, r in ((1.10, "tail", .055), (.80, "amber", .045)):
        round_lamp(V, k, (.96, y, pz(.96, y, True) - .002), r, (.30, 0, -1), h=.03, segs=16)
    V.body(plate(fr((0, 1.10, pz(0, 1.10, True) - .010), BACK), "sheet_plate_bus"), place(handle(T()), fr((0, .57, zt - .004), BACK)))
    V.body(pipe([(-.50, .40, -4.0), (-.55, .33, -4.9), (-.55, .33, -5.12)], .040, "steel_dark", 8))
    ld = [tube([(-.80, .95, -5.12), (-.80, 2.62, -4.99), (-.80, 2.80, -4.70)], .014, "chrome", 5, smooth=.08, n=2), tube([(-.50, .95, -5.14), (-.50, 2.62, -5.01), (-.50, 2.80, -4.70)], .014, "chrome", 5, smooth=.08, n=2)]
    V.body(ld, spread(tube([(-.80, 0, 0), (-.50, 0, -.015)], .011, "chrome", 5), [T(0, y, -5.12 + (y - .95) * .078) for y in (1.05, 1.35, 2.20, 2.50)]))
    # roof vents and gutters
    V.body(spread(box(.44, .10, .60, "roof_paint", r=.03, seg=1), [T(0, 2.985, z) for z in (3.0, .4, -2.4)]))
    V.both(rail(*ring3(tub.fn, [v(4.55, 2.66), v(-4.65, 2.66)], 0, 3.0, False), half_round(.020, .022, 2), "paint", dens=.5))
    # --- inside
    fl = .80
    for z0, z1, w0, w1 in ((-4.90, -2.94, -1.16, 1.16), (-2.94, -1.66, -.59, .59), (-1.66, -.58, -1.16, 1.16), (-.58, .42, -1.16, .76), (.42, 2.26, -1.16, 1.16), (2.26, 3.54, -.59, .59), (3.54, 3.80, -1.16, 1.16), (3.80, 4.60, -1.12, .76), (4.60, 4.88, -1.02, 1.02)):
        V.body(box(w1 - w0, .03, z1 - z0, "tram_floor", r=.002, seg=1, at=((w0 + w1) / 2, fl - .015, (z0 + z1) / 2), dens=.6))
    for z in (zF, zR):
        V.both(box(.02, .34, 1.26, "vinyl_grey", r=.002, seg=1, at=(.585, .955, z), dens=.4), box(.60, .02, 1.26, "vinyl_grey", r=.002, seg=1, at=(.885, 1.118, z), dens=.4), *[box(.60, .34, .02, "vinyl_grey", r=.002, seg=1, at=(.885, .955, z + q), dens=.4) for q in (.62, -.62)])
    V.body(box(2.10, .50, .55, "black_enamel", r=.03, seg=1, at=(0, fl + .25, -4.62), dens=.4), box(2.0, .42, .10, "paint_bus_cream", r=.02, seg=1, at=(0, 1.08, 4.83), dens=.5), box(2.0, .04, .26, "black_enamel", r=.012, seg=1, at=(0, 1.31, 4.76), dens=.5))
    s2 = seat2(.86)
    rows_r = [1.60, .80, 0, -.80, -1.60, -3.10, -3.85]
    rows_l = [1.60, .86, -1.35, -3.10, -3.85]
    V.body(spread(s2, [T(-.70, fl, z) @ S(-1, 1, 1) for z in rows_r] + [T(.70, fl, z) for z in rows_l]))
    V.body(spread(s2, [T(sx * .70, fl + .32, zR - .12) @ S(sx, 1, 1) for sx in (1, -1)]), box(2.1, .12, .44, "vinyl_green", r=.03, seg=1, at=(0, fl + .56, -4.56), dens=.5), box(2.1, .50, .08, "vinyl_green", r=.03, seg=1, at=(0, fl + .86, -4.80), dens=.5))
    for z in rows_r:
        V.seat("rider", -.70, fl + .47, z + .2)
    for z in rows_l:
        V.seat("rider", .70, fl + .47, z + .2)
    # driver, right-hand side, behind a rail
    dx = -.62
    V.body(place([box(.48, .12, .46, "vinyl_black", r=.03, seg=1, at=(0, .46, .10), dens=.6), box(.46, .46, .09, "vinyl_black", r=.03, seg=1, at=(0, .74, -.15), dens=.6), box(.26, .40, .28, "black_enamel", r=.02, seg=1, at=(0, .20, .06), dens=.4)], T(dx, fl, 3.86)))
    V.seat("driver", dx, fl + .53, 3.94)
    steering(V, (dx, 1.52, 4.46), r=.255, tilt=66, foot=(dx, fl, 4.74), spokes=3, rim=.013)
    for i, (x, r) in enumerate(((0, .060), (-.15, .036), (.15, .036))):
        V.body(dial(fr((dx + x, 1.385, 4.648), (0, .5, -1)), "sheet_dials", .1 * i, 0, r))
    V.body(tube([(dx + .34, fl, 4.35), (dx + .36, 1.35, 4.15)], .012, "steel_dark", 6), lathe([(0, -.026), (.026, 0), (0, .026)], "black_plastic", 8).move(dx + .36, 1.37, 4.145),
           tube([(-1.12, fl, 3.52), (-1.12, 1.75, 3.52), (-.18, 1.75, 3.52), (-.18, fl, 3.52)], .016, "chrome", 6, smooth=.05, n=2), tube([(-1.12, 1.35, 3.52), (-.18, 1.35, 3.52)], .013, "chrome", 5), box(.92, .50, .012, "varnish_x", r=.002, seg=1, at=(-.65, 1.08, 3.52), dens=.5))
    # the conductor's stand behind the centre door
    V.body(tube([(1.08, 1.70, -.68), (.42, 1.70, -.68), (.42, fl, -.68)], .016, "chrome", 6, smooth=.05, n=2), box(.62, .46, .014, "varnish_x", r=.002, seg=1, at=(.74, 1.20, -.68), dens=.5), box(.34, .05, .24, "varnish_x", r=.01, seg=1, at=(.90, 1.46, -.80), dens=.6),
           box(.16, .10, .12, "vinyl_tan", r=.012, seg=1, at=(.90, 1.535, -.80), dens=.8))
    V.seat("conductor", .74, fl + .85, -.86)
    # grab poles, hand rails, straps, lamps
    V.body(spread(tube([(0, fl, 0), (0, 2.62, 0)], .016, "chrome", 6, dens=.6), [T(.52, 0, z) for z in (3.66, .56, -.60)] + [T(-.24, 0, 2.2)]))
    V.both(tube([(.40, 2.42, 3.4), (.40, 2.42, -4.3)], .014, "chrome", 6, dens=.6))
    st = place(pull(), T(0, 2.42, 0) @ R("y", 90))
    V.body(spread(st, [T(sx * .40, 0, z) for z in np.arange(3.1, -4.1, -.55) for sx in (1, -1)]))
    lg = lathe([(0, -.055), (.05, -.045), (.095, -.01), (.10, 0)], "interior_lamp", 14)
    lr = lathe([(.10, 0), (.104, -.012), (.125, -.004), (.125, .02)], "chrome", 14)
    zl = (3.6, 1.8, 0, -1.8, -3.6)
    V.add("glow", spread(lg, [T(0, 2.925, z) for z in zl]))
    V.body(spread(lr, [T(0, 2.925, z) for z in zl]))
    # beneath
    V.both(box(.08, .16, 9.0, "chassis", r=.004, seg=1, at=(.42, .52, 0), dens=.3))
    V.body(box(.70, .40, .9, "chassis", r=.03, seg=1, at=(0, .52, -4.2), dens=.3), tube([(-.9, .50, zR), (.9, .50, zR)], .06, "chassis", 8, dens=.3), tube([(-.95, .50, zF), (.95, .50, zF)], .045, "chassis", 8, dens=.3),
           place(lathe([(.10, -.16), (.19, 0), (.10, .16)], "chassis", 12, dens=.3), T(0, .50, zR), R("z", 90)))
    f = truck_wheel(.50, .235, .275, "paint_bus_cream", segs=24, nuts=8)
    r = truck_wheel(.50, .235, .275, "paint_bus_cream", dual=.29, segs=24, nuts=8, front=False)
    put_wheels(V, f, {"fl": (1.02, .50, zF), "fr": (-1.02, .50, zF)})
    put_wheels(V, r, {"rl": (.92, .50, zR), "rr": (-.92, .50, zR)})
    return V


@vehicle("tram")
def tram(cache):
    V = Veh("tram")

    def livery(n, var):
        c = n.mix(CREAM, MAROON, n.ss(n.y, 1.075, 1.080) * n.ss(n.y, 1.375, 1.370))
        return n.mix(c, "#3a3432", n.ss(n.y, .665, .660))
    paintwork("tram", livery, dirt=.8, chips=.5, rust=.2, low=.55, high=1.5, rivets=((.74, 1.02, 1.43, 2.56), .085))
    paintwork("tram_band", lambda n, var: MAROON, dirt=.6, chips=.4, rust=.1, low=.6, high=1.4)
    paintwork("tram_cream", lambda n, var: CREAM, dirt=.6, chips=.4, rust=.15, low=.6, high=1.4)
    paintwork("tram_roof", lambda n, var: "#6d6a62", dirt=.7, chips=.3, rust=.25, low=2.0, high=3.9, gloss=(.4, .65))
    use("tram")
    SURF["roof_paint"] = SURF["paint_tram_roof"]
    pr.word_sheet(cache, "tram_no", [("6142", .25, .07, .105, "#efe6c8", "sans", {"spacing": 1.12})], .50, .14, scheme="tram_band")
    pr.word_sheet(cache, "tram_crest", [lambda a: crest(a, .15, .15, .135, "#7d2323")], .30, .30, scheme="tram_cream")
    blind(cache, "blind_tram", [("新 橋", .36, .11, .150, "#1c1b19", "fat", {"fit": .56})], .72, .22)
    blind(cache, "blind_route", [("1", .14, .14, .21, "#f4ead0", "sans")], .28, .28, dark=True)
    pr.word_sheet(cache, "tram_ads", [lambda a: a.rect(0, 0, 2.4, .28, "#d8cfb4"),
                                      lambda a: a.rect(.01, .01, .59, .27, "#b23a26"), ("千鳥ラムネ", .30, .15, .085, "#f4ead0", "fat", {"fit": .50}), ("つめたい一本", .30, .055, .040, "#f4ead0", "jp"),
                                      lambda a: a.rect(.61, .01, 1.19, .27, "#25486a"), ("月見交通", .90, .165, .080, "#f4ead0", "fat", {"fit": .50}), ("お帰りは月のタクシー", .90, .06, .036, "#f2c14e", "jp", {"fit": .52}),
                                      lambda a: a.rect(1.21, .01, 1.79, .27, "#e8dcae"), ("魚辰", 1.38, .14, .120, "#1d2b2a", "fat"), ("築地 場外", 1.64, .14, .045, "#8f1f16", "jp"),
                                      lambda a: a.rect(1.81, .01, 2.39, .27, "#2f5a45"), ("まつや豆腐店", 2.10, .165, .070, "#f4ead0", "fat", {"fit": .52}), ("新橋駅前", 2.10, .06, .040, "#f4ead0", "jp")], 2.40, .28, base="#d8cfb4", px=2048)

    def ol(z, w, rf=.42, bow=.20):
        return outline(z, -z, w, w, w, rf, rf, bow, bow, zm=0)
    tub = Tub([(.60, ol(6.10, 1.075)), (1.00, ol(6.15, 1.10)), (1.42, ol(6.15, 1.10)), (2.00, ol(6.10, 1.095)), (2.55, ol(6.02, 1.085)), (2.80, ol(5.98, 1.08))],
              3.02, r=.26, turn=72, ref=1.2, relief=lambda x, y, z: .009 * (bump(y, 1.077, .013) + bump(y, 1.373, .013)))
    uz, L = tub.uz, tub.L
    v = lambda z, y: (uz(z, y), y)

    def turn(*items):
        items = flat(list(items))
        V.body(items, dups(items, R("y", 180)))

    def win(loop, closed=True, glass=True, **kw):
        t = Veh("t")
        t.window(tub, loop, closed=closed, mirror=False, glass=glass, **kw)
        turn(t.nodes["t_body"])
        if glass:
            g = t.nodes["t_glass"]
            V.add("glass", g, dups(g, R("y", 180)))
    sill = .62
    # ends: three windows, the middle one across the centre line
    uC, uD, uE = .37, .46, tub.ux(1.045, 2.0)
    yb, yt = 1.52, 2.36
    dF, dC = (5.06, 4.18), (.50, -.46)
    dy = 2.44
    door = lambda d: [v(d[0], .66), v(d[1], .66), v(d[1], dy), v(d[0], dy)]
    side = [(3.94, 3.12), (3.02, 2.20), (2.10, 1.28), (1.18, .70), (-.66, -1.40), (-1.50, -2.24), (-2.34, -3.08), (-3.18, -3.92), (-4.02, -4.76), (-4.86, -5.30)]
    rect = lambda a, b: rounded([v(a, yb), v(b, yb), v(b, yt), v(a, yt)], .05, 2)
    cen = [(0, yb), (uC - .05, yb), (uC, yb + .05), (uC, yt - .05), (uC - .05, yt), (0, yt)]
    cor = rounded([(uD, yb), (uE, yb), (uE, yt), (uD, yt)], .05, 2)
    us = tub.columns(1.5, 14)
    cor, cen = bent(cor, us), bent(cen, us, False)
    bk = lambda q: [(L - a, b) for a, b in q][::-1]
    bl = bent([(0, 2.50), (.37, 2.50), (.37, 2.72), (0, 2.72)], us, False)
    holes = [[(-.02, yb)] + cen[1:-1] + [(-.02, yt)], cor, bk([(-.02, yb)] + cen[1:-1] + [(-.02, yt)]), bk(cor), [(-.02, 2.50)] + bl[1:-1] + [(-.02, 2.72)], bk([(-.02, 2.50)] + bl[1:-1] + [(-.02, 2.72)]), door(dF), door(dC)] + [rect(*q) for q in side] + [patch(tub, 2.60, 1.225, .50, .14), patch(tub, -3.10, .86, .26, .26)]
    shellbox(V, tub, sill, (.80, 1.050, 1.077, 1.104, 1.346, 1.373, 1.400, 1.45, 2.46, 2.75), holes, [], crown=.13, du=1.5, bend=14, nr=4, turn_half=True, seg=1.7, inner_from=1.44, roof_step=(.4, 1.7), inner="headlining")
    for q in side:
        win(rect(*q), trim="varnish_z", tw=.026, th=.007, depth=.04, seg=.9)
        p, n = ring3(tub.fn, [v(q[0] - .02, 1.98), v(q[1] + .02, 1.98)], -.014, 1.5, False)
        turn(rail(p, n, half_round(.032, .012, 2, .012), "varnish_z", dens=.5))
    win(cor, trim="varnish_y", tw=.026, th=.007, depth=.04, seg=.4)
    win(cen, closed=False, trim="varnish_x", tw=.026, th=.007, depth=.04, seg=.4)
    win(bk(cen), closed=False, trim="varnish_x", tw=.026, th=.007, depth=.04, seg=.4)
    win(bk(cor), trim="varnish_y", tw=.026, th=.007, depth=.04, seg=.4)
    for q in (bl, bk(bl)):
        win(q, closed=False, trim="paint_tram_cream", tw=.022, th=.008, depth=.05, seg=.5)
    zb = float(tub._plan(.36, 2.61)[1]) - .03
    for s, n in ((1, FRONT), (-1, BACK)):
        V.add("glow", place(card(.72, .21, "sheet_blind_tram", 0, .005, .72, .21), fr((0, 2.61, s * zb), n)))
    turn(box(.80, .28, .14, "headlining", r=.01, seg=1, at=(0, 2.61, zb - .10), dens=.4))
    # doors: two folding leaves, a step inside
    g = leaf_door(V, tub, dF[0], dF[1], .66, dy, .06, turn, 2, "paint_tram_cream", low=.80) + leaf_door(V, tub, dC[0], dC[1], .66, dy, .06, turn, 2, "paint_tram_cream", low=.80)
    V.add("glass", g, dups(g, R("y", 180)))
    for d in (dF, dC):
        p, n = ring3(tub.fn, door(d), 0, .8)
        turn(strip(p, p - n * .13, "paint", True), box(.34, .02, d[0] - d[1] - .02, "alu", r=.003, seg=1, at=(.90, .675, (d[0] + d[1]) / 2), dens=.7), box(.22, .035, d[0] - d[1] - .10, "tram_floor", r=.006, seg=1, at=(1.10, .43, (d[0] + d[1]) / 2)),
             *[box(.02, .26, .04, "chassis", r=.003, seg=1, at=(1.04, .55, z), dens=.4) for z in (d[0] - .1, d[1] + .1)],
             tube([(1.10, 1.45, d[1] - .09), (1.145, 1.48, d[1] - .09), (1.145, 2.20, d[1] - .09), (1.10, 2.23, d[1] - .09)], .012, "brass", 6))
    # number and crest: once on this side, turned round for the other
    t = Veh("t")
    badge(t, tub, "sheet_tram_no", 2.60, 1.225, .50, .14, .50, .14, sides=(1,))
    badge(t, tub, "sheet_tram_crest", -3.10, .86, .26, .26, .30, .30, sides=(1,))
    turn(t.nodes["t_body"])
    ze = 6.155
    turn(place(card(.44, .123, "sheet_tram_no", 0, 0, .50, .14), fr((0, 1.225, ze + .008), FRONT)))
    # end fittings: one headlamp under the glass, red lamps, a buffer beam and the lifeguard
    M = (0, .87, 6.135)
    headlamp(V, (0, .87, M[2] + .035), r=.105, deep=.07, mirror=False, segs=24, rim="paint_tram_cream")
    V.body(place([lathe([(.126, -.07), (.125, .004), (.116, .014), (.106, .012), (.103, -.004)], "paint_tram_cream", 24), lathe([(.104, 0), (.08, .01), (.045, .018), (0, .021)], "reflector", 20)], fr((0, .87, -M[2] - .035), BACK)))
    pz = lambda x, y: float(tub._plan(tub.ux(x, y), y)[1])
    x = .68
    for s in (1, -1):
        z = pz(x, .87) + .002
        if s < 0:
            round_lamp(V, "tail", (x, .87, -z), .046, (.12, 0, -1), h=.024, segs=16)
            round_lamp(V, "amber", (x + .14, .87, -pz(x + .14, .87)), .036, (.25, 0, -1), h=.02, segs=14)
        else:
            for a, r in ((x, .046), (x + .14, .036)):
                q = place([lathe([(r * 1.25, -.02), (r * 1.22, .004), (r * 1.05, .009), (r * .98, 0)], "chrome", 16), lathe([(r, -.002), (r * .7, .018), (0, .022)], "vinyl_red", 14)], fr((a, .87, pz(a, .87) + .002), (.12, 0, 1)))
                V.both(q)
    turn(box(1.30, .14, .10, "chassis", r=.02, seg=1, at=(0, .56, 6.10), dens=.5), box(.20, .16, .16, "steel_dark", r=.02, seg=1, at=(0, .52, 6.18), dens=.6),
         box(1.80, .04, .05, "steel_dark", r=.006, seg=1, at=(0, .34, 5.92)), box(1.80, .04, .05, "steel_dark", r=.006, seg=1, at=(0, .14, 5.92)), spread(box(.045, .24, .02, "steel_dark", r=.004, seg=1), [T(-.85 + .17 * i, .24, 5.93) for i in range(11)]),
         *[tube([(q, .55, 5.70), (q, .16, 5.90)], .02, "chassis", 6, dens=.4) for q in (-.7, .7)])
    turn(wipers(tub, [(-.18, 2.33, 158)], .46))
    # route number in its box on the roof edge
    V.body(*[place([box(.34, .34, .12, "black_enamel", r=.015, seg=1)], T(0, 3.24, s * 5.50)) for s in (1, -1)])
    for s, n in ((1, FRONT), (-1, BACK)):
        V.add("glow", place(card(.28, .28, "sheet_blind_route"), fr((0, 3.24, s * 5.5615), n)))
    # --- roof: boards, vents, resistor boxes and the bow collector
    V.both(rail(*ring3(tub.fn, [v(5.5, 2.80), v(-5.5, 2.80)], 0, 3.7, False), half_round(.022, .024, 2), "paint", dens=.5))
    vent = [box(.30, .12, .46, "roof_paint", r=.03, seg=1, at=(0, .05, 0)), box(.33, .02, .50, "roof_paint", r=.006, seg=1, at=(0, .115, 0))]
    V.body(spread(vent, [T(sx * .52, 3.10, z) for z in (4.0, 2.4, -2.4, -4.0) for sx in (1, -1)]))
    V.both(box(.06, .06, 3.6, "varnish_z", r=.008, seg=1, at=(.32, 3.20, 0)), spread(box(.05, .08, .05, "steel_dark", r=.004, seg=1), [T(.32, 3.14, z) for z in (1.7, .6, -.6, -1.7)]))
    V.body(spread(box(.80, .025, .16, "bed_boards", r=.004, seg=1), [T(0, 3.24, z) for z in (1.6, 1.42, -1.42, -1.6)]))
    ins = lathe([(.045, 0), (.03, .02), (.05, .035), (.03, .05), (.05, .065), (.025, .08), (0, .08)], "cream_plastic", 10)
    V.body(spread(ins, [T(sx * .36, 3.24, z) for sx in (1, -1) for z in (.45, -.45)]))
    base = (0, 3.36, 0)
    a = math.radians(38)
    ln = 2.90
    tipy, tipz = 3.36 + ln * math.sin(a), -ln * math.cos(a)
    bow = [tube([(-.44, 3.36, 0), (.44, 3.36, 0)], .028, "steel_dark", 8), tube([(-.40, 3.36, 0), (-.52, tipy - .12, tipz + .16), (-.62, tipy, tipz), (.62, tipy, tipz), (.52, tipy - .12, tipz + .16), (.40, 3.36, 0)], .018, "steel_dark", 7, smooth=.12, n=3),
           tube([(-.45, 3.36 + (tipy - 3.36) * .5, tipz * .5), (.45, 3.36 + (tipy - 3.36) * .5, tipz * .5)], .013, "steel_dark", 6), tube([(-.58, tipy + .02, tipz), (.58, tipy + .02, tipz)], .014, "bronze", 6),
           *[tube([(s * .42, 3.36 + (tipy - 3.36) * .06, tipz * .06), (-s * .45, 3.36 + (tipy - 3.36) * .5, tipz * .5)], .009, "steel_dark", 5) for s in (1, -1)]]
    V.add("bow", bow)
    V.pivot("bow", base)
    V.facts["bow"] = {"axis": [1, 0, 0], "built_at_degrees": 38, "length": ln, "contact_height": round(tipy, 3)}
    V.both(box(.10, .05, 1.10, "steel_dark", r=.01, seg=1, at=(.40, 3.335, 0)), tube([(.30, 3.36, .10), (.30, 3.40, .50)], .03, "steel_dark", 8))
    V.body(tube([(.25, 3.36, -.1), (.30, 3.10, -2.0), (.30, 3.13, -5.3), (.40, 2.70, -6.10)], .008, "rope", 5, smooth=.3, n=2, dens=.6))
    # --- inside: long seats, varnish, straps
    fl = .84
    V.body(box(2.04, .03, 11.0, "tram_floor", r=.002, seg=1, at=(0, fl - .015, 0), dens=.6), box(1.5, .03, .55, "tram_floor", r=.002, seg=1, at=(0, fl - .015, 5.72), dens=.6), box(1.5, .03, .55, "tram_floor", r=.002, seg=1, at=(0, fl - .015, -5.72), dens=.6))
    for a0, a1 in ((5.95, 5.10), (4.14, .54), (-.50, -5.95)):
        lw = [v(a0, fl), v(a1, fl), v(a1, 1.46), v(a0, 1.46)]
        turn(skin(tub.fn, lw, "varnish_z", off=-.035, flip=True, seg=1.5, dens=.5))
    turn(skin(tub.fn, [(0, fl), (uz(5.96, 1.2), fl), (uz(5.96, 1.2), 1.46), (0, 1.46)], "varnish_x", off=-.035, flip=True, seg=.5, dens=.5))
    for a0, a1 in ((3.98, .66), (-.62, -4.0)):
        m, ll = (a0 + a1) / 2, a0 - a1
        turn(box(.44, .13, ll, "moquette", r=.035, seg=1, cut=1.2, at=(.80, fl + .40, m)), place(box(ll, .42, .08, "moquette", r=.03, seg=1, cut=1.2), T(1.00, fl + .66, m), R("y", -90), R("x", -6)), box(.38, .33, ll, "varnish_z", r=.004, seg=1, at=(.82, fl + .17, m), dens=.5),
             *[tube([(.60, fl, z), (.60, 2.70, z)], .016, "brass", 6, dens=.6) for z in (a0 + .02, a1 - .02)], *[tube([(.60, fl + .72, z), (1.02, fl + .72, z)], .013, "brass", 5) for z in (a0 + .02, a1 - .02)])
        for i in range(5):
            for s in (1, -1):
                V.seat("rider", .80 * s, fl + .48, s * (a0 - .4 - i * .62))
    turn(tube([(.52, 2.52, 4.0), (.52, 2.52, -4.0)], .014, "brass", 6, dens=.6))
    st = place(pull(), T(.52, 2.52, 0) @ R("y", 90))
    q = spread(st, [T(0, 0, z) for z in np.arange(3.7, -3.9, -.5)])
    V.body(q, dups(q, R("y", 180)))
    for i in range(4):
        turn(place(card(.60, .28, "sheet_tram_ads", .6 * i, 0, .60, .28), fr((.985, 2.60, 2.7 - i * 1.7), (-1, -.35, 0))))
    lg = lathe([(0, -.075), (.05, -.062), (.085, -.02), (.080, 0)], "interior_lamp", 14)
    lr = lathe([(.080, 0), (.092, -.01), (.120, 0), (.125, .03)], "brass", 14)
    zl = (4.6, 2.76, .92, -.92, -2.76, -4.6)
    V.add("glow", spread(lg, [T(0, 3.085, z) for z in zl]))
    V.body(spread(lr, [T(0, 3.085, z) for z in zl]))
    # a driver's stand at each end: controller, brake, bell pedal
    ctl = [lathe([(.17, 0), (.17, .80), (.18, .82), (.18, .88), (.15, .90), (0, .90)], "black_enamel", 18), lathe([(.03, .90), (.03, .95), (0, .95)], "brass", 10), tube([(-.04, .955, 0), (.17, .955, .02)], .012, "brass", 7), lathe([(0, 0), (.02, .01), (.018, .07), (0, .08)], "varnish_y", 8).move(.17, .955, .02)]
    brk = [tube([(0, 0, 0), (0, .98, 0)], .026, "steel_dark", 10), tube([(0, .99, 0), (.24, 1.0, .02)], .014, "brass", 7), lathe([(0, 0), (.02, .01), (.018, .09), (0, .10)], "varnish_y", 8).move(.24, 1.0, .02)]
    turn(place(ctl, T(.28, fl, 5.66)), place(brk, T(-.34, fl, 5.62), R("y", 150)), place(lathe([(.05, 0), (.045, .02), (0, .025)], "brass", 12), T(-.05, fl, 5.40)),
         tube([(-.95, 1.78, 5.05), (.40, 1.78, 5.05), (.40, fl, 5.05)], .015, "brass", 6, smooth=.05, n=2))
    V.seat("driver", 0, fl + .92, 5.20)
    V.facts["seats"][-1]["stands"] = True
    # --- under the floor
    turn(skin(lambda a, b: np.stack([a, np.full(np.shape(a), .64), b], axis=-1), [(0, -6.0), (.98, -5.6), (.98, 5.6), (0, 6.0)], "under", seg=6, dens=.3))
    V.both(box(.10, .16, 11.0, "chassis", r=.004, seg=1, at=(.86, .60, 0), dens=.3), box(.04, .18, 1.7, "chassis", r=.004, seg=1, at=(1.00, .53, 1.45), dens=.4))
    V.body(box(.60, .34, 1.10, "chassis", r=.02, seg=1, at=(.50, .44, -1.2), dens=.4), box(.50, .30, .80, "chassis", r=.02, seg=1, at=(-.55, .46, -.9), dens=.4), place(lathe([(0, -.55), (.16, -.52), (.18, -.45), (.18, .45), (.16, .52), (0, .55)], "chassis", 14, dens=.4), T(-.50, .42, .95), R("x", 90)))
    bz, wb, rw, gg = 3.15, .735, .33, 1.372 / 2
    fx = gg + .20
    bog = []
    for s in (1, -1):
        X = S(s, 1, 1)
        bog += place([box(.07, .13, 2.05, "steel_dark", r=.012, seg=1, at=(fx, .50, 0), dens=.7), *[box(.16, .20, .20, "steel_dark", r=.02, seg=1, at=(fx, .35, z), dens=.8) for z in (wb, -wb)], *[place(lathe([(.08, 0), (.08, .02), (.05, .035), (0, .04)], "steel_dark", 12), T(fx + .08, .33, z), R("z", -90)) for z in (wb, -wb)],
                      *[tube([(fx + .055 * math.cos(k * 1.6), .37 + .010 * k, z + .055 * math.sin(k * 1.6)) for k in range(12)], .011, "steel_dark", 3, dens=.4) for z in (.30, -.30)], box(.12, .04, .84, "steel_dark", r=.01, seg=1, at=(fx, .34, 0)),
                      *[box(.09, .26, .06, "steel_dark", r=.012, seg=1, at=(gg, .34, z), dens=.6) for z in (wb + .37, wb - .37, -wb + .37, -wb - .37)], tube([(gg, .20, wb + .42), (gg, .20, -wb - .42)], .016, "steel_dark", 6)], X)
    bog += [box(1.70, .14, .26, "chassis", r=.02, seg=1, at=(0, .48, 0), dens=.4), box(1.62, .10, .08, "chassis", r=.01, seg=1, at=(0, .50, 1.0), dens=.4), box(1.62, .10, .08, "chassis", r=.01, seg=1, at=(0, .50, -1.0), dens=.4),
            *[place(lathe([(0, -.24), (.17, -.22), (.18, 0), (.17, .22), (0, .24)], "chassis", 12, dens=.4), T(.05, .38, z), R("z", 90)) for z in (.38, -.38)]]
    V.add("bogie_f", place(bog, T(0, 0, bz)))
    V.add("bogie_r", dups(bog, T(0, 0, -bz)))
    V.pivot("bogie_f", (0, .50, bz))
    V.pivot("bogie_r", (0, .50, -bz))
    wh = lathe([(rw - .06, -.045), (rw + .026, -.040), (rw + .024, -.020), (rw + .002, -.008), (rw - .004, .062), (rw - .050, .064), (rw - .058, .030), (.12, .012), (.10, .060), (.055, .066)], "steel_dark", 20)
    bkw = lathe([(.05, -.030), (.12, -.025), (rw - .06, -.045)], "chassis", 12, dens=.4)
    ax = [place([wh, bkw], T(s * gg, 0, 0), S(s, 1, 1), AX) for s in (1, -1)] + [tube([(-gg - .16, 0, 0), (gg + .16, 0, 0)], .055, "chassis", 10, dens=.4), place(lathe([(0, -.05), (.20, -.045), (.20, .045), (0, .05)], "chassis", 16, dens=.4), T(-.38, 0, 0), R("z", 90))]
    ax = flat(ax)
    first = True
    for nm, z in (("wheel_f1", bz + wb), ("wheel_f2", bz - wb), ("wheel_r1", -bz + wb), ("wheel_r2", -bz - wb)):
        V.add(nm, place(ax, T(0, rw, z)) if first else dups(ax, T(0, rw, z)))
        V.pivot(nm, (0, rw, z))
        first = False
    return V
