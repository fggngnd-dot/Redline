"""The one-offs, first set. Dimensions follow real cars of the same year and kind (SOURCES.md); every line, badge and maker is our own."""
from car import *
WW = lambda a=.10, b=.46: (a, b, (.84, .83, .79))
CARS = {}


def widowmaker():
    """1961 alloy grand tourer: long hood, tiny cabin set back, faired lamps, cut-off tail."""
    def build(c):
        h = c.half; f = c.fine
        g = ov(0, .455, .40, .098, 2.6); c.opening(g, depth=.10, tr=.008); grille(c.lone, c.tprobe, lambda x, y: g(np.abs(x), y) - .006, (-.40, .40, .35, .56), "egg", ALU, .035, .030, .034, .003, f)
        # faired lamps: a clear cowl over a round lamp set back in the wing
        fl = ov(.615, .60, .098, .115, 2.2); s = c.take(c.face(fl, deep=1.6)); s.offset(-.001).put(c.glass, GLS); s.hem(h, PNT, .012); s.offset(-.13).put(h, DARK); s.offset(-.004).hem(h, metal((.6, .6, .62), .2), .12)
        for q, n, cl in s.loops(): tube(h, q + n * .002, .005, CHR, 8, closed=cl)
        P, n = c.tprobe.front(.615, .60); round_lamp(h, P - (0, 0, .075), .078, fine=f)
        P, n = c.tprobe.front(.60, .385); round_lamp(h, P, .030, n, IND, fine=f, deep=.03)
        for y in (.50, .40): P, n = c.tprobe.back(.56, .60 if y == .5 else .50); round_lamp(h, P, .040 if y == .5 else .030, n, TAIL if y == .5 else IND, fine=f, deep=.04)
        bumper(c.lone, c.tub, .365, .028, .035, .022, smax=.0) if False else None
        for x in (.30,):  # nudge bars
            P, n = c.tprobe.front(x, .40); tube(h, catmull([P + (0, -.09, -.02), P + (0, -.07, .045), P + (0, .0, .06), P + (0, .10, .045), P + (0, .13, -.02)], 6), .013, CHR, 14)
        bumper(c.lone, c.tub, .40, .026, .04, .022, front=False, smax=.98, fine=f)
        # side vents behind the wheel: three gills with bright edges
        for i in range(3):
            d = 1.40 + .075 * i; v = lambda z, y, d=d: rrect([c.z(d) - z, z - c.z(d + .030), y - .47, .66 - y], .012); s = c.take(c.side(v)); s.offset(-.03).put(h, BLK); s.hem(h, BLK, .03); [tube(h, q, .004, CHR, 8, closed=cl) for q, n, cl in s.loops()]
    def after(c):
        p = c.parts["hood"]; f = c.fine
        for s in (-1, 1): P0, n = c.tprobe.down(.36 * s, float(c.z(1.05))); tube(p, [P0 + n * .012 + (0, 0, .05), P0 + n * .020, P0 + n * .012 + (0, 0, -.16)], .006, BLK, 8, flat=.5)
        P0, n = c.tprobe.down(.0, float(c.z(.22))); lathe(c.lone, [(.030, 0), (.030, .003), (.026, .005), (0, .006)], P0, n, CHR, 32); text(c.lone, "H", .036, P0 + n * .0062, (-1, 0, 0), np.cross(n, (-1, 0, 0)), BLK, .0004)
        P0, n = c.probe.side(float(c.z(3.42)), .84); lathe(c.lone, [(.042, 0), (.042, .005), (.036, .010), (.014, .012), (.012, .008), (0, .008)], P0, n, ALU, 48); [cyl(c.lone, P0 + n * .010 + np.array([0, np.sin(a), np.cos(a)]) * .028, P0 + n * .012 + np.array([0, np.sin(a), np.cos(a)]) * .028, .003, STEEL, 8) for a in np.linspace(0, 5.24, 6)]
        script(c.lone, c.tprobe, c.tprobe.back, (0, .64), "Widowmaker", .070, flip=-1); P, n = c.tprobe.back(0, .47); plate(c.lone, P + n * .012, n, num="H 1961")
    zd = 2.98 - 0
    return dict(slug="widowmaker", name="The Widowmaker", maker="Holloway Coachworks", year=1961, L=4.36, W=1.67, H=1.27, wb=2.40, foh=.86, R=.330, rim=.203, tw=.185, trf=1.394, trr=1.387, clr=.13,
        body=dict(ends=(.0, 4.36), plan=[(0, .86), (.45, .965), (.86, 1), (1.7, .945), (2.4, .945), (3.2, 1), (3.8, .95), (4.36, .82)], rakef=[(0, .18), (.35, .02), (.55, 0), (1, .10)], raker=[(0, .14), (.4, .02), (.7, 0), (1, .02)], yb=[(0, .30), (.5, .20), (.9, .17), (3.4, .17), (3.9, .22), (4.36, .32)], ys=[(0, .60), (.35, .715), (.85, .815), (1.5, .80), (2.2, .795), (2.9, .84), (3.4, .86), (4.0, .80), (4.36, .745)], yc=[(0, .60), (.4, .705), (.9, .80), (1.5, .865), (1.9, .885), (3.0, .90), (3.9, .82), (4.36, .755)], tuck=[(0, .82), (.2, .93), (.5, 1), (.75, .985), (1, .90)], pt=3.2, soft=.055, bump=lambda x, z, c: .050 * np.exp(-(x / .155) ** 4) * sstep(c.z(.72), c.z(.95), z) * (1 - sstep(c.z(1.25), c.z(1.82), z) * .75) if False else .046 * np.exp(-(x / .15) ** 4) * np.clip((c.z(.70) - z) / .22, 0, 1) ** 1.2 * np.clip((z - c.z(1.84)) / .7, 0, 1) ** .6, corner=(.52, .36), sq=(2.15, 2.5)),
        ar=dict(flare=(.018, .10)), af=dict(flare=(.012, .09)),
        gh=dict(front=(1.80, 2.34), rear=(4.00, 2.92), hw=(.665, .505), roof=[(1.8, 1.262), (2.5, 1.272), (2.9, 1.262), (3.4, 1.20), (4.0, 1.10)], crown=.055, corner=(.30, .42), sq=(2.6, 2.4), soft=.05, ws=(.93, .86, .05, .93), win=[dict(to="door", f=(2.02, 2.42), r=(2.93, 2.90), rad=.03), dict(f=(2.97, 2.94), r=(3.44, 3.04), rad=.05)], back=(2.30, 2.34, .16, .90), belt=[(1.8, .855), (3.0, .865), (4.0, .80)], er=.82),
        doors=[dict(name="door", y=(.2, .85, 1.25), f=(1.86, 1.86, 2.40), r=(2.95, 2.95, 2.92), handle=(2.82, .765, "flap"), sill=.09)], hood=dict(d=(.33, 1.80), hw=[(.3, .50), (1.0, .58), (1.8, .60)], hang="front", rad=.06), trunk=dict(d=4.03, hw=.50, y=.50, rad=.06, bow=-.02),
        cab=dict(lea=(.42, .04, .035), hip=(-.32, .40), hx=.33, floor=.20, dash=.33, dashy=.805, back=-1.0, w=.62, sw=.215, sback=.50, seat="pleat", gauges="two", dface=metal((.20, .20, .21), .4), wheel=(.33, .80, .02), miry=1.17, mirz=-.02, tunnel=.16, clutch=True), steer=dict(style="wood3", r=.195),
        engine=dict(kind="v12", d=1.12, y=.33, cov=IRON), radiator=(.30, .36, .66, .42), exhaust=dict(x=.42, y=.20, r=.026, tips=2), wheel=dict(style="wire", tread="rib", spokes=72, hub=.044), brake=("disc", IRON, IRON), build=build, after=after)
CARS["widowmaker"] = widowmaker
