"""Lamps, grilles, bumpers, mouldings, cabins, engines and running gear, by era."""
from looks import *
from skin import *
Zf, Yu, Xl = np.array([0, 0, 1.]), np.array([0, 1., 0]), np.array([1., 0, 0])


def frame(n, hint=Yu):
    w = unit(n); r = unit(np.cross(hint, w)); return np.stack([r, np.cross(w, r), w], 1)


# --- lamps ---

def round_lamp(p, c, r, d=Zf, lk=HEAD, bezel=CHR, bulb=True, deep=.09, bz=.014, fine=True, dome=.35):
    """A sealed-beam lamp: bezel, silvered bowl, bulb and a fluted lens."""
    d = unit(d); n = 48 if fine else 16; c = np.asarray(c, float)
    lathe(p, [(r - .004, -.012), (r - .002, .004), (r + bz * .35, .011), (r + bz * .8, .008), (r + bz, 0), (r + bz * .9, -min(.06, max(.022, deep * 1.1)))][::-1], c, d, bezel, n)
    lathe(p, [(0, -deep), (r * .35, -deep * .96), (r * .72, -deep * .66), (r * .94, -deep * .25), (r, 0)], c, -d if False else d, metal((.88, .89, .91), .06), n)
    if bulb: ball(p, c - d * deep * .55, r * .13, lk, 14, 8); cyl(p, c - d * deep, c - d * deep * .6, r * .09, CHR, 10)
    m = 10 if fine else 4; a = np.linspace(0, 1, m); lathe(p, [(r * np.sin(t * np.pi / 2), r * dome * np.cos(t * np.pi / 2) - .002) for t in a[::-1]], c, d, lk, n)
    if lk is HEAD: lathe(p, [(r * .86, -deep * .12), (0, -deep * .30)], c, d, HEAD, n)
    if fine and lk is HEAD:
        B = frame(d)
        for i in range(-5, 6):
            x = r * i / 6; hgt = np.sqrt(r * r - x * x) * .9; y = np.linspace(-hgt, hgt, 9); rr = np.clip((x * x + y * y) / r ** 2, 0, 1); q = c + x * B[:, :1].T + y[:, None] * B[:, 1] + (r * dome * np.sqrt(1 - rr))[:, None] * d - d * .003
            tube(p, q, .0009, metal((.8, .82, .85), .1), 4, caps=False)


def skin_lamp(p, s, lk, depth=.045, rim=CHR, rimr=.005, ribs=None, cells=0, inner=None, fine=True):
    """A lamp whose lens is the body's own skin over its opening: s = that piece of skin."""
    if len(s.T) == 0: return
    s = s if isinstance(s, Skin) else s
    s.offset(-.0015).put(p, lk if lk in (TAIL, IND, REV, HEAD) else lk); s.offset(-.0015).hem(p, DARK, .010)
    s.offset(-depth).put(p, inner or metal((.7, .71, .73), .12)); s.offset(-.003).hem(p, BLK, depth)
    for q, n, cl in s.loops():
        if rim and rimr: tube(p, q + n * rimr * .4, rimr, rim, 8 if fine else 4, closed=cl)
    if ribs and fine:
        k, step = ribs; lo, hi = s.P[:, k].min(), s.P[:, k].max()
        for t in np.arange(lo + step, hi - step * .5, step):
            c = s.cut(lambda P, A: .0011 - np.abs(P[:, k] - t))
            if len(c.T): c.offset(.0015).put(p, lk); c.offset(.0015).hem(p, lk, .003, .0005)


def grille(p, pr, field, box_, kind, lk=CHR, back=.05, depth=.05, pitch=.04, thick=.004, fine=True, frame_lk=None, curve=True):
    """Fills an opening with real bars set back from the skin. box_: x0, x1, y0, y1; field(x, y) > 0 inside."""
    x0, x1, y0, y1 = box_; step = .012 if fine else .05
    ref = {}
    def zat(x, y):
        k = (round(abs(x), 2), round(y, 2))
        if k not in ref:
            q, _ = pr.front(k[0], k[1]); ref[k] = None if q is None else q[2]
        return ref[k]
    def run(pts, w_, d_):
        """One bar through points (x, y)."""
        P = []; seg = []
        for x, y in pts:
            z = zat(x, y) if field(np.array([x]), np.array([y]))[0] > 0 else None
            if z is None:
                if len(seg) > 1: P.append(seg)
                seg = []
            else: seg.append((x, y, z - back))
        if len(seg) > 1: P.append(seg)
        for s in P:
            s = np.array(s); t = unit(np.gradient(s, axis=0)); u = unit(np.cross(t, Zf)); e = w_ / 2
            loft(p, [np.array([q + v * e * .7, q + v * e - Zf * e * .5, q + v * e * .9 - Zf * d_, q - v * e * .9 - Zf * d_, q - v * e - Zf * e * .5, q - v * e * .7]) for q, v in zip(s, u)], lk, cap0=True, cap1=True, crease=50)
    xs, ys = np.arange(x0, x1 + step, step), np.arange(y0, y1 + step, step)
    if kind in ("bars", "egg", "slats"):
        for y in np.arange((y0 + y1) / 2 - pitch * np.floor((y1 - y0) / 2 / pitch), y1, pitch): run([(x, y) for x in xs], thick, depth if kind != "slats" else .012)
    if kind in ("teeth", "egg"):
        pt = pitch * (1.0 if kind == "teeth" else 1.25)
        for x in np.arange(-pt * np.floor(x1 / pt), x1, pt): run([(x, y) for y in ys], thick if kind == "egg" else thick, depth)
    if kind == "mesh":
        for sg in (1, -1):
            for c in np.arange(x0 - (y1 - y0), x1 + (y1 - y0), pitch): run([(c + sg * (y - (y0 + y1) / 2), y) for y in np.arange(y0, y1 + .006, .008 if fine else .03)], thick, .004)


def radiator(p, x, y0, y1, z, fine=True):
    c = np.array([0, (y0 + y1) / 2, z]); h = (y1 - y0) / 2; box(p, c - (0, 0, .03), (x, h, .022), DARK); 
    if fine:
        for yy in np.arange(y0 + .01, y1 - .005, .011): box(p, (0, yy, z - .004), (x - .012, .0022, .006), metal((.36, .36, .37), .5))
        for xx in np.arange(-x + .02, x - .01, .018): box(p, (xx, c[1], z - .006), (.0008, h - .01, .005), metal((.28, .28, .29), .55))
    for s in (-1, 1): box(p, (0, c[1] + s * (h + .016), z - .025), (x, .022, .034), IRON, None, .010)
    n = len(p.ch); cyl(p, (0, y1 + .03, z - .025), (0, y1 + .058, z - .025), .028, BRASS, 20, bevel=.004)
    p.under_lid = getattr(p, "under_lid", []) + [id(ch[0]) for ch in p.ch[n:]]   # the filler cap: kept under the hood


