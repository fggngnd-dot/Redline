"""Second pass of detail on the outside: nose, wing louvres, bonnet ducts, tail, underside."""
from kit import *
from shell import *
from lower import DK, DK2, BLK, CARB, TI, ALU, STEEL, GOLD, CHR, WHT, RED, YEL, TIME, HEAD, TAIL, BRZ, PNT, fan, led_strip
from wheels import SATIN

MESH = look(METAL, (.16, .165, .175), .45); LENS = look(PLAIN, (.02, .022, .028))


def honeycomb(p, at, u, v, W, H, pitch, lk, keep=None, wall=.13, depth=.010):
    """Hexagonal mesh on a plane, open cells with a little depth. `at` is the middle; cells outside keep() are left out."""
    u, v = unit(u), unit(v); n = np.cross(u, v); at = np.asarray(at, float); a = np.radians(60 * np.arange(6) + 30); hx = np.stack([np.cos(a), np.sin(a)], 1); R = pitch / 3 ** .5
    f = np.array([[(i, i + 6, (i + 1) % 6 + 6), (i, (i + 1) % 6 + 6, (i + 1) % 6)] for i in range(6)]).reshape(-1, 3); f = np.r_[f[:, ::-1], np.array([[(i + 6, i + 12, (i + 1) % 6 + 12), (i + 6, (i + 1) % 6 + 12, (i + 1) % 6 + 6)] for i in range(6)]).reshape(-1, 3)[:, ::-1]]
    P, T = [], []
    for j in range(int(-H / 2 / (R * 1.5)) - 1, int(H / 2 / (R * 1.5)) + 2):
        for i in range(int(-W / 2 / pitch) - 1, int(W / 2 / pitch) + 2):
            c = np.array([(i + (j % 2) / 2) * pitch, j * R * 1.5])
            if abs(c[0]) > W / 2 or abs(c[1]) > H / 2: continue
            o = at + u * c[0] + v * c[1]
            if keep is not None and not keep(o): continue
            q = lambda s, d: o + np.outer(hx[:, 0] * R * s, u) + np.outer(hx[:, 1] * R * s, v) - n * d
            T.append(f + 18 * len(P)); P.append(np.vstack([q(1.0, 0), q(1 - wall * 1.6, 0), q(1 - wall * 1.6, depth)]))
    if P:
        P = np.vstack(P); T = np.vstack(T); fn = face_normals(P, T[:1])
        if fn[0] @ n < 0: T = T[:, ::-1]
        p.add(P, T, lk, 20)


def nose(skin, fine=True):
    """Between and inside the front intakes (left half; the middle is drawn whole by nose_middle)."""
    p = Part("nose")
    if not fine: return p
    # four projector lamps under the light bar
    for x in (.690, .755, .820, .885):
        c = skin.rim(np.array([x]))[0] + (0, -.054, -.020)
        prism(p, fillet([(-.024, -.013), (.024, -.013), (.024, .013), (-.024, .013)], .005, 4), c - (0, 0, .030), (1, 0, 0), (0, 1, 0), .034, DK2, .002)
        lathe(p, [(.0105, .0005), (.0108, .0030), (.0088, .0032), (.0082, .0014)], c + (-.010, 0, .004), (0, 0, 1), CHR, 20); lathe(p, [(.0082, .0014), (.0060, .0034), (0, .0046)], c + (-.010, 0, .004), (0, 0, 1), HEAD, 18, 60)
        lathe(p, [(.0068, .0005), (.0070, .0024), (.0056, .0026), (.0052, .0010)], c + (.012, 0, .004), (0, 0, 1), STEEL, 16); lathe(p, [(.0052, .0010), (.0036, .0024), (0, .0030)], c + (.012, 0, .004), (0, 0, 1), HEAD, 14, 60)
    # turning vanes across the duct and a ring of light round the fan
    for y0 in (.215, .300):
        s = np.linspace(0, 1, 9); w = .034; q = np.array([(0, 0), (w * .35, .0042), (w, .0010), (w * .4, -.0018)]); x = .652 + .320 * s
        R = np.stack([np.stack([np.full(4, a), y0 + .012 * np.sin(np.pi * t) + q[:, 1] + .10 * q[:, 0], 2.030 + .010 * (1 - t) - q[:, 0]], -1) for a, t in zip(x, s)]); loft(p, R, look(METAL, (.34, .35, .37), .36), cap0=True, cap1=True, crease=45)
    torus(p, (.815, .290, 1.9345), (0, 0, 1), .1085, .0024, TIME, 48, 7)
    honeycomb(p, (.815, .290, 1.900), (1, 0, 0), (0, 1, 0), .30, .22, .017, MESH, lambda o: np.hypot(o[0] - .815, o[1] - .29) > .112 and .672 < o[0] < .955 and .19 < o[1] < .388, depth=.006)
    # blades behind the wing's crest
    for i in range(7):
        z = 1.392 + i * .031; xs = np.linspace(.684, .802, 9); P, N = skin.on(xs, np.full(9, z), -.004); tl = unit(np.array([0, .50, 1.])); ch = .0165
        loft(p, np.stack([P - tl * ch - N * .002, P - tl * ch + N * .0008, P + tl * ch * .8 + N * .0016, P + tl * ch * .8 - N * .0010], 1), PNT if i % 7 == 9 else CARB, cap0=True, cap1=True, crease=40)
    # the bonnet duct's ramp and walls
    c = naca(); n = len(c) // 2; L, Rr = c[:n], c[n:][::-1]; t = (L[0, 1] - L[:, 1]) / (L[0, 1] - L[-1, 1]); d = .004 + .040 * t ** 1.3
    lp, _ = skin.on(L[:, 0], L[:, 1], -.001); rp, _ = skin.on(Rr[:, 0], Rr[:, 1], -.001); dn = np.stack([0 * d, d, 0 * d], 1)
    for a, b in ((lp, lp - dn), (lp - dn, rp - dn), (rp - dn, rp)):
        q = np.concatenate([a, b]); T = np.array([(i, i + 1, i + n) for i in range(n - 1)] + [(i + 1, i + n + 1, i + n) for i in range(n - 1)]); m = (lp + rp) / 2 + (0, .03, 0)
        fn = face_normals(q, T); T = T if np.einsum("ij,ij->i", fn, m[T[:, 0] % n] - q[T].mean(1)).sum() > 0 else T[:, ::-1]; p.add(q, T, DK2, 40)
    return p


