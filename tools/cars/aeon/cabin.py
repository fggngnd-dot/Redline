"""The cabin: tub, seats, dash with the three date rows, console, roof panel, and the time device."""
from kit import *
from shell import *
from lower import DK, DK2, BLK, CARB, TI, ALU, STEEL, GOLD, CHR, WHT, RED, YEL, TIME, TIMEHOT, BRZ, led_strip
from wheels import badge

TAN = look(PLAIN, (.56, .355, .215)); TAN2 = look(PLAIN, (.47, .29, .17)); LEA = look(PLAIN, (.085, .085, .092)); SUE = look(PLAIN, (.125, .125, .135))
CREAM = look(PLAIN, (.74, .70, .64)); STITCH = look(PLAIN, (.84, .62, .36)); CARPET = look(PLAIN, (.050, .050, .056)); SCREEN = look(PLAIN, (.012, .013, .016))
COPPER = look(METAL, (.80, .46, .30), .28); BRASS = look(METAL, (.80, .64, .33), .30); GREEN = look(EMIT, (.20, 1, .35)); REDL = look(EMIT, (1, .10, .06)); AMB = look(EMIT, (1, .56, .08))
WARM = look(EMIT, (1, .72, .42)); RUBB = look(PLAIN, (.035, .035, .037))
SX = .365                                       # seat centre from the middle
HIPS = np.array([SX, .262, .070]); EYE = np.array([SX, .800, -.150]); STEER = np.array([SX, .585, .485])


def along(pts, per=8):
    return catmull(np.asarray(pts, float), per)


def pillow(p, C, U, V, W, puff, lk, nu=14, nv=16, e=5):
    """An upholstered pad on a curved spine: C centre points, U across, V up out of the shell, W half widths."""
    m = len(C); a = np.linspace(-1, 1, nu); t = np.linspace(-1, 1, m)
    G = np.zeros((m, nu, 3))
    for i in range(m):
        h = puff * (1 - np.abs(a) ** e) ** .5 * (1 - abs(t[i]) ** e) ** .5
        G[i] = C[i] + np.outer(a * W[i], U[i]) + np.outer(h, V[i])
    g = Surf.grid(G)
    if np.einsum("ij,ij->i", g.N, np.repeat(V, nu, 0)).mean() < 0:
        g = Surf.grid(G, True)
    g.put(p, lk); return G


def stitches(p, line, lk=STITCH, step=.0075, r=.0007):
    L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
    f = lambda s: np.stack([np.interp(s, L, line[:, k]) for k in range(3)], -1)
    for s in np.arange(step / 2, L[-1] - step, step):
        a, b = f(np.array([s, s + step * .62])); box(p, (a + b) / 2, (r, r, np.linalg.norm(b - a) / 2), lk, basis(b - a))


