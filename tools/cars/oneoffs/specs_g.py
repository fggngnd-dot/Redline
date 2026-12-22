"""The second group: kinds of vehicle the game had none of (GROUP2.md says how they were picked)."""
from car import *
from specs_a import WW
from specs_c import fillet_path
CARS = {}


def badge(p, at, r, lk=CHR):
    """Albrecht's made-up mark: a hexagon ring with a peak in it."""
    P, n = at; B = frame(n); q = lambda x, y: P + n * .006 + B[:, 0] * x * r + B[:, 1] * y * r; a = np.radians(np.arange(30, 390, 60)); tube(p, [q(np.cos(t), np.sin(t)) for t in a], r * .11, lk, 8, closed=True); tube(p, [q(-.48, -.38), q(0, .52), q(.48, -.38)], r * .10, lk, 8); tube(p, [q(-.26, -.05), q(.26, -.05)], r * .08, lk, 8)
BOXT = [(0, .955), (.10, .985), (.5, 1), (.85, .992), (1, .965)]


def spec(name, maker, year, L, W, H, wb, foh, R, rim, tw, track, clr, ys, yc, yb, front, rear, roof, hw, build, after, cab, engine, wheel, doors, plan=((0, .94), (.15, .99), (.5, 1), (.85, .99), (1, .94)), rakef=((0, .03), (.4, 0), (1, .04)), raker=((0, .03), (.4, 0), (1, .03)), corner=(.18, .14), sq=(3.4, 3.8), soft=.024, pt=4.5, tuck=BOXT, gc=(.18, .16), gsq=(3.6, 4.2), gsoft=.024, crown=.030, ws=(1.0, .96, .05, .93), win=(), back=(2.36, 2.36, .08, .90), arch=None, gh=None, **k):
    """A whole spec from proportions. ys, yc, yb, roof: (distance back as a share of the length, height)."""
    s = lambda pts: [(a * L, b) for a, b in pts]
    body = dict(ends=(0, L), plan=s(plan), rakef=list(rakef), raker=list(raker), yb=s(yb), ys=s(ys), yc=s(yc), tuck=tuck, pt=pt, soft=soft, corner=corner, sq=sq); [body.update({q: k.pop(q)}) for q in ("disp", "bump") if q in k]
    G = dict(front=front, rear=rear, hw=hw, roof=s(roof), crown=crown, corner=gc, sq=gsq, soft=gsoft, ws=ws, win=list(win), back=back, pillar=.045, trim=BLK, tw=.005); G.update(gh or {})
    S = dict(slug=name.lower().replace(" ", "-"), name=name, maker=maker, year=year, L=L, W=W, H=H, wb=wb, foh=foh, R=R, rim=rim, tw=tw, trf=track[0], trr=track[1], clr=clr, body=body, gh=G, doors=doors, cab=cab, engine=engine, wheel=wheel, build=build, after=after, arch=dict(p=2.6, **(arch or {})))
    S.update(k); return S


def one_door(f0, f1, r, belt, top, hd, era="flap", lk=BLK, sill=.06, ylo=.3, r1=None, **k): return [dict(name="door", y=(ylo, belt, top), f=(f0, f0, f1), r=(r, r, r if r1 is None else r1), handle=(r - .14, hd, era, lk), sill=sill, **k)]


def tail_lamps(c, x0, x1, y0, y1, rev=None, trim=BLK, ind=None):
    s = c.take(c.face(rr(x0, x1, y0, y1, .010), False, 1.2)); h, f = c.half, c.fine; parts = [(TAIL, y0 + (y1 - y0) * (.0 if rev is None else .28), y1)] + ([(REV, y0, y0 + (y1 - y0) * .27)] if rev is not None else [])
    for lk, a, b in parts: skin_lamp(h, s.cut(lambda P, A, a=a, b=b: np.minimum(P[:, 1] - a, b - P[:, 1])), lk, .03, trim, .003, (1, .030), fine=f)


