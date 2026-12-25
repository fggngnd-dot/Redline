"""The one-offs, third set: muscle, the city's own, and the sixties slab."""
from car import *
from specs_a import WW
CARS = {}
REDLINE = ((.40, .455, (.62, .05, .04)))


def nightmayor():
    """1968 armoured four-door: hidden lamps in a full-width black grille, thick window frames, solid steel wheels, a dome-lined trunk nobody explains."""
    L = 5.42
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .90, .50, .69, .035); grl(c, g, (-.90, .90, .50, .69), "slats", BLK, .021, .010, .03, .05, .007)
        for x in (.70,):  # lamp doors, shut
            P, n = c.tprobe.front(x, .595); prism(h, fillet([(-.17, -.075), (.17, -.075), (.17, .075), (-.17, .075)], .012, 4), P - (0, 0, .030), Xl, Yu, .010, BLK, .003); [box(h, P + (0, -.06 + .02 * i, -.018), (.165, .004, .003), DARK, None, .001) for i in range(7)]
        bumper(c.lone, c.tub, .435, .055, .035, .035, fine=f); lamps(c, [(.62, .335, .040)], lk=IND, deep=.03); P, n = c.tprobe.front(.30, .33); round_lamp(h, P + (0, 0, .04), .052, Zf, HEAD, fine=f, deep=.05)
        bumper(c.lone, c.tub, .44, .055, .035, .035, front=False, fine=f); lamps(c, [(.80, .66, .062), (.62, .66, .062)], False, TAIL, deep=.04, bz=.012); lamps(c, [(.44, .66, .040)], False, REV, deep=.03)
        c.side_line([(1.35, .27), (4.0, .27)], .030, .007); P, N = c.tprobe.line(c.tprobe.side, [(z, .40) for z in np.linspace(c.z(1.45), c.z(3.95), 40)]); [bolt(h, P[i], N[i], .006, STEEL) for i in range(0, 40, 3)]  # the armour's fixings
    def after(c):
        c.fender_name("NIGHT MAYOR")
        p = c.lone
        for s in (-1, 1): P, n = c.tprobe.down(.86 * s, float(c.z(.45))); flag(p, P, s, (.05, .07, .16))
        P, n = c.tprobe.front(0, .72); prism(p, fillet([(0, -.05), (.04, -.01), (.035, .04), (-.035, .04), (-.04, -.01)], .006, 3), P, Xl, Yu, .009, GOLD, .002); text(p, "M", .045, P + (0, .002, .0098), Xl, Yu, BLK, .0005)
        P, n = c.tprobe.back(0, .56); plate(p, P + n * .012, n, num="MAYOR 1"); script(p, c.tprobe, c.tprobe.back, (0, .80), "THE NIGHT MAYOR", .042, CHR)
        for x in (.62, .70): q, n = c.tprobe.down(x, float(c.z(4.75))); cyl(p, q, q + (0, .02, 0), .012, CHR, 14); cyl(p, q, q + (0, .55, -.10), .0022, CHR, 8)
        for s in (-1, 1): P, n = c.tprobe.side(float(c.z(1.62)), .84); q = np.array([s * P[0], .84, P[2]]); lathe(p, [(0, -.07), (.045, -.06), (.066, -.02), (.070, .004), (.064, .010)], q + (s * .055, .055, .03), unit((s * .05, 0, 1)), BLK, 32); lathe(p, [(.064, .004), (.03, .014), (0, .016)], q + (s * .055, .055, .03), unit((s * .05, 0, 1)), HEAD, 28); cyl(p, q, q + (s * .05, .04, .0), .010, CHR, 10)
    return dict(slug="the-night-mayor", name="The Night Mayor", maker="Halden Special Vehicles", year=1968, L=L, W=1.99, H=1.41, wb=3.12, foh=.94, R=.358, rim=.200, tw=.235, trf=1.56, trr=1.56, clr=.15,
        body=dict(ends=(.07, 5.36), plan=[(.07, .93), (.9, .985), (2.6, .965), (4.0, 1), (5.36, .93)], rakef=[(0, .12), (.35, .05), (.6, .05), (.95, 0), (1, .01)], raker=[(0, .14), (.4, .03), (.7, 0), (1, .04)], yb=[(.07, .34), (.6, .24), (1.4, .21), (4.0, .21), (4.7, .28), (5.36, .36)], ys=[(.07, .785), (.9, .855), (2.0, .865), (3.0, .855), (3.9, .935), (4.7, .92), (5.36, .865)], yc=[(.07, .77), (.8, .855), (1.7, .915), (4.3, .93), (4.8, .90), (5.36, .84)], tuck=[(0, .90), (.22, .955), (.55, 1), (.70, .992), (1, .935)], pt=4.2, soft=.020, corner=(.24, .26), sq=(4.6, 4.2)),
        ar=dict(r=.40, h=.35, p=2.4), gh=dict(front=(1.78, 2.40), rear=(4.40, 3.76), hw=(.80, .60), roof=[(1.7, 1.39), (2.7, 1.41), (3.5, 1.40), (4.4, 1.32)], crown=.035, corner=(.26, .34), sq=(3.4, 3.2), soft=.03, ws=(.97, .92, .07, .92), edge=(.07, .075), win=[dict(to="door_front", f=(2.10, 2.60), r=(3.00, 3.00), rad=.02), dict(to="door_rear", f=(3.09, 3.09), r=(3.84, 3.64), rad=.03)], back=(2.44, 2.40, .16, .86), pillar=.055, trim=BLK, tw=.010, beltlk=CHR),
        doors=four(1.98, 0, 3.04, (3.60, 3.98), .90, 1.37, .78, "pull"), hood=dict(d=(.12, 1.76), hw=[(.1, .74), (1.8, .76)], rad=.04), trunk=dict(d=4.42, hw=.72, y=.58, rad=.05),
        cab=dict(lea=(.055, .05, .05), two=(.10, .09, .085), hip=(-.02, .49), rear=-.92, floor=.27, dash=.62, dashy=.90, back=-1.3, w=.79, seat="tuck", sw=.27, sback=.60, headrest=True, gauges="two", dface=WOOD2, wheel=(.39, .885, .30), miry=1.25, mirz=.22, shift="console", clutch=False, decor=WOOD, hx=.38, vents=True), steer=dict(style="spoke3", r=.20, rim=BLK, mark="H"),
        engine=dict(kind="v8", d=1.12, y=.42, cov=BLK), radiator=(.36, .36, .68, .40), exhaust=dict(x=.58, y=.26, r=.032, tips=2, lk=BLK), wheel=dict(style="dog", tread="modern", steel=BLK, rimlk=BLK, cap=.12, vents=16), brake=("disc", IRON, IRON), build=build, after=after)