def nose_middle(skin):
    """The opening under the bonnet's tip: radiator, mesh, crash beam, radar and tow eye."""
    p = Part("nose_middle"); xs = np.linspace(-.60, .60, 25); zb = 1.872; yt = skin.top_y(np.abs(xs), np.full(25, zb)) - .016
    P = np.vstack([np.c_[xs, np.full(25, .092), np.full(25, zb)], np.c_[xs, yt, np.full(25, zb)]]); T = ring_tris(2, 25, False); fn = face_normals(P, T); T = T if fn[0, 2] > 0 else T[:, ::-1]; p.add(P, T, BLK)
    for x in np.arange(-.555, .556, .0105): y1 = float(skin.top_y([abs(x)], [1.885])[0]) - .040; box(p, (x, (.110 + y1) / 2, 1.8780), (.0009, (y1 - .110) / 2, .006), look(METAL, (.24, .245, .26), .5))
    honeycomb(p, (0, .30, 1.915), (1, 0, 0), (0, 1, 0), 1.10, .40, .022, MESH, lambda o: .118 < o[1] < float(skin.top_y([abs(o[0])], [1.915])[0]) - .045)
    q = catmull([(-.575, .262, 1.935), (-.30, .278, 1.985), (0, .284, 2.000), (.30, .278, 1.985), (.575, .262, 1.935)], 8); tube(p, q, .016, look(METAL, (.36, .37, .39), .38), 14, flat=.62); led_strip(p, q[8:-8] + (0, 0, .0165), .0045, (0, 0, 1), TIME, 40)
    prism(p, fillet([(-.045, -.022), (.045, -.022), (.052, .010), (.034, .026), (-.034, .026), (-.052, .010)], .006, 4), (0, .284, 1.998), (1, 0, 0), (0, 1, 0), .022, DK2, .003); lathe(p, [(.011, 0), (.0112, .003), (.0090, .0036), (.0078, .0015), (0, .0022)], (0, .287, 2.020), (0, 0, 1), LENS, 24)
    for s in (1, -1): bolt(p, (.034 * s, .283, 2.020), (0, 0, 1), .0036, TI)
    torus(p, (.200, .205, 2.030), (1, 0, 0), .021, .0048, RED, 26, 9); cyl(p, (.200, .205, 1.93), (.200, .205, 2.008), .0075, STEEL, 12)
    for s in (1, -1):                                          # dive planes' stays from the keel wing to the beam
        tube(p, [(.24 * s, .215, 1.965), (.24 * s, .272, 1.980)], .0045, TI, 8, flat=.5)
    return p