def microbus():
    """1963 forward-control bus: a straight two-tone split, a barred nose vent, ten windows, a roof rack with a surfboard."""
    L = 4.28; CRM = GLOSS((.90, .88, .80))
    def build(c):
        h, f = c.half, c.fine; lamps(c, [(.56, .80, .090)], bz=.020); lamps(c, [(.60, 1.02, .034)], lk=IND, bz=.008, deep=.03); bumper(c.lone, c.tub, .42, .075, .07, .03, fine=f, lk=CRM); bumper(c.lone, c.tub, .42, .075, .07, .03, front=False, fine=f, lk=CRM); lamps(c, [(.70, .78, .055)], False, TAIL, bz=.012); lamps(c, [(.70, .66, .032)], False, IND, bz=.008)
        for i in range(9): s = c.take(c.side(lambda z, y, i=i: rrect([c.z(3.46 + .056 * i) - z, z - c.z(3.482 + .056 * i), y - 1.22, 1.36 - y], .008))); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03)
        g = rr(-1, .36, .70, .86, .07); grl(c, g, (-.36, .36, .70, .86), "bars", CHR, .026, .004, .02, .03, .012, CRM); c.side_line([(.12, 1.235), (4.20, 1.235)], .012, .006, CHR)
        c.side_line([(1.45, .74), (3.0, .74)], .008, .005, CRM)
    def after(c):
        p = c.lone; badge(p, c.tprobe.front(0, 1.05), .062)
        q, m = c.gprobe.line(c.gprobe.front, [(0, y) for y in np.linspace(1.28, 1.78, 16)], .002); tube(p, q, .018, CRM, 10); y = c.S["H"] + .02
        for x in np.linspace(-.52, .52, 9): box(p, (x, y + .06, -.45), (.030, .008, 1.05), look(PLAIN, (.42, .26, .13), .5), None, .003)
        for z in np.linspace(-1.42, .52, 5): tube(p, [(-.62, y - .03, z), (-.58, y + .045, z), (.58, y + .045, z), (.62, y - .03, z)], .010, CHR, 10)
        for s in (-1, 1): tube(p, fillet_path([(s * .58, y + .13, .60), (s * .58, y + .13, -1.50)], .05), .010, CHR, 10); [cyl(p, (s * .58, y + .04, z), (s * .58, y + .13, z), .007, CHR, 10) for z in np.linspace(-1.42, .52, 5)]
        z = np.linspace(-1.75, .95, 60); u = (z + 1.75) / 2.70; w = .27 * np.sin(np.pi * np.clip(u, .015, .985) ** .85) ** .55; a = np.linspace(0, 2 * np.pi, 33)[:-1]; loft(p, [np.array([(-.12 + ww * np.cos(t), y + .17 + .035 * np.sin(t) + .10 * (uu - .5) ** 4 * 4, zz) for t in a]) for zz, ww, uu in zip(z, w, u)], GLOSS((.93, .90, .82)), cap0=True, cap1=True); [tube(p, [(-.12 + d, y + .2065 + .10 * (uu - .5) ** 4 * 4, zz) for zz, uu in zip(z[4:-4], u[4:-4])], .006, lk, 6, flat=.3) for d, lk in ((-.05, GLOSS((.80, .25, .10))), (0, GLOSS((.12, .42, .50))), (.05, GLOSS((.85, .60, .12))))]
        P, n = c.tprobe.back(0, .70); plate(p, P + n * .012, n, num="BUS 63"); mirror(c.half, c.tprobe, float(c.z(.60)), 1.27, "early", CHR); script(p, c.tprobe, c.tprobe.back, (0, .98), "Vista", .09, CHR)
        for zz in (-.72, -1.50): seat(p, (0, .80, zz), .60, .50, tone((.55, .20, .13)), "pleat", fine=c.fine)
    two = lambda P, c: P[:, 1] - 1.235
    W_ = [dict(to="door", f=(.46, .54), r=(1.10, 1.10), rad=.06)] + [dict(f=(a, a), r=(b, b), rad=.06) for a, b in ((1.24, 1.86), (1.93, 2.55), (2.62, 3.24), (3.31, 3.90))]
    return spec("Vista Bus", "Albrecht", 1963, L, 1.75, 1.94, 2.40, .98, .325, .19, .165, (1.385, 1.40), .22, [(0, 1.20), (.5, 1.225), (1, 1.21)], [(0, 1.21), (.5, 1.235), (1, 1.22)], [(0, .36), (.12, .28), (.85, .28), (1, .38)], (.12, .34), (4.20, 4.06), [(0, 1.90), (.3, 1.94), (.8, 1.94), (1, 1.90)], (.835, .725), build, after,
        dict(lea=(.55, .20, .13), hip=(1.02, .80), rear=None, floor=.50, dash=1.58, dashy=1.20, back=-2.0, w=.72, sw=.25, sback=.50, seat="pleat", gauges="one", dstyle="flat", dface=PNT, wheel=(.36, 1.13, 1.32), miry=1.74, mirz=1.62, hx=.36, tunnel=0, clutch=True), dict(kind="flat", d=3.78, y=.42, rear=True), dict(style="steel", tread="rib", steel=GLOSS((.90, .88, .80)), rimlk=GLOSS((.90, .88, .80)), cap=.105, vents=0, wall=WW(.10, .5)),
        one_door(.36, .50, 1.18, 1.23, 1.88, 1.10, "tee", CHR, sill=.10, ylo=.4), plan=((0, .86), (.12, .97), (.3, 1), (.8, 1), (1, .90)), rakef=((0, .06), (.5, 0), (1, .08)), raker=((0, .05), (.5, 0), (1, .05)), corner=(.34, .26), sq=(2.5, 2.8), soft=.05, pt=3, gc=(.32, .26), gsq=(2.6, 3.0), gsoft=.07, crown=.07, win=W_, back=(2.50, 2.50, .12, .84), ws=(.98, .96, .10, .86), tint=[(two, CRM)], trunk=dict(d=4.16, hw=.52, y=.70, rad=.08), wipe=((.36, 172), (-.06, 172)), wl=.30, exhaust=dict(x=.45, y=.27, r=.022, tips=1), steer=dict(style="spoke2" if False else "spoke3", r=.21, rim=CREAM, mark="A"), radiator=None, gh=dict(trim=CHR, rooflk=CRM, pillar=.07))


