"""The one-offs, second set (the Collection's west cob). Sizes follow real cars of the same year and kind
(SOURCES.md); every line, badge and maker is our own."""
from car import *
from specs_a import WW
CARS = {}


from specs_e import fender, runningboard, drum_lamp, rad_shell, bonnet
from specs_c import fillet_path

GARLAND_RED = GLOSS((.62, .07, .05))


def beam(p, a, b, w, h, lk, bevel=.004, hint=Yu):
    """A square-section member from a to b: w across, h up."""
    a, b = np.asarray(a, float), np.asarray(b, float); B = frame(b - a, hint); box(p, (a + b) / 2, (w / 2, h / 2, np.linalg.norm(b - a) / 2), lk, B, bevel)


def chain(p, pts, r, lk, link=.034):
    """Oval links along a path, each turned a quarter to the last."""
    q = catmull(np.asarray(pts, float), 10); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]; n = max(2, int(d[-1] / (link * .78)))
    for i in range(n):
        t = d[-1] * (i + .5) / n; P = np.array([np.interp(t, d, q[:, k]) for k in range(3)]); j = min(np.searchsorted(d, t), len(q) - 1); g = unit(q[j] - q[max(j - 1, 0)])
        B = frame(g, Xl if i % 2 else Yu); B = np.stack([B[:, 0], B[:, 2], B[:, 1]], 1); ball(p, P, (link * .42, link * .62, r * 1.2), lk, 10, 6, B=B)


def split_screen(c, y0, y1, d0, d1, lk=BLK, visor=None):
    """A flat split windscreen's centre post (rubber over steel) from the cowl to the header, and a sun visor over it if given (its colour)."""
    a = np.array([0, y0 + .02, float(c.z(d0))]); b = np.array([0, y1 - .04, float(c.z(d1))]); n = unit(np.cross(b - a, Xl)); n = n if n[2] > 0 else -n
    tube(c.lone, [a + n * .008, b + n * .008], .022, lk, 10, flat=.45)
    if visor is not None:
        W2 = float(c.W(c.z(d1))) - .06; box(c.lone, (0, y1 + .02, float(c.z(d1)) + .14), (W2, .012, .16), visor, rot(Xl, 12), .010)
        for x in (-W2 + .1, 0, W2 - .1): box(c.lone, (x, y1 + .04, float(c.z(d1)) + .04), (.012, .03, .05), visor, None, .004)


def flank(c, d0, d1, y0, y1, pitch=.90, rivet=.075, lk=ALU, markers=(), vents=(), at=None):
    """Breaks up a big flat side the way a coachbuilt body is put together: a seam every panel with a row of
    rivet heads either side of it, a rub rail, clearance marker lamps and louvred vents. Both sides (c.half)."""
    h = c.half; pr = c.probe.side   # tub and greenhouse: a van body is mostly greenhouse
    for d in (at if at is not None else np.arange(d0 + pitch, d1 - .2, pitch)):
        z = float(c.z(d)); P, N = c.probe.line(pr, [(z, y) for y in np.linspace(y0, y1, 16)], .0005)
        if len(P) < 2: continue
        tube(h, P, .0022, BLK, 6)
        if rivet:
            for y in np.arange(y0 + .04, y1 - .02, rivet):
                for dz in (-.022, .022):
                    q, n = pr(z + dz, y)
                    if q is not None: lathe(h, [(.0055, 0), (.005, .002), (.003, .0035), (0, .004)], q, n, lk, 8)
    for d, y, col in markers:
        q, n = pr(float(c.z(d)), y)
        if q is not None: box(h, q + n * .008, (.008, .022, .045), look(LAMP, col), None, .004); box(h, q + n * .003, (.006, .028, .052), CHR, None, .003)
    for d, y, w_, ht in vents:
        q, n = pr(float(c.z(d)), y)
        if q is None: continue
        box(h, q + n * .004, (.004, ht, w_), GLOSS((.10, .10, .11)), None, .004)
        for k in range(int(2 * ht / .022)): box(h, q + n * .010 + (0, -ht + .011 + .022 * k, 0), (.006, .004, w_ - .01), GLOSS((.30, .30, .32)), None, .002)   # louvres


def wrecker():
    """1946 one-and-a-half-ton wrecker: Garland's egg-crate grille in a tall nose, flat-topped wings, a boxed boom on an A-frame mast, a hand-cranked winch and a hook that still works."""
    L = 5.74; zf_d, zr_d = .96, 4.36
    def build(c):
        h, f = c.half, c.fine; S = c.S
        g = rr(-1, .36, .50, 1.10, .06); grl(c, g, (-.36, .36, .50, 1.10), "egg", GLOSS((.20, .20, .19)), .055, .007, .03, .05, .014, CHR, .10)   # the egg crate, painted, in a chrome surround
        for i in range(7): y = .58 + .08 * i; box(c.lone, (0, y, float(c.z(.20)) + .012), (.014, .033, .006), CHR, None, .003)   # the centre bar's stamped steps
        # flat-topped front wings: the top runs level from the lamp back to the cowl, then drops to the running board
        fender(h, [(c.z(.18), .52), (c.z(.26), .78), (c.z(.46), .985), (c.z(.95), 1.01), (c.z(1.40), 1.00), (c.z(1.72), .86), (c.z(1.92), .62), (c.z(2.00), .48)], [.48, .46, .46, .48, .52, .62, .68, .70], 1.00, .040, [.05, .10, .13, .13, .13, .10, .06, .03], PNT, f, PNT, .35)
        P = np.array([.74, 1.10, float(c.z(.48))]); round_lamp(h, P, .092, unit((.06, .04, 1)), bezel=CHR, fine=f, bz=.022, deep=.10); ball(h, P - (0, 0, .13), (.11, .11, .13), PNT, 32, 20); cyl(h, P - (0, .09, .12), P - (0, .14, .10), .03, PNT, 12)   # bucket lamps on the wing tops
        round_lamp(h, (.58, .86, float(c.z(.26))), .034, unit((.1, .1, 1)), IND, fine=f, deep=.03)
        runningboard(c, 1.88, 3.02, .50, .66, .96)
        c.side_line([(.40, 1.13), (2.70, 1.13)], .010, .006, CHR)
        # the bed: a steel deck on the frame, wheel boxes, rub rail
        zf, zr = float(c.z(3.06)), float(c.z(5.70)); xi, fl = .90, 1.06
        c.take(lambda P, A: np.minimum(rrect([xi - P[:, 0], zf - P[:, 2], P[:, 2] - zr], .02), (A[:, 1] - (fl + .05))))
        box(c.lone, (0, fl - .01, (zf + zr) / 2), (xi, .012, (zf - zr) / 2), metal((.30, .30, .29), .55), None, .003)
        for x in np.linspace(-.84, .84, 13): box(c.lone, (x, fl + .004, (zf + zr) / 2), (.012, .004, (zf - zr) / 2 - .02), metal((.36, .36, .35), .45), None, .002)   # treadplate ribs
        fender(h, [(c.z(zr_d - .62), .66), (c.z(zr_d - .52), .98), (c.z(zr_d - .30), 1.06), (c.z(zr_d + .30), 1.06), (c.z(zr_d + .52), .98), (c.z(zr_d + .62), .66)], .70, 1.00, .035, [.03, .06, .08, .08, .06, .03], PNT, f, PNT, .3)
        drum_lamp(h, np.array([.80, .86, -c.L2 + .08]), .050, -Zf, CHR, .08, f, TAIL)
    def after(c):
        p = c.lone; f = c.fine; S = c.S; L2 = c.L2; RD = GARLAND_RED; ST = metal((.26, .26, .25), .55); CB = metal((.50, .50, .50), .40)
        mirror(c.parts["door"], c.tprobe, float(c.z(2.02)), 1.30, "round", CHR)
        zb = L2 - .10; box(p, (0, .56, zb), (.92, .075, .045), RD, None, .012); [bolt(p, (x, .56, zb + .046), Zf, .012, CHR) for x in (-.62, -.22, .22, .62)]   # the channel bumper, bolted to the dumb irons
        for s in (-1, 1): box(p, (s * .48, .56, zb - .09), (.05, .05, .07), IRON, None, .006); tube(p, [(s * .40, .50, zb + .04), (s * .40, .47, zb + .10), (s * .40, .55, zb + .12)], .016, RD, 10)   # irons and tow hooks
        q = c.parts["hood"]; P_, N_ = c.tprobe.line(c.tprobe.down, [(0, z) for z in np.linspace(c.z(.26), c.z(1.70), 24)]); tube(q, P_, .006, CHR, 10)
        for s in (-1, 1): c.signs.append((None, "GARLAND", .080, float(c.z(1.05)), 1.16, CHR, .0016, lambda z, y_: c.tprobe.side(z, y_), lambda z, y_: c.tprobe.hit((-3, y_, z), (1, 0, 0)))) if s > 0 else None   # stamped across the bonnet side
        P, n = c.tprobe.front(0, 1.16); text(p, "GARLAND", .060, P + n * .004 + (0, 0, .002), Xl, Yu, CHR, .003)
        for t, sz, y in (("NORTH SIDE", .070, 1.08), ("TOWING", .110, .97), ("DAY OR NIGHT  ·  KASKAW 3-4410", .030, .89)): c.sign("door", t, sz, 2.42, y, GLOSS((.92, .86, .62)))
        # lockers each side of the deck, ahead of the rear wing
        z0, z1 = float(c.z(3.08)), float(c.z(3.72)); y0, y1 = 1.06, 1.46
        for s in (-1, 1):
            x0 = s * .99; box(p, (s * .80, (y0 + y1) / 2, (z0 + z1) / 2), (.19, (y1 - y0) / 2, (z0 - z1) / 2), PNT, None, .012)
            for k in range(2): zc = z0 - (z0 - z1) * (k + .5) / 2; box(p, (x0, (y0 + y1) / 2, zc), (.003, (y1 - y0) / 2 - .03, (z0 - z1) / 4 - .02), RD, None, .002); cyl(p, (x0, 1.36, zc + .10), (x0 + s * .02, 1.36, zc + .10), .012, CHR, 12); box(p, (x0 + s * .022, 1.33, zc + .10), (.004, .03, .008), CHR, None, .002)
            box(p, (s * .80, y1 + .006, (z0 + z1) / 2), (.20, .006, (z0 - z1) / 2 + .01), metal((.36, .36, .35), .45), None, .003)
        # the A-frame mast and the boom
        zm = float(c.z(4.02)); top = np.array([0, 2.16, zm - .10])
        for s in (-1, 1):
            beam(p, (s * .34, 1.06, zm + .12), (s * .07, 2.12, zm - .08), .09, .09, RD, .006); beam(p, (s * .30, 1.06, float(c.z(5.42))), (s * .06, 2.08, zm - .12), .06, .06, RD, .005)   # legs and back stays
            for y in (1.30, 1.62): beam(p, (s * (.34 - .27 * (y - 1.06) / 1.06), y, zm + .12 - .20 * (y - 1.06) / 1.06), (s * (.30 - .24 * (y - 1.06) / 1.02), y + .04, float(c.z(5.42)) + (float(c.z(4.02)) - float(c.z(5.42))) * (y - 1.06) / 1.02 * .9), .035, .035, RD, .003)
        cyl(p, top + (-.12, 0, 0), top + (.12, 0, 0), .05, ST, 20); [cyl(p, top + (s * .13, 0, 0), top + (s * .16, 0, 0), .035, CHR, 16) for s in (-1, 1)]
        tip = np.array([0, 2.48, -L2 - .62]); beam(p, top + (0, .02, .06), tip, .16, .20, RD, .010)
        for k in np.linspace(.12, .88, 6): bolt(p, top + (tip - top) * k + (.081, 0, 0), Xl, .008, STEEL); bolt(p, top + (tip - top) * k - (.081, 0, 0), -Xl, .008, STEEL)
        for s in (-1, 1): box(p, tip + (s * .095, -.02, .02), (.010, .13, .10), RD, None, .004)   # sheave cheeks
        sh = tip + (0, -.06, .03); cyl(p, sh - (.07, 0, 0), sh + (.07, 0, 0), .085, ST, 28); cyl(p, sh - (.10, 0, 0), sh + (.10, 0, 0), .016, CHR, 12)
        # the winch: drum, gear, pawl and crank at the mast's foot
        wd = np.array([0, 1.30, zm + .32]); cyl(p, wd - (.26, 0, 0), wd + (.26, 0, 0), .075, ST, 28)
        for i in range(17): torus(p, wd + (-.22 + i * .0275, 0, 0), Xl, .080, .008, CB, 22, 5) if f or i % 4 == 0 else None
        for s in (-1, 1): cyl(p, wd + (s * .27, 0, 0), wd + (s * .30, 0, 0), .15, RD, 32)
        gc = wd + (.34, 0, 0); cyl(p, gc, gc + (.025, 0, 0), .17, IRON, 40)
        for i in range(36 if f else 8): a = 2 * np.pi * i / 36; box(p, gc + (.0125, .175 * np.cos(a), .175 * np.sin(a)), (.0125, .012, .009), IRON, frame(np.array([0, np.cos(a), np.sin(a)]), Xl), .002)
        beam(p, gc + (.04, .20, -.12), gc + (.04, .16, -.02), .02, .03, IRON); cyl(p, wd + (.36, 0, 0), wd + (.46, 0, 0), .018, STEEL, 12); beam(p, wd + (.46, 0, 0), wd + (.46, .22, .08), .03, .02, STEEL); cyl(p, wd + (.46, .22, .08), wd + (.56, .22, .08), .016, BLK, 12)
        # cable: off the drum, up to the mast sheave, along the boom, over the tip and down to the hook
        hook = np.array([0, 1.02, sh[2] - .02]); cab_ = [wd + (0, .075, -.01), top + (0, .05, .03), top + (0, .055, -.06), sh + (0, .08, -.02), sh + (0, .03, -.09), sh + (0, -.04, -.088)]
        tube(p, np.array(cab_), .0065, CB, 8); tube(p, [sh + (0, -.04, -.088), hook + (0, .26, 0)], .0065, CB, 8)
        bk = hook + (0, .26, 0); box(p, bk, (.035, .045, .030), IRON, None, .006); cyl(p, bk - (0, .06, 0), bk - (0, .03, 0), .012, STEEL, 12)
        a_ = np.radians(np.linspace(-200, 60, 24)); P = np.array([hook + (0, .08 + .075 * np.cos(t), .075 * np.sin(t)) for t in a_]); tube(p, P, .018, RD, 12); ball(p, P[-1], .022, RD, 12, 8)   # the hook
        chain(p, [hook + (0, .03, -.07), hook + (-.12, -.20, -.10), hook + (-.26, -.42, .02), hook + (-.30, -.48, .20)], .006, IRON); chain(p, [hook + (0, .03, -.07), hook + (.12, -.18, -.06), hook + (.24, -.36, .06)], .006, IRON)
        # rear: oak crib block on the bumper for push starts, the tow sling bar hung on two hooks
        box(p, (0, .66, -L2 - .02), (.70, .055, .05), CHR, None, .01); box(p, (0, .66, -L2 - .10), (.30, .07, .045), OAK, None, .008)
        for s in (-1, 1): tube(p, [(s * .55, 1.04, -L2 + .06), (s * .55, 1.10, -L2 - .01), (s * .55, 1.00, -L2 - .04)], .010, IRON, 8)
        beam(p, (-.62, .96, -L2 - .05), (.62, .96, -L2 - .05), .07, .05, OAK, .006, hint=Zf)
        plate(p, np.array([.46, .66, -L2 - .07]), -Zf, num="TOW 46")
        # the roof: a red flasher, a spotlamp on the pillar
        cyl(p, (0, 2.03, float(c.z(2.30))), (0, 2.06, float(c.z(2.30))), .065, CHR, 24); ball(p, (0, 2.10, float(c.z(2.30))), (.06, .07, .06), look(LAMP, (.95, .10, .06)), 20, 12)
        sp = np.array([.84, 1.62, float(c.z(1.93))]); cyl(p, sp - (.06, 0, 0), sp, .012, CHR, 10); lathe(p, [(0, -.05), (.06, -.04), (.072, .02), (.072, .05)], sp + (0, .03, 0), Zf, CHR, 28); round_lamp(p, sp + (0, .03, .05), .066, Zf, HEAD, CHR, fine=f, deep=.04, bz=.010)
        c.extra_points = [dict(name="winch", at=[float(hook[0]), float(hook[1] + .08), float(hook[2])]), dict(name="boom_tip", at=[float(v) for v in sh])]
    return dict(slug="garland-wrecker", name="Wrecker", maker="Garland", year=1946, L=L, W=2.00, H=2.10, wb=zr_d - zf_d, foh=zf_d, R=.455, rim=.255, tw=.200, trf=1.58, trr=1.64, clr=.26, frx=.40, fry=.55, beam=True,
        body=dict(ends=(.16, 5.70), plan=[(.16, .40), (.6, .46), (1.70, .60), (1.95, .82), (2.4, .86), (5.70, .90)], rakef=[(0, .03), (.4, 0), (.7, .02), (1, .12)], raker=[(0, .01), (.5, 0), (1, 0)], yb=[(.16, .55), (1.5, .58), (3.0, .62), (5.70, .66)], ys=[(.16, 1.12), (.9, 1.18), (1.8, 1.24), (2.3, 1.26), (3.0, 1.26), (3.2, 1.11), (5.70, 1.11)], yc=[(.16, 1.17), (.9, 1.25), (1.8, 1.32), (2.4, 1.28), (3.0, 1.26), (3.2, 1.11), (5.70, 1.11)], tuck=[(0, .95), (.3, .99), (.6, 1), (1, 1)], pt=4.0, soft=.030, corner=(.14, .06), sq=(3.4, 7.)),
        af=dict(cut=False), ar=dict(r=.53, h=.53), gh=dict(front=(1.92, 2.14), rear=(3.00, 2.96), hw=(.84, .78), belt=[(1.9, 1.30), (3.0, 1.30)], roof=[(1.95, 2.02), (2.5, 2.06), (3.0, 2.03)], crown=.06, corner=(.22, .10), sq=(3.2, 6.), soft=.045, ws=(.97, .93, .08, .88), win=[dict(to="door", f=(2.16, 2.20), r=(2.78, 2.76), rad=.04, v0=.06, v1=.84)], back=(2.42, 2.42, .10, .70), pillar=.05, trim=BLK, tw=.008),
        doors=[dict(name="door", y=(.52, 1.30, 2.03), f=(2.04, 2.04, 2.18), r=(2.90, 2.90, 2.88), handle=(2.78, 1.20, "lever"), sill=.06)], hood=dict(d=(.24, 1.86), hw=[(.2, .34), (1.86, .58)], rad=.06),
        cab=dict(lea=(.22, .14, .08), hip=(.17, 1.02), floor=.70, dash=.85, dashy=1.36, back=-.48, w=.80, bench=True, sback=.50, seat="plain", gauges="one", dstyle="flat", dface=PNT, wheel=(.38, 1.38, .50), miry=1.86, mirz=.50, shift="floor", hx=.38, tunnel=.08, carpet=(.08, .08, .07), radio=False), steer=dict(style="spoke3", r=.235, tilt=46, mark="G"),
        engine=dict(kind="i6", d=1.04, y=.74, cov=GLOSS((.20, .32, .22))), radiator=(.32, .60, 1.08, .30), exhaust=dict(x=.50, y=.46, r=.030, tips=1), wheel=dict(style="steel", tread="block", steel=RD_ if False else GLOSS((.62, .07, .05)), rimlk=GLOSS((.62, .07, .05)), cap=.11, vents=6, mark="G", letters=(["TRUCK 6PLY"], (.14, .14, .14), .02)), brake=("drum", IRON, IRON), wl=.40, wy=.10, build=build, after=after)


def ambulance():
    """1959 combination ambulance on Garland's long car chassis: the egg-crate grille gone wide and low, flat-topped wings out to small fins, a raised roof with red flashers, frosted rear glass and a cot inside."""
    L = 5.92
    def build(c):
        h, f = c.half, c.fine; g = ov(0, .60, .74, .115, 3.4); grl(c, g, (-.74, .74, .49, .71), "egg", CHR, .050, .006, .02, .04, .010)
        lamps(c, [(.80, .80, .070), (.62, .80, .070)], bz=.018); lamps(c, [(.84, .60, .040)], lk=IND, deep=.03)
        bumper(c.lone, c.tub, .42, .085, .06, .05, fine=f); bumper(c.lone, c.tub, .44, .080, .05, .05, front=False, fine=f)
        for x in (.36, -.36): ball(h, c.tprobe.front(x, .47)[0] + (0, .0, .10), (.040, .040, .075), CHR, 22, 14, .8)
        s = c.take(c.face(rr(.72, .96, .62, .96, .02), False, 1.3)); skin_lamp(h, s.cut(lambda P, A: P[:, 1] - .74), TAIL, .04, CHR, .006, (1, .02), fine=f); skin_lamp(h, s.cut(lambda P, A: .737 - P[:, 1]), REV, .03, CHR, .005, fine=f)
        c.side_line([(.40, 1.035), (5.80, 1.035)], .012, .008)   # the flat wing-top crease, in chrome
        c.side_line([(1.30, .34), (4.60, .34)], .022, .008)
    def after(c):
        p = c.lone; f = c.fine; L2 = c.L2; RED_ = look(LAMP, (.95, .08, .05)); RD = GLOSS((.70, .06, .05))
        mirror(c.parts["door_front"], c.tprobe, float(c.z(2.12)), 1.06, "round", CHR)
        P, n = c.tprobe.front(0, .78); text(p, "GARLAND", .052, P + n * .006, Xl, Yu, CHR, .003)
        P, n = c.tprobe.back(0, .98); text(p, "GARLAND", .060, P + n * .004, -Xl, Yu, CHR, .002); plate(p, c.tprobe.back(0, .58)[0] + (0, 0, -.012), -Zf, num="AMB 59")
        # raised roof cap: a fibreglass hat with two red flashers at its front corners and a beacon in the middle
        yr = float(c.S["H"]) - .015; z0, z1 = float(c.z(2.40)), float(c.z(5.60))
        for s in (-1, 1): cyl(p, (s * .58, yr + .02, z0 - .05), (s * .58, yr + .05, z0 - .05), .07, CHR, 24); ball(p, (s * .58, yr + .10, z0 - .05), (.065, .07, .065), RED_, 20, 12)
        cyl(p, (0, yr + .02, z0 - .55), (0, yr + .05, z0 - .55), .09, CHR, 24); lathe(p, [(0, 0), (.085, 0), (.085, .12), (.06, .16), (0, .17)], (0, yr + .05, z0 - .55), Yu, RED_, 28); cyl(p, (.20, yr + .02, z0 - .55), (.20, yr + .14, z0 - .55), .055, CHR, 20)   # beacon and siren can
        # frosted rear glass: white blinds just inside, an etched band of red crosses
        for s in (-1, 1):
            za, zb_ = float(c.z(3.98)), float(c.z(5.60)); box(p, (s * .73, 1.40, (za + zb_) / 2), (.004, .27, (za - zb_) / 2), look(PLAIN, (.90, .91, .90), .5), None, .002)   # frosted panel behind the quarter glass
            for k in range(5): box(p, (s * .735, 1.58, za - .18 - k * .30), (.003, .036, .012), RD, None, .0); box(p, (s * .7365, 1.58, za - .18 - k * .30), (.0015, .012, .036), RD, None, .0)
        for own, t, sz, d, y in ((None, "AMBULANCE", .120, 4.78, .82), (None, "ST. ANSELM HOSPITAL", .048, 4.78, .70), ("door_front", "KASKAW EMERGENCY  2-1100", .036, 2.60, .74)): c.signs.append((own, t, sz, float(c.z(d)), y, RD, .0014, lambda z, y_: c.tprobe.side(z, y_), lambda z, y_: c.tprobe.hit((-3, y_, z), (1, 0, 0))))
        for s in (-1, 1): q, n = c.tprobe.side(float(c.z(5.30)), .74); C = np.array([s * abs(q[0]) + s * .004, .74, q[2]]); box(p, C, (.003, .10, .035), RD, None, .0); box(p, C + (s * .0015, 0, 0), (.0015, .035, .10), RD, None, .0)   # red cross each side
        # rear door seams, chrome hinges and the patient's cot inside
        pr = c.tprobe; q = pr.line(pr.back, [(x, .52) for x in np.linspace(-.74, .74, 30)], .0004)[0]; tube(p, q, .0024, BLK, 6); [tube(p, pr.line(pr.back, [(s * .74, y) for y in np.linspace(.52, 1.50, 24)], .0004)[0], .0024, BLK, 6) for s in (-1, 1)]
        zc = float(c.z(4.60)); box(p, (-.18, .66, zc), (.29, .05, .95), look(PLAIN, (.92, .92, .90)), None, .03); box(p, (-.18, .72, zc + .80), (.22, .04, .12), look(PLAIN, (.95, .95, .95)), None, .03); [cyl(p, (-.18 + s * .27, .60, zc - .9), (-.18 + s * .27, .60, zc + .9), .012, CHR, 10) for s in (-1, 1)]
        for k in (-.8, .8): [cyl(p, (-.18 + s * .27, .60, zc + k), (-.18 + s * .27, .36, zc + k), .010, CHR, 8) for s in (-1, 1)]; [ball(p, (-.18 + s * .27, .32, zc + k), .035, BLK, 12, 8) for s in (-1, 1)]
        box(p, (.52, .62, zc + .30), (.18, .06, .22), GLOSS((.62, .62, .60)), None, .03); box(p, (.52, .40, float(c.z(5.30))), (.20, .20, .15), metal((.55, .56, .58), .3), None, .01); cyl(p, (.60, .62, float(c.z(5.30))), (.60, 1.10, float(c.z(5.30))), .07, GLOSS((.10, .40, .22)), 18)   # attendant's seat, cabinet and oxygen bottle
    return dict(slug="garland-ambulance", name="Ambulance", maker="Garland", year=1959, L=L, W=2.03, H=1.86, wb=3.45, foh=.98, R=.375, rim=.190, tw=.200, trf=1.60, trr=1.58, clr=.19,
        tint=[(lambda P, c: .045 - np.abs(P[:, 1] - .93), GLOSS((.70, .06, .05)))],
        body=dict(ends=(.08, 5.86), plan=[(.08, .94), (.9, .985), (2.0, 1), (5.0, 1), (5.86, .97)], rakef=[(0, .05), (.4, 0), (.7, .0), (1, .05)], raker=[(0, .05), (.4, .0), (.7, 0), (1, .04)], yb=[(.08, .36), (.6, .29), (1.4, .26), (4.5, .27), (5.2, .30), (5.86, .40)], ys=[(.08, .96), (.6, 1.03), (1.6, 1.04), (5.0, 1.04), (5.5, 1.06), (5.86, 1.04)], yc=[(.08, .92), (.6, 1.02), (1.5, 1.06), (1.95, 1.07), (5.86, 1.06)], tuck=[(0, .93), (.25, .985), (.55, 1), (1, .97)], pt=3.6, soft=.040, corner=(.28, .32), sq=(3.4, 3.6)),
        ar=dict(r=.43, h=.42), gh=dict(front=(1.92, 2.34), rear=(5.84, 5.80), hw=(.86, .80), plan=[(1.9, .94), (2.5, 1), (5.8, 1)], belt=[(1.9, 1.07), (5.8, 1.07)], roof=[(1.9, 1.72), (2.6, 1.84), (5.8, 1.84)], crown=.05, corner=(.26, .14), sq=(2.8, 5.), soft=.040, ws=(.99, .93, .05, .93), win=[dict(to="door_front", f=(2.18, 2.42), r=(3.10, 3.10)), dict(to="door_rear", f=(3.16, 3.16), r=(3.86, 3.86), rad=.03), dict(f=(3.96, 3.96), r=(5.62, 5.58), rad=.04)], back=(2.40, 2.40, .08, .80), pillar=.05, trim=CHR, tw=.008),
        doors=four(2.04, 0, 3.12, (3.90, 3.90), 1.07, 1.76, .96, "push"), hood=dict(d=(.12, 1.88), hw=[(.1, .64), (1.9, .74)], rad=.08),
        cab=dict(lea=(.20, .22, .26), hip=(.02, .56), rear=None, floor=.30, dash=.68, dashy=1.06, back=-1.2, w=.80, bench=True, sback=.60, seat="pleat", gauges="one", dface=GLOSS((.85, .85, .83)), wheel=(.40, 1.04, .34), miry=1.50, mirz=.30, shift="column", carpet=(.10, .10, .10), hx=.38), steer=dict(style="horn", r=.215, rim=GLOSS((.85, .85, .83)), mark="G"),
        engine=dict(kind="v8", d=1.10, y=.52, cov=GLOSS((.20, .32, .22))), radiator=(.32, .44, .86, .46), exhaust=dict(x=.50, y=.30, r=.028, tips=1), wheel=dict(style="disc", tread="rib", wall=WW(.05, .62), mark="G"), build=build, after=after)