def seat(fine=True):
    """The left seat."""
    p = Part("seat"); m = 26 if fine else 10
    prof = along([(.500, .275), (.400, .262), (.250, .205), (.100, .165), (.005, .178), (-.055, .262), (-.140, .420), (-.225, .580), (-.300, .715), (-.345, .800)], 6)
    L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))]; T = L[-1]
    cen = lambda s: np.stack([np.interp(s, L, prof[:, 1]), np.interp(s, L, prof[:, 0])], -1)

    def fr(s):
        c = cen(s); d = unit(cen(s + .004) - cen(s - .004)); C = np.stack([np.full(len(s), SX), c[:, 0], c[:, 1]], -1)
        V = np.stack([0 * s, -d[:, 1], d[:, 0]], -1); V = np.where((V @ np.array([0, .6, .8]))[:, None] < 0, -V, V)
        return C, np.tile((1., 0, 0), (len(s), 1)), V
    s = np.linspace(.004, T - .004, m * 2); C, U, V = fr(s); t = s / T
    w = np.interp(t, [0, .12, .40, .55, .75, .88, 1], [.215, .235, .240, .250, .262, .200, .135])
    bo = np.interp(t, [0, .15, .36, .5, .62, .78, .9, 1], [.012, .060, .085, .090, .105, .075, .03, .01])
    # carbon shell with raised bolsters
    a = np.linspace(-1, 1, 23); G = np.zeros((len(s), 23, 3))
    for i in range(len(s)):
        G[i] = C[i] + np.outer(a * w[i], U[i]) + np.outer(bo[i] * sstep(.55, 1, np.abs(a)) - .012, V[i])
    g = Surf.grid(G); g = g if np.einsum("ij,ij->i", g.N, np.repeat(V, 23, 0)).mean() > 0 else Surf.grid(G, True)
    g.put(p, CARB); g.hem(p, CARB, .014, .004); g.back(p, CARB, -.016)
    pad = lambda s0, s1, x0, x1, pf, lk, k=12: _pad(p, fr, w_at, bo_at, T, s0, s1, x0, x1, pf, lk, k)
    w_at = lambda q: np.interp(q / T, t, w); bo_at = lambda q: np.interp(q / T, t, bo)
    # cream inserts in two halves, tan flanks, dark head pad: the split runs up the middle as on the reference
    for x0, x1 in ((-.54, -.015), (.015, .54)):
        for s0, s1, lk in ((.02, .27, CREAM), (.285, .50, CREAM), (.56, .72, CREAM), (.735, .90, CREAM)):
            pad(s0 * T / .96, s1 * T / .96, x0, x1, .026, lk)
    for sg in (1, -1):
        for s0, s1 in ((.03, .44), (.52, .80)):
            pad(s0 * T, s1 * T, .57 * sg, .97 * sg, .022, TAN, 18)
    if fine:
        for sg in (1, -1):
            for u in (.545, .56):
                q = np.linspace(.03 * T, .84 * T, 60); cc, uu, vv = fr(q)
                ln = cc + uu * (u * w_at(q) * sg)[:, None] + vv * .012
                if u > .55:
                    tube(p, ln, .0022, TAN2, 6)
    # head rest on two posts
    hc = np.array([SX, .842, -.336]); ax = unit([0, .55, .85])
    ball(p, hc, (.108, .052, .036), LEA, 24, 12, .55, np.stack([np.array([1., 0, 0]), np.cross(ax, [1., 0, 0]), ax], 1))
    ball(p, hc + ax * .024, (.082, .036, .026), CREAM, 20, 10, .6, np.stack([np.array([1., 0, 0]), np.cross(ax, [1., 0, 0]), ax], 1))
    # belts: shoulder straps, lap straps, crotch strap, rotary buckle
    if fine:
        web = look(PLAIN, (.10, .24, .34)) if False else look(PLAIN, (.42, .06, .05))
        bk = np.array([SX, .335, .035])

        def strap(pts, wv, hw=.0215):
            q = along(pts, 7); n = len(q); W = unit(np.broadcast_to(np.asarray(wv, float), (n, 3)))
            tg = unit(np.gradient(q, axis=0)); N = unit(np.cross(tg, W)); W = np.cross(N, tg)
            loft(p, np.stack([q - W * hw, q + N * .0012 - W * hw * .96, q + N * .0012 + W * hw * .96, q + W * hw, q - N * .0012], 1), web, cap0=True, cap1=True, crease=50)
            for e in (-.8, .8):
                stitches(p, q + W * hw * e + N * .0014, look(PLAIN, (.60, .14, .11)), .010, .0005)
        for sg in (1, -1):
            strap([(SX + .075 * sg, .775, -.300), (SX + .078 * sg, .690, -.225), (SX + .070 * sg, .560, -.135), (SX + .040 * sg, .420, -.030), bk + (.018 * sg, .012, -.004)], (1, 0, 0))
            strap([(SX + .232 * sg, .235, -.02), (SX + .190 * sg, .285, .010), (SX + .110 * sg, .318, .035), bk + (.026 * sg, 0, .002)], (0, .5, .85), .019)
            box(p, (SX + .062 * sg, .545, -.123), (.027, .0035, .020), STEEL, basis((0, .85, -.5)), .0015)
        strap([bk + (0, -.02, .012), (SX, .262, .105), (SX, .232, .190)], (1, 0, 0), .016)
        nrm = unit([0, .72, .69])
        lathe(p, [(.034, -.006), (.035, .004), (.031, .009), (.012, .010), (.011, .013), (0, .013)], bk, nrm, ALU, 24); torus(p, bk + nrm * .009, nrm, .020, .0016, RED, 20, 6)
        # seat rails and a height motor
        for sg in (1, -1):
            box(p, (SX + .17 * sg, .118, .20), (.014, .010, .27), STEEL, None, .003)
    return p


def _pad(p, fr, w_at, bo_at, T, s0, s1, x0, x1, pf, lk, k):
    n = 12; s = np.linspace(s0, min(s1, T * .985), k); C, U, V = fr(s); a = np.linspace(0, 1, n); G = np.zeros((k, n, 3)); q = np.linspace(-1, 1, k); b = 2 * a - 1
    for i in range(k):
        x = x0 + (x1 - x0) * a
        h = bo_at(s[i]) * sstep(.55, 1, np.abs(x)) - .012 + pf * np.clip((1 - np.abs(b) ** 6) * (1 - abs(q[i]) ** 8), 0, 1) ** .5 + .002
        G[i] = C[i] + np.outer(x * w_at(s[i]), U[i]) + np.outer(h, V[i])
    g = Surf.grid(G); g = g if np.einsum("ij,ij->i", g.N, np.repeat(V, n, 0)).mean() > 0 else Surf.grid(G, True)
    g.put(p, lk)


