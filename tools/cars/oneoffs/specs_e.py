"""The one-offs, fifth set: the working trucks, the amphibian and the cars from before the war."""
from car import *
from specs_a import WW
from specs_c import fillet_path
CARS = {}


def bull():
    """1972 packing-house pickup: egg-crate grille, a wood-floored bed, stake sockets, a fire engine's V8 and a tow boom's hook."""
    L = 5.24; d0, d1 = 3.02, 5.06
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .60, .70, .90, .03); grl(c, g, (-.60, .60, .70, .90), "egg", metal((.62, .63, .65), .25), .048, .006, .02, .04, .012); lamps(c, [(.77, .80, .092)], bz=.022); s = c.take(c.face(rr(.68, .86, .635, .675, .012), True, 1.5)); skin_lamp(h, s, IND, .02, CHR, .004, fine=f)
        bumper(c.lone, c.tub, .52, .080, .05, .03, fine=f, style="box"); bumper(c.lone, c.tub, .52, .080, .05, .03, front=False, fine=f, style="box"); s = c.take(c.face(rr(.80, .93, .74, .96, .02), False, 1.2)); skin_lamp(h, s.cut(lambda P, A: P[:, 1] - .80), TAIL, .03, CHR, .004, (1, .03), fine=f); skin_lamp(h, s.cut(lambda P, A: .797 - P[:, 1]), REV, .03, CHR, .004, fine=f)
        # the bed: opening, inner walls, wheel boxes, an oak floor with steel strips
        zf, zr = float(c.z(d0)), float(c.z(d1)); xi, fl = .79, .69; c.take(lambda P, A: np.minimum(rrect([xi - P[:, 0], zf - P[:, 2], P[:, 2] - zr], .03), (A[:, 1] - .97))); top = float(c.ys(c.z(4.0))) - .008
        for P0, P1, u in (((xi, fl, zf), (xi, fl, zr), 0), ((xi, fl, zf), (0, fl, zf), 1), ((xi, fl, zr), (0, fl, zr), 1)):
            P0, P1 = np.array(P0), np.array(P1); G = np.array([[P0 + (P1 - P0) * t + (0, (lambda q: q + k * (top - q))(fl + .26 * (u == 0) * (abs(P0[2] + (P1 - P0)[2] * t - c.S['zr']) < .44)) - fl, 0) + (np.array([-1, 0, 0]) if not u else np.array([0, 0, -np.sign(P0[2] - (zf + zr) / 2)])) * (.012 * (abs(k - .5) < .18)) for t in np.linspace(0, 1, 30 if f else 3)] for k in np.linspace(0, 1, 13 if f else 2)]); s = Surf.grid(G); s.put(h, PNT); s.back(h, PNT)
        n = 9
        for i in range(n): x = -.74 + 1.48 * i / (n - 1); box(c.lone, (x, fl - .012, (zf + zr) / 2), (.078, .012, (zf - zr) / 2 - .006), [OAK, WOOD, tone((.44, .29, .15))][i % 3], None, .002); box(c.lone, (x + .0925, fl + .001, (zf + zr) / 2), (.012, .003, (zf - zr) / 2 - .01), metal((.45, .44, .43), .45), None, .001) if i < n - 1 else None
        box(h, (.695, fl + .13, c.S["zr"]), (.095, .13, .42), PNT, None, .03); [box(h, (.865, top + .009, z), (.022, .004, .035), BLK) for z in np.linspace(zf - .10, zr + .10, 4)]
        for a, b in (((.22, .99), (5.12, .99)),): c.side_line([a, b], .012, .006, metal((.62, .63, .65), .25))
        c.side_line([(.90 + .55, .50), (3.45, .50)], .010, .006, metal((.62, .63, .65), .25))
    def after(c):
        p = c.lone; f = c.fine; mirror(c.parts["door"], c.tprobe, float(c.z(1.62)), 1.06, "truck", CHR); P, n = c.tprobe.back(0, .86); script(p, c.tprobe, c.tprobe.back, (0, .86), "GARLAND", .150, GLOSS((.90, .87, .78)), deep=.004); plate(p, c.tprobe.back(0, .60)[0] + (0, 0, -.012) if False else np.array([-.45, .60, -c.L2 - .035]), -Zf, num="BULL 72"); prism(p, fillet([(0, -.045), (.09, -.012), (.055, .03), (0, .018), (-.055, .03), (-.09, -.012)], .006, 3), c.tprobe.front(0, .80)[0] - (0, 0, .015), Xl, Yu, .012, GLOSS((.75, .12, .08)), .003)
        for t, s, y in (("STOCKYARD", .100, .77), ("PACKING CO.", .062, .675), ("KASKAW 4-1127", .036, .605)): c.sign("door", t, s, 2.15, y, GLOSS((.90, .85, .70)))
        # tailgate seams, chains, latches; stake rails of oak; the pull hook
        z = -c.L2 + .10; q = np.array([c.tprobe.back(x, .70)[0] for x in np.linspace(-.76, .76, 30)]); tube(p, q + (0, 0, -.0004), .0022, BLK, 6)
        for s in (-1, 1):
            for j in range(2): y = 1.08 + .13 * j; box(p, (s * .865, y + .05, float(c.z(4.04))), (.014, .042, 1.0), OAK, None, .003); [bolt(p, (s * .880, y + .05, z_), (s, 0, 0), .007, STEEL) for z_ in np.linspace(float(c.z(3.13)), float(c.z(4.95)), 4)]
            for z_ in np.linspace(float(c.z(3.12)), float(c.z(4.96)), 4): box(p, (s * .845, 1.12, z_), (.012, .16, .022), OAK, None, .002)
        o = np.array([0, .47, -c.L2 - .06]); box(p, o + (0, 0, .06), (.12, .06, .05), IRON, None, .006); tube(p, catmull([o, o - (0, 0, .06), o + (0, .05, -.10), o + (0, .085, -.06), o + (0, .075, -.03)], 8), .016, RED, 14); lathe(p, [(.03, 0), (.03, .04), (0, .045)], (.62, .698, float(c.z(3.3))), Yu, STEEL, 20)
        o = np.array([.30, .72, float(c.z(3.42))]); [torus(p, o + (0, .02 + .022 * i, 0), Yu, .15 - .006 * i, .013, tone((.50, .40, .26)), 40, 8) for i in range(5)]; [cyl(p, (s * .30, 1.79 + .0, float(c.z(2.05))), (s * .30, 1.81, float(c.z(2.05))), .028, AMBL, 16, bevel=.006) for s in (-1, 0, 1)]
    return dict(slug="stockyard-bull", name="Stockyard Bull", maker="Garland Truck Division", year=1972, L=L, W=2.00, H=1.79, wb=3.03, foh=.88, R=.375, rim=.200, tw=.215, trf=1.62, trr=1.58, clr=.22,
        body=dict(ends=(.09, 5.18), plan=[(.09, .955), (.9, .985), (3.0, .985), (5.18, .97)], rakef=[(0, .06), (.3, .01), (.6, 0), (1, .03)], raker=[(0, .02), (.5, 0), (1, .0)], yb=[(.09, .46), (.6, .38), (1.4, .33), (3.7, .36), (4.5, .44), (5.18, .48)], ys=[(.09, .975), (.7, 1.04), (1.6, 1.075), (2.9, 1.085), (3.05, 1.075), (5.18, 1.075)], yc=[(.09, .97), (.6, 1.06), (1.5, 1.115), (2.9, 1.11), (3.1, 1.078), (5.18, 1.075)], pt=5., soft=.030, corner=(.16, .07), sq=(4.0, 7.)),
        arch=dict(r=.455, h=.435), gh=dict(front=(1.52, 1.90), rear=(2.94, 2.74), hw=(.815, .690), belt=[(1.4, 1.07), (3.0, 1.07)], roof=[(1.5, 1.765), (2.2, 1.79), (2.9, 1.76)], crown=.035, corner=(.24, .16), sq=(3.4, 4.6), soft=.035, ws=(1.0, .97, .06, .90), win=[dict(to="door", f=(1.74, 2.02), r=(2.58, 2.56), rad=.03, v1=.90)], back=(2.42, 2.42, .08, .86), pillar=.05, trim=BLK, tw=.007),
        doors=[dict(name="door", y=(.3, 1.08, 1.75), f=(1.60, 1.60, 1.93), r=(2.68, 2.68, 2.63), handle=(2.54, .985, "flap"), sill=.05)], hood=dict(d=(.13, 1.46), hw=[(.1, .74), (1.5, .76)], rad=.03),
        cab=dict(lea=(.20, .10, .06), hip=(.12, .80), floor=.46, dash=.76, dashy=1.12, back=-.38, w=.78, bench=True, sback=.52, seat="pleat", gauges="two", dstyle="flat", dface=PNT, wheel=(.38, 1.12, .46), miry=1.62, mirz=.42, hx=.38, tunnel=.10, carpet=(.05, .05, .05)), steer=dict(style="spoke3", r=.215, mark="G"),
        engine=dict(kind="v8", d=.98, y=.52, cov=GLOSS((.70, .06, .04))), radiator=(.34, .52, .90, .40), exhaust=dict(x=.55, y=.36, r=.036, tips=1), wheel=dict(style="steel", tread="block", steel=WHT, rimlk=WHT, cap=.10, vents=8, mark="G", letters=(["TRUCK 8PLY"], (.14, .14, .14), .02)), brake=("disc", IRON, IRON), braker=("drum", IRON, IRON), wl=.44, build=build, after=after)


