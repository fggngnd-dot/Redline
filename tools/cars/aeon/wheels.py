"""Wheels, tyres, brakes. Axle along X, outer face toward +X, centred on 0.
22 inch front and 23 inch rear rims (559 and 584 mm), as on the reference; 275/325 wide tyres."""
from kit import *
from shell import FR, RR
from lower import DK, DK2, BLK, TI, ALU, STEEL, GOLD, CHR, WHT, YEL, RED, TIME

XF, XR = .8825, .8725           # wheel centres from the middle (half tracks: lower.HUBX)
TWF, TWR = .265, .315
RUB = look(PLAIN, (.055, .055, .058)); RUB2 = look(PLAIN, (.040, .040, .042)); LETTER = look(PLAIN, (.62, .62, .60))
SATIN = look(METAL, (.66, .66, .67), .30); DARK = look(METAL, (.13, .135, .145), .38); IRON = look(METAL, (.38, .38, .39), .42)


def tyre(p, R, rim, w, fine=True, name="AEON 100"):
    h = w / 2; X = (1, 0, 0); n = 240 if fine else 48
    tread = []
    # across the tread: ribs and three grooves
    gr = [-.50, 0, .50]; pts = [(-.86, 0)]
    for g in gr:
        pts += [(g - .070, 0), (g - .055, -.0065), (g + .055, -.0065), (g + .070, 0)]
    pts += [(.86, 0)]
    for u, d in pts:
        x = u * h; tread.append((R + d - .0035 * (u / .86) ** 2, x))
    side = [(R - .0095, .955 * h), (R - .020, 1.0 * h), (R - .034, 1.018 * h), (rim + .030, 1.015 * h), (rim + .016, .985 * h), (rim + .010, .93 * h), (rim + .002, .915 * h), (rim - .006, .88 * h)]
    prof = [(a, -b) for a, b in side[::-1]] + tread + side
    pr = np.array(prof); m = len(pr)
    a = 2 * np.pi * np.arange(n) / n
    r = np.repeat(pr[:, :1], n, 1); x = np.repeat(pr[:, 1:], n, 1)
    if fine:
        for i in range(m):
            u = x[i, 0] / h
            k = np.arange(n) + int(round(abs(u) * 5)) * (1 if u > 0 else -1)
            if .56 < abs(u) <= .97 and r[i, 0] > R - .012:
                r[i] -= .0055 * (k % 8 == 0)          # shoulder slots
            elif .06 < abs(u) < .44 and r[i, 0] > R - .003:
                r[i] -= .0035 * (k % 12 == 0)         # sipes in the middle ribs
    P = np.stack([x, r * np.cos(a), r * np.sin(a)], -1).reshape(-1, 3)
    T = ring_tris(m, n); fn = face_normals(P, T); c = P[T].mean(1); rad = c * (0, 1, 1)
    if np.einsum("ij,ij->i", fn, rad).sum() < 0:
        T = T[:, ::-1]
    p.add(P, T, RUB, 28)
    if not fine:
        return
    for rr, d in ((R - .045, .0008), (rim + .020, .0012)):
        torus(p, (1.017 * h, 0, 0), X, rr, .0011, RUB, 96, 5)
    # sidewall lettering, bent round the tyre
    mid = (R - .040 + rim + .024) / 2
    for word, a0, sz in ((name, 90, .020), (name, 270, .020), ("100 MPH RATED", 0, .011), ("%d/%s R%s" % (w * 1000, "30" if w > .3 else "35", "23" if w > .3 else "22"), 180, .011)):
        q = Part(); text(q, word, sz, (0, 0, 0), (1, 0, 0), (0, 1, 0), LETTER if sz > .015 else look(PLAIN, (.20, .20, .20)), 0)
        for PP, N, C, M, U, TT in q.ch:
            t = np.radians(a0) - PP[:, 0] / mid; rr = mid + PP[:, 1]
            bul = 1.0165 * h + .0015
            # seen from +X with +Y up, +Z runs to the left
            Q = np.stack([np.full(len(PP), bul), rr * np.sin(t), -rr * np.cos(t)], -1)
            p.raw(Q, np.tile(X, (len(Q), 1)), TT, (M[0], C[0], 0, 0))