def steering(fine=True):
    """A squared-off yoke wheel with flat top and bottom, in car position."""
    p = Part("steering"); ax = unit([0, .34, -.94]); r = np.array([-1., 0, 0]); u = np.cross(ax, r)
    if u[1] < 0:
        u = -u
    B = np.stack([r, u, ax], 1); o = STEER
    w = lambda x, y, z=0.: o + B @ np.array([x, y, z])
    rim = fillet([(-.165, -.085), (-.120, -.112), (.120, -.112), (.165, -.085), (.172, .055), (.140, .098), (-.140, .098), (-.172, .055)], [.03, .04, .04, .03, .04, .035, .035, .04], 6 if fine else 2)
    pts = np.array([w(x, y) for x, y in rim])
    tube(p, pts, .0150, LEA, 14 if fine else 6, closed=True, flat=.86)
    if fine:
        # grips, centre stripe, stitching round the inside
        for s in (1, -1):
            g = along([w(.168 * s, -.055, .001), w(.1725 * s, 0, .002), w(.168 * s, .050, .001)], 8); tube(p, g, .0180 + 0 * g[:, 0], SUE, 14)
            box(p, w(.150 * s, .012, .020), (.012, .030, .003), CARB, B, .001)
        q = np.array([w(x * .915, y * .87, .004) for x, y in np.vstack([rim, rim[:1]])]); stitches(p, q, STITCH, .008, .0006)
        prism(p, [(-.008, -.018), (.008, -.018), (.008, .018), (-.008, .018)], w(0, .098, .0), B[:, 0], B[:, 2], .0162, look(PLAIN, (.10, .55, .75)), .001) if False else None
        tube(p, [w(-.008, .0985, .0), w(.008, .0985, .0)], .0158, TIME, 14, flat=.86)
    # spokes and hub
    for s in (1, -1):
        prism(p, fillet([(.045 * s, -.028), (.158 * s, -.040), (.164 * s, -.004), (.050 * s, .026)], .008, 3), w(0, 0, -.006), B[:, 0], B[:, 1], .012, CARB, .002)
        prism(p, fillet([(.030 * s, -.045), (.050 * s, -.104), (.066 * s, -.104), (.056 * s, -.036)], .005, 3), w(0, 0, -.006), B[:, 0], B[:, 1], .010, ALU, .002)
    prism(p, fillet([(-.066, -.046), (.066, -.046), (.074, .010), (.050, .042), (-.050, .042), (-.074, .010)], .014, 5), w(0, 0, -.018), B[:, 0], B[:, 1], .034, LEA, .005)
    if fine:
        q = Part(); badge(q, .034); p.ext(q.moved(B, w(0, .002, .0162)))
        for s in (1, -1):
            for i, (y, lk) in enumerate(((.006, STEEL), (-.013, STEEL), (-.031, RED if s < 0 else YEL))):
                cyl(p, w(.094 * s, y + .002, .004), w(.094 * s, y + .002, .012), .0065, lk, 14, bevel=.0012)
            torus(p, w(.125 * s, -.018, .006), ax, .0115, .0025, ALU, 20, 7); cyl(p, w(.125 * s, -.018, .003), w(.125 * s, -.018, .010), .010, BLK, 16, bevel=.002)
            # shift paddles
            prism(p, fillet([(.070 * s, -.010), (.150 * s, .000), (.146 * s, .058), (.080 * s, .045)], .010, 4), w(0, 0, -.036), B[:, 0], B[:, 1], .004, CARB, .001)
        text(p, "TIME DRIVE", .0062, w(0, -.030, .0165), B[:, 0], B[:, 1], WHT, .0002)
    cyl(p, w(0, 0, -.19), w(0, 0, -.015), .024, ALU, 20, bevel=.003); cyl(p, w(0, 0, -.10), w(0, 0, -.045), .034, BLK, 20, bevel=.004)
    return p, ax


def button(p, c, B, w, h, lk, d=.0035):
    box(p, np.asarray(c) + B[:, 2] * d / 2, (w / 2, h / 2, d / 2), lk, B, .0009)


def toggle(p, c, B, up=1, lk=CHR):
    c = np.asarray(c); lathe(p, [(.0052, 0), (.0052, .002), (.0035, .0035), (0, .0035)], c, B[:, 2], STEEL, 8)
    tip = c + B @ np.array([0, .006 * up, .013]); tube(p, [c + B[:, 2] * .002, tip], [.0012, .0021], lk, 7)


def gauge(p, c, B, r, frac, name, lk=CHR, face=WHT, red=.8):
    """A round dial with ticks, numbers, needle and a glass ring."""
    c = np.asarray(c, float); n = B[:, 2]
    lathe(p, [(r * 1.16, -.004), (r * 1.18, .003), (r * 1.10, .006), (r, .003), (r, .001), (0, .001)], c, n, lk, 32, col=[lk[1]] * 4 + [(.02, .02, .022)] * 2)
    ang = lambda t: np.radians(225 - 270 * t)
    for i in range(21):
        a = ang(i / 20); u = B[:, 0] * np.cos(a) + B[:, 1] * np.sin(a); L = .20 if i % 5 == 0 else .10
        box(p, c + n * .0015 + u * r * (.90 - L / 2), (r * L / 2, r * .013, .0002), REDL if i / 20 >= red else face, np.stack([u, np.cross(n, u), n], 1))
    a = ang(frac); u = B[:, 0] * np.cos(a) + B[:, 1] * np.sin(a); v = np.cross(n, u)
    P = np.array([c + n * .0026 - u * r * .15 - v * r * .035, c + n * .0026 + u * r * .74, c + n * .0026 - u * r * .15 + v * r * .035]); p.add(P, [(0, 1, 2)] if np.cross(P[1] - P[0], P[2] - P[0]) @ n > 0 else [(0, 2, 1)], REDL)
    lathe(p, [(r * .09, 0), (r * .09, .003), (0, .0035)], c + n * .0012, n, BLK, 12)
    text(p, name, r * .20, c + n * .0016 - B[:, 1] * r * .42, B[:, 0], B[:, 1], face, .0001)