def stepvan():
    """1985 step van turned taco kitchen: Garland's egg-crate grille in a flat face, square lamps, flat-topped wings round the wheels, a serving hatch with a prop-up awning, a hood stack and a generator."""
    L = 6.40
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .46, .62, .92, .02); grl(c, g, (-.46, .46, .62, .92), "egg", metal((.62, .63, .65), .25), .052, .006, .02, .04, .010)
        for x in (.70,): s = c.take(c.face(rr(x - .11, x + .11, .70, .86, .012), True, 1.5)); s.offset(-.002).put(c.glass, GLS); s.offset(-.05).put(h, metal((.82, .83, .85), .08)); s.offset(-.004).hem(h, CHR, .03)   # square sealed beams
        s = c.take(c.face(rr(.60, .90, .58, .64, .010), True, 1.5)); skin_lamp(h, s, IND, .02, CHR, .003, fine=f)
        bumper(c.lone, c.tub, .44, .090, .06, .03, fine=f, style="box"); bumper(c.lone, c.tub, .44, .090, .05, .03, front=False, fine=f, style="box")
        s = c.take(c.face(rr(.86, 1.06, .70, 1.00, .01), False, 1.3)); skin_lamp(h, s.cut(lambda P, A: P[:, 1] - .80), TAIL, .03, BLK, .004, (1, .03), fine=f); skin_lamp(h, s.cut(lambda P, A: .797 - P[:, 1]), REV, .03, BLK, .004, fine=f)
        for zw, r in ((c.S["zf"], .44), (c.S["zr"], .46)):   # flat-topped wheel lips, the make's cue, bolted on
            fender(h, [(zw + r + .12, .46), (zw + r + .02, .78), (zw + r * .6, .96), (zw - r * .6, .96), (zw - r - .02, .78), (zw - r - .12, .46)], 1.06, 1.16, .02, [.02, .04, .05, .05, .04, .02], BLK, f, BLK, .3)
        c.side_line([(.30, 1.20), (6.30, 1.20)], .016, .006, metal((.70, .71, .72), .25))
        flank(c, 1.90, 6.30, 1.26, 2.68, at=(1.90, 2.30, 4.30, 5.30), markers=((2.10, 2.56, (1., .55, .08)), (4.40, 2.56, (1., .55, .08)), (6.22, 2.56, (1., .10, .06))), vents=((5.80, 2.40, .16, .08),))
        c.side_line([(1.90, 2.70), (6.30, 2.70)], .010, .005, ALU)   # roof rail
    def after(c):
        p = c.lone; f = c.fine; L2 = c.L2; W2 = c.S["W"] / 2; OR = GLOSS((.95, .55, .08)); PK = GLOSS((.82, .14, .36))
        split_screen(c, 1.20, 2.16, .56, .67, BLK, GLOSS((.92, .90, .84)))
        P, n = c.tprobe.front(0, 1.06); text(p, "GARLAND", .080, P + n * .006, Xl, Yu, CHR, .003); plate(p, c.tprobe.front(-.60, .50)[0] + (0, 0, .03), Zf, num="WRP 485")
        for s in (-1, 1): mirror(p, c.tprobe, float(c.z(.70)), 1.80, "truck", CHR, right=s < 0) if False else None
        for s in (-1, 1): o = np.array([s * (W2 + .10), 1.85, L2 - .72]); tube(p, [(s * (W2 - .02), 1.95, L2 - .78), o + (0, .10, 0), o - (0, .45, 0), (s * (W2 - .02), 1.35, L2 - .78)], .010, CHR, 10); box(p, o - (0, .18, .02), (.02, .17, .10), BLK, None, .01); box(p, o - (0, .18, .0), (.002, .16, .09), metal((.9, .9, .9), .02), None, .0)
        # the serving hatch on the kerb side (-X): a deep counter, a lit kitchen and an awning on two props
        zh0, zh1 = float(c.z(2.30)), float(c.z(4.30)); yh0, yh1 = 1.30, 2.05; xs = -(W2 + .004)
        box(p, (xs, (yh0 + yh1) / 2, (zh0 + zh1) / 2), (.006, (yh1 - yh0) / 2, (zh0 - zh1) / 2), look(PLAIN, (.04, .04, .04)), None, .0)
        box(p, (xs + .30, 1.70, (zh0 + zh1) / 2), (.004, .32, (zh0 - zh1) / 2 - .04), metal((.75, .76, .78), .25), None, .0)   # stainless back wall
        box(p, (xs + .02, 2.00, (zh0 + zh1) / 2), (.03, .012, (zh0 - zh1) / 2 - .05), look(EMIT, (1.0, .92, .75)), None, .0)   # strip light
        box(p, (xs - .12, yh0 + .02, (zh0 + zh1) / 2), (.16, .020, (zh0 - zh1) / 2 + .04), metal((.80, .81, .83), .2), None, .004)   # counter
        for k in range(4): zz = zh0 - .30 - k * .45; cyl(p, (xs - .15, yh0 + .04, zz), (xs - .15, yh0 + .17, zz), .045, [OR, PK, look(PLAIN, (.85, .8, .2)), GLOSS((.2, .55, .2))][k], 14)   # sauce bottles
        a = np.radians(28); o = np.array([xs, yh1 + .03, 0]); d = np.array([-np.cos(a), np.sin(a), 0]) * .92
        for k in range(8): z_a = zh0 - (zh0 - zh1) * k / 8; z_b = zh0 - (zh0 - zh1) * (k + 1) / 8; prism(p, [(0, 0), (.92, 0), (.92, .004), (0, .004)], np.array([xs, yh1 + .03, (z_a + z_b) / 2]) + (0, 0, -(z_a - z_b) / 2), unit(d), Yu if False else unit(np.cross(d, Zf)) * -1, z_a - z_b, [OR, look(PLAIN, (.95, .95, .92))][k % 2], 0)
        for z_ in (zh0 - .10, zh1 + .10): tube(p, [(xs - .02, 1.40, z_), (xs + d[0], yh1 + .03 + d[1] - .01, z_)], .010, CHR, 8)
        # signs: name across the box both sides, menu board by the hatch
        for x_, flip in ((W2 + .006, 1), (-(W2 + .006), -1)):
            text(p, "WRAP BATTLE", .30, (x_, 2.36, float(c.z(3.30))), (0, 0, -flip), Yu, OR, .004); text(p, "TACOS  ·  BURRITOS  ·  ELOTE", .085, (x_, 1.45 if flip > 0 else 1.10, float(c.z(3.30))), (0, 0, -flip), Yu, PK, .003)
        mb = np.array([-(W2 + .008), 1.70, float(c.z(4.75))]); box(p, mb, (.006, .32, .26), look(PLAIN, (.05, .05, .05)), None, .004)
        for k, t in enumerate(("TACO  3", "BURRITO  6", "ELOTE  2", "HORCHATA  2")): text(p, t, .045, mb + (-.007, .20 - k * .11, 0), Zf, Yu, look(PLAIN, (.95, .93, .85)), .0006)
        # roof: the hood stack, a vent, a rack; generator and propane under the floor
        rz = float(c.z(3.40)); yr = float(c.S["H"]); box(p, (-.30, yr + .10, rz), (.30, .10, .30), metal((.70, .71, .73), .3), None, .01); cyl(p, (-.30, yr + .20, rz), (-.30, yr + .50, rz), .10, metal((.70, .71, .73), .3), 20); lathe(p, [(0, 0), (.20, 0), (.20, .02), (0, .10)], (-.30, yr + .55, rz), Yu, metal((.70, .71, .73), .3), 24); [cyl(p, (-.30 + .12 * np.cos(t), yr + .50, rz + .12 * np.sin(t)), (-.30 + .12 * np.cos(t), yr + .55, rz + .12 * np.sin(t)), .006, STEEL, 6) for t in np.linspace(0, 6.28, 4)[:-1]]
        box(p, (.40, yr + .05, float(c.z(5.20))), (.30, .05, .30), WHT, None, .02)
        box(p, (.75, .55, float(c.z(2.70))), (.30, .22, .40), GLOSS((.75, .65, .10)), None, .02); [box(p, (1.051, .55, float(c.z(2.70)) + k * .05), (.002, .16, .012), BLK, None, .0) for k in range(-5, 6)]
        for k in (0, 1): cyl(p, (-.80, .40 + k * .0, float(c.z(5.10)) - k * .40), (-.80, .80, float(c.z(5.10)) - k * .40), .15, GLOSS((.90, .90, .88)), 24, bevel=.04)
        # the back: roll-up door slats, a ladder
        pr = c.probe
        for y in np.linspace(.55, 2.62, 22): q = pr.line(pr.back, [(x, y) for x in np.linspace(-.92, .92, 24)], .0004)[0]; tube(p, q, .0022, metal((.5, .5, .5), .4), 6) if len(q) else None
        for s in (.98,): [tube(p, [(s, .6, -L2 - .02), (s, yr - .05, -L2 - .02)], .012, ALU, 8) for s in (.98, .78)]; [cyl(p, (.78, y, -L2 - .02), (.98, y, -L2 - .02), .010, ALU, 8) for y in np.arange(.75, yr, .30)]
        c.extra_points = [dict(name="hitch", at=[0.0, .52, float(-L2 - .15)])]
    return dict(slug="garland-stepvan", name="Step Van", maker="Garland", year=1985, L=L, W=2.30, H=2.78, wb=3.81, foh=.98, R=.385, rim=.205, tw=.215, trf=1.86, trr=1.70, clr=.24,
        body=dict(ends=(.04, 6.36), plan=[(.04, .90), (.3, .97), (.9, 1), (6.36, 1)], rakef=[(0, .03), (.3, 0), (.7, 0), (1, .03)], raker=[(0, .01), (.5, 0), (1, 0)], yb=[(.04, .46), (.5, .44), (6.36, .44)], ys=[(.04, 1.10), (.5, 1.18), (6.36, 1.20)], yc=[(.04, 1.08), (.5, 1.18), (6.36, 1.20)], tuck=[(0, .97), (.3, 1), (1, 1)], pt=6., soft=.020, corner=(.10, .04), sq=(6., 8.)),
        af=dict(r=.46, h=.46), ar=dict(r=.48, h=.48), gh=dict(front=(.56, .74), rear=(6.36, 6.34), hw=(1.14, 1.14), belt=[(.5, 1.20), (6.4, 1.20)], roof=[(.74, 2.74), (6.3, 2.78)], crown=.03, corner=(.16, .06), sq=(5., 8.), soft=.025, ws=(.98, .96, .05, .62), win=[dict(to="door", f=(.92, .94), r=(1.74, 1.74), rad=.02, v0=.05, v1=.62)], back=None, pillar=.05, trim=BLK, tw=.016),
        doors=[dict(name="door", y=(.46, 1.20, 2.40), f=(.84, .84, .86), r=(1.80, 1.80, 1.80), handle=(1.68, 1.25, "flap"), sill=.05)], hood=dict(d=(.10, .52), hw=[(.1, .62), (.5, .70)], rad=.05),
        cab=dict(lea=(.42, .36, .28), hip=(.30, 1.02), floor=.62, dash=1.00, dashy=1.38, back=-1.6, w=.86, sw=.26, sback=.58, seat="plain", gauges="two", dstyle="flat", dface=GLOSS((.30, .30, .31)), dtop=(.24, .24, .25), wheel=(.44, 1.40, .62), miry=2.30, mirz=.66, hx=.44, tunnel=.10, carpet=(.10, .10, .10)), steer=dict(style="spoke2", r=.240, tilt=58, mark="G"),
        engine=dict(kind="v8", d=.55, y=.74, cov=GLOSS((.20, .32, .22))), radiator=(.30, .60, .94, .30), exhaust=dict(x=.70, y=.40, r=.036, tips=1), wheel=dict(style="steel", tread="block", steel=WHT, rimlk=WHT, cap=.09, vents=8, mark="G", letters=(["LT 8PLY"], (.14, .14, .14), .02)), brake=("drum", IRON, IRON), wipe=((.58, 172), (-.02, 172)), wl=.62, wy=.06, build=build, after=after)


def calloway_mascot(p, o, lk=CHR):
    """Calloway's hood ornament since 1938: a swept bullet on a pedestal, two blades trailing from it."""
    o = np.asarray(o, float)
    loft(p, [np.array([o + (w * np.cos(a), b + r * np.sin(a), -t) for a in np.linspace(0, 2 * np.pi, 17)[:-1]]) for t, b, w, r in ((-.05, .02, .002, .002), (-.02, .022, .014, .014), (.04, .020, .016, .016), (.14, .022, .008, .012), (.24, .035, .002, .005))], lk)
    for s in (-1, 1): prism(p, fillet([(0, 0), (-.10, .035), (-.20, .085), (-.17, .02), (-.06, -.012)], .006, 3), o + (s * .012, .025, .0), Zf, unit((s * .8, .6, 0)), .004, lk, .001)


def teeth_badge(p, P, lk=GOLD):
    prism(p, fillet([(0, -.055), (.045, 0), (.035, .05), (-.035, .05), (-.045, 0)], .008, 4), P, Xl, Yu, .008, lk, .002); text(p, "C", .05, P + (0, .005, .009), Xl, Yu, RED, .0006)


def yacht():
    """1971 Calloway land-yacht hardtop: the widest teeth Calloway ever cut, twin bullet lamps in the bumper ends, a two-metre bonnet, a padded formal roof with opera windows, skirts over the rear wheels."""
    L = 5.86
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .62, .50, .74, .02); grl(c, g, (-.62, .62, .50, .74), "teeth", CHR, .062, .012, .0, .05, .010)
        for x in (.82,): s = c.take(c.face(rr(x - .17, x + .15, .56, .70, .012), True, 1.5)); s.offset(-.004).hem(h, CHR, .035); s.offset(-.03).put(h, BLK)
        lamps(c, [(.76, .63, .066), (.92, .63, .066)], bz=.016)
        bumper(c.lone, c.tub, .40, .105, .07, .06, fine=f, style="box"); bumper(c.lone, c.tub, .42, .100, .06, .06, front=False, fine=f, style="box")
        for s_ in (-1, 1): P, n = c.tprobe.front(s_ * .86, .42); ball(h, P + (0, 0, .06), (.050, .050, .10), CHR, 24, 16, .8); round_lamp(h, P + (0, 0, .155), .028, Zf, look(LAMP, (1., .62, .1)), CHR, fine=f, deep=.03, bz=.006) if s_ > 0 else None   # the twin bullets
        s = c.take(c.face(rr(.30, .96, .58, .76, .01), False, 1.3)); [skin_lamp(h, s.cut(lambda P, A, a=a, b=b: np.minimum(P[:, 0] - a, b - P[:, 0])), lk, .04, CHR, .006, (1, .02), fine=f) for a, b, lk in ((.50, .97, TAIL), (.30, .497, REV))]
        c.side_line([(.30, .86), (5.70, .84)], .012, .008); c.side_line([(1.30, .32), (4.30, .32)], .030, .008)
        t = np.linspace(-.44, .44, 40); P, N = c.tprobe.line(c.tprobe.side, [(c.S["zr"] + a, .40 + .30 * np.sqrt(max(0, 1 - (a / .46) ** 2)) ** .8) for a in t], .0006); tube(h, P, .0024, BLK, 6)
    def after(c):
        c.fender_name("REGATTA")
        p = c.lone; f = c.fine; q = c.parts["hood"]; P, N = c.tprobe.line(c.tprobe.down, [(0, z) for z in np.linspace(c.z(.12), c.z(2.2), 30)]); tube(q, P, .006, CHR, 10); calloway_mascot(q, P[1] + (0, .02, 0))
        P, n = c.tprobe.front(0, .78); teeth_badge(p, P); script(p, c.tprobe, c.tprobe.back, (0, .82), "Calloway", .085, CHR); P, n = c.tprobe.back(0, .50); plate(p, P + n * .012, n, num="YCHT 71")
        mirror(c.parts["door"], c.tprobe, float(c.z(2.62)), .89, "round", CHR)
        P, n = c.probe.side(float(c.z(4.20)), 1.18); (teeth_badge(p, P + n * .004) if P is not None and False else None)
    return dict(slug="calloway-yacht", name="Regatta", maker="Calloway", year=1971, L=L, W=2.03, H=1.37, wb=3.22, foh=1.08, R=.370, rim=.190, tw=.215, trf=1.64, trr=1.63, clr=.15,
        body=dict(ends=(.04, 5.82), plan=[(.04, .96), (.9, .99), (2.0, 1), (4.6, 1), (5.82, .97)], rakef=[(0, .06), (.3, .0), (.7, .0), (1, .04)], raker=[(0, .04), (.3, 0), (.7, 0), (1, .03)], yb=[(.04, .36), (.6, .29), (1.3, .25), (4.6, .25), (5.2, .30), (5.82, .38)], ys=[(.04, .82), (.6, .86), (2.0, .875), (4.6, .87), (5.82, .85)], yc=[(.04, .79), (.6, .84), (2.0, .88), (2.4, .89), (4.6, .875), (5.82, .85)], tuck=[(0, .90), (.2, .97), (.5, 1), (.8, .99), (1, .93)], pt=4.0, soft=.022, corner=(.20, .22), sq=(3.6, 3.6)),
        ar=dict(r=.44, h=.10, p=2.4, y=.30), gh=dict(front=(2.30, 2.92), rear=(4.56, 3.98), hw=(.80, .66), plan=[(2.3, .90), (2.95, 1), (4.0, 1), (4.56, .93)], roof=[(2.3, 1.30), (3.0, 1.37), (3.9, 1.365), (4.5, 1.24)], crown=.03, corner=(.40, .44), sq=(2.6, 2.8), soft=.030, ws=(.99, .94, .02, .93), win=[dict(to="door", f=(2.56, 2.98), r=(3.80, 3.80), rad=.02, v1=.92)], back=(2.36, 2.30, .10, .88), pillar=.030, tw=.006),
        doors=[dict(name="door", y=(.25, .87, 1.33), f=(2.40, 2.40, 2.70), r=(3.78, 3.78, 3.78), handle=(3.60, .80, "pull"), sill=.08, framed=False)], hood=dict(d=(.10, 2.24), hw=[(.1, .70), (2.2, .78)], rad=.06), trunk=dict(d=4.56, hw=.70, y=.60, rad=.06),
        cab=dict(lea=(.42, .10, .12), two=(.50, .14, .16), hip=(-.42, .52), rear=-1.30, floor=.28, dash=.26, dashy=1.00, back=-1.4, w=.80, bench=True, sback=.62, seat="tuck", gauges="three", dface=GLOSS((.10, .08, .08)), wheel=(.40, .93, -.06), miry=1.24, mirz=-.02, shift="column", carpet=(.30, .06, .08), hx=.38), steer=dict(style="horn", r=.205, rim=GLOSS((.40, .10, .12)), mark="C"),
        engine=dict(kind="v8", d=1.30, y=.48, cov=GLOSS((.10, .10, .10))), radiator=(.32, .40, .78, .46), exhaust=dict(x=.52, y=.28, r=.030, tips=2), wheel=dict(style="disc", tread="rib", wall=WW(.04, .64), mark="C", marklk=GOLD), build=build, after=after)