def hustler():
    """1976 street-legal drag coupe: hood scoop, big slicks under stretched arches, chute, wheelie bars, lace of stripes."""
    L = 4.86
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .56, .575, .725, .02); grl(c, g, (-.56, .56, .575, .725), "egg", BLK, .032, .004, .02, .03, .006); lamps(c, [(.735, .655, .088)], bz=.012)
        s = c.take(c.face(rr(.60, .86, .485, .535, .01), True, 1.7)); skin_lamp(h, s, IND, .025, CHR, .004, fine=f)
        bumper(c.lone, c.tub, .445, .050, .05, .04, fine=f, style="box"); bumper(c.lone, c.tub, .46, .050, .045, .04, front=False, fine=f, style="box")
        s = c.take(c.face(rr(.42, .82, .61, .73, .012), False, 1.3)); a = s.cut(lambda P, A: P[:, 0] - .56); b = s.cut(lambda P, A: .555 - P[:, 0]); skin_lamp(h, a, TAIL, .04, CHR, .004, (0, .03), fine=f); skin_lamp(h, b, REV, .04, CHR, .004, fine=f)
    def after(c):
        p = c.parts["hood"]; z0, z1 = float(c.z(1.70)), float(c.z(.86)); f = c.fine; y0 = float(c.yc(c.z(1.3)))  # a tall snorkel scoop
        zz = np.linspace(z0, z1, 26); t = np.linspace(0, 1, 26); ht = .20 * sstep(-.05, .75, t); w = .17 + .09 * t; R = []
        for z, hh, ww in zip(zz, ht, w): a = np.linspace(0, np.pi, 33); R.append(np.c_[ww * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .42, float(c.yc(z)) - .02 + (hh + .02) * np.abs(np.sin(a)) ** .42, np.full(33, z)])
        loft(p, R, PNT, closed=False, flip=False); loft(p, [r * (.96, 1, 1) - (0, .012, 0) for r in R], BLK, closed=False, flip=True); m = R[-1]; tube(p, m, .012, PNT, 10); [box(p, (0, float(m[:, 1].max()) - .07 - .045 * i, z1 - .02), (.235, .004, .02), metal((.6, .1, .08), .3)) for i in range(3)]; [cyl(p, (x, float(m[:, 1].max()) - .1, z1 - .10), (x, float(m[:, 1].max()) - .1, z1 - .02), .050, ALU, 24) for x in (-.13, .0, .13)] if f else None
        for s in (-1, 1): P, n = c.tprobe.down(.52 * s, float(c.z(.42))); cyl(p, P - (0, .01, 0), P + (0, .035, 0), .007, CHR, 12); lathe(p, [(.024, 0), (.024, .003), (0, .004)], P, n, CHR, 20)
        B = c.lone; yb = .30
        for s in (-1, 1):  # wheelie bars and the chute
            tube(B, [(s * .30, .36, c.S["zr"] - .10), (s * .32, .16, -c.L2 - .42)], .016, CHR, 12); tube(B, [(s * .30, .24, c.S["zr"] - .05), (s * .32, .16, -c.L2 - .42)], .014, CHR, 12); q = Part(); lathe(q, [(0, -.02), (.070, -.02), (.078, -.012), (.078, .012), (.070, .02), (0, .02)], (0, 0, 0), Xl, RUB, 32); lathe(q, [(.05, .021), (0, .024)], (0, 0, 0), Xl, ALU, 24); B.ext(q.moved(t=(s * .32, .12, -c.L2 - .45)))
        for z in (.2, .45): tube(B, [(-.31, .27 - z * .16, -c.L2 + .10 - z), (.31, .27 - z * .16, -c.L2 + .10 - z)], .012, CHR, 10)
        o = np.array([0, .62, -c.L2 - .02]); lathe(B, [(0, .20), (.075, .195), (.095, .16), (.10, .05), (.10, 0), (0, 0)], o, -Zf, tone((.10, .11, .30)), 40); [tube(B, [(x, .62, -c.L2 + .1), (x, .56, -c.L2 - .04)], .014, CHR, 10) for x in (-.09, .09)]; text(B, "PULL", .035, o - (0, 0, .2015), -Xl, Yu, WHT, .0006); tube(B, catmull([o + (.05, .08, -.19), o + (.10, .10, -.25), o + (.12, .02, -.27)], 6), .005, RED, 8)
        q, n = c.tprobe.back(.0, .52); plate(B, np.array([-.34, .60, q[2]]) + n * .03, n, num="HUSTLE", w=.13, h=.065)
        for s in (-1, 1):  # numbers on the glass and names on the door, painted
            D = c.parts["door"] if s > 0 else None
        c.sign("door", "HUSTLER", .150, 2.36, .62, tone((.06, .05, .05))); c.sign(None, "427", .075, 1.46, .68, RED)
        # roll cage
        w = .60; a = [(-w, .30, -.42), (-w, .95, -.42), (-.50, 1.28, -.40), (.50, 1.28, -.40), (w, .95, -.42), (w, .30, -.42)]; tube(B, fillet_path(a, .10), .021, tone((.75, .12, .08)), 14); tube(B, [(-w, .52, -.42), (.52, 1.22, -.41)], .019, tone((.75, .12, .08)), 12); [tube(B, [(s * .48, 1.26, -.41), (s * .54, .55, -1.30)], .019, tone((.75, .12, .08)), 12) for s in (-1, 1)]; [tube(B, [(s * w, .62, -.42), (s * .66, .42, .50)], .019, tone((.75, .12, .08)), 12) for s in (-1, 1)]
    stripe = lambda P, c: np.minimum(.062 - np.abs(np.abs(P[:, 0]) - .115), (P[:, 1] - .60))
    side = lambda P, c: np.minimum.reduce([.045 - np.abs(P[:, 1] - np.interp(c.L2 - P[:, 2], [.5, 2.2, 4.86], [.44, .44, .60])), np.abs(P[:, 0]) - .70])
    return dict(slug="hustle-street-hustler", name="Hustle Street Hustler", maker="Halden", year=1976, L=L, W=1.84, H=1.37, wb=2.82, foh=.92, R=.325, rim=.190, tw=.170, Rr=.385, rimr=.190, twr=.330, trf=1.56, trr=1.44, clr=.15, tint=[(lambda P, c: np.maximum(stripe(P, c), side(P, c)), GLOSS((.055, .045, .05)))],
        body=dict(ends=(.05, 4.80), plan=[(.05, .93), (.9, .985), (2.4, .965), (3.6, 1), (4.8, .92)], rakef=[(0, .14), (.4, .03), (.7, 0), (1, .02)], raker=[(0, .14), (.4, .03), (.7, 0), (1, .03)], yb=[(.05, .36), (.6, .26), (1.35, .22), (3.4, .22), (4.1, .30), (4.8, .40)], ys=[(.05, .775), (.8, .86), (1.7, .875), (2.8, .865), (3.5, .93), (4.2, .92), (4.8, .87)], yc=[(.05, .765), (.7, .865), (1.6, .925), (3.6, .945), (4.2, .915), (4.8, .85)], tuck=[(0, .90), (.22, .965), (.55, 1), (.78, .985), (1, .94)], pt=3.8, soft=.024, corner=(.26, .28), sq=(4.0, 3.8)),
        ar=dict(r=.445, h=.425, p=2.1, y=.385, flare=(.030, .07)), gh=dict(front=(1.66, 2.26), rear=(3.98, 3.18), hw=(.745, .565), roof=[(1.6, 1.345), (2.5, 1.37), (3.1, 1.355), (4.0, 1.22)], crown=.035, corner=(.24, .32), sq=(3.4, 3.0), ws=(.98, .93, .05, .93), win=[dict(to="door", f=(1.92, 2.42), r=(2.92, 2.90), rad=.02), dict(f=(2.97, 2.95), r=(3.28, 3.12), rad=.02)], back=(2.40, 2.34, .12, .88), pillar=.030),
        doors=[dict(name="door", y=(.2, .9, 1.33), f=(1.82, 1.82, 2.36), r=(2.94, 2.94, 2.92), handle=(2.82, .785, "flap"), sill=.08)], hood=dict(d=(.12, 1.62), hw=[(.1, .68), (1.7, .69)], rad=.04), trunk=dict(d=4.00, hw=.66, y=.76, rad=.04),
        cab=dict(lea=(.06, .05, .05), two=(.60, .46, .02), hip=(-.10, .45), floor=.25, dash=.52, dashy=.885, back=-1.4, w=.72, sw=.235, seat="bolster", sback=.62, gauges="two", dstyle="pad", dface=ALU, wheel=(.37, .86, .16), miry=1.20, mirz=.06, clutch=True, radio=False, hx=.36), steer=dict(style="spoke3", r=.165, mark="H"),
        engine=dict(kind="v8", d=1.14, y=.46, cov=GOLD), radiator=(.32, .36, .68, .40), exhaust=dict(x=.40, y=.22, r=.034, tips=1), susp="leaf",
        wheel=dict(style="mag5", tread="rib", n=5, face=ALU, letters=(["HALDEN", "DRAG"], (.85, .85, .82), .026), dish=.3), wheelr=dict(style="mag5", tread="slick", dish=1.4, letters=(["HALDEN", "SLICK"], (.85, .85, .82), .040)), brake=("disc", IRON, RED), build=build, after=after)