def snowbird():
    """1979 two-door 4x4 kept as it finished the blizzard: a yellow plough blade on its frame, amber beacon, chains on the back."""
    L = 4.69
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .56, .785, .965, .015); grl(c, g, (-.56, .56, .785, .965), "egg", metal((.55, .56, .57), .3), .044, .006, .02, .04, .009); lamps(c, [(.745, .875, .090)], bz=.024); s = c.take(c.face(rr(.65, .84, .715, .755, .008), True, 1.3)); skin_lamp(h, s, IND, .02, CHR, .003, fine=f)
        bumper(c.lone, c.tub, .60, .080, .05, .03, fine=f, style="box"); bumper(c.lone, c.tub, .60, .080, .05, .03, front=False, fine=f, style="box"); s = c.take(c.face(rr(.79, .90, .80, 1.05, .015), False, 1.2)); skin_lamp(h, s.cut(lambda P, A: P[:, 1] - .87), TAIL, .03, CHR, .004, (1, .035), fine=f); skin_lamp(h, s.cut(lambda P, A: .867 - P[:, 1]), REV, .03, CHR, .004, fine=f)
        for y in (.56, 1.075): c.side_line([(.24, y), (4.55, y)], .010, .006, CHR)
    def after(c):
        p = c.lone; f = c.fine; z0 = c.L2 + .34; YEL = GLOSS((.93, .66, .05)); x = np.linspace(-1.12, 1.12, 50); t = np.linspace(-.95, .95, 22)  # a curved mouldboard
        G = np.array([[(xx, .46 + .36 * np.sin(a) / np.sin(.95), z0 + .20 - .32 * np.cos(a) + .02 * 0) for xx in x] for a in t]); s = Surf.grid(G); s.put(p, YEL); s.back(p, YEL); s2 = Surf(s.P + (0, 0, -.006), s.N, s.T); s2.put(p, YEL); s2.back(p, YEL); box(p, (0, .115, z0 + .05), (1.12, .055, .008), metal((.40, .38, .36), .5), rot(Xl, -20), .002); [bolt(p, (xx, .14, z0 + .064), (0, .3, 1), .011, STEEL) for xx in np.linspace(-1.0, 1.0, 9)]
        for xx in np.linspace(-1.0, 1.0, 7): q = np.array([(xx, .46 + .36 * np.sin(a) / np.sin(.95), z0 + .20 - .32 * np.cos(a) - .025) for a in t[::2]]); tube(p, q, .020, YEL, 6, flat=.5)
        for s_ in (-1, 1): tube(p, [(s_ * .42, .34, c.L2 - .35), (s_ * .30, .30, z0 - .16)], .032, BLK, 12); cyl(p, (s_ * .10, .58, c.L2 + .05), (s_ * .55, .52, z0 - .14), .030, BLK, 18, bevel=.004); cyl(p, (s_ * .33, .55, c.L2 + .14), (s_ * .60, .515, z0 - .13), .015, CHR, 14); a = np.linspace(0, 2 * np.pi * 7, 90); u = np.array([s_ * .62, .82, z0 - .13]); w = np.array([s_ * .62, .36, z0 - .20]); e = unit(w - u); b1 = unit(np.cross(e, Xl)); b2 = np.cross(e, b1); tube(p, u + np.outer(a / a[-1] * np.linalg.norm(w - u), e) + .036 * (np.outer(np.cos(a), b1) + np.outer(np.sin(a), b2)), .006, STEEL, 8); cyl(p, (s_ * 1.05, .82, z0 + .0), (s_ * 1.05, 1.32, z0 + .0), .008, GLOSS((.9, .25, .05)), 10); ball(p, (s_ * 1.05, 1.335, z0), .022, GLOSS((.9, .25, .05)), 14, 10)
        tube(p, fillet_path([(-.48, .40, c.L2 + .06), (-.48, .98, c.L2 + .08), (.48, .98, c.L2 + .08), (.48, .40, c.L2 + .06)], .05), .026, BLK, 14); cyl(p, (0, .50, c.L2 + .10), (0, .92, c.L2 + .12), .038, BLK, 20, bevel=.006); cyl(p, (0, .40, c.L2 + .10), (0, .50, c.L2 + .10), .018, CHR, 14)
        for s_ in (-1, 1): P = np.array([s_ * .40, 1.02, c.L2 + .08]); box(p, P + (0, .055, 0), (.085, .055, .045), BLK, None, .012); box(p, P + (0, .055, .046), (.074, .045, .002), HEAD, None, .001)
        y = c.S["H"] - .01; lathe(p, [(.085, 0), (.085, .025), (.070, .030)][::-1] if False else [(0, 0), (.085, 0), (.085, .028), (0, .028)][::-1], (0, y, .05), Yu, BLK, 36); lathe(p, [(.070, 0), (.072, .07), (.062, .11), (.035, .13), (0, .135)], (0, y + .028, .05), Yu, AMBL, 36); mirror(c.parts["door"], c.tprobe, float(c.z(1.55)), 1.17, "truck", CHR)
        for t_, s_, y_ in (("CITY OF KASKAW", .058, .90), ("SNOW COMMAND", .070, .81), ("UNIT 79", .055, .70)): c.sign("door", t_, s_, 2.02, y_, tone((.10, .22, .48)))
        script(p, c.tprobe, c.tprobe.back, (0, .97), "SNOWBIRD", .085, tone((.10, .22, .48)), deep=.002); plate(p, np.array([0, .79, -c.L2 + .055]), -Zf, num="M 1979"); Zr = c.S["zr"]
        for i in range(12):  # road salt bags under the back window
            box(p, (-.42 + .28 * (i % 4), .76 + .085 * (i // 4), -1.52), (.125, .038, .18), tone((.80, .78, .70) if i % 3 else (.72, .74, .78)), None, .030)
    dirt = None
    return dict(slug="the-snowbird", name="The Snowbird", maker="Garland", year=1979, L=L, W=2.02, H=1.90, wb=2.705, foh=.87, R=.400, rim=.200, tw=.250, trf=1.67, trr=1.60, clr=.27, tint=[(lambda P, c: np.minimum(P[:, 1] - 1.32, 9.), GLOSS((.90, .89, .85))), ],
        body=dict(ends=(.09, 4.62), plan=[(.09, .96), (.9, .99), (4.62, .98)], rakef=[(0, .06), (.3, .01), (.6, 0), (1, .02)], raker=[(0, .02), (.5, 0), (1, .02)], yb=[(.09, .54), (.6, .46), (1.4, .42), (3.2, .42), (3.9, .50), (4.62, .56)], ys=[(.09, 1.055), (.7, 1.11), (1.5, 1.145), (4.62, 1.16)], yc=[(.09, 1.05), (.6, 1.13), (1.4, 1.185), (4.62, 1.175)], pt=5.5, soft=.026, corner=(.14, .09), sq=(4.2, 6.)),
        arch=dict(r=.475, h=.455), gh=dict(front=(1.42, 1.84), rear=(4.56, 4.40), hw=(.835, .705), belt=[(1.4, 1.14), (4.6, 1.15)], roof=[(1.4, 1.88), (2.2, 1.90), (4.5, 1.88)], crown=.030, corner=(.20, .14), sq=(3.8, 5.), soft=.030, ws=(1.0, .97, .06, .91), win=[dict(to="door", f=(1.62, 1.96), r=(2.52, 2.50), rad=.03, v1=.91), dict(f=(2.68, 2.66), r=(4.14, 4.04), rad=.05, v1=.90)], back=(2.40, 2.40, .08, .88), pillar=.05, trim=BLK, tw=.008),
        doors=[dict(name="door", y=(.4, 1.15, 1.86), f=(1.48, 1.48, 1.86), r=(2.60, 2.60, 2.57), handle=(2.46, 1.035, "flap"), sill=.05, framelk=GLOSS((.90, .89, .85)))], hood=dict(d=(.13, 1.36), hw=[(.1, .76), (1.4, .78)], rad=.03),
        cab=dict(lea=(.16, .19, .27), hip=(.06, .88), rear=-.80, floor=.55, dash=.66, dashy=1.19, back=-1.95, w=.80, sw=.25, sback=.56, seat="plain", gauges="two", dstyle="pad", dface=metal((.35, .35, .36), .35), wheel=(.38, 1.17, .36), miry=1.73, mirz=.34, hx=.38, tunnel=.14), steer=dict(style="modern", r=.205, mark="G"),
        engine=dict(kind="v8", d=.96, y=.60, cov=GLOSS((.95, .42, .06))), radiator=(.34, .60, .97, .38), exhaust=dict(x=.58, y=.42, r=.032, tips=1), beam=True, wheel=dict(style="steel", tread="mud", steel=GLOSS((.90, .89, .85)), rimlk=GLOSS((.90, .89, .85)), cap=.085, vents=8, letters=(["MUD GRIP"], (.86, .85, .80), .034)), brake=("disc", IRON, IRON), wl=.44, build=build, after=after)


def riverboat():
    """1962 amphibian: a boat's bow, tail fins, a waterline, twin screws, running lamps, an anchor and a bilge pump."""
    L = 4.36
    def build(c):
        h, f = c.half, c.fine; lamps(c, [(.56, .70, .078)], bz=.012); bumper(c.lone, c.tub, .57, .030, .045, .025, fine=f); bumper(c.lone, c.tub, .60, .030, .035, .025, front=False, fine=f); lamps(c, [(.60, .74, .038)], False, TAIL, deep=.03, bz=.010); lamps(c, [(.60, .66, .026)], lk=IND, front=False, deep=.02)
        c.side_line([(.38, .70), (2.4, .715), (4.15, .755)], .016, .014, CHR); c.side_line([(.42, .475), (4.10, .52)], .007, .004, WHT)
        for i in range(7): x = .0; box(c.lone, c.tprobe.back(0, .70 + .017 * i)[0], (.22, .003, .008), BLK, None, .001) if f and c.tprobe.back(0, .70 + .017 * i)[0] is not None else None  # engine louvres
    def after(c):
        p = c.lone; f = c.fine; w = float(c.W(c.z(2.9))) - .12; boot(p, w * .92, .90, float(c.z(3.36)), float(c.z(2.98)), .11, tone((.88, .87, .82)))
        for s in (-1, 1):  # the screws
            o = np.array([s * .24, .335, -c.L2 + .20]); cyl(p, o + (0, .02, .55), o, .016, BRASS, 14); lathe(p, [(0, -.10), (.018, -.07), (.028, -.02), (.028, .03), (0, .035)], o, Zf, BRASS, 24)
            for k in range(3):
                a = 2 * np.pi * k / 3 + (.5 if s > 0 else 0); q = Part(); r = np.linspace(.024, .118, 9); wd = .052 * np.sin(np.pi * np.clip((r - .005) / .125, 0, 1)) ** .6; tw = np.radians(52 - 30 * (r - .024) / .094) * s; R = [np.array([(r_ * 1., ww * np.cos(u) * np.cos(t_) - .003 * np.sin(u) * np.sin(t_), ww * np.cos(u) * np.sin(t_) + .003 * np.sin(u) * np.cos(t_)) for u in np.linspace(0, 2 * np.pi, 15)[:-1]]) for r_, ww, t_ in zip(r, wd, tw)]; loft(q, R, BRASS, cap0=True, cap1=True, crease=40); p.ext(q.moved(rot(Zf, np.degrees(a)), o - (0, 0, .01)))
            torus(p, o - (0, 0, .01), Zf, .135, .008, BRASS, 40, 8); [cyl(p, o + (0, 0, -.01) + np.array([np.cos(k), np.sin(k), 0]) * .135, np.array([o[0] + np.cos(k) * .16, .52, o[2] + .12]) if False else o + (0, .16, .06) if k > 1 and k < 2 else o + np.array([np.cos(k) * .135, np.sin(k) * .135, .14]), .006, BRASS, 8) for k in (.5, 1.57, 2.64)]
        P, n = c.tprobe.down(0, float(c.z(.34))); q = P + (0, .028, 0); loft(p, [np.array([q + (w_ * np.cos(a), -.03 + hh * max(0, np.sin(a)), dz) for a in np.linspace(0, np.pi, 17)]) for dz, w_, hh in ((-.09, .002, .01), (-.05, .035, .05), (.0, .045, .06), (.06, .038, .055), (.10, .004, .02))], CHR, closed=False); [ball(p, q + (s * .034, .012, .055), .016, GLOSS(k), 14, 10) for s, k in ((1, (.75, .03, .03)), (-1, (.02, .55, .15)))]  # port red, starboard green
        P, n = c.tprobe.down(.0, float(c.z(4.10))); cyl(p, P, P + (0, .75, -.06), .008, CHR, 12); lathe(p, [(0, 0), (.022, 0), (.026, .05), (.018, .062), (0, .064)], P + (0, .75, -.06), Yu, look(EMIT, (1., .97, .85)), 20); flag(p, c.tprobe.down(.30, float(c.z(4.12)))[0], 1, (.10, .18, .45))
        # anchor on the bow, cleats, coiled line
        P, n = c.tprobe.down(-.26, float(c.z(.80))); B = frame(n, Zf); T = lambda a, b, h_=.018: P + B[:, 0] * a + B[:, 1] * b + n * h_; tube(p, [T(0, -.14), T(0, .13)], .011, IRON, 12); tube(p, [T(-.07, .09), T(.07, .09)], .008, IRON, 10); tube(p, catmull([T(-.11, -.05), T(-.07, -.125), T(0, -.15), T(.07, -.125), T(.11, -.05)], 7), .010, IRON, 12); torus(p, T(0, .15), n, .020, .005, IRON, 24, 8); [prism(p, fillet([(-.022, 0), (.022, 0), (0, .05)], .003, 2), T(s * .11, -.06), B[:, 0], B[:, 1], .006, IRON, .001) for s in (-1, 1)]
        for s in (-1, 1):
            for d in (.72, 3.95): P, n = c.tprobe.down(s * .50, float(c.z(d))); tube(p, catmull([P + n * .020 + (0, 0, .055), P + n * .026 + (0, 0, .02), P + n * .026 - (0, 0, .02), P + n * .020 - (0, 0, .055)], 5), .007, CHR, 10); [cyl(p, P, P + n * .024 + (0, 0, z_), .008, CHR, 10) for z_ in (-.018, .018)]
        script(p, c.tprobe, c.tprobe.back, (0, .86), "RIVERBOAT", .055, CHR); c.sign(None, "Kessick", .060, 1.42, .82, CHR, .003); c.sign(None, "KW 1962 R", .055, 2.0, .39, WHT); P, n = c.tprobe.back(0, .50); plate(p, P + n * .012, n, num="K 1962")
        o = np.array([-.30, .55, .52]); torus(p, (0, .66, float(c.z(3.05))), unit((0, .5, 1)), .20, .045, GLOSS((.90, .36, .10)), 48, 14) if False else None
    hull = lambda P, c: np.interp(c.L2 - P[:, 2], [0, 4.36], [.475, .52]) - P[:, 1]
    return dict(slug="riverboat", name="Riverboat", maker="Kessick Motor Works", year=1962, L=L, W=1.57, H=1.50, wb=2.13, foh=1.06, R=.318, rim=.170, tw=.165, trf=1.24, trr=1.26, clr=.25, railf=.95, railr=.40, tint=[(hull, GLOSS((.86, .85, .80)))],
        body=dict(ends=(.04, 4.32), plan=[(.04, .74), (.5, .90), (1.1, .985), (2.4, 1), (3.4, .97), (4.32, .82)], rakef=[(0, .78), (.25, .42), (.5, .12), (.75, .01), (1, .0)], raker=[(0, .42), (.3, .12), (.6, 0), (1, .02)], yb=[(.04, .44), (.5, .35), (1.1, .285), (3.2, .285), (3.8, .33), (4.32, .42)], ys=[(.04, .885), (.8, .865), (1.6, .855), (2.6, .860), (3.4, .905), (4.32, .985)], yc=[(.04, .90), (.7, .915), (1.4, .905), (2.9, .90), (4.32, .875)], tuck=[(0, .78), (.25, .93), (.55, 1), (.8, .99), (1, .95)], pt=3.4, soft=.030, corner=(.50, .26), sq=(2.2, 3.4)),
        arch=dict(r=.375, h=.355), gh=dict(open=True, front=(1.40, 1.72), rear=(3.02, 3.02), hw=(.625, .555), roof=[(1.4, 1.36), (3.0, 1.36)], crown=.012, corner=(.20, .14), sq=(3.4, 5.), ws=1.0, frame=.012, inset=.035),
        doors=[dict(name="door", y=(.3, .87, 1.3), f=(1.56, 1.56, 1.7), r=(2.46, 2.46, 2.46), handle=(2.32, .79, "tee"), sill=.17, framed=False)], hood=dict(d=(.16, 1.26), hw=[(.1, .46), (1.3, .54)], hang="rear", rad=.10), trunk=dict(d=3.44, hw=.52, y=.70, rad=.07),
        cab=dict(lea=(.86, .84, .78), two=(.16, .40, .52), hip=(-.05, .58), rear=-.62, floor=.35, dash=.52, dashy=.875, back=-.80, w=.60, sw=.215, sback=.46, seat="pleat", gauges="one", dstyle="flat", dface=PNT, wheel=(.31, .885, .20), miry=1.24, mirz=.36, hx=.31, tunnel=.08, carpet=(.30, .22, .13), radio=False), steer=dict(style="horn", r=.185, rim=GLOSS((.88, .86, .80)), mark="K"),
        engine=dict(kind="i4", d=3.70, y=.50, cov=GLOSS((.16, .40, .52)), rear=True), exhaust=dict(x=.50, y=.62, r=.020, tips=1, z=-2.22), fwd=True, susp="coil", wheel=dict(style="steel", tread="rib", steel=GLOSS((.72, .08, .07)), rimlk=GLOSS((.72, .08, .07)), cap=.10, vents=0, wall=WW(.10, .50)), wipe=((.40, 172), (-.02, 172)), wl=.30, build=build, after=after)


# --- the cars with separate wings ---

def bonnet(c, d0, d1, y0, y1, w0, w1, h0, h1, lk=PNT, louvres=26, crown=2.6):
    """A long centre-hinged bonnet between the radiator shell and the scuttle. y: the frame line; h: the top."""
    f = c.fine; n = 20 if f else 5; m = 33 if f else 11; p = Part("hood"); R = []
    for t in np.linspace(0, 1, n):
        a = np.linspace(0, np.pi / 2, m); w, yb, h = w0 + (w1 - w0) * t, y0 + (y1 - y0) * t, h0 + (h1 - h0) * t; x = w * np.cos(a) ** (2 / crown); y = yb + (h - yb) * np.sin(a) ** (2 / crown); R.append(np.c_[x, y, np.full(m, float(c.z(d0 + (d1 - d0) * t)))])
    s = Surf.grid(np.array(R)); s = s if s.N[len(s.N) // 2, 1] + s.N[len(s.N) // 2, 0] > 0 else Surf(s.P, -s.N, s.T[:, ::-1]); s = Skin(s.P, s.N, s.T, np.zeros((len(s.P), 2))); s.put(p, lk); s.back(p, BLK, -.004); s.hem(p, lk, .015, where=lambda P: P[:, 0] > 1e-3); pr = Probe(s)
    P0 = np.array([r[-1] for r in R]); tube(p, P0 + (0, .003, 0), .0045, NICK, 8)
    if f:
        q = pr.line(pr.side, [(z, (y0 + h0) / 2 + .30 * (h0 - y0)) for z in np.linspace(float(c.z(d0)) - .02, float(c.z(d1)) + .02, 24)], .001)[0]; tube(p, q, .0035, NICK, 6)
        for z in np.linspace(float(c.z(d0 + .20)), float(c.z(d1 - .12)), louvres):
            ys = np.linspace(y0 + .10, y0 + .10 + .42 * (h0 - y0), 7); q, m_ = pr.line(pr.side, [(z, y) for y in ys]); 
            if len(q) == 7: loft(p, [np.array([k + (0, 0, .012), k + j * .009 + (0, 0, -.004), k + j * .010 + (0, 0, -.007), k + (0, 0, -.004)]) for k, j in zip(q, m_)], lk, closed=False, crease=50, flip=True); loft(p, [np.array([k + (0, 0, .012), k + j * .009 + (0, 0, -.004), k + j * .010 + (0, 0, -.007), k + (0, 0, -.004)]) for k, j in zip(q, m_)], lk, closed=False, crease=50)
        for d in (d0 + .16, d1 - .16): z = float(c.z(d)); q, m_ = pr.side(z, y0 + .06); tube(p, catmull([q, q + m_ * .022 + (0, .015, 0), q + m_ * .024 + (0, .05, 0), q + m_ * .004 + (0, .06, 0)], 5), .006, NICK, 10)
    c.parts["hood"] = p; c.hinge["hood"] = dict(pivot=[0, float(max(h0, h1)), 0], axis=[0, 0, 1], openDegrees=60); return pr


def rad_shell(c, d, w, y0, y1, lk=NICK, core=metal((.20, .19, .17), .55), crown=3.2, peak=.03, mark="P", slats=True):
    """The radiator: a plated shell round a honeycomb or shutters, cap and mascot."""
    p = c.lone; z = float(c.z(d)); a = np.linspace(-np.pi / 2 - .0, np.pi * 1.5, 121)[:-1]; pts = np.c_[w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** (2 / crown), (y0 + y1) / 2 + (y1 - y0) / 2 * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** (2 / crown)]; pts[:, 1] += peak * np.clip(1 - np.abs(pts[:, 0]) / (w * .8), 0, 1) ** 1.3 * (pts[:, 1] > (y0 + y1) / 2)
    P = np.c_[pts, np.full(len(pts), z)]; n = unit(P - np.array([0, (y0 + y1) / 2, z])); k = .055; prof = [(0, -.07), (.004, -.02), (.002, .035), (-.012, .050), (-k * .8, .052), (-k, .040), (-k, .0)]; R = P[:, None] + np.array([u for u, _ in prof])[None, :, None] * n[:, None] + np.array([v for _, v in prof])[None, :, None] * Zf; q = Part(); loft(q, np.r_[R, R[:1]], lk, closed=False, crease=40); ch = q.ch[0]
    f = face_normals(ch[0], ch[5]); g = ch[0][ch[5]].mean(1); out = np.einsum("ij,ij->i", f, (g - (0, (y0 + y1) / 2, z - .1))); q.ch[0] = ch if out.sum() > 0 else (ch[0], -ch[1], *ch[2:5], ch[5][:, ::-1]); p.ext(q)
    inn = inset(pts, k); prism(p, inn, (0, 0, z - .03), Xl, Yu, .02, core, 0); inside = lambda x, y: -sd_poly(np.array([[x, y]]), inn)[0] > .004
    if c.fine and slats:
        for x in np.arange(-w + k + .012, w - k, .017): ys = [y for y in np.linspace(y0, y1 + peak, 60) if inside(x, y)]; box(p, (x, (ys[0] + ys[-1]) / 2, z + .012), (.0052, (ys[-1] - ys[0]) / 2, .010), lk, rot(Yu, 25), .001) if len(ys) > 3 else None
    elif c.fine:
        for x in np.arange(-w + k, w - k, .0115): ys = [y for y in np.linspace(y0, y1 + peak, 60) if inside(x, y)]; box(p, (x, (ys[0] + ys[-1]) / 2, z - .004), (.0009, (ys[-1] - ys[0]) / 2, .008), metal((.55, .47, .30), .4)) if len(ys) > 3 else None
        for y in np.arange(y0 + .02, y1, .0115): xs = [x for x in np.linspace(-w, w, 60) if inside(x, y)]; box(p, (0, y, z - .004), ((xs[-1] - xs[0]) / 2, .0009, .008), metal((.55, .47, .30), .4)) if len(xs) > 3 else None
    t = np.array([0, y1 + peak, z - .01]); cyl(p, t - (0, .01, 0), t + (0, .035, 0), .030, lk, 32, bevel=.004); lathe(p, [(.034, .035), (.034, .050), (.026, .056), (0, .058)], t, Yu, lk, 32); c.mascot = t + (0, .058, 0); prism(p, fillet([(0, -.035), (.03, -.01), (.025, .025), (-.025, .025), (-.03, -.01)], .006, 3), (0, y1 - .030, z + .052), Xl, Yu, .004, GLOSS((.55, .06, .06)), .001); text(p, mark, .034, (0, y1 - .032, z + .0564), Xl, Yu, lk, .0006)


def drum_lamp(p, c, r, d=Zf, lk=NICK, deep=.16, fine=True, k=HEAD):
    """A free-standing headlamp: a deep bowl, a rim and a clear lens."""
    lathe(p, [(0, -deep), (r * .30, -deep * .98), (r * .70, -deep * .72), (r * .95, -deep * .30), (r, -.012), (r + .008, -.008), (r + .010, .006), (r + .002, .014)], c, d, lk, 56 if fine else 16); round_lamp(p, np.asarray(c) + unit(d) * .004, r * .97, d, k, lk, fine=fine, deep=deep * .6, bz=.008, dome=.22)


def spare(c, x, y, z, W, lk=None):
    q = Part(); q.ext(W); return q.moved(None if x > 0 else rot(Yu, 180), (x, y, z))


def runningboard(c, d0, d1, y, xi, xo):
    z0, z1 = float(c.z(d0)), float(c.z(d1)); box(c.half, ((xi + xo) / 2, y, (z0 + z1) / 2), ((xo - xi) / 2, .016, (z0 - z1) / 2), BLK, None, .006); [box(c.half, (x, y + .0175, (z0 + z1) / 2), (.006, .0022, (z0 - z1) / 2 - .02), RUB, None, .001) for x in np.arange(xi + .03, xo - .02, .022)] if c.fine else None; tube(c.half, [(xo, y, z0), (xo, y, z1)], .014, NICK, 12); G = np.array([[(xi - .02 * k, y + .15 * k, z) for z in np.linspace(z0, z1, 8)] for k in np.linspace(0, 1, 4)]); s = Surf.grid(G); s.put(c.half, PNT); s.back(c.half, PNT)


def parlor():
    """1926 open tourer by a railroad builder: nickel radiator, artillery wheels, sidemount spares, a sleeping car's panelling and a clock that still runs."""
    L = 5.10; F = .86
    def build(c):
        h, f = c.half, c.fine; S = c.S; R = S["R"]; zf, zr = c.L2 - S["zf"], c.L2 - S["zr"]
        rad_shell(c, .80, .285, .50, 1.13, NICK, mark="P", slats=False, crown=4., peak=.012); bonnet(c, .94, 1.78, .62, .64, .275, .40, 1.115, 1.165, PNT, 24, 3.0)
        fender(h, [(c.z(.10), .62), (c.z(.22), .80), (c.z(.50), .945), (c.z(zf), .965), (c.z(1.32), .86), (c.z(1.62), .60), (c.z(1.92), .42)], [.50, .47, .45, .44, .46, .58, .58], .855, .035, [.03, .05, .06, .06, .06, .03, .015], BLKG, f, BLKG)
        fender(h, [(c.z(zr - .78), .42), (c.z(zr - .55), .62), (c.z(zr - .30), .88), (c.z(zr), .975), (c.z(zr + .32), .88), (c.z(zr + .54), .62)], [.62, .60, .59, .58, .58, .58], .875, .035, [.015, .04, .06, .06, .06, .04], BLKG, f, BLKG)
        runningboard(c, 1.90, zr - .76, .41, .58, .86); [drum_lamp(h, (.385, .93, float(c.z(.62))), .118, Zf, NICK, .19, f)]; drum_lamp(h, (.44, 1.18, float(c.z(1.98))), .050, Zf, NICK, .09, f); tube(c.lone, [(-.42, .80, float(c.z(.66))), (.42, .80, float(c.z(.66)))], .014, NICK, 14); [cyl(h, (.385, .80, float(c.z(.66))), (.385, .86, float(c.z(.66))), .013, NICK, 14)]
        for y in (.50, .585): z = float(c.z(.05)) if False else c.L2 - .02; x = np.linspace(-.84, .84, 25); loft(c.lone, [np.array([(a, y + b, z - .05 * (abs(a) / .84) ** 3 + e) for b, e in ((-.024, 0), (.024, 0), (.024, .008), (-.024, .008))]) for a in x], NICK, cap0=True, cap1=True, crease=30)
        [tube(h, [(.36, .545, c.L2 - .02), (.38, .56, float(c.z(.45)))], .016, BLK, 10)]; z = -c.L2 + .03; [loft(h, [np.array([(a, y + b, z + .03 * ((a - .6) / .3) ** 2 - e) for b, e in ((-.022, 0), (.022, 0), (.022, .008), (-.022, .008))]) for a in np.linspace(.34, .86, 9)], NICK, cap0=True, cap1=True, crease=30, flip=True) for y in (.52, .60)]
        P = np.array([.66, .80, -c.L2 + .30]); drum_lamp(h, P, .050, -Zf, NICK, .08, f, TAIL); tube(h, [P + (0, -.03, .05), P + (-.02, -.14, .09)], .010, NICK, 10)
        # a coachline and beading along the body
        c.side_line([(1.88, 1.045), (4.50, 1.045)], .008, .006, GOLD); c.side_line([(1.88, 1.005), (4.52, 1.005)], .0025, .0015, CREAM)
    def after(c):
        p = c.lone; f = c.fine; S = c.S; t = c.mascot; tube(p, catmull([t, t + (0, .03, .01), t + (0, .06, .03)], 5), [.012] * 5 + [.008] * 6, NICK, 12); [prism(p, fillet([(0, 0), (-.05, .05), (-.11, .07), (-.06, .0)], .004, 3), t + (s * .006, .045, .01), Zf, unit((s * .7, .7, 0)), .003, NICK, .001) for s in (-1, 1)]
        W = wheel("wood", S["R"], S["rim"], S["tw"], f, rimlk=NICK, wall=WW(.10, .80)); [p.ext(W.moved(None if s > 0 else rot(Yu, 180), (s * .72, .92, float(c.z(1.52))))) for s in (-1, 1)]; [tube(p, [(s * .72, .92 + S["R"] + .006, float(c.z(1.52))), (s * .72, .92 + S["R"] + .010, float(c.z(1.52)))], .001, BLK, 4) if False else None for s in (-1, 1)]
        # upright split screen with its posts, the folded hood on its irons, a trunk on the rack
        z = float(c.z(2.02)); y0, y1 = 1.17, 1.66; [tube(p, [(s * .62, 1.05, z + .03), (s * .60, y1, z - .05)], .013, NICK, 14) for s in (-1, 1)]; [tube(p, [(-.61, y, z + .02 - .07 * (y - y0) / .5), (.61, y, z + .02 - .07 * (y - y0) / .5)], .009, NICK, 12) for y in (y0, 1.43, y1)]; prism(c.glass, [(0, y0), (.605, y0), (.60, y1), (0, y1)], (0, 0, z - .015), Xl, Yu, .005, GLS)
        boot(p, .70, 1.12, float(c.z(4.86)), float(c.z(4.42)), .24, CANVAS); [tube(p, catmull([(s * .70, 1.10, float(c.z(4.20))), (s * .74, 1.22, float(c.z(4.45))), (s * .72, 1.26, float(c.z(4.75)))], 6), .010, OAK, 10) for s in (-1, 1)]; [tube(p, [(s * .30, 1.10, float(c.z(4.40))), (s * .30, 1.385, float(c.z(4.64)))], .002, BRASS, 5) for s in (-1, 1)]
        o = np.array([0, .82, -c.L2 + .28 - .10]); box(p, o, (.42, .19, .17), tone((.13, .07, .045)), None, .012); [box(p, o + (x, 0, -.002), (.020, .194, .174), OAK, None, .003) for x in (-.30, 0, .30)]; [box(p, o + (x, .06, -.172), (.026, .034, .006), BRASS, None, .003) for x in (-.18, .18)]; [box(p, o + (s * .41, k * .18, -.16), (.018, .018, .018), BRASS, None, .004) for s in (-1, 1) for k in (-1, 1)]; [tube(p, [(x, .615, -c.L2 + .45), (x, .615, -c.L2 + .03)], .010, NICK, 8) for x in np.linspace(-.36, .36, 6)]
        # the sleeping-car panelling, the lamp and the clock
        for s in (-1, 1):
            for i in range(3): x = s * (.665); z_ = float(c.z(3.98 + .28 * i)); prism(p, fillet([(-.13, -.09), (.13, -.09), (.13, .09), (-.13, .09)], .02, 4), (x, .975, z_), -Zf if s > 0 else Zf, Yu, .010, WOOD, .004); prism(p, fillet([(-.09, -.055), (.09, -.055), (.09, .055), (-.09, .055)], .02, 4), (x - s * .010, .975, z_), -Zf if s > 0 else Zf, Yu, .004, WOOD2, .002)
            q = np.array([s * .62, 1.04, float(c.z(4.0))]); lathe(p, [(.012, 0), (.012, .04), (.030, .05), (.036, .09), (.028, .10)], q, Yu, BRASS, 24); ball(p, q + (0, .075, 0), .022, look(EMIT, (1., .82, .50)), 16, 10)
        gauge(p, (0, 1.095, S["cab"]["dash"] - .075), (0, .15, -1), .045, [12, 3, 6, 9, 12], (90, -270), .23, (.93, .90, .82), (.06, .05, .05), NICK, f); box(p, (0, 1.06, float(c.z(3.52))), (.60, .012, .016), WOOD, None, .004)
        script(p, c.tprobe, c.tprobe.back, (0, 1.0), "Pullmine Car Co.", .050, GOLD, deep=.0012); plate(p, (-.55, .62, -c.L2 + .02), -Zf, num="P 1926", w=.14, h=.06, bg=(.12, .16, .32), fg=(.86, .84, .75)); lathe(p, [(.05, 0), (.05, .02), (.10, .16), (.105, .17), (.098, .165), (.03, .04)], (.70, .98, float(c.z(1.0))), unit((0, .1, 1)), NICK, 36) if False else None
    BLKG = GLOSS((.03, .03, .033))
    return dict(slug="pullmine-parlor", name="Pullmine Parlor", maker="Pullmine Car Co.", year=1926, L=L, W=1.78, H=1.70, wb=3.43, foh=.82, R=.415, rim=.285, tw=.135, trf=1.43, trr=1.45, clr=.24, frx=.36, fry=.56, beam=True, wipers=False,
        body=dict(ends=(1.80, 4.78), plan=[(1.80, .50), (2.02, .74), (2.5, .80), (4.0, .82), (4.78, .74)], rakef=[(0, 0), (1, 0)], raker=[(0, .10), (.3, .03), (.6, 0), (1, .02)], yb=[(1.8, .52), (4.78, .55)], ys=[(1.80, 1.13), (2.05, 1.10), (2.6, 1.08), (3.4, 1.10), (4.78, 1.14)], yc=[(1.80, 1.165), (2.05, 1.165), (4.78, 1.15)], tuck=[(0, .94), (.3, .985), (.6, 1), (1, .985)], pt=2.4, soft=.022, corner=(.05, .40), sq=(8., 3.2)),
        af=dict(cut=False), ar=dict(r=.45, h=.45), gh=dict(open=True, front=(2.12, 2.13), rear=(4.52, 4.52), hw=(.665, .665), roof=[(2., 1.14), (4.6, 1.14)], belt=[(2.0, 1.09), (4.6, 1.09)], crown=.0, corner=(.10, .26), sq=(4., 3.), soft=0, ws=.02, frame=.001, inset=.0, coam=.020, coamlk=tone((.30, .13, .07)), tw=0),
        doors=[dict(name="door_front", y=(.5, 1.0, 1.2), f=(2.20, 2.20, 2.20), r=(2.82, 2.82, 2.82), handle=(2.72, 1.02, "tee", NICK), sill=.05, framed=False, rad=.05), dict(name="door_rear", y=(.5, 1.0, 1.2), f=(3.12, 3.12, 3.12), r=(3.78, 3.78, 3.78), handle=(3.24, 1.02, "tee", NICK), sill=.05, framed=False, rad=.05, hang="rear")],
        cab=dict(lea=(.27, .12, .07), hip=(-.17, .84), rear=-1.72, floor=.56, dash=.42, dashy=1.135, back=-2.05, w=.65, bench=True, sback=.42, seat="tuck", gauges="center", dstyle="flat", dface=WOOD, dtop=(.27, .12, .07), wheel=(.35, 1.09, .10), collk=NICK, shift="floor", hx=.35, radio=False, tunnel=.0, carpet=(.24, .07, .06), knob=BLK), steer=dict(style="wood3", r=.215, tilt=38, mark="P"),
        engine=dict(kind="i6", d=1.34, y=.80, cov=metal((.62, .61, .58), .35), under=1.06), radiator=(.20, .56, .98, .99), exhaust=dict(x=.40, y=.40, r=.022, tips=1), wheel=dict(style="wood", tread="bar", rimlk=NICK, wall=WW(.10, .80)), brake=("drum", BLK, RED), build=build, after=after)


def runner():
    """1931 bootlegger's sedan: upright and square, wire wheels, a false floor of whiskey crates and a line of .45 holes nobody filled."""
    L = 5.05
    def build(c):
        h, f = c.half, c.fine; S = c.S; zf, zr = c.L2 - S["zf"], c.L2 - S["zr"]; BG = GLOSS((.028, .028, .032))
        rad_shell(c, .72, .30, .48, 1.13, CHR, mark="P", slats=True, crown=3.4, peak=.030); bonnet(c, .86, 1.76, .62, .64, .29, .47, 1.125, 1.175, PNT, 30, 2.7)
        fender(h, [(c.z(.06), .50), (c.z(.14), .70), (c.z(.40), .895), (c.z(zf), .935), (c.z(1.22), .87), (c.z(1.62), .60), (c.z(1.96), .40)], [.50, .46, .44, .43, .45, .60, .60], .905, .060, [.04, .07, .08, .08, .07, .03, .015], BG, f, BG, .55)
        fender(h, [(c.z(zr - .74), .40), (c.z(zr - .54), .60), (c.z(zr - .28), .85), (c.z(zr), .935), (c.z(zr + .32), .85), (c.z(zr + .56), .58), (c.z(zr + .62), .46)], [.64, .63, .62, .62, .62, .60, .60], .915, .055, [.015, .04, .07, .08, .08, .06, .04], BG, f, BG, .55)
        runningboard(c, 1.94, zr - .72, .39, .60, .90); drum_lamp(h, (.44, .93, float(c.z(.50))), .125, Zf, CHR, .20, f); tube(c.lone, catmull([(-.62, .86, float(c.z(.62))), (-.44, .80, float(c.z(.54))), (0, .765, float(c.z(.52))), (.44, .80, float(c.z(.54))), (.62, .86, float(c.z(.62)))], 8), .015, CHR, 14); drum_lamp(h, (.70, 1.02, float(c.z(.80))), .040, Zf, CHR, .08, f)
        for y in (.44, .52): x = np.linspace(-.89, .89, 33); loft(c.lone, [np.array([(a, y - .03 * np.exp(-(a / .2) ** 2) + b, c.L2 - .02 - .07 * (abs(a) / .89) ** 3 + e) for b, e in ((-.024, 0), (-.012, .010), (.012, .010), (.024, 0))]) for a in x], CHR, cap0=True, cap1=True, crease=30)
        [loft(c.lone, [np.array([(a, y + b, -c.L2 + .02 + .05 * (abs(a) / .89) ** 3 - e) for b, e in ((-.024, 0), (-.012, .010), (.012, .010), (.024, 0))]) for a in np.linspace(-.89, .89, 33)], CHR, cap0=True, cap1=True, crease=30, flip=True) for y in (.46, .54)]; P = np.array([.72, .74, -c.L2 + .24]); drum_lamp(h, P, .050, -Zf, CHR, .08, f, TAIL)
        c.side_line([(1.84, 1.13), (4.40, 1.13)], .014, .010, PNT); c.side_line([(1.84, 1.095), (4.40, 1.095)], .0022, .0015, tone((.75, .62, .30)))
    def after(c):
        p = c.lone; f = c.fine; S = c.S; t = c.mascot; tube(p, catmull([t, t + (0, .04, .0), t + (0, .07, .03), t + (0, .09, .06)], 5), [.013] * 5 + [.010] * 5 + [.006] * 6, CHR, 12)
        W = wheel("wire", S["R"], S["rim"], S["tw"], f, spokes=60, hub=.06, face=S["wheel"]["face"], rimlk=CHR); [p.ext(W.moved(None if s > 0 else rot(Yu, 180), (s * .745, .90, float(c.z(1.46))))) for s in (-1, 1)]
        # visor, wipers' motor, trunk with straps
        vz = np.linspace(-1, 1, 31); s = Surf.grid(np.array([np.c_[vz * .60, np.full(31, 1.735 - k * .055), np.full(31, float(c.z(2.16)) + k * .15) - .02 * vz ** 4] for k in (0, .5, 1)])); s = s if s.N[15, 1] > 0 else Surf(s.P, -s.N, s.T[:, ::-1]); s.put(p, BLK); s.back(p, BLK, -.004)
        o = np.array([0, .84, -c.L2 + .27]); box(p, o, (.46, .24, .17), GLOSS((.028, .028, .032)), None, .020); [box(p, o + (x, 0, -.002), (.017, .244, .174), tone((.30, .16, .08)), None, .003) for x in (-.24, .24)]; [box(p, o + (x, .05, -.176), (.022, .026, .004), BRASS, None, .002) for x in (-.24, .24)]; [tube(p, [(x, .585, -c.L2 + .48), (x, .585, -c.L2 + .08)], .010, CHR, 8) for x in np.linspace(-.40, .40, 6)]
        # the false floor's edge: crates with straw and bottle necks, seen through the raised hatch
        zf_, zb = -.62, -1.10
        for i in range(4):
            for j in range(2):
                b = np.array([-.42 + .28 * i, .640, zf_ - .13 - .25 * j]); [box(p, b + k, hh, OAK, None, .002) for k, hh in (((-.125, 0, 0), (.006, .06, .11)), ((.125, 0, 0), (.006, .06, .11)), ((0, 0, -.105), (.125, .06, .006)), ((0, 0, .105), (.125, .06, .006)))]
                [lathe(p, [(.028, 0), (.028, .055), (.012, .075), (.011, .098), (.013, .100), (.013, .108), (0, .110)], b + (-.075 + .05 * m_, -.05, -.06 + .06 * n_), Yu, GLOSS((.20, .11, .03)) if (m_ + n_) % 3 else GLOSS((.05, .16, .07)), 14) for m_ in range(4) for n_ in range(3)] if f else None
        # .45 holes: a rake across the doors and back quarter
        import random; r = random.Random(31)
        for i in range(11):
            d_ = 2.55 + .165 * i; y = .98 - .012 * i + r.uniform(-.03, .03); own = "door_front" if 2.24 < d_ < 2.86 else "door_rear" if 2.92 < d_ < 3.56 else None; q = c.parts[own] if own else c.half
            P, n = c.tprobe.side(float(c.z(d_)), y)
            if P is None or min(abs(d_ - e) for e in (2.88, 2.22, 3.58)) < .03: continue
            t_ = Part(); lathe(t_, [(.0145, .0002), (.0100, .0010), (.0072, -.0010), (.0060, -.012), (0, -.012)], P, n, metal((.50, .49, .47), .35), 20, col=[(.36, .35, .33), (.62, .61, .58), (.40, .39, .37), (.02, .02, .02), (.01, .01, .01)]); (c.__dict__.setdefault('holes', []).append((own, t_)) if own else p.ext(t_))  # the driver's side only: it happened once; a hole in a door goes with the door
        script(p, c.tprobe, c.tprobe.back, (0, 1.0), "Packwood", .050, CHR); plate(p, (-.58, .60, -c.L2 + .10), -Zf, num="B 1931", w=.14, h=.06, bg=(.10, .10, .12), fg=(.88, .78, .40))
        o = np.array([-.30, .90, -.05]); box(p, o, (.020, .035, .16), IRON, None, .006); cyl(p, o + (0, .012, .16), o + (0, .012, .34), .010, IRON, 14); [torus(p, o + (0, .012, .18 + .018 * k), Zf, .0125, .002, IRON, 16, 6) for k in range(7)]; lathe(p, [(.0, -.022), (.058, -.022), (.058, .022), (0, .022)][::1], o + (0, -.075, .08), Xl if False else Zf, IRON, 32); box(p, o + (0, -.04, -.20), (.014, .045, .11), WOOD, rot(Xl, 14), .010)  # the souvenir on the passenger seat
    return dict(slug="blew-island-runner", name="Blew Island Runner", maker="Packwood", year=1931, L=L, W=1.86, H=1.80, wb=3.41, foh=.78, R=.385, rim=.245, tw=.160, trf=1.47, trr=1.50, clr=.23, frx=.38, fry=.53, beam=True,
        body=dict(ends=(1.78, 4.62), plan=[(1.78, .55), (2.02, .74), (2.6, .81), (3.8, .82), (4.62, .73)], rakef=[(0, 0), (1, 0)], raker=[(0, .16), (.3, .05), (.6, .01), (1, 0)], yb=[(1.78, .50), (4.62, .53)], ys=[(1.78, 1.13), (2.05, 1.13), (3.4, 1.13), (4.62, 1.13)], yc=[(1.78, 1.175), (2.1, 1.18), (4.62, 1.15)], tuck=[(0, .94), (.3, .985), (.6, 1), (1, .99)], pt=2.4, soft=.018, corner=(.05, .34), sq=(8., 3.4)),
        af=dict(cut=False), ar=dict(r=.42, h=.42), gh=dict(front=(2.08, 2.20), rear=(4.60, 4.48), hw=(.735, .665), plan=[(2.0, .97), (2.6, 1), (3.8, 1), (4.6, .95)], belt=[(2.0, 1.125), (4.7, 1.125)], roof=[(2.0, 1.775), (3.0, 1.80), (4.6, 1.765)], crown=.055, corner=(.12, .34), sq=(5., 3.2), soft=.045, bulge=.004, ws=(.90, .90, .10, .90), win=[dict(to="door_front", f=(2.32, 2.34), r=(2.80, 2.80), rad=.03, v0=.09, v1=.86), dict(to="door_rear", f=(2.96, 2.96), r=(3.50, 3.50), rad=.03, v0=.09, v1=.86), dict(f=(3.66, 3.66), r=(4.06, 4.06), rad=.05, v0=.10, v1=.85)], back=(2.55, 2.55, .28, .74), pillar=.05, trim=PNT, tw=.006, beltr=.010, beltlk=PNT, liner=(.42, .36, .28)),
        doors=[dict(name="door_front", y=(.5, 1.13, 1.8), f=(2.22, 2.22, 2.27), r=(2.88, 2.88, 2.88), handle=(2.32, 1.045, "tee"), sill=.04, rad=.03, hang="rear", open=56), dict(name="door_rear", y=(.5, 1.13, 1.8), f=(2.88, 2.88, 2.88), r=(3.58, 3.58, 3.58), handle=(3.48, 1.045, "tee"), sill=.04, rad=.03)],
        cab=dict(lea=(.22, .20, .17), hip=(-.10, .86), rear=-1.20, floor=.56, dash=.40, dashy=1.145, back=-1.95, w=.68, bench=True, sback=.50, seat="pleat", gauges="center", dstyle="flat", dface=GLOSS((.10, .13, .22)), dtop=(.10, .13, .22), wheel=(.35, 1.12, .10), miry=1.66, mirz=.24, shift="floor", hx=.35, radio=False, tunnel=.0, carpet=(.12, .11, .10)), steer=dict(style="banjo", r=.215, tilt=36, mark="P"),
        engine=dict(kind="i8", d=1.28, y=.80, cov=GLOSS((.10, .22, .14)), under=1.07), radiator=(.20, .56, .98, .91), exhaust=dict(x=.42, y=.38, r=.024, tips=1), wheel=dict(style="wire", tread="rib", face=GLOSS((.72, .60, .30)), rimlk=CHR, spokes=60, hub=.060, wall=WW(.08, .80)), brake=("drum", BLK, RED), wipe=((.44, 100),), wl=.24, wy=.30, build=build, after=after)


def courier():
    """1948 armoured mail van: a round-shouldered nose, five bars, pontoon wings, a panelled steel body and the strongbox, still locked."""
    L = 5.10
    def build(c):
        h, f = c.half, c.fine; S = c.S; zf, zr = c.L2 - S["zf"], c.L2 - S["zr"]; g = ov(0, .72, .47, .145, 3.0); c.opening(g, depth=.08, tr=.012)
        for i in range(5):  # five bars, each wider than the last
            y = .845 - .062 * i; x = np.linspace(-(.38 + .035 * i), .38 + .035 * i, 41); q = [c.tprobe.front(a, y)[0] for a in x]; q = np.array([k for k in q if k is not None]); sweep(c.lone, q + (0, 0, .004), np.tile(Zf, (len(q), 1)), [(0, -.017), (.018, -.012), (.022, 0), (.018, .012), (0, .017)], CHR)
        fender(h, [(c.z(.12), .46), (c.z(.17), .66), (c.z(.38), .875), (c.z(zf - .04), .945), (c.z(1.22), .87), (c.z(1.50), .62), (c.z(1.66), .43)], [.44, .42, .44, .46, .50, .64, .70], .945, .075, [.06, .11, .13, .13, .12, .06, .03], PNT, f, PNT, .5)
        fender(h, [(c.z(zr - .52), .43), (c.z(zr - .44), .64), (c.z(zr - .24), .84), (c.z(zr), .905), (c.z(zr + .28), .84), (c.z(zr + .48), .64), (c.z(zr + .58), .46)], [.80, .80, .80, .80, .80, .80, .80], .965, .050, [.03, .08, .11, .12, .11, .08, .04], PNT, f, PNT, .5)
        P = np.array([.70, .845, float(c.z(.30))]); round_lamp(h, P, .098, unit((.05, .06, 1)), bezel=CHR, fine=f, bz=.024, deep=.10); ball(h, P - (0, .008, .135), (.122, .118, .125), PNT, 32, 20); round_lamp(h, (.70, .64, float(c.z(.215))), .034, unit((.1, .1, 1)), IND, fine=f, deep=.03)
        for fr, y in ((True, .50), (False, .50)): x = np.linspace(-.93, .93, 41); s_ = 1 if fr else -1; loft(c.lone, [np.array([(a, y + b, s_ * (c.L2 - .035 - .10 * (abs(a) / .93) ** 3 + e)) for b, e in ((-.065, 0), (-.045, .018), (0, .026), (.045, .018), (.065, 0))]) for a in x], CHR, cap0=True, cap1=True, crease=40, flip=not fr)
        ap = lambda P, A: np.minimum.reduce([np.abs(P[:, 0]) - .50, .76 - P[:, 1], P[:, 2] - c.z(1.40), c.z(.34) - P[:, 2]]); c.b = c.b.cut(lambda P, A: -ap(P, A))
        prism(h, np.array([(c.z(.34), .44), (c.z(1.40), .44), (c.z(1.40), .765), (c.z(.34), .765)]), (.50, 0, 0), Zf, Yu, .004, BLK)  # the inner wing apron the tyre turns against
        P = np.array([.80, .80, -c.L2 + .12]); [drum_lamp(h, P, .045, -Zf, CHR, .07, f, TAIL)]; runningboard(c, 1.62, zr - .50, .42, .72, .94)
        for d_ in (2.62, 3.30, 3.98, 4.60): q, m = c.probe.line(c.probe.side, [(float(c.z(d_)), y) for y in np.linspace(.64 if d_ != 3.98 else 1.0, 1.74, 30)], .001); sweep(h, q, m, [(0, -.016), (.008, -.012), (.008, .012), (0, .016)], PNT, up=Zf); [bolt(h, q[i] + m[i] * .008, m[i], .0055, PNT) for i in range(1, 30, 3)] if f else None  # riveted straps
        c.side_line([(1.00, 1.06), (4.92, 1.06)], .012, .008, CHR)
    def after(c):
        p = c.lone; f = c.fine; GD = GLOSS((.86, .72, .34)); q = c.parts["hood"]; P, N = c.tprobe.line(c.tprobe.down, [(0, z) for z in np.linspace(c.z(.24), c.z(1.40), 24)]); tube(q, P, .008, CHR, 10); ball(q, P[0] + (0, .02, .02), (.018, .022, .07), CHR, 20, 12)
        for t, s, y in (("REGISTERED", .135, 1.42), ("MAIL", .180, 1.235)): c.signs.append((None, t, s, float(c.z(3.78)), y, GD, .0014, lambda z, y_: c.probe.side(z, y_), lambda z, y_: c.probe.hit((-3, y_, z), (1, 0, 0))))
        c.sign("door", "OLD POST", .062, 2.06, .94, GD); c.sign("door", "KASKAW", .040, 2.06, .86, GD); c.signs.append((None, "No. 48", .050, float(c.z(3.0)), .90, GD, .0014, lambda z, y_: c.tprobe.side(z, y_), lambda z, y_: c.tprobe.hit((-3, y_, z), (1, 0, 0))))
        # back doors: seams, strap hinges, bar lock and two barred lights
        pr = c.probe; q = pr.line(pr.back, [(0, y) for y in np.linspace(.66, 1.76, 24)], .0004)[0]; tube(p, q, .0026, BLK, 6); [tube(p, pr.line(pr.back, [(s * .70, y) for y in np.linspace(.66, 1.70, 24)], .0004)[0], .0024, BLK, 6) for s in (-1, 1)]
        for s in (-1, 1):
            for y in (.80, 1.20, 1.60): a, n = pr.back(s * .66, y); box(p, a + n * .006, (.085, .018, .006), CHR, frame(n), .003); cyl(p, a + n * .01 + (s * .07, -.022, 0), a + n * .01 + (s * .07, .022, 0), .010, CHR, 14)
            a, n = pr.back(s * .34, 1.44); B = frame(n); box(p, a + n * .001, (.13, .10, .003), BLK, B, .001); [tube(p, [a + n * .010 + B[:, 0] * x - B[:, 1] * .10, a + n * .010 + B[:, 0] * x + B[:, 1] * .10], .007, STEEL, 8) for x in np.linspace(-.10, .10, 5)]; tube(p, fillet_path([a + n * .008 + B[:, 0] * i - 0 + B[:, 1] * j for i, j in ((-.14, -.11), (.14, -.11), (.14, .11), (-.14, .11), (-.14, -.11))], .02), .008, CHR, 8)
        a, n = pr.back(0, 1.04); box(p, a + n * .014, (.62, .020, .010), IRON, frame(n), .003); box(p, a + n * .032 - (0, .045, 0), (.034, .040, .014), BRASS, frame(n), .006); tube(p, catmull([a + n * .032 + (-.020, -.01, 0), a + n * .032 + (-.020, .03, 0), a + n * .032 + (.020, .03, 0), a + n * .032 + (.020, -.01, 0)], 6), .006, STEEL, 10); plate(p, (-.52, .66, -c.L2 + .06), -Zf, num="MAIL 48")
        o = np.array([0, .90, -1.55]); box(p, o, (.34, .24, .26), GLOSS((.07, .09, .08)), None, .014); lathe(p, [(.070, 0), (.070, .010), (.055, .018), (.030, .020), (.030, .040), (0, .042)], o + (.05, .02, .26), Zf, NICK, 40); [box(p, o + (-.20, k, .272), (.075, .010, .012), NICK, None, .004) for k in (-.05,)]; text(p, "DO NOT OPEN", .038, o + (0, .16, .2605), Xl, Yu, GD, .0006); [box(p, (x, .74, z_), (.17, .10, .14), CANVAS, None, .06) for x, z_ in ((-.52, -.70), (.50, -.95), (-.48, -1.25))]; mirror(c.parts["door"], c.tprobe, float(c.z(1.72)), 1.06, "round", CHR)
    return dict(slug="old-post-courier", name="Old Post Courier", maker="Garland", year=1948, L=L, W=1.92, H=1.92, wb=2.95, foh=.86, R=.370, rim=.205, tw=.170, trf=1.50, trr=1.56, clr=.23, frx=.40, fry=.50, beam=True,
        body=dict(ends=(.20, 5.02), plan=[(.20, .56), (.8, .64), (1.45, .74), (1.75, .83), (2.4, .86), (5.02, .855)], rakef=[(0, .04), (.4, 0), (.7, .04), (1, .20)], raker=[(0, .02), (.5, 0), (1, 0)], yb=[(.2, .48), (1.5, .46), (5.02, .50)], ys=[(.2, .98), (.7, 1.08), (1.4, 1.13), (1.9, 1.14), (5.02, 1.14)], yc=[(.2, 1.03), (.7, 1.19), (1.4, 1.26), (1.9, 1.20), (5.02, 1.15)], tuck=[(0, .93), (.3, .985), (.6, 1), (1, .985)], pt=2.4, soft=.05, corner=(.34, .10), sq=(2.4, 6.)),
        af=dict(cut=False), ar=dict(r=.41, h=.41), gh=dict(front=(1.42, 1.72), rear=(5.00, 4.96), hw=(.800, .755), plan=[(1.4, .93), (1.9, 1), (5.0, 1)], belt=[(1.4, 1.13), (5.0, 1.13)], roof=[(1.4, 1.88), (2.4, 1.92), (5.0, 1.90)], crown=.07, corner=(.30, .10), sq=(2.8, 6.), soft=.06, bulge=.006, ws=(.96, .92, .10, .84), win=[dict(to="door", f=(1.78, 1.92), r=(2.40, 2.38), rad=.05, v0=.08, v1=.80)], back=None, pillar=.05, trim=BLK, tw=.008, beltr=.006, liner=(.30, .32, .28)),
        doors=[dict(name="door", y=(.4, 1.13, 1.9), f=(1.66, 1.66, 1.82), r=(2.50, 2.50, 2.48), handle=(2.38, 1.00, "lever"), sill=.06)], hood=dict(d=(.34, 1.38), hw=[(.2, .40), (1.4, .54)], rad=.10),
        cab=dict(lea=(.17, .11, .07), hip=(.14, .86), floor=.52, dash=.72, dashy=1.16, back=-2.32, w=.72, sw=.23, sback=.46, seat="plain", gauges="one", dstyle="flat", dface=PNT, wheel=(.37, 1.15, .42), miry=1.70, mirz=.52, shift="floor", hx=.37, tunnel=.06, carpet=(.10, .10, .09), radio=False), steer=dict(style="spoke3", r=.215, tilt=40, mark="G"),
        engine=dict(kind="i6", d=1.00, y=.62, cov=GLOSS((.36, .42, .40))), radiator=(.30, .56, .98, .44), exhaust=dict(x=.52, y=.38, r=.024, tips=1), wheel=dict(style="steel", tread="rib", steel=GLOSS((.80, .66, .30)), rimlk=GLOSS((.80, .66, .30)), cap=.115, vents=0, mark="G"), brake=("drum", IRON, RED), wl=.30, wy=.09, build=build, after=after)


CARS.update({"stockyard-bull": bull, "snowbird": snowbird, "riverboat": riverboat, "pullmine-parlor": parlor, "blew-island": runner, "orifice-courier": courier})