def wedge():
    """1977 V12 wedge: scissor-line doors, trapezoid arches, NACA ducts, a periscope trough down the roof, five-hole wheels."""
    L = 4.14
    def build(c):
        h, f = c.half, c.fine; s = c.take(c.face(rr(-1, .60, .285, .355, .006), True, 1.2)); s.offset(-.05).put(h, BLK); s.hem(h, DARK, .05); s = c.take(c.face(rr(.62, .82, .295, .35, .006), True, 1.5)); skin_lamp(h, s, IND, .02, BLK, .002, fine=f)
        for x0, x1 in ((.40, .70),): s = c.take(lambda P, A: np.minimum(rrect([P[:, 0] - x0, x1 - P[:, 0], P[:, 2] - c.z(.62), c.z(.34) - P[:, 2]], .008), A[:, 1] - 1.02)); s.put(h, PNT); s.offset(-.004).hem(h, BLK, .012)
        tail_lamps(c, .40, .84, .50, .60, True); s = c.take(c.face(rr(-1, .36, .47, .62, .006), False, 1.2)); s.offset(-.05).put(h, BLK); s.hem(h, DARK, .05); [box(c.lone, (0, y, -c.L2 + .055), (.35, .004, .02), BLK, None, .001) for y in np.arange(.49, .62, .024)]
        s = c.take(c.side(lambda z, y: poly([(c.z(2.78), .60), (c.z(2.50), .52), (c.z(1.98), .50), (c.z(2.50), .42), (c.z(2.78), .36)][::-1], .012)(z, y))); s.offset(-.09).put(h, BLK); s.hem(h, BLK, .09)
        for i in range(7): s = c.take(lambda P, A, i=i: np.minimum(rrect([P[:, 0] - .10, .46 - P[:, 0], P[:, 2] - c.z(3.56 + .062 * i), c.z(3.52 + .062 * i) - P[:, 2]], .006), A[:, 1] - 1.02)); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03)
    def after(c):
        p = c.lone; f = c.fine; P, n = c.tprobe.back(0, .41); plate(p, P + n * .015, n, num="CV 1977", w=.17, h=.062); script(p, c.tprobe, c.tprobe.back, (-.58, .455), "varenna", .045, CHR); mirror(c.half, c.tprobe, float(c.z(1.45)), .70, "modern", BLK)
        for s in (-1, 1):
            for x in (.20, .28): lathe(p, [(.030, .14), (.030, .004), (.034, 0), (.038, .004), (.037, .14)], (s * x, .30, -c.L2 + .02), Zf, CHR, 36); lathe(p, [(.030, .09), (0, .09)], (s * x, .30, -c.L2 + .02), -Zf, BLK, 20)
        z = float(c.z(4.0)); y = float(c.yc(z)) + .20; loft(p, [np.array([(x, y + (.012 if k else 0) - .10 * max(0, abs(x) - .62) , z + d) for d, k in ((.13, 0), (.12, 1), (-.13, 1), (-.14, 0))]) for x in np.linspace(-.86, .86, 21)], PNT, cap0=True, cap1=True, crease=20); [box(p, (s * .45, y - .10, z), (.010, .10, .085), PNT, None, .003) for s in (-1, 1)]
        P, n = c.tprobe.front(0, .42) if c.tprobe.front(0, .42)[0] is not None else c.tprobe.down(0, c.L2 - .2); lathe(p, [(.030, 0), (.030, .003), (0, .005)], P, n, GOLD, 32)
        for s in (-1, 1): box(p, (s * .30, .62, -.86), (.10, .10, .12), look(METAL, (.75, .75, .77), .3), None, .01)
    return spec("Cuneo V12", "Varenna", 1977, L, 1.89, 1.07, 2.45, .93, .300, .190, .205, (1.50, 1.52), .125, [(0, .42), (.11, .60), (.23, .675), (.34, .69), (.42, .70), (.62, .73), (.85, .755), (1, .70)], [(0, .43), (.12, .60), (.24, .675), (.34, .70), (.42, .73), (.62, .74), (.85, .77), (1, .705)], [(0, .24), (.15, .16), (.8, .15), (1, .30)], (.98, 2.02), (3.72, 2.62), [(.2, 1.03), (.50, 1.07), (.60, 1.06), (.75, .94), (.9, .82)], (.76, .52), build, after,
        dict(lea=(.62, .44, .26), hip=(-.14, .29), hx=.34, floor=.17, dash=.52, dashy=.66, back=-.66, w=.62, sw=.235, sback=.56, seat="bolster", gauges="two", dstyle="modern", dtop=(.06, .055, .05), wheel=(.34, .620, .12), miry=.99, mirz=.12, tunnel=.17), dict(kind="v12", d=3.20, y=.36, rear=True, under=.66), dict(style="alloy", tread="modern", n=5, face=metal((.70, .71, .73), .28), rimlk=metal((.72, .73, .75), .22), sw=1.7, lugs=0),
        one_door(1.36, 1.92, 2.42, .70, 1.06, .56, "flush", BLK, sill=.08, ylo=.16, r1=2.36, open=50), plan=((0, .82), (.18, .95), (.4, .985), (.75, 1), (1, .93)), rakef=((0, .06), (.45, 0), (1, .10)), raker=((0, .12), (.5, 0), (1, .02)), corner=(.18, .10), sq=(2.6, 4), soft=.016, pt=6, gc=(.16, .20), gsq=(3.2, 3.4), gsoft=.016, crown=.02, ws=(.99, .92, .04, .95), win=[dict(to="door", f=(1.62, 2.12), r=(2.36, 2.34), rad=.01), dict(f=(2.48, 2.46), r=(2.92, 2.62), rad=.01)], back=(2.36, 2.38, .34, .86), Rr=.335, rimr=.195, twr=.29, af=dict(p=3.4, h=.340), ar=dict(p=3.4, flare=(.02, .06)), mid=True, hood=dict(d=(.10, .92), hw=[(.1, .66), (.9, .74)], rad=.02), trunk=dict(d=3.48, hw=.60, y=.70, rad=.02, hang="front"), susp="coil", exhaust=None, wipe=((.02, 170),), wl=.55, steer=dict(style="spoke3", r=.175, mark="V"), brake=("disc", IRON, GOLD))


