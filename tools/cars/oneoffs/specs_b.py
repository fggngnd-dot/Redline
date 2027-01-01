"""The one-offs, second set: the big American cars of the fifties and sixties."""
from car import *
from specs_a import WW
CARS = {}


def lakefront():
    """1957 show car: pillarless four-door, brushed roof, twin lamps, bumper bullets, jet-pod tail."""
    L = 5.49
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .80, .47, .66, .05); grl(c, g, (-.80, .80, .47, .66), "egg", CHR, .030, .0032, .02, .035, .008)
        lamps(c, [(.86, .765, .074), (.695, .765, .074)])
        bumper(c.lone, c.tub, .40, .062, .05, .045, fine=f, style="double", ref=.42)
        for y, x in ((.46, .42),): P, n = c.tprobe.front(x, .45); lathe(h, [(0, .20), (.030, .185), (.052, .14), (.066, .08), (.070, 0), (.070, -.06)], P + (0, .0, .04), Zf, CHR, 48); lathe(h, [(0, .206), (.018, .198), (.030, .180)], P + (0, 0, .042), Zf, BLK, 32)
        P, n = c.tprobe.front(.80, .40); round_lamp(h, P + (0, .0, .055), .036, Zf, IND, fine=f, deep=.03)
        bumper(c.lone, c.tub, .47, .060, .04, .045, front=False, fine=f, style="double")
        for y, k, r in ((.80, TAIL, .056), (.655, REV, .050)):  # jet pods in the fin's end
            P, n = c.tprobe.back(.86, y); lathe(h, [(r + .020, -.10), (r + .022, .02), (r + .016, .05), (r + .004, .055), (r, .030)][::-1], P, -Zf, CHR, 48); round_lamp(h, P - (0, 0, .034), r, -Zf, k, CHR, fine=f, deep=.03, dome=.9 if k is TAIL else .3)
        c.side_line([(1.20, .74), (2.6, .70), (4.0, .64), (5.05, .62)], .013, .009); c.side_line([(3.15, .92), (3.4, .80), (3.9, .72), (5.15, .70)], .009, .007)
        for i in range(9): s = c.take(c.side(lambda z, y, i=i: rrect([c.z(3.62 + .048 * i) - z, z - c.z(3.638 + .048 * i), y - .40, .66 - y], .008))) if False else None
        c.side_line([(1.35, .275), (4.05, .275)], .040, .006, BRUSH); c.side_line([(4.95, .33), (5.35, .36)], .030, .006, BRUSH)
        for i in range(6): P, n = c.tprobe.side(float(c.z(1.32 + .055 * i)), .62); box(h, P + n * .004, (.006, .055, .006), CHR, frame(n), .003)  # wing gills
    def after(c):
        p = c.parts["hood"]; P, N = c.tprobe.line(c.tprobe.down, [(0, z) for z in np.linspace(c.z(.10), c.z(1.25), 24)]); tube(p, P + (0, .006, 0), np.linspace(.010, .004, len(P)), CHR, 10, flat=1.2)
        P0 = P[0]; loft(p, [np.array([P0 + (w * np.cos(a), .030 + r * np.sin(a), -t) for a in np.linspace(0, 2 * np.pi, 17)[:-1]]) for t, w, r in ((-.06, .001, .001), (-.03, .020, .012), (.02, .055, .016), (.10, .020, .012), (.22, .002, .004))], CHR)
        for s in (-1, 1): tube(p, catmull([P0 + (s * .03, .030, .0), P0 + (s * .12, .050, -.10), P0 + (s * .17, .058, -.20)], 6), [.010] * 6 + [.006] * 6 + [.002], CHR, 10, flat=.3)
        script(c.lone, c.tprobe, c.tprobe.back, (0, .74), "Lakefront Special", .075, GOLD); P, n = c.tprobe.back(0, .60); plate(c.lone, P + n * .012, n, num="LK 1957"); c.sign(None, "Kessick", .055, .62, .62, GOLD, .003)
        P, n = c.tprobe.front(0, .74); lathe(c.lone, [(.05, 0), (.05, .006), (.042, .010), (0, .011)], P, n, GOLD, 40); text(c.lone, "K", .055, P + n * .0112, (-1, 0, 0) if False else (1, 0, 0), Yu, BLK, .0006)
        s = c.gs  # brushed roof is its own metal
    return dict(slug="lakefront-special", name="Lakefront Special", maker="Kessick Motor Works", year=1957, L=L, W=1.99, H=1.41, wb=3.20, foh=.93, R=.352, rim=.205, tw=.200, trf=1.55, trr=1.55, clr=.15,
        body=dict(ends=(.10, 5.40), plan=[(.1, .94), (.9, .985), (2.7, 1), (4.2, .99), (5.4, .93)], rakef=[(0, .10), (.4, .02), (.75, 0), (1, .03)], raker=[(0, .12), (.4, .02), (.7, 0), (1, .03)], yb=[(.1, .34), (.6, .26), (1.4, .225), (4.0, .225), (4.7, .29), (5.4, .38)], ys=[(.1, .845), (.9, .885), (1.8, .90), (3.1, .885), (3.5, .90), (4.3, .92), (5.4, .87)], yc=[(.1, .80), (.8, .885), (1.7, .92), (2.0, .925), (4.1, .935), (4.9, .87), (5.4, .76)], tuck=[(0, .92), (.2, .97), (.5, 1), (.78, .99), (1, .955)], pt=4.5, soft=.026, bump=fin_tail(.105, 3.9, .055), corner=(.34, .30), sq=(3.6, 3.6)),
        ar=dict(r=.40, h=.30, p=2.6, y=.33), gh=dict(front=(1.72, 2.16), rear=(4.42, 3.90), hw=(.80, .615), roof=[(1.7, 1.395), (2.6, 1.41), (3.4, 1.40), (4.5, 1.33)], crown=.035, corner=(.42, .40), sq=(2.6, 2.7), rooflk=BRUSH, ws=(1.02, .97, .05, .93), win=[dict(to="door_front", f=(2.04, 2.40), r=(3.02, 3.02), rad=.03), dict(to="door_rear", f=(3.03, 3.03), r=(3.94, 3.76), rad=.05)], back=(2.24, 2.18, .08, .90), pillar=.030, tw=.006),
        doors=[dict(d_, trim_top=True) for d_ in four(1.92, 0, 3.02, (3.66, 4.0), .93, 1.36, .80, "lever", "rear", framed=False)], hood=dict(d=(.14, 1.66), hw=[(.1, .62), (1.7, .70)], rad=.05), trunk=dict(d=4.42, hw=.70, y=.58, rad=.06),
        cab=dict(lea=(.55, .72, .72), two=(.90, .90, .86), hip=(.05, .50), rear=-.85, floor=.27, dash=.78, dashy=.90, back=-1.25, w=.80, bench=True, seat="pleat", gauges="strip", dface=GLOSS((.52, .73, .75)), wheel=(.40, .90, .44), miry=1.27, mirz=.42, shift="column", clutch=False, carpet=(.16, .28, .29), hx=.38), steer=dict(style="horn", r=.205, rim=GLOSS((.86, .88, .84))),
        engine=dict(kind="v8", d=1.12, y=.42, cov=GLOSS((.16, .45, .48))), radiator=(.34, .36, .72, .42), exhaust=dict(x=.62, y=.29, r=.032, tips=1), wheel=dict(style="finned", tread="rib", wall=WW(.08, .52), mark="K", fins=40), build=build, after=after)


