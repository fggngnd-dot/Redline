"""The two saloons: a small taxi and a large hire car.

Sizes follow the real cars of the class. Small: Nissan's published figures for a 1965
1200 saloon (3995 x 1490 x 1440, wheelbase 2380, tread 1206/1198, 5.60-13 tyres). Large:
Toyota's for its 1962 saloon (4610 x 1695 x 1460, wheelbase 2690, 7.00-13). The shapes,
grilles and badges are our own.
"""
import numpy as np

import tv_print as pr
from tv_geo import R, S, T, fillet, lathe, place
from tv_kit import vehicle
from tv_parts import (BACK, FRONT, Veh, arch_hole, badge, patch, arch_line, bar_lamp, bench, bumper, car_wheel, card, dial, fender_mirror, fr,
                      handle, headlamp, pipe, plate, put_wheels, round_lamp, steering, underside, wheelhouse, wipers)
from tv_shell import box, Cap, Tub, bump, curve, grid_pts, half_round, outline, rail, ring3, rounded, skin, step, strip
from tv_surface import SURF, paintwork, sheet_glow, use


def saloon(V, P):
    """The parts every three-box saloon shares. P: its measurements."""
    zf, zr = P["zf"], P["zr"]
    low = Tub(P["levels"], P["shoulder"], r=P.get("r", 0.05), turn=P.get("turn", 72), relief=P.get("relief"), ref=P.get("ref", 0.6))
    sill = P["sill"]
    us = low.columns(0.095, 9)
    za, zb, ya, ra = *P["axles"], P["arch_y"], P["arch_r"]
    rb = P.get("arch_rr", ra)
    archs = [arch_line(low, z, ya, r, sill) for z, r in ((za, ra), (zb, rb))]
    # --- glasshouse
    H = P["house"]
    hy0, hy1 = H["y0"], H["y1"]
    b, t = outline(**H["base"]), outline(**H["top"])
    house = Tub([(hy0, b), ((hy0 + hy1) / 2, (b + t) / 2 * [1 + H.get("bulge", 0.012), 1.0]), (hy1, t)],
                H["edge"], r=H.get("r", 0.05), turn=H.get("turn", 74), ref=hy0 + 0.1)
    # --- lower body
    d0, d1, d2 = P["doors"]  # front edge, middle, rear edge at the belt

    def vb(z, y):
        return low.uz(z, y), y

    def top(z):
        u = low.uz(z, 0.8 * hy0)
        return u, float(low.vtop(u))
    yb = sill + 0.045
    rear = [top(d2)] + [vb(z, y) for z, y in P["door_rear"]]
    g = [[top(d0), vb(d0, 0.62), vb(d0, yb)], [vb(d0, yb), vb(d1, yb), (rear[-1][0], yb)], [top(d1), vb(d1, 0.6), vb(d1, yb)], rear]
    holes = [arch_hole(a) for a in archs] + P["holes"](low) + [patch(low, *q) for q in P["signs"]]
    loop = low.shell_loop(lambda z: np.full(np.shape(z), sill), us)
    V.both(skin(low.fn, loop, "paint", holes=holes, grooves=g, pts=low.lattice(us, P["rows"], 3), w=0.0075, depth=0.012, seg=0.115))
    xin = P["halftrack"] - P["tyre_w"] * 0.5 - 0.07
    for a in archs:
        V.both(wheelhouse(low, a, xin))
    V.both(underside(low, sill + 0.012, [(z - r - 0.01, z + r + 0.01, xin) for z, r in ((za, ra), (zb, rb))]))
    e = low.fn(np.array(us), np.full(len(us), sill))
    V.both(strip(e, e * [0.95, 1, 0.985] + [0, 0.012, 0], "under", flip=True, dens=0.3))
    # --- bonnet and boot
    cap = Cap(low, us, extra=P["crown"], ring=0.05)
    cap.relief = P.get("cap_relief")
    hb = house._plan(np.linspace(0, house.L, 50), np.full(50, hy0 + 0.03)) * [0.955, 0.985]
    hb[0, 0] = hb[-1, 0] = 0
    notch = [(float(x), float(-z)) for x, z in hb][::-1]
    V.both(skin(cap.fn, cap.loop() + notch, "paint", grooves=P["lids"], pts=grid_pts(0.0, 0.8, -zf, -zr, 0.10, 0.13), w=0.0075, depth=0.012, seg=0.115, clear=0.025))
    # --- glasshouse skin
    hu = house.columns(0.16, 11)
    k = house.knots
    uA, uC = k[1] + (k[2] - k[1]) * H["a"], k[3] + (k[4] - k[3]) * H["c"]
    y0, y1 = H["glass"]
    ws = fillet([(0, y0), (uA, y0), (uA, y1), (0, y1)], 0.03, 3)
    rw = fillet([(house.L, y1), (uC, y1), (uC, y0 + 0.02), (house.L, y0 + 0.02)], 0.03, 3)
    s0 = uA + H["pillar"]
    yy0, yy1 = y0 + 0.012, y1
    f0, f1 = (lambda y: house.uz(d1 + 0.03, y)), (lambda y: house.uz(d1 - 0.03, y))
    w1 = rounded([(s0, yy0), (f0(yy0), yy0), (f0(yy1), yy1), (s0, yy1)], 0.018, 2)
    qr = [(house.uz(z, y), y) for z, y in H["quarter"]]
    w2 = rounded([(f1(yy0), yy0)] + qr + [(f1(yy1), yy1)], [0.018] + [0.03] * len(qr) + [0.018], 3)
    cut = [[(-0.02, ws[0][1])] + ws[1:-1] + [(-0.02, ws[-1][1])], [(house.L + 0.02, rw[0][1])] + rw[1:-1] + [(house.L + 0.02, rw[-1][1])], w1, w2]
    grooves = [[((f0(hy0) + f1(hy0)) / 2, hy0), ((f0(y1) + f1(y1)) / 2, y1 + 0.022)],
               [(s0 - 0.020, hy0), (s0 - 0.020, y1 + 0.022), (qr[-1][0] + 0.01, y1 + 0.022), (qr[-2][0] + 0.028, qr[-2][1] + 0.01), (qr[0][0] + 0.028, hy0)]]
    hl = house.shell_loop(hy0 - 0.02, hu)
    V.both(skin(house.fn, hl, "roof_paint", holes=cut, grooves=grooves, pts=house.lattice(hu, list(np.linspace(hy0, hy1, 6)), 4), w=0.006, depth=0.010, seg=0.09, clear=0.016))
    V.both(skin(house.fn, hl, "headlining", holes=cut, off=-0.03, flip=True, seg=0.16, pts=house.lattice(hu[::2], [], 2), dens=0.5))
    roof = Cap(house, hu, extra=H["crown"], ring=0.05)
    V.both(skin(roof.fn, roof.loop(), "roof_paint", pts=grid_pts(0, 0.8, -1.5, 1.8, 0.15, 0.2), seg=0.1))
    V.both(skin(roof.fn, roof.loop(), "headlining", pts=grid_pts(0, 0.8, -1.5, 1.8, 0.3, 0.4), off=-0.03, flip=True, seg=0.2, dens=0.5))
    V.window(house, ws, closed=False, tw=0.026, th=0.010, frame="roof_paint")
    V.window(house, rw, closed=False, tw=0.024, th=0.009, frame="roof_paint")
    for w in (w1, w2):
        V.window(house, w, tw=0.014, th=0.006, frame="roof_paint")
    # quarter-light post
    vent = H["vent"]
    p, n = ring3(house.fn, [(house.uz(vent, yy0), yy0), (house.uz(vent - 0.045, yy1), yy1)], -0.006, 0.2, False)
    V.both(rail(p, n, half_round(0.016, 0.012, 2, 0.012), "chrome", dens=0.5))
    # rain gutter
    gp = [(u, float(house.vfil(u)) + 0.012) for u in hu if s0 - 0.06 < u < uC + 0.02]
    p, n = ring3(house.fn, gp, 0.0, 9, False)
    V.both(rail(p, n, [(-0.006, 0), (-0.006, 0.013), (0.004, 0.013), (0.006, 0.0)], "chrome", dens=0.5))
    # --- the cabin
    fl = sill + 0.10
    cz0, cz1 = H["base"]["zf"] - 0.02, H["base"]["zr"] + 0.10
    wi = H["base"]["wm"] - 0.03
    u0 = low.uz(cz0, 0.6)
    uw = low.uz(zb + rb + 0.03, 0.6)
    door = [(u0, fl), (uw, fl), (uw, float(low.vfil(uw)) + 0.02), (u0, float(low.vfil(u0)) + 0.02)]
    V.both(skin(low.fn, door, P["trim"], off=-0.055, flip=True, pts=[(u, y) for u in np.linspace(u0, uw, 8)[1:-1] for y in (0.5, 0.68)], seg=0.3, dens=0.6))
    V.both(box(0.09, 0.02, cz0 - cz1, P["trim"], r=0.008, seg=1, cut=9, dens=0.5, at=(wi - 0.025, hy0 + 0.012, (cz0 + cz1) / 2)),
           box(0.02, hy0 - ya - rb - 0.02, zb + rb + 0.06 - cz1, P["trim"], r=0.005, seg=1, cut=9, dens=0.5, at=(P["floor_w"] - 0.02, (hy0 + ya + rb + 0.02) / 2, (zb + rb + 0.06 + cz1) / 2)))
    fw, zm, zl = P["floor_w"], (cz0 + cz1) / 2, cz0 - cz1
    V.body(box(2 * fw, 0.03, zl + 0.1, "floor_rubber", r=0.004, seg=1, cut=9, dens=0.6, at=(0, fl, zm)),
           box(0.24, 0.12, zl - 0.2, "floor_rubber", r=0.05, seg=2, cut=9, dens=0.5, at=(0, fl + 0.03, zm)),
           box(2 * fw, hy0 - fl, 0.03, "black_enamel", r=0.004, seg=1, cut=9, dens=0.3, at=(0, (hy0 + fl) / 2, cz0 + 0.04)))
    dz = cz0 - P["dash"]
    V.body(box(2 * wi - 0.02, 0.17, 0.14, "dash_paint", r=0.035, seg=2, cut=9, dens=0.8, at=(0, hy0 - 0.045, dz)),
           box(2 * wi - 0.01, 0.018, P["dash"] + 0.02, P["trim"], r=0.007, seg=1, cut=9, dens=0.6, at=(0, hy0 + 0.035, cz0 - P["dash"] / 2)),
           box(2 * wi - 0.04, 0.02, 0.34, P["trim"], r=0.006, seg=1, cut=9, dens=0.5, at=(0, hy0 + 0.02, cz1 + 0.05)))
    sx, sy = 2 * fw - 0.02, fl + 0.10
    f0z, r0z = P["seats"]
    for z, bh, bw in ((f0z, 0.52, sx), (r0z, 0.54, 2 * H["top"]["wr"] - 0.02)):
        V.body(place(bench(sx, 0.48, P["seat"], back=bh, bw=bw, cover=P.get("cover")), T(0, sy, z)))
    V.body(box(sx * 0.94, 0.10, 0.40, "slotblack", r=0.01, seg=1, cut=9, dens=0.2, at=(0, fl + 0.05, f0z + 0.24)))
    x = -P["driver_x"]
    V.seat("driver", x, sy + 0.17, f0z + 0.14)
    V.seat("front", -x, sy + 0.17, f0z + 0.14)
    for s in (1, -1):
        V.seat("rear", s * P["driver_x"], sy + 0.17, r0z + 0.14)
    steering(V, (x, hy0 + 0.005, dz - 0.20), r=P.get("wheel_r", 0.205), tilt=30, foot=(x, fl + 0.08, cz0 - 0.02), mat="cream_plastic")
    V.body(pipe([(x + 0.02, hy0 - 0.05, dz - 0.12), (x + 0.19, hy0, dz - 0.15)], 0.005, "chrome", 6),
           place(lathe([(0, -0.012), (0.012, 0), (0, 0.012)], "cream_plastic", 8), T(x + 0.19, hy0, dz - 0.15)))
    for i, px in enumerate((-0.09, 0.0, 0.09)):
        V.body(box(0.045 if i < 2 else 0.035, 0.05, 0.012, "rubber", r=0.005, seg=1, cut=9, at=(x + px, fl + 0.10, cz0 - 0.10)))
    # inside mirror, door pulls, handles
    zt = float(house._plan(0.0, y1)[1])
    V.body(box(0.20, 0.055, 0.016, "chrome", r=0.007, seg=1, cut=9, at=(0, y1 - 0.045, zt - 0.10)),
           place(card(0.185, 0.044, "mirror"), fr((0, y1 - 0.045, zt - 0.109), BACK)))
    for z in ((d0 + d1) / 2, (d1 + d2) / 2):
        pz = low.fn(np.array([low.uz(z, 0.66)]), np.array([0.66]))[0]
        V.both(pipe([(pz[0] - 0.06, 0.66, z + 0.09), (pz[0] - 0.10, 0.665, z + 0.07), (pz[0] - 0.10, 0.665, z - 0.10), (pz[0] - 0.06, 0.66, z - 0.12)], 0.009, "chrome", 6, 0.02, 2))
    for z in (d1 + 0.13, d2 + P["handle_back"]):
        y = P["handle_y"]
        V.both(handle(low.spot(low.uz(z, y), y)))
    return dict(low=low, house=house, cap=cap, roof=roof, wi=wi, dz=dz, x=x, hy0=hy0)