def fillet_path(p, r):
    p = np.array(p, float); out = [p[0]]
    for a, b, c in zip(p, p[1:], p[2:]):
        u, v = unit(a - b), unit(c - b); k = min(r, .45 * np.linalg.norm(a - b), .45 * np.linalg.norm(c - b)); s, e = b + u * k, b + v * k; out += [(1 - t) ** 2 * s + 2 * t * (1 - t) * b + t * t * e for t in np.linspace(0, 1, 7)]
    return np.array(out + [p[-1]])


def lincoln():
    """1966 slab-sided limousine-sedan: knife-edge fender tops, centre-opening doors, a flat full-width grille."""
    L = 5.61
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .56, .53, .755, .018); grl(c, g, (-.56, .56, .53, .755), "egg", CHR, .036, .0032, .012, .03, .008); lamps(c, [(.86, .655, .076), (.695, .655, .076)], bz=.010)
        bumper(c.lone, c.tub, .44, .062, .045, .035, fine=f, style="box"); bumper(c.lone, c.tub, .45, .062, .035, .035, front=False, fine=f, style="box")
        s = c.take(c.face(rr(.56, .935, .57, .72, .012), False, 1.22)); skin_lamp(h, s, TAIL, .035, CHR, .006, (0, .022), fine=f); g2 = rr(-1, .54, .57, .72, .012); s = c.opening(g2, False, .03, BRUSH); [box(c.lone, c.tprobe.back(0, y)[0] + (0, 0, .012), (.53, .003, .010), CHR, None, .001) for y in np.arange(.59, .71, .022)]
        # bright rail along the whole fender top
        for a, b in ((.14, 5.50),):
            P, N = [], []
            for z in np.linspace(c.z(a), c.z(b), 110): i = np.argmin(np.abs(c.tub.G[:, c.tub.n1, 2] - z)); P.append(c.tub.G[i, c.tub.n1] + (.0, .004, 0))
            P = np.array(P); tube(h, P[:28], .0065, CHR, 8); tube(h, P[86:], .0065, CHR, 8); [tube(c.parts.setdefault(k, Part(k)), P[i:j], .0065, CHR, 8) for k, i, j in (("door_front", 39, 60), ("door_rear", 61, 79))]; tube(h, P[28:39], .0065, CHR, 8); tube(h, P[79:87], .0065, CHR, 8)
        c.side_line([(1.45, .275), (4.12, .275)], .026, .008); s = c.take(c.side(lambda z, y: rrect([c.z(.16) - z, z - c.z(.34), y - .57, .73 - y], .008))) if False else None; P, n = c.tprobe.side(float(c.z(.42)), .60); box(h, P, (.045, .018, .006), AMBL, frame(n), .003)
    def after(c):
        p = c.lone; q = c.parts["hood"]; P, n = c.tprobe.down(0, float(c.z(.20))); prism(q, fillet([(-.028, 0), (.028, 0), (.006, .075), (-.006, .075)], .004, 3), P + (0, .004, 0), Xl, Yu, .006, CHR, .002); lathe(q, [(.034, 0), (.030, .008), (.012, .012), (0, .012)], P, Yu, CHR, 24)
        script(p, c.tprobe, c.tprobe.back, (0, .80), "LINCOLNSHIRE", .045, CHR); P, n = c.tprobe.back(0, .645); plate(p, P + n * .034, n, num="GHOST"); [mirror(c.half, c.tprobe, float(c.z(1.92)), .82, "bullet")]
        # the 1966 parking ticket, under the wiper
        P, n = c.gprobe.front(-.30, .955); B = frame(n); q = Part(); g = Surf.grid(np.array([[P + B[:, 0] * x + B[:, 1] * y + n * (.014 + .01 * np.sin(x * 30)) for x in np.linspace(-.045, .045, 9)] for y in np.linspace(-.03, .11, 9)])); g = g if (g.N @ n).mean() > 0 else Surf(g.P, -g.N, g.T[:, ::-1]); g.put(p, tone((.88, .80, .45))); g.back(p, tone((.8, .72, .4))); text(p, "PARKING", .016, P + B[:, 1] * .09 + n * .0245, B[:, 0], B[:, 1], RED, .0004); text(p, "VIOLATION", .013, P + B[:, 1] * .070 + n * .0245, B[:, 0], B[:, 1], RED, .0004); [text(p, t, .010, P + B[:, 1] * y + n * .0245, B[:, 0], B[:, 1], BLK, .0003) for t, y in (("NOV 12 1966", .045), ("$5.00", .025))]
        q, n = c.tprobe.down(.74, float(c.z(1.45))); cyl(p, q, q + (0, .02, 0), .012, CHR, 16); cyl(p, q, q + (0, .60, -.12), .0022, CHR, 8)
        k = np.array([c.S["cab"]["wheel"][0] - .10, .84, c.S["cab"]["dash"] - .05]); cyl(p, k, k - (0, 0, .025), .009, CHR, 14); prism(p, fillet([(-.009, -.012), (.009, -.012), (.009, .010), (-.009, .010)], .004, 3), k - (0, 0, .028), Yu, Zf, .003, BRASS); tube(p, catmull([k - (0, .012, .035), k - (0, .035, .030), k - (0, .055, .033)], 5), .0016, CHR, 6)  # the keys, still in it
    return dict(slug="linkin-park-ghost", name="Linkin' Park Ghost", maker="Lincolnshire", year=1966, L=L, W=2.02, H=1.38, wb=3.20, foh=.90, R=.358, rim=.202, tw=.215, trf=1.577, trr=1.549, clr=.14,
        body=dict(ends=(.09, 5.54), plan=[(.09, .955), (.9, .99), (3.0, 1), (4.4, .995), (5.54, .955)], rakef=[(0, .10), (.4, .02), (.7, 0), (1, .0)], raker=[(0, .10), (.4, .02), (.7, 0), (1, .015)], yb=[(.09, .36), (.6, .26), (1.4, .22), (4.1, .22), (4.8, .29), (5.54, .38)], ys=[(.09, .845), (1.5, .875), (3.4, .875), (3.8, .90), (5.54, .885)], yc=[(.09, .795), (.8, .85), (1.8, .885), (4.5, .885), (5.1, .85), (5.54, .815)], tuck=[(0, .935), (.2, .98), (.5, 1), (.8, .985), (1, .955)], pt=7., soft=.012, corner=(.12, .12), sq=(5., 5.)),
        ar=dict(r=.41, h=.31, p=2.8, y=.34), gh=dict(front=(1.80, 2.42), rear=(4.42, 3.92), hw=(.80, .635), roof=[(1.7, 1.365), (2.7, 1.38), (3.6, 1.375), (4.4, 1.31)], crown=.030, corner=(.20, .26), sq=(3.8, 3.8), soft=.022, ws=(1.0, .95, .05, .94), win=[dict(to="door_front", f=(2.10, 2.60), r=(3.06, 3.06), rad=.015), dict(to="door_rear", f=(3.08, 3.08), r=(3.82, 3.76), rad=.015)], back=(2.52, 2.48, .10, .88), pillar=.034),
        doors=four(1.98, 0, 3.07, (3.72, 4.04), .92, 1.35, .745, "pull", "rear"), hood=dict(d=(.13, 1.76), hw=[(.1, .80), (1.8, .80)], rad=.03), trunk=dict(d=4.46, hw=.78, y=.75, rad=.03),
        cab=dict(lea=(.10, .10, .115), hip=(-.02, .48), rear=-.96, floor=.25, dash=.66, dashy=.875, back=-1.35, w=.82, bench=True, sback=.56, seat="tuck", gauges="strip", dface=WOOD2, dstyle="flat", wheel=(.40, .865, .32), miry=1.23, mirz=.22, shift="column", clutch=False, hx=.39, carpet=(.05, .055, .07)), steer=dict(style="spoke3", r=.205, rim=GLOSS((.08, .09, .11)), mark="L"),
        engine=dict(kind="v8", d=1.12, y=.40, cov=GLOSS((.10, .16, .30))), radiator=(.36, .36, .70, .40), exhaust=dict(x=.60, y=.26, r=.030, tips=1), wheel=dict(style="disc", tread="rib", wall=WW(.24, .36), mark="L", marklk=BLK), brake=("disc", IRON, IRON), build=build, after=after)