def wardboss():
    """1955 alderman's sedan: high, upright and quiet, wide-toothed grille, visor, skirts."""
    L = 5.52
    def build(c):
        h, f = c.half, c.fine; g = ov(0, .56, .70, .105, 3.2); grl(c, g, (-.70, .70, .45, .67), "teeth", CHR, .055, .011, .0, .05, .010)
        lamps(c, [(.80, .80, .088)], bz=.026); lamps(c, [(.80, .60, .045)], lk=IND, deep=.03)
        bumper(c.lone, c.tub, .40, .080, .06, .05, fine=f); [ball(h, c.tprobe.front(.34, .45)[0] + (0, .03, .10), (.045, .085, .055), CHR, 24, 16, .8)]
        bumper(c.lone, c.tub, .44, .078, .05, .05, front=False, fine=f); ball(h, c.tprobe.back(.40, .45)[0] - (0, -.03, .085), (.045, .085, .05), CHR, 24, 16, .8)
        s = c.take(c.face(ov(.90, .78, .060, .115, 2.6), False, 1.35)); skin_lamp(h, s, TAIL, .04, CHR, .009, (1, .016), fine=f); lamps(c, [(.72, .60, .034)], False, REV, deep=.03)
        c.side_line([(.55, .73), (2.6, .70), (3.4, .66)], .014, .010); c.side_line([(3.15, .80), (3.35, .68), (3.9, .655), (5.2, .66)], .014, .010); c.side_line([(1.40, .285), (3.75, .285)], .024, .008)
        # skirt: its seam and a chrome edge over the rear wheel
        t = np.linspace(-.40, .40, 40); P, N = c.tprobe.line(c.tprobe.side, [(c.S["zr"] + a, .42 + .28 * np.sqrt(max(0, 1 - (a / .42) ** 2)) ** .8) for a in t], .0006); tube(h, P, .0024, BLK, 6)
    def after(c):
        p = c.parts["hood"]; P, N = c.tprobe.line(c.tprobe.down, [(0, z) for z in np.linspace(c.z(.13), c.z(1.7), 26)]); tube(p, P, .007, CHR, 10); o = P[1] + (0, .02, 0)
        loft(p, [np.array([o + (w * np.cos(a), b + r * np.sin(a), -t) for a in np.linspace(0, 2 * np.pi, 17)[:-1]]) for t, b, w, r in ((-.05, .02, .002, .002), (-.02, .022, .014, .014), (.04, .020, .016, .016), (.14, .022, .008, .012), (.24, .035, .002, .005))], CHR); [prism(p, fillet([(0, 0), (-.10, .035), (-.20, .085), (-.17, .02), (-.06, -.012)], .006, 3), o + (s * .012, .025, .0), Zf, unit((s * .8, .6, 0)), .004, CHR, .001) for s in (-1, 1)]
        # sun visor over the windscreen
        q = c.gh.G[:, 1:]; vz = np.linspace(-1, 1, 41); R = []
        for k, (dz, dy) in enumerate(((-.04, .006), (.06, .012), (.15, -.010), (.20, -.035))): R.append(np.c_[vz * (.62 + .05 * k), np.full(41, c.S["H"] - .045 + dy) - .055 * np.abs(vz) ** 2.4, float(c.z(2.34)) + dz - .10 * np.abs(vz) ** 2.2])
        s = Surf.grid(np.array(R)); s = s if s.N[20, 1] > 0 else Surf(s.P, -s.N, s.T[:, ::-1]); s.put(c.lone, PNT); s.back(c.lone, GLOSS((.10, .14, .09)), -.003); tube(c.lone, R[-1], .005, CHR, 8)
        script(c.lone, c.tprobe, c.tprobe.back, (0, .80), "Calloway", .080, CHR); P, n = c.tprobe.back(0, .62); plate(c.lone, P + n * .012, n, num="WARD 14"); P, n = c.tprobe.front(0, .74); prism(c.lone, fillet([(0, -.055), (.045, 0), (.035, .05), (-.035, .05), (-.045, 0)], .008, 4), P, Xl, Yu, .008, GOLD, .002); text(c.lone, "C", .05, P + (0, .005, .009), Xl, Yu, RED, .0006)
        for s in (-1, 1): P, n = c.tprobe.down(.80 * s, float(c.z(.55))); flag(c.lone, P, s) if s > 0 else None
        q, n = c.tprobe.side(float(c.z(1.55)), .93) if False else c.tprobe.down(.70, float(c.z(1.75))); cyl(c.lone, q, q + (0, .02, 0), .012, CHR, 16); cyl(c.lone, q, q + (0, .75, -.22), .0022, CHR, 8)
    return dict(slug="ward-boss", name="The Ward Boss", maker="Calloway", year=1955, L=L, W=1.98, H=1.58, wb=3.23, foh=.90, R=.362, rim=.200, tw=.195, trf=1.52, trr=1.53, clr=.18,
        body=dict(ends=(.12, 5.42), plan=[(.12, .92), (.9, .97), (2.0, .985), (3.6, .99), (4.3, 1), (5.42, .90)], rakef=[(0, .10), (.4, .01), (.7, 0), (1, .06)], raker=[(0, .12), (.35, .02), (.7, 0), (1, .08)], yb=[(.12, .36), (.6, .29), (1.4, .25), (4.0, .25), (4.6, .30), (5.42, .40)], ys=[(.12, .90), (.7, .955), (1.8, .985), (3.2, .97), (3.6, .985), (4.5, .955), (5.42, .86)], yc=[(.12, .82), (.6, .95), (1.4, 1.03), (1.95, 1.06), (3.9, 1.06), (4.7, .985), (5.42, .80)], tuck=[(0, .92), (.2, .975), (.5, 1), (.75, .99), (1, .94)], pt=3.4, soft=.050, corner=(.40, .46), sq=(3.0, 2.7)),
        ar=dict(r=.44, h=.10, p=2.4, y=.30), gh=dict(front=(1.90, 2.28), rear=(4.30, 3.74), hw=(.80, .64), roof=[(1.9, 1.555), (2.7, 1.58), (3.5, 1.57), (4.4, 1.47)], crown=.05, corner=(.38, .46), sq=(2.6, 2.3), soft=.05, ws=(.98, .93, .05, .92), win=[dict(to="door_front", f=(2.10, 2.40), r=(3.06, 3.06)), dict(to="door_rear", f=(3.10, 3.10), r=(3.90, 3.645), rad=.05)], back=(2.36, 2.28, .10, .84), tw=.007),
        doors=(lambda D: (D[1].update(r=D[1]["r"][:3] + (D[1]["r"][3] - .02,), y=D[1]["y"][:3] + (D[1]["y"][3] - .012,)), D)[1])(four(2.02, 0, 3.08, (3.72, 4.02), 1.0, 1.54, .87, "lever")), hood=dict(d=(.17, 1.86), hw=[(.1, .56), (1.0, .64), (1.9, .70)], rad=.08), trunk=dict(d=4.38, hw=.62, y=.56, rad=.10), 
        cab=dict(lea=(.38, .36, .27), two=(.52, .50, .40), hip=(-.02, .56), rear=-.90, floor=.30, dash=.66, dashy=1.02, back=-1.3, w=.78, bench=True, sback=.60, seat="tuck", gauges="one", gface=(.80, .76, .62), gink=(.08, .08, .08), dface=GLOSS((.15, .19, .13)), wheel=(.40, 1.00, .32), miry=1.40, mirz=.30, shift="column", clutch=False, carpet=(.14, .15, .11), hx=.38), steer=dict(style="horn", r=.215, rim=GLOSS((.80, .76, .64)), mark="C"),
        engine=dict(kind="i8", d=1.12, y=.50, cov=GLOSS((.12, .20, .12))), radiator=(.32, .42, .84, .44), exhaust=dict(x=.50, y=.30, r=.028, tips=1), wheel=dict(style="disc", tread="rib", wall=WW(.06, .62), mark="C", marklk=GOLD), build=build, after=after)


