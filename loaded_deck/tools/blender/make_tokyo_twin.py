"""The 305 cc twin the thunder tribe rides: modelled and baked with the vehicle kit's own tools
(tv_*.py), but kept in a file of its own, because unlike the rest it leans, falls over and
turns its whole front end.

    blender -b -P make_tokyo_twin.py -- [--draft] [--size 2048] [--samples 32] [--cache dir] [--out dir]

Blender 5.3: 5.2 wipes the sheet between one part and the next.

Writes tokyo_twin.gltf + .bin, twin_color/_normal/_arm (and _b, _c for the other two paint
schemes) and tokyo_twin.json. The make, "Shiranami" (white waves), is invented. Its size is that
of the 305 cc sports twins of 1961-67: 1.295 m between the axles, 18-inch wheels, and an engine
with two upright cylinders and the camshaft above them. No drawing or photo was traced.

Frame as the others: +Z the nose, +X its left, +Y up, y = 0 on the ground. Wheel sizes, the
wheelbase and the rake must stay as they are in src/tokyo/Motorbike.h.
"""
import json
import math
import os
import sys
import time

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

import tv_bake  # noqa: E402
import tv_print as pr  # noqa: E402
from tv_geo import R, S, T, dups, grid, lathe, place, rad, ring_of, spread, tube  # noqa: E402
from tv_parts import AX, BACK, Veh, card, dial, fr, loft, plate, round_lamp, tyre  # noqa: E402
from tv_shell import box  # noqa: E402
from tv_surface import SURF, paintwork, use  # noqa: E402

NAME, VARIANTS = "twin", ("b", "c")
ZF, ZR, RF, RR = 0.6475, -0.6475, 0.310, 0.315
RAKE = rad(26)


def wheel(r, w, drum, wide):
    """Laced: a chromed rim, thirty-six spokes crossed three times, a full-width alloy drum."""
    a, rim = w / 2, r - 0.076
    out = [tyre(r, w, rim, 40),
           lathe([(rim - .002, -a * .80), (rim + .006, -a * .72), (rim - .016, -a * .30), (rim - .018, 0), (rim - .016, a * .30), (rim + .006, a * .72), (rim - .002, a * .80), (rim - .010, a * .70), (rim - .026, a * .25), (rim - .026, -a * .25), (rim - .010, -a * .70), (rim - .002, -a * .80)], "chrome", 48),
           lathe([(0, -wide), (.030, -wide), (.032, -wide * .82), (drum * .92, -wide * .78), (drum, -wide * .62), (drum, -wide * .30), (drum * .86, -wide * .22), (drum * .86, wide * .22), (drum, wide * .30), (drum, wide * .62), (drum * .92, wide * .78), (.032, wide * .82), (.030, wide), (0, wide)], "alu_cast", 36)]
    sp = []
    for k in range(18):
        for s in (1, -1):
            t0 = math.tau * k / 18 + (0 if s > 0 else math.tau / 36)
            t1 = t0 + (.62 if k % 2 else -.62)
            p, q = (drum * math.cos(t0), s * wide * .46, drum * math.sin(t0)), ((rim - .020) * math.cos(t1), s * a * .10, (rim - .020) * math.sin(t1))
            sp.append(tube([p, q], .0017, "chrome", 4, caps=False, dens=.35))
    return place([out, sp], AX)


def fins(w, d, n, y0, step, mat, r=.010):
    return spread(box(w, .0045, d, mat, r=.002, seg=1, cut=9, dens=.7), [T(0, y0 + step * i, 0) for i in range(n)])