def formal38():
    """1938 Calloway formal sedan: a tall prow of wide chrome teeth, twin bullet lamps riding the wing crowns, a blind rear quarter for privacy, sidemounts in painted covers and the first of the bullet mascots."""
    L = 5.56
    def build(c):
        h, f = c.half, c.fine; S = c.S; zf, zr = c.L2 - S["zf"], c.L2 - S["zr"]; BK = GLOSS((.03, .03, .035))
        rad_shell(c, .52, .26, .44, 1.10, CHR, mark="C", slats=False, crown=2.2, peak=.07)
        zg = float(c.z(.52)) + .016
        for x in np.arange(-.20, .2001, .05): box(c.lone, (x, .76 + .03 * (1 - abs(x) / .26), zg), (.011, .29 - .05 * abs(x) / .26, .012), CHR, None, .004)   # the wide teeth
        bonnet(c, .70, 1.94, .62, .64, .25, .46, 1.10, 1.17, PNT, 0, 2.4)
        fender(h, [(c.z(.02), .48), (c.z(.10), .70), (c.z(.36), .90), (c.z(zf), .955), (c.z(1.30), .90), (c.z(1.72), .64), (c.z(2.06), .42)], [.40, .38, .37, .38, .42, .58, .62], .93, .062, [.05, .09, .11, .11, .10, .05, .02], BK, f, BK, .6)
        fender(h, [(c.z(zr - .70), .42), (c.z(zr - .50), .62), (c.z(zr - .24), .86), (c.z(zr + .05), .92), (c.z(zr + .36), .84), (c.z(zr + .64), .56), (c.z(zr + .74), .42)], [.66, .65, .64, .64, .64, .63, .62], .95, .050, [.02, .05, .09, .14, .16, .14, .10], BK, f, BK, .6)
        runningboard(c, 2.06, zr - .70, .40, .62, .93)
        for s_ in (1,):   # the twin bullets: long chromed shells on the wing crowns, lamp faces forward
            P = np.array([.62, 1.00, float(c.z(.62))]); ball(h, P - (0, 0, .13), (.105, .105, .24), CHR, 40, 24); round_lamp(h, P + (0, 0, .005), .092, Zf, HEAD, CHR, fine=f, deep=.10, bz=.012, dome=.25); cyl(h, P - (0, .08, .14), P - (0, .16, .12), .022, CHR, 12)
        drum_lamp(h, (.66, .88, float(c.z(.20))), .032, Zf, CHR, .05, f, IND)
        for y in (.46,): x = np.linspace(-.92, .92, 33); loft(c.lone, [np.array([(a, y + b, c.L2 - .02 - .10 * (abs(a) / .92) ** 2.5 + e) for b, e in ((-.030, 0), (-.016, .012), (.016, .012), (.030, 0))]) for a in x], CHR, cap0=True, cap1=True, crease=30)
        loft(c.lone, [np.array([(a, .50 + b, -c.L2 + .02 + .06 * (abs(a) / .92) ** 2.5 - e) for b, e in ((-.028, 0), (-.014, .012), (.014, .012), (.028, 0))]) for a in np.linspace(-.92, .92, 33)], CHR, cap0=True, cap1=True, crease=30, flip=True)
        for s_ in (1,): P = np.array([.66, .80, -c.L2 + .40]); ball(h, P + (0, 0, .05), (.05, .05, .10), CHR, 24, 14); round_lamp(h, P - (0, 0, .04), .042, -Zf, TAIL, CHR, fine=f, deep=.05, bz=.006)   # bullet tail lamps on the wing tips
        c.side_line([(.60, 1.12), (4.60, 1.12)], .010, .006, CHR); c.side_line([(.60, .98), (2.0, .98)], .006, .004, CHR); c.side_line([(.60, .95), (2.0, .95)], .006, .004, CHR); c.side_line([(.60, .92), (2.0, .92)], .006, .004, CHR)   # speed lines on the bonnet sides
    def after(c):
        p = c.lone; f = c.fine; S = c.S; calloway_mascot(p, c.mascot + (0, -.01, .03))
        W = wheel("disc", S["R"], S["rim"], S["tw"], f, wall=WW(.07, .70)); 
        for s_ in (-1, 1):
            o = (s_ * .78, .95, float(c.z(1.64))); p.ext(W.moved(rot(Yu, -90) if s_ > 0 else rot(Yu, 90), o) if False else W.moved(rot(Zf, 0) @ rot(Yu, 90 * s_) if False else None if s_ > 0 else rot(Yu, 180), o))
            lathe(p, [(0, .095), (S["R"] * .82, .090), (S["R"] * .96, .06), (S["R"] * .99, .0), (S["R"] * .96, -.06), (S["R"] * .82, -.09), (0, -.095)], o, (s_, 0, 0), GLOSS((.03, .03, .035)), 40); cyl(p, np.array(o) + (s_ * .095, 0, 0), np.array(o) + (s_ * .110, 0, 0), .09, CHR, 32, bevel=.01); text(p, "C", .07, np.array(o) + (s_ * .111, 0, 0), (0, 0, -s_), Yu, GOLD, .002)
        for s_ in (1,): P, n = c.probe.side(float(c.z(4.05)), 1.42); (lathe(p, [(0, .0), (.045, .0), (.045, .006), (0, .01)], P, n, GOLD, 24), text(p, "C", .05, P + n * .011, unit(np.cross(Yu, n)), Yu, BK_ := GLOSS((.03, .03, .035)), .0008)) if P is not None else None   # the crest on the blind quarter
        script(p, c.tprobe, c.tprobe.back, (0, .95), "Calloway", .060, CHR); plate(p, (-.56, .62, -c.L2 + .08), -Zf, num="C 1938", w=.14, h=.06, bg=(.86, .82, .62), fg=(.10, .10, .12))
        o = np.array([0, .86, -c.L2 + .40]); box(p, o, (.48, .22, .16), GLOSS((.03, .03, .035)), None, .02); [box(p, o + (x, 0, -.002), (.016, .205, .144), tone((.30, .16, .08)), None, .003) for x in (-.25, .25)]
    return dict(slug="calloway-formal", name="Sovereign Eight", maker="Calloway", year=1938, L=L, W=1.98, H=1.72, wb=3.56, foh=.84, R=.395, rim=.205, tw=.175, trf=1.50, trr=1.54, clr=.22, frx=.38, fry=.53, beam=True,
        body=dict(ends=(1.94, 5.10), plan=[(1.94, .55), (2.18, .76), (2.8, .83), (4.2, .84), (5.10, .74)], rakef=[(0, 0), (1, 0)], raker=[(0, .26), (.3, .08), (.6, .01), (1, 0)], yb=[(1.94, .50), (5.10, .54)], ys=[(1.94, 1.10), (2.2, 1.12), (4.4, 1.12), (5.10, 1.08)], yc=[(1.94, 1.165), (2.2, 1.17), (4.6, 1.15), (5.10, 1.05)], tuck=[(0, .94), (.3, .985), (.6, 1), (1, .99)], pt=2.6, soft=.025, corner=(.06, .42), sq=(8., 2.8)),
        af=dict(cut=False), ar=dict(r=.43, h=.43), gh=dict(front=(2.24, 2.40), rear=(4.70, 4.44), hw=(.76, .66), plan=[(2.2, .96), (2.8, 1), (4.2, 1), (4.7, .94)], belt=[(2.2, 1.12), (4.7, 1.12)], roof=[(2.2, 1.66), (3.2, 1.72), (4.5, 1.66)], crown=.06, corner=(.14, .40), sq=(5., 3.0), soft=.05, bulge=.004, ws=(.92, .90, .10, .90), win=[dict(to="door_front", f=(2.48, 2.50), r=(3.06, 3.06), rad=.04, v0=.09, v1=.86), dict(to="door_rear", f=(3.14, 3.14), r=(3.70, 3.70), rad=.04, v0=.09, v1=.86)], back=(2.38, 2.38, .30, .70), pillar=.05, trim=CHR, tw=.006, beltr=.008, beltlk=CHR, liner=(.30, .27, .22)),
        doors=[dict(name="door_front", y=(.5, 1.12, 1.70), f=(2.38, 2.38, 2.42), r=(3.10, 3.10, 3.10), handle=(2.50, 1.04, "tee"), sill=.04, rad=.03, hang="rear"), dict(name="door_rear", y=(.5, 1.12, 1.70), f=(3.10, 3.10, 3.10), r=(3.82, 3.82, 3.82), handle=(3.70, 1.04, "tee"), sill=.04, rad=.03)],
        cab=dict(lea=(.30, .28, .26), two=(.40, .36, .30), hip=(-.30, .86), rear=-1.40, floor=.56, dash=.22, dashy=1.14, back=-2.10, w=.70, bench=True, sback=.52, seat="tuck", gauges="center", dstyle="flat", dface=GLOSS((.30, .18, .10)), dtop=(.30, .18, .10), wheel=(.36, 1.10, -.08), miry=1.58, mirz=.08, shift="floor", hx=.36, radio=False, tunnel=.0, carpet=(.16, .12, .10)), steer=dict(style="banjo", r=.220, tilt=36, mark="C"),
        engine=dict(kind="i8", d=1.36, y=.80, cov=GLOSS((.12, .12, .12)), under=1.07), radiator=(.20, .52, .96, .75), exhaust=dict(x=.42, y=.38, r=.024, tips=1), wheel=dict(style="disc", tread="rib", wall=WW(.07, .70), mark="C", marklk=GOLD), brake=("drum", BLK, RED), wipe=((.44, 100),), wl=.24, wy=.30, build=build, after=after)


def limo():
    """1989 Calloway stretch: the square body of its year cut and lengthened a metre and a half, stand-up teeth grille, twin bullet guards, a padded formal roof with opera lamps, a bar and a television in the back."""
    L = 7.42
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .36, .50, .80, .012); grl(c, g, (-.36, .36, .50, .80), "teeth", CHR, .040, .009, .0, .05, .010)
        s = c.take(c.face(rr(.44, .90, .58, .74, .008), True, 1.5)); s.offset(-.002).put(c.glass, GLS); s.offset(-.05).put(h, metal((.82, .83, .85), .08)); s.offset(-.004).hem(h, CHR, .03)   # flush square lamps
        s = c.take(c.face(rr(.44, .90, .52, .56, .006), True, 1.5)); skin_lamp(h, s, IND, .02, CHR, .003, fine=f)
        bumper(c.lone, c.tub, .40, .095, .06, .05, fine=f, style="box"); bumper(c.lone, c.tub, .42, .095, .05, .05, front=False, fine=f, style="box")
        for s_ in (-1, 1): P, n = c.tprobe.front(s_ * .34, .40); ball(h, P + (0, 0, .07), (.040, .042, .085), CHR, 24, 16, .8); ball(h, P + (0, 0, .15), (.022, .022, .022), BLK, 14, 10) if s_ > 0 else None   # the twin bullets, rubber-tipped now
        s = c.take(c.face(rr(.18, .92, .58, .82, .008), False, 1.3)); [skin_lamp(h, s.cut(lambda P, A, a=a, b=b: np.minimum(P[:, 0] - a, b - P[:, 0])), lk, .035, CHR, .005, (1, .016), fine=f) for a, b, lk in ((.40, .93, TAIL), (.18, .397, REV))]
        c.side_line([(.20, .78), (7.30, .78)], .010, .007); c.side_line([(.90, .33), (6.40, .33)], .045, .008)
        c.side_line([(1.20, .40), (6.20, .40)], .006, .004, CHR); c.side_line([(.30, .62), (7.30, .62)], .004, .003, GLOSS((.30, .30, .32)))   # rocker spear and a pinstripe
        for s_ in (1,): c.sign(None, "COACHWORK BY HALBROOK", .018, 4.90, .46, CHR, .0008)   # the stretch's coachbuilder
    def after(c):
        p = c.lone; f = c.fine; q = c.parts["hood"]; P, N = c.tprobe.line(c.tprobe.down, [(0, z) for z in np.linspace(c.z(.10), c.z(1.4), 20)]); tube(q, P, .005, CHR, 10)
        P, n = c.tprobe.front(0, .84); calloway_mascot(c.lone, P + (0, .02, -.08)); teeth_badge(p, c.tprobe.front(0, .70)[0] + (0, 0, .03) if False else np.array([0, .45, c.L2 + .02]))
        script(p, c.tprobe, c.tprobe.back, (.55, .86), "Calloway", .060, CHR); P, n = c.tprobe.back(0, .50); plate(p, P + n * .012, n, num="LIMO 89")
        mirror(c.parts["door_front"], c.tprobe, float(c.z(2.10)), .86, "modern", CHR)
        for d_ in (4.30, 5.70):   # opera lamps on the pillars
            for s_ in (1,): P, n = c.probe.side(float(c.z(d_)), 1.12); (box(p, P + n * .006, (.004, .022, .055), look(LAMP, (1., .85, .55)), None, .002), box(p, P + n * .003, (.005, .030, .065), CHR, None, .003)) if P is not None else None
        # the back room: a long bench across the back, a side bench, a bar with decanters, a little television
        zb = float(c.z(5.62)); box(p, (0, .55, zb), (.62, .10, .26), look(PLAIN, (.70, .62, .50), .6), None, .04); box(p, (0, .85, zb - .22), (.62, .22, .06), look(PLAIN, (.70, .62, .50), .6), None, .04)
        zs = float(c.z(4.6)); box(p, (.52, .55, zs), (.22, .10, .70), look(PLAIN, (.70, .62, .50), .6), None, .04); box(p, (.70, .85, zs), (.05, .22, .70), look(PLAIN, (.70, .62, .50), .6), None, .04)
        zr_ = float(c.z(3.20)); box(p, (0, .62, zr_), (.70, .26, .12), GLOSS((.18, .08, .04)), None, .01); box(p, (0, .885, zr_), (.70, .006, .12), metal((.80, .81, .83), .1), None, .002)
        for k, x in enumerate(np.linspace(-.40, .10, 4)): lathe(p, [(0, 0), (.035, 0), (.04, .06), (.03, .14), (.012, .16), (.012, .19), (.02, .20), (0, .21)], (x, .89, zr_), Yu, look(GLASS, (.85, .62, .30) if k % 2 else (.90, .92, .95)), 18)
        box(p, (.40, 1.00, zr_ - .04), (.16, .11, .07), GLOSS((.05, .05, .05)), None, .01); box(p, (.40, 1.00, zr_ - .111), (.13, .085, .002), look(EMIT, (.25, .35, .55)), None, .0)
        lathe(p, [(0, 0), (.045, 0), (.05, .02), (.05, .10), (0, .10)], (.30, .89, zr_ + .04), Yu, metal((.8, .8, .82), .1), 20); lathe(p, [(0, 0), (.04, 0), (.04, .20), (.015, .26), (.015, .30), (0, .30)], (.30, .91, zr_ + .04), Yu, GLOSS((.05, .20, .08)), 18)   # bucket and bottle
    return dict(slug="calloway-limo", name="Sovereign Stretch", maker="Calloway", year=1989, L=L, W=1.98, H=1.44, wb=4.98, foh=1.06, R=.355, rim=.190, tw=.205, trf=1.58, trr=1.57, clr=.15,
        body=dict(ends=(.02, 7.40), plan=[(.02, .97), (.5, .995), (1.0, 1), (6.8, 1), (7.40, .98)], rakef=[(0, .02), (.3, .0), (.7, .0), (1, .02)], raker=[(0, .03), (.3, 0), (.7, 0), (1, .02)], yb=[(.02, .30), (.6, .26), (1.3, .23), (6.4, .23), (7.0, .28), (7.40, .32)], ys=[(.02, .82), (.6, .86), (7.40, .86)], yc=[(.02, .80), (.6, .855), (1.6, .88), (7.40, .87)], tuck=[(0, .92), (.2, .97), (.5, 1), (.8, .99), (1, .94)], pt=6.0, soft=.012, corner=(.08, .10), sq=(6., 6.)),
        ar=dict(r=.43, h=.42), gh=dict(front=(1.92, 2.48), rear=(6.66, 6.40), hw=(.81, .70), plan=[(1.9, .92), (2.5, 1), (6.4, 1), (6.66, .95)], roof=[(1.9, 1.38), (2.6, 1.44), (6.3, 1.44), (6.6, 1.38)], crown=.025, corner=(.20, .22), sq=(4.0, 4.0), soft=.018, ws=(.99, .94, .03, .93), win=[dict(to="door_front", f=(2.18, 2.50), r=(3.20, 3.20), rad=.01), dict(f=(3.34, 3.34), r=(4.20, 4.20), rad=.01), dict(to="door_rear", f=(4.92, 4.92), r=(5.60, 5.60), rad=.01)], back=(2.40, 2.40, .14, .80), pillar=.030, trim=CHR, tw=.006),
        doors=[dict(name="door_front", y=(.20, .86, 1.40), f=(2.10, 2.10, 2.40), r=(3.24, 3.24, 3.24), handle=(3.08, .80, "pull"), sill=.08), dict(name="door_rear", y=(.20, .86, 1.42), f=(4.86, 4.86, 4.86), r=(5.66, 5.66, 5.66), handle=(5.50, .80, "pull"), sill=.08, hang="front")], hood=dict(d=(.08, 1.88), hw=[(.1, .66), (1.9, .74)], rad=.04), trunk=dict(d=6.70, hw=.70, y=.60, rad=.04),
        cab=dict(lea=(.70, .62, .50), hip=(-.28, .52), rear=None, floor=.26, dash=.30, dashy=1.00, back=-1.3, w=.80, bench=True, sback=.60, seat="tuck", gauges="digital", dface=GLOSS((.06, .06, .06)), wheel=(.40, .94, -.02), miry=1.30, mirz=.02, shift="column", carpet=(.40, .36, .30), hx=.38), steer=dict(style="horn", r=.200, rim=GLOSS((.70, .62, .50)), mark="C"),
        engine=dict(kind="v8", d=1.12, y=.48, cov=GLOSS((.10, .10, .10))), radiator=(.32, .40, .78, .46), exhaust=dict(x=.50, y=.26, r=.030, tips=2), wheel=dict(style="wire", tread="rib", spokes=72, hub=.05, rimlk=CHR, face=CHR, wall=WW(.025, .62), mark="C", marklk=GOLD), build=build, after=after)


def halden_scoop(c, d0, d1, w, ht, lk=PNT):
    """A Halden bonnet scoop: rises out of the bonnet towards the screen, open at the back or front."""
    p = c.parts["hood"]; z0, z1 = float(c.z(d1)), float(c.z(d0)); zz = np.linspace(z0, z1, 24); t = np.linspace(0, 1, 24); hh = ht * sstep(-.05, .8, t); R = []
    for z, hk in zip(zz, hh): a = np.linspace(0, np.pi, 29); R.append(np.c_[w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .35, float(c.yc(z)) - .015 + (hk + .015) * np.abs(np.sin(a)) ** .35, np.full(29, z)])
    loft(p, R, lk, closed=False); loft(p, [r * (.94, 1, 1) - (0, .010, 0) for r in R], BLK, closed=False, flip=True); tube(p, R[-1], .008, lk, 8)
    return R


def brawler87():
    """1987 Halden Brawler SX: the square fastback, its full-width black grille with the square lamps sunk in it, an offset bonnet scoop, a lace of tape stripes along the rockers, a glass hatch with a lip spoiler."""
    L = 4.62
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .80, .46, .63, .01); c.opening(g, depth=.06, tr=.004, trim=BLK)
        grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .006, (-.80, .80, .46, .63), "bars", BLK, .03, .03, .030, .006, f)
        for x in (.63,): P, n = c.tprobe.front(x, .545); box(h, P - (0, 0, .03), (.13, .055, .012), metal((.82, .83, .85), .08), None, .004); box(h, P - (0, 0, .018), (.12, .048, .004), look(LAMP, (1, 1, .97)), None, .002)   # square lamps sunk in the black
        s = c.take(c.face(rr(.62, .84, .38, .42, .006), True, 1.5)); skin_lamp(h, s, IND, .02, BLK, .003, fine=f)
        bumper(c.lone, c.tub, .33, .110, .05, .05, fine=f, style="box", lk=BLK); bumper(c.lone, c.tub, .34, .110, .05, .05, front=False, fine=f, style="box", lk=BLK)
        s = c.take(c.face(rr(-.86, .86, .60, .74, .006), False, 1.3)); [skin_lamp(h, s.cut(lambda P, A, a=a, b=b: np.minimum(P[:, 0] - a, b - P[:, 0])), lk, .035, BLK, .004, (1, .02), fine=f) for a, b, lk in ((.30, .87, TAIL), (.12, .297, REV), (-.12, .117, BLK))]   # one bar of tail lamps across the back, the make's racetrack
    def after(c):
        p = c.lone; f = c.fine; halden_scoop(c, .55, 1.20, .16, .055)
        P, n = c.tprobe.front(0, .66); text(p, "HALDEN", .040, P + n * .004, Xl, Yu, CHR, .002); P, n = c.tprobe.back(0, .68); text(p, "BRAWLER SX", .036, P + n * .004, -Xl, Yu, CHR, .002); plate(p, c.tprobe.back(0, .48)[0] + (0, 0, -.012), -Zf, num="SX 87")
        mirror(c.parts["door"], c.tprobe, float(c.z(1.82)), .90, "modern", BLK)
        q = [c.tprobe.down(x, -c.L2 + .12) for x in np.linspace(-.66, .66, 21)]; q = [a for a, b in q if a is not None]   # lip spoiler along the tail's top edge
        loft(p, [np.array([a + (0, .0, .04), a + (0, .045, -.03), a + (0, .052, -.07), a + (0, .0, -.05)]) for a in q], PNT, closed=True, cap0=True, cap1=True)
        c.sign("door", "SX", .060, 2.50, .56, GLOSS((.80, .10, .08)))
    lace = lambda P, c: np.minimum.reduce([.018 - np.abs(P[:, 1] - .36), np.abs(P[:, 0]) - .70])
    lace2 = lambda P, c: np.minimum.reduce([.008 - np.abs(P[:, 1] - .40), np.abs(P[:, 0]) - .70])
    return dict(slug="halden-brawler-87", name="Brawler SX", maker="Halden", year=1987, L=L, W=1.78, H=1.32, wb=2.56, foh=.96, R=.315, rim=.190, tw=.215, trf=1.50, trr=1.50, clr=.13, tint=[(lambda P, c: np.maximum(lace(P, c), lace2(P, c)), GLOSS((.80, .10, .08)))],
        body=dict(ends=(.04, 4.58), plan=[(.04, .97), (.6, 1), (3.8, 1), (4.58, .985)], rakef=[(0, .10), (.4, .02), (.7, 0), (1, .02)], raker=[(0, .03), (.4, 0), (.7, 0), (1, .01)], yb=[(.04, .30), (.5, .24), (1.2, .20), (3.5, .20), (4.1, .26), (4.58, .30)], ys=[(.04, .66), (.6, .74), (1.6, .80), (3.4, .82), (4.58, .80)], yc=[(.04, .64), (.6, .74), (1.6, .82), (3.8, .84), (4.58, .82)], tuck=[(0, .92), (.25, .98), (.5, 1), (.85, .99), (1, .95)], pt=5.0, soft=.012, corner=(.10, .12), sq=(6., 6.)),
        ar=dict(r=.38, h=.36, flare=(.008, .03)), gh=dict(front=(1.50, 2.10), rear=(4.44, 3.42), hw=(.74, .60), plan=[(1.6, .94), (2.3, 1), (3.3, 1), (4.4, .93)], roof=[(1.5, 1.22), (2.2, 1.32), (3.4, 1.30), (4.44, .98)], crown=.02, corner=(.14, .16), sq=(5., 5.), soft=.012, ws=(.99, .95, .03, .93), win=[dict(to="door", f=(1.84, 2.18), r=(2.88, 2.88), rad=.01), dict(f=(2.94, 2.94), r=(3.76, 3.40), rad=.01)], back=(2.42, 2.40, .04, .92), pillar=.040, trim=BLK, tw=.006),
        doors=[dict(name="door", y=(.22, .82, 1.30), f=(1.62, 1.62, 2.10), r=(2.92, 2.92, 2.90), handle=(2.80, .76, "flap", BLK), sill=.06)], hood=dict(d=(.10, 1.46), hw=[(.1, .74), (1.5, .76)], rad=.02),
        cab=dict(lea=(.20, .20, .22), two=(.60, .10, .08), hip=(-.30, .40), rear=-.95, floor=.22, dash=.30, dashy=.88, back=-1.2, w=.70, sw=.24, sback=.62, seat="bolster", headrest=True, gauges="digital", dstyle="modern", dface=GLOSS((.06, .06, .065)), wheel=(.36, .86, -.04), miry=1.16, mirz=.02, hx=.36, knob=BLK, clutch=True), steer=dict(style="spoke3", r=.180, rim=tone((.06, .06, .065)), mark="H"),
        engine=dict(kind="v8", d=.96, y=.40, cov=GLOSS((.10, .10, .10))), radiator=(.30, .30, .58, .40), exhaust=dict(x=.40, y=.22, r=.032, tips=2), susp="coil", wheel=dict(style="turbine", tread="block", face=ALU, rimlk=ALU), brake=("disc", IRON, RED), build=build, after=after)