def sweep(p, path, nrm, prof, lk, closed=False, crease=40, up=Yu, caps=True):
    """A profile [(out, up)] carried along a path; `out` follows nrm."""
    path, nrm = np.asarray(path, float), unit(nrm); pr = np.asarray(prof, float)
    R = path[:, None] + pr[None, :, :1] * nrm[:, None] + pr[None, :, 1:] * np.asarray(up, float)
    q = Part(); loft(q, R, lk, crease=crease, cap0=caps, cap1=caps); P, N, C, M, U, T = q.ch[0]
    c = (path.mean(0) if closed else None); f = face_normals(P, T); g = P[T].mean(1); i = np.argmin(((g[:, None, ::8 if False else 1] - path[None, ::max(1, len(path) // 60)]) ** 2).sum(-1), 1); ctr = path[::max(1, len(path) // 60)][i] + nrm[::max(1, len(path) // 60)][i] * pr[:, 0].mean() + np.asarray(up) * pr[:, 1].mean()
    if np.einsum("ij,ij->i", f, g - ctr).sum() < 0: q.ch[0] = (P, -N, C, M, U, T[:, ::-1])
    p.ext(q)


def bumper(p, wrap, y, h, out=.05, t=.028, front=True, lk=CHR, smax=1.12, style="blade", ends=True, fine=True, ref=None):
    """A bumper bar that follows the car's end in plan. y: its middle; h: half height."""
    P, n = wrap.ring(ref if ref is not None else y, front, out, smax); P[:, 1] = y; lim = getattr(wrap, "lim", None)
    if lim: ok = P[:, 2] > lim[0] if front else P[:, 2] < lim[1]; P, n = P[ok], n[ok]
    k = max(1, int(.02 / wrap.res)) if fine else max(1, int(.07 / wrap.res)); keep = np.r_[np.arange(0, len(P) - 1, k), len(P) - 1]; P, n = P[keep], n[keep]
    m = (-1, 1, 1); P, n = np.r_[P[:0:-1] * m, P], np.r_[n[:0:-1] * m, n]
    P[:, 2] = gaussian_filter1d(P[:, 2], 1.5, mode="nearest")
    prof = {"blade": [(0, -h), (t * .75, -h * .86), (t, -h * .3), (t, h * .3), (t * .75, h * .86), (0, h), (-t * .2, h * .92), (-t * .2, -h * .92)],
            "double": [(0, -h), (t * .8, -h * .92), (t, -h * .5), (t * .45, 0), (t, h * .5), (t * .8, h * .92), (0, h), (-t * .2, 0)],
            "box": [(0, -h), (t, -h * .85), (t, h * .85), (0, h), (-t * .3, h), (-t * .3, -h)],
            "round": [(t * np.cos(a), h * np.sin(a)) for a in np.linspace(-np.pi, np.pi, 13)[:-1]]}[style]
    if style in ("blade", "double", "box") and fine:
        pr = np.array(prof); prof = fillet(pr, .006, 3)
    sweep(p, P, n, prof, lk)
    return P, n


def rider(p, P, N, r, lk, n=10, flat=1.):
    if len(P) > 1: tube(p, P, r, lk, n, flat=flat)


def moulding(p, pr, zs, ys, w=.011, t=.006, lk=CHR, fine=True):
    """A bright strip along the side, on the skin."""
    zs = np.asarray(zs, float); f = np.interp if len(np.atleast_1d(ys)) > 1 else None
    P, N = pr.line(pr.side, [(z, y) for z, y in zip(zs, np.broadcast_to(ys, zs.shape))])
    if len(P) > 2: sweep(p, P, N, [(0, -w), (t * .8, -w * .7), (t, 0), (t * .8, w * .7), (0, w)], lk)


def handle(p, pr, z, y, era, lk=CHR, s=1):
    q, n = pr.side(z, y)
    if q is None: return
    B = frame(n); F = np.array([0, 0, 1.])
    if era in ("lever", "pull"):
        for d in (-.055, .055): ball(p, q + F * d + n * .006, (.012, .012, .018), lk, 14, 8, B=B)
        tube(p, catmull([q + F * .06 + n * .012, q + F * .03 + n * .032, q - F * .03 + n * .032, q - F * .062 + n * .014], 6), .0085, lk, 12, flat=.7); lathe(p, [(.013, 0), (.013, .008), (.009, .011), (0, .011)], q - F * .085, n, lk, 20)
    elif era == "tee": lathe(p, [(.022, 0), (.020, .006), (.010, .012), (.009, .040), (0, .040)], q, n, lk, 24); tube(p, [q + n * .042 + F * .015, q + n * .044 - F * .05, q + n * .040 - F * .115], .0075, lk, 12)
    elif era == "flap": box(p, q + n * .001, (.075, .024, .003), BLK, B, .003); box(p, q + n * .006 + Yu * .004, (.066, .014, .004), lk, B, .003); lathe(p, [(.010, 0), (.010, .003), (0, .003)], q - F * .10, n, CHR, 16)
    elif era == "flush":   # a flap set flush in a dark recess: its shadow line is what you see
        box(p, q + n * .0002, (.076, .017, .0008), BLK, B, .0015); box(p, q + n * .0012, (.068, .011, .0012), lk, B, .001); box(p, q + n * .0018 - Yu * .007 + F * .03, (.018, .0016, .0006), BLK, B, 0)


def mirror(p, pr, z, y, era, lk=CHR, right=True):
    q, n = pr.side(z, y)
    if q is None: return
    if era == "bullet":
        c = q + n * .06 + Yu * .11 + Zf * .01; tube(p, catmull([q, q + n * .012 + Yu * .05, c - Yu * .012], 5), [.013] * 5 + [.007] * 6, lk, 12); lathe(p, [(0, .065), (.022, .058), (.040, .036), (.050, .008), (.050, -.006), (.044, -.008)], c, Zf, lk, 32); lathe(p, [(.044, -.0055), (0, -.0055)][::-1], c, -Zf if False else Zf, MIR, 32); lathe(p, [(.044, .0065), (0, .0065)], c, -Zf, MIR, 32)
    elif era == "round": c = q + n * .10 + Yu * .06; tube(p, catmull([q, q + n * .05 + Yu * .04, c], 6), .006, lk, 10); lathe(p, [(0, .014), (.05, .010), (.058, 0), (.056, -.006)], c, Zf, lk, 32); lathe(p, [(.056, .005), (0, .005)], c, -Zf, MIR, 32)
    else:
        big = era == "truck"
        if not big:
            q2, n2 = pr.side(z - .17, y); q, n = (q2, n2) if q2 is not None else (q, n)
        h = np.array([.085, .105 if big else .055, .05 if not big else .03]); c = q + n * (.125 if not big else .17) + Yu * (.050 if not big else .10); tube(p, catmull([q, q + n * .04 + Yu * .015, c], 6), .026 if not big else .008, BLK if not big else lk, 12, flat=.45 if not big else .6)
        ball(p, c, h, lk, 28, 14, .55 if era != "modern" else .75); box(p, c - Zf * h[2] * 1.0, (h[0] * .84, h[1] * .80, .002), MIR, None, .001)


def wiper(p, pr, x0, z0, y0, L, ang, lk=STEEL):
    """An arm and blade lying on the windscreen."""
    q, n = pr.front(x0, y0)
    if q is None: return
    lathe(p, [(.012, -.01), (.012, .008), (.008, .014), (0, .014)], q, n, lk, 16); a = np.radians(ang); P = []
    for t in np.linspace(.0, L, 16):
        h, m = pr.front(x0 + np.cos(a) * t, y0 + np.sin(a) * t)
        if h is not None: P.append(h + m * .011)
    if len(P) > 6:
        P = np.array(P); tube(p, P[:9] + (0, 0, .006), .0035, lk, 8, flat=.5); tube(p, P[5:], .0038, lk, 8, flat=.7); tube(p, P[5:] - (0, 0, .006), .0030, RUB2, 6)


def plate(p, c, n, words="KASKAW", num="1 957", bg=(.86, .85, .78), fg=(.08, .12, .3), w=.152, h=.076, lk=CHR):
    B = frame(n); c = np.asarray(c, float); box(p, c + B[:, 2] * .001, (w, h, .0014), tone(bg), B, .001)
    for s in (-1, 1): tube(p, [c + B[:, 1] * s * h - B[:, 0] * w, c + B[:, 1] * s * h + B[:, 0] * w], .0035, lk, 8); tube(p, [c + B[:, 0] * s * w - B[:, 1] * h, c + B[:, 0] * s * w + B[:, 1] * h], .0035, lk, 8)
    text(p, num, min(.078, 2 * w * .90 / (max(len(num), 1) * .60)), c + B[:, 2] * .0024 - B[:, 1] * .012, B[:, 0], B[:, 1], tone(fg), .0010); text(p, words, .022, c + B[:, 2] * .0024 + B[:, 1] * .050, B[:, 0], B[:, 1], tone(fg), .0008)
    for s in (-1, 1): lathe(p, [(.006, 0), (.005, .003), (0, .004)], c + B[:, 0] * s * .085 + B[:, 1] * .055 + B[:, 2] * .002, n, STEEL, 12)


def script(p, pr, fn, a, s, size, lk=CHR, flip=1, deep=.004):
    """Lettering on the skin at fn(*a)."""
    q, n = fn(*a)
    if q is None: return
    B = frame(n); t = Part(); text(t, s, size, (0, 0, 0), (1, 0, 0), (0, 1, 0), lk, deep)
    for P, N, C, M, U, T in t.ch:
        e = T; k = len(P); f = Surf(P, N, T); g = Part(); f.put(g, lk); f.hem(g, lk, deep, .0003); 
        for ch in g.ch:
            Q = q + ch[0] @ B.T; pl = q + (ch[0] * (1, 1, 0)) @ B.T
            for i in range(len(Q)):  # bend it onto the skin
                a_, m_ = pr.hit(pl[i] + n * .12, -n)
                if a_ is not None and abs((a_ - pl[i]) @ n) < .06: Q[i] = a_ + n * (ch[0][i, 2] + .0006)
            p.ch.append((Q, ch[1] @ B.T, *ch[2:]))


# --- cabin ---

def pleats(w, n, d): return lambda x: d * np.abs(np.cos(np.pi * n * (x / w + 1) / 2)) ** .5


def seat(p, c, w, back=.56, lk=RED, style="pleat", tilt=14, headrest=False, fine=True, two=None, dep=.50):
    """A bench or bucket. c: the H-point on its middle; w: half width."""
    c = np.asarray(c, float); lk2 = two or lk; n = 41 if fine else 11; m = 22 if fine else 8; x = np.linspace(-1, 1, n)
    puff = {"pleat": pleats(1, max(4, int(w * 2 / .075)), .009), "tuck": pleats(1, max(3, int(w * 2 / .11)), .014), "plain": lambda x: 0 * x + .006, "bolster": lambda x: .045 * np.clip((np.abs(x) - .62) / .38, 0, 1) ** 1.5}[style]
    def slab(o, u, v, L, th, bol=0.):
        """A cushion: o its bottom middle edge, u its long direction, v out of it."""
        t = np.linspace(0, 1, m); e = np.clip(np.minimum(t, 1 - t) / .13, 0, 1); ed = np.sqrt(1 - (1 - e) ** 2); ex = np.sqrt(1 - (1 - np.clip((1 - np.abs(x)) / (.05 / w), 0, 1)) ** 2)
        H = th * (.35 + .65 * ed[:, None] * ex[None]) + puff(x)[None] * ed[:, None] * ex[None]
        if style == "tuck": H -= .007 * (np.abs(np.sin(np.pi * 4 * t))[:, None] < .12) * ed[:, None]
        G = o + (t * L)[:, None, None] * u + H[..., None] * v + (x * w)[None, :, None] * Xl; col = None
        s = Surf.grid(G); 
        if (s.N @ v).mean() < 0: s = Surf(s.P, -s.N, s.T[:, ::-1])
        col = np.tile(lk[1], (len(s.P), 1))
        if two: inn = np.abs(s.P[:, 0] - o[0]) < w * .70; col[inn] = lk2[1]
        s.put(p, lk, col); s.hem(p, lk, th * .3, .004); s.back(p, DARK, -.004)
        if fine:
            q = np.r_[G[1, :], G[1:-1, -1], G[-2, ::-1], G[-2:0:-1, 0]]; tube(p, q[::2] + v * .002, .0045, lk, 6, closed=True)
    a = np.radians(tilt); up = np.array([0, np.cos(a), -np.sin(a)]); fw = np.array([0, np.sin(a), np.cos(a)]); cu = unit((0, .12, 1.)); cv = np.cross(cu, Xl); cv = cv if cv[1] > 0 else -cv
    slab(c + (0, -.135, -.13), cu, cv, dep, .115); b0 = c + (0, -.06, -.145); slab(b0 - fw * .06, up, fw, back, .10)
    # shell behind, base and runners
    prism(p, fillet([(-w * .96, 0), (w * .96, 0), (w * .93, back * .97), (-w * .93, back * .97)], .04, 5), b0 - fw * .068, Xl, up, .018, lk, .006)
    box(p, c + (0, -.185, .10), (w * .92, .045, dep * .44), DARK, None, .01)
    if fine:
        for s in (-1, 1): box(p, c + (s * w * .7, -.245, .08), (.014, .016, .25), STEEL, None, .003)
        lathe(p, [(.012, 0), (.012, .02), (0, .022)], c + (w * .98, -.15, .02), Xl, CHR, 14)
    if headrest: ball(p, b0 + up * (back + .10) + fw * .01, (min(.13, w * .8), .075, .045), lk, 24, 12, .6); [cyl(p, b0 + up * (back - .02) + Xl * s * .05, b0 + up * (back + .06) + Xl * s * .05, .006, CHR, 8) for s in (-1, 1)]


def gauge(p, c, n, r, lab, sweep=(220, -40), needle=.3, face=(.03, .03, .035), ink=(.9, .9, .85), bez=CHR, fine=True, up=Yu, nk=(.85, .2, .06), lit=False):
    B = frame(n, up); c = np.asarray(c, float); lathe(p, [(r + .005, -.012), (r + .005, .004), (r + .001, .008), (r - .002, .004), (r - .002, 0)], c, n, bez, 40 if fine else 12); lathe(p, [(r, 0), (0, 0)], c, n, tone(face), 40 if fine else 12)
    if not fine: return
    m = len(lab); lk = look(LAMP, tuple(ink), 4.0) if lit else tone(ink)   # lit: the markings glow with the ignition (lamp kind 4)
    for i in range((m - 1) * 5 + 1):
        a = np.radians(sweep[0] + (sweep[1] - sweep[0]) * i / ((m - 1) * 5)); d = np.cos(a) * B[:, 0] + np.sin(a) * B[:, 1]; big = i % 5 == 0; box(p, c + d * r * (.90 if big else .93) + B[:, 2] * .0012, (r * (.07 if big else .035), .0007 if big else .0004, .0003), lk, np.stack([d, np.cross(B[:, 2], d), B[:, 2]], 1))
        if big and lab[i // 5] != "": text(p, str(lab[i // 5]), r * .22, c + d * r * .70, B[:, 0], B[:, 1], lk, .0014)
    a = np.radians(sweep[0] + (sweep[1] - sweep[0]) * needle); d = np.cos(a) * B[:, 0] + np.sin(a) * B[:, 1]; prism(p, [(-.12 * r, -.0016), (.78 * r, -.0004), (.78 * r, .0004), (-.12 * r, .0016)], c + B[:, 2] * .003, d, np.cross(B[:, 2], d), .0008, look(LAMP, tuple(nk), 4.0) if lit else tone(nk)); lathe(p, [(.005, .002), (.005, .006), (0, .007)], c, n, CHR, 14)


def steering(c, r=.20, tilt=30, style="spoke3", rim=BLK, fine=True, mark="K", spk=None, seam=None):
    """The wheel at c, tilted back by `tilt` degrees from upright. Returns the part and its axis."""
    p = Part("steering"); a = np.radians(tilt); ax = np.array([0, np.sin(a), -np.cos(a)]); B = frame(ax); N = 72 if fine else 20; t = 2 * np.pi * np.arange(N) / N; c = np.asarray(c, float)
    ring = c + r * (np.outer(np.cos(t), B[:, 0]) + np.outer(np.sin(t), B[:, 1])); rr = {"banjo": .0095, "wood3": .012, "spoke3": .0135, "horn": .0095, "modern": .0165, "airbag": .0175}.get(style, .012)
    if style == "chain":  # a welded chain-link rim on four chrome spokes
        n_ = 40 if fine else 16
        for i in range(n_):
            u = 2 * np.pi * i / n_; q = c + r * (np.cos(u) * B[:, 0] + np.sin(u) * B[:, 1]); tg = -np.sin(u) * B[:, 0] + np.cos(u) * B[:, 1]
            torus(p, q, ax if i % 2 else np.cos(u) * B[:, 0] + np.sin(u) * B[:, 1], r * np.pi / n_ * 1.25, .0042, rim, 14 if fine else 6, 6)
    elif seam is not None:   # a leather-wrapped rim: smooth, a little fuller, sewn on its inside edge (seam: the thread colour)
        rr *= 1.12; tube(p, ring, rr, rim, 24 if fine else 6, closed=True)
        if fine and abs(rim[2] - round(rim[2])) < 1e-6 and rim[2] >= 1:   # hands polish the rim at ten to two: worn smoother and shinier there
            P_, U_ = p.ch[-1][0], p.ch[-1][4]; d_ = P_ - c; ang = np.degrees(np.arctan2(d_ @ B[:, 1], d_ @ B[:, 0]))
            wear = np.clip(sum(np.exp(-(((ang - g_ + 180) % 360 - 180) / 24.) ** 2) for g_ in (30, 150)), 0, 1)
            U_[:, 0] = np.round(U_[:, 0]) + .0018 * wear   # (the trim code's fraction carries the wear: the shaders read it)
        if fine:
            import trim
            inw = c - ring; inw /= np.linalg.norm(inw, axis=1, keepdims=True)   # toward the hub: the seam faces the driver's fingers
            sw = ring + inw * rr * .985; tube(p, sw, .0009, tone((.09, .09, .09)), 6, closed=True)   # the seam's groove
            m_ = int(2 * np.pi * r / .004); u = 2 * np.pi * np.arange(m_) / m_
            q = c + (r - rr * .985) * (np.outer(np.cos(u), B[:, 0]) + np.outer(np.sin(u), B[:, 1])); e = -np.outer(np.sin(u), B[:, 0]) + np.outer(np.cos(u), B[:, 1])
            for side in (-1, 1):   # baseball stitching: a dash either side of the groove, leaning across it
                nn = (c - q) / np.linalg.norm(c - q, axis=1, keepdims=True); off = ax * side * .0016
                e2 = e + ax * side * .35; e2 /= np.linalg.norm(e2, axis=1, keepdims=True); trim.stitches(p, q + off + nn * .0004, e2, nn, np.full(m_, .0024), np.asarray(seam, float), .0008)
    else: tube(p, ring, rr * (1 + .06 * np.cos(t * 36)) if fine and style not in ("modern", "airbag") else rr, WOOD if style == "wood3" else rim, 14 if fine else 6, closed=True)
    hub = c - ax * .035; D = lambda g: np.cos(np.radians(g)) * B[:, 0] + np.sin(np.radians(g)) * B[:, 1]
    if style in ("spoke3", "wood3"):
        for g in (0, 180, 270):
            for o in ((0,) if style == "spoke3" else (0,)): prism(p, fillet([(.03, -.017), (r - .004, -.010), (r - .004, .010), (.03, .017)], .003, 2), hub + ax * .010, D(g), np.cross(ax, D(g)), .004, spk or (ALU if style == "wood3" else CHR), .001)
            if fine: [lathe(p, [(.0055, .0145), (.0055, -.001), (.007, -.001)], hub + D(g) * r * k + ax * 0, ax, BLK, 14) for k in (.40, .56, .72)]
    elif style == "chain":
        for g in (45, 135, 225, 315): cyl(p, hub + D(g) * .03, c + D(g) * (r - .004), .0055, CHR, 10)
    elif style == "banjo":
        for g in (20, 160, 270):
            for o in (-.018, -.006, .006, .018): cyl(p, hub + D(g) * .03 + np.cross(ax, D(g)) * o, c + D(g) * r + np.cross(ax, D(g)) * o * 1.4, .0022, CHR, 8)
    elif style == "horn":
        for g in (8, 172): tube(p, catmull([hub + D(g) * .03, hub + D(g) * r * .5 + ax * .01, c + D(g) * r], 6), .011, rim, 12, flat=.6)
        torus(p, hub + ax * .018, ax, r * .62, .0045, CHR, 64 if fine else 16, 8)
        for g in (90, 210, 330): cyl(p, hub + ax * .01, hub + ax * .018 + D(g) * r * .62, .0035, CHR, 8)
    elif style == "airbag":   # the 2010s wheel: a big airbag pad, two wide spokes carrying button pads, a split lower spoke
        for g in (0, 180):
            prism(p, fillet([(.06, -.030), (r - .004, -.018), (r - .004, .018), (.06, .030)], .010, 3), hub, D(g), np.cross(ax, D(g)), .022, rim, .005)
            if fine:
                bp = hub + D(g) * .092 + ax * .0125; Bb = np.c_[D(g), np.cross(ax, D(g)), ax]
                box(p, bp, (.020, .016, .0015), look(PLAIN, (.025, .025, .027), .55, -1.), Bb, .003)
                for a_, b_ in ((-.009, -.007), (.009, -.007), (-.009, .007), (.009, .007)): box(p, bp + Bb[:, 0] * a_ + Bb[:, 1] * b_ + ax * .0018, (.006, .004, .0012), look(PLAIN, (.06, .06, .065), 0, -1.), Bb, .0012)
        for g in (250, 290): prism(p, fillet([(.06, -.012), (r - .004, -.010), (r - .004, .010), (.06, .012)], .005, 3), hub, D(g), np.cross(ax, D(g)), .016, rim, .004)
    else:
        for g in (5, 175, 270): prism(p, fillet([(.05, -.024), (r - .004, -.016), (r - .004, .016), (.05, .024)], .008, 3), hub, D(g), np.cross(ax, D(g)), .018, rim, .004)
    q = .062 if style in ("modern", "horn") else .076 if style == "airbag" else .040
    lathe(p, [(q, -.02), (q, .010), (q * .86, .020), (q * .4, .026), (0, .027)], hub, ax, rim if style != "banjo" else CHR, 40 if fine else 12); lathe(p, [(q * .42, .0262), (q * .40, .0275), (0, .0285)], hub, ax, CHR, 32)
    if fine and mark: text(p, mark, q * .44, hub + ax * .0288, B[:, 0], B[:, 1], RED, .0003)
    if fine and style == "spoke3" and q > .03:   # the airbag cover's moulded mark under the badge
        text(p, "AIRBAG", q * .13, hub + ax * .0262 - B[:, 1] * q * .62, B[:, 0], B[:, 1], look(PLAIN, (.30, .30, .30), 0, -1.), .0002)
    return p, ax


# Each make keeps one look in its instruments through every generation, the way real makers did: the dial faces, the
# numbers, the needles and the bezels. (A spec's own gface/gink still wins.) Halden sinks its big dials in hoods.
CLUSTER = {
    "Calloway": dict(face=(.82, .74, .52), ink=(.10, .07, .03), needle=(.08, .06, .04), bez=GOLD),           # gold-cream faces, gold rims
    "Halden": dict(face=(.025, .025, .028), ink=(.92, .92, .90), needle=(.98, .45, .05), cowl=True),            # black, white numbers, orange needles
    "Garland": dict(face=(.04, .045, .05), ink=(.95, .95, .92), needle=(.95, .95, .92), bez=STEEL),            # plain truck dials, white needles
    "Kessick": dict(face=(.10, .20, .22), ink=(.85, .95, .95), needle=(.95, .85, .30)),                       # teal faces
    "Holloway": dict(face=(.90, .89, .86), ink=(.04, .04, .04), needle=(.04, .04, .04)),                      # white faces, black numbers
    "Packwood": dict(face=(.86, .83, .74), ink=(.05, .05, .05), needle=(.30, .05, .03), bez=NICK),             # ivory faces, nickel rims
    "Sorano": dict(face=(.02, .02, .022), ink=(.90, .90, .90), needle=(.95, .10, .06), bez=BLK),               # black, white, red needles, no chrome
    "Voltaic": dict(face=(.03, .05, .09), ink=(.55, .75, 1.0), needle=(.55, .75, 1.0), bez=ALU),               # deep blue with blue-white marks
}


def cabin(w, S, fine=True):
    """Floor, seats, dash, pedals and trim from the spec's cabin numbers. w: half width at the seats."""
    p = Part("cabin"); C = dict(S["cab"]); rlim = S["zr"] + S.get("Rr", S["R"]) + .02; C["rear"] = max(C["rear"], rlim + .175) if C.get("rear") is not None else None; C = {k: v for k, v in C.items() if v is not None}; wr_ = min(w, S["trr"] / 2 - S.get("twr", S["tw"]) / 2 - .03); lea = look(PLAIN, C.get("lea", (.45, .06, .05)), C.get("sheen", 0.)); two = look(PLAIN, C["two"], C.get("sheen2", C.get("sheen", 0.))) if "two" in C else None; carpet = look(PLAIN, tuple(C.get("carpet", (.18, .175, .17))), 4.0, -1.) if C.get("era") and fine else tone(C.get("carpet", (.05, .05, .055))); fy, zd, dy = C["floor"], C["dash"], C["dashy"]; hx = C.get("hx", .37); hz, hy = C["hip"]; zr = C["back"]
    # floor pan with its tunnel, firewall
    x = np.linspace(-w, w, 31); z = np.linspace(zr, zd + .28, 24 if fine else 6); XX, ZZ = np.meshgrid(x, z); XX = np.where(ZZ < rlim + .04, XX * wr_ / w, XX); tun = C.get("tunnel", .12); YY = fy + tun * np.exp(-(XX / .13) ** 4) + .20 * sstep(zd + .05, zd + .28, ZZ) + .004 * np.sin(XX * 90) * np.sin(ZZ * 90) * (1 if fine else 0)
    s = Surf.grid(np.stack([XX, YY, ZZ], -1)); s = s if s.N[:, 1].mean() > 0 else Surf(s.P, -s.N, s.T[:, ::-1]); s.put(p, carpet); s.back(p, look(PLAIN, (.03, .03, .03)), -.012)
    if C.get("era") and fine:   # carpeted sides up from the floor's edges to the sills (vvslov 12-25: the road showed beside the pedals)
        for j, sx in ((0, -1), (-1, 1)):
            E = np.stack([XX[:, j], YY[:, j] - .02, ZZ[:, j]], -1)
            # two closed slabs (a convex section each: the kit's loft takes its normals from the section's middle):
            # the side up to the sill and a flange out under the door card's foot, 6 mm thick
            for sec in ([(0, 0), (0, .28), (sx * .006, .28), (sx * .006, 0)], [(sx * .07, -.05), (0, 0), (sx * .002, -.008), (sx * .07, -.058)]):
                R = [np.array([e + (a_, b_, 0) for a_, b_ in sec]) for e in E]
                A = np.asarray(R); V_ = (A - A.reshape(-1, 3).mean(0)).reshape(-1, 3); tr = ring_tris(len(A), A.shape[1], True)
                loft(p, R, carpet, cap0=True, cap1=True, crease=30, flip=bool(np.einsum("ij,ij->i", V_[tr[:, 0]], np.cross(V_[tr[:, 1]], V_[tr[:, 2]])).sum() < 0))
            if "_sill" in S:   # a brushed scuff plate on the sill top in the door's opening, ribbed, with the car's name
                z0_, z1_, ys_, W_ = S["_sill"]; xa, xb = w + .005, W_ - .09   # (W: the body's half width there)
                if xb > xa + .03 and z1_ - z0_ > .3:
                    pc = np.array([sx * (xa + xb) / 2, ys_ + .0015, (z0_ + z1_) / 2]); hl = (z1_ - z0_) / 2 - .05
                    plate = look(PLAIN, (.70, .70, .71), 9.0, -1.)   # (trim code 9: brushed aluminium)
                    box(p, pc, ((xb - xa) / 2, .0015, hl), plate, None, .001)
                    for k_ in range(int(hl / .012)):
                        for zz_ in (pc[2] - hl + .03 + k_ * .024,):
                            if zz_ < pc[2] + hl - .03: box(p, (pc[0], ys_ + .0032, zz_), ((xb - xa) / 2 - .012, .0004, .0025), look(PLAIN, (.16, .16, .165), 0, -1.))
                    if S.get("name"): text(p, S["name"].upper(), .012, (pc[0], ys_ + .0036, pc[2]), Zf * -sx, Xl * -sx, look(PLAIN, (.12, .12, .12), 0, -1.), .0003)   # (read from outside the open door)
    ftop = min(dy + .03, S.get("_cowl", 9)); box(p, (0, (ftop + fy) / 2 + .035, zd + .30), (min(w - .06, w if zd + .32 < S["zf"] - S["R"] - .02 else min(w, S["trf"] / 2 - S["tw"] / 2 - .04)), (ftop - fy) / 2 - .035, .008), DARK)   # the kick panel stays inside the door's inner face
    if fine:
        for sx in (hx, -hx): prism(p, fillet([(-.21, -.25), (.21, -.25), (.19, .22), (-.19, .22)], .04, 5), (sx, fy + .010, zd - .14), Xl, -Zf if False else Zf, .001, tone(C.get("mat", (.08, .08, .085))), 0); [box(p, (sx, fy + .013, zd - .14 + d), (.16, .0022, .004), RUB) for d in np.linspace(-.18, .15, 12)]
    # seats
    sty = C.get("seat", "pleat"); hr = C.get("headrest", False); bk = C.get("sback", .56)
    era = C.get("era")
    if era: pass   # the era kit (eracab.py) brings its own seats, dash and console
    elif C.get("bench"): seat(p, (0, hy, hz), min(w - .10, .70), bk, lea, sty, headrest=False, fine=fine, two=two)
    else: [seat(p, (sx, hy, hz), C.get("sw", .245), bk, lea, sty, headrest=hr, fine=fine, two=two) for sx in (hx, -hx)]
    if "rear" in C:
        rw = min(w - .12, .68, wr_ - .03 if C["rear"] < rlim + .30 else 9)
        if not era: seat(p, (0, hy + .02, C["rear"]), rw, bk * .96, lea, sty, fine=fine, two=two, dep=.46)
        elif not C.get("rear_buckets"): import eracab; eracab.bench(p, (0, hy + .02, C["rear"]), rw, bk * .96, C, fine)
    if era:
        import eracab; eracab.build(p, S, w, fine)
        if fine:
            for i, xx in enumerate((hx + .10, hx + .01, hx - .10)[(0 if C.get("clutch", True) else 1):]):  # pedals
                c0 = np.array([xx, fy + .13, zd + .10]); B = frame((0, .5, -1.)); box(p, c0, (.032 if xx > hx else .024 if i else .034, .036 if xx > hx - .05 else .070, .005), STEEL, B, .002); [box(p, c0 + B[:, 1] * d + B[:, 2] * .006, (.024, .003, .002), RUB, B) for d in (-.02, -.007, .007, .02)]; tube(p, catmull([c0 - B[:, 2] * .004, c0 + (0, .10, .05), c0 + (0, .26, .09)], 5), .006, STEEL, 8)
            if "miry" in C: c0 = np.array([0, C["miry"], C["mirz"]]); ball(p, c0, (.115, .032, .012), C.get("mirlk", BLK), 28, 10, .6); box(p, c0 - (0, 0, .012), (.104, .026, .001), MIR); cyl(p, c0 + (0, .02, .005), c0 + (0, .07, .035), .006, BLK, 8)
            col = np.array(C["wheel"]); tube(p, [col + (0, -.01, .03), (col[0], dy - .14, zd + .10), (col[0], fy + .28, zd + .28)], .021, C.get("collk", BLK), 16)
        return p
    # dashboard: a profile swept across
    D = C.get("dstyle", "round"); top = look(PLAIN, C.get("dtop", (.05, .05, .055)), C.get("dsheen", 0.)); face = C.get("dface", PNT); W_ = w - .015
    prof = {"round": [(.26, .0), (.10, .035), (.0, .030), (-.045, .0), (-.055, -.05), (-.045, -.12), (-.01, -.165), (.05, -.17)], "flat": [(.26, 0), (.05, .02), (.0, .012), (-.012, -.005), (-.015, -.16), (.0, -.175), (.05, -.17)], "pad": [(.26, .01), (.02, .045), (-.07, .040), (-.10, .015), (-.08, -.03), (-.03, -.06), (-.03, -.18), (.03, -.24), (.08, -.24)], "modern": [(.30, .0), (.08, .05), (-.04, .045), (-.10, .010), (-.09, -.03), (-.04, -.07), (-.07, -.12), (-.04, -.24), (.05, -.30)]}[D]
    pf = catmull(np.array(prof), 5 if fine else 2) if D != "flat" else fillet(np.r_[prof, [(.26, -.17)]], .012, 4)[:-1]; xs = np.linspace(-W_, W_, 25 if fine else 7); bow = C.get("bow", .05)
    R = np.array([[(xx * (1 - .30 * np.clip((a - .02) / .12, 0, 1)), dy + b - .05 * np.clip((a - .02) / .12, 0, 1), zd + min(a, .13) - bow * (xx / W_) ** 2) for a, b in pf] for xx in xs]); g = Surf.grid(R); g = g if (g.N @ np.array([0, .7, -.7])).mean() > 0 else Surf(g.P, -g.N, g.T[:, ::-1])
    lkf = face; mk = (g.P[:, 1] - dy)[g.T].mean(1) > C.get("split", .0); 
    for m_, l in ((mk, top), (~mk, lkf)): Surf(g.P, g.N, g.T[m_]).put(p, l)
    g.back(p, DARK, -.006); nz = np.array([0, .18, -1.]) if D != "modern" else np.array([0, .3, -1.]); zf_ = zd - {"round": .060, "flat": .018, "pad": .036, "modern": .098}[D]; gy = dy + {"round": -.045, "flat": -.07, "pad": -.10, "modern": .02}[D]
    zf_ -= bow * min(1., (abs(hx) + .12) / W_) ** 2   # the dash bows back toward the doors: the dials come with it, or its face covers their lower half
    gs = C.get("gauges", "two"); K = CLUSTER.get(S.get("maker", "").split(" ")[0], {}); fc, ink = C.get("gface", K.get("face", (.03, .03, .035))), C.get("gink", K.get("ink", (.9, .9, .85))); mp = [0, 20, 40, 60, 80, 100, 120]
    gk = dict(nk=K.get("needle", (.85, .2, .06)), bez=K.get("bez", CHR)); cowl = K.get("cowl", False) and D != "flat"
    if gs != "screen": box(p, (hx - .04, gy, zf_ + .012), (.17 if gs != "center" else .001, .062, .012), C.get("gpanel", face), frame(nz), .008)
    if gs == "two":
        [gauge(p, (hx + dx, gy, zf_ - .002), nz, .050, l, needle=nd, face=fc, ink=ink, fine=fine, **gk) for dx, l, nd in ((.062, [0, 1, 2, 3, 4, 5, 6, 7, 8], .10), (-.062, mp + [140, 160], .02))]; [gauge(p, (hx - .175 - .075 * i, gy + .005, zf_), nz, .026, l, (200, -20), nd, fc, ink, fine=fine, **gk) for i, (l, nd) in enumerate(((["E", "", "F"], .7), (["C", "", "H"], .5), ([0, 50, 100], .6)))]
        if cowl:   # Halden's cue: each big dial sunk in its own deep hood
            B = frame(nz); [lathe(p, [(.060, -.004), (.060, .028), (.057, .030), (.055, .002)], np.array([hx + dx, gy, zf_ - .002]) - B[:, 2] * .002, nz, tone(C.get("dtop", (.05, .05, .055))), 36 if fine else 10, a0=-20, a1=200) for dx in (.062, -.062)]
    elif gs == "three":   # speedometer in the middle, a tachometer and a clock either side
        [gauge(p, (hx + dx, gy, zf_ - .002), nz, r_, l, needle=nd, face=fc, ink=ink, fine=fine, **gk) for dx, r_, l, nd in ((0, .056, mp + [140], .05), (.112, .040, [0, 2, 4, 6, 8], .1), (-.112, .040, [12, 3, 6, 9, 12], .3))]
        [gauge(p, (hx - .20 - .060 * i, gy + .005, zf_), nz, .022, l, (200, -20), nd, fc, ink, fine=fine, **gk) for i, (l, nd) in enumerate(((["E", "", "F"], .6), (["C", "", "H"], .5)))]
    elif gs == "one": gauge(p, (hx, gy, zf_ - .002), nz, .066, mp, needle=.0, face=fc, ink=ink, fine=fine, **gk); [gauge(p, (hx + s_ * .125, gy - .005, zf_), nz, .032, l, (200, -20), nd, fc, ink, fine=fine, **gk) for s_, l, nd in ((1, ["E", "", "F"], .6), (-1, ["C", "", "H"], .5))]
    elif gs == "strip":  # a long horizontal speedometer
        B = frame(nz); c0 = np.array([hx, gy + .01, zf_ - .004]); box(p, c0, (.20, .030, .004), tone(fc), B, .002)
        if fine:
            for i in range(25): box(p, c0 + B[:, 0] * (-.18 + .015 * i) + B[:, 2] * .005 + B[:, 1] * .006, (.0006, .007 if i % 2 == 0 else .004, .0004), tone(ink), B)
            for i in range(0, 13, 2): text(p, str(i * 10), .013, c0 + B[:, 0] * (-.18 + .03 * i) + B[:, 2] * .005 - B[:, 1] * .014, B[:, 0], B[:, 1], tone(ink), .0004)
            box(p, c0 - B[:, 0] * .178 + B[:, 2] * .006, (.0012, .022, .0004), tone((.9, .2, .05)), B)
        [tube(p, [c0 + B[:, 1] * s_ * .033 - B[:, 0] * .205, c0 + B[:, 1] * s_ * .033 + B[:, 0] * .205], .004, CHR, 8) for s_ in (-1, 1)]
    elif gs == "center":  # a nickel panel in the middle of a wooden board
        c0 = np.array([0, gy, zf_]); box(p, c0, (.21, .070, .004), NICK, frame(nz), .004); [gauge(p, c0 + (dx, dy_, -.005), nz, r_, l, needle=nd, face=(.86, .83, .74), ink=(.05, .05, .05), bez=NICK, fine=fine) for dx, dy_, r_, l, nd in ((.0, 0, .050, mp[:5], .0), (.12, .0, .036, [12, 3, 6, 9], .35), (-.12, 0, .036, [0, 10, 20, 30], .4))]
    elif gs == "digital":
        B = frame(nz); c0 = np.array([hx, gy + .02, zf_ - .01]); box(p, c0, (.17, .045, .006), tone((.01, .012, .012)), B, .003); GL = look(EMIT, C.get("glow", (.05, .40, .33)))
        if fine: text(p, "88", .055, c0 + B[:, 0] * -.02 + B[:, 2] * .007, B[:, 0], B[:, 1], GL, 0); text(p, "MPH", .014, c0 + B[:, 0] * .06 + B[:, 2] * .007, B[:, 0], B[:, 1], GL, 0); [box(p, c0 + B[:, 0] * (-.145 + .010 * i) + B[:, 2] * .0075 - B[:, 1] * .032, (.0035, .005, .0003), GL if i < 21 else look(EMIT, (.8, .2, .05)), B) for i in range(30)]
    elif gs == "screen":
        B = frame(np.array([0, .25, -1.])); c0 = np.array([hx, dy + .075, zd - .07]); box(p, c0, (.155, .055, .006), tone((.012, .012, .014)), B, .004); amb = look(EMIT, C.get("glow", (.85, .62, .28)))
        if fine:
            text(p, "0", .050, c0 + B[:, 2] * .007, B[:, 0], B[:, 1], amb, 0); torus(p, c0 + B[:, 2] * .0065, B[:, 2], .042, .0009, amb, 48, 5); [torus(p, c0 + B[:, 0] * s_ * .100 + B[:, 2] * .0065, B[:, 2], .030, .0008, amb, 40, 5) for s_ in (-1, 1)]; c1 = np.array([0, dy + .01, zd - .115]); box(p, c1, (.07, .10, .006), tone((.012, .012, .014)), B, .006); [box(p, c1 + B[:, 1] * (.06 - .03 * i) + B[:, 2] * .007, (.050 - .006 * (i % 3), .0015, .0003), amb, B) for i in range(5)]
    gz = zf_ + .004
    if fine:  # radio, heater, vents, glovebox, switches
        if C.get("radio", True) and S.get("year", 1960) < 2005:   # (from 2005 the centre screen takes the radio's place)
            c0 = np.array([-.02, gy - .005, zf_ - .001]); box(p, c0, (.095, .030, .008), CHR, frame(nz), .003); box(p, c0 + (0, .008, -.008), (.055, .010, .003), look(PLAIN, (.75, .68, .5)), frame(nz), .001); [lathe(p, [(.013, 0), (.013, .014), (.010, .018), (0, .018)], c0 + (sx, 0, -.008), nz, C.get("knob", CHR), 24) for sx in (-.078, .078)]; [box(p, c0 + (-.044 + .022 * i, -.016, -.010), (.008, .005, .006), C.get("knob", CREAM), frame(nz), .001) for i in range(5)]
        c0 = np.array([-hx, gy, zf_ + .006]); prism(p, fillet([(-.17, -.055), (.17, -.055), (.17, .055), (-.17, .055)], .014, 5), c0, -Xl, Yu, .006, face, .002) if D in ("round", "flat", "pad") else None; lathe(p, [(.009, 0), (.009, .008), (0, .010)], c0 + (0, .035, -.006), nz, CHR, 16)
        for i in range(4): cyl(p, (hx + .15 - .03 * i - .22, gy - .075, zf_ + .012), (hx + .15 - .03 * i - .22, gy - .078, zf_ - .014), .008, C.get("knob", CREAM), 14, bevel=.002)
        yr_ = S.get("year", 1960)
        if yr_ >= 1968:   # the hazard switch, red triangle on its black key, above the radio
            c0 = np.array([-.02, gy + (.088 if yr_ >= 2005 else .040), zf_ - .002]); box(p, c0, (.016, .011, .008), BLK, frame(nz), .003); tri = np.array([[-.008, -.005], [.008, -.005], [0, .008]]); prism(p, tri, c0 - nz * .009, Xl, Yu, .0015, look(PLAIN, (.75, .05, .04)), 0)
        if yr_ >= 1980 and not C.get("vents", False):   # round air vents either side of the centre stack: a chrome ring, slats, a thumb wheel
            for xx in (-.17, .13):
                c0 = np.array([xx, gy + .005, zf_ + .004]); lathe(p, [(.040, 0), (.042, -.006), (.036, -.010), (.032, -.004)], c0, -nz, C.get("decor", CHR) if yr_ >= 1990 else CHR, 32); cyl(p, c0, c0 + nz * .03, .033, BLK, 24)
                for k in range(5): box(p, c0 - nz * .002 + (0, -.024 + .012 * k, 0), (.030 * np.sqrt(max(0., 1 - ((-.024 + .012 * k) / .033) ** 2)), .0012, .007), tone((.08, .08, .085)), frame(nz))
                box(p, c0 - nz * .004, (.004, .028, .003), tone((.12, .12, .13)), frame(nz)); cyl(p, c0 + (.041, -.02, 0), c0 + (.041, -.02, 0) - nz * .006, .008, tone((.12, .12, .13)), 14)
        if yr_ >= 2005:   # the centre screen over the radio, a map on it
            B_ = frame(nz); c0 = np.array([-.02, gy + .012, zf_ - .002]); box(p, c0, (.105, .062, .008), BLK, B_, .006); sc_ = c0 - nz * .0085; box(p, sc_, (.095, .053, .0006), tone((.05, .07, .09)), B_)
            for k in range(6): box(p, sc_ - nz * .0007 + B_[:, 0] * (-.08 + .032 * k) + B_[:, 1] * (.01 * np.sin(k)), (.0016, .05, .0002), tone((.20, .22, .24)), B_)
            for k in range(4): box(p, sc_ - nz * .0007 + B_[:, 1] * (-.04 + .027 * k), (.09, .0014, .0002), tone((.20, .22, .24)), B_)
            box(p, sc_ - nz * .0009 + B_[:, 0] * .01 + B_[:, 1] * -.005, (.055, .0025, .0002), tone((.15, .45, .85)), B_); ball(p, sc_ - nz * .001 + B_[:, 0] * -.01, .005, tone((.95, .30, .10)), 10, 6)
            for k in range(6): box(p, c0 + B_[:, 1] * -.072 + B_[:, 0] * (-.075 + .03 * k) - nz * .004, (.011, .006, .004), tone((.10, .10, .11)), B_, .002)
        if C.get("vents", False):
            for xx in (-w + .13, -.13, .13, w - .13):
                c0 = np.array([xx, dy + .005, zd - .098]); box(p, c0, (.052, .026, .010), DARK, frame(nz), .004); [box(p, c0 + (0, -.017 + .0085 * i, -.010), (.046, .0012, .007), BLK, frame((0, .9, -1))) for i in range(5)]
        for i, xx in enumerate((hx + .10, hx + .01, hx - .10)[(0 if C.get("clutch", True) else 1):]):  # pedals
            c0 = np.array([xx, fy + .13, zd + .10]); B = frame((0, .5, -1.)); box(p, c0, (.032 if xx > hx else .024 if i else .034, .036 if xx > hx - .05 else .070, .005), STEEL, B, .002); [box(p, c0 + B[:, 1] * d + B[:, 2] * .006, (.024, .003, .002), RUB, B) for d in (-.02, -.007, .007, .02)]; tube(p, catmull([c0 - B[:, 2] * .004, c0 + (0, .10, .05), c0 + (0, .26, .09)], 5), .006, STEEL, 8)
        # gear lever, handbrake, inside mirror
        g_ = C.get("shift", "floor")
        if g_ == "floor": b = np.array([0, fy + tun + .01, hz + .42]); lathe(p, [(.055, 0), (.045, .015), (.030, .035), (.014, .060), (.012, .070)], b, Yu, RUB, 28); t_ = b + (0, .26, -.07); tube(p, catmull([b + (0, .05, 0), b + (0, .15, -.02), t_], 6), .0055, CHR, 10); ball(p, t_ + (0, .015, 0), .021, C.get("knob", BLK), 20, 12)
        elif g_ == "column": b = np.array([hx, dy - .02, zd - .12]); tube(p, catmull([b, b + (-.08, .05, -.05), b + (-.17, .08, -.06)], 6), .005, CHR, 8); ball(p, b + (-.175, .082, -.06), .012, C.get("knob", CREAM), 14, 8)
        elif g_ == "console":
            box(p, (0, fy + tun + .03, hz + .22), (.085, .07, .42), tone(C.get("dtop", (.05, .05, .055))), None, .02); b = np.array([0, fy + tun + .10, hz + .36]); box(p, b, (.055, .003, .09), C.get("decor", ALU), None, .001); cyl(p, b, b + (0, .09, -.01), .006, CHR, 10); ball(p, b + (0, .105, -.012), (.020, .026, .030), BLK, 20, 12, .7)
        b = np.array([.10, fy + tun * .5 + .05, hz + .12]); tube(p, [b, b + (0, .10, .20)], .008, CHR, 10); cyl(p, b + (0, .10, .20), b + (0, .145, .29), .012, BLK, 14, bevel=.003)
        if "miry" in C: c0 = np.array([0, C["miry"], C["mirz"]]); ball(p, c0, (.115, .032, .012), C.get("mirlk", CHR), 28, 10, .6); box(p, c0 - (0, 0, .012), (.104, .026, .001), MIR); cyl(p, c0 + (0, .02, .005), c0 + (0, .07, .035), .006, CHR, 8)
        col = np.array(C["wheel"]); tube(p, [col + (0, -.01, .03), (col[0], dy - .14, zd + .10), (col[0], fy + .28, zd + .28)], .021, C.get("collk", BLK), 16)
    return p


# --- engine and running gear ---

def engine(kind, c, fine=True, cov=RED, block=None, L=None, flathead=False, yr=None, gb=None, cover=None):
    """v6, v8, v10, v12, w16, i6, i8, i4, flat, ev at c (the crank's middle; +Z forward). flathead: an inline side-valve engine
    (the 1920s-40s kind): a low finned head with rows of nuts and the plugs on top, no rocker cover."""
    p = Part("engine"); c = np.asarray(c, float); blk = block or metal((.30, .31, .32), .45); n = 24 if fine else 10; tb = lambda pts, r, lk, m=5: tube(p, catmull([c + np.array(q) for q in pts], m), r, lk, 10 if fine else 5)
    if kind == "ev":
        box(p, c, (.20, .12, .14), ALU, None, .02); [box(p, c + (0, .13, -.12 + .03 * i), (.19, .012, .004), ALU) for i in range(9 if fine else 2)]; box(p, c + (0, .20, .02), (.24, .055, .17), metal((.5, .5, .52), .3), None, .015); cyl(p, c + (-.30, -.03, 0), c + (.30, -.03, 0), .095, ALU, n, bevel=.01)
        for s in (-1, 0, 1): tb([(.06 * s, .24, .10), (.07 * s, .33, .16), (.10 * s, .22, .32), (.10 * s, .02, .36)], .012, tone((.90, .38, .04)))
        [box(p, c + (-.34 + .17 * i, .08, .30), (.075, .09, .085), DARK, None, .008) for i in range(5)]; return p
    # (w16: two narrow-angle banks a side read as one wide V with a short pitch, the 2000s quad-turbo kind)
    cyls = {"v6": 3, "v8": 4, "v10": 5, "v12": 6, "w16": 8, "i6": 6, "i8": 8, "i4": 4, "flat": 2}[kind]; pt = {"i8": .098, "w16": .085}.get(kind, .108); hl = pt * cyls / 2 + .02; v = kind[0] in "vw"
    modern = bool(yr) and yr >= 1990 and kind in ("v6", "v8", "v10", "v12", "w16") and fine   # coil-on-plug and an intake plenum: no leads, no distributor, no air-cleaner pot
    if v:
        prism(p, fillet([(-.15, -.12), (.15, -.12), (.22, .12), (.13, .22), (-.13, .22), (-.22, .12)], .02, 4), c - (0, 0, hl), Xl, Yu, 2 * hl, blk, .008); box(p, c + (0, -.17, 0), (.12, .06, hl * .9), STEEL, None, .02)
        for s in (-1, 1):
            B = np.stack([rot(Zf, -45 * s) @ Xl, rot(Zf, -45 * s) @ Yu, Zf], 1); h = c + B @ np.array([0, .27, 0]); box(p, h - B[:, 1] * .02, (.085, .055, hl), blk, B, .008); box(p, h + B[:, 1] * .065, (.068, .038, hl * .97), cov, B, .018)
            if fine:
                [box(p, h + B[:, 1] * .104 + B[:, 0] * (-.036 + .012 * i), (.0022, .003, hl * .82), ALU, B) for i in range(7)]; [bolt(p, h + B[:, 1] * .036 + B[:, 0] * sx * .074 + Zf * z, B[:, 1], .006, STEEL) for sx in (-1, 1) for z in np.linspace(-hl * .88, hl * .88, 5)]
                for i in range(cyls):
                    z = -hl + pt * (i + .5) + .02; o = c + (0, 0, z); q = lambda a, b: h - c + B @ np.array([a * s, b, 0]) + (0, 0, z); tb([q(.10, -.04), q(.15, -.06), (s * .30, .00, z * .6), (s * .26, -.12, -hl * .3 + z * .2), (s * .24, -.20, -hl - .02)], .019, k_ex if (k_ex := metal((.55, .53, .50), .35)) else STEEL); w0 = q(.06, .03); cyl(p, c + w0, c + w0 + B[:, 0] * s * .05, .010, RUB, 10); (None if modern else tb([w0 + B[:, 0] * s * .05, w0 + B[:, 0] * s * .09 + (0, .06, 0), (s * .10, .36, -hl * .5 + z * .3), (0, .33, -hl - .03)], .0042, tone((.75, .10, .05))))
        box(p, c + (0, .27, 0), (.13, .05, hl * .82), ALU, None, .012)
        if kind == "v12" and not modern:   # six twin-choke carburettors down the valley, each pair of chokes on a polished trumpet
            for k in range(6):
                zc = -hl + hl * (k + .5) / 3; box(p, c + (0, .335, zc), (.050, .030, .045), ALU, None, .006)
                for sx in (-.024, .024):
                    o = c + (sx, .365, zc); lathe(p, [(.017, 0), (.017, .030), (.020, .045), (.026, .052), (.027, .056), (.022, .056)], o, Yu, CHR, 24 if fine else 8)
                    if fine: cyl(p, o + (0, .002, 0), o + (0, .006, 0), .016, BLK, 16)
            if fine: [tube(p, [c + (s * .05, .34, -hl * .9), c + (s * .05, .34, hl * .9)], .004, STEEL, 8) for s in (-1, 1)]   # the throttle linkage rods
        elif not modern:
            box(p, c + (0, .345, 0), (.085, .035, .09), ALU, None, .008); lathe(p, [(.0, 0), (.165, 0), (.172, .006), (.172, .014), (.165, .018), (.163, .058), (.170, .062), (.170, .072), (.150, .078), (.05, .082), (.045, .076), (0, .076)][::-1], c + (0, .385, 0), Yu, CHR, 72 if fine else 16)
            if fine: lathe(p, [(.166, .018), (.166, .058)], c + (0, .385, 0), Yu, tone((.70, .55, .32)), 72); lathe(p, [(.010, .076), (.010, .092), (0, .094)], c + (0, .385, 0), Yu, CHR, 6)
        if not modern: cyl(p, c + (0, .24, -hl - .05), c + (0, .36, -hl - .05), .045, BLK, n, bevel=.006)
    elif kind == "flat":
        box(p, c, (.14, .14, hl), blk, None, .02); [box(p, c + (s * .22, 0, 0), (.09, .09, hl), ALU, None, .01) for s in (-1, 1)]; [box(p, c + (s * .13 + s * .013 * i, 0, 0), (.003, .11, hl), ALU) for s in (-1, 1) for i in range(12 if fine else 3)]; box(p, c + (0, .20, 0), (.16, .07, .06), BLK, None, .02); lathe(p, [(.12, 0), (.12, .05), (0, .05)], c + (0, .10, -hl - .06), Zf, BLK, n)
    else:
        box(p, c + (0, .06, 0), (.10, .17, hl), blk, None, .012); box(p, c + (0, -.15, 0), (.115, .055, hl), STEEL, None, .02)
        if flathead:   # the valves sit in the block beside the bores: only a flat cast head on top, finned, bolted down in rows
            hd = cov if cov is not RED else blk; box(p, c + (0, .262, 0), (.112, .035, hl), hd, None, .010)
            if fine:
                [box(p, c + (0, .300, -hl + .03 + i * (2 * hl - .06) / 15), (.085, .007, .0035), hd, None, .002) for i in range(16)]
                [lathe(p, [(.0085, 0), (.0085, .010), (.006, .013), (0, .013)], c + (sx, .297, z), Yu, STEEL, 6) for sx in (-.095, .095, -.035, .035) for z in np.linspace(-hl + .04, hl - .04, cyls + 1)]
                box(p, c + (.122, .14, 0), (.018, .045, hl * .92), metal((.45, .43, .40), .42), None, .008)   # the valve-chest cover on the block's side
        else: box(p, c + (0, .265, 0), (.10, .038, hl), blk, None, .008); box(p, c + (0, .335, 0), (.070, .034, hl * .97), cov, None, .016)
        box(p, c + (.17, .20, 0), (.035, .032, hl * .85), ALU, None, .014)
        for i in range(cyls if fine else 2):
            z = -hl + pt * (i + .5) + .02; my = -.07 if flathead else 0; tb([(-.10, .22 + my, z), (-.16, .20 + my, z), (-.21, .08 + my * .5, z * .75), (-.22, -.08, -hl * .4 + z * .2)], .021, metal((.45, .43, .40), .42)); cyl(p, c + (.10, .21 + my, z), c + (.15, .20 + my, z), .018, ALU, 12)
            if flathead: cyl(p, c + (.06, .296, z), c + (.06, .335, z), .008, WHT, 10); tb([(.06, .335, z), (.07, .37, z), (.11, .36, z * .7), (.15, .30, 0)], .004, BLK)
            else:
                cyl(p, c + (.09, .28, z), c + (.105, .33, z), .008, WHT, 10); tb([(.105, .33, z), (.12, .40, z), (.07, .42, z * .7), (.02, .40, 0)], .004, BLK)
                if i < cyls - 1: lathe(p, [(.006, 0), (.006, .010), (0, .012)], c + (0, .367, z + pt / 2), Yu, CHR, 6)
        for i in range({"i6": 3, "i8": 2, "i4": 2}[kind]): z = (i - ({"i6": 3, "i8": 2, "i4": 2}[kind] - 1) / 2) * .17; cyl(p, c + (.205, .20, z), c + (.27, .20, z), .030, ALU, n, bevel=.004); lathe(p, [(.028, 0), (.034, .02), (.045, .045), (.049, .047), (.045, .049), (.030, .02)], c + (.27, .20, z), Xl, ALU, n)
        cyl(p, c + (0, .37, 0), c + (0, .43, 0), .035, BLK, n, bevel=.005)
    # pulleys, belt, fan, alternator, gearbox
    f = c + (0, 0, hl + .012); [lathe(p, [(0, 0), (r, 0), (r, .008), (r - .010, .013), (r, .018), (r, .026), (r * .5, .026), (r * .4, .012), (0, .012)][::-1], f + np.array([x, y, 0]), Zf, k, n) for x, y, r, k in ((0, -.08, .080, STEEL), (0, .12, .065, STEEL), (.17, .15, .036, STEEL))]
    cyl(p, f + (.17, .15, -.02), f + (.17, .15, -.17), .062, ALU, n, bevel=.012)
    if fine:
        an = np.linspace(0, 2 * np.pi, 41)[:-1]; pts = np.array([(0 + .078 * np.cos(a), -.08 + .078 * np.sin(a)) for a in np.linspace(-np.pi * .95, 0, 12)] + [(.17 + .036 * np.cos(a), .15 + .036 * np.sin(a)) for a in np.linspace(-.3, 1.9, 10)] + [(.065 * np.cos(a), .12 + .065 * np.sin(a)) for a in np.linspace(1.9, 3.2, 8)]); tube(p, f + np.c_[pts, np.full(len(pts), .013)], .005, RUB, 6, closed=True)
        for i in range(0 if yr and yr >= 1985 else 5):   # from the mid-1980s the fan is electric, on the radiator, not on the water pump
            a = 2 * np.pi * i / 5; d = np.array([np.cos(a), np.sin(a), 0]); e = np.array([-np.sin(a), np.cos(a), 0]); q = f + (0, .12, .07); loft(p, [np.array([q + d * r - e * w_ - Zf * .012, q + d * r + e * w_ + Zf * .012, q + d * r + e * w_ + Zf * .014, q + d * r - e * w_ - Zf * .010]) for r, w_ in ((.03, .018), (.09, .034), (.19, .046), (.20, .035))], STEEL, cap0=True, cap1=True)
        cyl(p, f + (0, .12, .02), f + (0, .12, .09), .032, STEEL, 20, bevel=.004); tb([(.05, .20, hl), (.09, .28, hl + .06), (.12, .30, hl + .16), (.12, .30, hl + .24)], .022, RUB2); tb([(-.05, -.02, hl), (-.12, -.08, hl + .08), (-.15, -.10, hl + .22)], .022, RUB2)
    lathe(p, [(.0, 0), (.19, 0), (.19, -.04), (.13, -.16), (.10, -.20), (.10, -.44), (.07, -.48), (.05, -.60), (0, -.60)][::-1], c + (0, -.02, -hl), Zf, gb or ALU, n)
    p.ncore = len(p.ch)   # the bay kit keeps its parts clear of the engine's own block, not of the dressing on it
    if fine and yr:
        import dress; dress.engine(p, kind, c, hl, cyls, pt, yr, flathead, modern, cover)
    return p


def running(S, fine=True, half=True):
    """Frame, axles, springs, shafts, tank and exhaust."""
    p = Part("chassis"); zf, zr, R = S["zf"], S["zr"], S["R"]; tf, tr = S["trf"], S["trr"]; fx = S.get("frx", .40); fy = S.get("fry", R + .02); L2 = S["L"] / 2; n = 14 if fine else 6; kind = S.get("susp", "leaf"); H = Part()
    yb = S["clr"]; zz = np.array([L2 - .22, zf + .35, zf, zf - .45, zr + .55, zr, zr - .30, -L2 + .25]); yy = np.array([fy, fy, fy + .05, yb + .055, yb + .055, fy + .06, fy + .02, fy + .02]); xx = np.array([fx * .9, fx * .88, fx * .86, fx * 1.1, fx * 1.15, fx * .95, fx, fx])
    zi = np.linspace(zz[0], zz[-1], 48 if fine else 14); q = np.c_[pch(zz, xx)(zi), pch(zz, yy)(zi), zi]; q = q[(q[:, 2] < L2 - S.get("railf", .22)) & (q[:, 2] > -L2 + S.get("railr", .25))]; loft(H, [np.array([c + (a, b, 0) for a, b in ((-.03, -.045), (.03, -.045), (.03, .045), (-.03, .045))]) for c in q], IRON, cap0=True, cap1=True)
    if fine: [torus(H, q[i] + (.031, 0, 0), Xl, .016, .002, IRON, 20, 6) for i in range(3, len(q) - 3, 4)]
    if kind == "leaf":
        for z, tk in ((zr, tr),) + (((zf, tf),) if S.get("beam") else ()):
            for k in range(6 if fine else 2): l = .62 - .085 * k; zc = np.linspace(-l, l, 13); pp = np.c_[np.full(13, fx + .06), R - .07 - .010 * k + .11 * (zc / .62) ** 2, z + zc]; loft(H, [np.array([c + (a, b, 0) for a, b in ((-.027, -.0042), (.027, -.0042), (.027, .0042), (-.027, .0042))]) for c in pp], STEEL, cap0=True, cap1=True)
            [box(H, (fx + .06, R - .08, z + d), (.034, .050, .006), STEEL, None, .002) for d in (-.05, .05)] if fine else None
    else: a = np.linspace(0, 2 * np.pi * 6, 90 if fine else 24); tube(H, np.c_[fx + .02 + .055 * np.cos(a), R + .02 + .22 * a / a[-1], zr + .055 * np.sin(a)], .0075, S.get("sprk", BLK), 8); box(H, (fx + .02, R - .02, zr + .24), (.022, .022, .26), IRON, None, .006)
    cyl(H, (0, R, zr), (tr / 2 - S.get("twr", S["tw"]) / 2 - .01, R, zr), .040, IRON, n); cyl(H, (fx - .06, R - .05, zr - .10), (fx - .12, R + .30, zr - .16), .026, S.get("shock", GREY), n, bevel=.006)
    if S.get("beam"): tube(H, catmull([(0, R - .09, zf), (.30, R - .09, zf), (tf / 2 - .14, R - .02, zf), (tf / 2 - .10, R, zf)], 5), .028, IRON, 8, flat=.7)
    else:
        for y, l in ((R - .08, .20), (R + .10, .13)): [tube(H, [(tf / 2 - S["tw"] / 2 - .025, y, zf), (tf / 2 - .16 - l, y + .01, zf + s * .13)], .017, IRON, n) for s in (-1, 1)]
        a = np.linspace(0, 2 * np.pi * 6, 90 if fine else 24); tube(H, np.c_[tf / 2 - .25 + .05 * np.cos(a), R - .06 + .26 * a / a[-1], zf + .05 * np.sin(a)], .0075, S.get("sprk", BLK), 8); cyl(H, (tf / 2 - .25, R - .08, zf), (tf / 2 - .25, R + .22, zf), .022, S.get("shock", GREY), n)
    cyl(H, (tf / 2 - S["tw"] / 2 - .04, R - .02, zf - .11), (.08, R - .04, zf - .15), .010, STEEL, n)   # tie rod: its outer end sits at the knuckle, inside the wheel's sweep
    ex = S.get("exhaust", {"x": .42, "y": yb + .03, "r": .028, "tips": 1}); ev = ex is None
    if not ev:
        H0, H = H, Part("exhaust")  # the exhaust is its own piece: it hangs on rubber and shakes with the engine
        e = [(.24, yb + .10, zf - .55), (.22, yb + .06, zf - .95), (.26, yb + .06, (zf + zr) / 2), (.27, yb + .07, zr + .45), (.27, R + .11, zr + .05), (ex["x"] * .95, yb + .12, zr - .45), (ex["x"], ex["y"], -L2 + .22)]; S["_exhaust_pivot"] = [0.0, float(yb + .10), float(zf - .55)]; tube(H, catmull(e, 6), .024, metal((.36, .34, .32), .45), 12 if fine else 6); mz = (zf + zr) / 2 - .10; ball(H, (.27, yb + .075, mz), (.115, .058, .30), metal((.40, .39, .38), .42), 24 if fine else 10, 12 if fine else 6, .7)
        if ex.get("tips", 1): tz = ex.get("z", -L2 + .14); [lathe(H, [(ex["r"] - .004, .20), (ex["r"] - .004, .004), (ex["r"], 0), (ex["r"] + .004, .004), (ex["r"] + .003, .22)], (ex["x"] + (i - (ex["tips"] - 1) / 2) * ex["r"] * 2.5, ex["y"], tz), Zf, ex.get("lk", CHR), 28 if fine else 10) for i in range(ex["tips"])]
    if not ev:
        for z_ in (zr - .45, (zf + zr) / 2 - .5) if fine else ():  # rubber hangers from the floor
            for x_ in (.27,): cyl(H, (x_, yb + .10, z_), (x_, yb + .20, z_), .008, RUB, 8); torus(H, (x_, yb + .15, z_), Xl, .018, .006, RUB, 16, 6)
        H.both(); S["_exhaust"] = H; H = H0
    H.both(); p.ext(H); [box(p, (0, y, z), (fx, .035, .03), IRON, None, .006) for y, z in ((fy, L2 - .30 - S.get("railf", .22) + .22), (yb + .06, zf - .55), (yb + .06, zr + .60), (fy + .02, -L2 + .30))]
    if not S.get("fwd") and not ev: cyl(p, (0, R - .02, zf - .85), (0, R + .01, zr + .14), .036, IRON, n * 2); ball(p, (0, R, zr), (.13, .125, .14), IRON, 28 if fine else 10, 14 if fine else 6); lathe(p, [(.105, 0), (.110, .006), (.09, .022), (0, .03)], (0, R, zr - .12), -Zf, IRON, n * 2)
    if not ev: tk = np.array([0, max(yb + .15, S.get("_tank", 0)), zr - .62 if L2 + zr > .95 else zr + .5]); box(p, tk, (.36, .09, .22), metal((.33, .33, .34), .5), None, .03); [box(p, tk + (s * .2, -.092, 0), (.02, .004, .24), IRON) for s in (-1, 1)]
    return p
