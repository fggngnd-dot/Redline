"""Wheels, tyres and brakes for every era. Axle along X, outer face toward +X, centred on 0."""
from looks import *
from kit import *
X = (1, 0, 0)


def tyre(p, R, rim, w, tread="rib", wall=None, letters=None, fine=True):
    """wall: (inner, outer fraction, colour) of a whitewall. letters: raised words."""
    h = w / 2; n = 216 if fine else 40
    gr = {"rib": (-.62, -.31, 0, .31, .62), "block": (-.55, 0, .55), "slick": (), "modern": (-.45, -.12, .22, .55), "mud": (-.4, .4), "bar": (-.5, 0, .5)}[tread]
    pts = [(-.88, 0)]
    for g in gr: pts += [(g - .055, 0), (g - .042, -.0062), (g + .042, -.0062), (g + .055, 0)]
    pts += [(.88, 0)]
    crown = .010 if tread in ("rib", "block", "bar") and w < .19 else .0045
    tr = [(R + d - crown * (u / .88) ** 2, u * h * .86) for u, d in pts]
    H = R - rim; sd = [(R - crown - .006, .84 * h), (R - .10 * H - crown, .93 * h), (R - .28 * H, 1.0 * h), (R - .46 * H, 1.02 * h), (R - .66 * H, .985 * h), (R - .84 * H, .92 * h), (rim + .010, .86 * h), (rim + .001, .83 * h), (rim - .006, .78 * h)]
    k = catmull(np.array(sd), 3 if fine else 1); prof = np.array([(a, -b) for a, b in k[::-1]] + tr + [tuple(q) for q in k]); m = len(prof)
    a = 2 * np.pi * np.arange(n) / n; r = np.repeat(prof[:, :1], n, 1); x = np.repeat(prof[:, 1:], n, 1)
    if fine and tread != "slick":
        per, cut, dep = {"rib": (6, 1, .0035), "block": (8, 2, .007), "modern": (8, 1, .0055), "mud": (12, 5, .012), "bar": (9, 4, .010)}[tread]
        for i in range(m):
            u = x[i, 0] / h
            if abs(u) < .90 and r[i, 0] > R - .05 * H - crown - .008:
                kk = np.arange(n) + int(round(u * (7 if tread != "bar" else 9 * np.sign(u)))); r[i] -= dep * ((kk % per) < cut) * (1 if tread != "rib" or abs(u) > .5 else .6)
    P = np.stack([x, r * np.cos(a), r * np.sin(a)], -1).reshape(-1, 3); T = ring_tris(m, n); c = P[T].mean(1)
    if np.einsum("ij,ij->i", face_normals(P, T), c * (0, 1, 1)).sum() < 0: T = T[:, ::-1]
    col = np.tile(RUB[1], (len(P), 1))
    if wall:
        lo, hi = R - wall[1] * H, R - wall[0] * H; rr = np.repeat(prof[:, 0], n); xx = np.repeat(prof[:, 1], n); col[(rr > lo) & (rr < hi) & (xx > 0)] = wall[2]
    p.add(P, T, RUB, 30, col)
    if not fine: return
    for f in (.30, .80): torus(p, (h * np.interp(f, [.28, .46, .66, .84], [1, 1.02, .985, .92]) + .0005, 0, 0), X, R - f * H, .0011, RUB, 96, 5)
    if letters:
        words, colr, sz = letters; mid = R - .52 * H
        for j, wd in enumerate(words):
            q = Part(); text(q, wd, sz, (0, 0, 0), (1, 0, 0), (0, 1, 0), tone(colr), 0)
            for PP, N, C, M, U, TT in q.ch:
                t = np.pi / 2 + 2 * np.pi * j / len(words) - PP[:, 0] / mid; rr = mid + PP[:, 1]; bx = h * np.interp((R - rr) / H, [.28, .46, .66, .84], [1, 1.02, .985, .92]) + .0016
                p.raw(np.stack([bx, rr * np.sin(t), -rr * np.cos(t)], -1), np.tile(X, (len(PP), 1)), TT, (M[0], C[0], 0, 0))