def deck(skin):
    """Along the top: light lines down the spine, quarter-turn fasteners, cameras at both tips."""
    p = Part("deck")
    for s in (1, -1):
        z = np.linspace(.60, -.395, 44); P, _ = skin.on(np.full(44, .030 * s), z, .0004); tube(p, P, .0014, TIME, 6)
    for z in (-1.115, -1.300, -1.500, -1.700):
        for s in (1, -1):
            x = np.interp(z, [-1.735, -1.125], [.176, .232]); P, N = skin.on([x * s], [z], -.0004); lathe(p, [(.0070, 0), (.0070, .0012), (.0056, .0016), (0, .0016)], P[0], N[0], TI, 14); box(p, P[0] + N[0] * .0017, (.0046, .0008, .0003), BLK, basis(N[0]))
    for f, d in ((True, 1), (False, -1)):
        c = skin.rim(np.array([0.]), f)[0] + (0, -.006, .001 * d); ball(p, c, (.017, .0085, .010), BLK, 20, 10, .8); lathe(p, [(.0052, 0), (.0054, .0022), (.0040, .0026), (0, .0032)], c + (0, 0, .0088 * d), (0, 0, d), LENS, 16)
    return p


def tail(skin, fine=True):
    """Mesh behind the big rear openings, light on the strakes, heat shield and vent pipes (left half)."""
    p = Part("tail")
    if not fine: return p
    honeycomb(p, (.63, .385, -1.790), (-1, 0, 0), (0, 1, 0), .80, .32, .022, MESH, lambda o: .235 < o[0] < .985 and .255 < o[1] < .525)
    for x in (.40, .56, .72, .87):
        zt = -2.0 - .30 * (1 - x) * .9; q = np.array([(x - .0025, .2175, zt + .010), (x - .0025, .2375, -1.765)]); tube(p, catmull([q[0], q.mean(0), q[1]], 5), .0016, TIME, 6)
    # a bronze vent pipe pair with a lit throat, breathing the reactor's cooling air
    for x in (.455, .575):
        c = np.array([x, .420, -1.905]); lathe(p, [(.034, -.105), (.036, -.020), (.042, .004), (.0425, .009), (.0390, .010), (.0335, -.008), (.0310, -.070)], c, (0, 0, -1), look(METAL, (.52, .34, .22), .30), 36, 50); lathe(p, [(.0310, -.070), (0, -.066)], c, (0, 0, -1), BLK, 24)
        torus(p, c + (0, 0, .040), (0, 0, 1), .0300, .0018, TIME, 30, 6)
        for k in range(3): a = 2 * np.pi * k / 3; u = np.array([np.cos(a), np.sin(a), 0]); box(p, c + u * .016 + (0, 0, .015), (.016, .0012, .012), STEEL, np.stack([u, np.cross([0, 0, 1.], u), np.array([0, 0, 1.])], 1))
        box(p, (x, .470, -1.850), (.006, .018, .012), STEEL, None, .002)
    tube(p, [(.36, .420, -1.850), (.67, .420, -1.850)], .006, STEEL, 10)
    return p


def belly():
    """Under the floor: field ring, skid rails, seams, fasteners, jacking points. Everything stays above 58 mm."""
    p = Part("belly"); y = .0715; dn = np.array([0, -1., 0]); o = np.array([0, y, .14])
    lathe(p, [(.235, 0), (.236, .004), (.228, .006), (.075, .006), (.070, .004), (.070, 0)], o, dn, DK2, 64)
    for R, r, lk in ((.215, .0036, TIME), (.170, .0026, STEEL), (.140, .0036, TIME), (.095, .0030, look(METAL, (.80, .46, .30), .28))): torus(p, o + dn * .0058, dn, R, r, lk, 72, 7)
    for k in range(24):
        a = 2 * np.pi * k / 24; u = np.array([np.cos(a), 0, np.sin(a)]); box(p, o + dn * .0066 + u * .1925, (.0150, .0014, .0030), ALU if k % 2 else BLK, np.stack([u, -dn, np.cross(u, -dn)], 1))
    lathe(p, [(.060, 0), (.058, .006), (.030, .009), (0, .009)], o, dn, STEEL, 32)
    text(p, "KEEP CLEAR WHEN LIT", .017, (0, y - .0006, .425), (1, 0, 0), (0, 0, 1), YEL, .0005)
    for s in (1, -1):
        for x, z0, z1 in ((.285, -.78, .95), (.62, -.70, .92)):
            prism(p, fillet([(-.008, z0), (.008, z0), (.008, z1), (-.008, z1)], .006, 4), (x * s, y, 0), (1, 0, 0), (0, 0, 1), .007, TI, .002)
        for z in (.30, -.78, 1.0): box(p, (.48 * s, y - .0003, z + (.02 if abs(z) < .9 else 0)), (.44 if z < .9 else .38, .0005, .0014), BLK)
        for x in (.80, .10 + .5): box(p, (x * s, y - .0003, .10), (.0014, .0005, .84), BLK)
        for x in (.335, .59, .845):
            for z in np.arange(-.70, .96, .165): lathe(p, [(.0060, 0), (.0056, .0014), (.0030, .0016), (.0026, .0006), (0, .0006)], (x * s, y, z), dn, TI, 8)
        for z in (.86, -.66):
            lathe(p, [(.026, 0), (.025, .006), (.018, .007), (.017, .003), (0, .003)], (.86 * s, y, z), dn, RED, 24); text(p, "LIFT", .010, (.86 * s, y - .0006, z - .042), (1, 0, 0), (0, 0, 1), WHT, .0005)
        for x in (.18, .38):                                   # flush ducts feeding the gearbox
            t = np.linspace(0, 1, 8); w = .006 + .030 * t ** 1.6; q = np.r_[np.c_[-w, -.98 - .15 * t], np.c_[w, -.98 - .15 * t][::-1]]; prism(p, q, (x * s, y, 0), (1, 0, 0), (0, 0, 1), .0012, BLK)
    return p


