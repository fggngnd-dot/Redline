"""The working vehicles: a midget van, a three-wheeled truck and a bonneted lorry.

Sizes: the van follows a 1961 rear-engined midget van (2990 x 1300 x 1520, wheelbase 1670,
rear-hinged front doors); the three-wheeler a 1962 two-tonner with the 3.13 m bed (5.12 m
long, about 1.8 m wide, 16-inch wheels); the lorry a 6-tonner of the 1963 shape (flush
wings, one curved screen, flat roof, four headlamps, 4.3 m wheelbase). Where no figure was
found (the lorry's overall length and width, tracks, heights) the size is our estimate.
"""
import numpy as np

import tv_print as pr
from tv_geo import R, S, T, dups, fillet, lathe, place, spread, tube
from tv_kit import vehicle
from tv_parts import (BACK, FRONT, Veh, arch_hole, arch_line, arm_mirror, badge, patch, bar_lamp, bench, bumper, car_wheel, card, crate, dial,
                      fr, handle, headlamp, ladder_frame, leaf_axle, loft, lorry_bed, mudguard, pipe, plate, put_wheels,
                      round_lamp, shellbox, sign, steering, truck_wheel, underside, wheelhouse, wipers)
from tv_shell import Cap, Tub, box, bump, curve, grid_pts, half_round, outline, rail, ring3, rounded, skin, step, strip
from tv_surface import SURF, paintwork, use


def plan_z(tub, x, y, rear=False):
    return float(tub._plan(tub.ux(x, y, rear), y)[1])


def line(V, tub, pts, w, mat="chrome", h=0.007):
    """A moulding along side-view points."""
    q = [(tub.uz(z, y), y) for z, y in pts]
    p, n = ring3(tub.fn, q, 0.0, 9, False)
    V.both(rail(p, n, half_round(w, h, 3), mat, dens=0.5))