def giltcoast():
    """1959 gold cabriolet: the tallest fins, twin bullet lamps, wrapped screen, white top down."""
    L = 5.70
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .86, .46, .665, .05); grl(c, g, (-.86, .86, .46, .665), "egg", CHR, .026, .003, .015, .04, .009)
        lamps(c, [(.86, .755, .074), (.70, .755, .074)]); bumper(c.lone, c.tub, .385, .060, .05, .05, fine=f, ref=.42)
        s = c.take(c.face(rr(.52, .90, .355, .40, .02), True, 1.6)) if False else None; lamps(c, [(.62, .405, .035), (.76, .405, .035)], lk=IND, deep=.03, push=.055)
        bumper(c.lone, c.tub, .42, .070, .04, .05, front=False, fine=f, style="double"); g2 = rr(-1, .74, .50, .60, .03); s = c.opening(g2, False, .05, BLK); [box(c.lone, c.tprobe.back(x, .55)[0] + (0, 0, .015), (.007, .044, .010), CHR, None, .003) for x in np.linspace(-.70, .70, 25) if c.tprobe.back(x, .55)[0] is not None] if f else None
        for r_, y in ((.052, .56),): P, n = c.tprobe.back(.86, y); lathe(h, [(.085, -.05), (.090, .02), (.078, .055), (.056, .05)][::-1], P, -Zf, CHR, 48); round_lamp(h, P - (0, 0, .04), .054, -Zf, REV, fine=f, deep=.03)
        c.side_line([(.45, .80), (2.5, .77), (4.2, .73), (5.35, .74)], .011, .008); c.side_line([(1.45, .27), (4.10, .27)], .030, .007); c.side_line([(3.9, .94), (4.8, 1.03), (5.45, 1.10)], .006, .006)
    def after(c):
        for k in (0, 1):  # twin bullets in each fin
            x, y = .875 - .0, .865 + .075 * k; P, n = c.tprobe.back(x, y)
            if P is None: continue
            P = P + (0, 0, -.004); r = .030; lathe(c.half, [(0, .135), (.010, .12), (.021, .085), (.029, .04), (r, 0)], P, -Zf, TAIL, 32); lathe(c.half, [(r + .009, -.05), (r + .010, .008), (r + .003, .014), (r - .001, .008)][::-1], P, -Zf, CHR, 32)
        p = c.lone; w = float(c.W(c.z(3.7))) - .16; boot(p, w * .94, .93, float(c.z(4.42)), float(c.z(3.98)), .115, tone((.86, .84, .77)))
        q = c.parts["hood"]; [tube(q, c.tprobe.line(c.tprobe.down, [(s * (.50 + .06 * t), c.z(.25 + 1.45 * t)) for t in np.linspace(0, 1, 20)])[0] + (0, .004, 0), .005, CHR, 8, flat=1.) for s in (-1, 1)]
        script(p, c.tprobe, c.tprobe.back, (0, .72), "Gilt Coast", .085, CHR); P, n = c.tprobe.back(0, .55); plate(p, P + n * .030, n, num="GILT 59"); P, n = c.tprobe.front(0, .72); prism(p, fillet([(-.10, .02), (0, -.05), (.10, .02), (.10, .035), (0, -.03), (-.10, .035)], .003, 3), P, Xl, Yu, .008, CHR, .002)
        for s in (-1, 1): ball(p, (s * .30, .74, float(c.z(3.36)) - .05), (.0, .0, .0) if False else (.001, .001, .001), CHR, 6, 4) if False else None
    def wspost(c, M):
        ws = M["body"]; mirror(c.parts["door"], c.tprobe, float(c.z(2.16)), .885, "bullet") if False else None
    return dict(slug="gilt-coast-cabriolet", name="Gilt Coast Cabriolet", maker="Calloway", year=1959, L=L, W=2.05, H=1.38, wb=3.30, foh=.92, R=.352, rim=.202, tw=.205, trf=1.55, trr=1.55, clr=.15,
        body=dict(ends=(.10, 5.60), plan=[(.1, .94), (.9, .985), (2.7, 1), (4.5, .99), (5.6, .93)], rakef=[(0, .10), (.4, .02), (.75, 0), (1, .035)], raker=[(0, .10), (.35, .0), (.7, .01), (1, .02)], yb=[(.1, .33), (.6, .25), (1.4, .22), (4.1, .22), (4.9, .28), (5.6, .36)], ys=[(.1, .825), (.9, .865), (1.9, .875), (3.3, .875), (4.4, .90), (5.6, .915)], yc=[(.1, .79), (.8, .845), (1.7, .885), (2.0, .89), (4.4, .885), (5.0, .83), (5.6, .74)], tuck=[(0, .92), (.2, .975), (.5, 1), (.78, .985), (1, .95)], pt=5., soft=.020, bump=fin_tail(.185, 3.5, .050), corner=(.34, .22), sq=(3.8, 4.2)),
        ar=dict(r=.41, h=.31, p=2.6, y=.33), gh=dict(open=True, front=(1.86, 2.30), rear=(4.05, 4.05), hw=(.80, .66), roof=[(1.7, 1.375), (4.5, 1.375)], crown=.01, corner=(.52, .20), sq=(2.5, 5.), ws=1.05, frame=.012, inset=.035),
        doors=[dict(name="door", y=(.2, .9, 1.3), f=(2.02, 2.02, 2.3), r=(3.52, 3.52, 3.5), handle=(3.34, .80, "lever"), sill=.075, framed=False)], hood=dict(d=(.16, 1.78), hw=[(.1, .66), (1.8, .72)], rad=.05), trunk=dict(d=4.50, hw=.70, y=.63, rad=.05),
        cab=dict(lea=(.88, .85, .76), two=(.72, .55, .22), hip=(-.10, .49), rear=-.98, floor=.26, dash=.70, dashy=.845, back=-1.3, w=.82, bench=True, seat="pleat", gauges="strip", dface=GLOSS((.70, .53, .20)), dtop=(.80, .77, .68), wheel=(.40, .87, .36), shift="column", clutch=False, carpet=(.50, .38, .15), hx=.39, miry=1.24, mirz=.52), steer=dict(style="horn", r=.205, rim=GLOSS((.88, .85, .76)), mark="C"),
        engine=dict(kind="v8", d=1.14, y=.40, cov=GOLD), radiator=(.36, .36, .70, .42), exhaust=dict(x=.62, y=.28, r=.032, tips=1), wheel=dict(style="finned", tread="rib", wall=WW(.10, .42), mark="C", col=GOLD, face=CHR, finlk=GOLD, fins=30), build=build, after=after)