def moulding(V, tub, y, z0, z1, w, mat="chrome", h=0.007, n=42):
    f = y if callable(y) else (lambda z: y)
    q = [(tub.uz(z, f(z)), f(z)) for z in np.linspace(z0, z1, n)]
    p, nn = ring3(tub.fn, q, 0.0, 9, False)
    V.both(rail(p, nn, half_round(w, h, 3), mat, dens=0.5))


def bumpers(V, low, ys, wraps, h, out, depth, rider):
    """Front and rear blades with a pair of over-riders each."""
    for rear, y, wrap in zip((False, True), ys, wraps):
        u0, u1 = (low.uz(wrap, y), low.L) if rear else (0, low.uz(wrap, y))
        V.both(bumper(low, y, u0, u1, h=h, out=out, depth=depth))
        zz = float(low._plan(low.L if rear else 0.0, y)[1])
        x, w, tall = rider
        d = out + 0.013
        V.both(box(w, tall, 0.055, "chrome", r=0.02, seg=1, cut=9, at=(x, y + 0.011, zz + (-d if rear else d))))


def plan_z(tub, x, y, rear=False):
    return float(tub._plan(tub.ux(x, y, rear), y)[1])


@vehicle("taxi_small", variants=("b", "c"))
def taxi(cache):
    V = Veh("taxi_small")
    pr.plate_sheet(cache, "taxi", "品 5", "28-17", commercial=True)
    pr.dial_sheet(cache)
    cab = {"": ("#d9d2ba", "#a52d1f"), "b": ("#dfe2dc", "#2e6f93"), "c": ("#e3c75c", "#2f5f42")}
    # Company colours: light above the waist moulding, dark below.
    paintwork("taxi", lambda n, var: n.mix(cab[var][1], cab[var][0], n.ss(n.y, 0.708, 0.710)), dirt=0.6)
    paintwork("taxi_roof", lambda n, var: cab[var][0], dirt=0.0)
    paintwork("cab_dark", lambda n, var: cab[var][1], dirt=0.6)
    use("taxi")
    SURF["roof_paint"] = SURF["paint_taxi_roof"]
    SURF["dash_paint"] = SURF["dash_grey"]
    pr.word_sheet(cache, "cab_name", [("月見交通", 0.21, 0.066, 0.056, "#efe9d6", "fat", {"fit": 0.40}), ("い 417", 0.21, 0.018, 0.026, "#efe9d6", "jp")], 0.42, 0.105, scheme="cab_dark")
    pr.word_sheet(cache, "cab_lamp", [lambda a: a.rect(0, 0, 0.34, 0.12, "#f6ecd0"), lambda a: a.disc(0.052, 0.06, 0.030, "#e2a02c"), lambda a: a.disc(0.065, 0.068, 0.025, "#f6ecd0"),
                                      ("月見", 0.195, 0.062, 0.070, "#8f1f16", "fat")], 0.34, 0.12, base="#f6ecd0")
    sheet_glow("cab_lamp", "cab_lamp", "#f6ecd0")
    pr.word_sheet(cache, "vacant", [lambda a: a.rect(0, 0, 0.16, 0.08, "#c5231a"), ("空車", 0.08, 0.04, 0.050, "#fff3da", "fat")], 0.16, 0.08, base="#c5231a")
    sheet_glow("vacant", "vacant", "#c5231a")
    pr.word_sheet(cache, "hibari", [("Hibari", 0.09, 0.025, 0.030, "#f4f1e8", "script")], 0.18, 0.05, scheme="cab_dark")

    def ol(zf, zr, wf, wm, wr, rf=0.13, rr=0.14):
        return outline(zf, zr, wf, wm, wr, rf, rr, 0.05, 0.05, zm=-0.1)
    levels = [(0.20, ol(1.80, -1.82, .600, .655, .600)), (0.33, ol(1.845, -1.87, .660, .712, .662)), (0.52, ol(1.875, -1.905, .690, .738, .692)),
              (0.70, ol(1.90, -1.925, .700, .745, .700, .11, .12)), (0.80, ol(1.915, -1.915, .690, .732, .688, .10, .11)), (0.95, ol(1.90, -1.88, .665, .710, .665, .10, .11))]

    def relief(x, y, z):
        side = step(np.abs(x), 0.5, 0.62)
        lip = 0.010 * (bump(np.hypot(z - 1.19, y - 0.30), 0.375, 0.022) + bump(np.hypot(z + 1.19, y - 0.30), 0.375, 0.022)) * step(y, 0.24, 0.32)
        return side * 0.008 * bump(y, 0.712, 0.035) + lip
    P = dict(zf=1.92, zr=-1.93, levels=levels, shoulder=curve((-1.93, .815), (-1.7, .862), (-1.1, .895), (-.2, .905), (.6, .90), (1.3, .872), (1.75, .838), (1.92, .80)),
             r=0.05, turn=70, relief=relief, sill=0.205, axles=(1.19, -1.19), arch_y=0.300, arch_r=0.355, halftrack=0.603, tyre_w=0.147, doors=(0.60, -0.17, -0.96),
             door_rear=[(-.955, .74), (-.90, .62), (-.835, .50), (-.80, .38), (-.79, .25)], rows=(0.26, 0.36, 0.46, 0.56, 0.64, 0.69, 0.735, 0.79), handle_y=0.775, handle_back=0.13,
             crown=[(0, .905, 1.0), (0, .888, 1.45), (0, .855, 1.78), (.35, .897, 1.0), (.35, .880, 1.45), (0, .935, .5), (0, .93, -1.0), (0, .912, -1.35), (0, .872, -1.75), (.35, .908, -1.35)],
             cap_relief=lambda x, z: 0.012 * bump(np.abs(x), 0.17, 0.05) * step(z, 0.75, 1.1) * (1 - step(z, 1.55, 1.8)),
             lids=[[(0, -1.80), (.42, -1.785), (.56, -1.72), (.60, -1.55), (.585, -.86), (.50, -.80), (0, -.83)],
                   [(0, 1.23), (.42, 1.21), (.555, 1.25), (.565, 1.40), (.55, 1.76), (.45, 1.815), (0, 1.835)]],
             house=dict(y0=.875, y1=1.40, edge=curve((-1.0, 1.372), (-.3, 1.392), (.4, 1.375)), base=dict(zf=.80, zr=-1.17, wf=.600, wm=.648, wr=.590, rf=.10, rr=.12, bow_f=.13, bow_r=.10),
                        top=dict(zf=.33, zr=-.83, wf=.500, wm=.535, wr=.500, rf=.09, rr=.10, bow_f=.09, bow_r=.07), r=.05, turn=72, glass=(.935, 1.322), vent=.30, a=.25, c=.75, pillar=.040,
                        quarter=[(-.86, .947), (-.80, 1.15), (-.68, 1.322)], crown=[(0, 1.432, -.25), (0, 1.420, .15), (0, 1.418, -.65), (.3, 1.424, -.25)]),
             trim="vinyl_grey", floor_w=.60, dash=.30, seats=(-.17, -.80), seat="vinyl_blue", cover="lace", driver_x=.31,
             signs=[(.86, .655, .15, .042), (-.50, .565, .42, .105)],
             holes=lambda t: [[(-.02, .525), (t.ux(.585, .525), .525), (t.ux(.625, .565), .565), (t.ux(.625, .685), .685), (t.ux(.60, .712), .712), (-.02, .712)]])
    o = saloon(V, P)
    low, house = o["low"], o["house"]
    # --- nose: a full-width anodised grille with round lamps set in it
    g = [(0, .525)] + P["holes"](low)[0][1:-1] + [(0, .712)]
    V.window(low, g, closed=False, tw=0.022, th=0.014, depth=0.045, glass=False, frame="chrome", seg=0.115)
    V.both(skin(low.fn, g, "black_enamel", off=-0.045, seg=0.1, dens=0.5))
    for i in range(9):
        y = .542 + i * .0193
        p, n = ring3(low.fn, [(0, y), (low.ux(.40, y), y)], -0.012, 0.07, False)
        V.both(rail(p, n, half_round(0.008, 0.010, 2, 0.006), "alu", dens=0.6))
    for x in (.135, .27, .398):
        p, n = ring3(low.fn, [(low.ux(x, .53), .53), (low.ux(x, .708), .708)], -0.016, 0.2, False)
        V.both(rail(p, n, half_round(0.010, 0.012, 2, 0.01), "alu", dens=0.6))
    headlamp(V, (.508, .620, plan_z(low, .505, .62) + .004), r=.079, deep=.05)
    bar_lamp(V, "amber", (.535, .452, plan_z(low, .54, .44) + .004), .095, .038, (0.25, 0, 1))
    badge(V, low, "sheet_hibari", .86, .655, .15, .042, .18, .05)
    bumpers(V, low, (.405, .415), (1.60, -1.60), .105, .072, .034, (.33, .045, .17))
    V.body(plate(fr((0, .40, plan_z(low, 0, .40) + .115), FRONT), "sheet_plate_taxi"))
    zb = plan_z(low, 0, .62, True)
    V.body(plate(fr((0, .60, zb - .012), BACK), "sheet_plate_taxi"), box(.36, .02, .035, "chrome", r=.008, seg=1, cut=9, at=(0, .70, zb - .020)))
    # --- tail lamps: an upright pair each side
    for y, k, r in ((.715, "tail", .044), (.605, "amber", .036)):
        round_lamp(V, k, (.572, y, plan_z(low, .572, y, True) - .004), r, (0.12, 0, -1), h=.024)
    moulding(V, low, .7085, 1.80, -1.84, .016)
    moulding(V, low, .232, .82, -.80, .020)
    V.both(fender_mirror((.615, float(o["cap"].y(np.array(.615), np.array(1.12))), 1.12), h=.15, r=.052))
    V.body(wipers(house, [(-.34, .915, 62), (.10, .915, 62)], .32))
    # --- cab fittings: roof lamp, vacant flag, meter, company name
    yr = 1.432
    V.body(box(.30, .022, .13, "chrome", r=.008, seg=1, cut=9, at=(0, yr + .008, -.12)))
    V.add("glow", box(.34, .115, .10, "interior_lamp", r=.03, seg=2, cut=9, at=(0, yr + .076, -.12), dens=.6),
          [place(card(.30, .092, "sheet_cab_lamp", .02, .014), fr((0, yr + .076, -.12 + s * .0512), (0, 0, s))) for s in (1, -1)])
    mz = o["dz"]
    V.add("glow", place(card(.16, .08, "sheet_vacant"), fr((.10, 1.02, mz + .055), FRONT)))
    V.body(box(.166, .086, .012, "chrome", r=.004, seg=1, cut=9, at=(.10, 1.02, mz + .047)), pipe([(.10, .98, mz + .045), (.10, .92, mz + .04)], .006, "chrome", 6),
           box(.17, .12, .12, "black_enamel", r=.012, seg=1, cut=9, at=(.10, .985, mz - .035)))
    V.body(dial(fr((.10, .99, mz - .096), BACK), "sheet_dials", .3, 0, .036))
    for i, (x, r) in enumerate(((0, .055), (-.115, .030), (.115, .030))):
        V.body(dial(fr((o["x"] + x, .845, mz - .072), BACK), "sheet_dials", .1 * i, 0, r))
    badge(V, low, "sheet_cab_name", -.50, .565, .42, .105, .42, .105)
    V.body(box(.36, .10, .24, "chassis", r=.02, seg=1, cut=9, dens=.3, at=(0, .17, 1.2)), box(1.1, .07, .07, "chassis", r=.02, seg=1, cut=9, dens=.3, at=(0, .30, -1.19)),
           place(lathe([(.10, -.09), (.11, 0), (.10, .09)], "chassis", 14, dens=.3), T(0, .30, -1.19), R("z", 90)),
           pipe([(.32, .21, .4), (.32, .20, -.8), (.36, .24, -1.6), (.36, .22, -1.94)], .019, "steel_dark", 8, .08))
    put_wheels(V, car_wheel(.302, .147, .172, "paint_cab_dark", capr=.62), {"fl": (.603, .302, 1.19), "fr": (-.603, .302, 1.19), "rl": (.599, .302, -1.19), "rr": (-.599, .302, -1.19)})
    return V


