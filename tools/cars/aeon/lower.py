"""Everything dark below the paint: intake pods, tunnels, blades, floor, diffuser, lamps."""
from kit import *
from shell import *

DK = look(PLAIN, (.150, .154, .163)); DK2 = look(PLAIN, (.105, .108, .115)); BLK = look(PLAIN, (.030, .030, .033))
CARB = look(PLAIN, (.062, .064, .070)); BRZ = look(METAL, (.44, .31, .22), .38); TI = look(METAL, (.60, .60, .62), .32)
ALU = look(METAL, (.78, .79, .81), .28); STEEL = look(METAL, (.42, .43, .45), .35); GOLD = look(METAL, (.86, .62, .22), .28)
HEAD = look(LAMP, (1, 1, 1), 0); TAIL = look(LAMP, (1, 1, 1), 1); REV = look(LAMP, (1, 1, 1), 2); IND = look(LAMP, (1, 1, 1), 3)
WHT = look(PLAIN, (.86, .87, .88)); PNT = look(PAINT, (1, 1, 1), .6); CHR = look(METAL, (.88, .89, .91), .08)
RED = look(PLAIN, (.55, .03, .03)); YEL = look(PLAIN, (.85, .60, .05))
TIME = look(EMIT, (.30, .78, 1.0)); TIMEHOT = look(EMIT, (.80, .95, 1.0))
low_y = lambda z: np.interp(z, LOW[::-1, 0], LOW[::-1, 1])


def quad_ring(c, r=.05, n=6, grow=0.0):
    """A rounded four-cornered ring through 3D corners c[0..3] (bilinear between them)."""
    q = fillet([(0, 0), (1, 0), (1, 1), (0, 1)], r, n)
    if grow:
        q = .5 + (q - .5) * (1 + grow)
    a, b, d, e = [np.asarray(k, float) for k in c]
    u, v = q[:, :1], q[:, 1:]
    return (1 - u) * (1 - v) * a + u * (1 - v) * b + u * v * d + (1 - u) * v * e


def led_strip(part, pts, w, up, lk, n, housing=BLK, gap=.12, h=.004):
    """A row of little light blocks along a line, in a housing."""
    p = np.asarray(pts, float); L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    f = lambda s: np.stack([np.interp(s, L, p[:, k]) for k in range(3)], -1)
    for i in range(n):
        a, b = f(np.array([(i + gap / 2) / n * L[-1], (i + 1 - gap / 2) / n * L[-1]]))
        x = unit(b - a); z = unit(np.asarray(up, float) - x * (np.asarray(up, float) @ x)); y = np.cross(z, x)
        box(part, (a + b) / 2 + z * h * .5, (np.linalg.norm(b - a) / 2, w / 2, h / 2), lk, np.stack([x, y, z], 1))
    x = unit(p[-1] - p[0]); z = unit(np.asarray(up, float) - x * (np.asarray(up, float) @ x)); y = np.cross(z, x)
    for i in range(len(p) - 1):
        m = (p[i] + p[i + 1]) / 2; xx = unit(p[i + 1] - p[i])
        box(part, m - z * .006, (np.linalg.norm(p[i + 1] - p[i]) / 2 + .002, w / 2 + .003, .005), housing, np.stack([xx, np.cross(z, xx), z], 1), .001)


def fan(part, c, axis, r, blades=9, lk=DK2, hub=TI, twist=38):
    B = basis(axis); c = np.asarray(c, float)
    lathe(part, [(r * 1.0, -.03), (r * 1.0, .012), (r * 1.035, .016), (r * 1.07, .012), (r * 1.07, -.03), (r, -.03)], c, axis, STEEL, 40)
    lathe(part, [(r * .24, -.02), (r * .25, .004), (r * .20, .016), (r * .08, .022), (0, .023)], c, axis, hub, 20, 50)
    for k in range(blades):
        a0 = 2 * np.pi * k / blades; rows = []
        for t in np.linspace(0, 1, 6):
            rr = r * (.22 + .765 * t); tw = np.radians(twist * (1 - .55 * t) + 12); ch = r * (.20 + .13 * np.sin(np.pi * (.15 + .7 * t)))
            a = a0 + .35 * t * t
            e1 = np.cos(a) * B[:, 0] + np.sin(a) * B[:, 1]; e2 = -np.sin(a) * B[:, 0] + np.cos(a) * B[:, 1]
            d = e2 * np.cos(tw) + B[:, 2] * np.sin(tw); nn = -e2 * np.sin(tw) + B[:, 2] * np.cos(tw)
            o = c + e1 * rr - B[:, 2] * .006
            rows.append([o - d * ch, o + nn * .0035, o + d * ch, o - nn * .0012])
        loft(part, rows, lk, cap0=True, cap1=True, crease=50)