def magnificent():
    """1953 parade car: open tourer with rear steps, grab rails, flags and a searchlight."""
    L = 5.60
    def build(c):
        h, f = c.half, c.fine; g = lambda x, y: np.maximum(ov(0, .60, .30, .17, 2.4)(x, y), rr(-1, .66, .44, .54, .05)(x, y)); grl(c, g, (-.66, .66, .43, .78), "teeth", CHR, .030, .006, .005, .05, .010)
        lamps(c, [(.78, .80, .090)], bz=.022); lamps(c, [(.78, .60, .050)], lk=IND, deep=.035)
        bumper(c.lone, c.tub, .40, .075, .06, .05, fine=f); ball(h, c.tprobe.front(.30, .44)[0] + (0, .03, .10), (.050, .095, .055), CHR, 24, 16, .8)
        bumper(c.lone, c.tub, .43, .075, .06, .05, front=False, fine=f); s = c.take(c.face(ov(.88, .76, .050, .10, 2.2), False)); skin_lamp(h, s, TAIL, .04, CHR, .010, (1, .014), fine=f); lamps(c, [(.70, .60, .032)], False, REV, deep=.03)
        c.side_line([(.6, .75), (2.2, .735), (3.3, .72)], .016, .011); c.side_line([(1.4, .29), (3.75, .29)], .035, .008)
        # the rear step boards for the marshals, and their rails
        B = Part(); xw = float(c.W(c.z(5.0))); z0, z1 = float(c.z(4.92)), float(c.z(5.42)); box(h, (xw + .055, .355, (z0 + z1) / 2), (.080, .012, (z0 - z1) / 2), CHR, None, .005); [box(h, (xw + .055, .3685, z), (.070, .002, .008), RUB) for z in np.linspace(z1 + .03, z0 - .03, 14)]
        tube(h, catmull([(xw - .05, .90, z0 - .02), (xw + .03, 1.02, z0 - .03), (xw + .03, 1.03, z1 + .15), (xw - .06, .86, z1 + .12)], 8), .011, CHR, 14)
    def after(c):
        p = c.lone; w = float(c.W(c.z(4.2))) - .17; boot(p, w * .94, 1.00, float(c.z(4.72)), float(c.z(4.28)), .12, tone((.80, .74, .60)))
        for s in (-1, 1): P, n = c.tprobe.down(.79 * s, float(c.z(.60))); flag(p, P, s)
        # rail behind the front seat for whoever is waving
        z = float(c.z(3.05)); tube(p, catmull([(-.66, .82, z), (-.66, 1.24, z - .02), (-.58, 1.31, z - .03), (.58, 1.31, z - .03), (.66, 1.24, z - .02), (.66, .82, z)], 8), .015, CHR, 16)
        P, n = c.tprobe.down(.84, float(c.z(1.98))); o = P + (.02, .12, .02); cyl(p, P, o, .010, CHR, 12); lathe(p, [(0, -.075), (.040, -.066), (.068, -.030), (.074, 0), (.080, .004), (.074, .010)], o + (0, .05, 0), unit((.1, .05, 1)), CHR, 36); lathe(p, [(.073, .004), (.04, .014), (0, .017)], o + (0, .05, 0), unit((.1, .05, 1)), HEAD, 32)
        q = c.parts["hood"]; P, N = c.tprobe.line(c.tprobe.down, [(0, z_) for z_ in np.linspace(c.z(.14), c.z(1.75), 26)]); tube(q, P, .009, CHR, 10); o = P[1] + (0, .012, 0); tube(q, catmull([o, o + (0, .045, .015), o + (0, .075, -.03), o + (0, .10, -.02)], 6), [.018] * 6 + [.012] * 6 + [.007] * 7, CHR, 14); ball(q, o + (0, .115, -.005), (.012, .014, .022), CHR, 16, 10); [prism(q, fillet([(0, 0), (-.09, .07), (-.19, .10), (-.12, .01), (-.02, -.015)], .008, 3), o + (s * .010, .06, -.02), Zf, unit((s * .7, .7, 0)), .004, CHR, .001) for s in (-1, 1)]
        script(p, c.tprobe, c.tprobe.back, (0, .80), "The Magnificent", .080, GOLD); P, n = c.tprobe.back(0, .66); plate(p, P + n * .012, n, num="PARADE", bg=(.60, .08, .08), fg=(.92, .88, .7))
        for s in (-1, 1): P, n = c.tprobe.front(s * .50, .79); cyl(p, P - (0, .01, 0), P + (0, .0, .13), .010, CHR, 12); lathe(p, [(.020, 0), (.022, .10), (.032, .16), (.055, .20), (.057, .202), (.050, .198), (.018, .12)], P + (0, .02, -.02), unit((0, .05, 1)), CHR, 32)  # parade horns
    return dict(slug="the-magnificent", name="The Magnificent", maker="Packwood", year=1953, L=L, W=2.03, H=1.49, wb=3.20, foh=.95, R=.362, rim=.200, tw=.200, trf=1.50, trr=1.60, clr=.18,
        body=dict(ends=(.12, 5.50), plan=[(.12, .90), (.9, .965), (2.0, .955), (3.4, .96), (4.2, 1), (5.5, .90)], rakef=[(0, .10), (.4, .01), (.7, 0), (1, .08)], raker=[(0, .12), (.35, .02), (.7, 0), (1, .10)], yb=[(.12, .36), (.6, .29), (1.4, .25), (4.0, .25), (4.7, .31), (5.5, .40)], ys=[(.12, .88), (.7, .945), (1.8, .955), (3.2, .915), (3.55, .93), (4.1, .965), (4.7, .94), (5.5, .84)], yc=[(.12, .84), (.6, .95), (1.4, 1.02), (1.95, 1.035), (4.4, .99), (4.9, .93), (5.5, .76)], tuck=[(0, .90), (.2, .965), (.5, 1), (.75, .985), (1, .93)], pt=3.0, soft=.055, corner=(.46, .50), sq=(2.7, 2.5), disp=lambda x, y, z, A, c: .035 * np.exp(-((z - c.S["zr"]) / .62) ** 4) * np.clip((A[:, 0] - .9) * 4, 0, 1) * np.clip((2.4 - A[:, 0]) * 4, 0, 1) * np.exp(-((y - .62) / .30) ** 4) * (A[:, 1] < 1.2)),
        ar=dict(r=.41, h=.27, p=2.4, y=.35), gh=dict(open=True, front=(2.02, 2.36), rear=(4.35, 4.35), hw=(.76, .66), roof=[(1.7, 1.48), (4.5, 1.48)], crown=.02, corner=(.34, .22), sq=(3., 5.), ws=.99, frame=.013, inset=.035),
        doors=four(2.12, 0, 3.14, (3.78, 4.10), .95, 1.4, .82, "lever", "rear", framed=False), hood=dict(d=(.17, 1.96), hw=[(.1, .48), (1.0, .60), (2.0, .68)], rad=.10), trunk=dict(d=4.80, hw=.56, y=.55, rad=.10), 
        cab=dict(lea=(.84, .79, .66), two=(.45, .06, .08), hip=(-.05, .56), rear=-1.12, floor=.30, dash=.60, dashy=.95, back=-1.55, w=.78, bench=True, sback=.52, seat="pleat", gauges="one", gface=(.85, .80, .66), gink=(.1, .05, .05), dface=GLOSS((.48, .10, .14)), wheel=(.40, .98, .28), shift="column", clutch=False, carpet=(.32, .05, .07), hx=.38, miry=1.34, mirz=.46), steer=dict(style="horn", r=.215, rim=GLOSS((.86, .80, .66)), mark="P"),
        engine=dict(kind="v8", d=1.16, y=.47, cov=GLOSS((.5, .08, .1))), radiator=(.32, .42, .84, .46), exhaust=dict(x=.50, y=.30, r=.030, tips=2), wheel=dict(style="wire", tread="rib", wall=WW(.06, .66), spokes=60, hub=.055), build=build, after=after)


CARS.update({"lakefront-special": lakefront, "ward-boss": wardboss, "gilt-coast": giltcoast, "magnificent": magnificent})
