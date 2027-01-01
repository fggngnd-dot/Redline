"""The two power units that share the bay behind the cabin.

reactor_trash: a downdraft gasifier, laid out like the wartime Imbert units that ran cars on wood:
  sealed hopper over a hearth ringed with air nozzles, a throat under them, grate and ash pan below,
  then cyclone, gas cooler, filter and blower. A plasma collar on the hearth is the made-up part.
reactor_core: a small heat-pipe fission unit, laid out like NASA's KRUSTY test: solid core with eight
  sodium heat pipes, beryllium reflector, control drums with an absorber on one side, layered shield,
  Stirling engines in opposed pairs, and radiator fins.
"""
from kit import *
from shell import *
from lower import DK, DK2, BLK, CARB, TI, ALU, STEEL, GOLD, CHR, WHT, RED, YEL, TIME, TIMEHOT, led_strip, fan
from cabin import COPPER, BRASS, GREEN, REDL, AMB, gauge, can, along
from wheels import badge

C = np.array([0, 0, -.745])           # the middle of the main vessel
IRONR = look(METAL, (.42, .33, .28), .55); RUST = look(PLAIN, (.36, .19, .11)); BLUED = look(METAL, (.40, .38, .52), .30); BRICK = look(PLAIN, (.45, .28, .20))
FIRE = look(EMIT, (1, .42, .08)); FIRE2 = look(EMIT, (1, .72, .25)); CORE = look(EMIT, (.25, .95, 1)); CORE2 = look(EMIT, (.65, 1, 1))
BE = look(METAL, (.70, .72, .72), .38); SHIELD = look(PLAIN, (.80, .81, .80)); FROST = look(PLAIN, (.86, .92, .96)); HAZ = look(PLAIN, (.90, .68, .06))
UP = np.array([0, 1., 0])


def bay(skin, fine=True):
    """The bay both units sit in: walls, frame tubes, mounts, motor-gearbox under the back half."""
    p = Part("powerbay")
    xs = .425
    def sheet(P, lk):
        p.add(P, [(0, 1, 2), (0, 2, 3)], lk); p.add(P, [(0, 2, 1), (0, 3, 2)], lk)
    sheet([(-xs, .10, -.425), (xs, .10, -.425), (xs, .10, -1.10), (-xs, .10, -1.10)], BLK)
    for s in (1, -1):
        sheet([(s * xs, .10, -.425), (s * xs, .80, -.425), (s * xs * .80, .74, -1.12), (s * xs * .80, .10, -1.12)], DK2)
        sheet([(s * .215, .50, -1.12), (s * .215, .72, -1.12), (s * .165, .62, -1.79), (s * .165, .50, -1.79)], DK2)
        sheet([(s * xs * .80, .10, -1.12), (s * xs * .80, .74, -1.12), (s * .215, .72, -1.12), (s * .215, .10, -1.12)], DK2)
        # frame tubes with weld collars
        for a, b in (((s * .40, .14, -.44), (s * .315, .72, -1.10)), ((s * .40, .74, -.44), (s * .32, .16, -1.10)), ((s * .40, .74, -.44), (s * .32, .71, -1.10)), ((s * .21, .69, -1.14), (s * .165, .595, -1.77))):
            tube(p, [a, b], .012, TI, 10)
            for q in (a, b):
                ball(p, q, .017, TI, 10, 6)
        if fine:
            led_strip(p, [(s * .418, .60, -.45), (s * .345, .57, -1.09)], .005, (-s, 0, 0), TIME, 26)
            for k in range(3):  # quick-release mounts both units clamp to
                z = -.52 - .22 * k; box(p, (s * .30, .125, z), (.035, .022, .030), ALU, None, .004); cyl(p, (s * .30, .147, z), (s * .30, .160, z), .012, GOLD, 12, bevel=.002); tube(p, [(s * .30, .155, z), (s * .335, .165, z)], .004, RED, 8)
    zt = -1.738  # the trench floor steps up over the booster's bay
    sheet([(-.215, .505, -1.12), (.215, .505, -1.12), (.169, .505, zt), (-.169, .505, zt)], BLK); sheet([(-.169, .505, zt), (.169, .505, zt), (.169, .556, zt), (-.169, .556, zt)], BLK)
    sheet([(-.169, .556, zt), (.169, .556, zt), (.165, .556, -1.79), (-.165, .556, -1.79)], BLK)
    sheet([(-.165, .556, -1.79), (.165, .556, -1.79), (.165, .63, -1.79), (-.165, .63, -1.79)], BLK)
    # motor and gearbox on the rear axle line
    cyl(p, (-.20, .378, RZ), (.20, .378, RZ), .112, ALU, 32 if fine else 10, bevel=.010)
    for s in (1, -1):
        cyl(p, (s * .20, .378, RZ), (s * .285, .378, RZ), .062, STEEL, 24, bevel=.008)
    if fine:
        for k in range(12):
            torus(p, (-.165 + .03 * k, .378, RZ), (1, 0, 0), .113, .0035, STEEL, 36, 6)
        box(p, (0, .30, -1.02), (.15, .09, .09), DK, None, .012); text(p, "FLUX MOTOR 1.21", .02, (0, .505, -1.30), (1, 0, 0), (0, 0, -1), WHT) if False else None
        for k, lk in enumerate((RED, YEL, look(PLAIN, (.95, .45, .05)))):
            tube(p, along([(-.10 + .05 * k, .39, -1.02), (-.11 + .05 * k, .47, -1.08), (-.10 + .05 * k, .485, -1.18), (-.08 + .05 * k, .47, RZ)], 7), .009, look(PLAIN, (.95, .42, .05)), 9)
    return p