def boxer4x4():
    """Boxy luxury 4x4: flat glass, exposed hinges, a spare on the back door, side pipes, wing-top signals."""
    L = 4.42
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .82, .80, 1.00, .015); grl(c, g, (-.44, .44, .81, .99), "egg", metal((.30, .31, .33), .3), .050, .006, .02, .04, .008, BLK); [(box(h, np.array([x, .90, c.L2 - .085]), (.075, .075, .02), metal((.75, .76, .78), .1), None, .010), box(h, np.array([x, .90, c.L2 - .062]), (.066, .066, .003), HEAD, None, .004)) for x in (.56, .73)]; bumper(c.lone, c.tub, .60, .11, .07, .04, fine=f, style="box", lk=GLOSS((.05, .05, .055))); bumper(c.lone, c.tub, .60, .09, .06, .04, front=False, fine=f, style="box", lk=GLOSS((.05, .05, .055))); tail_lamps(c, .70, .84, .80, .98, True); c.side_line([(.16, .92), (4.36, .92)], .022, .012, GLOSS((.06, .06, .065)))
    def after(c):
        p = c.lone; f = c.fine; badge(p, c.tprobe.front(0, 1.045), .042)
        z = -c.L2 - .17; ax = -Zf; w = wheel("alloy", c.S["R"] * .97, c.S["rim"], .22, c.fine, tread="mud", n=5, face=GLOSS((.05, .05, .055)), rimlk=GLOSS((.05, .05, .055))); p.ext(w.moved(rot(Yu, 90), (.08, 1.02, z + .02))); lathe(p, [(.12, -.06), (.12, .05), (0, .05)], (.08, 1.02, z + .05), -Zf, BLK, 32)
        for s in (-1, 1):
            q = np.array([(s * .74, float(c.yc(c.z(.42))) + .012, float(c.z(.42)))])[0]; box(p, q, (.048, .020, .085), IND, None, .012); box(p, q - (0, .018, 0), (.054, .010, .092), BLK, None, .004)
            z0, z1 = c.S["zf"] - .50, c.S["zr"] + .52; tube(p, fillet_path([(s * .60, .34, z0 + .10), (s * .86, .345, z0), (s * .86, .345, z1), (s * .60, .34, z1 - .10)], .06), .040, CHR, 18); box(p, (s * .88, .40, (z0 + z1) / 2), (.07, .012, (z0 - z1) / 2 - .06), metal((.72, .73, .75), .3), None, .004); [box(p, (s * .88, .4135, z_), (.055, .002, .035), BLK) for z_ in np.linspace(z1 + .15, z0 - .15, 12)]
        tube(p, fillet_path([(-.56, .56, c.L2 + .06), (-.56, 1.02, c.L2 + .10), (.56, 1.02, c.L2 + .10), (.56, .56, c.L2 + .06)], .06), .028, CHR, 16); P = np.array([-.42, .80, -c.L2 - .012]); plate(p, P, -Zf, num="HL 4X4"); mirror(c.half, c.tprobe, float(c.z(1.42)), 1.14, "modern", PNT); script(p, c.tprobe, c.tprobe.back, (-.52, 1.10), "albrecht", .05, CHR)
        y = c.S["H"]; [box(p, (s * .60, y + .025, -.55), (.018, .014, 1.05), BLK, None, .006) for s in (-1, 1)]
    W_ = [dict(to="door_front", f=(1.44, 1.58), r=(2.18, 2.18), rad=.02), dict(to="door_rear", f=(2.26, 2.26), r=(3.02, 3.02), rad=.02), dict(f=(3.14, 3.14), r=(4.18, 4.14), rad=.03)]
    return spec("Hochland", "Albrecht", 2004, L, 1.78, 1.95, 2.85, .72, .385, .245, .265, (1.50, 1.50), .24, [(0, 1.10), (.3, 1.14), (1, 1.15)], [(0, 1.115), (.3, 1.165), (1, 1.165)], [(0, .50), (.2, .44), (.8, .44), (1, .52)], (1.26, 1.52), (4.36, 4.28), [(0, 1.92), (.4, 1.945), (1, 1.93)], (.82, .725), build, after,
        dict(lea=(.42, .20, .12), hip=(.04, .90), rear=-.82, floor=.56, dash=.72, dashy=1.17, back=-2.0, w=.70, sw=.24, sback=.60, seat="plain", headrest=True, gauges="screen", dstyle="modern", dtop=(.05, .05, .055), wheel=(.36, 1.16, .36), miry=1.76, mirz=.46, hx=.36, tunnel=.14, shift="console", clutch=False, radio=False, vents=True), dict(kind="v8", d=.76, y=.60, cov=metal((.4, .4, .42), .3)), dict(style="alloy", tread="modern", n=5, face=GLOSS((.05, .05, .055)), rimlk=metal((.7, .71, .73), .2), sw=1.1, lugs=5, mark="A"),
        four(1.30, 0, 2.22, (2.96, 3.06), 1.14, 1.90, 1.02, "lever", sill=.05, tops=(.20, 0)), plan=((0, .97), (.1, 1), (.9, 1), (1, .985)), corner=(.07, .05), sq=(4.5, 6), soft=.016, pt=7, gc=(.08, .06), gsq=(5, 6), gsoft=.018, crown=.018, win=W_, back=(2.46, 2.46, .08, .88), arch=dict(r=.455, h=.44, flare=(.035, .045)), hood=dict(d=(.10, 1.20), hw=[(0, .62), (1.2, .66)], rad=.02), susp="coil", beam=True, exhaust=None, radiator=(.34, .62, 1.05, .30), brake=("disc", IRON, GLOSS((.72, .06, .05))), wl=.36, steer=dict(style="modern", r=.19, mark="A"))