def wheel(front=True, fine=True):
    p = Part("wheel_front" if front else "wheel_rear")
    R, rim, w = (FR, .2895, TWF) if front else (RR, .3035, TWR)
    h = w / 2; X = (1, 0, 0); n = 96 if fine else 28
    tyre(p, R, rim, w, fine)
    # barrel and lip
    f = .90 * h
    lathe(p, [(rim + .006, f), (rim + .008, f + .006), (rim + .001, f + .0115), (rim - .012, f + .0105), (rim - .0165, f + .004), (rim - .019, f - .012), (rim - .024, f - .030)], (0, 0, 0), X, SATIN, n)
    lathe(p, [(rim - .024, f - .030), (rim - .032, .0), (rim - .030, -h * .8), (rim - .006, -h * .9)], (0, 0, 0), X, DARK, n)
    lathe(p, [(rim - .004, -h * .9), (rim - .020, -h * .8), (rim - .020, .3 * h), (rim, f)], (0, 0, 0), X, DARK, n)
    # six twin spokes: a satin blade each side of a dark channel, dished in to the hub
    ro = rim - .013; m = 20 if fine else 4
    dish = lambda r: f - .008 - .052 * (1 - np.clip((r - .06) / (ro - .06), 0, 1)) ** 1.7
    for k in range(6):
        A = rot(X, 60 * k + 30)
        for s in (1, -1):
            ra, rb = [], []
            for t in np.linspace(0, 1, m):
                r = .048 + (ro - .048) * t
                c = s * (.0165 + .050 * t ** 1.5 + .016 * sstep(.75, 1, t)); hw = .0115 - .0035 * np.sin(np.pi * t) + .012 * sstep(.78, 1, t)
                x = dish(r); lean = s * .0045
                ra.append([(x - lean * .8, r, c - hw), (x + .0022, r, c - hw * .55), (x + .0022, r, c + hw * .55), (x + lean * .8, r, c + hw),
                           (x - .030 + .008 * t, r, c + hw * .75), (x - .030 + .008 * t, r, c - hw * .75)])
            q = Part(); loft(q, np.array(ra), SATIN, cap0=True, cap1=True, crease=28)
            # sides of the blades dark, faces bright
            P_, N_, C_, M_, U_, T_ = q.arrays()
            if np.einsum("ij,ij->i", N_, P_ - P_.mean(0)).sum() < 0:
                T_ = T_[:, ::-1]; N_ = -N_
            dkm = N_[:, 0] < .45; C_[dkm] = DARK[1]; U_[dkm, 0] = .4
            p.raw(P_ @ A.T, N_ @ A.T, T_, SATIN, C_, U_)
        # the dark blade in the channel, and a glowing hairline down it
        rr = np.linspace(.055, ro - .015, m); x = np.array([dish(r) for r in rr]) - .013
        cw = .010 + .036 * np.linspace(0, 1, m) ** 1.5
        g = np.stack([np.stack([x - .006, rr, -cw], -1), np.stack([x + .002, rr, -cw * .3], -1), np.stack([x + .002, rr, cw * .3], -1), np.stack([x - .006, rr, cw], -1), np.stack([x - .02, rr, 0 * cw], -1)], 1)
        q = Part(); loft(q, g, DARK, cap0=True, cap1=True, crease=30); P_, N_, C_, M_, U_, T_ = q.arrays()
        if np.einsum("ij,ij->i", N_, P_ - P_.mean(0)).sum() < 0:
            T_ = T_[:, ::-1]; N_ = -N_
        p.raw(P_ @ A.T, N_ @ A.T, T_, DARK, C_, U_)
        if fine:
            tube(p, np.stack([x[2:] + .0026, rr[2:], 0 * x[2:]], -1)[2:] @ A.T, .0011, TIME, 5)
            for s in (1, -1):
                r = ro - .012
                bolt(p, A @ np.array([dish(r) + .0022, r, s * .078]), X, .0042, TI)
    # hub: centre lock nut with its red pin and the badge
    c0 = dish(.05)
    lathe(p, [(.064, c0 - .035), (.066, c0 - .006), (.058, c0 + .003), (.044, c0 + .004), (.043, c0 - .004)], (0, 0, 0), X, DARK, 36 if fine else 12)
    lathe(p, [(.041, c0 - .010), (.041, c0 + .012), (.0385, c0 + .015), (.030, c0 + .016), (.029, c0 + .012), (0, c0 + .012)], (0, 0, 0), X, RED if front else look(METAL, (.12, .28, .62), .3), 6 if False else 12, 20)
    if fine:
        q = Part(); badge(q, .030)
        B = np.stack([np.array([0, 0, -1.]), np.array([0, 1., 0]), np.array([1., 0, 0])], 1)
        p.ext(q.moved(B, (c0 + .0125, 0, 0)))
        for k in range(12):
            a = 2 * np.pi * k / 12
            cyl(p, (c0 + .004, .052 * np.cos(a), .052 * np.sin(a)), (c0 + .007, .052 * np.cos(a), .052 * np.sin(a)), .0032, TI, 6)
        cyl(p, (f - .02, -(rim - .035), .03), (f + .012, -(rim - .043), .03), .0035, BLK, 8)  # valve
    # disc: two carbon-ceramic faces, vanes between, drilled look, bell
    rd = .205 if front else .200; x0 = -.028
    for a, b in ((x0 + .008, x0 + .016), (x0 - .016, x0 - .008)):
        lathe(p, [(.110, a), (.110, b), (rd - .0015, b), (rd, b - .0015), (rd, a + .0015), (rd - .0015, a), (.110, a)], (0, 0, 0), X, IRON, 72 if fine else 20)
    if fine:
        for k in range(48):
            a = 2 * np.pi * k / 48; u = np.array([0, np.cos(a), np.sin(a)])
            box(p, u * (.158) + (x0, 0, 0), (.0082, .044, .0014), DARK, np.stack([np.array([1., 0, 0]), rot(X, 25) @ u, np.cross([1., 0, 0], rot(X, 25) @ u)], 1))
        for k in range(60):
            a = 2 * np.pi * k / 60; r = [.128, .146, .164, .182][k % 4]
            c = np.array([x0 + .0161, r * np.cos(a), r * np.sin(a)])
            lathe(p, [(.0030, 0), (.0030, .0002), (0, .0002)], c, X, BLK, 7)
    lathe(p, [(.112, x0 + .004), (.108, x0 + .020), (.075, x0 + .036), (.055, x0 + .050), (.0, x0 + .050)], (0, 0, 0), X, DARK, 40 if fine else 12)
    if fine:
        for k in range(10):
            a = 2 * np.pi * k / 10
            bolt(p, (x0 + .018, .1085 * np.cos(a), .1085 * np.sin(a)), X, .0045, GOLD, socket=False)
    return p