def flange(p, y, r, lk, n=14, t=.010, b=.0045):
    lathe(p, [(r - .02, 0), (r, 0), (r + .001, .001), (r + .001, t - .001), (r, t), (r - .02, t)], C + UP * y, UP, lk, 40)
    for k in range(n):
        a = 2 * np.pi * (k + .5) / n; bolt(p, C + UP * (y + t) + np.array([np.cos(a), 0, np.sin(a)]) * (r - .009), UP, b, STEEL, socket=False)


def weld(p, c, ax, r, lk=STEEL, n=48):
    torus(p, c, ax, r, .0022, lk, n, 5)


def rubbish(p, rng, y, r):
    """The fuel: cans, bottles, a banana skin, crumpled paper, a pizza slice, an apple core, a fish bone."""
    def at(i, rr=None):
        a = i * 2.39996 + .4; q = (rr if rr is not None else r * np.sqrt((i + .5) / 13)); return C + np.array([q * np.cos(a), y, q * np.sin(a)])
    def dirn():
        return unit(rng.normal(size=3) * (1, .45, 1))
    cols = [(.70, .10, .09), (.10, .35, .62), (.12, .48, .22), (.80, .55, .08)]
    for i in range(4):
        d = dirn(); can(p, at(3 * i + 1) - d * .04 + UP * rng.uniform(-.004, .022), d, look(METAL, cols[i], .32), .026, .094)
    for i, col in ((0, (.10, .30, .16)), (6, (.32, .17, .06)), (9, (.55, .68, .72))):  # bottles
        d = dirn(); lathe(p, [(0, 0), (.021, 0), (.023, .004), (.023, .075), (.009, .100), (.0085, .122), (.010, .123), (.010, .130), (0, .130)], at(i) - d * .06 + UP * .012, d, look(GLASS if False else METAL, col, .10), 16, 40)
    # crumpled paper balls
    for i, col in ((2, (.86, .85, .80)), (5, (.78, .70, .56)), (8, (.88, .88, .86)), (11, (.62, .72, .82)), (12, (.90, .86, .70))):
        nu, nv = 14, 9; q = Part(); ball(q, (0, 0, 0), .030, look(PLAIN, col), nu, nv); P, *_ = q.arrays()
        a = 2 * np.pi * np.arange(nu) / nu; b = np.radians(np.linspace(-90, 90, nv + 1)); rad = .030 * (1 + rng.uniform(-.24, .20, (nv + 1, nu))); rad[0] = rad[0, 0]; rad[-1] = rad[-1, 0]
        Q = np.stack([rad * np.cos(b)[:, None] * np.cos(a), rad * np.sin(b)[:, None], -rad * np.cos(b)[:, None] * np.sin(a)], -1).reshape(-1, 3) + at(i) + UP * rng.uniform(.0, .02)
        p.add(Q, ring_tris(nv + 1, nu), look(PLAIN, col), 12)
    # banana skin: four strips flopping from a stalk
    o = at(4, r * .32) + UP * .052; ban = look(PLAIN, (.90, .74, .14)); inn = look(PLAIN, (.93, .89, .70))
    for k in range(4):
        a = k * np.pi / 2 + .5; u = np.array([np.cos(a), 0, np.sin(a)]); v = np.array([-np.sin(a), 0, np.cos(a)]); t = np.linspace(0, 1, 10)
        L = o + np.outer(.072 * t, u) + np.outer(.020 * np.sin(np.pi * t * .8) - .038 * t ** 2, UP); w = .014 * np.sin(np.pi * np.clip(t * .85 + .12, 0, 1))[:, None]
        loft(p, np.stack([L - v * w, L + UP * .003, L + v * w], 1), ban, closed=False, crease=60); loft(p, np.stack([L - v * w - UP * .001, L + UP * .001, L + v * w - UP * .001], 1), inn, closed=False, crease=60, flip=True)
    tube(p, [o, o + (.004, .018, .003), o + (.010, .030, .006)], [.007, .005, .006], look(PLAIN, (.45, .34, .10)), 8)
    # pizza slice, apple core, fish bones
    o = at(10) + UP * .040; pl = fillet([(0, 0), (.036, .085), (-.036, .085)], .005, 3); B = rot((.3, 1, .2), 70) @ basis((.25, .93, .2))
    prism(p, pl, o, B[:, 0], B[:, 1], .006, look(PLAIN, (.93, .70, .22)), .001); tube(p, [o + B @ np.array([-.037, .084, .004]), o + B @ np.array([.037, .084, .004])], .0065, look(PLAIN, (.70, .45, .20)), 8)
    for x, yy in ((0, .035), (.012, .062), (-.014, .064)):
        cyl(p, o + B @ np.array([x, yy, .0055]), o + B @ np.array([x, yy, .0078]), .0085, look(PLAIN, (.68, .12, .07)), 12)
    d = dirn(); o = at(7) + UP * .035; lathe(p, [(0, -.030), (.017, -.026), (.020, -.018), (.008, -.004), (.008, .008), (.019, .021), (.015, .028), (0, .024)], o, d, look(PLAIN, (.86, .78, .55)), 14, 60)
    q = along([at(1, r * .62) + UP * .05, at(1, r * .3) + UP * .062, at(2, r * .7) + UP * .05], 6); tube(p, q, .0018, WHT, 6)
    for i in range(2, 11):
        for s in (1, -1):
            v = unit(np.cross(q[i + 1] - q[i], UP)) * s; tube(p, [q[i], q[i] + v * .016 * np.sin(np.pi * i / 12) + UP * .003], [.0011, .0005], WHT, 5)