def kei():
    """Tiny flatbed workhorse: a cab over the front wheels, drop-side bed, a rack of crates, white steel wheels."""
    L = 3.40; TOP = .74
    def build(c):
        h, f = c.half, c.fine; lamps(c, [(.55, .78, .075)], bz=.014, bezel=BLK); s = c.take(c.face(rr(.36, .68, .655, .69, .006), True, 1.4)); skin_lamp(h, s, IND, .02, BLK, .002, fine=f); g = rr(-1, .40, .74, .82, .01); grl(c, g, (-.40, .40, .74, .82), "bars", BLK, .020, .004, .02, .03, .004, BLK); bumper(c.lone, c.tub, .47, .11, .03, .025, fine=f, style="box", lk=GLOSS((.16, .16, .17)))
        c.b = c.b.cut(lambda P, A: np.maximum(P[:, 2] - c.z(1.24), -9.))   # only the cab is a body; the bed is its own
    def after(c):
        p = c.lone; f = c.fine; z0, z1 = float(c.z(1.30)), float(c.z(3.38)); zc, hz = (z0 + z1) / 2, (z0 - z1) / 2; w = .72; WH = PNT; y = TOP
        box(p, (0, y - .03, zc), (w, .022, hz), WH, None, .004); n = 16
        for i in range(n): box(p, (-w + (i + .5) * 2 * w / n, y - .004, zc), (w / n * .72, .006, hz - .02), metal((.55, .56, .57), .45), None, .002)
        for s in (-1, 1):  # drop sides with ribs and latches
            box(p, (s * w, y + .13, zc), (.014, .145, hz), WH, None, .004); [box(p, (s * (w + .017), y + .13, zc + dz), (.006, .115, .10), WH, None, .004) for dz in np.linspace(-hz + .17, hz - .17, 7)]; [cyl(p, (s * (w + .02), y - .02, zc + dz), (s * (w + .02), y + .05, zc + dz), .011, STEEL, 12) for dz in np.linspace(-hz + .2, hz - .2, 4)]; tube(p, [(s * w, y + .275, z0), (s * w, y + .275, z1)], .012, WH, 10); box(p, (s * .60, .58, z1 + .02), (.085, .050, .025), TAIL, None, .006); box(p, (s * .42, .58, z1 + .02), (.055, .050, .025), IND, None, .006)
            box(p, (s * .32, .56, zc), (.030, .055, hz + .30), BLK, None, .006); box(p, (s * .70, .46, c.S["zr"] - .34), (.09, .13, .006), BLK, None, .003)
        for z in (z1, z0): box(p, (0, y + .13, z), (w, .145, .014), WH, None, .004)
        for x in np.linspace(-w + .1, w - .1, 6): cyl(p, (x, y + .27, z0 + .02), (x, y + .92, z0 + .02), .011, WH, 12)
        for yy in (.45, .68, .92): cyl(p, (-w, y + yy, z0 + .02), (w, y + yy, z0 + .02), .013, WH, 12)
        r = np.random.default_rng(5); WD = [look(PLAIN, (.55 + .1 * k, .38 + .08 * k, .20 + .05 * k), .3) for k in (0, .5, 1)]
        for i, (x, yy, z, k) in enumerate(((-.42, 0, -.55, 0), (.0, 0, -.55, 1), (.42, 0, -.55, 2), (-.42, .29, -.55, 1), (.05, .29, -.55, 0), (-.42, 0, -1.10, 2), (.10, 0, -1.10, 0))):  # slatted produce crates
            o = np.array([x, y + .15 + yy, z])
            for dy in (-.10, 0, .10): [box(p, o + (0, dy, s * .20), (.19, .036, .006), WD[k], None, .002) for s in (-1, 1)]; [box(p, o + (s * .19, dy, 0), (.006, .036, .20), WD[k], None, .002) for s in (-1, 1)]
            [box(p, o + (a * .178, 0, b * .188), (.012, .14, .012), WD[k]) for a in (-1, 1) for b in (-1, 1)]; col = [(.75, .16, .08), (.85, .50, .08), (.35, .55, .14)][i % 3]
            for q in range(26): ball(p, o + (r.uniform(-.14, .14), r.uniform(.02, .10), r.uniform(-.15, .15)), .042, GLOSS(tuple(np.array(col) * r.uniform(.8, 1.1))), 14, 10)
        plate(p, (0, .50, z1 + .0), -Zf, num="KW 34 66"); mirror(c.half, c.tprobe, float(c.z(.42)), 1.02, "truck", BLK); c.sign("door", "LAU'S PRODUCE", .060, .78, .84, tone((.06, .30, .14))); c.sign("door", "WENTWORTH AVE", .036, .78, .765, tone((.06, .30, .14))); script(p, c.tprobe, c.tprobe.front, (0, .87), "hoshida", .05, BLK)
    return spec("Porter Mini", "Hoshida", 1991, L, 1.48, 1.78, 1.905, .60, .265, .155, .145, (1.30, 1.29), .17, [(0, .98), (.35, 1.00), (1, 1.00)], [(0, .985), (.35, 1.01), (1, 1.01)], [(0, .36), (.35, .34), (1, .40)], (.05, .44), (1.24, 1.20), [(0, 1.76), (.2, 1.78), (.4, 1.77)], (.705, .60), build, after,
        dict(lea=(.30, .31, .33), hip=(.66, .72), hx=.31, floor=.42, dash=1.34, dashy=1.00, back=.50, w=.62, sw=.20, sback=.50, seat="plain", gauges="one", dstyle="pad", wheel=(.31, .97, 1.02), miry=1.62, mirz=1.18, tunnel=.0), dict(kind="i4", d=1.0, y=.36, under=.62), dict(style="steel", tread="rib", steel=GLOSS((.86, .86, .84)), rimlk=GLOSS((.86, .86, .84)), cap=.05, vents=8),
        one_door(.20, .52, 1.14, 1.00, 1.74, .90, "flap", BLK, sill=.08, ylo=.35), plan=((0, .92), (.08, .99), (.3, 1), (1, 1)), rakef=((0, .03), (.4, 0), (1, .02)), corner=(.16, .05), sq=(3, 6), soft=.03, gc=(.16, .05), gsq=(3, 6), win=[dict(to="door", f=(.32, .58), r=(1.08, 1.08), rad=.03)], back=(2.50, 2.50, .14, .86), ar=dict(cut=False), wipe=((.40, 172), (-.10, 172)), wl=.36, exhaust=dict(x=.35, y=.24, r=.018, tips=1), steer=dict(style="spoke3" , r=.18, mark="H"), radiator=None, railf=.40, sizes=None)