def twin(cache):
    V = Veh(NAME)
    pr.plate_sheet(cache, "twin", "品", "3-05", w=0.20, h=0.125)
    pr.dial_sheet(cache)
    tank = {"": "#8f1d18", "b": "#101114", "c": "#1f4a78"}
    trim = {"": "#c9c6bd", "b": "#d8cfb2", "c": "#d9d4c4"}
    paintwork("twin", lambda n, var: tank[var], dirt=.45, chips=.4, rust=.05, low=.2, high=.9)
    paintwork("twin_trim", lambda n, var: trim[var], dirt=.5, chips=.4, rust=.05, low=.2, high=.9)
    use("twin")
    pr.word_sheet(cache, "shiranami", [("Shiranami", 0.08, 0.020, 0.034, "#f4efe2", "script")], 0.16, 0.05, scheme="twin")

    # --- frame: a backbone, one down tube, a cradle of the engine itself
    head_low, head_top = np.array([0, .655, .425]), np.array([0, .815, .347])
    V.body(tube([tuple(head_low), tuple(head_top)], .031, "black_enamel", 14),
           tube([(0, .785, .355), (0, .765, .10), (0, .700, -.20), (0, .600, -.34)], .021, "black_enamel", 9, smooth=.10, n=4),
           tube([(0, .690, .400), (0, .560, .322), (0, .330, .222)], .019, "black_enamel", 9, smooth=.06, n=3),
           tube([(0, .600, -.34), (0, .330, -.285)], .024, "black_enamel", 9))
    V.both(tube([(.02, .690, -.18), (.095, .690, -.34), (.105, .705, -.60), (.090, .735, -.690)], .0125, "black_enamel", 7, smooth=.08, n=3),
           tube([(.035, .345, -.28), (.090, .480, -.42), (.105, .700, -.60)], .0115, "black_enamel", 7, smooth=.05, n=3),
           # swinging arm, its shocks: chrome shroud, spring, body
           tube([(.105, .338, -.27), (.108, .325, -.45), (.092, RR, ZR)], .0155, "black_enamel", 8, smooth=.06, n=2),
           box(.012, .050, .080, "steel_dark", r=.005, seg=1, at=(.095, RR, ZR - .010)),
           place(lathe([(.015, 0), (.015, .006), (.009, .010), (.009, .020), (0, .021)], "chrome", 8), T(.101, RR, ZR), R("z", -90)))
    a, b = np.array([.128, .355, -.575]), np.array([.122, .688, -.520])
    d = (b - a) / np.linalg.norm(b - a)
    L = float(np.linalg.norm(b - a))
    V.both(place([lathe([(0, 0), (.016, 0), (.018, .02), (.018, .10), (.0265, .105), (.0265, .115), (.012, .118), (.012, L - .15), (.0285, L - .15), (.0285, L - .03), (.018, L - .012), (0, L - .010)], "chrome", 14),
                  tube([(.0205 * math.cos(t), .115 + (L - .27) * t / (math.tau * 6), .0205 * math.sin(t)) for t in np.linspace(0, math.tau * 6, 66)], .0034, "steel_dark", 4, dens=.4)], fr(a, d)))
    # --- engine: a horizontally split crankcase, two pots leaning forward a hair, one cam box
    V.body(loft([(-.225, 0, .335, .085, .055, 3.0), (-.20, 0, .335, .125, .088, 3.2), (-.05, 0, .325, .150, .102, 3.4), (.10, 0, .318, .152, .100, 3.4), (.205, 0, .318, .130, .078, 3.0), (.232, 0, .318, .085, .045, 2.8)], "alu_cast", 22),
           box(.180, .030, .260, "alu_cast", r=.010, seg=1, at=(0, .215, .03)),
           spread(box(.170, .010, .008, "alu_cast", r=.002, seg=1, dens=.5), [T(0, .200, -.07 + .025 * i) for i in range(9)]))
    for s in (1, -1):  # side covers: the alternator's round one on the left, the clutch's on the right
        big, zc = (.078, .115) if s > 0 else (.092, -.035)
        V.body(place(lathe([(big * 1.05, -.012), (big * 1.04, .012), (big * .97, .022), (big * .80, .027), (big * .30, .031), (0, .032)], "alu", 30), T(s * .142, .325, zc), R("z", -90 * s)),
               place(lathe([(.052, -.010), (.050, .012), (.040, .019), (0, .021)], "alu", 22), T(s * .138, .330, zc + (-.165 if s > 0 else .165)), R("z", -90 * s)),
               spread(place(lathe([(.0055, 0), (.0055, .004), (0, .0045)], "steel_dark", 6, dens=.5), R("z", -90 * s)), [T(s * .164, .325 + big * .90 * math.sin(t), zc + big * .90 * math.cos(t)) for t in np.linspace(0, math.tau, 7)[:-1]]))
    pot = T(0, .405, .075) @ R("x", 8)
    V.body(place([box(.205, .125, .125, "alu_cast", r=.020, seg=1, at=(0, .062, 0)), fins(.262, .176, 9, .012, .0128, "alu_cast"),
                  box(.225, .070, .140, "alu_cast", r=.018, seg=1, at=(0, .160, 0)), fins(.272, .186, 5, .136, .0135, "alu_cast"),
                  box(.235, .045, .118, "alu", r=.020, seg=2, at=(0, .214, 0)), box(.046, .215, .150, "alu_cast", r=.012, seg=1, at=(0, .110, 0))], pot))
    for s in (1, -1):
        V.body(place([place(lathe([(.036, 0), (.036, .010), (.028, .016), (0, .018)], "alu", 16), T(s * .118, .214, 0), R("z", -90 * s)),
                      tube([(s * .062, .175, .080), (s * .068, .215, .118), (s * .048, .300, .085), (s * .022, .345, .020)], .0035, "rubber", 5, smooth=.03, n=2),
                      lathe([(.009, 0), (.009, .018), (.006, .022), (.006, .036), (0, .037)], "canvas_white", 8, dens=.5).at(T(s * .062, .166, .085) @ R("x", 70))], pot))
        # carburettor, its bell mouth and the pipe out of the front: straight through, no baffle
        V.body(place(lathe([(.021, -.075), (.021, -.045), (.026, -.040), (.026, .010), (.022, .016), (.022, .035), (.030, .062), (.034, .066), (.030, .064), (.019, .034), (0, .032)], "alu_cast", 14), T(s * .066, .585, -.075), R("x", -84)),
               place(lathe([(.017, 0), (.018, .030), (.015, .040), (.006, .044), (0, .044)], "alu", 12), T(s * .066, .600, -.075)),
               place(lathe([(0, 0), (.018, .002), (.020, .010), (.020, .034)], "alu", 12), T(s * .066, .530, -.075)))
        V.body(tube([(s * .068, .560, .165), (s * .085, .555, .225), (s * .112, .470, .290), (s * .122, .330, .275), (s * .130, .235, .150), (s * .136, .225, -.180)], .0190, "chrome", 12, smooth=.075, n=6),
               place(lathe([(.027, 0), (.029, .006), (.029, .014), (.022, .018)], "alu", 14), fr((s * .067, .562, .155), (.05 * s, -.10, 1))),
               place(lathe([(.0195, 0), (.024, .020), (.030, .18), (.043, .50), (.045, .52), (.0445, .53), (.040, .52), (.026, .17), (0, .16)], "chrome", 18), fr((s * .136, .225, -.175), (.035 * s, .055, -1))),
               tube([(s * .140, .250, -.40), (s * .108, .330, -.36)], .007, "black_enamel", 6))
        # rear-set pegs, and the levers under them
        V.body(tube([(s * .095, .345, -.300), (s * .200, .352, -.305)], .008, "steel_dark", 6), tube([(s * .130, .352, -.302), (s * .215, .353, -.306)], .0135, "rubber", 8),
               tube([(s * .150, .325, -.300), (s * .150, .322, -.170), (s * .195, .330, -.165)], .006, "chrome", 6, smooth=.02, n=2))
    # chain, on the left, inside its half guard
    V.body(box(.006, .012, .400, "steel_dark", r=.002, seg=1, at=(.070, .357, -.440)), box(.006, .012, .400, "steel_dark", r=.002, seg=1, at=(.070, .272, -.440)),
           place(lathe([(.030, -.003), (.062, -.003), (.064, 0), (.062, .003), (.030, .003)], "steel_dark", 28), T(.070, RR, ZR), R("z", -90)),
           box(.020, .030, .360, "black_enamel", r=.006, seg=1, at=(.072, .378, -.420)))
    # --- tank: long and shallow, chromed cheeks, rubber where the knees go
    st = [(-.075, 0, .800, .030, .020, 2.0), (-.065, 0, .800, .070, .046, 2.2), (.02, 0, .806, .104, .076, 2.6), (.14, 0, .812, .124, .090, 2.8), (.26, 0, .816, .126, .092, 2.7), (.345, 0, .815, .098, .078, 2.4), (.385, 0, .812, .055, .045, 2.1), (.395, 0, .811, .020, .015, 2.0)]
    V.body(loft(st, "paint", 30))
    for s in (1, -1):
        V.body(loft([(.03, s * .058, .782, .040, .030, 2.4), (.06, s * .080, .786, .034, .044, 2.4), (.17, s * .100, .790, .031, .052, 2.4), (.27, s * .099, .792, .031, .050, 2.4), (.335, s * .076, .792, .028, .032, 2.4)], "chrome", 28),
               loft([(-.045, s * .066, .790, .012, .022, 2.6), (-.01, s * .080, .788, .022, .040, 2.6), (.05, s * .096, .788, .022, .044, 2.6), (.085, s * .108, .788, .012, .024, 2.6)], "rubber", 24),
               place(card(.110, .034, "sheet_shiranami", 0, 0, .16, .05), fr((s * .1335, .800, .225), (s, .05, 0))))
    V.body(place(lathe([(.030, -.004), (.031, .010), (.027, .016), (.010, .019), (0, .019)], "chrome", 18), T(0, .9035, .20)),
           spread(lathe([(.0035, 0), (0, .0015)], "steel_dark", 5, dens=.3), [T(.02, .921, .2), T(-.02, .921, .2)]))
    # --- the racing saddle: one place, and a hump to push back against
    V.body(loft([(-.665, 0, .800, .020, .015, 2.2), (-.655, 0, .806, .088, .046, 2.4), (-.60, 0, .815, .118, .062, 2.6), (-.52, 0, .812, .124, .056, 2.6), (-.475, 0, .790, .124, .034, 2.8), (-.30, 0, .778, .124, .029, 2.8), (-.16, 0, .782, .100, .030, 2.8), (-.095, 0, .786, .070, .024, 2.6), (-.085, 0, .786, .030, .010, 2.4)], "vinyl_black", 26),
           loft([(-.675, 0, .770, .060, .012, 2.6), (-.62, 0, .762, .120, .018, 2.8), (-.30, 0, .752, .122, .016, 2.8), (-.12, 0, .756, .080, .014, 2.6)], "paint_twin_trim", 20))
    V.seat("driver", 0, .835, -.315)
    # side covers over the battery and the tools; oil down the right-hand one is in the paint
    V.both(loft([(-.330, .088, .560, .012, .030, 2.4), (-.305, .096, .565, .020, .070, 2.6), (-.19, .102, .575, .022, .082, 2.8), (-.085, .092, .580, .018, .064, 2.6), (-.065, .080, .580, .008, .026, 2.4)], "paint_twin_trim", 30))
    V.body(box(.15, .16, .20, "black_enamel", r=.012, seg=1, at=(0, .585, -.20)))

    # --- back guard, lamp, plate
    def guard(r, zc, yc, tr, a0, a1, off):
        def fn(u, v):
            a, b = rad(a0 + (a1 - a0) * u), math.pi * (v - .5) * 1.05
            q = r + tr * .55 * math.cos(b) + off
            return (tr + off) * math.sin(b), yc + q * math.sin(a), zc + q * math.cos(a)
        return fn
    V.body(grid(guard(.335, ZR, RR, .058, 45, 205, 0), 22, 8, "paint_twin_trim"), grid(guard(.335, ZR, RR, .058, 45, 205, -.003), 22, 6, "under", flip=True, dens=.4))
    V.both(tube([(.056, .655, -.70), (.075, .690, -.715), (.088, .728, -.680)], .005, "chrome", 5))
    round_lamp(V, "tail", (0, .545, -.985), .030, BACK, mirror=False, h=.022, segs=18)
    V.body(box(.050, .060, .070, "alu_cast", r=.012, seg=1, at=(0, .545, -.955)), plate(fr((0, .425, -.990), (0, .30, -1)), "sheet_plate_twin", .20, .125), box(.04, .14, .012, "steel_dark", r=.003, seg=1, at=(0, .465, -.965)))
    # prop stand, folded up along the left
    V.body(tube([(.085, .235, .06), (.110, .225, -.10), (.125, .215, -.20)], .009, "steel_dark", 6, smooth=.03, n=2))

    # --- everything that turns with the bars
    down = np.array([0, -math.cos(RAKE), math.sin(RAKE)])
    axle = np.array([0, RF, ZF])
    fwd = np.array([0, math.sin(RAKE), math.cos(RAKE)])  # square to the fork, forward
    st = []
    for s in (1, -1):
        x = np.array([s * .092, 0, 0])
        at = lambda k, x=x: tuple(axle + x - down * k)  # k metres up the leg from the axle
        M = fr(at(0), -down)
        st += [place(lathe([(0, -.030), (.017, -.028), (.024, -.010), (.024, .015), (.021, .030), (.021, .245), (.024, .250), (.024, .262), (.016, .264)], "alu", 16), M),
               place(lathe([(.017, .26), (.017, .34), (.030, .345), (.031, .36)], "chrome", 14), M),
               place(lathe(sum([[(.031, .345 + .012 * i), (.024, .351 + .012 * i)] for i in range(9)], []), "rubber", 14, dens=.7), M),
               place(lathe([(.027, .45), (.030, .455), (.030, .620), (.026, .628), (.020, .628)], "paint", 16), M),
               place(lathe([(.012, 0), (.014, .004), (.014, .010), (.008, .014), (0, .015)], "chrome", 8), T(s * .115, RF, ZF), R("z", -90 * s))]
    crown = lambda k: tuple(axle - down * k - fwd * .045)
    turn = np.eye(4)
    turn[:3, :3] = np.column_stack([[1, 0, 0], -down, fwd])
    for k, th in ((.470, .030), (.625, .022)):
        m = turn.copy()
        m[:3, 3] = crown(k) + fwd * .020
        st.append(place(box(.250, th, .075, "alu_cast" if k > .5 else "black_enamel", r=.010, seg=2), m))
    st += [tube([(-.092, RF, ZF), (.092, RF, ZF)], .009, "steel_dark", 8),
           place(lathe([(.020, 0), (.022, .008), (.012, .016), (0, .017)], "chrome", 12), fr(np.array(crown(.636)), -down))]
    # front guard, short, on two stays a side
    st += [grid(guard(.330, ZF, RF, .054, 52, 150, 0), 18, 8, "paint_twin_trim"), grid(guard(.330, ZF, RF, .054, 52, 150, -.003), 18, 6, "under", flip=True, dens=.4)]
    for s in (1, -1):
        st += [tube([(s * .092, RF + .02, ZF), (s * .060, RF + .330 * math.sin(rad(143)), ZF + .330 * math.cos(rad(143)))], .0035, "chrome", 5), tube([(s * .092, RF + .15, ZF - .07), (s * .057, RF + .335, ZF - .02)], .005, "chrome", 5)]
    # headlamp in its shell, the dial let into the top of it
    lamp = np.array([0, .800, .545])
    st += [place(lathe([(0, -.125), (.035, -.118), (.066, -.085), (.083, -.040), (.088, -.010), (.092, -.004), (.093, .008), (.088, .018), (.080, .016), (.078, -.004)], "paint", 28), fr(lamp, (0, -.04, 1))),
           place(lathe([(.091, -.004), (.095, .002), (.094, .012), (.086, .019), (.079, .015)], "chrome", 28), fr(lamp, (0, -.04, 1))),
           place(lathe([(.080, .0), (.060, -.030), (0, -.042)], "reflector", 20, dens=.6), fr(lamp, (0, -.04, 1)))]
    for s in (1, -1):
        st.append(tube([(s * .084, .800, .500), (s * .094, .800, .455)], .010, "chrome", 8))
    st += [dial(fr((0, .882, .480), (0, 1, -.42)), "sheet_dials", 0, 0, .040)]
    # bars: clipped low, dropped and swept back
    for s in (1, -1):
        g0, g1 = np.array([s * .195, .800, .335]), np.array([s * .318, .772, .262])
        d = (g1 - g0) / np.linalg.norm(g1 - g0)
        st += [tube([(0, .868, .392), (s * .080, .868, .400), (s * .150, .842, .395), tuple(g0), tuple(g1)], .0110, "chrome", 9, smooth=.04, n=4),
               tube([tuple(g1 - d * .118), tuple(g1 + d * .006)], .0170, "rubber", 10),
               tube([tuple(g1 - d * .135 + [0, .004, .016]), tuple(g1 - d * .10 + [0, .000, .052]), tuple(g1 + d * .012 + [0, -.006, .046])], .0050, "alu", 6, smooth=.02, n=2),
               place(lathe([(.017, -.012), (.019, -.008), (.019, .010), (.015, .013)], "alu_cast", 12), fr(g1 - d * .135, d)),
               tube([tuple(g1 - d * .12 + [0, -.002, .030]), (s * .150, .770, .470), (s * .060, .700, .450), (s * .050, .600, .420)], .0040, "rubber", 5, smooth=.06, n=3)]
    st += [tube([(-.225, .800, .330), (-.170, .760, .490), (-.112, .560, .560), (-.095, .345, .600)], .0045, "rubber", 5, smooth=.08, n=3)]
    V.add("steering", st)
    for v in ("", *("_" + q for q in VARIANTS)):
        V.pivot("steering" + v, crown(.55))
    V.facts["steering_axis"] = [round(float(q), 5) for q in -down]
    V.add("fork_lamps", place(lathe([(.080, 0), (.066, .010), (.035, .018), (0, .021)], "lamp_head", 24), fr(lamp + [0, 0, .008], (0, -.04, 1))))
    V.facts["headlamp"] = [round(float(q), 4) for q in lamp]
    V.facts["grips"] = [[.262, .787, .295], [-.262, .787, .295]]
    V.facts["pegs"] = [[.185, .366, -.303], [-.185, .366, -.303]]

    f = wheel(RF, .078, .088, .068)
    V.add("wheel_f", place(f, T(0, RF, ZF)))
    V.pivot("wheel_f", (0, RF, ZF))
    V.add("wheel_r", place(wheel(RR, .088, .086, .066), T(0, RR, ZR)))
    V.pivot("wheel_r", (0, RR, ZR))
    return V


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    root = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
    opt = {"--size": "2048", "--samples": "32", "--cache": os.path.join(root, "build", "tokyo_twin"), "--out": os.path.join(root, "loaded_deck", "assets", "models")}
    for i, a in enumerate(argv):
        if a in opt:
            opt[a] = argv[i + 1]
    cache, out = opt["--cache"], opt["--out"]
    os.makedirs(cache, exist_ok=True)
    t = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tv_bake.reset()
    V = twin(cache)
    count = {k: sum(len(q) - 2 for p in v for q in p.f) for k, v in V.nodes.items()}
    print("modelled:", count, sum(count.values()), flush=True)
    if "--draft" in argv:
        tv_bake.draft(os.path.join(cache, "twin_draft.blend"), V.nodes)
        return
    plain = {k: q for k, q in V.nodes.items() if k.endswith("_lamps")}
    objs = tv_bake.bake_set(NAME, {k: q for k, q in V.nodes.items() if k not in plain}, out, int(opt["--size"]), int(opt["--samples"]), VARIANTS)
    rows = []
    for k, o in objs.items():
        a = tv_bake.mesh_arrays(o)
        rows.append((k, NAME, a))
        if k in (NAME + "_body", NAME + "_steering"):
            rows += [(f"{k}_{v}", f"{NAME}+{v}", a) for v in VARIANTS]
    for k, items in plain.items():
        rows += [(k, mat, a) for mat, a in tv_bake.plain_arrays(k, items)]
    tv_bake.write_gltf(os.path.join(out, "tokyo_twin.gltf"), rows, V.pivots)
    with open(os.path.join(out, "tokyo_twin.json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump({"about": "Loaded Deck: the thunder tribe's twin. Written by loaded_deck/tools/blender/make_tokyo_twin.py.", "triangles": sum(len(a[3]) for k, m, a in rows if "+" not in m),
                   "pivots": {k: [round(q, 4) for q in v] for k, v in V.pivots.items()}, **V.facts}, fh, indent=1)
        fh.write("\n")
    print(f"done in {time.time() - t:.0f} s", flush=True)


main()