def handwheel(p, c, ax, r, lk=RED):
    B = basis(ax); torus(p, c, ax, r, r * .13, lk, 24, 8); ball(p, c, r * .2, BRASS, 10, 6)
    for k in range(5):
        a = 2 * np.pi * k / 5; tube(p, [c, np.asarray(c) + r * (np.cos(a) * B[:, 0] + np.sin(a) * B[:, 1])], r * .08, lk, 6)


def pipe(p, pts, r, lk, per=9, n=14, flanges=True):
    q = along(pts, per); tube(p, q, r, lk, n)
    if flanges:
        for i, j in ((0, 1), (-1, -2)):
            d = unit(q[i] - q[j]); cyl(p, q[i] - d * .010, q[i], r * 1.42, STEEL, 18, bevel=.0015)
    return q


def trash(skin, fine=True):
    p = Part("reactor_trash"); rng = np.random.default_rng(100)
    f = lambda n, m: n if fine else m
    # ash pan and grate door
    lathe(p, [(0, .135), (.150, .135), (.158, .142), (.158, .215), (.150, .222)], C, UP, IRONR, f(48, 16))
    # hearth: fire-bricked waist, blued by heat, cut by the nozzle ring
    flange(p, .222, .172, IRONR)
    lathe(p, [(.150, .232), (.148, .262), (.122, .300), (.122, .322), (.150, .362), (.152, .372)], C, UP, BLUED, f(48, 16), 45)
    lathe(p, [(.1235, .303), (.1255, .306), (.1255, .316), (.1235, .319)], C, UP, FIRE, f(48, 16))      # plasma collar
    flange(p, .372, .172, IRONR)
    # nozzle manifold: seven air nozzles, as on the biggest Imbert hearths, each with a sight glass
    ym = .412; torus(p, C + UP * ym, UP, .188, .017, COPPER, f(56, 16), 12)
    lathe(p, [(.146, .382), (.146, .455)], C, UP, IRONR, f(48, 16))
    for k in range(7):
        a = 2 * np.pi * k / 7 + .2; u = np.array([np.cos(a), 0, np.sin(a)]); c = C + UP * ym
        cyl(p, c + u * .145, c + u * .182, .010, BRASS, 12); cyl(p, c + u * .204, c + u * .216, .0125, BRASS, 6, bevel=.001); cyl(p, c + u * .2155, c + u * .2175, .0085, FIRE2, 12)
        if fine:
            box(p, C + UP * .419 + u * .1475 + 0 * UP, (.0008, .030, .009), FIRE, np.stack([u, UP, np.cross(u, UP)], 1)) if k % 2 else None
    # hopper: riveted drum opening to a hexagonal throat of glass, full of rubbish
    flange(p, .455, .172, BRASS)
    lathe(p, [(.146, .465), (.150, .475), (.166, .560)], C, UP, COPPER, f(48, 16))
    if fine:
        for yy, rr, n in ((.478, .1505, 26), (.552, .1645, 28)):
            for k in range(n):
                a = 2 * np.pi * k / n; u = np.array([np.cos(a), 0, np.sin(a)]); ball(p, C + UP * yy + u * rr, .0036, BRASS, 7, 4)
    lathe(p, [(.170, .560), (.176, .562), (.176, .572), (.170, .574)], C, UP, BRASS, f(48, 16))
    for k in range(6):  # window posts
        a = 2 * np.pi * k / 6; u = np.array([np.cos(a), 0, np.sin(a)]); box(p, C + UP * .650 + u * .166, (.007, .082, .012), BRASS, np.stack([u, UP, np.cross(u, UP)], 1), .002)
    lathe(p, [(.170, .728), (.178, .730), (.178, .742), (.166, .746), (.158, .742), (.158, .728)], C, UP, BRASS, f(48, 16))
    lathe(p, [(.150, .590), (0, .585)], C, UP, RUST, f(36, 12)); 
    rubbish(p, rng, .612, .118)
    if fine:
        r2 = np.random.default_rng(7)
        for lay in (.655, .690):
            rubbish(p, r2, lay, .108)
        # a mesh cage over the top so the feed can't jam, and the lid swung back on its hinge
        for k in range(9):
            x = -.14 + .035 * k; h = np.sqrt(.158 ** 2 - x * x); 
            for a, b in (((x, .748, -h), (x, .748, h)), ((-h, .748, x), (h, .748, x))):
                tube(p, [C + a, C + b], .0016, STEEL, 5)
        for k in range(6):
            a = 2 * np.pi * (k + .5) / 6; u = np.array([np.cos(a), 0, np.sin(a)]); v = np.cross(u, UP); c = C + UP * .738 + u * .186
            box(p, c, (.010, .012, .008), IRONR, np.stack([u, UP, v], 1), .002); tube(p, [c + UP * .006, c + UP * .034], .0035, STEEL, 7); cyl(p, c + UP * .028, c + UP * .035, .0085, BRASS, 6, bevel=.001)
    # cyclone on the left: cone, inlet scroll, dust pot
    o = np.array([.285, 0, -.560]); f2 = f(28, 10)
    lathe(p, [(0, .150), (.036, .150), (.038, .156), (.038, .205), (.020, .212), (.018, .240), (.062, .420), (.062, .560), (.056, .572), (.026, .578), (.026, .640)], o, UP, IRONR, f2, 40)
    for y, r in ((.212, .026), (.420, .0645), (.560, .0645)):
        lathe(p, [(r - .006, -.004), (r, -.004), (r + .002, 0), (r, .004), (r - .006, .004)], o + UP * y, UP, BRASS, f2)
    pipe(p, [C + (.120, .250, .080), C + (.200, .300, .135), (.262, .42, -.545), (.268, .500, -.512)], .021, BLUED)
    # filter drum on the right, wing-nut lid
    o = np.array([-.285, 0, -.575])
    lathe(p, [(0, .165), (.066, .165), (.070, .172), (.070, .480), (.073, .484), (.073, .498), (.060, .512), (0, .518)], o, UP, look(PLAIN, (.20, .29, .20)), f(32, 10), 35)
    if fine:
        for y in (.23, .30, .37, .44):
            torus(p, o + UP * y, UP, .0705, .0028, look(PLAIN, (.17, .25, .17)), 32, 6)
        cyl(p, o + UP * .515, o + UP * .540, .006, BRASS, 10); box(p, o + UP * .533, (.022, .006, .003), BRASS, None, .002)
        text(p, "SOOT", .024, o + (-.0, .335, .0725), (1, 0, 0), UP, look(PLAIN, (.80, .74, .55)), .0006)
    # blower with its scroll
    o = np.array([-.255, .235, -.905]); fan(p, o + (0, 0, .022), (0, 0, 1), .055, 9, BRASS, IRONR); lathe(p, [(.060, -.035), (.072, -.028), (.072, .012), (.060, .018)], o, (0, 0, 1), IRONR, f(32, 10))
    pipe(p, [o + (.0, .060, -.01), (-.250, .37, -.88), (-.215, .408, -.845)], .017, COPPER)
    # over the back deck: cooler tubes looping side to side, twin stacks, header tanks
    ya = lambda z: float(skin.top_y([0.], [z])[0])
    zc = np.linspace(-1.185, -1.440, f(8, 4))
    for s in (1, -1):
        tube(p, [(s * .150, ya(-1.17) - .035, -1.165), (s * .135, ya(-1.46) - .030, -1.460)], .020, COPPER, 14); 
        for z in (-1.165, -1.460):
            ball(p, (s * (.150 if z > -1.3 else .135), ya(z) - .033, z), .0215, BRASS, 14, 8)
    for z in zc:
        t = ya(z); tube(p, along([(.142, t - .030, z), (.110, t + .012, z), (0, t + .026, z), (-.110, t + .012, z), (-.142, t - .030, z)], 6), .0095, COPPER, 10)
        if fine:
            for x in np.linspace(-.095, .095, 15):
                hy = t + .026 - .014 * (x / .11) ** 2; lathe(p, [(.0095, -.0006), (.0185, -.0006), (.0185, .0006), (.0095, .0006)], (x, hy, z), (1, 0, 0), BRASS, 12)
    pipe(p, [(.285, .640, -.560), (.300, .690, -.680), (.275, .700, -.98), (.180, ya(-1.17) - .070, -1.12), (.152, ya(-1.17) - .036, -1.170)], .019, COPPER)
    pipe(p, [(-.285, .50, -.640), (-.300, .60, -.76), (-.270, .690, -1.00), (-.180, ya(-1.17) - .070, -1.12), (-.152, ya(-1.17) - .036, -1.170)], .019, IRONR)
    for s in (1, -1):  # stacks
        b = np.array([s * .062, .54, -1.585]); t = np.array([s * .070, ya(-1.62) + .092, -1.665])
        pipe(p, [b, b + (0, .07, -.004), (b + t) / 2 + (0, .03, .004), t], .030, BLUED, 9, f(24, 10)); d = unit(t - (b + t) / 2)
        lathe(p, [(.030, 0), (.0345, .002), (.0345, .012), (.030, .016), (.0255, .014), (.0255, -.06), (0, -.06)], t - d * .012, d, CHR, f(28, 10), 30, col=[CHR[1]] * 5 + [(.03, .03, .03)] * 2)
        if fine:
            q = np.linspace(.30, .80, 12)
            for k in q:  # louvred heat shield
                c = b + (t - b) * k + (0, .012, .006); lathe(p, [(.0375, -.004), (.040, .004)], c, d, STEEL, 24); lathe(p, [(.0398, .004), (.0373, -.004)], c, d, STEEL, 24)
    box(p, (0, .600, -1.60), (.022, .035, .045), IRONR, None, .004)
    # instruments and plates
    if fine:
        B = np.stack([np.array([-1., 0, 0]), unit([0, .55, .84]) * (1, 1, -1), unit([0, .84, .55]) * (1, 1, 1)], 1); B[:, 1] = np.cross(B[:, 2], B[:, 0])
        for x, nm, fr in ((-.075, "PSI", .55), (0, "HEAT", .82), (.075, "GAS", .4)):
            gauge(p, (x, .700, -1.030), B, .028, fr, nm, BRASS, look(PLAIN, (.90, .86, .74)), .8); tube(p, along([(x, .690, -1.030), (x * .9, .62, -1.02), (x * .7, .55, -.93)], 6), .004, COPPER, 7)
        box(p, (0, .688, -1.040), (.125, .042, .006), look(PLAIN, (.26, .14, .08)), B, .003)
        for x, z, y in ((.205, -.90, .62), (-.205, -.93, .60)):
            handwheel(p, np.array([x, y, z]), (0, .8, -.6), .030); tube(p, [(x, y, z), (x * .75, y - .07, z + .05)], .007, BRASS, 8)
        prism(p, fillet([(-.052, -.017), (.052, -.017), (.052, .017), (-.052, .017)], .004, 3), C + (0, .518, .158), (1, 0, 0), (0, .985, .17), .002, BRASS, .0005)
        for t, y, z in (("FEED ME", .524, .1625), ("ANYTHING", .510, .1602)):
            text(p, t, .0125, C + (0, y, z), (1, 0, 0), (0, .985, .17), BLK, .0004)
        # wiring clipped along, copper feed lines
        for k in range(4):
            a = .6 + 1.5 * k; u = np.array([np.cos(a), 0, np.sin(a)]); tube(p, along([C + UP * .23 + u * .176, C + UP * .30 + u * .205, C + UP * .37 + u * .210, C + UP * .44 + u * .180], 6), .0045, COPPER, 7)
        # wood strapping and a poker on the side
        tube(p, [(.215, .20, -.93), (.215, .56, -.99)], .005, IRONR, 7); torus(p, (.215, .575, -.993), (0, 0, 1), .014, .004, IRONR, 16, 7)
        torus(p, C + UP * .575, UP, .1775, .003, TIME, 56, 6)
        torus(p, C + UP * .7265, UP, .1795, .003, TIME, 56, 6)
    return p