def rodder():
    """1932 three-window coupe, fenderless and chopped: a chromed blower motor in the open, drag slicks, flame licks, tan hide."""
    L = 3.72; CH = CHR
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .245, .40, .90, .05); grl(c, g, (-.245, .245, .40, .90), "bars" if False else "vbars" if False else "bars", CH, .022, .004, .02, .03, .012); lamps(c, [(.44, .66, .045)], False, TAIL, bz=.010, deep=.03)
    def after(c):
        p = c.lone; f = c.fine; zf, zr = c.S["zf"], c.S["zr"]; h = Part("h")
        tube(h, catmull([(0, .30, zf), (.35, .29, zf), (.58, .325, zf), (.66, .34, zf)], 8), .024, CH, 16); [tube(h, [(.34, .40, zf - .02 + dz), (.58, .34, zf + dz)], .010, CH, 8) for dz in (-.03, .03)]; tube(h, [(.44, .36, zf), (.40, .42, zf - 1.05)], .016, CH, 12); lathe(h, [(.075, .02), (.105, 0), (.112, -.03), (.10, -.09), (.05, -.15), (0, -.16)], (.44, .74, zf + .10), Zf, CH, 48); h.ext(*[]); round_lamp(h, np.array([.44, .74, zf + .125]), .098, Zf, HEAD, CH, fine=f); tube(h, [(.44, .63, zf + .06), (.36, .52, zf + .0), (.26, .48, zf - .02)], .014, CH, 10)
        for i in range(4):  # a header pipe for each cylinder, gathered into a lake pipe
            z0 = zf - .34 - .125 * i; tube(h, catmull([(.20, .72, z0), (.36, .72, z0 - .01), (.44, .58, z0 - .10), (.46, .42, zf - 1.05)], 8), .021, CH, 14)
        tube(h, [(.46, .40, zf - 1.02), (.70, .27, zf - 1.35), (.70, .27, zr + .62)], .042, CH, 20); h.both(); p.ext(h)
        y = .93; z = zf - .56; box(p, (0, y - .06, z), (.13, .05, .24), CH, None, .012); [box(p, (0, y + .055 + .0 * k, z - .21 + .042 * k), (.105, .065, .006), CH, None, .003) for k in range(11)]; box(p, (0, y + .055, z), (.10, .058, .22), CH, None, .012); box(p, (0, y + .13, z), (.12, .014, .23), CH, None, .004)
        for zz in (z - .11, z + .11): lathe(p, [(.075, 0), (.080, .05), (.092, .06), (.092, .13), (.03, .145), (0, .15)], (0, y + .145, zz), Yu, CH, 40)
        for x_, y_, r_ in ((0, .52, .085), (0, y + .05, .055)): lathe(p, [(r_, -.035), (r_ + .008, -.03), (r_ + .008, .03), (r_, .035), (0, .036)], (x_, y_, zf - .27), Zf, CH, 40)
        tube(p, [(-.088, .52, zf - .27), (-.058, y + .05, zf - .27)], .010, BLK, 8, flat=2.5); tube(p, [(.088, .52, zf - .27), (.058, y + .05, zf - .27)], .010, BLK, 8, flat=2.5); [box(p, (s * .20, .74, z - .02), (.055, .035, .26), CH, rot(Zf, -s * 35), .010) for s in (-1, 1)]
        P, n = c.tprobe.back(0, .52); plate(p, P + n * .014, n, num="32 ROD"); c.sign(None, "Deuce" if False else "HALSTED ST", .05, 2.95, .62, CREAM)
        FL = [GLOSS((.92, .62, .08)), GLOSS((.88, .28, .05))]
        for (a, b, y0, y1) in ((.42, 1.30, .84, .80), (.42, 1.75, .74, .72), (.42, 1.22, .62, .60), (.42, 1.55, .52, .50)):  # flame licks
            for sd, fn in ((1, lambda z_, y_: c.tprobe.side(z_, y_)), (-1, lambda z_, y_: c.tprobe.hit((-3, y_, z_), (1, 0, 0)))):
                q = [fn(float(c.z(d)), y0 + (y1 - y0) * t + .025 * np.sin(t * 5)) for t, d in zip(np.linspace(0, 1, 26), np.linspace(a, b, 26))]; q = [(P_ + n_ * .0012, t) for (P_, n_), t in zip(q, np.linspace(0, 1, 26)) if P_ is not None]
                if len(q) > 6: [tube(p, np.array([k[0] for k in q]), [max(.0008, wd * (1 - k[1]) ** .7) for k in q], lk, 8, flat=.06) for wd, lk in ((.050, FL[1]), (.036, FL[0]))]
    return spec("Halsted Three-Window", "Halden", 1932, L, 1.36, 1.42, 2.69, .32, .325, .19, .165, (1.42, 1.66), .24, [(0, .86), (.12, .88), (.42, .92), (.75, .95), (1, .80)], [(0, .93), (.12, .95), (.42, 1.00), (.75, .99), (1, .82)], [(0, .38), (.2, .36), (.75, .34), (1, .40)], (1.44, 1.56), (2.90, 2.70), [(.3, 1.40), (.55, 1.42), (.75, 1.40)], (.62, .56), build, after,
        dict(lea=(.62, .40, .22), hip=(-.20, .52), hx=.27, floor=.40, dash=.34, dashy=.96, back=-.70, w=.52, sw=.22, sback=.44, seat="tuck" if False else "pleat", gauges="two", dstyle="flat", dface=PNT, wheel=(.27, .93, .06), miry=1.33, mirz=.10, tunnel=.12, bench=False, radio=False), dict(kind="v8", d=.88, y=.56, cov=CHR, block=GLOSS((.70, .10, .06))), dict(style="steel", tread="slick" if False else "rib", steel=GLOSS((.72, .08, .05)), rimlk=GLOSS((.72, .08, .05)), cap=.085, vents=0),
        one_door(1.62, 1.70, 2.34, .95, 1.36, .86, "tee", CHR, sill=.07, ylo=.4, hang="rear"), plan=((0, .42), (.12, .50), (.40, .86), (.55, 1), (.78, .98), (1, .74)), rakef=((0, .02), (.5, 0), (1, .05)), raker=((0, .10), (.35, 0), (.7, .08), (1, .30)), corner=(.10, .30), sq=(3.4, 2.4), soft=.045, pt=2.6, gc=(.16, .24), gsq=(3, 2.8), gsoft=.05, crown=.045, win=[dict(to="door", f=(1.74, 1.78), r=(2.28, 2.28), rad=.04)], back=(2.50, 2.50, .22, .80), Rr=.375, rimr=.19, twr=.27, af=dict(cut=False), ar=dict(cut=False), trunk=dict(d=3.02, hw=.44, y=.62, rad=.08), exhaust=None, wipe=((.10, 172),), wl=.22, steer=dict(style="spoke3", r=.19, mark="H", rim=tone((.62, .40, .22))), radiator=(.22, .44, .86, .14), hood=dict(d=(.16, .40), hw=.24 if False else [(0, .22), (.5, .26)], rad=.02))


CARS.update({"vista": microbus, "cuneo": wedge, "hochland": boxer4x4, "porter": kei, "rodder": rodder})