@vehicle("sedan_large", variants=("b", "c"))
def sedan(cache):
    V = Veh("sedan_large")
    pr.plate_sheet(cache, "sedan", "品 5", "61-03")
    pr.dial_sheet(cache)
    col = {"": "#0b0c0e", "b": "#5b1417", "c": "#c9c6b6"}
    paintwork("sedan", lambda n, var: col[var], dirt=0.42, gloss=(0.05, 0.13))
    use("sedan")
    SURF["roof_paint"] = SURF["dash_paint"] = SURF["paint_sedan"]
    pr.word_sheet(cache, "kujaku", [("Kujaku", 0.12, 0.038, 0.034, "#b9bab6", "script"), ("CUSTOM SIX", 0.12, 0.010, 0.010, "#b9bab6", "sans")], 0.24, 0.066, scheme="sedan")

    def ol(zf, zr, wf, wm, wr, rf=0.11, rr=0.11):
        return outline(zf, zr, wf, wm, wr, rf, rr, 0.06, 0.05, zm=-0.1)
    levels = [(0.21, ol(2.08, -2.14, .690, .745, .690)), (0.34, ol(2.13, -2.20, .755, .810, .755)), (0.54, ol(2.175, -2.235, .788, .840, .785)),
              (0.72, ol(2.21, -2.255, .800, .847, .797, .09, .09)), (0.82, ol(2.235, -2.265, .794, .836, .790, .08, .08)), (0.98, ol(2.235, -2.255, .770, .812, .768, .08, .08))]

    def crease(z):  # a long line that climbs toward the nose
        return 0.62 + (z + 2.2) * 0.034

    def relief(x, y, z):
        side = step(np.abs(x), 0.6, 0.72)
        c = side * (0.010 * bump(y, crease(z), 0.030) - 0.006 * bump(y, crease(z) - 0.06, 0.035))
        lip = 0.010 * (bump(np.hypot(z - 1.36, y - 0.325), 0.395, 0.024) + bump(np.hypot(z + 1.33, y - 0.325), 0.385, 0.024)) * step(y, 0.25, 0.34)
        return c + lip
    P = dict(zf=2.235, zr=-2.265, levels=levels, shoulder=curve((-2.26, .895), (-1.9, .912), (-1.2, .915), (-.2, .922), (.75, .925), (1.5, .912), (2.0, .892), (2.235, .875)),
             r=0.045, turn=70, relief=relief, sill=0.215, axles=(1.36, -1.33), arch_y=0.325, arch_r=0.375, arch_rr=0.365, halftrack=0.68, tyre_w=0.18, doors=(0.74, -0.17, -1.08),
             door_rear=[(-1.075, .78), (-1.02, .66), (-.96, .54), (-.93, .42), (-.92, .26)], rows=(0.27, 0.37, 0.47, 0.55, 0.60, 0.65, 0.70, 0.76, 0.82), handle_y=0.795, handle_back=0.14,
             crown=[(0, .945, 1.1), (0, .930, 1.6), (0, .905, 2.08), (.40, .932, 1.1), (.40, .916, 1.6), (0, .965, .65), (0, .945, -1.25), (0, .925, -1.6), (0, .898, -2.1), (.42, .912, -1.65)],
             cap_relief=lambda x, z: 0.016 * bump(np.abs(x), 0.0, 0.06) * step(z, 0.95, 1.3) - 0.010 * bump(np.abs(x), 0.30, 0.10) * step(z, 1.0, 1.4) * (1 - step(z, 1.9, 2.1)),
             lids=[[(0, -2.12), (.50, -2.10), (.655, -2.03), (.70, -1.85), (.685, -1.00), (.60, -.93), (0, -.96)],
                   [(0, 1.40), (.50, 1.38), (.655, 1.43), (.665, 1.6), (.65, 2.08), (.52, 2.14), (0, 2.16)]],
             house=dict(y0=.895, y1=1.42, edge=curve((-1.15, 1.395), (-.3, 1.418), (.45, 1.40)), base=dict(zf=.92, zr=-1.34, wf=.690, wm=.742, wr=.680, rf=.11, rr=.13, bow_f=.16, bow_r=.12),
                        top=dict(zf=.42, zr=-.99, wf=.580, wm=.620, wr=.580, rf=.10, rr=.11, bow_f=.10, bow_r=.08), r=.05, turn=72, glass=(.955, 1.345), vent=.40, a=.25, c=.75, pillar=.042,
                        quarter=[(-1.00, .967), (-.94, 1.17), (-.82, 1.345)], crown=[(0, 1.462, -.3), (0, 1.450, .2), (0, 1.447, -.8), (.33, 1.452, -.3)]),
             trim="vinyl_grey", floor_w=.69, dash=.33, seats=(-.20, -.96), seat="vinyl_grey", cover="lace", driver_x=.36, wheel_r=.215,
             signs=[(1.02, .80, .21, .058)],
             holes=lambda t: [[(-.02, .575), (t.ux(.735, .575), .575), (t.ux(.752, .60), .60), (t.ux(.752, .80), .80), (t.ux(.735, .822), .822), (-.02, .822)]])
    o = saloon(V, P)
    low, house = o["low"], o["house"]
    g = [(0, .575)] + P["holes"](low)[0][1:-1] + [(0, .822)]
    V.window(low, g, closed=False, tw=0.030, th=0.018, depth=0.055, glass=False, frame="chrome", seg=0.115)
    V.both(skin(low.fn, g, "black_enamel", off=-0.055, seg=0.12, dens=0.4))
    # egg-crate between twin lamps
    for i in range(6):
        y = .604 + i * .038
        p, n = ring3(low.fn, [(0, y), (low.ux(.375, y), y)], -0.014, 0.12, False)
        V.both(rail(p, n, half_round(0.010, 0.014, 2, 0.012), "chrome", dens=0.5))
    for i in range(10):
        x = i * .0385 + .019
        p, n = ring3(low.fn, [(low.ux(x, .582), .582), (low.ux(x, .816), .816)], -0.018, 0.5, False)
        V.both(rail(p, n, half_round(0.007, 0.012, 2, 0.012), "alu", dens=0.4))
    for x in (.468, .645):
        headlamp(V, (x, .700, plan_z(low, x, .70) + .002), r=.070, deep=.06)
    V.body(place(lathe([(.052, 0), (.050, .010), (.040, .013), (.038, .008), (0, .012)], "chrome", 20), low.spot(0.0, .848, .001)))
    bar_lamp(V, "amber", (.60, .492, plan_z(low, .60, .47) + .006), .16, .040, (0.2, 0, 1))
    badge(V, low, "sheet_kujaku", 1.02, .80, .21, .058, .24, .066)
    bumpers(V, low, (.430, .430), (1.84, -1.80), .125, .055, .040, (.36, .055, .20))
    V.body(plate(fr((0, .425, plan_z(low, 0, .43) + .104), FRONT), "sheet_plate_sedan"))
    zb = plan_z(low, 0, .62, True)
    V.body(plate(fr((0, .60, zb - .012), BACK), "sheet_plate_sedan"), box(.40, .022, .04, "chrome", r=.009, seg=1, cut=9, at=(0, .705, zb - .022)))
    # wide tail lamps joined by a bright band
    for x, w, k in ((.655, .15, "tail"), (.505, .11, "tail"), (.40, .07, "amber")):
        bar_lamp(V, k, (x, .765, plan_z(low, x, .765, True) - .006), w, .085, (0.10 if x > .6 else 0.02, 0, -1), r=.02)
    p, n = ring3(low.fn, [(low.ux(.34, .765, True), .765), (low.L, .765)], 0.0, 0.1, False)
    V.both(rail(p, n, half_round(.07, .008, 3), "alu", dens=.6))
    moulding(V, low, crease, 2.10, -2.16, .013)
    moulding(V, low, .242, .92, -.94, .024)
    V.both(fender_mirror((.70, float(o["cap"].y(np.array(.70), np.array(1.42))), 1.42), h=.15, r=.056))
    V.body(wipers(house, [(-.42, .935, 62), (.12, .935, 62)], .36), pipe([(-.70, .90, 1.05), (-.72, 1.55, .88)], .0025, "chrome", 5, 0))
    mz = o["dz"]
    for i, (x, r) in enumerate(((0, .055), (-.125, .036), (.125, .036))):
        V.body(dial(fr((o["x"] + x, .865, mz - .072), BACK), "sheet_dials", .1 * i, 0, r))
    V.body(dial(fr((.30, .865, mz - .072), BACK), "sheet_dials", .3, 0, .036), box(.20, .06, .012, "chrome", r=.005, seg=1, cut=9, at=(0, .865, mz - .072)))
    V.body(pipe([(-.52, 1.33, -1.03), (0, 1.35, -1.09), (.52, 1.33, -1.03)], .004, "chrome", 5))
    V.body(box(.45, .12, .30, "chassis", r=.02, seg=1, cut=9, dens=.3, at=(0, .18, 1.36)), box(1.25, .08, .08, "chassis", r=.02, seg=1, cut=9, dens=.3, at=(0, .325, -1.33)),
           pipe([(.36, .22, .4), (.36, .21, -.9), (.42, .25, -1.8), (.42, .23, -2.28)], .022, "steel_dark", 8, .08))
    put_wheels(V, car_wheel(.322, .180, .172, "paint", capr=.93, slots=0, band=.58), {"fl": (.68, .322, 1.36), "fr": (-.68, .322, 1.36), "rl": (.69, .322, -1.33), "rr": (-.69, .322, -1.33)})
    return V