def fireball():
    """1970 oval racer for the road: a drooped nose cone, a flush back window and a wing up in clean air."""
    L = 5.60
    def build(c):
        h, f = c.half, c.fine; g = ov(0, .36, .30, .045, 4); grl(c, g, (-.30, .30, .315, .405), "mesh", BLK, .018, .003, .02, .03, .005)
        for x, y in ((.60, None),):  # pop-up lamps, down: their lids
            f_ = lambda P, A: np.minimum(rrect([P[:, 0] - .42, .80 - P[:, 0], c.z(.62) - P[:, 2], P[:, 2] - c.z(.80)], .02), (A[:, 1] - 1.0)); a = c.take(f_, GAP); c.panel(h, a, PNT, None, .02)
        s = c.take(c.face(rr(.52, .74, .375, .415, .01), True, 1.7)); skin_lamp(h, s, IND, .025, BLK, .003, fine=f)
        bumper(c.lone, c.tub, .50, .048, .035, .035, front=False, fine=f); s = c.take(c.face(rr(.18, .82, .64, .745, .015), False, 1.2)); skin_lamp(h, s, TAIL, .04, CHR, .005, (0, .05), fine=f)
        for i in range(2): s = c.take(c.side(lambda z, y, i=i: rrect([c.z(1.62 + .09 * i) - z, z - c.z(1.66 + .09 * i), y - .56, .72 - y], .015))); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03)
    def after(c):
        p = c.lone; f = c.fine
        # rear-facing scoops over the front wheels
        for s in (1,): P, n = c.tprobe.down(.78, c.S["zf"] - .02); R = [np.array([P + (.10 * k * np.cos(a), .075 * k ** .5 * np.sin(a) - .012, dz) for a in np.linspace(0, np.pi, 17)]) for k, dz in ((.15, .20), (.7, .10), (1., 0), (1., -.12))]; loft(c.half, R, PNT, closed=False); loft(c.half, [r - (0, .004, 0) for r in R], BLK, closed=False, flip=True)
        # the wing: two tall fins and a blade between, on the quarter tops
        zt = float(c.z(4.98)); x0 = .80; y0 = float(c.ys(c.z(4.98))) - .02; top = 1.53; fin = fillet([(.30, 0), (-.28, 0), (-.36, top - y0 - .02), (-.34, top - y0 + .03), (-.12, top - y0 + .03)], [.01, .01, .02, .03, .10], 6); prism(c.half, fin, (x0 - .022, y0, zt), Zf, Yu, -.044 if False else .044, PNT, .012)
        a = np.linspace(0, 2 * np.pi, 33)[:-1]; ch = .20; foil = np.array([(ch * .5 * np.cos(t), .022 * np.sin(t) * (1 - .55 * np.cos(t)) * -1) for t in a]); B = rot(Xl, 7) if False else np.eye(3); loft(p, [np.array([(x, top - .004 + b - .03 * (q_ / ch) * 0, zt - .22 + q_) for q_, b in foil]) for x in np.linspace(-x0, x0, 21)], PNT, cap0=True, cap1=True)
        script(c.half, c.tprobe, c.tprobe.side, (float(c.z(4.35)), .72), "FIREBALL", .115, GLOSS((.93, .80, .30)), deep=.001) if False else None
        d = c.parts["door"]; P, n = c.tprobe.side(float(c.z(2.70)), .60); s_ = c.tprobe
        t = np.linspace(0, 2 * np.pi, 60); G = []
        for r in (0.001, .08, .16, .215): q, m = c.tprobe.line(c.tprobe.side, [(P[2] + r * np.cos(k), .60 + r * np.sin(k)) for k in t], .0012); G.append(q)
        g = Surf.grid(np.array(G)); g = g if g.N[len(g.N) // 2, 0] > 0 else Surf(g.P, -g.N, g.T[:, ::-1]); g.put(d, GLOSS((.92, .90, .84))); c.sign("door", "70", .30, 2.70, .595, BLK, .0024)
        q, n = c.tprobe.back(0, .69); script(p, c.tprobe, c.tprobe.back, (0, .80), "HALDEN", .055, BLK); P, n = c.tprobe.back(0, .43); plate(p, P + n * .02, n, num="BAN 70")
        for s in (-1, 1): [cyl(p, *(lambda P, n: (P - n * .004, P + n * .030))(*c.tprobe.down(s * .55, float(c.z(1.05)))), .007, CHR, 12)]
    st = lambda P, c: np.minimum.reduce([(c.L2 - P[:, 2]) - 4.52, 4.86 - (c.L2 - P[:, 2]), P[:, 1] - .30])
    return dict(slug="the-fireball", name="The Fireball", maker="Halden Special Vehicles", year=1970, L=L, W=1.95, H=1.37, wb=2.97, foh=1.18, R=.350, rim=.190, tw=.215, trf=1.516, trr=1.491, clr=.13, tint=[(st, GLOSS((.94, .92, .86)))],
        body=dict(ends=(.0, 5.54), plan=[(0, .80), (.4, .90), (1.18, 1), (2.7, .955), (4.1, 1), (5.54, .90)], rakef=[(0, .20), (.4, .04), (.65, 0), (1, .05)], raker=[(0, .16), (.4, .03), (.7, 0), (1, .03)], yb=[(0, .28), (.5, .20), (1.3, .19), (4.0, .20), (4.8, .30), (5.54, .42)], ys=[(0, .455), (.5, .64), (.85, .77), (1.3, .86), (2.0, .865), (3.1, .845), (3.9, .925), (4.7, .915), (5.54, .855)], yc=[(0, .455), (.5, .615), (.85, .735), (1.4, .865), (2.2, .915), (4.2, .93), (4.8, .90), (5.54, .835)], tuck=[(0, .90), (.22, .965), (.52, 1), (.78, .985), (1, .93)], pt=3.4, soft=.030, corner=(.30, .30), sq=(3.0, 3.6)),
        af=dict(flare=(.014, .09)), ar=dict(flare=(.014, .09)), gh=dict(front=(2.26, 2.86), rear=(4.72, 3.72), hw=(.755, .575), roof=[(2.2, 1.345), (3.1, 1.37), (3.6, 1.355), (4.2, 1.20), (4.7, 1.02)], crown=.038, corner=(.24, .30), sq=(3.4, 3.2), ws=(.98, .93, .04, .94), win=[dict(to="door", f=(2.50, 3.00), r=(3.36, 3.32), rad=.025), dict(f=(3.40, 3.36), r=(3.86, 3.60), rad=.03)], back=(2.36, 2.34, .22, .92), pillar=.030, er=.9),
        doors=[dict(name="door", y=(.2, .88, 1.33), f=(2.36, 2.36, 2.95), r=(3.40, 3.40, 3.34), handle=(3.28, .775, "flap"), sill=.085)], hood=dict(d=(.92, 2.20), hw=[(.9, .68), (2.2, .70)], rad=.04), trunk=dict(d=4.74, hw=.62, y=.78, rad=.04),
        cab=dict(lea=(.055, .05, .05), hip=(-.20, .45), rear=-1.0, floor=.24, dash=.38, dashy=.88, back=-1.45, w=.74, sw=.24, seat="pleat", sback=.58, headrest=True, gauges="two", dstyle="pad", dface=BLK, wheel=(.37, .865, .05), miry=1.21, mirz=-.06, hx=.36, shift="console"), steer=dict(style="wood3", r=.19, mark="H"),
        engine=dict(kind="v8", d=1.62, y=.42, cov=GLOSS((.90, .28, .06))), radiator=(.32, .32, .62, .80), exhaust=dict(x=.55, y=.26, r=.032, tips=2), wheel=dict(style="rally", tread="modern", face=metal((.35, .35, .36), .35), letters=(["HALDEN", "OVAL 70"], (.86, .86, .83), .032)), wheelr=dict(), brake=("disc", IRON, IRON), build=build, after=after)


def ironside():
    """1981 pursuit sedan: square and black, push bar, spotlamps, dog-dish caps, a grille full of lights."""
    L = 4.90
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .50, .565, .73, .012); grl(c, g, (-.50, .50, .565, .73), "egg", metal((.35, .35, .36), .3), .030, .004, .02, .03, .005)
        for x in (.62, .79): s = c.take(c.face(rr(x - .078, x + .078, .585, .71, .008), True, 1.2)); s.offset(-.004).put(c.glass, GLS); s.offset(-.05).put(h, metal((.86, .87, .89), .06)); s.offset(-.004).hem(h, CHR, .05); P, n = c.tprobe.front(x, .647); round_lamp(h, P - (0, 0, .040), .045, Zf, bezel=CHR, fine=f, deep=.03)
        s = c.take(c.face(rr(.545, .90, .525, .572, .006), True, 1.8)); skin_lamp(h, s, IND, .02, CHR, .003, fine=f); bumper(c.lone, c.tub, .445, .055, .045, .035, fine=f, style="box"); bumper(c.lone, c.tub, .455, .055, .04, .035, front=False, fine=f, style="box"); c.side_line([(.30, .50), (4.65, .50)], .018, .010, BLK)
        s = c.take(c.face(rr(.44, .87, .56, .70, .01), False, 1.7)); a = s.cut(lambda P, A: P[:, 0] - .58); b = s.cut(lambda P, A: .575 - P[:, 0]); skin_lamp(h, a, TAIL, .035, CHR, .004, (1, .028), fine=f); skin_lamp(h, b, REV, .035, CHR, .004, fine=f)
        P, n = c.tprobe.front(.24, .65); round_lamp(h, P + (0, 0, .005), .058, Zf, TAIL, BLK, fine=f, deep=.03)  # the wig-wags behind the grille
    def after(c):
        p = c.lone; z0 = c.L2 + .045
        for x in (-.30, .30): prism(p, fillet([(-.02, -.06), (.055, -.05), (.09, .06), (.085, .40), (.05, .42), (.045, .06), (-.02, .03)], .015, 4), (x - .010, .40, z0), Zf, Yu, .020, BLK, .004); box(p, (x, .60, z0 + .098), (.022, .20, .012), RUB, None, .004)
        for y in (.46, .60, .77): tube(p, [(-.30, y, z0 + .075), (.30, y, z0 + .075)], .016, BLK, 14)
        for s in (-1, 1):  # spotlamps on the A-pillars
            q = np.array([s * .70, 1.0, float(c.z(1.78))]); tube(p, [q + (-s * .02, -.02, -.03), q + (s * .06, .03, .02)], .010, CHR, 12); o = q + (s * .085, .05, .03); lathe(p, [(0, -.085), (.035, -.078), (.062, -.045), (.074, 0), (.079, .006), (.072, .012)], o, unit((s * .12, .05, 1)), CHR, 36); lathe(p, [(.072, .005), (.03, .016), (0, .018)], o, unit((s * .12, .05, 1)), HEAD, 32)
        script(p, c.tprobe, c.tprobe.back, (.48, .765), "INTERCEPTOR", .030, CHR); script(p, c.tprobe, c.tprobe.back, (-.52, .765), "GARLAND", .032, CHR); P, n = c.tprobe.back(0, .62); plate(p, P + n * .012, n, num="M 1981", w=.15, h=.074)
        for x, y in ((.30, 3.95), (-.30, 3.95), (.0, 4.30)): q, n = c.probe.down(x, float(c.z(y))); lathe(p, [(.022, 0), (.020, .010), (.008, .020), (0, .020)], q, n, BLK, 16); cyl(p, q, q + (0, .42 if x else .70, -.04), .0022, STEEL, 8)
        # the radio, shotgun rack and cage between front and back
        w = .60; z = -.32; [tube(p, [(-w, y, z), (w, y, z)], .010, BLK, 8) for y in (.84, 1.20)]; [cyl(p, (x, .84, z), (x, 1.20, z), .0022, STEEL, 5) for x in np.linspace(-w, w, 45)]; [cyl(p, (-w, y, z), (w, y, z), .0022, STEEL, 5) for y in np.linspace(.86, 1.18, 13)]; box(p, (0, .62, .30), (.09, .05, .07), DARK, None, .006); [lathe(p, [(.010, 0), (.010, .012), (0, .013)], (x, .635, .23), -Zf, CHR, 14) for x in (-.05, .05)]; tube(p, catmull([(.05, .60, .23), (.10, .50, .20), (.03, .48, .18), (-.03, .56, .22)], 10), .004, BLK, 6); box(p, (-.05, .60, .215), (.018, .030, .012), BLK, None, .005)
    return dict(slug="ironside", name="Ironside", maker="Garland Special Vehicle Ops", year=1981, L=L, W=1.84, H=1.42, wb=2.745, foh=.95, R=.335, rim=.192, tw=.205, trf=1.49, trr=1.47, clr=.16,
        body=dict(ends=(.09, 4.83), plan=[(.09, .955), (.8, .99), (3.0, 1), (4.83, .955)], rakef=[(0, .12), (.35, .02), (.6, 0), (1, .02)], raker=[(0, .12), (.35, .02), (.6, 0), (1, .05)], yb=[(.09, .37), (.6, .27), (1.4, .23), (3.6, .23), (4.2, .30), (4.83, .39)], ys=[(.09, .785), (.9, .86), (1.7, .895), (3.6, .905), (4.83, .855)], yc=[(.09, .775), (.8, .865), (1.6, .925), (3.9, .93), (4.4, .905), (4.83, .845)], tuck=[(0, .935), (.2, .98), (.5, 1), (.8, .985), (1, .95)], pt=6., soft=.014, corner=(.12, .12), sq=(5., 5.)),
        arch=dict(p=2.5), gh=dict(front=(1.60, 2.14), rear=(3.96, 3.56), hw=(.745, .600), roof=[(1.5, 1.40), (2.4, 1.42), (3.2, 1.415), (4.0, 1.35)], crown=.030, corner=(.16, .20), sq=(4.2, 4.2), soft=.02, ws=(1.0, .96, .05, .94), win=[dict(to="door_front", f=(1.86, 2.30), r=(2.66, 2.66), rad=.015), dict(to="door_rear", f=(2.74, 2.74), r=(3.44, 3.36), rad=.015)], back=(2.56, 2.52, .08, .90), pillar=.038, trim=BLK, tw=.006),
        doors=four(1.74, 0, 2.70, (3.26, 3.56), .92, 1.39, .79, "flap"), hood=dict(d=(.13, 1.56), hw=[(.1, .80), (1.6, .80)], rad=.025), trunk=dict(d=4.00, hw=.74, y=.72, rad=.03),
        cab=dict(lea=(.09, .09, .10), hip=(-.05, .52), rear=-.86, floor=.28, dash=.58, dashy=.925, back=-1.2, w=.74, sw=.25, sback=.60, seat="plain", headrest=True, gauges="strip", dstyle="pad", dface=DARK, wheel=(.37, .905, .24), miry=1.27, mirz=.16, shift="column", clutch=False, hx=.365, vents=True), steer=dict(style="modern", r=.195, mark="G"),
        engine=dict(kind="v8", d=1.12, y=.42, cov=BLK), radiator=(.34, .36, .70, .42), exhaust=dict(x=.55, y=.27, r=.028, tips=1), susp="coil", wheel=dict(style="dog", tread="modern", steel=BLK, rimlk=BLK, cap=.12, vents=10, letters=(["PURSUIT 125"], (.7, .7, .68), .016)), brake=("disc", IRON, IRON), build=build, after=after)