def lakeshore58():
    """1958 Halden Lakeshore hardtop: four lamps sunk in one full-width black grille, a chrome-lipped scoop on the bonnet, canted fins, a coved flank laced with a contrasting stripe, and no B-pillar at all."""
    L = 5.38
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .90, .50, .74, .03); c.opening(g, depth=.09, tr=.010, trim=CHR)
        grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .008, (-.90, .90, .50, .74), "egg", GLOSS((.04, .04, .045)), .05, .05, .036, .005, f)
        for x in (.80, .63): P, n = c.tprobe.front(x, .62); round_lamp(h, P - (0, 0, .055), .068, Zf, HEAD, CHR, fine=f, deep=.08, bz=.014)   # four lamps, sunk in the black
        bumper(c.lone, c.tub, .40, .075, .06, .05, fine=f); bumper(c.lone, c.tub, .42, .070, .05, .05, front=False, fine=f, style="double")
        for s_ in (1,): P, n = c.tprobe.front(.48, .40); round_lamp(h, P + (0, 0, .03), .030, Zf, IND, CHR, fine=f, deep=.03)
        for k in range(2): P, n = c.tprobe.back(.84, .66 + .10 * k); (round_lamp(h, P - (0, 0, .03), .048, -Zf, TAIL, CHR, fine=f, deep=.05, bz=.012) if P is not None else None)
        g2 = rr(-1, .66, .52, .62, .02); c.opening(g2, False, .04, BLK); [box(c.lone, c.tprobe.back(x, .57)[0] + (0, 0, .012), (.20, .006, .006), CHR, None, .002) for x in (0,) if c.tprobe.back(x, .57)[0] is not None]
        c.side_line([(.40, .82), (5.25, .84)], .010, .007)
        # the cove: a recessed panel from the door to the tail, chrome-edged, filled with the stripe colour
        c.side_line([(2.2, .66), (3.2, .60), (5.20, .60)], .008, .006); c.side_line([(2.2, .66), (3.2, .74), (5.20, .74)], .008, .006)
    def after(c):
        c.fender_name("LAKESHORE")
        p = c.lone; f = c.fine; R = halden_scoop(c, .30, .95, .22, .050, PNT); m = R[-1]; [box(c.parts["hood"], (x, float(m[:, 1].max()) - .028, float(c.z(.30)) + .01), (.006, .020, .008), CHR, None, .002) for x in np.linspace(-.16, .16, 9)]
        P, n = c.tprobe.front(0, .78); text(p, "HALDEN", .046, P + n * .004, Xl, Yu, CHR, .003); script(p, c.tprobe, c.tprobe.back, (0, .78), "Lakeshore", .070, CHR); P, n = c.tprobe.back(0, .46); plate(p, P + n * .02, n, num="LKS 58")
        mirror(c.parts["door"], c.tprobe, float(c.z(2.20)), .86, "round", CHR)
        for d_ in (2.60, 2.90): P, n = c.tprobe.side(float(c.z(d_)), .70); (lathe(p, [(0, 0), (.018, 0), (.018, .004), (0, .007)], P, n, CHR, 16) if P is not None else None)
    cove = lambda P, c: np.minimum.reduce([.062 - np.abs(P[:, 1] - (.67 - .06 * np.clip((c.L2 - P[:, 2] - 2.2) / 1.0, 0, 1) * 0)), (c.L2 - P[:, 2]) - 2.25 - .3 * np.abs(P[:, 1] - .67) / .07, np.abs(P[:, 0]) - .70])
    return dict(slug="halden-lakeshore-58", name="Lakeshore", maker="Halden", year=1958, L=L, W=2.00, H=1.42, wb=3.02, foh=.94, R=.355, rim=.190, tw=.200, trf=1.53, trr=1.52, clr=.16, tint=[(cove, GLOSS((.92, .90, .84)))],
        body=dict(ends=(.08, 5.30), plan=[(.08, .95), (.9, .985), (2.6, 1), (4.4, .99), (5.30, .94)], rakef=[(0, .12), (.4, .02), (.75, 0), (1, .04)], raker=[(0, .08), (.35, .0), (.7, .01), (1, .02)], yb=[(.08, .32), (.6, .25), (1.4, .22), (3.9, .22), (4.7, .28), (5.30, .36)], ys=[(.08, .80), (.9, .85), (1.9, .865), (3.3, .865), (4.4, .89), (5.30, .90)], yc=[(.08, .78), (.8, .84), (1.7, .88), (2.0, .885), (4.4, .88), (5.0, .83), (5.30, .76)], tuck=[(0, .92), (.2, .975), (.5, 1), (.78, .985), (1, .95)], pt=4.6, soft=.022, bump=fin_tail(.10, 3.6, .060), corner=(.28, .22), sq=(3.8, 4.0)),
        ar=dict(r=.41, h=.40), gh=dict(front=(1.86, 2.32), rear=(4.10, 3.52), hw=(.80, .64), plan=[(1.8, .95), (2.4, 1), (3.5, 1), (4.1, .96)], roof=[(1.8, 1.36), (2.5, 1.42), (3.4, 1.41), (4.1, 1.30)], crown=.035, corner=(.34, .28), sq=(3.0, 3.4), soft=.030, ws=(1.03, .96, .04, .93), win=[dict(to="door", f=(2.10, 2.42), r=(3.22, 3.22), rad=.02), dict(f=(3.28, 3.28), r=(3.66, 3.50), rad=.03)], back=(2.30, 2.22, .06, .90), pillar=.025, trim=CHR, tw=.006),
        doors=[dict(name="door", y=(.22, .86, 1.40), f=(2.00, 2.00, 2.32), r=(3.26, 3.26, 3.24), handle=(3.10, .80, "push"), sill=.075, framed=False)], hood=dict(d=(.12, 1.82), hw=[(.1, .70), (1.8, .74)], rad=.05), trunk=dict(d=4.20, hw=.68, y=.62, rad=.05),
        cab=dict(lea=(.92, .90, .84), two=(.10, .10, .11), hip=(-.10, .48), rear=-.98, floor=.26, dash=.66, dashy=.88, back=-1.3, w=.80, bench=True, seat="pleat", gauges="strip", dface=GLOSS((.12, .12, .13)), dtop=(.12, .12, .13), wheel=(.40, .88, .34), shift="column", clutch=False, carpet=(.12, .12, .13), hx=.39, miry=1.26, mirz=.48), steer=dict(style="horn", r=.205, rim=GLOSS((.92, .90, .84)), mark="H"),
        engine=dict(kind="v8", d=1.12, y=.42, cov=GLOSS((.62, .06, .05))), radiator=(.34, .38, .74, .42), exhaust=dict(x=.58, y=.28, r=.030, tips=2), wheel=dict(style="dog", tread="rib", wall=WW(.06, .55), mark="H"), build=build, after=after)


def brawler09():
    """2009 Halden Brawler: the 1969 car's return, all its cues bigger: a full-width black grille with projector lamps sunk at its ends, a power bulge with a scoop, twin lace stripes nose to tail, a racetrack ring of tail lamps."""
    L = 5.04
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .82, .54, .74, .02); c.opening(g, depth=.07, tr=.006, trim=BLK)
        grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .006, (-.82, .82, .54, .74), "mesh", GLOSS((.03, .03, .035)), .03, .03, .022, .004, f)
        for x in (.70,): P, n = c.tprobe.front(x, .64); lathe(h, [(0, -.06), (.052, -.06), (.060, -.02), (.062, .0)], P - (0, 0, .04), Zf, metal((.30, .30, .32), .2), 32); round_lamp(h, P - (0, 0, .036), .046, Zf, HEAD, BLK, fine=f, deep=.05, bz=.006); tube(h, [P + (-.07 + .14 * t, -.068, -.03) for t in np.linspace(0, 1, 12)], .004, look(LAMP, (1, 1, 1)), 6)   # projector, LED brow
        s = c.take(c.face(rr(-.70, .70, .30, .44, .02), True, 1.6)); s.offset(-.05).put(h, BLK); s.offset(-.004).hem(h, BLK, .03)   # lower intake
        s = c.take(c.face(rr(-.84, .84, .66, .80, .02), False, 1.3)); r_ = s.cut(lambda P, A: np.maximum(np.abs(P[:, 0]) - .80, np.abs(P[:, 1] - .73) - .055)); skin_lamp(h, s, TAIL, .04, BLK, .004, (1, .016), fine=f)   # the racetrack ring
        c.side_line([(.30, .32), (4.80, .32)], .012, .006, BLK)
    def after(c):
        p = c.lone; f = c.fine; halden_scoop(c, .38, 1.10, .24, .060)
        P, n = c.tprobe.front(0, .64); text(p, "HALDEN", .050, P + n * .002 - (0, 0, .06), Xl, Yu, CHR, .003); P, n = c.tprobe.back(0, .60); text(p, "BRAWLER", .060, P + n * .004, -Xl, Yu, CHR, .002); plate(p, c.tprobe.back(0, .46)[0] + (0, 0, -.012), -Zf, num="BRWL 09")
        mirror(c.parts["door"], c.tprobe, float(c.z(1.92)), .96, "modern", PNT)
        q = [c.tprobe.down(x, -c.L2 + .10) for x in np.linspace(-.70, .70, 21)]; q = [a for a, b in q if a is not None]; loft(p, [np.array([a + (0, .0, .05), a + (0, .035, -.02), a + (0, .040, -.06), a + (0, .0, -.04)]) for a in q], PNT, closed=True, cap0=True, cap1=True)
        c.sign("door", "440", .070, 2.60, .58, GLOSS((.92, .90, .86)))
    lace = lambda P, c: np.minimum(.075 - np.abs(np.abs(P[:, 0]) - .16), (P[:, 1] - .60))
    return dict(slug="halden-brawler-09", name="Brawler 440", maker="Halden", year=2009, L=L, W=1.92, H=1.44, wb=3.05, foh=.96, R=.350, rim=.255, tw=.255, trf=1.60, trr=1.62, clr=.13, tint=[(lambda P, c: lace(P, c) - .0, GLOSS((.92, .90, .86)))],
        body=dict(ends=(.04, 5.00), plan=[(.04, .96), (.6, .995), (1.3, 1), (3.4, .985), (4.2, 1), (5.00, .97)], rakef=[(0, .03), (.4, .0), (.7, 0), (1, .02)], raker=[(0, .06), (.35, .0), (.7, 0), (1, .02)], yb=[(.04, .30), (.6, .24), (1.3, .21), (3.9, .21), (4.5, .27), (5.00, .32)], ys=[(.04, .80), (.6, .88), (1.6, .92), (3.2, .91), (4.2, .95), (5.00, .93)], yc=[(.04, .78), (.6, .88), (1.6, .94), (3.4, .96), (5.00, .92)], tuck=[(0, .90), (.25, .975), (.5, 1), (.8, .985), (1, .93)], pt=4.5, soft=.018, corner=(.16, .18), sq=(4.6, 4.6)),
        ar=dict(r=.43, h=.42, flare=(.020, .06)), af=dict(r=.43, h=.42, flare=(.012, .05)), gh=dict(front=(1.76, 2.36), rear=(4.30, 3.58), hw=(.76, .60), plan=[(1.8, .94), (2.5, 1), (3.4, 1), (4.2, .92)], roof=[(1.76, 1.30), (2.4, 1.44), (3.5, 1.42), (4.3, 1.10)], crown=.035, corner=(.20, .24), sq=(4.0, 4.0), soft=.022, ws=(.99, .95, .03, .93), win=[dict(to="door", f=(2.04, 2.42), r=(3.40, 3.36), rad=.02)], back=(2.38, 2.34, .06, .90), pillar=.035, trim=BLK, tw=.005),
        doors=[dict(name="door", y=(.22, .92, 1.42), f=(1.88, 1.88, 2.34), r=(3.46, 3.46, 3.40), handle=(3.24, .86, "pull", PNT), sill=.07, framed=False)], hood=dict(d=(.10, 1.72), hw=[(.1, .70), (1.8, .76)], rad=.03), trunk=dict(d=4.24, hw=.66, y=.70, rad=.03),
        cab=dict(era="modern", trim=1, trim2=1, thread=(.70, .69, .66), dtop=(.085, .085, .088), dlow=(.13, .13, .135), stack=(.08, .08, .085), gsur=(.20, .20, .205), sheen=.35, decor=metal((.30, .30, .32), .30), lea=(.12, .115, .11), two=(.36, .13, .12), hip=(-.30, .44), rear=-1.0, floor=.22, dash=.36, dashy=.92, back=-1.3, w=.74, sw=.25, sback=.64, seat="bolster", headrest=True, gauges="two", dstyle="modern", dface=GLOSS((.10, .10, .105)), wheel=(.38, .90, .00), miry=1.24, mirz=.04, hx=.38, knob=ALU, clutch=True), steer=dict(style="spoke3", r=.185, rim=look(PLAIN, (.10, .098, .095), 5.0, -1.), spk=BRUSH, seam=(.62, .14, .11), mark="H"),
        engine=dict(kind="v8", d=.90, y=.46, cov=GLOSS((.62, .06, .05)), cover_top=dict(name="HALDEN", size="440 V8")), radiator=(.32, .36, .70, .40), exhaust=dict(x=.48, y=.24, r=.034, tips=2), susp="coil", wheel=dict(style="mag5", tread="block", n=5, face=GLOSS((.10, .10, .11)), rimlk=ALU), brake=("disc", IRON, GLOSS((.62, .06, .05))), build=build, after=after)


def kessick_pod(h, c, x, y, r, lk=TAIL, f=True):
    """Kessick's jet pod: a chrome nacelle with a lamp at the end, since 1949."""
    P, n = c.tprobe.back(x, y)
    if P is None: return
    lathe(h, [(r + .020, -.10), (r + .022, .02), (r + .016, .05), (r + .004, .055), (r, .030)][::-1], P, -Zf, CHR, 48); round_lamp(h, P - (0, 0, .034), r, -Zf, lk, CHR, fine=f, deep=.03, dome=.9)


def woodie():
    """1949 Kessick Shoreline wagon: twin lamps a side in the first full-width front, the jet pods already on the tail, a waterline strip of chrome, and a body of ash framing round mahogany panels."""
    L = 5.24; ASH = look(PLAIN, (.70, .52, .30), .45); MAH = look(PLAIN, (.36, .16, .08), .35)
    def build(c):
        h, f = c.half, c.fine; g = ov(0, .60, .58, .14, 2.6); grl(c, g, (-.58, .58, .46, .74), "bars", CHR, .045, .010, .015, .045, .010)
        lamps(c, [(.80, .82, .070), (.80, .68, .060)], bz=.020)   # the twin lamps, stacked in the wing
        bumper(c.lone, c.tub, .44, .075, .07, .05, fine=f); bumper(c.lone, c.tub, .46, .075, .05, .05, front=False, fine=f)
        for x in (.36, -.36): ball(h, c.tprobe.front(x, .48)[0] + (0, 0, .09), (.045, .050, .08), CHR, 22, 14, .8)
        kessick_pod(h, c, .80, .80, .046, TAIL, f)
        c.side_line([(.35, .64), (2.04, .64)], .012, .008); c.side_line([(5.06, .64), (5.12, .64)], .012, .008)   # the waterline, ahead of the wood
        c.side_line([(2.04, .672), (5.08, .672)], .024, .012, look(PLAIN, (.70, .52, .30), .45)); c.side_line([(2.04, .972), (5.08, .972)], .024, .012, look(PLAIN, (.70, .52, .30), .45))   # ash rails
        c.side_line([(1.30, .31), (4.10, .31)], .020, .008, CHR)
    def after(c):
        p = c.lone; f = c.fine; pr = c.tprobe
        q = c.parts["hood"]; P, N = pr.line(pr.down, [(0, z) for z in np.linspace(c.z(.12), c.z(1.5), 22)]); tube(q, P, .007, CHR, 10); ball(q, P[0] + (0, .02, .02), (.02, .03, .08), CHR, 18, 10)
        P, n = pr.front(0, .80); lathe(p, [(.05, 0), (.05, .006), (.042, .010), (0, .011)], P, n, GOLD, 40); text(p, "K", .055, P + n * .0112, Xl, Yu, BLK, .0006)
        # ash framing: rails along the belt and over the waterline, posts at each door edge and corner, diagonal braces in the rear panel
        d0, d1 = 2.06, 5.06; yb_, yt_ = .66, .98
        for d, own in ((d0 + .025, "door_front"), (2.955, "door_front"), (3.008, "door_rear"), (4.52, None), (d1, None)):   # the posts at the door edges are the doors' own frames
            for side in ((1,) if own else (1, -1)):
                q, m = pr.line(pr.side, [(float(c.z(d)), y) for y in np.linspace(yb_, yt_, 12)], .006); (sweep(c.parts[own] if own else p, q * (side, 1, 1), m * (side, 1, 1), [(0, -.024), (.010, -.020), (.012, 0), (.010, .020), (0, .024)], ASH, up=Zf) if len(q) > 3 else None)
        q, m = pr.line(pr.back, [(x, .70) for x in np.linspace(-.80, .80, 30)], .006); (sweep(p, q, m, [(0, -.02), (.012, -.016), (.014, 0), (.012, .016), (0, .02)], ASH, up=Yu) if len(q) > 3 else None)
        script(p, pr, pr.back, (0, .86), "Shoreline", .060, CHR); P, n = pr.back(0, .55); plate(p, P + n * .015, n, num="SHR 49")
        mirror(c.parts["door_front"], pr, float(c.z(2.12)), .98, "round", CHR)
        for k in range(3): box(p, (0, float(c.S["H"]) + .012, float(c.z(2.7 + .7 * k))), (.62, .010, .012), ASH, None, .004)   # roof rails, slatted
        for s_ in (-1, 1): box(p, (s_ * .62, float(c.S["H"]) + .03, float(c.z(3.4))), (.014, .02, 1.05), CHR, None, .006)
    wood = lambda P, c: np.minimum.reduce([(c.L2 - P[:, 2]) - 2.05, P[:, 1] - .65, .99 - P[:, 1], np.abs(P[:, 0]) - .55])
    return dict(slug="kessick-woodie", name="Shoreline", maker="Kessick Motor Works", year=1949, L=L, W=1.94, H=1.62, wb=3.02, foh=.86, R=.375, rim=.190, tw=.185, trf=1.48, trr=1.50, clr=.19, tint=[(wood, look(PLAIN, (.36, .16, .08), .35))],
        body=dict(ends=(.10, 5.14), plan=[(.1, .90), (.8, .975), (2.0, 1), (4.6, .99), (5.14, .93)], rakef=[(0, .16), (.4, .03), (.75, 0), (1, .04)], raker=[(0, .06), (.4, .01), (.7, 0), (1, .02)], yb=[(.1, .38), (.6, .30), (1.3, .27), (4.2, .27), (4.7, .32), (5.14, .40)], ys=[(.1, .86), (.9, .94), (1.8, .97), (5.14, .99)], yc=[(.1, .84), (.8, .95), (1.6, 1.00), (2.0, 1.01), (5.14, 1.00)], tuck=[(0, .92), (.2, .97), (.5, 1), (.78, .99), (1, .95)], pt=3.0, soft=.040, corner=(.40, .20), sq=(2.6, 4.0)),
        ar=dict(r=.42, h=.41), gh=dict(front=(1.98, 2.34), rear=(5.10, 5.04), hw=(.80, .76), plan=[(2.0, .94), (2.5, 1), (5.1, .98)], belt=[(1.9, 1.00), (5.1, 1.00)], roof=[(1.9, 1.54), (2.6, 1.62), (5.0, 1.60)], crown=.05, corner=(.30, .12), sq=(2.8, 5.), soft=.040, ws=(.96, .92, .06, .90), win=[dict(to="door_front", f=(2.18, 2.42), r=(2.94, 2.94), rad=.03), dict(to="door_rear", f=(3.02, 3.02), r=(3.82, 3.82), rad=.03), dict(f=(3.92, 3.92), r=(4.96, 4.94), rad=.04)], back=(2.40, 2.40, .10, .82), pillar=.05, trim=CHR, tw=.006, liner=(.70, .52, .30)),
        doors=four(2.04, 0, 2.98, (3.40, 3.86), 1.00, 1.60, .90, "lever"), hood=dict(d=(.14, 1.92), hw=[(.1, .50), (1.9, .68)], rad=.08),
        cab=dict(lea=(.62, .20, .12), two=(.86, .80, .70), hip=(-.06, .56), rear=-1.05, floor=.30, dash=.50, dashy=1.02, back=-1.9, w=.78, bench=True, seat="pleat", gauges="one", dface=GLOSS((.36, .16, .08)), wheel=(.40, .96, .18), miry=1.46, mirz=.24, shift="column", clutch=True, carpet=(.12, .10, .08), hx=.39), steer=dict(style="horn", r=.215, rim=GLOSS((.86, .80, .70)), mark="K"),
        engine=dict(kind="i6", d=1.10, y=.52, cov=GLOSS((.20, .26, .34))), radiator=(.30, .44, .88, .44), exhaust=dict(x=.50, y=.32, r=.026, tips=1), wheel=dict(style="dog", tread="rib", wall=WW(.08, .62), mark="K"), build=build, after=after)