def dash(skin, fine=True):
    p = Part("dash"); disp = []
    xs = np.linspace(-.700, .700, 57 if fine else 15)
    # the main beam: a dark top that runs forward under the glass, a tan roll, a recessed light line, a knee panel
    rings = []
    for x in xs:
        a = abs(x) / .70; k = 1 - .055 * a ** 2.2; zf = 1.045 - .33 * a ** 2.4; zb = .640 + .015 * a
        zf = max(zf, zb + .055); hy = min(.664, float(skin.top_y([x], [zf])[0]) - .032)
        rings.append([(x, hy - .02, zf), (x, hy, zf - .012), (x, .672 * k, (zf + zb) / 2 + .01), (x, .668 * k, zb + .030), (x, .660 * k, zb + .008), (x, .640 * k, zb - .004), (x, .612 * k, zb - .002),
                      (x, .604 * k, zb + .008), (x, .592 * k, zb + .008), (x, .586 * k, zb - .004), (x, .545 * k, zb + .004), (x, .50 * k, zb + .040), (x, .40, zb + .130), (x, .30, zb + .20)])
    R = np.array(rings); cols = np.array([LEA[1]] * 4 + [TAN[1]] * 3 + [BLK[1]] * 2 + [LEA[1]] * 5)
    P = R.reshape(-1, 3); T = ring_tris(len(xs), 14, False); f = face_normals(P, T)
    if f[:, 1].sum() < 0:
        T = T[:, ::-1]
    p.add(P, T, LEA, 40, np.tile(cols, (len(xs), 1)))
    # apron from the dash's front edge up to the underside of the bonnet, so no daylight shows under the screen
    A = []
    for x, r0 in zip(xs, R):
        zf = r0[1, 2] + .012; t = lambda z: float(skin.top_y([x], [z])[0]); A.append([r0[1], (x, min(r0[1, 1], t(zf + .055) - .037), zf + .055), (x, t(zf + .085) - .0135, zf + .085)])
    A = np.array(A).reshape(-1, 3); T = ring_tris(len(xs), 3, False); T = T if face_normals(A, T)[:, 1].sum() > 0 else T[:, ::-1]; p.add(A, T, LEA, 60)
    q = R[:, 7] * .5 + R[:, 8] * .5; led_strip(p, q[::2] + (0, 0, -.001), .006, (0, 0, -1), WARM, 60 if fine else 4)
    if fine:
        stitches(p, R[:, 3] + (0, .0008, 0), STITCH); stitches(p, R[:, 9] + (0, 0, -.0008), STITCH)
        # demister ribs under the screen, as on the reference
        for i in range(-42, 43):
            x = i * .0145; a = abs(x) / .70; zf = 1.045 - .33 * a ** 2.4 - .016; h = min(.664, float(skin.top_y([x], [zf])[0]) - .032)
            if abs(x) > .06:
                box(p, (x, h + .004, zf - .030), (.0016, .003, .030), BLK, rot((1, 0, 0), 2), .0005)
    # instrument pod for the driver: a wide screen with two dials
    n = unit([0, .22, -.975]); r = np.array([-1., 0, 0]); B = np.stack([r, np.cross(n, r), n], 1)
    pod = np.array([SX, .650, .640]); w = lambda x, y, z=0.: pod + B @ np.array([x, y, z])
    prism(p, fillet([(-.170, -.052), (.170, -.052), (.182, .020), (.150, .046), (-.150, .046), (-.182, .020)], .014, 5), w(0, 0, -.060), B[:, 0], B[:, 1], .060, LEA, .005)
    prism(p, fillet([(-.158, -.044), (.158, -.044), (.168, .017), (.142, .037), (-.142, .037), (-.168, .017)], .010, 5), w(0, 0, -.001), B[:, 0], B[:, 1], .0022, SCREEN, .0008)
    if fine:
        gauge(p, w(-.105, -.004, .001), B, .034, .62, "MPH", ALU, WHT, .88); gauge(p, w(.105, -.004, .001), B, .034, .35, "GIGAWATTS", ALU, WHT, .85)
        for i in range(24):  # shift lights along the hood of the pod
            box(p, w(-.058 + i * .0050, .030, .0012), (.0019, .0018, .0006), (GREEN if i < 12 else AMB if i < 18 else REDL), B)
        for i, t in enumerate(("FUEL", "COIL", "TEMP")):
            for k in range(14):
                box(p, w(-.044 + k * .0068, .014 - i * .017, .0012), (.0026, .0042, .0005), (TIME if k < (11, 9, 6)[i] else look(PLAIN, (.05, .08, .10))), B)
            text(p, t, .0060, w(-.052, .014 - i * .017, .0014), B[:, 0], B[:, 1], WHT, .0001, "RIGHT")
    # centre: the three date rows, blank screens for the game's digits
    n = unit([.12, .42, -.90]); r = unit(np.cross([0, 1., 0], n)); B = np.stack([r, np.cross(n, r), n], 1)
    if B[1, 1] < 0: B[:, 0] *= -1; B[:, 1] *= -1
    o = np.array([.0, .625, .598]); w = lambda x, y, z=0.: o + B @ np.array([x, y, z])
    prism(p, fillet([(-.118, -.088), (.118, -.088), (.126, .080), (.112, .092), (-.112, .092), (-.126, .080)], .008, 4), w(0, 0, -.075), B[:, 0], B[:, 1], .075, STEEL if False else look(METAL, (.23, .235, .25), .38), .003)
    for i, (nm, lb, lk) in enumerate((("destination", "DESTINATION TIME", REDL), ("present", "PRESENT TIME", GREEN), ("departed", "LAST TIME DEPARTED", AMB))):
        y = .058 - i * .058
        box(p, w(0, y, .001), (.106, .0245, .003), look(METAL, (.40, .41, .43), .32), B, .0015)
        box(p, w(0, y + .004, .0044), (.099, .0135, .0008), SCREEN, B, .0004)
        disp.append(dict(name=nm, centre=w(0, y + .004, .0056).round(4).tolist(), right=B[:, 0].round(5).tolist(), up=B[:, 1].round(5).tolist(), width=.192, height=.024))
        if fine:
            text(p, lb, .0066, w(0, y - .0165, .0042), B[:, 0], B[:, 1], WHT, .0002)
            for x, t in ((-.078, "MONTH"), (-.045, "DAY"), (-.008, "YEAR"), (.042, "HOUR"), (.080, "MIN")):
                box(p, w(x, y + .0210, .0041), (.0125, .0027, .0004), RED, B, .0003); text(p, t, .0040, w(x, y + .0210, .0046), B[:, 0], B[:, 1], WHT, .0001)
            box(p, w(.094, y - .0165, .0046), (.004, .0022, .001), lk, B, .0005)
            for sx in (1, -1):
                for sy in (1, -1):
                    bolt(p, w(.1025 * sx, y + .0205 * sy, .004), B[:, 2], .0021, TI, .001)
    if fine:
        # keypad and the row of guarded switches below
        o2 = np.array([0., .482, .566]); n = unit([.12, .62, -.78]); r = unit(np.cross([0, 1., 0], n)); K = np.stack([r, np.cross(n, r), n], 1)
        if K[1, 1] < 0: K[:, 0] *= -1; K[:, 1] *= -1
        v = lambda x, y, z=0.: o2 + K @ np.array([x, y, z])
        prism(p, fillet([(-.112, -.046), (.112, -.046), (.112, .046), (-.112, .046)], .006, 3), v(0, 0, -.06), K[:, 0], K[:, 1], .06, look(METAL, (.17, .175, .185), .42), .002)
        for i, t in enumerate("123456789*0#"):
            c = v(-.088 + (i % 3) * .0185, .030 - (i // 3) * .0195); button(p, c, K, .015, .015, CREAM); text(p, t, .010, c + K[:, 2] * .0036, K[:, 0], K[:, 1], BLK, .0001)
        for i, (t, lk) in enumerate((("SET", GREEN), ("CLR", REDL), ("JUMP", TIME))):
            c = v(-.026, .026 - i * .026); button(p, c, K, .026, .017, lk, .005); text(p, t, .0082, c + K[:, 2] * .0052, K[:, 0], K[:, 1], BLK, .0001)
        for i in range(5):
            c = v(.014 + i * .021, .020); toggle(p, c, K, 1 if i % 2 else -1); text(p, ("COIL", "PUMP", "FEED", "VENT", "AUX")[i], .0046, c + K[:, 1] * .017, K[:, 0], K[:, 1], WHT, .0001)
            box(p, c - K[:, 1] * .016, (.003, .003, .0012), (GREEN, AMB, GREEN, REDL, TIME)[i], K, .0005)
        # fuel changeover: a big lever between the two fuels
        c = v(.056, -.020); box(p, c, (.046, .013, .002), BLK, K, .001); text(p, "TRASH", .0062, c - K[:, 0] * .028 + K[:, 2] * .0022, K[:, 0], K[:, 1], look(PLAIN, (.45, .70, .25)), .0001)
        text(p, "CORE", .0062, c + K[:, 0] * .029 + K[:, 2] * .0022, K[:, 0], K[:, 1], look(PLAIN, (.25, .75, .90)), .0001); tube(p, [c, c + K @ np.array([-.006, 0, .024])], .0028, CHR, 8); ball(p, c + K @ np.array([-.0065, 0, .027]), .0062, RED, 12, 8)
        # fresh-air vents at the ends and either side of the middle
        for x in (.20, .585):
            for s in (1, -1):
                for k in range(5):
                    box(p, (x * s, .566 - k * .0085, .641 + k * .003), (.040, .0012, .006), ALU if k in (0, 4) else BLK, rot((1, 0, 0), 25), .0005)
    return p, disp


def console(fine=True):
    p = Part("console"); n = 6
    # a waisted bridge from the dash to the bulkhead
    zs = np.linspace(.62, -.39, 14 if fine else 5); rings = []
    for z in zs:
        h = np.interp(z, [-.39, -.2, .1, .4, .62], [.415, .372, .348, .385, .455]); w = np.interp(z, [-.39, 0, .4, .62], [.105, .098, .092, .100])
        sec = fillet([(-w - .012, .10), (w + .012, .10), (w, h - .012), (w * .86, h), (-w * .86, h), (-w, h - .012)], [0, 0, .01, .01, .01, .01], 3); rings.append(np.c_[sec, np.full(len(sec), z)])
    loft(p, np.array(rings), LEA, cap0=True, cap1=True, crease=40)
    top = lambda z: float(np.interp(z, [-.39, -.2, .1, .4, .62], [.415, .372, .348, .385, .455]))
    B0 = np.stack([np.array([-1., 0, 0]), np.array([0, 0, 1.]), np.array([0, 1., 0])], 1)
    prism(p, fillet([(-.074, -.30), (.074, -.30), (.074, .40), (-.074, .40)], .012, 3), (0, .3495, .07), (-1, 0, 0), (0, .02, 1), .006, CARB, .0015) if False else None
    if not fine:
        return p
    # gear selector: three machined keys; jump lever with its glowing collar; rotary drive-mode wheel
    for i, t in enumerate("RND"):
        z = .285 - i * .034; c = np.array([.030, top(z) + .002, z]); button(p, c, B0, .032, .028, ALU, .008); text(p, t, .013, c + (0, .0082, 0), (-1, 0, 0), (0, 0, 1), BLK, .0002)
    c = np.array([-.035, top(.25), .25]); box(p, c, (.026, .004, .052), BLK, None, .002)
    tube(p, [c, c + (0, .060, -.012), c + (0, .098, -.030)], [.0065, .0055, .0055], CHR, 12); cyl(p, c + (-.036, .100, -.031), c + (.036, .100, -.031), .0125, LEA, 16, bevel=.004); torus(p, c + (0, .050, -.010), (0, 1, -.25), .0095, .0032, TIME, 20, 8)
    text(p, "JUMP", .009, c + (0, .0045, .040), (-1, 0, 0), (0, 0, 1), WHT, .0002)
    c = np.array([0, top(.13), .13]); lathe(p, [(.030, 0), (.030, .006), (.026, .014), (.024, .015), (.012, .015), (.011, .012), (0, .012)], c, (0, 1, 0), ALU, 40); torus(p, c + (0, .002, 0), (0, 1, 0), .0325, .0014, TIME, 36, 6)
    for i in range(28):
        a = 2 * np.pi * i / 28; box(p, c + (.0285 * np.cos(a), .007, .0285 * np.sin(a)), (.0016, .0045, .0008), STEEL, rot((0, 1, 0), -np.degrees(a)))
    # two analogue fuel dials: rubbish by weight, core by charge
    for x, t, f, lk in ((.040, "TRASH KG", .7, BRASS), (-.040, "CORE %", .85, ALU)):
        gauge(p, (x, top(.055) + .001, .055), B0, .026, f, t, lk, WHT, 1.1)
    for i in range(6):  # guarded switches
        z = -.005 - (i // 3) * .040; x = .040 - (i % 3) * .040; c = np.array([x, top(z) + .001, z]); toggle(p, c, B0, 1 if i in (0, 3, 4) else -1)
        prism(p, fillet([(-.008, 0), (.008, 0), (.008, .016), (-.008, .016)], .002, 2), c + (0, .001, .009), (-1, 0, 0), (0, .8, .6), .0015, RED, .0004)
    # drinks can in its holder (somebody has to feed the reactor)
    c = np.array([.036, top(-.13) - .035, -.13]); can(p, c, (0, 1, 0), look(METAL, (.62, .12, .10), .3)); torus(p, c + (0, .036, 0), (0, 1, 0), .037, .003, ALU, 28, 7)
    c = np.array([-.038, top(-.13), -.13]); box(p, c + (0, .003, 0), (.026, .003, .05), BLK, None, .002)
    # wiring loom along the side to the device behind
    for k, col in enumerate(((.75, .12, .08), (.85, .62, .08), (.10, .38, .70), (.12, .12, .13))):
        q = along([(.104, .30 + .014 * k, .50), (.112, .285 + .013 * k, .20), (.112, .295 + .013 * k, -.10), (.100, .36 + .012 * k, -.33), (.06, .47 + .01 * k, -.385)], 7)
        tube(p, q, .0048, look(PLAIN, col), 7); tube(p, q * (-1, 1, 1), .0048, look(PLAIN, col), 7)
    for z in (.4, .2, 0, -.2):
        for s in (1, -1):
            box(p, (.111 * s, .325, z), (.007, .034, .005), BLK, None, .001)
    return p


def can(p, c, ax, lk, r=.0325, h=.116, dent=0):
    c = np.asarray(c, float)
    lathe(p, [(r * .72, .002), (r * .80, 0), (r, .010), (r, h * .90), (r * .84, h * .985), (r * .84, h), (r * .78, h), (r * .76, h - .003), (0, h - .003)], c, ax, lk, 24,
          col=[ALU[1]] * 2 + [lk[1]] * 2 + [ALU[1]] * 5)


def device(fine=True):
    """The time device on the rear bulkhead: nested rings round an hourglass core, in a case with coils and feeds."""
    p = Part("device"); o = np.array([0, .655, -.330]); m = 40 if fine else 14
    case = fillet([(-.128, -.150), (.128, -.150), (.150, -.10), (.150, .10), (.110, .150), (-.110, .150), (-.150, .10), (-.150, -.10)], .012, 3)
    prism(p, case, o + (0, 0, -.045), (-1, 0, 0), (0, 1, 0), -.026, look(METAL, (.20, .205, .22), .40), .003) if False else prism(p, case, o + (0, 0, -.072), (1, 0, 0), (0, 1, 0), .030, look(METAL, (.20, .205, .22), .40), .004)
    rimo, rimi = case * .985, case * .86
    loft(p, np.stack([np.c_[rimo, np.full(len(case), -.045)] + o, np.c_[rimo, np.full(len(case), .010)] + o, np.c_[rimi, np.full(len(case), .010)] + o, np.c_[rimi, np.full(len(case), -.045)] + o], 0), DK, crease=30)
    for R, r, ax, lk in ((.098, .0065, (0, 0, 1), BRASS), (.082, .0050, (.5, .3, .8), COPPER), (.066, .0045, (-.6, .5, .62), ALU), (.100, .0022, (0, 0, 1), TIME)):
        torus(p, o + ((0, 0, .008) if lk is TIME else (0, 0, 0)), ax, R, r, lk, m, 9)
    # hourglass core: two cones of light, a hot bead at the neck
    lathe(p, [(0, -.048), (.026, -.046), (.024, -.036), (.0045, 0), (.024, .036), (.026, .046), (0, .048)], o, (0, 1, 0), TIME, 20 if fine else 8, 50); ball(p, o, .010, TIMEHOT, 14, 10)
    for s in (1, -1):
        cyl(p, o + (0, .048 * s, 0), o + (0, .060 * s, 0), .031, BRASS, 20, bevel=.003)
    if not fine:
        return p
    for k in range(3):
        a = 2 * np.pi * k / 3; cyl(p, o + (.027 * np.cos(a), -.05, .027 * np.sin(a)), o + (.027 * np.cos(a), .05, .027 * np.sin(a)), .0018, BRASS, 7)
    for k in range(8):  # field coils round the case
        a = np.radians(45 * k + 22.5); u = np.array([np.cos(a), np.sin(a), 0]); c = o + u * .117 + (0, 0, -.022)
        cyl(p, c - u * .010, c + u * .012, .0095, look(PLAIN, (.13, .13, .14)), 12, bevel=.001)
        t = np.linspace(0, 1, 60); v = np.cross(u, [0, 0, 1.]); h = c[None] + np.outer(-.008 + .017 * t, u) + .0108 * (np.outer(np.cos(t * 2 * np.pi * 6), v) + np.outer(np.sin(t * 2 * np.pi * 6), [0, 0, 1.]))
        tube(p, h, .0013, COPPER, 5)
        tube(p, along([c - u * .012, o + u * .095 + (0, 0, .012), o + u * .072 + (0, 0, .004)], 5), .0016, TIME, 5)
    for x, y in ((-.122, -.128), (.122, -.128), (-.112, .128), (.112, .128)):
        bolt(p, o + (x, y, .010), (0, 0, 1), .0055, TI)
    text(p, "TEMPORAL FIELD", .0095, o + (0, -.139, .0104), (1, 0, 0), (0, 1, 0), WHT, .0002) if False else text(p, "TEMPORAL FIELD", .0095, o + (0, -.139, .0104), (-1, 0, 0) if False else (1, 0, 0), (0, 1, 0), WHT, .0002)
    text(p, "DO NOT OPEN DURING JUMP", .0062, o + (0, .139, .0104), (1, 0, 0), (0, 1, 0), YEL, .0002)
    for s in (1, -1):  # thick feeds out to the bay
        q = along([o + (.135 * s, -.06, -.05), o + (.19 * s, -.10, -.03), o + (.215 * s, -.20, -.045), o + (.18 * s, -.30, -.075)], 8); tube(p, q, .012, BLK, 10)
        for i in range(2, len(q) - 1, 3):
            torus(p, q[i], q[i + 1] - q[i], .0125, .0022, BRASS, 14, 6)
    return p


def tub(skin, fine=True):
    """Carbon tub: floor, walls, bulkheads, sills, the roof spine and its switch panel."""
    p = Part("tub"); q = lambda P, lk, cr=30: (p.add(P, [(0, 1, 2), (0, 2, 3)], lk, cr), p.add(P, [(0, 2, 1), (0, 3, 2)], lk, cr))
    zf, zr_ = 1.00, -.405; xw = .715
    box(p, (0, .100, .30), (xw, .006, .71), CARPET)
    for s in (1, -1):
        zz = np.linspace(zr_, .985, 24 if fine else 6); y1 = np.array([float(low_y_(z)) for z in zz]) + .018
        xo = skin.wall_x(y1, np.clip(zz, -.8, 1.1)) - .030
        a = np.stack([np.stack([np.full(len(zz), xw) - .01, np.full(len(zz), .10), zz], -1), np.stack([np.full(len(zz), xw), np.full(len(zz), .30), zz], -1), np.stack([np.full(len(zz), xw + .004), y1 - .03, zz], -1),
                      np.stack([np.full(len(zz), xw + .020), y1 - .002, zz], -1), np.stack([xo, y1, zz], -1), np.stack([xo + .008, y1 - .02, zz], -1)], 1)
        a = a * (s, 1, 1); g = Surf.grid(a); g = g if (g.N[:, 1].mean() > 0) else Surf.grid(a, True); g.put(p, CARB)
        if fine:
            e = np.stack([s * (np.full(len(zz), xw + .045)), y1 + .0015, zz], -1); m = (zz > -.15) & (zz < .55); led_strip(p, e[m][::3], .0035, (0, 1, 0), TIME, 40, BLK)
            text(p, "KEEP TO YOUR OWN CENTURY", .013, (s * .80, .6185, .20), (0, 0, -s), (-s, 0, 0) if False else (s, 0, 0), WHT, .0004) if False else None
    q([(-xw, .10, zf), (xw, .10, zf), (xw, .64, zf), (-xw, .64, zf)], CARB); 
    # rear bulkhead, shaped under the roof
    xs = np.linspace(-.70, .70, 41 if fine else 9); yt = skin.top_y(xs, np.full(len(xs), zr_)) - .020
    P = np.vstack([np.c_[xs, np.full(len(xs), .10), np.full(len(xs), zr_)], np.c_[xs, yt, np.full(len(xs), zr_)]]); T = ring_tris(2, len(xs), False)
    p.add(P, T, LEA); p.add(P - (0, 0, .012), T[:, ::-1], CARB)
    # headliner behind the doors' cut and the spine beam
    zz = np.linspace(-.41, 1.13, 36 if fine else 10); R = []
    for z in zz:
        t = float(skin.top_y([0.], [z])[0]); d = np.interp(z, [-.41, .3, .9, 1.13], [.046, .040, .030, .016]); w = SP - .001
        R.append([(-w, t - .010, z), (-w * .9, t - d, z), (w * .9, t - d, z), (w, t - .010, z), (0, t - .009, z)])
    loft(p, np.array(R), LEA, cap0=True, cap1=True, crease=30)
    if fine:
        # overhead panel on the spine: toggles, breakers, a red cover
        zc = .10; B = None
        for i in range(7):
            z = .24 - i * .045; t = float(skin.top_y([0.], [z])[0]) - .040; t2 = float(skin.top_y([0.], [z + .01])[0]) - .040
            f = unit([0, (t2 - t) / .01, 1]); r = np.array([1., 0, 0]); n = np.cross(f, r); n = n if n[1] < 0 else -n; B = np.stack([np.cross(f, n), f, n], 1)
            box(p, (0, t, z), (.050, .021, .0015), look(METAL, (.17, .175, .185), .4), B, .0008)
            for x in (-.034, 0, .034):
                c = np.array([x, t, z]) + n * .0015
                if (i + int(x * 100)) % 3 == 0: button(p, c, B, .018, .018, (RED, YEL, STEEL)[i % 3], .003); box(p, c + B[:, 1] * .014, (.003, .002, .001), (GREEN, AMB, TIME)[i % 3], B)
                else: toggle(p, c, B, 1 if (i + int(x * 50)) % 2 else -1)
        # pedals: machined, drilled
        for x, w, h in ((.30, .032, .055), (.415, .045, .042), (.55, .035, .06)):
            K = basis((0, .45, -.9)); c = np.array([x, .235, .885]); box(p, c, (w, h, .004), ALU, K, .002)
            for a in (-.5, 0, .5):
                for b in (-.55, 0, .55):
                    lathe(p, [(.0055, 0), (.0055, .0006), (0, .0006)], c + K @ np.array([a * w, b * h, .004]), K[:, 2], BLK, 10)
            tube(p, [c - K[:, 2] * .005, (x, .33, .96), (x, .40, .985)], .008, STEEL, 8)
        box(p, (-SX, .19, .87), (.17, .10, .005), ALU, basis((0, .5, -.87)), .003)
        for s in (1, -1):  # mats with a bound edge
            box(p, (SX * s, .109, .66), (.17, .004, .20), look(PLAIN, (.075, .075, .083)), None, .002); tube(p, np.array([(SX * s + a * .17, .113, .66 + b * .20) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]), .003, TAN2, 6, closed=True)
        # fire bottle by the passenger's feet, first-aid kit behind
        cyl(p, (-.60, .15, .55), (-.60, .15, .80), .038, RED, 24, bevel=.012); cyl(p, (-.60, .15, .80), (-.60, .15, .825), .014, BRASS, 12)
        for z in (.60, .74):
            torus(p, (-.60, .15, z), (0, 0, 1), .0395, .003, STEEL, 24, 6)
    return p


def low_y_(z):
    return np.interp(z, LOW[::-1, 0], LOW[::-1, 1]) if not .80 < z < .96 else .645


def cabin(skin, fine=True):
    p = Part("cabin"); s = seat(fine); p.ext(s, s.mirrored()); d, disp = dash(skin, fine); p.ext(d, console(fine), device(fine), tub(skin, fine))
    return p, disp