@vehicle("kei_van", variants=("b",))
def van(cache):
    V = Veh("kei_van")
    pr.plate_sheet(cache, "kei", "品", "31-46", w=0.23, h=0.125)
    pr.dial_sheet(cache)
    col = {"": ("#cfd8cf", "#3f8583"), "b": ("#ddd6c2", "#7d8a93")}
    paintwork("kei", lambda n, var: n.mix(col[var][1], col[var][0], n.ss(n.y, 0.752, 0.754)), dirt=0.7, chips=0.5, rust=0.12, high=0.62)
    paintwork("kei_low", lambda n, var: col[var][1], dirt=0.7, chips=0.5, rust=0.12, high=0.62)
    use("kei")
    SURF["roof_paint"] = SURF["paint_kei"]
    pr.word_sheet(cache, "tofu", [("まつや豆腐店", 0.45, 0.13, 0.085, "#f3eedd", "fat", {"fit": 0.84}), ("新橋", 0.45, 0.035, 0.036, "#f3eedd", "jp")], 0.90, 0.20, scheme="kei_low")
    pr.word_sheet(cache, "mame", [("Mame", 0.09, 0.028, 0.030, "#f4f1e8", "script")], 0.18, 0.055, scheme="kei_low")

    def ol(zf, zr, wf, wm, wr, rf=.17, rr=.10):
        return outline(zf, zr, wf, wm, wr, rf, rr, .09, .03, zm=-.2)
    tub = Tub([(.20, ol(1.37, -1.40, .53, .580, .560)), (.36, ol(1.435, -1.435, .585, .622, .600)), (.55, ol(1.455, -1.445, .602, .640, .618)), (.75, ol(1.45, -1.445, .606, .645, .622)),
               (.88, ol(1.42, -1.435, .598, .637, .615)), (1.15, ol(1.29, -1.405, .562, .600, .585)), (1.46, ol(1.07, -1.345, .500, .535, .525))],
              1.445, r=.085, turn=76, ref=.6,
              relief=lambda x, y, z: .010 * bump(y, .752, .020) + .009 * step(y, .24, .34) * (bump(np.hypot(z - .83, y - .245), .300, .020) + bump(np.hypot(z + .84, y - .245), .300, .020)))
    k = tub.knots
    sill, ay, ar = .205, .245, .280
    archs = [arch_line(tub, z, ay, ar, sill, 14) for z in (.83, -.84)]
    uA = k[1] + (k[2] - k[1]) * .55
    ws = fillet([(0, .875), (uA, .875), (uA, 1.300), (0, 1.300)], .05, 3)
    uz = tub.uz
    s0 = uA + .055
    door = rounded([(s0, .885), (uz(.27, .885), .885), (uz(.27, 1.29), 1.29), (s0, 1.29)], .03, 2)
    mid = rounded([(uz(.17, .885), .885), (uz(-.50, .885), .885), (uz(-.50, 1.29), 1.29), (uz(.17, 1.29), 1.29)], .03, 2)
    qtr = rounded([(uz(-.60, .885), .885), (uz(-1.20, .885), .885), (uz(-1.17, 1.29), 1.29), (uz(-.60, 1.29), 1.29)], .03, 2)
    rw = fillet([(tub.L, 1.28), (tub.ux(.44, 1.28, True), 1.28), (tub.ux(.47, .90, True), .90), (tub.L, .90)], .05, 3)
    holes = [arch_hole(a) for a in archs] + [[(-.02, .875)] + ws[1:-1] + [(-.02, 1.300)], [(tub.L + .02, 1.28)] + rw[1:-1] + [(tub.L + .02, .90)], door, mid, qtr, patch(tub, -.16, .565, .68, .151), patch(tub, .86, .69, .12, .037)]
    v = lambda z, y: (uz(z, y), y)
    grooves = [[(s0 - .026, 1.335), (s0 - .026, .80), v(1.10, .60), v(1.10, .44)], [(s0 - .026, 1.335), v(.22, 1.335), v(.22, .25), v(.58, .25)],
               [v(.22, 1.335), v(-.55, 1.335), v(-.55, .45), v(-.57, .25), v(.22, .25)],
               [(tub.L, 1.335), (tub.ux(.50, 1.335, True), 1.335), (tub.ux(.53, .84, True), .84), (tub.L, .84)], [(tub.L, .78), (tub.ux(.50, .78, True), .78), (tub.ux(.50, .44, True), .44), (tub.L, .44)]]
    shellbox(V, tub, sill, (.28, .38, .50, .62, .70, .735, .77, .84, .95, 1.1, 1.25), holes, grooves, crown=.075, du=.13, bend=10,
             inner_from=.56, roof_step=(.13, .22), seg=.12, nr=5)
    V.window(tub, ws, closed=False, trim="rubber", tw=.030, th=.010, seg=.12)
    V.window(tub, rw, closed=False, trim="rubber", tw=.026, th=.009, seg=.12)
    for q in (door, mid, qtr):
        V.window(tub, q, trim="chrome", tw=.014, th=.006, seg=.12)
    p, n = ring3(tub.fn, [v(-.165, .89), v(-.165, 1.285)], -.008, .3, False)
    V.both(rail(p, n, half_round(.02, .010, 2, .01), "alu", dens=.5))
    for a in archs:
        V.both(wheelhouse(tub, a, .43))
    V.both(underside(tub, sill + .012, [(z - ar - .01, z + ar + .01, .43) for z in (.83, -.84)]))
    line(V, tub, [(z, .752) for z in np.linspace(1.25, -1.36, 22)], .016)
    # face
    zf = plan_z(tub, .40, .56)
    headlamp(V, (.405, .560, zf + .012), r=.082, deep=.05)
    bar_lamp(V, "amber", (.42, .425, plan_z(tub, .42, .425) + .006), .07, .032, (.3, 0, 1))
    V.body(place(lathe([(.075, -.01), (.075, .006), (.062, .012), (.058, .006), (0, .009)], "chrome", 20), fr((0, .60, plan_z(tub, 0, .60)), FRONT)))
    V.both(rail(*ring3(tub.fn, [(.075, .60), (tub.ux(.31, .60), .60)], 0, .1, False), half_round(.014, .008, 2), "chrome", dens=.5))
    V.both(bumper(tub, .325, 0, uz(1.28, .325), h=.085, out=.028, depth=.028), bumper(tub, .325, uz(-1.36, .325), tub.L, h=.085, out=.022, depth=.028))
    V.body(plate(fr((0, .33, plan_z(tub, 0, .33) + .062), FRONT), "sheet_plate_kei", .23, .125), plate(fr((0, .60, plan_z(tub, 0, .6, True) - .006), BACK), "sheet_plate_kei", .23, .125))
    for y, kd, r in ((.62, "tail", .036), (.53, "amber", .030)):
        round_lamp(V, kd, (.545, y, plan_z(tub, .545, y, True) - .002), r, (.1, 0, -1))
    # engine-bay louvres behind the rear wheels and in the tail
    lv = box(.10, .010, .012, "paint", r=.002, seg=1, dens=.6)
    ms = [tub.spot(uz(-1.24, y), y, .002) @ R("x", 90) for y in np.linspace(.50, .68, 6)]
    V.both(spread(lv, ms))
    lt = box(.30, .012, .012, "paint", r=.002, seg=1, dens=.6)
    V.both(spread(lt, [T(.21, y, plan_z(tub, .21, y, True) - .002) for y in np.linspace(.70, .765, 4)]))
    V.both(handle(tub.spot(uz(.90, .80), .80), .11), handle(tub.spot(uz(-.46, .80), .80), .11))
    V.body(handle(fr((0, .865, plan_z(tub, 0, .865, True)), BACK), .11))
    badge(V, tub, "sheet_tofu", -.16, .565, .68, .151, .90, .20)
    badge(V, tub, "sheet_mame", .86, .69, .12, .037, .18, .055)
    V.both(arm_mirror((.60, .92, 1.13), (.72, 1.04, 1.16), .085, .13, "chrome"))
    V.body(wipers(tub, [(-.30, .855, 58), (.10, .855, 58)], .27))
    # inside
    V.both(skin(tub.fn, [v(.52, .33), v(-.52, .33), v(-.52, .57), v(.52, .57)], "vinyl_grey", off=-.03, flip=True, seg=.4, dens=.4))
    V.body(box(1.10, .02, 2.55, "floor_rubber", r=.002, seg=1, at=(0, .33, -.05), dens=.6), box(1.08, .32, .60, "black_enamel", r=.02, seg=1, at=(0, .46, -1.10), dens=.3),
           box(1.10, .20, .16, "paint", r=.03, seg=1, at=(0, .80, 1.12), dens=.6), box(1.02, .40, .03, "vinyl_grey", r=.004, seg=1, at=(0, .56, 1.24), dens=.4))
    for x in (-.29, .29):
        V.body(place(bench(.50, .42, "vinyl_red", back=.42, h=.12), T(x, .50, .33)), box(.44, .18, .34, "black_enamel", r=.004, seg=1, at=(x, .42, .54), dens=.3))
    V.both(*[q for z in (.83, -.84) for q in (box(.02, .23, .50, "vinyl_grey", r=.002, seg=1, at=(.415, .445, z), dens=.4), box(.15, .02, .44, "vinyl_grey", r=.002, seg=1, at=(.485, .550, z), dens=.4))])
    V.seat("driver", -.29, .62, .47)
    V.seat("front", .29, .62, .47)
    steering(V, (-.29, .92, .88), r=.19, tilt=48, foot=(-.29, .38, 1.18))
    V.body(dial(fr((-.29, .85, 1.035), BACK), "sheet_dials", 0, 0, .045), box(.16, .05, .012, "chrome", r=.004, seg=1, at=(0, 1.27, .98)), place(card(.15, .04, "mirror"), fr((0, 1.27, .972), BACK)))
    cr = place(crate(.50, .16, .36), T(-.24, .345, -.10))
    V.body(cr, dups(cr, T(.52, 0, 0)), dups(cr, T(.52, .18, -.02)), dups(cr, T(.02, 0, -.40)))
    V.body(pipe([(.25, .24, -.95), (.30, .22, -1.30), (.30, .22, -1.48)], .016, "steel_dark", 6))
    put_wheels(V, car_wheel(.245, .118, .135, "paint_kei", capr=.62, slots=6, segs=24), {"fl": (.545, .245, .83), "fr": (-.545, .245, .83), "rl": (.535, .245, -.84), "rr": (-.535, .245, -.84)})
    return V