def camper73():
    """1973 Kessick Wayfarer camper: Kessick's pickup with twin lamps a side and its slide-in camper, bunk over the cab, jet pods on the camper's corners, the waterline strip carried round the box."""
    L = 5.46
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .56, .62, .86, .03); grl(c, g, (-.56, .56, .62, .86), "bars", CHR, .040, .010, .02, .04, .010)
        lamps(c, [(.80, .80, .072), (.65, .80, .072)], bz=.016)
        s = c.take(c.face(rr(.62, .88, .62, .68, .01), True, 1.5)); skin_lamp(h, s, IND, .02, CHR, .004, fine=f)
        bumper(c.lone, c.tub, .50, .080, .06, .04, fine=f, style="box"); bumper(c.lone, c.tub, .50, .080, .05, .04, front=False, fine=f, style="box")
        c.side_line([(.22, .74), (5.30, .74)], .012, .008)
    def after(c):
        p = c.lone; f = c.fine; L2 = c.L2; WH = look(PLAIN, (.93, .92, .88), .35); TQ = GLOSS((.10, .45, .45)); GL_ = look(GLASS, (.10, .12, .13))
        P, n = c.tprobe.front(0, .90); text(p, "KESSICK", .052, P + n * .004, Xl, Yu, CHR, .002); plate(p, c.tprobe.back(0, .58)[0] + (0, 0, -.012), -Zf, num="WAY 73") if c.tprobe.back(0, .58)[0] is not None else None
        mirror(c.parts["door"], c.tprobe, float(c.z(1.62)), 1.10, "truck", CHR)
        # the camper: a box on the bed rails, a bunk out over the cab, rounded corners
        zf_, zr_ = float(c.z(1.52)), float(c.z(5.62)); zc = float(c.z(2.86)); y0, y1, yk = 1.06, 2.74, 1.86; xw = .98
        box(p, (0, (y0 + y1) / 2, (zc + zr_) / 2), (xw, (y1 - y0) / 2, (zc - zr_) / 2), WH, None, .07)
        box(p, (0, (yk + y1) / 2, (zf_ + zc) / 2 + .03), (xw, (y1 - yk) / 2, (zf_ - zc) / 2 + .03), WH, None, .10)
        for s_ in (-1, 1):
            x = s_ * (xw + .002)
            for yy, th, lk in ((1.36, .045, TQ), (1.44, .016, look(PLAIN, (.95, .55, .10))), (1.25, .010, CHR)): box(p, (x, yy, (zc + zr_) / 2), (.003, th, (zc - zr_) / 2 - .08), lk, None, .0)   # stripes and the waterline
            for zz, w_ in ((float(c.z(3.55)), .38), (float(c.z(4.75)), .30)): box(p, (x, 1.98, zz), (.004, .20, w_), CHR, None, .012); box(p, (x + s_ * .002, 1.98, zz), (.004, .18, w_ - .02), GL_, None, .010)
            for dd in (4.12, 5.22):   # the aluminium skin's seams, rivets each side
                zz = float(c.z(dd)); box(p, (x, (y0 + y1) / 2 + .02, zz), (.0035, (y1 - y0) / 2 - .10, .0025), look(PLAIN, (.22, .22, .22)), None, .0)
                for yy in np.arange(y0 + .14, y1 - .10, .085):
                    for dz in (-.02, .02): lathe(p, [(.0055, 0), (.005, .002), (.003, .0035), (0, .004)], (x, yy, zz + dz), (s_, 0, 0), ALU, 8)
            box(p, (x, y1 - .05, (zc + zr_) / 2), (.008, .010, (zc - zr_) / 2 - .02), ALU, None, .003)   # drip rail
            for dd, col in ((3.00, (1., .55, .08)), (5.50, (1., .10, .06))): box(p, (x + s_ * .006, y1 - .16, float(c.z(dd))), (.006, .022, .045), look(LAMP, col), None, .004); box(p, (x + s_ * .002, y1 - .16, float(c.z(dd))), (.004, .028, .052), CHR, None, .003)   # clearance markers
            zv = float(c.z(5.36)); box(p, (x + s_ * .003, 1.70, zv), (.004, .12, .10), look(PLAIN, (.12, .12, .13)), None, .006)   # the fridge vent
            for k in range(9): box(p, (x + s_ * .008, 1.60 + k * .025, zv), (.005, .004, .09), look(PLAIN, (.85, .85, .84)), None, .002)
            box(p, (x, 2.18, (zf_ + zc) / 2), (.004, .12, .26), CHR, None, .012); box(p, (x + s_ * .002, 2.18, (zf_ + zc) / 2), (.004, .10, .24), GL_, None, .010)
        box(p, (0, 2.24, zf_ - .002), (.60, .14, .004), CHR, None, .012); box(p, (0, 2.24, zf_ - .004), (.58, .12, .004), GL_, None, .010)   # bunk window
        # the camper's back: door, window, jet pods low on its corners, ladder, spare
        zb = zr_ - .002; box(p, (-.38, 1.78, zb), (.30, .68, .004), WH, None, .02); [box(p, (-.38, y, zb - .003), (.30, .006, .002), BLK, None, .0) for y in (1.10, 2.46)]; box(p, (-.38, 2.10, zb - .005), (.20, .22, .004), GL_, None, .02); cyl(p, (-.14, 1.70, zb), (-.14, 1.70, zb - .03), .016, CHR, 12)
        for s_ in (-1, 1): o = np.array([s_ * .82, 1.18, zb]); lathe(p, [(.068, -.10), (.070, .02), (.064, .05), (.052, .055), (.048, .030)][::-1], o, -Zf, CHR, 40); round_lamp(p, o - (0, 0, .034), .048, -Zf, TAIL, CHR, fine=f, deep=.03, dome=.9)
        for x in (.50, .74): cyl(p, (x, 1.20, zb - .05), (x, 2.72, zb - .05), .014, ALU, 10)
        for y in np.arange(1.35, 2.7, .28): cyl(p, (.50, y, zb - .05), (.74, y, zb - .05), .012, ALU, 10)
        for x in (.50, .74): cyl(p, (x, 1.60, zb), (x, 1.60, zb - .05), .012, ALU, 8); cyl(p, (x, 2.50, zb), (x, 2.50, zb - .05), .012, ALU, 8)
        box(p, (.30, y1 + .08, float(c.z(4.0))), (.24, .08, .30), WH, None, .03); box(p, (-.40, y1 + .03, float(c.z(3.2))), (.22, .03, .22), look(GLASS, (.6, .6, .55)), None, .02)   # cooler and vent
        for zz in np.linspace(float(c.z(3.0)), float(c.z(5.4)), 3): cyl(p, (-.99, 2.66, zz), (-1.02, 2.66, zz), .012, CHR, 8)
        cyl(p, (-1.02, 2.68, float(c.z(2.95))), (-1.02, 2.68, float(c.z(5.45))), .045, GLOSS((.10, .45, .45)), 16)   # rolled awning on the kerb side
        for k in range(2): box(p, (-.70, .42 + .08 * k, float(c.z(5.0))), (.12, .008, .18), ALU, None, .004)   # step under the door
    return dict(slug="kessick-wayfarer", name="Wayfarer", maker="Kessick Motor Works", year=1973, L=L, W=2.00, H=1.84, wb=3.33, foh=.90, R=.380, rim=.205, tw=.215, trf=1.65, trr=1.64, clr=.21,
        body=dict(ends=(.08, 5.38), plan=[(.08, .95), (.9, .985), (3.0, .985), (5.38, .975)], rakef=[(0, .05), (.3, .01), (.6, 0), (1, .03)], raker=[(0, .02), (.5, 0), (1, .0)], yb=[(.08, .46), (.6, .40), (1.4, .35), (4.2, .37), (4.8, .44), (5.38, .48)], ys=[(.08, .94), (.7, 1.00), (1.6, 1.04), (5.38, 1.05)], yc=[(.08, .93), (.6, 1.02), (1.5, 1.08), (2.9, 1.07), (5.38, 1.05)], pt=5., soft=.025, corner=(.16, .08), sq=(4.0, 7.)),
        ar=dict(r=.45, h=.43), gh=dict(front=(1.52, 1.90), rear=(2.84, 2.74), hw=(.81, .70), belt=[(1.4, 1.06), (2.9, 1.06)], roof=[(1.5, 1.80), (2.2, 1.84), (2.8, 1.80)], crown=.035, corner=(.24, .16), sq=(3.4, 4.6), soft=.035, ws=(1.0, .97, .06, .90), win=[dict(to="door", f=(1.74, 2.00), r=(2.56, 2.54), rad=.03, v1=.90)], back=(2.42, 2.42, .08, .86), pillar=.05, trim=CHR, tw=.007),
        doors=[dict(name="door", y=(.32, 1.06, 1.80), f=(1.60, 1.60, 1.92), r=(2.68, 2.68, 2.62), handle=(2.54, .97, "flap"), sill=.05)], hood=dict(d=(.12, 1.46), hw=[(.1, .74), (1.5, .76)], rad=.03),
        cab=dict(lea=(.10, .40, .40), hip=(.20, .80), floor=.46, dash=.76, dashy=1.10, back=-.38, w=.78, bench=True, sback=.52, seat="pleat", gauges="two", dstyle="flat", dface=GLOSS((.10, .10, .10)), wheel=(.38, 1.10, .46), miry=1.60, mirz=.42, hx=.38, tunnel=.10, carpet=(.08, .08, .08)), steer=dict(style="spoke2", r=.210, mark="K"),
        engine=dict(kind="v8", d=.98, y=.52, cov=GLOSS((.20, .26, .34))), radiator=(.34, .50, .88, .40), exhaust=dict(x=.55, y=.36, r=.034, tips=1), wheel=dict(style="steel", tread="block", steel=WHT, rimlk=WHT, cap=.10, vents=8, mark="K", wall=WW(.04, .60)), brake=("disc", IRON, IRON), braker=("drum", IRON, IRON), build=build, after=after)


def motorhome78():
    """1978 Kessick Voyager motorhome: a whole house on a truck chassis, two square lamps a side in the nose, a wrap-round windscreen, the jet pods at the back corners and the waterline strip round all of it."""
    L = 7.30
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .56, .52, .80, .02); grl(c, g, (-.56, .56, .52, .80), "egg", CHR, .045, .006, .02, .04, .010)
        for x in (.82, 1.00): s = c.take(c.face(rr(x - .08, x + .08, .60, .74, .010), True, 1.5)); s.offset(-.002).put(c.glass, GLS); s.offset(-.04).put(h, metal((.82, .83, .85), .08)); s.offset(-.004).hem(h, CHR, .025)
        s = c.take(c.face(rr(.70, 1.08, .50, .56, .01), True, 1.5)); skin_lamp(h, s, IND, .02, CHR, .003, fine=f)
        bumper(c.lone, c.tub, .40, .090, .06, .04, fine=f, style="box"); bumper(c.lone, c.tub, .40, .090, .05, .04, front=False, fine=f, style="box")
        c.side_line([(.30, 1.02), (7.24, 1.02)], .014, .008)   # the waterline
        flank(c, 2.10, 7.20, 1.20, 2.96, rivet=.09, at=(2.40, 3.80, 5.50, 7.00), markers=((2.6, 2.86, (1., .55, .08)), (4.6, 2.86, (1., .55, .08)), (7.0, 2.86, (1., .10, .06))), vents=((6.6, 1.70, .14, .10), (3.8, .80, .20, .06)))
        c.side_line([(1.6, 3.02), (7.24, 3.02)], .012, .006, ALU)   # drip rail
    def after(c):
        p = c.lone; f = c.fine; L2 = c.L2; W2 = c.S["W"] / 2; GL_ = look(GLASS, (.10, .12, .13)); BR = GLOSS((.45, .26, .10)); OR = GLOSS((.92, .52, .10)); yr = float(c.S["H"])
        P, n = c.tprobe.front(0, .88); text(p, "KESSICK", .070, P + n * .004, Xl, Yu, CHR, .002)
        split_screen(c, 1.16, 2.30, .40, .84, BLK, look(PLAIN, (.93, .92, .88), .35))
        box(p, (0, 2.62, float(c.z(1.30)) - .45), (1.08, .05, .55), look(PLAIN, (.78, .70, .56), .8), None, .02); box(p, (0, 2.70, float(c.z(1.30)) - .45), (1.04, .05, .52), look(PLAIN, (.62, .42, .26), .85), None, .03)   # the bunk over the cab: its floor and mattress
        for s_ in (-1, 1):
            x = s_ * (W2 + .002)
            zd0 = float(c.z(2.06)) - .02; ze1 = float(c.z(4.4)) - 2.75; ze0 = float(c.z(4.4)) + 2.75   # the coachline stops at the cab door's shut line and carries on across the door itself
            for yy, th, lk in ((1.30, .05, BR), (1.40, .025, OR), (1.47, .012, GLOSS((.95, .80, .20)))):
                box(p, (x, yy, (ze1 + zd0) / 2), (.003, th, (zd0 - ze1) / 2), lk, None, .0)
                if s_ > 0 and "door" in c.parts: zq = float(c.z(2.06)) + .02; box(c.parts["door"], (x + .004, yy, (zq + ze0) / 2), (.003, th, (ze0 - zq) / 2), lk, None, .0)
            o = (s_ * (W2 + .10), 2.15, L2 - .62); tube(p, [(s_ * (W2 - .02), 2.30, L2 - .70), o, (o[0], 1.60, o[2]), (s_ * (W2 - .02), 1.55, L2 - .70)], .012, CHR, 10); box(p, (o[0], 1.85, o[2] - .02), (.02, .20, .12), BLK, None, .01)
        dz = float(c.z(2.30)); box(p, (-(W2 + .002), 1.55, dz), (.004, .80, .30), look(PLAIN, (.93, .92, .88), .35), None, .02); box(p, (-(W2 + .006), 2.00, dz), (.004, .18, .18), GL_, None, .02); cyl(p, (-(W2 + .006), 1.50, dz - .22), (-(W2 + .03), 1.50, dz - .22), .018, CHR, 12)   # entry door, kerb side
        for k in range(2): box(p, (-(W2 - .10), .40 + .14 * k, dz), (.20, .01, .30), ALU, None, .004)
        cyl(p, (-(W2 + .04), 2.70, float(c.z(1.9))), (-(W2 + .04), 2.70, float(c.z(6.8))), .055, BR, 16)
        zb = -L2 - .002
        for s_ in (-1, 1): o = np.array([s_ * (W2 - .16), .90, zb]); lathe(p, [(.080, -.10), (.082, .02), (.074, .05), (.060, .055), (.056, .030)][::-1], o, -Zf, CHR, 40); round_lamp(p, o - (0, 0, .034), .056, -Zf, TAIL, CHR, fine=f, deep=.03, dome=.9)
        box(p, (0, 2.30, zb - .002), (.70, .24, .004), CHR, None, .015); box(p, (0, 2.30, zb - .004), (.68, .22, .004), GL_, None, .012)
        o = np.array([0, 1.30, zb - .14]); lathe(p, [(0, .14), (.40, .14), (.42, .12), (.42, -.10), (.40, -.12)], o, -Zf, look(PLAIN, (.93, .92, .88), .35), 40); text(p, "VOYAGER", .090, o + (0, 0, -.142), -Xl, Yu, BR, .002)   # the spare, under its cover
        for x in (.82, 1.02): cyl(p, (x, 1.10, zb - .05), (x, yr - .02, zb - .05), .014, ALU, 10)
        for y in np.arange(1.30, yr - .1, .28): cyl(p, (.82, y, zb - .05), (1.02, y, zb - .05), .012, ALU, 10)
        box(p, (.30, yr + .10, float(c.z(3.6))), (.36, .10, .40), look(PLAIN, (.93, .92, .88), .35), None, .04); box(p, (-.50, yr + .03, float(c.z(5.4))), (.22, .03, .22), look(GLASS, (.6, .6, .55)), None, .02)
        box(p, (0, yr + .02, float(c.z(6.6))), (.70, .015, .50), ALU, None, .01)   # roof rack
        plate(p, np.array([0, .58, zb - .06]), -Zf, num="VYG 78")
    return dict(slug="kessick-voyager", name="Voyager", maker="Kessick Motor Works", year=1978, L=L, W=2.40, H=3.12, wb=4.30, foh=1.00, R=.420, rim=.230, tw=.225, trf=1.96, trr=1.82, clr=.24,
        body=dict(ends=(.04, 7.26), plan=[(.04, .86), (.5, .96), (1.2, 1), (7.26, 1)], rakef=[(0, .06), (.3, 0), (.7, 0), (1, .06)], raker=[(0, .02), (.5, 0), (1, .02)], yb=[(.04, .46), (.6, .44), (7.26, .48)], ys=[(.04, 1.06), (.8, 1.14), (7.26, 1.16)], yc=[(.04, 1.04), (.8, 1.14), (7.26, 1.16)], tuck=[(0, .97), (.3, 1), (1, 1)], pt=6., soft=.030, corner=(.30, .08), sq=(4., 8.)),
        af=dict(r=.48, h=.48), ar=dict(r=.50, h=.50), gh=dict(front=(.40, 1.10), rear=(7.24, 7.20), hw=(1.18, 1.18), plan=[(.4, .88), (1.2, 1), (7.2, 1)], belt=[(.4, 1.16), (7.3, 1.16)], roof=[(1.0, 3.00), (1.6, 3.12), (7.2, 3.12)], crown=.03, corner=(.40, .10), sq=(3., 8.), soft=.06, ws=(.98, .96, .04, .62), wr=.03, win=[dict(to="door", f=(1.24, 1.30), r=(2.00, 2.00), rad=.03, v0=.05, v1=.62)]
            + [dict(f=(d - w, d - w), r=(d + w, d + w), rad=.05, v0=.327, v1=.592) for d, w in ((3.1, .40), (4.6, .50), (6.3, .40))],   # the house's three side windows, real glass (the curtains inside line up)
            back=None, pillar=.06, trim=BLK, tw=.016),
        doors=[dict(name="door", y=(.46, 1.16, 2.30), f=(1.18, 1.18, 1.26), r=(2.06, 2.06, 2.06), handle=(1.94, 1.25, "flap"), sill=.05)], hood=dict(d=(.08, .46), hw=[(.1, .70), (.5, .80)], rad=.05, hang="front"),
        cab=dict(lea=(.62, .44, .24), two=(.82, .74, .58), hip=(1.80, .96), floor=.62, dash=2.50, dashy=1.40, back=-3.2, w=.90, sw=.27, sback=.60, seat="pleat", headrest=True, gauges="two", dstyle="flat", dface=GLOSS((.46, .30, .14)), dtop=(.40, .28, .16), wheel=(.52, 1.40, 2.14), miry=2.25, mirz=2.42, hx=.52, tunnel=.0, shift="column", clutch=False, carpet=(.30, .20, .10)), steer=dict(style="spoke2", r=.240, tilt=50, mark="K"),
        house=dict(wall=1.15, skin=1.20, glass=True, floor=.64, ceil=3.03, front=1.40, back=-3.57, tub=(.72, -1.05, -2.25, .97), doghouse=(.35, 2.84, 2.28, 1.12),   # the living space behind the cab (dress.house)
                   windows=[(sg, zm, hz, 1.80, 2.32) for sg in (1, -1) for zm, hz in ((.55, .40), (-.95, .50), (-2.65, .40))], rear_windows=[(0, .70, 2.06, 2.54)], entry=(-1, 1.05, 1.65, .72, 2.32),
                   layout=dict(dinette=(1, 1.04, -.40, .36), galley=(-1, .98, -.42, .55), sink=.55, hob=-.15, sofa=(-1, -.48, -1.46, .62), fridge=(-1, -1.50, -2.22, .55),
                               bath=(1, -.50, -1.72, .30), shower=(.55, -1.12, -1.68, 1.02), toilet=(.82, -.98), vanity=(.80, -.56, -.84), wardrobe=(1, -1.76, -2.22, .55), bed=(-2.28, -3.57)),
                   lockers=[(1, 1.00, -.40), (-1, .98, -.42), (-1, -.48, -1.46), (1, -2.28, -3.50), (-1, -2.28, -3.50)],
                   ceiling=[("ac", .30, .05), ("sky", -.50, -1.75), ("vent", .70, -1.10), ("lamp", 0, .80), ("lamp", 0, -.20), ("lamp", 0, -1.20), ("lamp", 0, -2.90)]),
        engine=dict(kind="v8", d=.45, y=.70, cov=GLOSS((.20, .26, .34))), radiator=(.30, .56, .92, .30), exhaust=dict(x=.80, y=.40, r=.036, tips=1), wheel=dict(style="steel", tread="block", steel=WHT, rimlk=WHT, cap=.10, vents=8, mark="K", letters=(["LT 10PLY"], (.14, .14, .14), .02)), brake=("disc", IRON, IRON), braker=("drum", IRON, IRON), wipe=((.62, 170), (-.02, 170)), wl=.70, wy=.06, build=build, after=after)


def holloway_lamp(c, x, y, rx, ry, P_off=.075):
    """Holloway's faired lamp: a clear cowl over a round lamp set back in the wing."""
    h = c.half; f = c.fine; fl = ov(x, y, rx, ry, 2.2); s = c.take(c.face(fl, deep=1.6)); s.offset(-.001).put(c.glass, GLS); s.hem(h, PNT, .012); s.offset(-.12).put(h, DARK); s.offset(-.004).hem(h, metal((.6, .6, .62), .2), .11)
    for q, n, cl in s.loops(): tube(h, q + n * .002, .004, CHR, 8, closed=cl)
    return s


def wedge77():
    """1977 Holloway Spectre V12: the GT turned into a wedge, the faired lamps now two letterbox lamps under one clear cover each, a cut-off tail with a black panel, side pipes along the sills."""
    L = 4.72
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .46, .30, .38, .01); c.opening(g, depth=.08, tr=.004, trim=BLK); grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .005, (-.46, .46, .30, .38), "bars", BLK, .03, .03, .025, .004, f)
        s = holloway_lamp(c, .62, .505, .20, .042)
        for x in (.53, .71): P, n = c.tprobe.front(x, .505); (round_lamp(h, P - (0, .0, .07), .038, Zf, HEAD, CHR, fine=f, deep=.05, bz=.006) if P is not None else None)
        s = c.take(c.face(rr(.60, .82, .30, .34, .006), True, 1.6)); skin_lamp(h, s, IND, .02, BLK, .003, fine=f)
        bumper(c.lone, c.tub, .30, .050, .06, .04, fine=f, style="box", lk=BLK); bumper(c.lone, c.tub, .32, .050, .05, .04, front=False, fine=f, style="box", lk=BLK)
        s = c.take(c.face(rr(-.88, .88, .48, .66, .008), False, 1.3)); [skin_lamp(h, s.cut(lambda P, A, a=a, b=b: np.minimum(P[:, 0] - a, b - P[:, 0])), lk, .03, BLK, .004, (1, .02), fine=f) for a, b, lk in ((.56, .89, TAIL), (.40, .557, IND), (.26, .397, REV), (-.26, .257, BLK))]   # the cut-off tail: one black panel, lamps let into it
        for i in range(5): d = 1.10 + .06 * i; v = lambda z, y, d=d: rrect([c.z(d) - z, z - c.z(d + .028), y - .40, .58 - y], .010); s = c.take(c.side(v)); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03)   # wing gills
        c.side_line([(.20, .52), (4.60, .62)], .004, .002, BLK)
    def after(c):
        p = c.lone; f = c.fine; P0, n = c.tprobe.down(.0, float(c.z(.18))); lathe(p, [(.030, 0), (.030, .003), (.026, .005), (0, .006)], P0, n, CHR, 32); text(p, "H", .036, P0 + n * .0062, (-1, 0, 0), np.cross(n, (-1, 0, 0)), BLK, .0004)
        for s_ in (-1, 1):   # side pipes: four into one along each sill, under a drilled heat shield
            x = s_ * (c.S["W"] / 2 + .02); z0, z1 = float(c.z(1.42)), float(c.z(3.08)); cyl(p, (x, .24, z0), (x, .24, z1), .045, CHR, 24, bevel=.01); cyl(p, (x, .24, z1), (x, .24, z1 - .10), .038, CHR, 20, r2=.042)
            for k in range(4): tube(p, catmull([(s_ * (c.S["W"] / 2 - .08), .40 - .03 * k, z0 - .06 - .05 * k), (s_ * (c.S["W"] / 2 - .01), .30, z0 - .16 - .03 * k), (x, .24, z0 - .30)], 6), .018, CHR, 12)
            for zz in np.linspace(z0 - .20, z1 + .20, 3): box(p, (x, .30, zz), (.010, .012, .035), BLK, None, .004)
            box(p, (x + s_ * .02, .28, (z0 + z1) / 2 - .1), (.004, .040, (z0 - z1) / 2 - .30), BRUSH, None, .004)
        P, n = c.tprobe.back(0, .57); text(p, "HOLLOWAY", .040, P + n * .004, -Xl, Yu, CHR, .002); P, n = c.tprobe.back(0, .40); plate(p, P + n * .02, n, num="SPCTR 77")
        mirror(c.parts["door"], c.tprobe, float(c.z(1.72)), .76, "modern", BLK)
        for s_ in (-1, 1): q, n = c.tprobe.down(s_ * .36, float(c.z(1.20))); [box(c.parts["hood"], q + n * .004 + (0, 0, -.03 * k), (.10, .004, .008), BLK, None, .002) for k in range(6)] if q is not None else None   # bonnet louvres over the V12
    return dict(slug="holloway-spectre", name="Spectre V12", maker="Holloway Coachworks", year=1977, L=L, W=1.86, H=1.16, wb=2.56, foh=.98, R=.325, rim=.190, tw=.225, Rr=.335, rimr=.190, twr=.255, trf=1.52, trr=1.54, clr=.12,
        body=dict(ends=(.02, 4.70), plan=[(.02, .92), (.5, .99), (1.0, 1), (3.6, 1), (4.70, .97)], rakef=[(0, .30), (.3, .05), (.6, 0), (1, .02)], raker=[(0, .02), (.4, 0), (.7, 0), (1, .01)], yb=[(.02, .24), (.5, .19), (1.2, .17), (3.8, .17), (4.4, .22), (4.70, .28)], ys=[(.02, .46), (.45, .64), (.9, .72), (1.6, .74), (3.2, .76), (4.2, .77), (4.70, .75)], yc=[(.02, .44), (.45, .64), (.9, .72), (1.7, .75), (3.6, .77), (4.70, .75)], tuck=[(0, .90), (.3, .97), (.55, 1), (.85, .99), (1, .94)], pt=5.0, soft=.012, corner=(.12, .10), sq=(6., 6.)),
        ar=dict(r=.38, h=.37, flare=(.012, .04)), af=dict(r=.415, h=.395), gh=dict(front=(1.64, 2.36), rear=(4.66, 3.22), hw=(.72, .54), plan=[(1.6, .94), (2.4, 1), (3.2, 1), (4.6, .90)], roof=[(1.6, .98), (2.4, 1.16), (3.2, 1.14), (4.6, .78)], crown=.02, corner=(.12, .14), sq=(5., 5.), soft=.012, ws=(.99, .94, .03, .93), win=[dict(to="door", f=(1.90, 2.42), r=(2.98, 2.98), rad=.01), dict(f=(3.04, 3.04), r=(3.70, 3.24), rad=.01)], back=(2.42, 2.40, .04, .92), pillar=.030, trim=BLK, tw=.005),
        doors=[dict(name="door", y=(.18, .72, 1.14), f=(1.72, 1.72, 2.30), r=(3.00, 3.00, 2.98), handle=(2.88, .66, "flap", BLK), sill=.15)], hood=dict(d=(.08, 1.60), hw=[(.1, .52), (1.6, .62)], rad=.02),
        cab=dict(lea=(.42, .26, .14), hip=(-.48, .30), rear=None, floor=.22, dash=.10, dashy=.74, back=-1.0, w=.70, sw=.24, sback=.60, seat="bolster", headrest=True, gauges="two", dstyle="modern", dface=GLOSS((.06, .06, .065)), wheel=(.36, .72, -.22), miry=1.02, mirz=-.16, hx=.36, knob=ALU, clutch=True), steer=dict(style="spoke3", r=.175, rim=GLOSS((.42, .26, .14)), mark="H"),
        engine=dict(kind="v12", d=.90, y=.36, cov=GLOSS((.62, .06, .05))), radiator=(.30, .22, .40, .40), exhaust=dict(x=.40, y=.26, r=.030, tips=0), wheel=dict(style="turbine", tread="block", face=ALU, rimlk=ALU), brake=("disc", IRON, RED), build=build, after=after)