def nuts(p, n, rc, x, r=.0095, lk=CHR, h=.014, phase=0):
    for i in range(n):
        a = 2 * np.pi * i / n + phase; c = (x, rc * np.cos(a), rc * np.sin(a)); lathe(p, [(r, 0), (r, h * .7), (r * .8, h), (0, h)], c, X, lk, 6)


def barrel(p, rim, w, lk, lip=.012, drop=.045, fine=True):
    """The rim: rolled lips, bead seats and the drop centre."""
    h = w * .43; n = 96 if fine else 24
    lathe(p, [(rim - .010, h * .72), (rim + .003, h + .001), (rim + lip * .6, h + .004), (rim + lip * .5, h + .0075), (rim - .004, h + .006), (rim - .012, h * .84), (rim - .016, h * .55), (rim - drop, h * .28), (rim - drop, -h * .3), (rim - .014, -h * .55), (rim - .010, -h), (rim + lip * .5, -h - .004)], (0, 0, 0), X, lk, n)


def spoke_ring(p, n, fn, crease=35):
    q = Part(); fn(q)
    for i in range(n): p.ext(q.moved(rot(X, 360 * i / n)))


def cap(p, prof, lk, n=72, x=0.): lathe(p, prof, (x, 0, 0), X, lk, n)


def wheel(style, R, rim, w, fine=True, **k):
    """style: wire, wood, disc, steel, dog, finned, mag5, slot, rally, alloy, turbine, aero, mesh."""
    p = Part("wheel"); h = w * .43; rimlk = k.get("rimlk", CHR); tyre(p, R, rim, w, k.get("tread", "rib"), k.get("wall"), k.get("letters"), fine); f = h * .55; N = 72 if fine else 20
    col = k.get("face", rimlk)
    barrel(p, rim, w, rimlk, drop=k.get("drop", .045), fine=fine)
    if style == "wire":
        hubr = k.get("hub", .046); lathe(p, [(0, f + .052), (hubr * .5, f + .050), (hubr * .72, f + .030), (hubr, f + .018), (hubr, f), (hubr * .85, -h * .5), (hubr * 1.25, -h * .72), (hubr * 1.25, -h * .86)][::-1], (0, 0, 0), X, col, 40 if fine else 12)
        cnt = k.get("spokes", 72) if fine else 20
        for i in range(cnt):
            a = 2 * np.pi * i / cnt; row = i % 3; s = 1 if i % 2 else -1; a1 = a + s * (.30 if row else .16)
            x0, x1 = ((f + .010, h * .25), (-h * .70, -h * .25), (-h * .78, h * .30))[row]; r0 = hubr * (1.02 if row == 0 else 1.2)
            A, B = np.array([x0, r0 * np.cos(a), r0 * np.sin(a)]), np.array([x1, (rim - .034) * np.cos(a1), (rim - .034) * np.sin(a1)]); cyl(p, A, B, .0021 if fine else .004, col, 6 if fine else 4, caps=False)
            if fine: cyl(p, B - unit(B - A) * .012, B + unit(B - A) * .004, .0035, col, 6)
        for a in ((0, 180) if k.get("ears", 2) == 2 else (0, 120, 240)):  # the knock-off's ears
            q = Part(); prism(q, fillet([(-.010, .014), (.010, .014), (.013, .060), (.004, .070), (-.010, .064)], .004, 3), (f + .040, 0, 0), (0, 0, 1), (0, 1, 0), .009, col, .002); p.ext(q.moved(rot(X, a)))
    elif style == "wood":
        def sp(q):
            r = np.linspace(.070, rim - .020, 9); wd = np.interp(r, [.07, .11, rim * .6, rim], [.019, .020, .0165, .021]); th = np.interp(r, [.07, .11, rim], [.024, .020, .017])
            ring = []
            for rr, ww, tt in zip(r, wd, th):
                a = 2 * np.pi * np.arange(14) / 14; ring.append(np.stack([f * .2 + tt * np.cos(a), np.full(14, rr), ww * np.sin(a)], 1))
            loft(q, ring, k.get("wood", OAK), cap0=True, cap1=True)
            if fine: lathe(q, [(.007, 0), (.007, .004), (0, .006)], (f * .2 + .021, .096, 0), X, NICK, 8)
        spoke_ring(p, 12 if fine else 10, sp); lathe(p, [(rim - .036, f * .2 - .018), (rim - .036, f * .2 + .018), (rim - .012, f * .2 + .02), (rim - .012, f * .2 - .02), (rim - .036, f * .2 - .018)], (0, 0, 0), X, k.get("felloe", OAK), N)
        lathe(p, [(.082, f * .2 - .03), (.082, f * .2 + .028), (.074, f * .2 + .032), (.052, f * .2 + .034), (.050, f * .2 + .060), (.046, f * .2 + .078), (.030, f * .2 + .086), (0, f * .2 + .088)], (0, 0, 0), X, NICK, 48 if fine else 12)
        if fine:
            for i in range(6):
                a = np.pi / 6 + np.pi / 3 * i; c = np.array([f * .2 + .02, (rim - .018) * np.cos(a), (rim - .018) * np.sin(a)]); box(p, c, (.008, .016, .012), NICK, rot(X, np.degrees(a)), .002); lathe(p, [(.008, 0), (.008, .009), (0, .011)], c + (.007, 0, 0), X, NICK, 6)
    elif style in ("steel", "disc", "dog", "finned", "rally"):
        dish = [(rim - .014, f * .30), (rim - .040, f * .42), (rim * .70, f * .75), (rim * .52, f * .80), (rim * .40, f * .55), (rim * .28, f * .62), (0, f * .62)][::-1]
        lathe(p, dish, (0, 0, 0), X, k.get("steel", PNT if style != "rally" else col), N)
        if fine and style in ("steel", "rally", "dog"):  # pressed vents
            m = k.get("vents", 12 if style != "rally" else 5)
            for i in range(m):
                a = 2 * np.pi * i / m; r_ = rim * .80; c = np.array([f * .66 + .001, r_ * np.cos(a), r_ * np.sin(a)]); B = rot(X, np.degrees(a)); ln = .020 if style != "rally" else .052
                q = Part(); prism(q, fillet([(-ln, -.009), (ln, -.009), (ln, .009), (-ln, .009)], .008, 4), (0, 0, 0), (0, 0, -1), (0, 1, 0), .003, BLK); p.ext(q.moved(B, c))
        c0 = f * .62
        if style == "steel" or style == "dog":
            nuts(p, 5, .057, c0, lk=STEEL)
            cr = k.get("cap", .115 if style == "dog" else 0)
            if cr:
                cap(p, [(cr, c0 + .010), (cr + .001, c0 + .016), (cr * .93, c0 + .030), (cr * .72, c0 + .043), (cr * .66, c0 + .040), (cr * .60, c0 + .046), (cr * .35, c0 + .055), (0, c0 + .058)], k.get("caplk", CHR))
                if fine and k.get("mark"): text(p, k["mark"], cr * .55, (c0 + .0585, 0, 0), (0, 0, -1), (0, 1, 0), k.get("marklk", RED), .0004)
        if style == "rally":
            nuts(p, 5, .060, c0, lk=CHR); cap(p, [(.036, c0), (.036, c0 + .045), (.030, c0 + .054), (0, c0 + .056)], CHR, 32); lathe(p, [(rim + .004, h + .006), (rim + .002, h + .010), (rim - .020, h + .006), (rim - .030, h * .8)][::-1], (0, 0, 0), X, CHR, N)
        if style in ("disc", "finned"):  # a full wheel cover
            cr = rim * .985; prof = [(cr, h * .78), (cr - .003, h * .90), (cr * .93, h * .99), (cr * .86, h * .90), (cr * .80, h * .80), (cr * .55, h * .95), (cr * .36, h * 1.10), (cr * .31, h * 1.18), (cr * .24, h * 1.22), (0, h * 1.25)]
            cap(p, prof, col)
            if style == "finned":
                m = k.get("fins", 36) if fine else 12
                def fn(q): prism(q, fillet([(cr * .40, h * 1.02), (cr * .60, h * 1.05), (cr * .84, h * .93), (cr * .84, h * .82), (cr * .42, h * .9)], .003, 2), (0, 0, -.0016), (0, 1, 0), (1, 0, 0), .0032, k.get("finlk", CHR), .0004)
                spoke_ring(p, m, fn)
            if fine: torus(p, (h * .97, 0, 0), X, cr * .90, .0022, CHR, 96, 6); lathe(p, [(cr * .20, h * 1.232), (cr * .20, h * 1.245), (0, h * 1.255)], (0, 0, 0), X, k.get("marklk", RED), 32)
            if fine and k.get("mark"): text(p, k["mark"], cr * .22, (h * 1.256, 0, 0), (0, 0, -1), (0, 1, 0), CHR, .0008)
    else:  # cast wheels
        n = k.get("n", 5); hb = k.get("hub", .062); r1 = rim - .013; dp = k.get("dish", .35)
        def sp(q):
            if style == "mag5":
                r = np.linspace(hb * .7, r1, 14); wd = np.interp(r, [hb, r1 * .55, r1], [.036, .027, .034]); xf = f * np.interp(r, [hb, r1], [1 - dp * .2, 1.0 - dp * .55]); th = np.interp(r, [hb, r1], [.034, .024]); xs = [0] * 14
            elif style == "turbine":
                r = np.linspace(hb * .8, r1, 14); wd = np.interp(r, [hb, r1], [.006, .017]); xf = f * np.interp(r, [hb, r1 * .7, r1], [1.05, 1.0, .9]); th = np.full(14, .022); xs = .10 * (np.clip(r - hb, 0, None) / r1) ** 1.6
            elif style == "mesh":
                r = np.linspace(hb * .8, r1, 10); wd = np.full(10, .0055); xf = f * np.interp(r, [hb, r1 * .8, r1], [.7, .9, .8]); th = np.full(10, .015); xs = .075 * (r - hb) / r1
            else:
                r = np.linspace(hb * .7, r1, 14); wd = np.interp(r, [hb, r1 * .4, r1], np.array([.020, .013, .016]) * k.get("sw", 1.)); xf = f * np.interp(r, [hb, r1 * .7, r1], [.85, 1.06, .95]); th = np.interp(r, [hb, r1], [.038, .024]); xs = [0] * 14
            for sg in ((1, -1) if style == "mesh" else (1,)):
                ring = [np.array([(x_, rr, s_ * sg + ww * 1.0), (x_ - .003, rr, s_ * sg + ww * 1.15), (x_ - t_, rr, s_ * sg + ww * .8), (x_ - t_, rr, s_ * sg - ww * .8), (x_ - .003, rr, s_ * sg - ww * 1.15), (x_, rr, s_ * sg - ww), (x_ + (.0 if style != "mag5" else .004), rr, s_ * sg)]) for rr, ww, x_, t_, s_ in zip(r, wd, xf, th, xs)]
                loft(q, ring, col, cap0=True, cap1=True, crease=28)
        spoke_ring(p, n if fine or n <= 12 else 12, sp); lathe(p, [(r1 + .002, f * .55), (r1 - .004, f * .95), (r1 - .014, f * .9), (r1 - .014, f * .5)][::-1], (0, 0, 0), X, col, N)
        lathe(p, [(hb, f * .2), (hb, f * .80), (hb * .85, f * .92), (hb * .5, f * .88), (0, f * .88)], (0, 0, 0), X, col, 48 if fine else 12)
        ln = k.get("lugs", 5)
        if ln: nuts(p, ln, hb * .74, f * .88, .0088, k.get("lug", CHR), .012, np.pi / max(n, 1))
        else: lathe(p, [(.034, f * .85), (.034, f * 1.1), (.026, f * 1.2), (.020, f * 1.2), (.019, f * 1.0), (0, f * 1.0)], (0, 0, 0), X, k.get("lug", ALU), 6 if fine else 6, crease=20)
        cap(p, [(hb * .42, f * .86), (hb * .42, f * 1.02), (hb * .34, f * 1.10), (0, f * 1.12)], k.get("caplk", col), 36)
        if fine and k.get("mark"): text(p, k["mark"], hb * .38, (f * 1.122, 0, 0), (0, 0, -1), (0, 1, 0), k.get("marklk", BLK), .0004)
    if fine:  # valve
        cyl(p, (h * .55, rim - .020, 0), (h * .95, rim - .040, 0), .0032, RUB, 8); cyl(p, (h * .95, rim - .040, 0), (h * 1.08, rim - .046, 0), .0036, CHR, 8)
    return p