@vehicle("three_wheel_truck", variants=("b",))
def trike(cache):
    V = Veh("three_wheel_truck")
    pr.plate_sheet(cache, "trike", "品 6", "15-82")
    pr.dial_sheet(cache)
    col = {"": "#2f6b66", "b": "#8c4a2b"}
    paintwork("trike", lambda n, var: col[var], dirt=0.9, chips=0.75, rust=0.3, high=1.0, gloss=(0.14, 0.3), fade=0.12)
    use("trike")
    SURF["roof_paint"] = SURF["paint_trike"]
    pr.word_sheet(cache, "fishmonger", [("築地 魚辰", 0.28, 0.13, 0.082, "#efe9d6", "fat", {"fit": 0.5}), ("最大積載量 2000kg", 0.28, 0.035, 0.030, "#efe9d6", "jp", {"fit": 0.46})], 0.56, 0.20, scheme="trike")
    pr.word_sheet(cache, "kumade", [("KUMADE", 0.15, 0.025, 0.030, "#e8e6de", "sans", {"spacing": 1.5})], 0.30, 0.05, scheme="trike")

    def ol(zf, zr, wf, wm, wr, bow=.34, rf=.24):
        return outline(zf, zr, wf, wm, wr, rf, .11, bow, .005, zm=1.45)
    tub = Tub([(.50, ol(2.42, 1.02, .66, .755, .765)), (.72, ol(2.50, 1.02, .70, .790, .80)), (1.00, ol(2.51, 1.02, .715, .80, .805)), (1.14, ol(2.47, 1.02, .71, .795, .80)),
               (1.50, ol(2.24, 1.03, .665, .745, .755, .26, .20)), (1.88, ol(2.02, 1.05, .60, .68, .69, .20, .17))],
              1.862, r=.075, turn=76, ref=.9, relief=lambda x, y, z: .012 * bump(y, 1.085, .022) + .010 * step(z, 1.6, 2.1) * bump(y, .78, .10))
    k, uz = tub.knots, tub.uz
    v = lambda z, y: (uz(z, y), y)
    uA = k[1] + (k[2] - k[1]) * .62
    ws = fillet([(0, 1.175), (uA, 1.175), (uA, 1.70), (0, 1.70)], .06, 3)
    s0 = uA + .06
    door = rounded([(s0, 1.18), v(1.15, 1.18), v(1.15, 1.70), (s0, 1.70)], .035, 2)
    rw = fillet([(tub.L, 1.66), (tub.ux(.42, 1.66, True), 1.66), (tub.ux(.42, 1.28, True), 1.28), (tub.L, 1.28)], .04, 3)
    nose = [(-.02, .40), (tub.ux(.15, .52), .40), (tub.ux(.15, .52), .60), (tub.ux(.12, .66), .68), (tub.ux(.06, .70), .715), (-.02, .72)]
    grille = rounded([(.02, .80), (tub.ux(.20, .80), .80), (tub.ux(.20, .93), .93), (.02, .93)], .02, 2)
    holes = [[(-.02, 1.175)] + ws[1:-1] + [(-.02, 1.70)], [(tub.L + .02, 1.66)] + rw[1:-1] + [(tub.L + .02, 1.28)], door, nose, grille, patch(tub, 1.42, .82, .50, .178)]
    grooves = [[(s0 - .028, 1.75), (s0 - .028, 1.10), v(1.86, .95), v(1.84, .56)], [(s0 - .028, 1.75), v(1.09, 1.75), v(1.09, .56), v(1.84, .56)]]
    shellbox(V, tub, .505, (.58, .66, .74, .84, .94, 1.04, 1.085, 1.13, 1.3, 1.5, 1.7), holes, grooves, crown=.075, du=.12, bend=9, inner_from=.74,
             roof_step=(.13, .14), seg=.12, nr=5)
    V.window(tub, ws, closed=False, trim="rubber", tw=.034, th=.011, seg=.12)
    V.window(tub, rw, closed=False, trim="rubber", tw=.028, th=.010, seg=.12)
    V.window(tub, door, trim="rubber", tw=.018, th=.007, seg=.12)
    V.window(tub, grille, trim="chrome", tw=.016, th=.008, seg=.12, glass=False)
    V.both(skin(tub.fn, grille, "slotblack", off=-.03, seg=.2, dens=.3))
    for i in range(4):
        y = .822 + i * .029
        V.both(rail(*ring3(tub.fn, [(.025, y), (tub.ux(.195, y), y)], -.008, .2, False), half_round(.010, .010, 2, .006), "alu", dens=.5))
    p, n = ring3(tub.fn, nose[1:-1] + [(0, .72)], 0, .2, False)
    V.both(rail(p, n, half_round(.018, .010, 2), "paint", dens=.5), strip(p, p - n * .05, "paint", dens=.4))
    zl = plan_z(tub, .44, .86)
    headlamp(V, (.455, .865, zl + .02), r=.088, deep=.09)
    bar_lamp(V, "amber", (.585, 1.0, plan_z(tub, .585, 1.0) + .004), .05, .05, (.75, 0, 1))
    line(V, tub, [(z, 1.085) for z in np.linspace(2.18, 1.04, 14)], .020)
    V.body(sign(tub, "sheet_kumade", 1.02, .26, .043, .30, .05, .004))
    V.body(plate(fr((0, .755, plan_z(tub, 0, .755) + .012), FRONT), "sheet_plate_trike", .27, .135))
    badge(V, tub, "sheet_fishmonger", 1.42, .82, .50, .178, .56, .20)
    V.both(handle(tub.spot(uz(1.21, 1.04), 1.04), .12), arm_mirror((.735, 1.30, 1.98), (.94, 1.46, 2.06), .11, .17))
    V.body(wipers(tub, [(-.36, 1.155, 58), (.12, 1.155, 58)], .36))
    V.both(underside(tub, .515, [(1.55, 2.6, 0.0)]))
    V.both(box(.02, .22, .70, "under", r=.002, seg=1, at=(.17, .62, 1.95), dens=.3))
    # cab inside
    V.both(skin(tub.fn, [v(2.0, .61), v(1.05, .61), v(1.05, .75), v(2.0, .75)], "vinyl_grey", off=-.03, flip=True, seg=.4, dens=.4))
    V.body(box(1.36, .02, .66, "floor_rubber", r=.002, seg=1, at=(0, .62, 1.38), dens=.6), box(1.04, .02, .52, "floor_rubber", r=.002, seg=1, at=(0, .62, 1.97), dens=.6), box(.44, .30, .85, "black_enamel", r=.05, seg=1, at=(0, .76, 1.75), dens=.5),
           place(bench(1.38, .44, "vinyl_black", back=.46), T(0, .82, 1.18)), box(1.3, .20, .38, "black_enamel", r=.004, seg=1, at=(0, .72, 1.36), dens=.3),
           box(1.18, .18, .16, "paint", r=.03, seg=1, at=(0, 1.09, 2.12), dens=.6))
    V.seat("driver", -.36, .99, 1.32)
    V.seat("front", .36, .99, 1.32)
    steering(V, (-.36, 1.19, 1.83), r=.21, tilt=42, foot=(-.36, .70, 2.12))
    V.body(dial(fr((-.36, 1.12, 2.036), BACK), "sheet_dials", 0, 0, .05), dial(fr((-.22, 1.12, 2.036), BACK), "sheet_dials", .1, 0, .03))
    V.body(pipe([(-.10, .90, 1.75), (-.12, 1.22, 1.60)], .009, "chrome", 6), place(lathe([(0, -.02), (.02, 0), (0, .02)], "black_plastic", 8), T(-.12, 1.23, 1.595)))
    # fork seen under the nose
    V.both(pipe([(.115, .37, 1.95), (.125, .60, 1.90), (.10, .80, 1.82)], .028, "chassis", 8, .05, dens=.4))
    V.body(tube([(-.13, .37, 1.95), (.13, .37, 1.95)], .022, "chassis", 8, dens=.4))
    # frame and bed
    ladder_frame(V, 1.95, -2.35, .36, .74, .13)
    leaf_axle(V, -1.18, .395, .42, .70, .72, 1.1)
    lorry_bed(V, .93, -2.47, .88, .99, .40, ribs=6, head=.30)
    V.both(place(mudguard(.46, .24, 25, 155), T(.72, .395, -1.18)))
    V.body(loft([(-.35, -.52, .66, .001, .001), (-.34, -.52, .66, .13, .13), (.34, -.52, .66, .13, .13), (.35, -.52, .66, .001, .001)], "chassis", 12, dens=.4).move(0, 0, .15),
           box(.36, .22, .26, "steel_dark", r=.01, seg=1, at=(.54, .66, .20), dens=.4), pipe([(.30, .62, 1.0), (.30, .56, -.6), (.55, .55, -.75), (.66, .52, -.78)], .024, "steel_dark", 6))
    V.both(box(.10, .13, .03, "black_enamel", r=.004, seg=1, at=(.66, .80, -2.45), dens=.4))
    round_lamp(V, "tail", (.70, .80, -2.47), .036, BACK)
    round_lamp(V, "amber", (.60, .80, -2.47), .030, BACK)
    V.body(plate(fr((.32, .77, -2.47), BACK), "sheet_plate_trike"))
    # tonight's load: fish boxes from the market, its own node
    cr = crate(.62, .17, .40)
    at = [T(x, .995 + .185 * j, .62 - .43 * i) @ R("y", (i * 7 + j * 5) % 5 - 2) for i in range(5) for j in range(3 if i < 3 else 2) for x in (-.33, .33)]
    V.add("load", spread(cr, at))
    V.add("load", spread(tube([(-.70, 1.02, 0), (-.68, 1.60, 0), (.68, 1.60, 0), (.70, 1.02, 0)], .010, "rope", 5, smooth=.05, n=2, dens=.4), [T(0, 0, z) for z in (.60, -.22)]))
    fw = truck_wheel(.37, .165, .215, "paint", segs=30, nuts=5)
    V.add("wheel_f", place(fw, T(0, .37, 1.95)))
    V.pivot("wheel_f", (0, .37, 1.95))
    rwheel = truck_wheel(.395, .195, .215, "paint", segs=30, nuts=5)
    for s, nm in ((1, "rl"), (-1, "rr")):
        m = T(s * .72, .395, -1.18) @ S(s, 1, 1)
        V.add("wheel_" + nm, place(rwheel, m) if s > 0 else dups(rwheel, m))
        V.pivot("wheel_" + nm, (s * .72, .395, -1.18))
    return V