def roadster52():
    """1952 Holloway Twelve-Fifty roadster: the first car to wear the faired lamps, an oval mouth, a cut-off tail with the fuel filler on its deck, side pipes curling out under the doors, wire wheels and a fold-flat screen."""
    L = 4.06
    def build(c):
        h, f = c.half, c.fine; g = ov(0, .44, .30, .10, 2.4); c.opening(g, depth=.10, tr=.008); grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .006, (-.30, .30, .34, .54), "egg", ALU, .035, .030, .030, .003, f)
        holloway_lamp(c, .50, .60, .085, .098); P, n = c.tprobe.front(.50, .60); round_lamp(h, P - (0, 0, .07), .068, fine=f)
        P, n = c.tprobe.front(.52, .38); round_lamp(h, P, .026, n, IND, fine=f, deep=.03)
        for y in (.56,): P, n = c.tprobe.back(.50, y); round_lamp(h, P, .036, n, TAIL, fine=f, deep=.04)
        for x in (.28,): P, n = c.tprobe.front(x, .38); tube(h, catmull([P + (0, -.08, -.02), P + (0, -.06, .04), P + (0, .0, .055), P + (0, .09, .04), P + (0, .11, -.02)], 6), .012, CHR, 14)   # nudge bars
        bumper(c.lone, c.tub, .36, .024, .035, .02, front=False, smax=.96, fine=f)
        for i in range(3): d = 1.12 + .07 * i; v = lambda z, y, d=d: rrect([c.z(d) - z, z - c.z(d + .028), y - .42, .58 - y], .010); s = c.take(c.side(v)); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03)
    def after(c):
        p = c.lone; f = c.fine; P0, n = c.tprobe.down(.0, float(c.z(.20))); lathe(p, [(.030, 0), (.030, .003), (.026, .005), (0, .006)], P0, n, CHR, 32); text(p, "H", .036, P0 + n * .0062, (-1, 0, 0), np.cross(n, (-1, 0, 0)), BLK, .0004)
        for s_ in (-1, 1):   # side pipes from the wing vents, under the door, out ahead of the rear wheel
            x = s_ * (c.S["W"] / 2 + .015); z0, z1 = float(c.z(1.30)), float(c.z(2.96)); cyl(p, (x, .22, z0), (x, .22, z1), .036, CHR, 22, bevel=.008); cyl(p, (x, .22, z1), (x, .22, z1 - .08), .030, CHR, 18, r2=.034)
            for k in range(3): tube(p, catmull([(s_ * (c.S["W"] / 2 - .06), .44 - .04 * k, float(c.z(1.16 + .07 * k))), (s_ * (c.S["W"] / 2 + .01), .32, z0 + .02), (x, .22, z0 - .10)], 6), .015, CHR, 10)
        P, n = c.tprobe.down(.0, -c.L2 + .40); (lathe(p, [(0, 0), (.055, 0), (.055, .015), (.045, .028), (0, .030)], P, n, CHR, 32), [box(p, P + n * .03 + (k * .03, 0, 0), (.006, .010, .006), CHR, None, .002) for k in (-1, 1)]) if P is not None else None   # racing filler on the deck
        P, n = c.tprobe.back(0, .40); plate(p, P + n * .02, n, num="HLW 52", w=.14, h=.07)
        for s_ in (-1, 1): P, n = c.tprobe.down(s_ * .30, float(c.z(.95))); [cyl(c.parts["hood"], P, P + n * .02, .010, CHR, 10)] if P is not None else None
        c.sign("door", "1250", .040, 1.82, .70, CHR, .001)   # the script rides on the door, both sides
    return dict(slug="holloway-1250", name="Twelve-Fifty", maker="Holloway Coachworks", year=1952, L=L, W=1.62, H=1.12, wb=2.40, foh=.74, R=.300, rim=.190, tw=.150, trf=1.30, trr=1.32, clr=.13,
        body=dict(ends=(.04, 4.02), plan=[(.04, .70), (.4, .90), (.8, .98), (2.7, .97), (3.4, 1), (4.02, .90)], rakef=[(0, .18), (.4, .04), (.7, 0), (1, .03)], raker=[(0, .10), (.4, .02), (.7, 0), (1, .02)], yb=[(.04, .28), (.5, .22), (1.0, .18), (3.0, .18), (3.6, .22), (4.02, .30)], ys=[(.04, .52), (.5, .70), (.75, .72), (1.0, .72), (2.0, .72), (3.2, .74), (4.02, .70)], yc=[(.04, .50), (.5, .67), (.9, .72), (1.5, .74), (2.0, .73), (3.4, .76), (4.02, .70)], tuck=[(0, .88), (.25, .96), (.55, 1), (.85, .985), (1, .93)], pt=3.0, soft=.040, corner=(.36, .30), sq=(2.6, 2.6)),
        ar=dict(r=.34, h=.33), af=dict(r=.39, h=.37), gh=dict(open=True, front=(1.66, 1.90), rear=(2.90, 2.90), hw=(.64, .56), roof=[(1.6, 1.12), (3.0, 1.12)], crown=.01, corner=(.40, .20), sq=(2.5, 5.), ws=1.05, frame=.010, inset=.030),
        doors=[dict(name="door", y=(.2, .72, 1.0), f=(1.70, 1.70, 1.82), r=(2.56, 2.56, 2.54), handle=(2.40, .68, "lever"), sill=.06, framed=False)], hood=dict(d=(.10, 1.56), hw=[(.1, .40), (1.5, .52)], rad=.05), trunk=dict(d=3.30, hw=.52, y=.55, rad=.05),
        cab=dict(lea=(.55, .10, .08), hip=(-.10, .335), rear=None, floor=.235, dash=.34, dashy=.70, back=-.95, w=.62, sw=.22, sback=.56, seat="pleat", gauges="two", dface=GLOSS((.30, .18, .08)), wheel=(.32, .70, .08), miry=.98, mirz=.30, hx=.32, clutch=True, radio=False), steer=dict(style="wood", r=.200, mark="H"),
        engine=dict(kind="v12", d=.88, y=.42, cov=GLOSS((.10, .10, .10))), radiator=(.26, .26, .52, .36), exhaust=dict(x=.30, y=.24, r=.020, tips=0), wheel=dict(style="wire", tread="rib", face=CHR, rimlk=CHR, spokes=60, hub=.055), brake=("drum", IRON, IRON), build=build, after=after)


def track97():
    """1997 Holloway Twelve-Fifty R: the roadster's name back on a track car of bonded aluminium and carbon, faired lamps reshaped to teardrops, a wraparound aero screen, roll hoops, a cut-off tail over a diffuser and short side pipes."""
    L = 3.96
    def build(c):
        h, f = c.half, c.fine; g = ov(0, .30, .38, .075, 2.6); c.opening(g, depth=.10, tr=.004, trim=BLK); grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .005, (-.38, .38, .22, .38), "mesh", BLK, .03, .03, .018, .003, f)
        holloway_lamp(c, .56, .50, .12, .060); P, n = c.tprobe.front(.56, .50); [round_lamp(h, P - (0, 0, .07) + (dx, 0, 0), .036, Zf, HEAD, BLK, fine=f, deep=.04, bz=.004) for dx in (-.045, .045)] if P is not None else None
        s = c.take(c.face(rr(-.86, .86, .52, .62, .008), False, 1.3)); [skin_lamp(h, s.cut(lambda P, A, a=a, b=b: np.minimum(P[:, 0] - a, b - P[:, 0])), lk, .03, BLK, .004, (1, .02), fine=f) for a, b, lk in ((.60, .87, TAIL), (.48, .597, REV), (-.48, .477, BLK))]
        for i in range(4): d = .98 + .06 * i; v = lambda z, y, d=d: rrect([c.z(d) - z, z - c.z(d + .030), y - .36, .54 - y], .010); s = c.take(c.side(v)); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03)
    def after(c):
        p = c.lone; f = c.fine; CF = look(PLAIN, (.05, .05, .055), .25); L2 = c.L2
        P0, n = c.tprobe.down(.0, float(c.z(.16))); (lathe(p, [(.030, 0), (.030, .003), (.026, .005), (0, .006)], P0, n, CHR, 32), text(p, "H", .036, P0 + n * .0062, (-1, 0, 0), np.cross(n, (-1, 0, 0)), BLK, .0004)) if P0 is not None else None
        # carbon splitter and diffuser, cut-off tail
        box(p, (0, .15, L2 - .14), (.68, .007, .08), CF, None, .004); box(p, (0, .19, -L2 + .16), (.64, .007, .14), CF, None, .004); [box(p, (x, .23, -L2 + .16), (.005, .04, .13), CF, None, .002) for x in np.linspace(-.5, .5, 5)]
        # roll hoops behind each seat, a faired headrest between them
        for s_ in (-1, 1): tube(p, catmull([(s_ * .58, .62, -.58), (s_ * .58, 1.02, -.60), (s_ * .38, 1.12, -.62), (s_ * .18, 1.02, -.60), (s_ * .18, .62, -.58)], 6), .022, BRUSH, 12); tube(p, [(s_ * .38, 1.10, -.62), (s_ * .34, .70, -1.30)], .016, BRUSH, 10)
        for s_ in (-1, 1):   # short side pipes ahead of the rear wheel
            x = s_ * (c.S["W"] / 2 + .01); zz = float(c.z(2.58)); cyl(p, (x - s_ * .06, .26, zz + .20), (x, .26, zz), .040, CHR, 22, bevel=.008); cyl(p, (x, .26, zz), (x, .26, zz - .14), .036, metal((.25, .22, .30), .2), 20)
        for zz in (float(c.z(.70)), float(c.z(1.30))):   # bonnet pins and a quick-release filler
            for s_ in (-1, 1): P, n = c.tprobe.down(s_ * .34, zz); (cyl(c.parts["hood"], P, P + n * .015, .012, CHR, 10) if P is not None else None)
        P, n = c.tprobe.down(.30, -L2 + .50); (lathe(p, [(0, 0), (.050, 0), (.050, .012), (0, .016)], P, n, ALU, 24) if P is not None else None)
        P, n = c.tprobe.back(0, .40); plate(p, P + n * .02, n, num="1250 R", w=.14, h=.07)
        c.sign("door", "1250 R", .080, 1.80, .52, GLOSS((.92, .90, .86)))
    return dict(slug="holloway-1250r", name="Twelve-Fifty R", maker="Holloway Coachworks", year=1997, L=L, W=1.80, H=1.10, wb=2.42, foh=.78, R=.320, rim=.230, tw=.225, Rr=.330, rimr=.230, twr=.265, trf=1.52, trr=1.52, clr=.10,
        body=dict(ends=(.02, 3.94), plan=[(.02, .82), (.4, .95), (.8, 1), (2.0, .95), (2.9, 1), (3.94, .95)], rakef=[(0, .30), (.4, .05), (.7, 0), (1, .02)], raker=[(0, .03), (.4, 0), (.7, 0), (1, .01)], yb=[(.02, .20), (.5, .15), (1.0, .13), (3.0, .13), (3.6, .18), (3.94, .24)], ys=[(.02, .40), (.40, .68), (.78, .78), (1.2, .70), (1.7, .64), (2.6, .74), (3.2, .80), (3.94, .70)], yc=[(.02, .38), (.40, .66), (.78, .76), (1.2, .69), (1.7, .65), (2.6, .74), (3.2, .79), (3.94, .70)], tuck=[(0, .86), (.25, .95), (.55, 1), (.85, .98), (1, .92)], pt=3.4, soft=.030, corner=(.30, .20), sq=(3.0, 3.6)),
        af=dict(r=.41, h=.39), ar=dict(r=.42, h=.41, flare=(.030, .07)), gh=dict(open=True, front=(1.46, 1.66), rear=(2.70, 2.70), hw=(.70, .62), roof=[(1.4, .92), (2.8, .92)], crown=.01, corner=(.60, .20), sq=(2.0, 5.), ws=1.10, frame=.006, inset=.020),
        doors=[dict(name="door", y=(.16, .64, .90), f=(1.56, 1.56, 1.60), r=(2.36, 2.36, 2.36), handle=(2.24, .60, "flap", BLK), sill=.10, framed=False)], hood=dict(d=(.08, 1.38), hw=[(.1, .46), (1.4, .58)], rad=.03),
        cab=dict(lea=(.06, .06, .065), two=(.70, .62, .10), hip=(-.16, .335), rear=None, floor=.235, dash=.30, dashy=.62, back=-.95, w=.60, sw=.23, sback=.56, seat="bolster", headrest=True, gauges="digital", dstyle="modern", dface=look(PLAIN, (.05, .05, .055), .25), wheel=(.32, .60, .02), miry=.90, mirz=.20, hx=.32, knob=ALU, clutch=True, radio=False), steer=dict(style="spoke3", r=.160, rim=tone((.06, .06, .065)), mark="H"),
        engine=dict(kind="v12", d=.86, y=.40, cov=GLOSS((.10, .10, .10))), radiator=(.28, .20, .36, .36), exhaust=dict(x=.30, y=.24, r=.020, tips=0), susp="coil", wheel=dict(style="mesh", tread="slick", face=GLOSS((.80, .66, .20)), rimlk=GLOSS((.80, .66, .20))), brake=("disc", IRON, GLOSS((.80, .66, .20))), build=build, after=after)


def kei90():
    """1990 Sorano Tenbin kei truck: the whole cab ahead of the front wheels, Sorano's slim slot grille under the screen, a flat deck with three drop sides, paired round tail lamps in the bumper, a tiny three-cylinder under the seat."""
    L = 3.39
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .46, .80, .86, .01); c.opening(g, depth=.04, tr=.004, trim=BLK)
        for x in (.56,): s = c.take(c.face(rr(x - .10, x + .10, .74, .88, .010), True, 1.5)); s.offset(-.002).put(c.glass, GLS); s.offset(-.04).put(h, metal((.82, .83, .85), .08)); s.offset(-.004).hem(h, BLK, .025)
        s = c.take(c.face(rr(.40, .68, .64, .69, .008), True, 1.5)); skin_lamp(h, s, IND, .02, BLK, .003, fine=f)
        bumper(c.lone, c.tub, .40, .065, .03, .03, fine=f, style="box", lk=GLOSS((.80, .80, .78)))
        c.side_line([(.10, .98), (1.30, .98)], .006, .004, BLK)
    def after(c):
        p = c.lone; f = c.fine; L2 = c.L2; W2 = c.S["W"] / 2; ST = GLOSS((.92, .92, .90)); fl = .70
        P, n = c.tprobe.front(0, .95); text(p, "SORANO", .050, P + n * .003, Xl, Yu, BLK, .002)
        for s_ in (-1, 1): o = (s_ * (W2 + .06), 1.32, L2 - .28); tube(p, [(s_ * (W2 - .01), 1.40, L2 - .34), o, (o[0], 1.15, o[2])], .010, BLK, 8); box(p, (o[0], 1.24, o[2]), (.016, .08, .05), BLK, None, .008)
        z0, z1 = float(c.z(1.34)), -L2 + .02
        box(p, (0, fl, (z0 + z1) / 2), (W2 - .02, .012, (z0 - z1) / 2), metal((.40, .40, .40), .5), None, .003)   # deck
        for x in np.linspace(-W2 + .10, W2 - .10, 7): box(p, (x, fl + .014, (z0 + z1) / 2), (.010, .004, (z0 - z1) / 2 - .02), metal((.50, .50, .50), .4), None, .002)
        hs = .30
        for s_ in (-1, 1):   # drop sides, ribbed, with hinges and latches
            box(p, (s_ * (W2 - .015), fl + hs / 2, (z0 + z1) / 2), (.015, hs / 2, (z0 - z1) / 2), ST, None, .004)
            for y in (fl + .09, fl + .20): box(p, (s_ * (W2 + .002), y, (z0 + z1) / 2), (.004, .012, (z0 - z1) / 2 - .02), ST, None, .003)
            for zz in (z0 - .25, z1 + .25): box(p, (s_ * (W2 + .006), fl + hs - .04, zz), (.006, .02, .03), BLK, None, .003)
        box(p, (0, fl + hs / 2, z1 + .015), (W2 - .02, hs / 2, .015), ST, None, .004); [box(p, (0, y, z1 - .002), (W2 - .04, .012, .004), ST, None, .003) for y in (fl + .09, fl + .20)]
        box(p, (0, fl + .38, z0 - .03), (W2 - .02, .38, .015), ST, None, .004); [box(p, (x, fl + .38, z0 - .05), (.012, .38, .012), BLK, None, .002) for x in np.linspace(-W2 + .1, W2 - .1, 6)]   # headboard guard
        for s_ in (-1, 1):   # the paired round tail lamps in a steel rear bumper
            for k in (0, 1): round_lamp(p, (s_ * (W2 - .16 - .10 * k), .48, z1 - .02), .036, -Zf, TAIL if k == 0 else REV, BLK, fine=f, deep=.03, bz=.006)
        box(p, (0, .48, z1 - .01), (W2 - .04, .05, .02), GLOSS((.80, .80, .78)), None, .006); plate(p, np.array([0, .44, z1 - .035]), -Zf, num="TNB 90", w=.12, h=.06, bg=(.94, .94, .90), fg=(.10, .30, .15))
        for k in range(3): cyl(p, (.30, .62, float(c.z(1.55 + .02 * k))), (.30, .66, float(c.z(1.55 + .02 * k))), .003, BLK, 4) if False else None
    return dict(slug="sorano-tenbin", name="Tenbin", maker="Sorano", year=1990, L=L, W=1.39, H=1.80, wb=1.90, foh=.62, R=.265, rim=.152, tw=.145, trf=1.21, trr=1.20, clr=.19,
        body=dict(ends=(.02, 3.37), plan=[(.02, .96), (.2, 1), (3.37, 1)], rakef=[(0, .05), (.3, 0), (.7, 0), (1, .02)], raker=[(0, .02), (.5, 0), (1, .02)], yb=[(.02, .40), (.5, .36), (3.37, .38)], ys=[(.02, .98), (.5, 1.02), (1.25, 1.02), (1.34, .70), (3.37, .70)], yc=[(.02, .98), (.5, 1.02), (1.25, 1.02), (1.34, .70), (3.37, .70)], tuck=[(0, .97), (.3, 1), (1, 1)], pt=6., soft=.025, corner=(.14, .04), sq=(5., 8.)),
        af=dict(r=.355, h=.335), ar=dict(r=.30, h=.30), gh=dict(front=(.04, .30), rear=(1.30, 1.28), hw=(.68, .62), plan=[(.0, .96), (.4, 1), (1.3, 1)], belt=[(.0, 1.02), (1.3, 1.02)], roof=[(.25, 1.76), (.6, 1.80), (1.28, 1.80)], crown=.03, corner=(.14, .08), sq=(4., 6.), soft=.025, ws=(.98, .96, .05, .92), win=[dict(to="door", f=(.44, .48), r=(1.14, 1.14), rad=.02, v0=.05, v1=.86)], back=(2.42, 2.42, .14, .70), pillar=.04, trim=BLK, tw=.006),
        doors=[dict(name="door", y=(.40, 1.02, 1.78), f=(.40, .40, .44), r=(1.22, 1.22, 1.22), handle=(1.10, .98, "flap", BLK), sill=.04)],
        cab=dict(lea=(.20, .22, .26), hip=(.66, .82), floor=.56, dash=1.28, dashy=1.12, back=-.24, w=.62, bench=True, sback=.46, seat="plain", gauges="one", dstyle="flat", dface=GLOSS((.10, .10, .11)), wheel=(.33, 1.08, 1.02), miry=1.62, mirz=1.30, hx=.33, tunnel=.0, carpet=(.10, .10, .10), radio=True), steer=dict(style="spoke2", r=.185, tilt=58, mark="S"),
        engine=dict(kind="i4", d=1.10, y=.40, cov=GLOSS((.30, .30, .32))), radiator=(.10, .50, .70, .20), exhaust=dict(x=.30, y=.30, r=.020, tips=1), wheel=dict(style="steel", tread="block", steel=WHT, rimlk=WHT, cap=.08, vents=4, mark="S"), brake=("drum", IRON, IRON), build=build, after=after)


def sorano_tails(c, x0, y, r=.050, gap=.12, f=True):
    """Sorano's paired round tail lamps, each pair in a dark oval."""
    h = c.half
    for k in (0, 1):
        P, n = c.tprobe.back(x0 - gap * k, y)
        if P is not None: round_lamp(h, P - (0, 0, .02), r, -Zf, TAIL if k == 0 else look(LAMP, (.95, .25, .08)), BLK, fine=f, deep=.03, bz=.008)


def komachi77():
    """1977 Sorano Komachi: the first Sorano car, a small square hatch with round lamps either side of a slim slot grille, thin chrome bumpers and the two round tail lamps a side that every Sorano since has kept."""
    L = 3.72
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .44, .56, .61, .008); c.opening(g, depth=.04, tr=.004, trim=CHR); grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .004, (-.44, .44, .56, .61), "bars", BLK, .02, .02, .02, .003, f)
        lamps(c, [(.58, .585, .080)], bz=.014); s = c.take(c.face(rr(.48, .70, .44, .48, .008), True, 1.5)); skin_lamp(h, s, IND, .02, CHR, .003, fine=f)
        bumper(c.lone, c.tub, .40, .028, .04, .025, fine=f); bumper(c.lone, c.tub, .40, .028, .035, .025, front=False, fine=f)
        s = c.take(c.face(rr(.34, .74, .52, .68, .05), False, 1.3)); s.offset(-.02).put(h, BLK); s.offset(-.003).hem(h, CHR, .02); sorano_tails(c, .64, .60, .052, .14, f)
        c.side_line([(.20, .62), (3.60, .62)], .006, .005, CHR)
    def after(c):
        c.fender_name("KOMACHI")
        p = c.lone; f = c.fine; P, n = c.tprobe.front(0, .66); text(p, "SORANO", .034, P + n * .004, Xl, Yu, CHR, .002)
        P, n = c.tprobe.back(0, .75); (text(p, "KOMACHI", .034, P + n * .004, -Xl, Yu, CHR, .002) if P is not None else None); P, n = c.tprobe.back(0, .45); plate(p, P + n * .02, n, num="KMC 77", w=.13, h=.065)
        mirror(c.parts["door"], c.tprobe, float(c.z(1.32)), .86, "round", CHR)
    return dict(slug="sorano-komachi", name="Komachi", maker="Sorano", year=1977, L=L, W=1.58, H=1.36, wb=2.30, foh=.68, R=.280, rim=.165, tw=.155, trf=1.32, trr=1.30, clr=.15,
        body=dict(ends=(.04, 3.68), plan=[(.04, .96), (.4, 1), (3.3, 1), (3.68, .97)], rakef=[(0, .06), (.3, 0), (.7, 0), (1, .03)], raker=[(0, .02), (.4, 0), (.7, 0), (1, .02)], yb=[(.04, .32), (.5, .26), (3.2, .26), (3.68, .32)], ys=[(.04, .70), (.5, .76), (3.68, .80)], yc=[(.04, .68), (.5, .76), (1.2, .80), (3.68, .80)], tuck=[(0, .94), (.3, .99), (.6, 1), (1, .97)], pt=5.0, soft=.016, corner=(.10, .10), sq=(5., 6.)),
        ar=dict(r=.32, h=.31), af=dict(r=.37, h=.35), gh=dict(front=(1.20, 1.66), rear=(3.66, 3.40), hw=(.70, .64), plan=[(1.2, .95), (1.8, 1), (3.66, .97)], roof=[(1.2, 1.28), (1.8, 1.36), (3.3, 1.34), (3.66, 1.26)], crown=.02, corner=(.12, .10), sq=(5., 6.), soft=.016, ws=(.98, .95, .04, .93), win=[dict(to="door", f=(1.46, 1.70), r=(2.48, 2.48), rad=.01), dict(f=(2.56, 2.56), r=(3.36, 3.24), rad=.02)], back=(2.42, 2.40, .14, .84), pillar=.030, trim=CHR, tw=.005),
        doors=[dict(name="door", y=(.26, .80, 1.34), f=(1.30, 1.30, 1.66), r=(2.52, 2.52, 2.50), handle=(2.40, .74, "flap"), sill=.05)], hood=dict(d=(.08, 1.16), hw=[(.1, .62), (1.1, .66)], rad=.03), trunk=dict(d=3.40, hw=.60, y=.66, rad=.03),
        cab=dict(lea=(.42, .24, .12), two=(.20, .14, .10), hip=(-.20, .44), rear=-.90, floor=.28, dash=.42, dashy=.90, back=-1.2, w=.64, sw=.22, sback=.56, seat="pleat", gauges="two", dstyle="flat", dface=GLOSS((.10, .10, .11)), wheel=(.33, .88, .14), miry=1.24, mirz=.22, hx=.33, clutch=True, carpet=(.20, .14, .10)), steer=dict(style="spoke2", r=.180, mark="S"),
        engine=dict(kind="i4", d=.58, y=.40, cov=GLOSS((.30, .30, .32))), radiator=(.26, .36, .60, .30), exhaust=dict(x=.30, y=.22, r=.022, tips=1), wheel=dict(style="steel", tread="rib", steel=GLOSS((.80, .80, .80)), rimlk=CHR, cap=.12, vents=0, mark="S"), brake=("disc", IRON, IRON), braker=("drum", IRON, IRON), build=build, after=after)