def trefoil(p, o, r, u, v, lk=BLK, bg=HAZ):
    n = np.cross(u, v); lathe(p, [(r * 1.12, 0), (r * 1.12, .0008), (0, .0008)], o, n, bg, 36); o = np.asarray(o) + n * .0012
    lathe(p, [(r * .17, 0), (0, .0001)], o, n, lk, 16)
    for k in range(3):
        a = np.radians(np.linspace(60 + 120 * k, 120 + 120 * k, 9)); q = np.r_[np.c_[np.cos(a), np.sin(a)] * r * .26, (np.c_[np.cos(a), np.sin(a)] * r)[::-1]]; P = o + np.outer(q[:, 0], u) + np.outer(q[:, 1], v)
        t = ear(q); p.raw(P, np.tile(n, (len(P), 1)), t, lk)


def core(skin, fine=True):
    p = Part("reactor_core"); f = lambda n, m: n if fine else m
    # base: layered shield (lithium hydride between steel), as on a space reactor
    lathe(p, [(0, .135), (.190, .135), (.196, .141), (.196, .170), (.190, .176)], C, UP, STEEL, f(56, 16))
    for k in range(4):
        y = .178 + .022 * k; lathe(p, [(.178, y), (.186, y + .001), (.186, y + .015), (.178, y + .016)], C, UP, SHIELD if k % 2 == 0 else ALU, f(56, 16))
    # pressure can, open round the middle to show the drums
    lathe(p, [(.182, .266), (.190, .268), (.190, .292), (.182, .294)], C, UP, STEEL, f(56, 16)); lathe(p, [(.182, .296), (0, .298)], C, UP, BE, f(40, 12))
    lathe(p, [(0, .602), (.182, .602)], C, UP, BE, f(40, 12)); lathe(p, [(.182, .604), (.191, .606), (.191, .632), (.184, .638), (.150, .638), (.148, .625)], C, UP, STEEL, f(56, 16))
    # twelve control drums: beryllium with a dark absorber on a third of the face, turned to run
    for k in range(12):
        a = 2 * np.pi * k / 12; u = np.array([np.cos(a), 0, np.sin(a)]); c = C + u * .150
        lathe(p, [(.0285, .300), (.0285, .600)], c, UP, BE, f(20, 8), hint=u); lathe(p, [(.0295, .305), (.0295, .595)], c, UP, look(PLAIN, (.055, .055, .065)), 8, hint=u, a0=a * 0 + 30 * (k % 3) - 60, a1=30 * (k % 3) + 60)
        if fine:
            lathe(p, [(.0300, .444), (.0300, .456)], c, UP, CORE if k % 2 else TIME, 20)
            cyl(p, c + UP * .632, c + UP * .668, .013, ALU, 14, bevel=.002); cyl(p, c + UP * .668, c + UP * .674, .005, GOLD, 8)
    # the core: nineteen hexagonal fuel blocks glowing in a reflector, standing proud in the open top
    lathe(p, [(.116, .300), (.116, .600)], C, UP, CORE, f(40, 12))
    lathe(p, [(.148, .625), (.128, .628), (.126, .690), (.120, .696), (.114, .690), (.112, .628)], C, UP, BE, f(48, 14))
    R = .0245
    for q in range(-2, 3):
        for r in range(-2, 3):
            if abs(q + r) <= 2:
                x, z = R * 1.78 * (q + r / 2), R * 1.78 * r * .866; ring = abs(q) + abs(r) + abs(q + r); h = .712 - .006 * ring + (.010 if ring == 0 else 0); c = C + np.array([x, 0, z])
                cyl(p, c + UP * .60, c + UP * h, R * .95, BE, 6, bevel=.002); cyl(p, c + UP * h, c + UP * (h + .003), R * .55, CORE2 if ring < 4 else CORE, 6)
                if fine:
                    lathe(p, [(R * .98, h - .030), (R * .98, h - .022)], c, UP, CORE, 6); tube(p, [c + UP * h, c + UP * (h + .010)], .004, GOLD, 8)
    if fine:  # guard cage bows
        for k in range(3):
            a = np.pi * k / 3; u = np.array([np.cos(a), 0, np.sin(a)]); tube(p, [C + UP * .690 + u * .133 * np.cos(t) + UP * .062 * np.sin(t) for t in np.linspace(0, np.pi, 17)], .0040, ALU, 7)
        for k in range(8):
            a = 2 * np.pi * (k + .5) / 8; u = np.array([np.cos(a), 0, np.sin(a)]); bolt(p, C + UP * .638 + u * .176, UP, .0055, STEEL)
    # eight sodium heat pipes out of the back, up into the trench
    ya = lambda z: float(skin.top_y([0.], [z])[0]); zs = [-1.21, -1.31, -1.41, -1.51]
    for k in range(8):
        s = 1 if k % 2 else -1; i = k // 2; x0 = s * (.022 + .030 * i); ze = zs[i]
        q = along([C + (x0, .628, -.120), C + (x0 * 1.02, .672 + .004 * i, -.150), (x0 * 1.05, .690, -1.00), (s * (.030 + .024 * i), ya(-1.16) - .125, -1.14), (s * (.036 + .022 * i), .612, ze + .02), (s * .048, .606, ze)], 7)
        tube(p, q, .0085, COPPER, 10)
        if fine:
            for j in (8, 16, 24): torus(p, q[j], q[j + 1] - q[j], .0095, .0022, CORE if j == 8 else GOLD, 14, 6)
    # Stirling engines: four opposed pairs, across the trench
    for z in zs:
        y = .618; w = np.interp(z, [-1.79, -1.12], [.120, .150])
        for s in (1, -1):
            X = np.array([s * 1., 0, 0]); o = np.array([0, y, z])
            lathe(p, [(0, .018), (.026, .020), (.028, .026), (.028, .056), (.034, .060), (.034, w - .040), (.030, w - .034), (.022, w - .012), (.014, w - .006), (0, w - .005)], o, X, ALU, f(28, 10), 35)
            lathe(p, [(.0288, .030), (.0288, .052)], o, X, FIRE2 if False else GOLD, f(28, 10))
            if fine:
                for h in np.linspace(.064, w - .046, 6): lathe(p, [(.034, h), (.0385, h + .0006), (.0385, h + .0024), (.034, h + .003)], o, X, STEEL, 28)
                torus(p, o + X * (w - .032), X, .0305, .0022, TIME, 28, 6)
        box(p, (0, y, z), (.019, .031, .030), DK, None, .004)
        if fine: box(p, (0, y + .032, z), (.008, .002, .012), CORE)
    # radiator: a row of fins standing out of the back deck, glowing at the roots
    n = f(17, 5)
    for i in range(n):
        x = -.112 + .224 * i / (n - 1); z0, z1 = -1.205, -1.735; e = 1 - (abs(x) / .112) ** 2 * .35; zz = np.linspace(z0, z1, 14); t = np.array([ya(z) for z in zz]) + (.012 + .058 * np.sin(np.pi * np.linspace(.08, .92, 14)) ** .8) * e
        poly = np.r_[np.c_[-zz, t], np.c_[-zz[::-1], np.full(14, .668) - .11 * np.clip((-zz[::-1] - 1.5) / .3, 0, 1)]]
        prism(p, poly, (x, 0, 0), (0, 0, -1), UP, .0022, look(METAL, (.30, .31, .33), .40), .0005)
    if fine:
        for x in np.linspace(-.105, .105, 16):
            box(p, (x, .672, -1.40), (.0026, .002, .17), CORE)
    # spare cores in their cradles, left and right
    for s in (1, -1):
        for j, z in enumerate((-.565, -.700, -.835)):
            c = np.array([s * (.290 - .012 * j), 0, z]); r = .040
            lathe(p, [(0, .200), (r, .200), (r + .003, .204), (r + .003, .236), (r - .004, .240)], c, UP, DK, f(26, 10)); lathe(p, [(r - .007, .238), (r - .007, .470)], c, UP, CORE if j < 2 else look(PLAIN, (.10, .17, .18)), f(24, 8))
            lathe(p, [(r - .004, .468), (r + .003, .472), (r + .003, .512), (r - .004, .518), (.014, .520), (.013, .530), (0, .530)], c, UP, HAZ, f(26, 10))
            if fine:
                for k in range(4):
                    a = 2 * np.pi * k / 4 + .4; u = np.array([np.cos(a), 0, np.sin(a)]); cyl(p, c + u * (r - .003) + UP * .236, c + u * (r - .003) + UP * .474, .0035, ALU, 7)
                for h in (.30, .355, .41): lathe(p, [(r - .0055, h), (r - .0055, h + .008)], c, UP, STEEL, 24)
                tube(p, along([c + UP * .528 + (-.02, 0, 0), c + UP * .556 + (-.012, 0, 0), c + UP * .556 + (.012, 0, 0), c + UP * .528 + (.02, 0, 0)], 5), .0042, CHR, 8)
                text(p, "%d" % (j + 1 + (3 if s < 0 else 0)), .026, c + (0, .492, r + .0038), (1, 0, 0), UP, BLK, .0004)
    if fine:
        # coolant lines with frost on them, quick couplings, warning plates, a blank read-out
        for s in (1, -1):
            q = along([C + (.17 * s, .21, .08), (.235 * s, .26, -.62), (.235 * s, .56, -.70), (.225 * s, .665, -.96), (.150 * s, .640, -1.13)], 9); tube(p, q, .0115, FROST, 12)
            for j in (6, 15, 24, 32): cyl(p, q[j], q[j + 1], .0160, CHR, 14, bevel=.001)
        for i in range(48):
            lathe(p, [(.1916, .609), (.1916, .628)], C, UP, HAZ if i % 2 else BLK, 2, a0=7.5 * i, a1=7.5 * i + 7.5)
        B = np.stack([np.array([-1., 0, 0]), np.zeros(3), unit([0, .84, -.55])], 1); B[:, 1] = np.cross(B[:, 2], B[:, 0])
        o = np.array([0, .672, -1.045]); box(p, o, (.125, .038, .006), DK, B, .003); w = lambda x, y, z=.0062: o + B @ np.array([x, y, z])
        trefoil(p, w(-.088, 0), .024, B[:, 0], B[:, 1]); box(p, w(.010, .010), (.052, .014, .001), look(PLAIN, (.012, .013, .016)), B, .0005); text(p, "CORE 1.21 GW" if False else "KEEP COOL", .011, w(.010, -.016), B[:, 0], B[:, 1], WHT, .0004)
        for i, lk in enumerate((GREEN, GREEN, AMB, REDL)): cyl(p, w(.088, .022 - .015 * i, .005), w(.088, .022 - .015 * i, .009), .0045, lk, 12)
        torus(p, C + UP * .640, UP, .158, .0035, TIME, 56, 6); torus(p, C + UP * .280, UP, .1915, .003, CORE, 56, 6)
    return p