def front_pod(skin, fine=True):
    """The left intake pod: frame, duct with its ribs, fan, light strips, splitter foot."""
    p = Part("pod"); n = 6 if fine else 3
    ri, ro = skin.rim(np.array([.606, .965]))
    A = [(.600, .150, 2.300), (1.018, .150, 2.252), (.992, ro[1] - .016, ro[2] + .004), (.606, ri[1] - .016, ri[2] + .004)]
    R0 = quad_ring(A, [.07, .11, .10, .05], n)
    d = unit(np.cross(R0[4] - R0[-5], R0[len(R0) // 2] - R0[0]));
    d = d if d[2] > 0 else -d
    c = R0.mean(0)
    # frame: outer edge, a rolled lip, inner edge
    gr = lambda k: c + (R0 - c) * np.array([1 - k / .21, 1 - k / .145, 1])
    loft(p, [gr(-.002) - d * .030, gr(-.004) - d * .010, gr(.000), gr(.006) + d * .004, gr(.014) + d * .001, gr(.018) - d * .010, gr(.020) - d * .03][::-1], DK, crease=60)
    # duct
    B1 = quad_ring([(.640, .165, 2.08), (.985, .165, 2.04), (.965, .405, 1.98), (.640, .400, 2.02)], [.08, .13, .12, .08], n)
    B2 = quad_ring([(.670, .185, 1.945), (.960, .185, 1.925), (.950, .395, 1.91), (.670, .395, 1.925)], [.2, .2, .2, .2], n)
    f0 = gr(.020) - d * .03
    m = 9 if fine else 4
    T = np.linspace(0, 1, m)[:, None, None]
    rings = np.concatenate([f0 * (1 - T) + B1 * T, (B1 * (1 - T) + B2 * T)[1:]])
    loft(p, rings, BRZ if False else look(PLAIN, (.135, .115, .105)), flip=False, crease=60)
    if fine:
        # ribs: thin fins standing off the outer wall and the floor, one behind the other
        N = len(R0); span = np.arange(int(N * .10), int(N * .80))
        for t in np.linspace(.10, .86, 8):
            q = f0 * (1 - t) + B1 * t; cc = q.mean(0); a = q[span]
            hgt = .030 * np.sin(np.linspace(.12, 1, len(span)) * np.pi / 1.15)[:, None] ** .7
            v = unit(cc - a); b = a + v * hgt
            w = np.array([-.004, 0, -.016])
            loft(p, np.stack([a, b, b + w * .35, a + w], 0).transpose(1, 0, 2), DK2, crease=40)
        fan(p, (.815, .290, 1.918), (0, 0, 1), .098)
        lathe(p, [(.145, -.012), (.098, 0)], (.815, .290, 1.918), (0, 0, 1), BLK, 40)
        for k in range(14):  # stator grille behind the fan
            a = 2 * np.pi * k / 14
            tube(p, [(.815 + .02 * np.cos(a), .29 + .02 * np.sin(a), 1.880), (.815 + .1 * np.cos(a + .5), .29 + .1 * np.sin(a + .5), 1.880)], .0018, STEEL, 5)
    prism(p, [(.60, .12), (1.0, .12), (1.0, .43), (.60, .43)], (0, 0, 1.880), (1, 0, 0), (0, 1, 0), .004, BLK)
    # outer skin back to the wheel arch, and round the inner side
    z1 = 1.835
    outer = [gr(-.002) - d * .030]
    for t in (np.linspace(0, 1, 7)[1:] if fine else (.5, 1.)):
        E = quad_ring([(.560 - .10 * t, .105, 2.30 - .425 * t), (1.042, .105, 2.26 - .385 * t), (1.050 - .030 * (1 - t), .468, 2.05 - .175 * t), (.590, .440, 2.13 - .255 * t)],
                      [.07, .10, .07, .05], n)
        k = t ** .8 if t < 1 else 1
        outer.append(outer[0] * (1 - k) + E * k)
    loft(p, outer, DK, flip=False, crease=50)
    # the lamps: one along the top, one down the inner edge
    top = [c + (np.array(k) - c) * .985 + d * .004 for k in (A[3], A[2])]
    top = skin.rim(np.linspace(.602, .952, 12)) + (0, -.013, .010)
    led_strip(p, top, .015, d + np.array([0, .10, 0]), HEAD, 44 if fine else 1)
    led_strip(p, [np.array(A[3]) + (.004, -.026, .008), np.array(A[0]) + (.004, .040, .002)], .013, d, HEAD, 36 if fine else 1)
    # splitter foot with its turned-up outer end
    pl = fillet([(.43, 1.905), (.47, 2.20), (.585, 2.318), (.80, 2.325), (1.030, 2.268), (1.072, 2.16), (1.078, 1.885)], [.02, .06, .05, .15, .05, .05, .01], 6 if fine else 2)
    prism(p, np.c_[pl[:, 0], -pl[:, 1]], (0, .078, 0), (1, 0, 0), (0, 0, -1), .020, CARB, .005)
    lip = catmull([(.60, .098, 2.312), (.80, .099, 2.318), (1.022, .104, 2.262), (1.064, .125, 2.16), (1.072, .150, 2.02), (1.074, .160, 1.885)], 6 if fine else 2)
    hh = np.linspace(.006, .050, len(lip))[:, None]
    loft(p, np.stack([lip + (0, -.004, 0), lip + np.array([.004, 0, .002]) + hh * (0, 1, 0), lip + np.array([-.004, 0, -.004]) + hh * (0, 1, 0), lip + (-.012, -.004, -.01)], 1), CARB,
         cap0=True, cap1=True, crease=40)
    return p


def arch_liner(p, skin, z0, y0, r, x0, x1, lk=BLK, n=44, m=9):
    """The wheel tub: a half barrel that stays under the wing's skin, and its inner wall."""
    a = np.radians(np.linspace(-28, 208, n)); xs = np.linspace(x0, x1, m)
    P = np.zeros((m, n, 3))
    for i, x in enumerate(xs):
        y, z = y0 + r * np.sin(a), z0 + r * np.cos(a)
        lim = skin.top_y(np.full(n, min(x, .79)), z) - .014 if x < .84 else np.full(n, 9.)
        P[i] = np.stack([np.full(n, x), np.minimum(y, np.where(y > y0, lim, 9)), z], -1)
    g = Surf.grid(P); d = np.einsum("ij,ij->i", g.N, np.array([0, y0, z0]) - g.P * (0, 1, 1)).mean()
    g = g if d > 0 else Surf.grid(P, True); g.put(p, lk); g.back(p, lk, -.002)
    k = P[0]; c = np.array([[x0, y0, z0]]); j = np.arange(n - 1); Q = np.vstack([k, c]); t = np.stack([np.full(n - 1, n), j + 1, j], 1)
    p.add(Q, t, lk); p.add(Q - (.004, 0, 0), t[:, ::-1], lk)


XREC = pch([1.12, .9, .6, .3, 0, -.3, -.6, -.86], [.80, .765, .755, .755, .745, .715, .670, .640])
XSILL = pch([1.12, .95, .80, .62, .3, 0, -.4, -.86], [1.040, 1.045, 1.035, .975, .955, .965, 1.0, 1.02])
YSILL = pch([1.12, .82, .66, .3, 0, -.4, -.86], [.205, .200, .125, .115, .118, .125, .125])


def side(skin, fine=True):
    """The tunnel along the left side, the blade ahead of the rear wheel and its window."""
    p = Part("side"); nz, nv = (120, 46) if fine else (24, 12)
    z = np.linspace(-.845, 1.105, nz); v = np.linspace(0, 1, nv)
    P = np.zeros((nz, nv, 3))
    yt = low_y(z) + .012; yt = np.where((z > .80) & (z < .96), .645, yt)
    xt = np.minimum(skin.wall_x(yt, z), 1.02) - .014
    for i in range(nz):
        ys, xs, xr = YSILL(z[i]), XSILL(z[i]), XREC(z[i])
        y = ys + (yt[i] - ys) * v
        a = sstep(0, .34, v); b = sstep(.42, 1.0, v)
        P[i] = np.stack([xs + (xr - xs) * a ** .8 + (xt[i] - xr) * b, y, np.full(nv, z[i])], -1)
    s = Surf.grid(P[:, ::-1], flip=False)
    if (s.N[:, 0].mean() < 0):
        s = Surf.grid(P)
    s.put(p, DK2)
    # sill edge: rounds under to the floor
    e = np.stack([P[:, 0] + (0, 0, 0), P[:, 0] + np.stack([np.full(nz, .006), -(P[:, 0, 1] - .1) * .55, np.zeros(nz)], -1),
                  np.stack([P[:, 0, 0] + .004, np.full(nz, .092), z], -1), np.stack([P[:, 0, 0] - .03, np.full(nz, .078), z], -1)], 1)
    g = Surf.grid(e); (g if g.N[:, 0].mean() > 0 else Surf.grid(e, True)).put(p, CARB)
    # blade
    bl = fillet([(-.07, .118), (-.15, .180), (-.450, .622), (-.60, .630), (-1.02, .651), (-1.02, .10), (-.50, .095)], [.02, .08, .03, .02, 0, 0, .1], 6)
    win = fillet([(-.335, .235), (-.525, .545), (-.700, .560), (-.650, .400), (-.600, .235)], [.03, .03, .035, .1, .035], 6)
    zz = np.linspace(-1.03, -.05, 74 if fine else 16); yy = np.linspace(.085, .68, 46 if fine else 10); Z, Y = np.meshgrid(zz, yy, indexing="ij")
    top = skin.wall_x(low_y(zz), zz) - .006
    face = np.interp(zz, [-1.03, -.7, -.4, -.05], [1.066, 1.040, 1.020, .985])
    w = sstep(.36, .64, Y); X = face[:, None] * (1 - w) + np.minimum(top, 1.06)[:, None] * w - .02 * sstep(.2, .09, Y)
    b = Surf.grid(np.stack([X, Y, Z], -1)); b = b if b.N[:, 0].mean() > 0 else Surf.grid(np.stack([X, Y, Z], -1), True)
    # below the hub the opening runs straight down, so the wheel can fold out past the blade
    low = lambda P: np.maximum(np.abs(P[:, 2] - RZ) - .398, P[:, 1] - RR)
    b = b.cut(lambda P: -sd_poly(zy(P), bl)).cut(arch_f).cut(low).cut(lambda P: sd_poly(zy(P), win))
    b.put(p, DK); b.hem(p, DK, .075, .005, steps=4); b.back(p, BLK, -.060)
    if fine:
        # slats in the window, lit along the front edge like the time circuits behind them
        for y0 in (.30, .37, .44, .505):
            za, zb = -.36 - (y0 - .235) * .62, -.615 - (y0 - .235) * .30
            xs = [float(np.interp(k, zz, face)) - .034 for k in (za, zb)]
            prism(p, fillet([(0, -.004), (.045, -.0015), (.045, .0015), (0, .004)], .001, 2), (xs[0], y0, za), (-1, 0, 0), (0, 1, 0), 1, BLK) if False else None
            tube(p, [(xs[0], y0, za), (xs[1], y0 + .012, zb)], .016, DK2, 10, flat=.16)
        # markings, as on the reference: two arrows and a service label
        for y0, z0, s_ in ((.535, -.735, 1), (.300, -.700, -1)):
            x = float(np.interp(z0, zz, face)) + .0016 + (.002 if y0 > .4 else 0)
            p.add([(x, y0 + .008, z0 - .012), (x, y0 - .008, z0 - .012), (x, y0, z0 + .013)], [(0, 2, 1)], WHT)
        text(p, "CHRONO CELL", .0125, (1.0465, .420, -.768), (0, 0, -1), (0, 1, 0), WHT)
        text(p, "FUEL: SEE YEAR", .0085, (1.0462, .404, -.768), (0, 0, -1), (0, 1, 0), WHT)
    # behind the window: ducts to the side fan
    if fine:
        fan(p, (.80, .345, -.74), (.35, 0, 1), .135, 11)
        lathe(p, [(.24, -.02), (.135, 0)], (.80, .345, -.74), (.35, 0, 1), BLK, 36)
        for k in range(20):
            y = .19 + k * .0165
            box(p, (.80, y, -.795), (.15, .0016, .012), STEEL, rot((0, 1, 0), 19))
    prism(p, [(.60, .09), (1.02, .09), (1.02, .64), (.60, .64)], (0, 0, -.835), (1, 0, 0), (0, 1, 0), .006, BLK)
    # winglets behind the front wheel
    for k, (z0, y0, L) in enumerate([(1.00, .215, .20), (.97, .275, .15)]):
        pl = fillet([(0, 0), (L, -.018), (L * .97, -.028), (.02, -.012)], .004, 3)
        prism(p, pl, (.835 + .0, y0, z0), (0, 0, -1), (0, 1, 0), -.185 + .03 * k, CARB, .002)
    return p


def floor(fine=True):
    p = Part("floor")
    pl = fillet([(.0, 1.86), (.36, 1.80), (.60, 1.86), (.62, 1.08), (1.01, 1.08), (.955, .50), (.96, 0), (1.01, -.85), (.66, -.86), (.64, -1.72), (.0, -1.72)],
                [0, .05, .05, .04, .02, .1, .1, .02, .04, .02, 0], 4)
    pl = np.r_[pl, (pl * (-1, 1))[::-1]]
    prism(p, np.c_[pl[:, 0], -pl[:, 1]], (0, .072, 0), (1, 0, 0), (0, 0, -1), .022, CARB, .003)
    # nose keel, rising to the bonnet's tip, and the wing between the pods
    q = catmull([(.62, .17, 1.92), (.35, .20, 1.985), (0, .215, 2.01), (-.35, .20, 1.985), (-.62, .17, 1.92)], 8)
    sec = np.array([(0, 0), (.02, .012), (.07, .016), (.14, .006), (.17, 0), (.12, -.003), (.05, -.006), (.012, -.005)])
    rings = np.stack([np.stack([np.full(8, a[0]), a[1] + sec[:, 1], a[2] - sec[:, 0]], -1) for a in q])
    loft(p, rings, CARB, cap0=True, cap1=True, crease=60)
    return p


def rear(skin, fine=True):
    """The left half of the tail: outer frame, liner, ribs, foot, lamps, blade."""
    p = Part("rear"); n = 5 if fine else 2
    L = np.array([(1.012, .585, -1.935), (1.036, .225, -1.875), (.900, .150, -2.050), (.560, .125, -2.235), (.262, .108, -2.315), (.212, .360, -2.180), (.216, .525, -2.155),
                  (.560, .540, -2.130), (.860, .570, -2.030)])
    # round the corners along the loop
    def rnd(q, r):
        out = []; m = len(q)
        for i in range(m):
            a, b, c = q[i - 1], q[i], q[(i + 1) % m]; u, v = a - b, c - b; lu, lv = np.linalg.norm(u), np.linalg.norm(v); t = min(r[i], .45 * lu, .45 * lv)
            s, e = b + u / lu * t, b + v / lv * t
            for k in np.linspace(0, 1, n + 1):
                out.append((1 - k) ** 2 * s + 2 * k * (1 - k) * b + k * k * e)
        return np.array(out)
    O = rnd(L, [.05, .06, .08, .08, .03, .05, .05, .2, .1]); cen = O.mean(0)
    # inward direction in the loop: towards the loop's own middle line
    tg = unit(np.roll(O, -1, 0) - np.roll(O, 1, 0)); back = np.array([0, .15, -1.0]); inn = unit(np.cross(tg, np.tile(back, (len(O), 1))))
    if np.einsum("ij,ij->i", inn, cen - O).mean() < 0:
        inn = -inn
    f = lambda k, b: O + inn * k + np.array([0, 0, -b])
    ring = [f(0, -.05), f(-.002, -.012), f(.001, 0), f(.008, .006), f(.020, .004), f(.028, -.006), f(.030, -.05)]
    loft(p, ring, DK, crease=60, flip=not True)
    # liner running forward, dark
    lin = [f(.030, -.05)]
    for t in ((.3, .6, 1.) if fine else (1.,)):
        q = f(.030 + .025 * t, -.05); q = q.copy(); q[:, 2] += (-1.735 - q[:, 2]) * t; q[:, 1] += (.30 - q[:, 1]) * .10 * t; lin.append(q)
    loft(p, lin, DK2, crease=50)
    # outer skin from the arch back to the frame
    ny = 14 if fine else 4; zz = np.linspace(-1.655, -1.915, 16 if fine else 4)
    G = np.zeros((len(zz), ny, 3))
    for i, z_ in enumerate(zz):
        t = i / (len(zz) - 1); yy = np.linspace(.135, float(low_y(z_)) + .004, ny); e = O[:n + 1]
        G[i] = np.stack([1.062 - .040 * t ** 1.5 - .012 * sstep(.4, .64, yy) - .02 * sstep(.25, .13, yy), yy, z_ - (.03 * sstep(.2, .6, yy)) * t], -1)
    g = Surf.grid(G); g = g if g.N[:, 0].mean() > 0 else Surf.grid(G, True)
    g = g.cut(arch_f); g.put(p, DK); g.hem(p, DK, .05, .004)
    # shelf under the painted tail, stepped: painted lip, dark band with the light bar, frame
    xs = np.linspace(0, .985, 40 if fine else 10)
    rm = skin.rim(xs, False); ye, zr = rm[:, 1] - .002, rm[:, 2] + .004
    band = np.stack([np.stack([xs, ye - a, zr + b], -1) for a, b in ((-.002, .03), (.012, .022), (.014, .045), (.062, .050), (.064, .012), (.085, .006), (.098, .030))], 1)
    sf = Surf.grid(band); sf = sf if sf.N[:, 2].mean() < 0 else Surf.grid(band, True); sf.put(p, DK2)
    # full-width light line in the band, brighter blocks at the ends, amber and white cells inside
    bar = np.stack([xs, ye - .030, zr + .042], -1); m = xs <= .955
    led_strip(p, bar[m], .0075, (0, 0, -1), TAIL, 84 if fine else 4)
    for x0, x1, lk, dy, w, k in ((.50, .69, TAIL, .046, .012, 14), (.73, .93, TAIL, .046, .012, 14), (.36, .47, IND, .046, .010, 10), (.27, .33, REV, .046, .010, 5)):
        q = np.linspace(x0, x1, 5)
        led_strip(p, np.stack([q, np.interp(q, xs, ye) - dy, np.interp(q, xs, zr) + .040], -1), w, (0, 0, -1), lk, k if fine else 1)
    # upright blades on the corners with a red edge (from the second reference car)
    bl = fillet([(-1.80, .640), (-1.985, .672), (-2.035, .655), (-2.045, .560), (-1.985, .235), (-1.955, .215), (-1.935, .245), (-1.965, .520), (-1.90, .600)],
                [.02, .03, .02, .03, .02, .01, .02, .05, .04], 5)
    prism(p, bl, (1.028, 0, 0), (0, 0, 1), (0, 1, 0), -.012, CARB, .003)
    ed = catmull([(1.023, .645, -2.042), (1.023, .560, -2.049), (1.023, .40, -2.020), (1.023, .245, -1.990)], 6)
    led_strip(p, ed, .007, (0, 0, -1), TAIL, 40 if fine else 1)
    if fine:
        # ribs curving down inside, and diffuser strakes on the floor
        for k in range(6):
            x = .300 + k * .036
            c_ = catmull([(x, .520, -2.085), (x + .006, .46, -2.120), (x + .012, .34, -2.125), (x + .02, .24, -2.150)], 6)
            dp = np.array([0, .004, .050])
            loft(p, np.stack([c_ + (-.003, 0, 0), c_ + (.003, 0, 0), c_ + (.002, 0, 0) + dp, c_ + (-.002, 0, 0) + dp], 1), TI if k % 6 == 9 else DK, cap0=True, cap1=True, crease=40)
        for x in (.40, .56, .72, .87):
            q = fillet([(-1.74, .10), (-2.0 - .32 * (1 - x) * .9, .125), (-2.0 - .30 * (1 - x) * .9, .215), (-1.74, .235)], .01, 3)
            prism(p, q, (x, 0, 0), (0, 0, 1), (0, 1, 0), -.005, CARB, .001)
    # diffuser floor and underside
    fl = np.array([(.200, .094, -1.70), (1.0, .094, -1.70), (1.03, .20, -1.90), (.900, .135, -2.055), (.560, .110, -2.24), (.262, .095, -2.32)])
    c_ = np.array([(.5, .10, -1.95)]); P = np.vstack([fl, c_]); T = np.array([(6, i, (i + 1) % 6) for i in range(6)])
    p.add(P, T, CARB, 1); p.add(P, T[:, ::-1], CARB, 1)
    # back wall inside
    prism(p, [(.20, .10), (.60, .10), (.60, .60), (.20, .60)], (0, 0, -1.735), (1, 0, 0), (0, 1, 0), .004, BLK)
    return p


# --- hover gear. Left side; wheels-down pose, in car position ---
# The body rides RIDE_LIFT higher on its wheels than the concept's 66 mm (build_time_car.py lifts
# every body part by it after the build; the hover hinges here are body parts, so they go up too),
# and the wheels sit 42.5 mm further in than its 1,850 / 1,810 mm tracks, which put the tyres'
# outer faces 38 mm (front) and 27 mm (rear) past the fender lips: here they tuck under them and
# clear the body at full lock and full bump (tools/cars/check_wheels.py aeon).
RIDE_LIFT = .030
PIV = {True: np.array([.660, .195 + RIDE_LIFT, FZ]), False: np.array([.640, .175 + RIDE_LIFT, RZ])}
HUBX = {True: .8825, False: .8725}
# How far each wheel slides out before it swings flat. The rear goes 50 mm further than the front:
# raised and tucked in, its 315 mm tyre would otherwise fold up against the floor beside the sill.
SLIDE = {True: .200, False: .250}


def hover_slide(front=True, fine=True):
    """Rails and carriage: slide out with the wheel, never swing."""
    p = Part("hover_slide_front" if front else "hover_slide_rear"); P = PIV[front]; y0 = FR if front else RR; z0 = P[2]; xi = .295 if front else .315
    for s in (1, -1):
        zr_ = z0 + .118 * s
        cyl(p, (xi, P[1], zr_), (P[0] - .012, P[1], zr_), .017, CHR, 18, bevel=.002)
        prism(p, fillet([(-.040, -.030), (.022, -.030), (.022, .030), (-.040, .030)], .012, 4), (P[0], P[1], zr_ - .016), (1, 0, 0), (0, 1, 0), .032, ALU, .003)
        torus(p, (P[0], P[1], zr_ + .0175 * s), (0, 0, 1), .014, .003, GOLD, 18, 7)
        # upper latch arms: hold the top of the upright on the road, let go to swing
        a, b = np.array([xi, y0 + .105, z0 + .095 * s]), np.array([HUBX[front] - .165, y0 + .088, z0 + .030 * s])
        tube(p, [a, b], [.0105, .0125], TI, 10, flat=.7)
        prism(p, fillet([(-.012, -.016), (.018, -.012), (.026, 0), (.018, .012), (-.012, .016)], .004, 3), b - (0, 0, .006), (1, 0, 0), (0, 1, 0), .012, GOLD, .002)
    box(p, (P[0] - .060, P[1], z0), (.016, .024, .100), ALU, None, .004)
    if fine:
        cyl(p, (xi, P[1] + .045, z0), (P[0] - .050, P[1] + .045, z0), .012, CHR, 14); cyl(p, (P[0] - .10, P[1] + .045, z0), (P[0] - .046, P[1] + .045, z0), .019, GOLD, 16, bevel=.003)
        for s in (1, -1):
            for y in (-.014, .014):
                bolt(p, (P[0] - .044, P[1] + y, z0 + .07 * s), (1, 0, 0), .005, TI)
        tube(p, catmull([(xi, P[1] + .07, z0 - .05), (P[0] - .10, P[1] + .085, z0 - .055), (P[0] - .03, P[1] + .05, z0 - .05), (P[0] - .004, P[1] + .024, z0 - .045)], 7), .005, RED, 7)
        tube(p, catmull([(xi, P[1] + .07, z0 + .05), (P[0] - .10, P[1] + .080, z0 + .055), (P[0] - .03, P[1] + .05, z0 + .05), (P[0] - .004, P[1] + .024, z0 + .045)], 7), .005, YEL, 7)
        led_strip(p, [(P[0] - .0435, P[1] + .012, z0 - .045), (P[0] - .0435, P[1] + .012, z0 + .045)], .004, (1, 0, 0), TIME, 10)
    return p


def hover_arm(front=True, fine=True):
    """The swinging arm from the hinge to the hub, with the lift turbine in the hub's inner face."""
    p = Part("hover_arm_front" if front else "hover_arm_rear"); P = PIV[front]; y0 = FR if front else RR; z0 = P[2]; hx = HUBX[front]
    c = np.array([hx, y0, z0]); wi = -.1325 if front else -.1575      # inner face of the tyre
    X = np.array([1., 0, 0]); xb = c[0] - .052
    # hinge barrel
    cyl(p, P - (0, 0, .098), P + (0, 0, .098), .021, STEEL, 22, bevel=.003); cyl(p, P - (0, 0, .150), P + (0, 0, .150), .009, CHR, 14, bevel=.001)
    # upright and nacelle: a ring housing with a turbine you look into from above once folded
    R = .096; xa = c[0] + wi + .008
    lathe(p, [(R, xb - c[0]), (R, xa - c[0] + .010), (R - .004, xa - c[0] + .002), (R - .012, xa - c[0]), (R - .019, xa - c[0] + .006), (R - .021, xa - c[0] + .040)][::-1], c, X, ALU, 48 if fine else 16, 50)
    lathe(p, [(R - .021, xa - c[0] + .040), (.020, xa - c[0] + .046)], c, -X * -1, BLK, 40 if fine else 12)
    fan(p, c + X * (xa - c[0] + .022), -X, R - .023, 13 if fine else 6, TI, GOLD, 40)
    torus(p, c + X * (xa - c[0] - .001), X, R - .008, .0032, TIME, 48 if fine else 14, 8)
    lathe(p, [(R, 0), (.045, .012), (.043, .030)], c + X * (xb - c[0]), X, STEEL, 32 if fine else 12)
    if fine:
        for k in range(8):
            a = np.radians(45 * k + 22.5); bolt(p, c + X * (xa - c[0] + .016) + np.array([0, np.cos(a), np.sin(a)]) * (R + .001), (0, np.cos(a), np.sin(a)), .005, TI)
    # twin arms: broad cast blades, lightened
    for s in (1, -1):
        zc = z0 + s * .060
        q = np.array([(P[0], P[1]), (P[0] + .055, P[1] + .012), (c[0] + wi - .012, y0 - .100), (xa + .030, y0 - .080)]); q = catmull(q, 6)
        w = np.linspace(.026, .034, len(q))[:, None]; tg = unit(np.gradient(q, axis=0)); nn = np.c_[-tg[:, 1], tg[:, 0]]
        poly = np.r_[q + nn * w, (q - nn * w)[::-1]]
        prism(p, poly, (0, 0, zc - .011), (1, 0, 0), (0, 1, 0), .022, look(PLAIN, (.70, .71, .72)), .004)
        if fine:
            for t in (5, 9, 13):
                lathe(p, [(.0085, -.0118), (.0085, .0118)], (*q[t], zc), (0, 0, 1), BLK, 14); [lathe(p, [(.0085, 0), (0, 0)], (*q[t], zc + k * .0116), (0, 0, k), BLK, 14) for k in (1, -1)]
    # ram that throws the arm over, hoses, cable
    a, b = P + (.012, -.040, 0), np.array([xa + .012, y0 - .108, z0]); cyl(p, a, a + (b - a) * .62, .0135, BLK, 16, bevel=.002); cyl(p, a, b, .0075, CHR, 12)
    if fine:
        ball(p, a, .015, STEEL, 12, 8); ball(p, b, .013, STEEL, 12, 8)
        for s, lk in ((1, RED), (-1, YEL)):
            tube(p, catmull([P + (-.002, .024, .045 * s), P + (.040, .060, .050 * s), (c[0] + wi - .030, y0 - .035, z0 + .055 * s), (xa + .012, y0 - .01, z0 + (R + .004) * s)], 8), .0048, lk, 7)
    return p


def rails(front=True):
    """What the carriage slides in: fixed sleeves in the wheel tub's wall (left)."""
    p = Part("rails"); P = PIV[front]; x = .604 if front else .584; y0 = FR if front else RR
    for s in (1, -1):
        cyl(p, (x - .17, P[1], P[2] + .118 * s), (x + .014, P[1], P[2] + .118 * s), .025, ALU, 20, bevel=.003)
        torus(p, (x + .013, P[1], P[2] + .118 * s), (1, 0, 0), .0205, .0035, GOLD, 20, 7)
        prism(p, fillet([(-.030, -.022), (.030, -.022), (.030, .022), (-.030, .022)], .008, 3), (x, y0 + .100, P[2] + .062 * s), (0, 0, -1), (0, 1, 0), .008, STEEL, .002)
    prism(p, fillet([(-.16, -.045), (.16, -.045), (.16, .075), (-.16, .075)], .02, 4), (x, P[1], P[2]), (0, 0, -1), (0, 1, 0), .006, DK, .002)
    text(p, "KEEP CLEAR - WHEEL SWINGS", .011, (x + .0066, P[1] + .058, P[2]), (0, 0, -1), (0, 1, 0), YEL, .0004)
    # hot-strip lift jets on the tub's roof, seen when the wheels are down flat
    for k in range(5):
        box(p, (x + .003, y0 + .20 - .02 * k, P[2]), (.002, .0035, .09 - .01 * k), TIME)
    return p


# --- plate and booster ---
PLATE_H = np.array([0, .332, -2.168])            # the hinge line along the bottom of the plate panel
BOO_C = np.array([0, .440, -2.395]); BOO_IN = np.array([0, 0, .262])


def plate_panel(fine=True):
    p = Part("plate_panel"); z = PLATE_H[2]; X, Y = np.array([-1., 0, 0]), np.array([0, 1., 0])   # u x v = -z: outward to the rear
    o = np.array([0, .4425, z + .008])
    prism(p, fillet([(-.186, -.100), (.186, -.100), (.186, .092), (.170, .108), (-.170, .108), (-.186, .092)], .010, 4), o, X, Y, .014, DK, .003)
    pz = z - .0062
    prism(p, fillet([(-.1525, -.076), (.1525, -.076), (.1525, .076), (-.1525, .076)], .012, 4), (0, .428, pz), X, Y, .0022, look(PLAIN, (.87, .88, .86)), .0006)
    lk = look(PLAIN, (.05, .12, .32))
    if fine:
        text(p, "B4 NOW", .074, (0, .424, pz - .0022), X, Y, lk, .0012); text(p, "KASKAW", .021, (0, .486, pz - .0022), X, Y, RED, .0006)
        text(p, "ROADS OPTIONAL", .0125, (0, .3655, pz - .0022), X, Y, lk, .0006)
        for sx in (1, -1):
            bolt(p, (.122 * sx, .488, pz - .0020), (0, 0, -1), .0055, CHR); bolt(p, (.122 * sx, .368, pz - .0020), (0, 0, -1), .0055, CHR)
            box(p, (.060 * sx, .5205, z - .010), (.016, .005, .006), BLK, None, .002); box(p, (.060 * sx, .5150, z - .010), (.012, .0012, .004), look(LAMP, (1, 1, 1), 0))
    led_strip(p, [(-.150, .5385, z - .0065), (.150, .5385, z - .0065)], .0065, (0, 0, -1), TAIL, 34 if fine else 1)
    # back face: a ribbed heat shield, warning text, latch pins and the hinge knuckles
    zb = z + .008
    for k in range(11 if fine else 0):
        box(p, (-.15 + .03 * k, .4425, zb + .0015), (.004, .088, .002), STEEL, None, .001)
    prism(p, fillet([(-.17, -.094), (.17, -.094), (.17, .094), (-.17, .094)], .01, 3), (0, .4425, zb - .0002), (1, 0, 0), Y, .0012, look(METAL, (.55, .50, .46), .35))
    if fine:
        box(p, (0, .4425, zb + .004), (.105, .022, .0018), YEL, None, .0008); text(p, "BOOSTER - STAND WELL BACK", .0115, (0, .4425, zb + .0060), (-1, 0, 0), -Y, BLK, .0004)
        for sx in (1, -1):
            cyl(p, (.150 * sx, .538, zb), (.150 * sx, .538, zb + .012), .006, CHR, 12, bevel=.002)
    for x in (-.14, 0, .14):
        cyl(p, PLATE_H + (x - .030, 0, 0), PLATE_H + (x + .030, 0, 0), .0075, ALU, 14, bevel=.001)
    return p


def booster(fine=True):
    """The rear nozzle, fully out: petals, afterburner ring, combustion can, slide shoes."""
    p = Part("booster"); c = BOO_C; Z = np.array([0, 0, -1.]); n = 56 if fine else 16; L = .385     # axis points out of the back
    q = lambda *a: [(r, h) for r, h in a]
    lathe(p, q((0, -L), (.050, -L), (.074, -L + .012), (.080, -L + .030), (.080, -.175), (.086, -.170), (.086, -.150), (.080, -.145), (.080, -.115)), c, Z, TI, n)
    lathe(p, q((.080, -.115), (.091, -.108), (.091, -.092), (.086, -.086)), c, Z, GOLD, n)
    # sixteen overlapping petals, heat-blued toward the lip
    for k in range(16 if fine else 8):
        N_ = 16 if fine else 8; a0 = 2 * np.pi * k / N_; w = np.pi / N_ * 1.10; rows, cols = [], []
        for t in np.linspace(0, 1, 6):
            r = .087 + .010 * np.sin(np.pi * (.15 + .55 * t)) - .012 * t ** 2 + (.0018 if k % 2 else 0); h = -.090 + .090 * t
            ring = [(r + .0014 * (j % 2 == 0), a0 + w * (-1 + 2 * j / 4)) for j in range(5)] + [(r - .004, a0 + w * (1 - 2 * j / 4)) for j in range(5)]
            rows.append([c + Z * h + rr * np.array([np.cos(a), np.sin(a), 0]) for rr, a in ring])
            cols.append((np.array([.62, .60, .58]) * (1 - t) + np.array([.36, .34, .56]) * t) if t < .8 else np.array([.50, .30, .26]))
        P = np.array(rows).reshape(-1, 3); T = ring_tris(6, 10); f = face_normals(P, T); m = P[T].mean(1) - P.mean(0)
        if np.einsum("ij,ij->i", f, m).sum() < 0: T = T[:, ::-1]
        e = np.arange(10) + 50; cp = np.stack([np.full(8, 50), e[1:-1], e[2:]], 1); nn = np.cross(P[cp[0, 1]] - P[cp[0, 0]], P[cp[0, 2]] - P[cp[0, 0]]); cp = cp if nn @ Z > 0 else cp[:, ::-1]
        p.add(P, np.concatenate([T, cp]), look(METAL, (.6, .6, .6), .30), 30, np.repeat(np.array(cols), 10, 0))
    # inside: throat, flame holder rings, glowing injector face
    lathe(p, q((.0815, -.002), (.078, -.050), (.060, -.095), (.052, -.150), (.052, -.156)), c, Z, look(METAL, (.30, .27, .27), .45), n)
    lathe(p, q((.052, -.156), (0, -.150)), c, Z, TIMEHOT, n)
    for r, h in ((.044, -.118), (.026, -.110)):
        torus(p, c + Z * h, Z, r, .0032, STEEL, 36 if fine else 12, 7)
    torus(p, c + Z * -.098, Z, .0935, .0028, TIME, 48 if fine else 14, 7)
    if fine:
        for k in range(4):
            a = np.radians(45 + 90 * k); u = np.array([np.cos(a), np.sin(a), 0]); tube(p, [c + Z * -.114 + u * .010, c + Z * -.114 + u * .053], .0022, STEEL, 6)
        for k in range(12):  # petal actuators and feed pipes
            a = 2 * np.pi * (k + .5) / 12; u = np.array([np.cos(a), np.sin(a), 0]); cyl(p, c + u * .0865 + Z * -.168, c + u * .0915 + Z * -.112, .0042, STEEL, 8); cyl(p, c + u * .089 + Z * -.140, c + u * .0945 + Z * -.080, .0024, CHR, 7)
        for k in range(6):
            a = 2 * np.pi * k / 6 + .3; u = np.array([np.cos(a), np.sin(a), 0]); r = np.linspace(-L + .02, -.18, 8); tube(p, [c + u * (.083 + .004 * np.sin(6 * h)) + Z * h for h in r], .0038, (COPPER_, STEEL)[k % 2], 7)
        for h in (-.335, -.255, -.205):
            torus(p, c + Z * h, Z, .081, .0024, STEEL, 40, 6)
    for s in (1, -1):  # slide shoes on the bay's rails
        box(p, c + (.094 * s, 0, .285), (.014, .016, .070), ALU, None, .003)
    return p


COPPER_ = look(METAL, (.80, .46, .30), .28)


def tail_bay(fine=True):
    """The recess the booster lives in, behind the plate (fixed to the body)."""
    p = Part("bay"); z0, z1 = -1.742, -2.152; x, y0, y1 = .188, .334, .552
    for a, b, c_, d in (((-x, y0), (x, y0), 0, 0), ((x, y0), (x, y1), 0, 0), ((x, y1), (-x, y1), 0, 0), ((-x, y1), (-x, y0), 0, 0)):
        P = [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)]; p.add(P, [(0, 1, 2), (0, 2, 3)], BLK); p.add(P, [(0, 2, 1), (0, 3, 2)], DK2)
    q = [(-x, y0, z0), (x, y0, z0), (x, y1, z0), (-x, y1, z0)]; p.add(q, [(0, 2, 1), (0, 3, 2)], BLK); p.add(q, [(0, 1, 2), (0, 2, 3)], BLK)
    for s in (1, -1):
        box(p, (s * .150, BOO_C[1], -1.945), (.034, .008, .190), STEEL, None, .002); box(p, (s * .118, BOO_C[1] - .012, -1.945), (.004, .010, .190), CHR, None, .001)
        led_strip(p, [(s * .180, .545, -2.12), (s * .180, .545, -1.80)], .005, (0, -1, 0), AMB_, 14 if fine else 1)
    if fine:
        for k in range(6):
            for s in (1, -1):
                box(p, (0, y0 + .003 if s < 0 else y1 - .003, -1.80 - .06 * k), (.165, .003, .004), DK, None, .001)
    # frame round the opening, and the keel below that the open plate hangs against
    fr = fillet([(-.204, .318), (.204, .318), (.204, .556), (-.204, .556)], .014, 4); inn = fillet([(-.1885, .333), (.1885, .333), (.1885, .5525), (-.1885, .5525)], .012, 4)
    loft(p, np.stack([np.c_[fr, np.full(len(fr), z1 + .06)], np.c_[fr, np.full(len(fr), z1 - .002)], np.c_[inn, np.full(len(fr), z1 - .002)], np.c_[inn, np.full(len(fr), z1 + .03)]], 0), DK, crease=30)
    prism(p, fillet([(-.196, .100), (.196, .100), (.196, .320), (-.196, .320)], .01, 3), (0, 0, -2.075), (-1, 0, 0), (0, 1, 0), .010, CARB, .002)
    for x_ in (-.07, .07):
        cyl(p, PLATE_H + (x_ - .030, 0, 0), PLATE_H + (x_ + .030, 0, 0), .0070, STEEL, 14)
        box(p, PLATE_H + (x_, -.004, .012), (.026, .006, .012), STEEL, None, .001)
    if fine:
        for x_ in (-.12, -.04, .04, .12):
            prism(p, fillet([(-2.082, .105), (-2.082, .300), (-2.090, .300), (-2.135, .105)], .004, 2), (x_ - .003, 0, 0), (0, 0, 1), (0, 1, 0), -.006 if False else .006, CARB)
        torus(p, (.150, .150, -2.115), (1, 0, 0), .022, .005, RED, 22, 8)
    return p


AMB_ = look(EMIT, (1, .56, .08))


def underfloor(fine=True):
    """Lift grilles under the floor: what holds the car up in hover."""
    p = Part("under")
    for s in (1, -1):
        for z0 in (.62, -.35):
            pl = fillet([(-.075, -.24), (.075, -.24), (.075, .24), (-.075, .24)], .03, 5)
            prism(p, pl * (1, 1), (s * .46, .073, z0), (1, 0, 0), (0, 0, 1), .005, BLK, .001)
            for k in range(17 if fine else 3):
                box(p, (s * .46, .0665, z0 - .216 + .027 * k * (1 if fine else 8)), (.066, .0016, .0035), TIME if k % 2 == 0 else STEEL)
    return p


def dampers(front=True):
    """Fixed inboard springs, seen through the rear bay and under the nose (left)."""
    p = Part("damp"); z0, y0 = (FZ, FR) if front else (RZ, RR); xi = .44
    a, b = np.array([xi + .03, y0 + .235, z0 - .03]), np.array([xi - .20, y0 + .215, z0 - .03])
    if not front:
        a, b = np.array([.50, .60, z0 - .20]), np.array([.27, .58, z0 - .20])
    cyl(p, a, b, .010, CHR, 12); cyl(p, a + (b - a) * .42, b, .021, GOLD, 16, bevel=.003)
    t = np.linspace(0, 7 * 2 * np.pi, 90); h = a + (b - a) * (.06 + .62 * t[:, None] / t[-1])
    tube(p, h + np.stack([0 * t, .032 * np.sin(t), .032 * np.cos(t)], -1), .0045, RED if front else YEL, 7)
    prism(p, fillet([(0, 0), (.07, .02), (.045, .075)], .008, 3), a - (.03, .06, .007), (1, 0, 0), (0, 1, 0), .014, ALU, .002)
    tube(p, [a - (0, .05, 0), (.585, y0 - .02, z0 - .05)], .010, GOLD, 10)
    return p


def dorsal(skin):
    """Twin dorsal fins, one each side of the reactor bay, with a time-coil line along the top."""
    p = Part("fin")
    z = np.linspace(-1.10, -1.99, 26); x0 = np.interp(z, [-1.99, -1.10], [.245, .300])
    B, _ = skin.on(x0, z, -.006); t = np.linspace(0, 1, 26)
    h = .165 * sstep(0, .75, t) * (1 - .12 * sstep(.8, 1, t)) + .004
    w = .0075 * np.sin(np.pi * np.clip(t * .93 + .05, 0, 1)) ** .6 + .0008
    top = B + np.stack([.10 * h, h, -.10 * h], -1)
    ring = np.stack([B + np.stack([w * 1.4, 0 * w, 0 * w], -1), (B + top) / 2 + np.stack([w, 0 * w, 0 * w], -1), top + np.stack([w * .5, 0 * w, 0 * w], -1),
                     top - np.stack([w * .5, 0 * w, 0 * w], -1), (B + top) / 2 - np.stack([w, 0 * w, 0 * w], -1), B - np.stack([w * 1.4, 0 * w, 0 * w], -1)], 1)
    loft(p, ring, CARB, cap0=True, cap1=True, crease=45)
    tube(p, top[4:] + (0, .0028, 0), .0028, TIME, 6)
    tube(p, np.linspace(top[-1], B[-1] + (0, .02, 0), 6) + (0, 0, -.002), .0025, TIME, 6)
    return p