def taxi():
    """1974 cab: tall, round-shouldered, twin lamps, checker belt, roof light, the famous meter, a partition and jump seats."""
    L = 5.20
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .54, .545, .745, .03); grl(c, g, (-.54, .54, .545, .745), "egg", CHR, .040, .005, .015, .03, .008); lamps(c, [(.845, .685, .076), (.68, .685, .076)], bz=.011); lamps(c, [(.76, .545, .036)], lk=IND, deep=.03)
        bumper(c.lone, c.tub, .43, .070, .08, .03, fine=f, style="box"); bumper(c.lone, c.tub, .44, .070, .07, .03, front=False, fine=f, style="box"); [box(h, w.ring(.44, fr, .10, .3)[0][-1] * (0, 1, 1) + (.34, 0, 0), (.028, .09, .03), RUB, None, .01) for w, fr in ((c.tub, True), (c.tub, False))]
        lamps(c, [(.80, .72, .050), (.80, .605, .050)], False, TAIL, deep=.035, bz=.012); lamps(c, [(.68, .605, .034)], False, REV, deep=.03)
        # the checker belt: two rows of squares laid on the skin
        n = 0
        for zi in range(112):
            for j in range(2):
                if (zi + j) % 2: continue
                z = c.z(.62 + .036 * zi); y = .775 + .036 * j; own = "door_front" if 1.86 < c.L2 - z < 2.92 else "door_rear" if 2.94 < c.L2 - z < 3.86 else None
                if any(abs(c.L2 - z + .018 - e) < .022 for e in (1.84, 2.93, 3.88)): continue
                q = [c.tprobe.side(float(z) - a, y + b) for a, b in ((.0005, .0005), (.0355, .0005), (.0355, .0355), (.0005, .0355))]
                if any(k[0] is None for k in q): continue
                P = np.array([k[0] + k[1] * .0010 for k in q]); N = np.array([k[1] for k in q]); T = np.array([[0, 1, 2], [0, 2, 3]]); T = T if (face_normals(P, T) @ N[0]).sum() > 0 else T[:, ::-1]; (c.parts.setdefault(own, Part(own)) if own else h).raw(P, N, T, BLK)
        for y in (.768, .853): c.side_line([(.60, y), (4.66, y)], .003, .0012, BLK) if f else None
    def after(c):
        p = c.lone; y = c.S["H"] - .01; z = .10; box(p, (0, y + .015, z), (.25, .018, .075), BLK, None, .006); q = Part(); box(q, (0, y + .085, z), (.23, .055, .060), look(EMIT, (.95, .88, .62)), None, .02); p.ext(q)
        for s, r in ((1, Xl), (-1, -Xl)): text(p, "TANGLE TAXI", .055, (0, y + .10, z + s * .0605), r, Yu, BLK, .0006); text(p, "ON DUTY", .028, (0, y + .052, z + s * .0605), r, Yu, RED, .0006)
        for nm, zz in (("door_front", 2.38),):
            d = c.parts[nm]
            for s, y_, z_ in (("TANGLE", .66, .085), ("CAB CO.", .565, .065), ("7X42", .47, .060)): c.sign(nm, s, z_, zz, y_, BLK)
        c.sign("door_rear", "RATES 65c", .050, 3.32, .62, BLK)
        script(p, c.tprobe, c.tprobe.back, (0, .84), "Checkered", .055, CHR); P, n = c.tprobe.back(0, .685); plate(p, P + n * .012, n, num="T 7X42", bg=(.95, .78, .16), fg=(.05, .05, .05))
        # the meter
        o = np.array([-.02, .985, .50]); box(p, o, (.085, .060, .050), DARK, None, .010); box(p, o - (0, -.008, .0505), (.072, .026, .001), BLK); text(p, "$1,847,312.40", .0195, o + (0, .008, -.0520), -Xl, Yu, look(EMIT, (1., .32, .06)), 0); text(p, "FARE", .011, o + (0, -.032, -.0508), -Xl, Yu, CREAM, .0004); tube(p, catmull([o + (-.085, .0, 0), o + (-.12, .02, 0), o + (-.12, .09, 0)], 5), .005, CHR, 8); prism(p, fillet([(-.03, -.018), (.03, -.018), (.03, .018), (-.03, .018)], .004, 3), o + (-.12, .11, -.002), Xl, Yu, .004, RED, .001)
        w = .66; z = -.36; prism(c.glass, fillet([(-w, .84), (w, .84), (.56, 1.42), (-.56, 1.42)], .03, 4), (0, 0, z), Xl, Yu, .006, GLS); [tube(p, [(-w, k, z), (w, k, z)], .010, CHR, 10) for k in (.84,)]; box(p, (0, .90, z - .01), (.10, .03, .012), CHR, None, .004)
        for s in (-1, 1): seat(p, (s * .30, .50, -.66), .17, .30, tone((.05, .05, .055)), "plain", 6, fine=c.fine, dep=.30)
    return dict(slug="tangle-taxi", name="Tangle Taxi", maker="Checkered Motors", year=1974, L=L, W=1.93, H=1.60, wb=3.05, foh=.92, R=.345, rim=.192, tw=.200, trf=1.60, trr=1.60, clr=.19,
        body=dict(ends=(.11, 5.10), plan=[(.11, .93), (.9, .985), (2.6, .985), (4.0, 1), (5.1, .90)], rakef=[(0, .10), (.4, .02), (.7, 0), (1, .04)], raker=[(0, .12), (.4, .02), (.7, 0), (1, .09)], yb=[(.11, .38), (.6, .30), (1.4, .26), (3.8, .26), (4.4, .33), (5.1, .42)], ys=[(.11, .845), (.7, .915), (1.8, .95), (3.4, .955), (4.0, .97), (4.6, .945), (5.1, .86)], yc=[(.11, .845), (.6, .955), (1.7, 1.04), (4.0, 1.04), (4.5, .99), (5.1, .82)], tuck=[(0, .92), (.2, .975), (.5, 1), (.78, .985), (1, .94)], pt=3.0, soft=.050, corner=(.30, .38), sq=(3.2, 2.8)),
        gh=dict(front=(1.72, 2.10), rear=(4.22, 3.82), hw=(.785, .640), roof=[(1.6, 1.575), (2.5, 1.60), (3.4, 1.595), (4.2, 1.50)], crown=.045, corner=(.28, .34), sq=(3.0, 2.8), soft=.045, ws=(.99, .95, .05, .92), win=[dict(to="door_front", f=(1.94, 2.24), r=(2.88, 2.88), rad=.03), dict(to="door_rear", f=(2.97, 2.97), r=(3.70, 3.62), rad=.04)], back=(2.40, 2.36, .10, .86), pillar=.040),
        doors=four(1.85, 0, 2.93, (3.50, 3.87), 1.0, 1.57, .74, "lever"), hood=dict(d=(.16, 1.68), hw=[(.1, .60), (1.7, .72)], rad=.07), trunk=dict(d=4.30, hw=.60, y=.56, rad=.09),
        cab=dict(lea=(.05, .05, .055), hip=(.10, .60), rear=-1.02, floor=.33, dash=.68, dashy=.995, back=-1.35, w=.76, bench=True, sback=.56, seat="plain", gauges="one", dstyle="flat", dface=GLOSS((.10, .10, .11)), wheel=(.38, .985, .38), miry=1.44, mirz=.32, shift="column", clutch=False, hx=.38, carpet=(.06, .06, .06)), steer=dict(style="spoke3", r=.21, mark="C"),
        engine=dict(kind="i6", d=1.10, y=.46, cov=GLOSS((.85, .30, .05))), radiator=(.32, .42, .82, .44), exhaust=dict(x=.50, y=.30, r=.026, tips=1), wheel=dict(style="steel", tread="rib", steel=PNT, cap=.105, vents=0, rimlk=PNT, wall=WW(.24, .34)), build=build, after=after)


CARS.update({"night-mayor": nightmayor, "hustle-street": hustler, "lincoln-ghost": lincoln, "fireball": fireball, "ironside": ironside, "tangle-taxi": taxi})