def badge(p, s, lk=None, up=.0014):
    """The car's own mark, in the xy plane facing +z: an hourglass struck by a bolt."""
    lk = lk or CHR
    k = s / 2
    for sg in (1, -1):
        prism(p, [(-.86 * k, sg * k), (.86 * k, sg * k), (.70 * k, sg * .80 * k), (-.70 * k, sg * .80 * k)], (0, 0, 0), (1, 0, 0), (0, 1, 0), up, lk, up * .25)
        prism(p, [(-.66 * k, sg * .70 * k), (-.16 * k, sg * .70 * k), (-.02 * k, sg * .06 * k), (-.16 * k, sg * .06 * k)], (0, 0, 0), (1, 0, 0), (0, 1, 0), up, lk, up * .25)
        prism(p, [(.66 * k, sg * .70 * k), (.20 * k, sg * .70 * k), (.06 * k, sg * .06 * k), (.16 * k, sg * .06 * k)], (0, 0, 0), (1, 0, 0), (0, 1, 0), up, lk, up * .25)


def caliper(front=True, fine=True):
    """Six-pot (front) / four-pot (rear) caliper behind the axle line, gold as on the reference."""
    p = Part("caliper"); rd = .205 if front else .200; x0 = -.028
    a0, half = (np.radians(152), np.radians(33)) if front else (np.radians(28), np.radians(27))
    # angle measured from +Z (forward) up: the front's sits at the back of the disc, the rear's at the front
    n = 15 if fine else 6; rings = []
    for a in np.linspace(a0 - half, a0 + half, n):
        u = np.array([0, np.sin(a), np.cos(a)]); t = abs(a - a0) / half; ro = rd + .020 - .016 * t ** 3; ri = rd - .080 + .012 * t ** 3
        w = .050 - .008 * t ** 3
        prof = [(x0 + w, ri + .012), (x0 + w, ro - .022), (x0 + w - .018, ro), (x0 - w + .018, ro), (x0 - w, ro - .022), (x0 - w, ri + .012), (x0 - w + .008, ri), (x0 - .020, ri),
                (x0 - .020, rd + .006), (x0 + .020, rd + .006), (x0 + .020, ri), (x0 + w - .008, ri)]
        rings.append([np.array([x, 0, 0]) + u * r for x, r in prof])
    q = Part(); loft(q, np.array(rings), GOLD, cap0=False, cap1=False, crease=30); P, N, C, M, U, T = q.arrays()
    c_ = np.array([x0, 0, 0]) + np.array([0, np.sin(a0), np.cos(a0)]) * (rd - .02)
    if np.einsum("ij,ij->i", N, P - c_).sum() < 0:
        T, N = T[:, ::-1], -N
    p.raw(P, N, T, GOLD, C, U)
    for r_, s in ((rings[0], 1), (rings[-1], -1)):  # flat ends
        R_ = np.array(r_); t = ear(np.c_[R_[:, 0], np.linalg.norm(R_[:, 1:], axis=1)])
        nn = np.cross(R_[t[0, 1]] - R_[t[0, 0]], R_[t[0, 2]] - R_[t[0, 0]]); out = R_.mean(0) - np.array(rings[n // 2]).mean(0)
        p.add(R_, t if nn @ out > 0 else t[:, ::-1], GOLD, 20)
    if fine:
        k = 3 if front else 2
        for a in np.linspace(a0 - half * .62, a0 + half * .62, k):
            u = np.array([0, np.sin(a), np.cos(a)])
            for s in (1, -1):
                lathe(p, [(.0215, -.002), (.0215, .003), (.019, .005), (.008, .005), (.007, .003), (0, .003)], np.array([x0 + s * .050, 0, 0]) + u * (rd - .036), (s, 0, 0), GOLD, 20)
        for a in np.linspace(a0 - half * .85, a0 + half * .85, 4):
            u = np.array([0, np.sin(a), np.cos(a)]); bolt(p, np.array([x0 + .008, 0, 0]) + u * (rd + .0165), u, .006, TI)
        for s in (1, -1):  # pads
            for a in np.linspace(a0 - half * .6, a0 + half * .6, 3):
                u = np.array([0, np.sin(a), np.cos(a)]); v = np.array([0, np.cos(a), -np.sin(a)])
                box(p, np.array([x0 + s * .0185, 0, 0]) + u * (rd - .035), (.0022, .028, .028), DK2, np.stack([np.array([1., 0, 0]), u, np.cross([1., 0, 0], u)], 1), .001)
        u = np.array([0, np.sin(a0), np.cos(a0)]); tan = np.array([0, np.cos(a0), -np.sin(a0)])
        if tan[1] * 0 + tan[2] > 0: tan = -tan
        rgt = unit(np.cross(u, [1., 0, 0]))
        text(p, "TIMELOCK", .0135, np.array([x0 + .0505, 0, 0]) + u * (rd - .008), rgt, np.cross([1., 0, 0], rgt), look(PLAIN, (.05, .05, .055)), .0004)
        a = a0 + half * .9; u = np.array([0, np.sin(a), np.cos(a)]); cyl(p, np.array([x0 - .03, 0, 0]) + u * rd, np.array([x0 - .03, 0, 0]) + u * (rd + .034), .004, TI, 8)
    return p