def kaze08():
    """2008 Sorano Kaze RS: the coupe built to go sideways, slim slot grille over a big mouth, riveted wide arches, gold mesh wheels on stretched tyres, a swan-neck wing, tow straps, a cage and a hydraulic handbrake, paired round tail lamps in a dark panel."""
    L = 4.46
    def build(c):
        h, f = c.half, c.fine; g = rr(-1, .40, .62, .66, .006); c.opening(g, depth=.04, tr=.003, trim=BLK)
        s = c.take(c.face(rr(.48, .82, .58, .68, .03), True, 1.5)); s.offset(-.002).put(c.glass, GLS); s.offset(-.05).put(h, metal((.30, .30, .32), .2)); s.offset(-.004).hem(h, BLK, .03); [round_lamp(h, c.tprobe.front(x, .63)[0] - (0, 0, .05), .032, Zf, HEAD, BLK, fine=f, deep=.04, bz=.004) for x in (.58, .72) if c.tprobe.front(x, .63)[0] is not None]
        g2 = rr(-1, .62, .22, .46, .04); c.opening(g2, depth=.08, tr=.004, trim=BLK); grille(c.lone, c.tprobe, lambda x, y: g2(np.abs(x), y) - .006, (-.62, .62, .22, .46), "mesh", BLK, .04, .04, .016, .003, f)
        s = c.take(c.face(rr(-.84, .84, .60, .74, .03), False, 1.3)); s.offset(-.02).put(h, GLOSS((.05, .05, .055))); s.offset(-.003).hem(h, BLK, .02); sorano_tails(c, .72, .67, .048, .13, f)
        c.side_line([(.30, .26), (4.30, .26)], .010, .006, BLK)
    def after(c):
        p = c.lone; f = c.fine; L2 = c.L2; CF = look(PLAIN, (.05, .05, .055), .25); GD = GLOSS((.80, .66, .20))
        for zw in (c.S["zf"], c.S["zr"]):   # rivets round the bolt-on arches
            for a in np.linspace(.15, np.pi - .15, 14): r_ = c.S["R"] + .10; P, n = c.tprobe.side(float(zw + r_ * np.cos(a)), float(c.S["R"] + r_ * np.sin(a) * .95)); (bolt(p, P, n, .006, STEEL) if P is not None else None)
        box(p, (0, .16, L2 - .16), (.70, .006, .08), CF, None, .004)
        for s_ in (-1, 1): tube(p, [(s_ * .30, .76, -L2 + .58), (s_ * .32, 1.06, -L2 + .52), (s_ * .32, 1.10, -L2 + .42)], .016, CF, 10)
        loft(p, [np.array([(x, 1.12, -L2 + .54), (x, 1.135, -L2 + .40), (x, 1.12, -L2 + .26), (x, 1.10, -L2 + .40)]) for x in np.linspace(-.80, .80, 21)], CF, closed=True, cap0=True, cap1=True)
        for s_ in (-1, 1): box(p, (s_ * .81, 1.10, -L2 + .40), (.006, .06, .16), CF, None, .003)
        for z_, d_ in ((L2 + .02, 1), (-L2 - .02, -1)): box(p, (.34, .30, z_), (.022, .045, .010), look(PLAIN, (.85, .10, .10), .6), None, .004)   # tow straps
        for k in (0, 1): tube(p, catmull([(-.55 + .55 * k - .25, .60, .30), (-.55 + .55 * k, 1.20, .10), (-.55 + .55 * k, 1.22, -.60), (-.55 + .55 * k, .55, -1.00)], 6), .020, GLOSS((.90, .90, .88)), 12) if False else None
        w = .62; tube(p, [(-w, .30, -.48), (-w, 1.0, -.48), (-.52, 1.20, -.46), (.52, 1.20, -.46), (w, 1.0, -.48), (w, .30, -.48)], .020, GLOSS((.90, .90, .88)), 12); tube(p, [(-w, .45, -.48), (.52, 1.18, -.47)], .018, GLOSS((.90, .90, .88)), 10)
        for s_ in (-1, 1): tube(p, [(s_ * .50, 1.18, -.46), (s_ * .56, .55, -1.40)], .018, GLOSS((.90, .90, .88)), 10); tube(p, [(s_ * w, 1.0, -.48), (s_ * .66, .95, .30), (s_ * .66, .50, .70)], .018, GLOSS((.90, .90, .88)), 10)
        cyl(p, (.12, .38, .10), (.12, .62, -.04), .012, GD, 10); ball(p, (.12, .64, -.05), .02, BLK, 12, 8)   # hydraulic handbrake
        P, n = c.tprobe.back(0, .48); plate(p, P + n * .02, n, num="KAZE RS", w=.14, h=.07)
        for t, sz, d, y, lk in (("KAZE RS", .075, 2.10, .539, GLOSS((.95, .95, .92))), ("SIDEWAYS SUNDAYS", .040, 3.40, .605, GLOSS((.95, .95, .92)))): c.sign(None if d > 3 else "door", t, sz, d, y, lk)
    stripe = lambda P, c: np.minimum.reduce([.05 - np.abs(P[:, 1] - (.42 + .25 * np.clip((c.L2 - P[:, 2]) / 4.4, 0, 1))), np.abs(P[:, 0]) - .78])
    return dict(slug="sorano-kaze", name="Kaze RS", maker="Sorano", year=2008, L=L, W=1.90, H=1.30, wb=2.60, foh=.86, R=.310, rim=.229, tw=.240, Rr=.312, rimr=.229, twr=.265, trf=1.60, trr=1.60, clr=.09, tint=[(stripe, GLOSS((.10, .40, .80)))],
        body=dict(ends=(.02, 4.44), plan=[(.02, .92), (.4, .985), (.9, 1), (1.6, .95), (3.0, .95), (3.6, 1), (4.44, .96)], rakef=[(0, .10), (.4, .01), (.7, 0), (1, .02)], raker=[(0, .04), (.4, 0), (.7, 0), (1, .02)], yb=[(.02, .20), (.5, .16), (1.2, .14), (3.6, .14), (4.1, .18), (4.44, .24)], ys=[(.02, .62), (.5, .72), (1.5, .74), (3.2, .76), (4.44, .78)], yc=[(.02, .60), (.5, .72), (1.5, .76), (3.6, .80), (4.44, .78)], tuck=[(0, .90), (.25, .97), (.55, 1), (.85, .99), (1, .94)], pt=4.2, soft=.016, corner=(.20, .22), sq=(4.0, 4.0)),
        af=dict(r=.36, h=.35, flare=(.060, .10)), ar=dict(r=.37, h=.36, flare=(.070, .10)), gh=dict(front=(1.52, 2.12), rear=(4.06, 3.30), hw=(.70, .58), plan=[(1.5, .94), (2.2, 1), (3.3, 1), (4.0, .92)], roof=[(1.5, 1.18), (2.2, 1.30), (3.3, 1.28), (4.0, .98)], crown=.03, corner=(.20, .22), sq=(4., 4.), soft=.016, ws=(.99, .95, .03, .93), win=[dict(to="door", f=(1.80, 2.18), r=(2.90, 2.80), rad=.02), dict(f=(2.98, 2.92), r=(3.66, 3.34), rad=.02)], back=(2.38, 2.34, .06, .90), pillar=.035, trim=BLK, tw=.005),
        doors=[dict(name="door", y=(.16, .76, 1.28), f=(1.62, 1.62, 2.10), r=(2.96, 2.96, 2.86), handle=(2.82, .72, "pull", PNT), sill=.06, framed=False)], hood=dict(d=(.06, 1.48), hw=[(.1, .62), (1.5, .68)], rad=.03), trunk=dict(d=3.96, hw=.60, y=.70, rad=.03),
        cab=dict(lea=(.06, .06, .065), two=(.10, .40, .80), hip=(-.32, .34), rear=None, floor=.20, dash=.30, dashy=.86, back=-1.0, w=.70, sw=.24, sback=.66, seat="bolster", headrest=True, gauges="two", dstyle="modern", dface=look(PLAIN, (.05, .05, .055), .25), wheel=(.36, .84, -.04), miry=1.14, mirz=.04, hx=.36, knob=ALU, clutch=True, radio=False), steer=dict(style="spoke3", r=.165, rim=tone((.06, .06, .065)), mark="S"),
        engine=dict(kind="i4", d=.86, y=.40, cov=GLOSS((.62, .06, .05))), radiator=(.28, .26, .48, .40), exhaust=dict(x=.36, y=.18, r=.045, tips=1), susp="coil", wheel=dict(style="mesh", tread="block", face=GD_ if False else GLOSS((.80, .66, .20)), rimlk=GLOSS((.80, .66, .20))), brake=("disc", IRON, GLOSS((.10, .40, .80))), build=build, after=after)


def voltaic_blade(c, y, x0, t, lk=HEAD, front=True, rim=BLK):
    """Voltaic's light blade: one thin lit bar across the car."""
    s = c.take(c.face(rr(-1, x0, y - t, y + t, min(t, .01) * .9), front, 1.5)); skin_lamp(c.half, s, lk, .012, rim, .002, fine=c.fine)
    if c.fine:   # the LED segments seen through the lens, a projector behind each end
        pr = c.tprobe.front if front else c.tprobe.back
        for x in np.linspace(.04, x0 * .86, max(4, int(x0 / .05))):
            P, n = pr(x, y)
            if P is not None: box(c.half, P - n * .010, (.010, t * .55, .003), look(EMIT, (1., .97, .92) if lk is HEAD else (1., .12, .06)), None, .001)
        P, n = pr(x0 - .10, y - t - .035)
        if P is not None and front: round_lamp(c.half, P, .026, n, HEAD, BLK, fine=True, deep=.03, bz=.004)
    return s


def voltaic_spat(c, y0, rise, r):
    """The seam of the half-cover over a rear wheel."""
    a = c.arches[1]; t = np.linspace(-r, r, 50); q, m = c.tprobe.line(c.tprobe.side, [(a["z"] + k, y0 + rise * np.sqrt(max(0, 1 - (k / r) ** 2)) ** .9) for k in t], .0005); tube(c.half, q, .0022, BLK, 6)


def spark57():
    """1957 Voltaic Spark: two years after the company began, a two-seat electric bubble car for the city, a single chrome light blade across the nose, the rear wheels half covered by spats and a wrap-round glass tail canopy over a shelf of batteries."""
    L = 2.92
    def build(c):
        h, f = c.half, c.fine; voltaic_blade(c, .50, .40, .016, HEAD, rim=CHR)
        for x in (.50,): lamps(c, [(x, .60, .045)], bz=.010)
        s = c.take(c.face(rr(-1, .26, .26, .34, .03), True)); s.offset(-.02).put(h, BLK); s.hem(h, CHR, .02)
        s = voltaic_blade(c, .44, .42, .012, TAIL, False, CHR)
        voltaic_spat(c, .40, .16, .33)
        bumper(c.lone, c.tub, .34, .022, .03, .022, fine=f)
        c.side_line([(.30, .56), (2.70, .60)], .005, .004, CHR)
    def after(c):
        p = c.lone; f = c.fine; P, n = c.tprobe.front(0, .64); torus(p, P + n * .002, n, .026, .003, CHR, 32, 8); torus(p, P + n * .002, n, .014, .002, look(EMIT, (.55, .80, 1.)), 24, 8)
        P, n = c.tprobe.back(0, .34); (plate(p, P + n * .02, n, num="SPK 57", w=.13, h=.065) if P is not None else None)
        c.sign(None, "VOLTAIC", .030, 2.30, .52, CHR, .0012); c.sign("door", "spark", .040, 1.40, .48, CHR, .0012)
        mirror(c.parts["door"], c.tprobe, float(c.z(1.05)), .74, "round", CHR)
        for i in range(3):   # the batteries on the shelf under the canopy
            o = np.array([-.26 + .26 * i, .68, -1.02]); box(p, o, (.11, .07, .10), GLOSS((.10, .14, .20)), None, .010); [cyl(p, o + (s_ * .06, .07, 0), o + (s_ * .06, .09, 0), .008, GLOSS((.85, .70, .10)), 12) for s_ in (-1, 1)]
    return dict(slug="voltaic-spark", name="Spark", maker="Voltaic", year=1957, L=L, W=1.40, H=1.34, wb=1.92, foh=.52, R=.255, rim=.127, tw=.125, trf=1.10, trr=.88, clr=.15, fwd=True, frx=.26,
        body=dict(ends=(0, 2.92), plan=[(0, .84), (.4, .97), (.9, 1), (2.5, .98), (2.92, .86)], rakef=[(0, .14), (.4, .02), (.7, .02), (1, .14)], raker=[(0, .03), (.4, .01), (.7, .02), (1, .10)], yb=[(0, .26), (.4, .22), (2.5, .22), (2.92, .34)], ys=[(0, .56), (.5, .70), (1.4, .74), (2.92, .66)], yc=[(0, .54), (.5, .70), (1.2, .76), (2.92, .66)], tuck=[(0, .88), (.25, .97), (.5, 1), (.75, .98), (1, .94)], pt=2.4, soft=.06, corner=(.50, .40), sq=(2.2, 2.4)),
        af=dict(r=.345, h=.325), ar=dict(r=.33, h=.09, p=2.2, y=.20), gh=dict(front=(.62, 1.20), rear=(2.84, 2.10), hw=(.62, .50), plan=[(.6, .95), (1.3, 1), (2.2, .94), (2.84, .76)], roof=[(.6, 1.18), (1.3, 1.34), (2.0, 1.30), (2.84, .80)], crown=.06, corner=(.40, .36), sq=(2.2, 2.4), soft=.05, ws=(.96, .82, .04, .96), win=[dict(to="door", f=(.90, 1.26), r=(1.86, 1.86), rad=.05)], back=(1.98, 2.10, .04, .96), br=.10, pillar=.028, trim=CHR, tw=.004),
        doors=[dict(name="door", y=(.24, .74, 1.30), f=(.80, .80, 1.24), r=(1.90, 1.90, 1.88), handle=(1.80, .68, "pull", CHR), sill=.06)], hood=dict(d=(.10, .58), hw=[(.1, .40), (.5, .50)], rad=.05),
        cab=dict(lea=(.86, .80, .66), two=(.62, .10, .10), hip=(-.22, .40), rear=None, floor=.26, dash=.40, dashy=.80, back=-1.2, w=.56, sw=.22, sback=.54, seat="pleat", gauges="one", dstyle="flat", dface=GLOSS((.62, .10, .10)), wheel=(.30, .80, .28), miry=1.20, mirz=.50, hx=.30, clutch=False, radio=False, carpet=(.30, .12, .10)), steer=dict(style="spoke2", r=.170, rim=tone((.90, .88, .82)), mark="V"),
        engine=dict(kind="ev", d=2.30, y=.40), exhaust=None, susp="coil", wheel=dict(style="steel", tread="rib", steel=GLOSS((.90, .88, .82)), rimlk=CHR, cap=.10, vents=0, mark="V"), brake=("drum", IRON, IRON), build=build, after=after)


def current94():
    """1994 Voltaic Current: an electric family van, one long wedge from nose to roof, a full-width light blade with a lit band under it, rear wheels half under spats, and a glass tail hatch that wraps into the roof."""
    L = 4.62
    def build(c):
        h, f = c.half, c.fine; voltaic_blade(c, .66, .72, .022, HEAD); s = c.take(c.face(rr(-1, .60, .30, .44, .03), True)); s.offset(-.02).put(h, BLK); s.hem(h, DARK, .02)
        voltaic_blade(c, .92, .74, .028, TAIL, False); voltaic_spat(c, .42, .20, .38)
        s = c.take(c.side(lambda z, y: rrect([c.z(1.04) - z, z - c.z(1.22), y - .82, .92 - y], .02))); c.panel(h, s.cut(lambda P, A: np.ones(len(P))), PNT, BLK, .02)  # charge flap
        c.side_line([(.20, .34), (4.40, .34)], .030, .008, GLOSS((.20, .22, .25)))
    def after(c):
        p = c.lone; P, n = c.tprobe.front(0, .56); (torus(p, P + n * .002, n, .030, .0035, CHR, 32, 8) if P is not None else None)
        P, n = c.tprobe.back(0, .56); (plate(p, P + n * .02, n, num="VC 1994", w=.14, h=.07) if P is not None else None)
        c.sign(None, "VOLTAIC CURRENT", .036, 3.70, .48, GLOSS((.20, .22, .25)), .0012); c.sign("door_front", "ELECTRIC", .040, 1.60, .48, tone((.15, .40, .62)), .0012)
        mirror(c.parts["door_front"], c.tprobe, float(c.z(1.16)), .99, "modern", PNT)
        for i in range(4):   # the floor batteries, seen from the side
            box(p, (0, .18, .60 - .52 * i), (.52, .04, .24), GLOSS((.10, .14, .20)), None, .010)
    return dict(slug="voltaic-current", name="Current", maker="Voltaic", year=1994, L=L, W=1.84, H=1.70, wb=2.86, foh=.86, R=.320, rim=.191, tw=.195, trf=1.56, trr=1.44, clr=.14, fwd=True,
        body=dict(ends=(0, 4.62), plan=[(0, .90), (.5, .98), (1.0, 1), (4.2, 1), (4.62, .94)], rakef=[(0, .14), (.4, .02), (.7, 0), (1, .03)], raker=[(0, .04), (.4, 0), (.7, 0), (1, .02)], yb=[(0, .26), (.5, .20), (4.2, .20), (4.62, .30)], ys=[(0, .66), (.5, .86), (1.2, .98), (4.62, 1.00)], yc=[(0, .64), (.5, .88), (1.2, 1.00), (4.62, 1.02)], tuck=[(0, .92), (.3, .99), (.6, 1), (1, .96)], pt=3.4, soft=.03, corner=(.30, .26), sq=(3.0, 3.2)),
        af=dict(r=.36, h=.36), ar=dict(r=.38, h=.09, p=2.2, y=.22), gh=dict(front=(.58, 1.60), rear=(4.56, 3.70), hw=(.80, .76), plan=[(.58, .92), (1.6, 1), (4.3, 1), (4.56, .96)], roof=[(.58, 1.12), (1.6, 1.68), (3.6, 1.70), (4.56, 1.60)], crown=.04, corner=(.28, .24), sq=(3., 3.), soft=.03, ws=(.98, .90, .04, .95), win=[dict(to="door_front", f=(1.30, 1.84), r=(2.30, 2.30), rad=.02), dict(f=(2.40, 2.40), r=(3.60, 3.60), rad=.02)], back=(2.30, 2.34, .04, .96), br=.06, pillar=.030, trim=BLK, tw=.004),
        doors=four(1.06, 0, 2.34, (3.56, 3.56), 1.00, 1.66, .96, "flush", "slide", tops=(.80, 0)), hood=dict(d=(.10, .56), hw=[(.1, .60), (.8, .72)], rad=.03),
        cab=dict(lea=(.40, .42, .45), two=(.20, .22, .25), hip=(-.05, .52), rear=-.75, floor=.30, dash=.62, dashy=.98, back=-1.6, w=.72, sw=.24, sback=.62, seat="plain", headrest=True, gauges="digital", dstyle="modern", dface=tone((.20, .22, .25)), wheel=(.38, .98, .30), miry=1.50, mirz=.40, hx=.38, shift="console", clutch=False, radio=True, carpet=(.25, .26, .28)), steer=dict(style="modern", r=.185, rim=tone((.20, .22, .25)), mark="V"),
        engine=dict(kind="ev", d=.50, y=.42), exhaust=None, susp="coil", wheel=dict(style="disc", tread="modern", face=metal((.80, .82, .84), .22), rimlk=metal((.8, .82, .84), .2), marklk=tone((.15, .40, .62))), brake=("disc", IRON, IRON), braker=("drum", IRON, IRON), build=build, after=after)


def arc24():
    """2024 Voltaic Arc: the company's own grand tourer, a low fastback whose glass roof runs right down into the tail, a single light blade nose to nose and tail to tail, rear wheels half hidden behind aero covers, no grille at all."""
    L = 4.92
    def build(c):
        h, f = c.half, c.fine; voltaic_blade(c, .66, .82, .007, HEAD); s = c.take(c.face(rr(-1, .66, .20, .30, .03), True)); s.offset(-.03).put(h, BLK); s.hem(h, GLOSS((.04, .04, .05)), .03)
        voltaic_blade(c, .80, .86, .010, TAIL, False); s = c.take(c.face(rr(-1, .70, .20, .34, .02), False)); s.offset(-.02).put(h, GLOSS((.04, .04, .05))); s.hem(h, BLK, .02)
        voltaic_spat(c, .38, .22, .40)
        s = c.take(c.side(lambda z, y: rrect([c.z(4.18) - z, z - c.z(4.36), y - .64, .72 - y], .02))); c.panel(h, s.cut(lambda P, A: np.ones(len(P))), PNT, BLK, .02)  # charge flap
        for y in np.linspace(.22, .28, 4): P, n = c.tprobe.front(0, y); (box(c.lone, P - n * .03, (.62, .006, .02), GLOSS((.06, .06, .065)), rot(Xl, -25), .002) if P is not None else None)   # active shutters in the lower intake
        c.side_line([(.30, .70), (1.10, .76), (3.6, .80), (4.80, .84)], .003, .0025, PNT)   # the shoulder crease
        for x in (.36,): P, N = c.tprobe.line(c.tprobe.down, [(x, z) for z in np.linspace(c.z(.20), c.z(1.10), 24)]); tube(c.half, P, .0022, BLK, 6)   # frunk lid seams
        c.side_line([(.40, .21), (4.60, .21)], .030, .008, GLOSS((.04, .04, .05)))   # the battery sill, below the doors' bottom edge so they clear it
    def after(c):
        p = c.lone; P, n = c.tprobe.front(0, .58); (torus(p, P + n * .002, n, .028, .003, metal((.80, .82, .85), .1), 32, 8) if P is not None else None)
        P, n = c.tprobe.back(0, .48); (plate(p, P + n * .02, n, num="ARC 24", w=.14, h=.07) if P is not None else None)
        P, n = c.tprobe.back(0, .72); (text(p, "VOLTAIC", .030, P + n * .004, -Xl, Yu, metal((.80, .82, .85), .1), .0015) if P is not None else None)
        mirror(c.parts["door_front"], c.tprobe, float(c.z(1.56)), .88, "modern", PNT)
        box(p, (0, .97, .30), (.16, .10, .006), look(EMIT, (.30, .45, .60)), rot(Xl, -60), .006)   # the big screen
    return dict(slug="voltaic-arc", name="Arc", maker="Voltaic", year=2024, L=L, W=1.96, H=1.40, wb=3.00, foh=.92, R=.360, rim=.254, tw=.255, trf=1.66, trr=1.50, clr=.13,
        body=dict(ends=(0, 4.92), plan=[(0, .88), (.5, .97), (1.1, 1), (3.6, 1), (4.4, .96), (4.92, .88)], rakef=[(0, .14), (.4, .02), (.7, 0), (1, .06)], raker=[(0, .06), (.4, 0), (.7, 0), (1, .04)], yb=[(0, .22), (.5, .17), (4.4, .17), (4.92, .28)], ys=[(0, .66), (.6, .80), (.95, .83), (1.4, .81), (3.6, .82), (4.92, .86)], yc=[(0, .64), (.6, .79), (1.4, .81), (4.92, .87)], tuck=[(0, .90), (.3, .98), (.6, 1), (1, .95)], pt=3.6, soft=.03, corner=(.30, .26), sq=(3., 3.2)),
        af=dict(r=.45, h=.43), ar=dict(r=.42, h=.09, p=2.2, y=.22), gh=dict(front=(1.20, 2.14), rear=(4.80, 3.70), hw=(.78, .62), plan=[(1.3, .94), (2.3, 1), (3.6, .98), (4.8, .80)], roof=[(1.2, 1.10), (2.2, 1.40), (3.4, 1.39), (4.8, .90)], crown=.04, corner=(.30, .26), sq=(3., 3.), soft=.03, ws=(.98, .86, .03, .96), win=[dict(to="door_front", f=(1.66, 2.20), r=(3.00, 3.00), rad=.02), dict(to="door_rear", f=(3.06, 3.06), r=(3.92, 3.56), rad=.03)], back=(2.02, 2.22, .04, .98), br=.08, pillar=.028, trim=BLK, tw=.004),
        doors=four(1.36, 0, 3.02, (3.50, 3.74), .84, 1.38, .80, "flush", "front", tops=(.90, 0)), hood=dict(d=(.12, 1.16), hw=[(.1, .62), (1.2, .74)], rad=.03), trunk=dict(d=4.84, hw=.66, y=.76, rad=.03),
        cab=dict(lea=(.86, .85, .82), two=(.20, .22, .25), hip=(-.30, .40), rear=-1.28, floor=.24, dash=.56, dashy=.88, back=-1.1, w=.72, sw=.24, sback=.62, seat="bolster", headrest=True, gauges="screen", glow=(.55, .80, 1.0), dstyle="modern", dface=tone((.10, .11, .12)), wheel=(.38, .86, .06), miry=1.30, mirz=.12, hx=.38, shift="none", clutch=False, radio=False, tunnel=.12, carpet=(.30, .31, .33)), steer=dict(style="modern", r=.175, rim=tone((.10, .11, .12)), mark="V"),
        engine=dict(kind="ev", d=.60, y=.38), exhaust=None, susp="coil", wheel=dict(style="turbine", tread="modern", n=14, face=metal((.30, .31, .33), .2), rimlk=metal((.30, .31, .33), .2), lugs=0), brake=("disc", IRON, GLOSS((.15, .40, .62))), build=build, after=after)