def gauges(gauge, plate):
    """A meter panel in front of the passenger, as on the player's photo of the film car's dash."""
    p = Part("gauges"); n = unit([0, .20, -.98]); r = np.array([-1., 0, 0]); B = np.stack([r, np.cross(n, r), n], 1); o = np.array([-.365, .6300, .6250]); w = lambda x, y, z=0.: o + B @ np.array([x, y, z])
    prism(p, fillet([(-.150, -.042), (.150, -.042), (.150, .042), (-.150, .042)], .006, 4), w(0, 0, -.030), B[:, 0], B[:, 1], .030, plate, .002)
    for x, s, f, rd in ((-.098, "FIELD %", .42, .9), (-.018, "CORE TEMP", .30, .75)): gauge(p, w(x, .003, .001), B, .031, f, s, BLK, WHT, rd)
    # the big square meter: cream face, sweeping needle
    c = lambda x, y, z=0.: w(.088 + x, .002 + y, z); prism(p, fillet([(-.050, -.036), (.050, -.036), (.050, .036), (-.050, .036)], .006, 4), c(0, 0), B[:, 0], B[:, 1], .012, BLK, .002)
    face = look(PLAIN, (.84, .80, .66)); ink = look(PLAIN, (.04, .04, .045)); prism(p, fillet([(-.043, -.015), (.043, -.015), (.043, .030), (-.043, .030)], .003, 3), c(0, 0, .0120), B[:, 0], B[:, 1], .0006, face)
    for i in range(21):
        a = np.radians(140 - 5 * i); L = .0065 if i % 5 == 0 else .0038; u = B[:, 0] * np.cos(a) + B[:, 1] * np.sin(a); box(p, c(0, -.012, .0128) + u * (.0385 - L / 2), (L / 2, .00035, .0002), RED if i > 15 else ink, np.stack([u, np.cross(n, u), n], 1))
    a = np.radians(112); u = B[:, 0] * np.cos(a) + B[:, 1] * np.sin(a); tube(p, [c(0, -.012, .0140), c(0, -.012, .0140) + u * .036], [.0009, .0003], RED, 6); lathe(p, [(.0045, 0), (.0040, .003), (0, .0032)], c(0, -.0135, .0125), n, BLK, 14)
    text(p, "REACTOR OUTPUT", .0058, c(0, -.0065, .0128), B[:, 0], B[:, 1], ink, .0001); text(p, "TIMES NORMAL", .0048, c(0, -.0265, .0122), B[:, 0], B[:, 1], WHT, .0002)
    for sx in (1, -1):
        for sy in (1, -1): bolt(p, w(.143 * sx, .035 * sy, 0), n, .0024, TI, .001)
    for j, col in enumerate(((.75, .10, .08), (.85, .62, .08), (.10, .35, .72), (.12, .48, .20), (.10, .10, .11))):
        tube(p, catmull([w(-.10 + .009 * j, .040, -.012), w(-.085 + .010 * j, .056 + .002 * j, -.030), w(-.02 + .006 * j, .058, -.050), w(.05 + .004 * j, .050, -.060)], 7), .0021, look(PLAIN, col), 7)
    return p