@vehicle("flatbed_truck", variants=("b",))
def lorry(cache):
    V = Veh("flatbed_truck")
    pr.plate_sheet(cache, "lorry", "品 1", "40-29", commercial=True)
    pr.dial_sheet(cache)
    col = {"": "#355a7a", "b": "#5f6b3c"}
    paintwork("lorry", lambda n, var: col[var], dirt=0.95, chips=0.7, rust=0.25, low=.5, high=1.35, gloss=(0.12, 0.28), fade=0.1)
    use("lorry")
    SURF["roof_paint"] = SURF["paint_lorry"]
    pr.word_sheet(cache, "haulier", [("鬼瓦運送", 0.35, 0.155, 0.105, "#f1ead4", "fat", {"fit": 0.62}), ("東京都江東区", 0.35, 0.045, 0.036, "#f1ead4", "jp")], 0.70, 0.24, scheme="lorry")
    pr.word_sheet(cache, "oniwa", [("ONIWA", 0.30, 0.045, 0.055, "#efeee8", "sans", {"spacing": 1.9})], 0.60, 0.09, scheme="lorry")

    def ol(zf, zr, wf, wm, wr, rf=.17):
        return outline(zf, zr, wf, wm, wr, rf, .04, .07, .004, zm=1.9)
    ay, ar, za = .48, .60, 2.52
    low = Tub([(.62, ol(3.42, 1.02, .93, 1.04, 1.05)), (.84, ol(3.54, 1.02, .985, 1.07, 1.08)), (1.10, ol(3.58, 1.02, 1.00, 1.08, 1.085)), (1.34, ol(3.58, 1.02, .985, 1.07, 1.08)), (1.62, ol(3.50, 1.02, .93, 1.045, 1.065))],
              curve((1.02, 1.535), (2.0, 1.53), (2.7, 1.485), (3.3, 1.41), (3.58, 1.35)), r=.09, turn=66, ref=1.0,
              relief=lambda x, y, z: step(np.abs(x), .8, .95) * (.014 * bump(y, 1.30, .030) + .018 * step(y, .55, .7) * bump(np.hypot(z - za, y - ay), ar + .025, .032)))
    b, t = (1.50, dict(zf=2.12, zr=1.02, wf=.945, wm=.985, wr=.975, rf=.14, rr=.10, bow_f=.17, bow_r=.004)), (2.22, dict(zf=1.86, zr=1.045, wf=.86, wm=.905, wr=.90, rf=.13, rr=.10, bow_f=.13, bow_r=.004))
    house = Tub([(b[0], outline(**b[1])), (t[0], outline(**t[1]))], 2.215, r=.07, turn=78, ref=1.6)
    us = low.columns(.13, 9)
    uz = low.uz
    v = lambda z, y: (uz(z, y), y)
    arch = arch_line(low, za, ay, ar, .625, 18)
    g0 = [(low.ux(.90, .82), .82), (low.ux(.93, .86), .86), (low.ux(.93, 1.20), 1.20), (low.ux(.90, 1.24), 1.24)]
    top = lambda z: (uz(z, 1.45), float(low.vtop(uz(z, 1.45))))
    grooves = [[top(1.93), v(1.93, 1.1), v(1.90, .72), v(1.10, .72)], [top(1.10), v(1.10, 1.1), v(1.10, .72)]]
    V.both(skin(low.fn, low.shell_loop(.625, us), "paint", holes=[arch_hole(arch), [(-.02, .82)] + g0 + [(-.02, 1.24)], patch(low, 1.50, 1.05, .62, .213)], grooves=grooves, pts=low.lattice(us, (.72, .84, .96, 1.08, 1.20, 1.27, 1.33, 1.42), 3),
                w=.010, depth=.014, seg=.14, clear=.03))
    V.both(wheelhouse(low, arch, .62, lip=.03), underside(low, .64, [(za - ar - .01, za + ar + .01, .62)]))
    cap = Cap(low, us, extra=[(0, 1.625, 2.15), (0, 1.60, 2.8), (0, 1.53, 3.3), (.45, 1.60, 2.2), (.45, 1.575, 2.8), (0, 1.63, 1.6)], ring=.07)
    cap.relief = lambda x, z: .02 * bump(np.abs(x), 0, .09) * step(z, 2.1, 2.4) * (1 - step(z, 3.15, 3.42))
    hb = house._plan(np.linspace(0, house.L, 40), np.full(40, 1.54)) * [.955, 1]
    hb[0, 0] = hb[-1, 0] = 0
    hb[-1, 1] = hb[-2, 1] = 1.03
    V.both(skin(cap.fn, cap.loop() + [(float(x), float(-z)) for x, z in hb][::-1], "paint", pts=grid_pts(0, 1.1, -3.6, -1.0, .15, .18), seg=.14, clear=.035, w=.010, depth=.014,
                grooves=[[(0, -2.24), (.60, -2.22), (.74, -2.30), (.76, -3.30), (.62, -3.42), (0, -3.45)]]))
    # cab top
    k = house.knots
    uA = k[1] + (k[2] - k[1]) * .4
    ws = fillet([(0, 1.62), (uA, 1.62), (uA, 2.115), (0, 2.115)], .06, 3)
    hz = lambda z, y: (house.uz(z, y), y)
    s0 = uA + .065
    sw = rounded([(s0, 1.60), hz(1.17, 1.60), hz(1.17, 2.115), (s0, 2.115)], .04, 2)
    rw = fillet([(house.L, 2.06), (house.ux(.58, 2.06, True), 2.06), (house.ux(.58, 1.68, True), 1.68), (house.L, 1.68)], .05, 3)
    SURF["roof_paint"] = SURF["paint_lorry"]
    shellbox(V, house, 1.47, (1.55, 1.7, 1.9, 2.08), [[(-.02, 1.62)] + ws[1:-1] + [(-.02, 2.115)], [(house.L + .02, 2.06)] + rw[1:-1] + [(house.L + .02, 1.68)], sw],
             [[(s0 - .03, 1.48), (s0 - .03, 2.165), hz(1.10, 2.165), hz(1.10, 1.48)]], crown=.075, du=.16, bend=10, roof_step=(.14, .14), seg=.14, nr=5)
    V.window(house, ws, closed=False, trim="rubber", tw=.036, th=.012, seg=.14)
    V.window(house, rw, closed=False, trim="rubber", tw=.030, th=.010, seg=.14)
    V.window(house, sw, trim="rubber", tw=.020, th=.008, seg=.14)
    p, n = ring3(house.fn, [hz(1.66, 1.605), hz(1.63, 2.11)], -.006, .4, False)
    V.both(rail(p, n, half_round(.018, .012, 2, .01), "black_enamel", dens=.5))
    # face: a white-painted grille between paired lamps
    gl = [(0, .82)] + g0 + [(0, 1.24)]
    V.window(low, gl, closed=False, trim="chrome", tw=.030, th=.016, depth=.06, glass=False, frame="black_enamel", seg=.14)
    V.both(skin(low.fn, gl, "black_enamel", off=-.06, seg=.2, dens=.4))
    for i in range(7):
        y = .87 + i * .053
        V.both(rail(*ring3(low.fn, [(0, y), (low.ux(.46, y), y)], -.022, .24, False), half_round(.026, .018, 2, .012), "cream_plastic", dens=.6))
    V.both(rail(*ring3(low.fn, [(low.ux(.25, .83), .83), (low.ux(.25, 1.23), 1.23)], -.015, .5, False), half_round(.03, .018, 2, .012), "cream_plastic", dens=.6))
    for x in (.585, .790):
        headlamp(V, (x, 1.03, plan_z(low, x, 1.03) - .004), r=.083, deep=.06, segs=22)
    bar_lamp(V, "amber", (.80, .76, plan_z(low, .80, .76) + .004), .13, .05, (.15, 0, 1))
    V.body(sign(low, "sheet_oniwa", 1.305, .60, .09, .60, .09, .006))
    # channel bumper with tow hooks
    V.body(box(2.10, .20, .06, "black_enamel", r=.02, seg=1, at=(0, .60, 3.66)), box(2.10, .035, .10, "black_enamel", r=.006, seg=1, at=(0, .69, 3.62), dens=.6))
    V.both(box(.10, .10, .22, "chassis", r=.006, seg=1, at=(.40, .60, 3.52), dens=.4), pipe([(.42, .62, 3.70), (.42, .60, 3.78), (.42, .54, 3.76), (.42, .53, 3.70)], .014, "steel_dark", 6, .02, 2))
    V.body(plate(fr((-.60, .60, 3.693), FRONT), "sheet_plate_lorry", .33, .165))
    badge(V, low, "sheet_haulier", 1.50, 1.05, .62, .213, .70, .24)
    V.both(handle(low.spot(uz(1.20, 1.36), 1.36), .14), box(.30, .035, .55, "chassis", r=.008, seg=1, at=(.92, .52, 1.52), dens=.5), pipe([(.80, .70, 1.35), (.95, .52, 1.35)], .015, "chassis", 6, 0),
           pipe([(.80, .70, 1.70), (.95, .52, 1.70)], .015, "chassis", 6, 0), arm_mirror((1.0, 1.60, 1.98), (1.19, 1.86, 2.08), .15, .26))
    line(V, low, [(z, 1.30) for z in np.linspace(3.30, 1.04, 24)], .020)
    V.body(wipers(house, [(-.50, 1.60, 60), (.14, 1.60, 60)], .42))
    # cab inside
    V.body(box(1.90, .02, 1.25, "floor_rubber", r=.002, seg=1, at=(0, .86, 1.62), dens=.5), box(.60, .28, .62, "black_enamel", r=.05, seg=1, at=(0, 1.0, 1.98), dens=.4), box(1.88, .58, .03, "black_enamel", r=.002, seg=1, at=(0, 1.13, 2.22), dens=.3),
           place(bench(1.76, .48, "vinyl_black", back=.52), T(0, 1.10, 1.20)), box(1.7, .24, .42, "black_enamel", r=.004, seg=1, at=(0, .98, 1.40), dens=.3), box(1.80, .20, .20, "paint", r=.04, seg=1, at=(0, 1.49, 1.98), dens=.5))
    V.both(skin(low.fn, [v(2.1, .84), v(1.06, .84), v(1.06, 1.50), v(2.1, 1.50)], "vinyl_grey", off=-.06, flip=True, seg=.5, dens=.4))
    V.seat("driver", -.48, 1.27, 1.34)
    V.seat("front", .48, 1.27, 1.34)
    steering(V, (-.48, 1.52, 1.76), r=.235, tilt=48, foot=(-.48, .92, 2.16), spokes=3, rim=.013)
    V.body(dial(fr((-.48, 1.51, 1.878), BACK), "sheet_dials", 0, 0, .06), dial(fr((-.33, 1.51, 1.878), BACK), "sheet_dials", .1, 0, .036), dial(fr((-.63, 1.51, 1.878), BACK), "sheet_dials", .2, 0, .036),
           pipe([(-.05, 1.12, 1.85), (-.08, 1.50, 1.66)], .011, "steel_dark", 6), place(lathe([(0, -.025), (.025, 0), (0, .025)], "black_plastic", 8), T(-.08, 1.51, 1.655)))
    # chassis and bed
    ladder_frame(V, 3.55, -3.55, .42, .80, .20, 6)
    leaf_axle(V, za, .48, .42, .86, .78, 1.2, drive=False)
    leaf_axle(V, -1.78, .48, .48, .86, .78, 1.4)
    lorry_bed(V, .86, -3.62, 1.13, 1.13, .42, ribs=5, head=.45, cross=8, split=2)
    V.both(pipe([(.98, 1.55, .90), (.98, 2.14, .90), (0, 2.14, .90)], .022, "paint", 8, .08, 3), box(.03, .03, 1.95, "paint", r=.002, seg=1, at=(0, 0, 0)).at(T(.49, 1.85, .90) @ R("y", 90) @ S(1, 1, .5)))
    V.both(box(.03, .24, .56, "rubber", r=.002, seg=1, at=(0, 0, 0), dens=.4).at(T(.93, .62, -2.42) @ R("y", 90)))
    V.body(loft([(-.42, .74, .72, .001, .001), (-.41, .74, .72, .20, .20), (.41, .74, .72, .20, .20), (.42, .74, .72, .001, .001)], "chassis", 14, dens=.4).move(0, 0, -.10), box(.40, .30, .50, "chassis", r=.02, seg=1, at=(-.76, .74, .20), dens=.4),
           pipe([(.30, .62, 2.6), (.30, .58, -.2), (.34, .60, -1.2), (.95, .56, -1.0)], .034, "steel_dark", 7))
    V.body(place(spare_wheel(), T(0, .62, -2.95)))
    V.both(box(.16, .15, .03, "black_enamel", r=.004, seg=1, at=(.80, .88, -3.60), dens=.4))
    round_lamp(V, "tail", (.84, .88, -3.62), .042, BACK)
    round_lamp(V, "amber", (.74, .88, -3.62), .036, BACK)
    V.body(plate(fr((.36, .88, -3.62), BACK), "sheet_plate_lorry"))
    f = truck_wheel(.48, .225, .275, "paint", segs=32, nuts=8)
    r = truck_wheel(.48, .225, .275, "paint", dual=.29, segs=32, nuts=8, front=False)
    put_wheels(V, f, {"fl": (.88, .48, za), "fr": (-.88, .48, za)})
    put_wheels(V, r, {"rl": (.86, .48, -1.78), "rr": (-.86, .48, -1.78)})
    return V


def spare_wheel():
    """The spare, slung flat under the tail."""
    from tv_parts import tyre
    return [tyre(.48, .225, .275, 20), lathe([(.27, .06), (.10, .02), (0, .02)], "chassis", 16, dens=.4)]