def packwood_mascot(q, o, lk=CHR):
    """Packwood's winged figure on the radiator cap."""
    tube(q, catmull([o, o + (0, .045, .015), o + (0, .075, -.03), o + (0, .10, -.02)], 6), [.018] * 6 + [.012] * 6 + [.007] * 7, lk, 14); ball(q, o + (0, .115, -.005), (.012, .014, .022), lk, 16, 10); [prism(q, fillet([(0, 0), (-.09, .07), (-.19, .10), (-.12, .01), (-.02, -.015)], .008, 3), o + (s * .010, .06, -.02), Zf, unit((s * .7, .7, 0)), .004, lk, .001) for s in (-1, 1)]


def tall_shell(c, x, y0, y1, d=.04, lk=CHR):
    """A modern Packwood's upright radiator shell: a tall chrome frame standing proud of the nose, vertical bars inside, the mascot on its cap."""
    g = rr(-x, x, y0, y1, .03); c.opening(g, depth=.06, tr=.006, trim=lk); grille(c.lone, c.tprobe, lambda a, b: g(a, b) - .006, (-x, x, y0, y1), "bars", lk, .016, .05, .02, .004, c.fine)
    P, n = c.tprobe.front(0, y1); o = P + (0, .006, .01); box(c.lone, o + (0, .012, -.03), (x + .018, .014, .05), lk, None, .010); return o + (0, .026, -.02)


def carlisle40():
    """1940 Packwood Carlisle: the last Packwood with running boards, a tall chrome radiator shell with fine shutters and the winged mascot, headlamps sunk into the noses of separate wings, and the two-tone split at the belt, dark wings and sills under a lighter body."""
    L = 5.30
    def build(c):
        h, f = c.half, c.fine; S = c.S; zf, zr = c.L2 - S["zf"], c.L2 - S["zr"]; LO = GLOSS((.10, .12, .16))
        rad_shell(c, .50, .22, .42, 1.10, CHR, mark="P", slats=True, crown=3.0, peak=.06)
        bonnet(c, .66, 1.82, .60, .62, .23, .44, 1.10, 1.16, PNT, 0, 2.6)
        fender(h, [(c.z(.04), .46), (c.z(.10), .68), (c.z(.30), .88), (c.z(zf), .93), (c.z(1.26), .88), (c.z(1.66), .62), (c.z(1.98), .42)], [.36, .34, .34, .36, .42, .58, .62], .92, .070, [.06, .10, .11, .11, .10, .05, .02], LO, f, LO, .6)
        fender(h, [(c.z(zr - .66), .42), (c.z(zr - .46), .62), (c.z(zr - .22), .84), (c.z(zr + .05), .90), (c.z(zr + .34), .82), (c.z(zr + .60), .56), (c.z(zr + .70), .42)], [.64, .63, .63, .63, .63, .62, .62], .94, .052, [.02, .05, .09, .12, .13, .12, .10], LO, f, LO, .6)
        runningboard(c, 1.98, zr - .66, .40, .62, .92)
        P = np.array([.62, .86, float(c.z(.26))]); round_lamp(h, P, .088, unit((0, .05, 1)), HEAD, CHR, fine=f, deep=.10, bz=.014, dome=.30)   # lamps in the wing noses
        drum_lamp(h, (.44, .82, float(c.z(.40))), .030, Zf, CHR, .05, f, IND)
        for y in (.42,): x = np.linspace(-.92, .92, 33); loft(c.lone, [np.array([(a, y + b, c.L2 - .02 - .08 * (abs(a) / .92) ** 2.5 + e) for b, e in ((-.032, 0), (-.016, .014), (.016, .014), (.032, 0))]) for a in x], CHR, cap0=True, cap1=True, crease=30)
        loft(c.lone, [np.array([(a, .50 + b, -c.L2 + .02 + .05 * (abs(a) / .92) ** 2.5 - e) for b, e in ((-.030, 0), (-.015, .013), (.015, .013), (.030, 0))]) for a in np.linspace(-.92, .92, 33)], CHR, cap0=True, cap1=True, crease=30, flip=True)
        P = np.array([.66, .78, -c.L2 + .34]); round_lamp(h, P, .040, unit((0, .2, -1)), TAIL, CHR, fine=f, deep=.04, bz=.008)
        c.side_line([(.56, 1.10), (4.40, 1.10)], .010, .006, CHR)
        for k in range(4): c.side_line([(.66 + .04 * k, .96), (1.70, .96)] if False else [(1.10, .92 + .025 * k), (1.72, .92 + .025 * k)], .005, .004, CHR)   # bonnet louvre spears
    def after(c):
        p = c.lone; f = c.fine; S = c.S; packwood_mascot(p, c.mascot)
        script(p, c.tprobe, c.tprobe.back, (0, .92), "Packwood", .060, CHR); plate(p, (-.52, .62, -c.L2 + .07), -Zf, num="P 1940", w=.14, h=.06, bg=(.92, .90, .80), fg=(.12, .12, .14))
        o = np.array([0, .84, -c.L2 + .30]); box(p, o, (.46, .22, .14), GLOSS((.10, .12, .16)), None, .02); [box(p, o + (x, 0, -.002), (.016, .205, .126), tone((.30, .16, .08)), None, .003) for x in (-.24, .24)]   # trunk on its rack
        mirror(c.parts["door_front"], c.tprobe, float(c.z(2.46)), 1.12, "round", CHR)
    two = lambda P, c: 1.02 - P[:, 1]
    return dict(slug="packwood-carlisle", name="Carlisle", maker="Packwood", year=1940, L=L, W=1.96, H=1.66, wb=3.40, foh=.80, R=.380, rim=.205, tw=.180, trf=1.50, trr=1.54, clr=.21, frx=.38, fry=.53, beam=True, tint=[(two, GLOSS((.10, .12, .16)))],
        body=dict(ends=(1.88, 4.96), plan=[(1.88, .56), (2.10, .76), (2.7, .83), (4.1, .84), (4.96, .76)], rakef=[(0, 0), (1, 0)], raker=[(0, .28), (.3, .09), (.6, .01), (1, 0)], yb=[(1.88, .50), (4.96, .54)], ys=[(1.88, 1.10), (2.1, 1.12), (4.3, 1.12), (4.96, 1.06)], yc=[(1.88, 1.16), (2.1, 1.17), (4.5, 1.15), (4.96, 1.04)], tuck=[(0, .94), (.3, .985), (.6, 1), (1, .99)], pt=2.6, soft=.03, corner=(.08, .44), sq=(7., 2.8)),
        af=dict(cut=False), ar=dict(r=.42, h=.42), gh=dict(front=(2.16, 2.34), rear=(4.62, 4.34), hw=(.76, .66), plan=[(2.1, .96), (2.7, 1), (4.1, 1), (4.6, .94)], belt=[(2.1, 1.12), (4.6, 1.12)], roof=[(2.1, 1.60), (3.1, 1.66), (4.4, 1.60)], crown=.06, corner=(.16, .42), sq=(4.5, 3.0), soft=.05, bulge=.004, ws=(.92, .90, .10, .90), win=[dict(to="door_front", f=(2.40, 2.44), r=(3.00, 3.00), rad=.04, v0=.09, v1=.86), dict(to="door_rear", f=(3.08, 3.08), r=(3.66, 3.66), rad=.04, v0=.09, v1=.86), dict(f=(3.76, 3.76), r=(4.12, 4.20), rad=.06, v0=.10, v1=.84)], back=(2.38, 2.38, .30, .72), pillar=.05, trim=CHR, tw=.006, beltr=.008, beltlk=CHR, liner=(.42, .38, .30)),
        doors=[dict(name="door_front", y=(.5, 1.12, 1.64), f=(2.30, 2.30, 2.36), r=(3.04, 3.04, 3.04), handle=(2.92, 1.04, "tee"), sill=.04, rad=.03), dict(name="door_rear", y=(.5, 1.12, 1.64), f=(3.04, 3.04, 3.04), r=(3.74, 3.74, 3.74), handle=(3.62, 1.04, "tee"), sill=.04, rad=.03, hang="rear")],
        cab=dict(lea=(.46, .40, .32), two=(.36, .30, .24), hip=(-.30, .80), rear=-1.36, floor=.56, dash=.26, dashy=1.14, back=-2.0, w=.70, bench=True, sback=.52, seat="pleat", gauges="two", dstyle="flat", dface=GLOSS((.40, .26, .14)), dtop=(.40, .26, .14), wheel=(.36, 1.10, -.06), miry=1.54, mirz=.10, shift="column", hx=.36, radio=True, tunnel=.0, carpet=(.18, .16, .14)), steer=dict(style="banjo", r=.215, tilt=36, mark="P"),
        engine=dict(kind="i8", d=1.30, y=.80, cov=GLOSS((.10, .12, .16)), under=1.07), radiator=(.18, .52, .94, .71), exhaust=dict(x=.42, y=.38, r=.024, tips=1), wheel=dict(style="disc", tread="rib", wall=WW(.06, .70), mark="P", marklk=GOLD), brake=("drum", BLK, BLK), wipe=((.44, 100),), wl=.24, wy=.30, build=build, after=after)


def clermont62():
    """1962 Packwood Clermont town car: long and flat, the upright radiator shell standing proud of a full-width grille, chrome brows that carry each wing from lamp to fin so they still read as separate wings, two-tone split at the belt, a padded formal roof over a divider."""
    L = 5.74
    def build(c):
        h, f = c.half, c.fine; c.mas = tall_shell(c, .17, .40, .82)
        g = rr(.22, .66, .46, .62, .02); grl(c, lambda x, y: g(np.abs(x), y), (-.66, .66, .46, .62), "egg", CHR, .036, .006, .02, .03, .008)
        lamps(c, [(.76, .64, .072), (.90, .64, .060)], bz=.016)
        bumper(c.lone, c.tub, .40, .10, .07, .06, fine=f, style="box"); bumper(c.lone, c.tub, .42, .10, .06, .06, front=False, fine=f, style="box")
        s = c.take(c.face(rr(.40, .96, .54, .80, .02), False, 1.3)); skin_lamp(h, s, TAIL, .04, CHR, .006, (1, .02), fine=f)
        for y0 in (.88,): c.side_line([(.10, y0), (5.60, y0 - .02)], .016, .012, CHR)   # the wing brows
        c.side_line([(1.30, .30), (4.40, .30)], .030, .008)
        t = np.linspace(-.44, .44, 40); P, N = c.tprobe.line(c.tprobe.side, [(c.S["zr"] + a, .40 + .30 * np.sqrt(max(0, 1 - (a / .46) ** 2)) ** .8) for a in t], .0006); tube(h, P, .0024, BLK, 6)
    def after(c):
        c.fender_name("CLERMONT")
        p = c.lone; f = c.fine; packwood_mascot(p, c.mas)
        script(p, c.tprobe, c.tprobe.back, (0, .86), "Packwood", .070, CHR); P, n = c.tprobe.back(0, .48); plate(p, P + n * .012, n, num="CLR 62")
        mirror(c.parts["door_front"], c.tprobe, float(c.z(2.40)), .92, "round", CHR)
        o = np.array([0, .84, -.98]); box(p, o, (.74, .26, .02), GLOSS((.12, .08, .06)), None, .01); box(p, o + (0, .34, 0), (.70, .08, .008), GLS, None, .004)   # the divider and its glass
        for s_ in (-1, 1): P, n = c.probe.side(float(c.z(3.98)), 1.22); (lathe(p, [(0, .0), (.035, .0), (.035, .006), (0, .01)], P * (s_, 1, 1), n * (s_, 1, 1), GOLD, 24) if P is not None else None)
    two = lambda P, c: .90 - P[:, 1]
    top = lambda P, c: np.minimum(P[:, 1] - 1.04, P[:, 2] + 1.6)
    return dict(slug="packwood-clermont", name="Clermont", maker="Packwood", year=1962, L=L, W=2.02, H=1.44, wb=3.38, foh=1.02, R=.370, rim=.190, tw=.215, trf=1.62, trr=1.60, clr=.16, tint=[(two, GLOSS((.06, .07, .09))), (top, look(PLAIN, (.05, .05, .06), .6))],
        body=dict(ends=(.04, 5.70), plan=[(.04, .96), (.9, .99), (2.0, 1), (4.6, 1), (5.70, .97)], rakef=[(0, .02), (.3, .0), (.7, .0), (1, .02)], raker=[(0, .02), (.3, 0), (.7, 0), (1, .02)], yb=[(.04, .36), (.6, .29), (1.3, .25), (4.6, .25), (5.2, .30), (5.70, .38)], ys=[(.04, .86), (.6, .90), (2.0, .91), (4.6, .90), (5.70, .90)], yc=[(.04, .80), (.6, .84), (2.0, .88), (2.4, .90), (4.6, .89), (5.70, .86)], tuck=[(0, .90), (.2, .97), (.5, 1), (.8, .99), (1, .93)], pt=4.6, soft=.018, corner=(.14, .16), sq=(4.0, 4.0)),
        ar=dict(r=.44, h=.36), af=dict(r=.43, h=.40), gh=dict(front=(2.20, 2.76), rear=(4.70, 4.24), hw=(.80, .70), plan=[(2.2, .92), (2.8, 1), (4.2, 1), (4.7, .94)], roof=[(2.2, 1.34), (2.8, 1.44), (4.2, 1.43), (4.7, 1.34)], crown=.03, corner=(.30, .34), sq=(3.0, 3.0), soft=.025, ws=(.99, .94, .02, .93), win=[dict(to="door_front", f=(2.44, 2.82), r=(3.30, 3.30), rad=.02), dict(to="door_rear", f=(3.38, 3.38), r=(3.96, 3.96), rad=.02)], back=(2.40, 2.36, .10, .80), pillar=.034, tw=.006),
        doors=four(2.30, 0, 3.34, (4.02, 4.02), .90, 1.40, .84, "pull", "rear", tops=(.48, 0)), hood=dict(d=(.10, 2.10), hw=[(.1, .70), (2.1, .78)], rad=.05), trunk=dict(d=4.74, hw=.70, y=.62, rad=.05),
        cab=dict(lea=(.20, .14, .12), two=(.62, .56, .48), hip=(-.40, .54), rear=-1.40, floor=.28, dash=.34, dashy=1.00, back=-1.6, w=.80, bench=True, sback=.62, seat="tuck", gauges="strip", dface=GLOSS((.30, .22, .14)), wheel=(.40, .94, .02), miry=1.30, mirz=.06, shift="column", carpet=(.30, .26, .22), hx=.40), steer=dict(style="horn", r=.210, rim=GLOSS((.20, .14, .12)), mark="P"),
        engine=dict(kind="v8", d=1.30, y=.50, cov=GLOSS((.10, .10, .10))), radiator=(.30, .40, .80, .46), exhaust=dict(x=.52, y=.28, r=.030, tips=2), wheel=dict(style="disc", tread="rib", wall=WW(.05, .62), mark="P", marklk=GOLD), build=build, after=after)


def ashgrove72():
    """1972 Packwood Ashgrove hearse: a Packwood chassis stretched for the last ride, the tall radiator shell and mascot, chrome wing brows, blind quarters with landau bars, a raised roof, a rear door hinged at the side and a casket deck with rollers and brass rails inside."""
    L = 6.30
    def build(c):
        h, f = c.half, c.fine; c.mas = tall_shell(c, .17, .40, .82)
        g = rr(.22, .66, .46, .62, .02); grl(c, lambda x, y: g(np.abs(x), y), (-.66, .66, .46, .62), "egg", CHR, .036, .006, .02, .03, .008)
        lamps(c, [(.80, .62, .080)], bz=.016)
        bumper(c.lone, c.tub, .40, .10, .07, .06, fine=f, style="box"); bumper(c.lone, c.tub, .42, .10, .06, .06, front=False, fine=f, style="box")
        s = c.take(c.face(rr(.68, .96, .40, .82, .02), False, 1.3)); skin_lamp(h, s, TAIL, .04, CHR, .006, (1, .02), fine=f)
        c.side_line([(.10, .88), (6.16, .86)], .016, .012, CHR); c.side_line([(1.30, .30), (4.60, .30)], .030, .008)
    def after(c):
        c.fender_name("ASHGROVE")
        p = c.lone; f = c.fine; packwood_mascot(p, c.mas); L2 = c.L2
        script(p, c.tprobe, c.tprobe.back, (0, 1.20), "Packwood", .060, CHR); P, n = c.tprobe.back(-.40, .52); (plate(p, P + n * .012, n, num="ASH 72") if P is not None else None)
        mirror(c.parts["door_front"], c.tprobe, float(c.z(2.44)), .94, "round", CHR)
        for s_ in (-1, 1):   # landau bars on the blind quarters
            P, n = c.probe.side(float(c.z(5.40)), 1.36)
            if P is None: continue
            P = P * (s_, 1, 1); n = n * (s_, 1, 1); a = [P + (0, -.20, .40) + n * .01, P + (0, .02, .12) + n * .015, P + (0, .00, -.18) + n * .015, P + (0, -.16, -.40) + n * .01]
            tube(p, catmull(a, 8), .016, CHR, 14); lathe(p, [(0, 0), (.03, 0), (.03, .006), (0, .01)], P + n * .014, n, CHR, 20)
        for x in (-.40, .40):   # casket deck: rollers and rails
            for z in np.linspace(-.40, -2.60, 8): cyl(p, (x - .10, .58, z), (x + .10, .58, z), .020, CHR, 14)
            tube(p, [(x * 1.6, .64, -.30), (x * 1.6, .64, -2.70)], .010, BRASS, 10)
        box(p, (0, .52, -1.50), (.66, .04, 1.30), GLOSS((.18, .10, .06)), None, .01)
        for z in np.linspace(-.30, -2.80, 9): box(p, (0, 1.02, z), (.80, .40, .004), look(PLAIN, (.40, .42, .46), .8), None, .002) if False else None
        z0, z1 = float(c.z(3.52)), float(c.z(4.84))
        for x in (-.72, .72):   # curtains in the side windows, gathered in pleats
            for k, z in enumerate(np.linspace(z0, z1, 23)): box(p, (x + .006 * (k % 2), 1.22, z), (.006, .24, (z0 - z1) / 44 + .004), look(PLAIN, (.44, .46, .50), .9), None, .002)
    two = lambda P, c: .90 - P[:, 1]
    top = lambda P, c: P[:, 1] - 1.04
    return dict(slug="packwood-ashgrove", name="Ashgrove", maker="Packwood", year=1972, L=L, W=2.04, H=1.78, wb=3.90, foh=1.04, R=.380, rim=.190, tw=.225, trf=1.64, trr=1.62, clr=.17, tint=[(two, GLOSS((.04, .04, .05))), (top, look(PLAIN, (.04, .04, .05), .55))],
        body=dict(ends=(.04, 6.26), plan=[(.04, .96), (.9, .99), (2.0, 1), (5.2, 1), (6.26, .97)], rakef=[(0, .02), (.3, .0), (.7, .0), (1, .02)], raker=[(0, .02), (.3, 0), (.7, 0), (1, .01)], yb=[(.04, .36), (.6, .29), (1.3, .25), (5.2, .25), (5.8, .30), (6.26, .38)], ys=[(.04, .86), (.6, .90), (2.0, .91), (6.26, .92)], yc=[(.04, .80), (.6, .84), (2.0, .88), (2.4, .90), (6.26, .92)], tuck=[(0, .90), (.2, .97), (.5, 1), (.8, .99), (1, .95)], pt=4.6, soft=.018, corner=(.14, .16), sq=(4.0, 4.0)),
        ar=dict(r=.44, h=.38), af=dict(r=.43, h=.40), gh=dict(front=(2.24, 2.80), rear=(6.24, 6.10), hw=(.80, .76), plan=[(2.2, .92), (2.8, 1), (6.0, 1), (6.24, .96)], roof=[(2.2, 1.40), (2.8, 1.76), (6.0, 1.78), (6.24, 1.72)], crown=.03, corner=(.20, .20), sq=(3.6, 3.6), soft=.022, ws=(.99, .94, .02, .93), win=[dict(to="door_front", f=(2.48, 2.86), r=(3.36, 3.36), rad=.02), dict(f=(3.46, 3.46), r=(4.90, 4.90), rad=.03, v0=.10, v1=.80)], back=(2.80, 2.80, .30, .80), br=.04, pillar=.040, tw=.006),
        doors=[dict(name="door_front", y=(.20, .90, 1.70), f=(2.32, 2.32, 2.82), r=(3.40, 3.40, 3.40), handle=(3.26, .84, "pull"), sill=.08)], hood=dict(d=(.10, 2.14), hw=[(.1, .70), (2.1, .78)], rad=.05), trunk=dict(d=6.10, hw=.62, y=.50, rad=.04, open=88),
        cab=dict(lea=(.08, .08, .09), two=(.30, .30, .32), hip=(-.42, .54), rear=None, floor=.28, dash=.34, dashy=1.00, back=-1.6, w=.80, bench=True, sback=.62, seat="tuck", gauges="strip", dface=GLOSS((.12, .12, .13)), wheel=(.40, .94, .00), miry=1.40, mirz=.04, shift="column", carpet=(.16, .16, .18), hx=.40), steer=dict(style="horn", r=.210, rim=GLOSS((.08, .08, .09)), mark="P"),
        engine=dict(kind="v8", d=1.30, y=.50, cov=GLOSS((.10, .10, .10))), radiator=(.30, .40, .80, .46), exhaust=dict(x=.52, y=.28, r=.030, tips=1), wheel=dict(style="disc", tread="rib", wall=WW(.04, .62), mark="P", marklk=GOLD), build=build, after=after)


CARS.update({"packwood-carlisle": carlisle40, "packwood-clermont": clermont62, "packwood-ashgrove": ashgrove72, "voltaic-spark": spark57, "voltaic-current": current94, "voltaic-arc": arc24, "sorano-komachi": komachi77, "sorano-kaze": kaze08, "sorano-tenbin": kei90, "holloway-1250r": track97, "holloway-1250": roadster52, "holloway-spectre": wedge77, "kessick-voyager": motorhome78, "kessick-wayfarer": camper73, "kessick-woodie": woodie, "halden-brawler-09": brawler09, "halden-lakeshore-58": lakeshore58, "halden-brawler-87": brawler87, "calloway-limo": limo, "calloway-formal": formal38, "calloway-yacht": yacht, "garland-wrecker": wrecker, "garland-ambulance": ambulance, "garland-stepvan": stepvan})