def brake(kind, rim, w, fine=True, lk=IRON, cal=RED):
    """Drum or disc with its caliper: doesn't spin. Behind the wheel."""
    p = Part("brake"); h = w * .43; n = 64 if fine else 20; x0 = -h * .55
    if kind == "drum":
        r = min(rim - .050, .145); lathe(p, [(0, x0 + .03), (r * .55, x0 + .03), (r, x0 + .022), (r + .004, x0 + .012), (r + .004, x0 - .028), (r + .010, x0 - .032), (r + .010, x0 - .040), (0, x0 - .046)][::-1], (0, 0, 0), X, lk, n)
        if fine:
            for i in range(36):
                a = 2 * np.pi * i / 36; box(p, (x0 - .008, (r + .004) * np.cos(a), (r + .004) * np.sin(a)), (.018, .004, .0014), lk, rot(X, np.degrees(a)))
            tube(p, catmull([(x0 - .044, .06, .02), (x0 - .07, .09, .03), (x0 - .12, .08, .06)], 5), .004, BRASS, 8); box(p, (x0 - .046, .085, 0), (.006, .014, .030), IRON, None, .003)
        return p
    r = rim - .045; ro = metal((.50, .50, .51), .30)
    for s in (0, .016): lathe(p, [(r * .58, x0 + s), (r * .58, x0 + s + .007), (r, x0 + s + .007), (r, x0 + s), (r * .58, x0 + s)], (0, 0, 0), X, ro, n)
    lathe(p, [(0, x0 + .040), (r * .38, x0 + .040), (r * .44, x0 + .034), (r * .46, x0 + .010), (r * .60, x0 + .008)][::-1], (0, 0, 0), X, ALU, n)
    if fine:
        for i in range(40): a = 2 * np.pi * i / 40; box(p, (x0 + .0115, r * .79 * np.cos(a), r * .79 * np.sin(a)), (.0046, r * .19, .0016), ro, rot(X, np.degrees(a) + 12))
        for i in range(48):
            a = 2 * np.pi * i / 48; rr = r * (.68 + .11 * (i % 3)); lathe(p, [(.0032, .0003), (0, .0003)], (x0 + .023, rr * np.cos(a), rr * np.sin(a)), X, BLK, 8)
    a = np.radians(np.linspace(-32, 32, 13)); out = np.stack([np.cos(a) * 0 - (r + .010) * np.cos(a), (r + .010) * np.sin(a)], 1); inn = np.stack([-(r - .060) * np.cos(a[::-1]), (r - .060) * np.sin(a[::-1])], 1)
    prism(p, np.r_[out, inn], (x0 + .055, 0, 0), (0, 0, 1), (0, 1, 0), .088, cal, .008)
    if fine:
        for s in (-1, 0, 1): c = np.array([x0 + .055, (r - .024) * np.sin(.36 * s), -(r - .024) * np.cos(.36 * s)]); lathe(p, [(.017, 0), (.017, .004), (.012, .006), (0, .006)], c, X, cal, 20)
        for s in (-1, 1): bolt(p, (x0 + .055, (r - .02) * np.sin(.52 * s), -(r - .02) * np.cos(.52 * s)), X, .0055, STEEL)
        tube(p, catmull([(x0 - .03, .02, -r + .03), (x0 - .07, .06, -r + .06), (x0 - .14, .09, -.06)], 6), .0045, RUB2, 8)
    return p
