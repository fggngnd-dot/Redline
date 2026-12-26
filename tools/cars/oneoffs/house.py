"""A lived-in motorhome body (spec key "house"), round 2 of the detail raise: the 1970s living space as people kept
it, built to the measurements of the period coaches (a dinette that makes a bed, a galley with a three-burner hob
over a gas oven, a twin sink, an upright gas/electric fridge, a wet bath, a rear bed).

  soft things:  cushions are pillowed (rounded, crowned) with piping round their top and bottom edges, a plaid
                weave on the seats and buttoned backs; the mattress, blanket, sheets and pillows; curtains.
  hard things:  cabinet doors with a veneer grain, raised panels, chrome pulls and barrel hinges; laminate tops with
                a speckle and aluminium edge trim; a hob with grates and knobs; an oven with a window and handle.
  living:       plates in a rack, mugs on hooks, a kettle on the hob, a pan, a fruit bowl, magazines and a map on the
                table, a radio, books on the bedside shelf, towels on rails, a jacket on a hook, slippers, a rug.
  bath:         pale laminate walls, a bright vanity lamp, a mirror cabinet, a white moulded shower tray and toilet.
  opening:      every cabinet door, drawer, the fridge and freezer doors, the oven door, the bath door and the
                wardrobe doors are separate pieces with their hinges (fits(): name, pivot, axis, degrees or slide)
                so the game can open them one by one.

house(c, M) adds the fixed shell to the body and returns the pieces; open_pose(pieces, share) turns them open.
"""
import numpy as np
from parts import *
from dress import _curtain

CARP = tone((.36, .20, .08)); LINO = tone((.74, .68, .52)); LINO2 = tone((.47, .31, .14)); VEN = tone((.46, .29, .13)); VEN2 = tone((.36, .21, .09))
CEIL = tone((.88, .85, .77)); VINYL_ = tone((.82, .76, .62)); CABC = (.55, .36, .17); TOPC = (.88, .82, .62); WALLB = tone((.93, .91, .85))
PULL = metal((.82, .82, .84), .12); HINGE = metal((.70, .70, .72), .20)


# --- soft things ------------------------------------------------------------------------------------------------

def _plaid(P, base, a=(.92, .82, .62), b=(.30, .15, .06), pitch=.09):
    """A 1970s plaid: two crossing sets of bands (a light and a dark) over the base colour, by world position."""
    u, v = P[:, 0] / pitch, P[:, 2] / pitch
    band = lambda t, w: (np.abs(((t % 1) + 1) % 1 - .5) < w).astype(float)
    c = np.tile(np.asarray(base, float), (len(P), 1))
    for (t, w, col, k) in ((u, .08, a, .55), (v, .08, a, .55), (u + .5, .04, b, .7), (v + .5, .04, b, .7), (u * 3, .06, b, .25), (v * 3, .06, b, .25)):
        m = band(t, w)[:, None] * k; c = c * (1 - m) + np.asarray(col) * m
    return c


def cushion(p, c, half, B=None, base=(.72, .42, .14), plaid=True, pipe=(.42, .22, .08), crown=.014, tufts=0, e=.22, n=(64, 30)):
    """A pillowed cushion: a superellipsoid (boxy with soft round edges) crowned on its face, piping round the edge
    of its face and back, a plaid weave, optional buttons (tufts: rows) pulled into the face."""
    B = np.eye(3) if B is None else B; c = np.asarray(c, float); h = np.asarray(half, float)
    nu, nv = n; th = np.linspace(-np.pi, np.pi, nu + 1)[:-1]; ph = np.linspace(-np.pi / 2, np.pi / 2, nv + 1)
    sp = lambda x, k: np.sign(x) * np.abs(x) ** k
    T_, P_ = np.meshgrid(th, ph, indexing="ij")
    x = sp(np.cos(P_), e) * sp(np.cos(T_), e); y = sp(np.sin(P_), e); z = sp(np.cos(P_), e) * sp(np.sin(T_), e)
    y = y + (y > 0) * crown / h[1] * (1 - x * x) * (1 - z * z)   # the face rises in the middle
    L = np.stack([x * h[0], y * h[1], z * h[2]], -1)
    if tufts:   # buttons pull the face in
        for i in range(tufts):
            for j in range(3):
                bx, bz = (-.5 + j * .5) * h[0], (-.6 + 1.2 * (i + .5) / tufts) * h[2]
                d2 = ((L[..., 0] - bx) ** 2 + (L[..., 2] - bz) ** 2) / (.035 ** 2); L[..., 1] -= (y > .5) * .006 * np.exp(-d2)
    W = c + L.reshape(-1, 3) @ B.T
    idx = np.arange(nu * (nv + 1)).reshape(nu, nv + 1); a = idx[:, :-1]; b_ = np.roll(idx, -1, 0)[:, :-1]; d = np.roll(idx, -1, 0)[:, 1:]; f = idx[:, 1:]
    T = np.r_[np.stack([a.ravel(), b_.ravel(), d.ravel()], 1), np.stack([a.ravel(), d.ravel(), f.ravel()], 1)]
    p.add(W, T, look(PLAIN, tuple(base), .06), 80.0)
    if plaid:
        # the woven face: a fine grid over the crowned face inside the piping, coloured by the plaid
        gu, gz = np.meshgrid(np.linspace(-1, 1, 48), np.linspace(-1, 1, 48), indexing="ij"); fx, fz = gu * (h[0] - .016), gz * (h[2] - .016)
        xx, zz = fx / h[0], fz / h[2]
        def face_y(xx, zz):
            # where the superellipsoid's face is at (xx, zz): solve |x|^(2/e) + |y|^(2/e) + ... ~ 1 in the face's middle
            q = np.clip(1 - np.abs(xx) ** (2 / e) - np.abs(zz) ** (2 / e), 0, 1) ** (e / 2)
            return q * h[1] + q * crown * (1 - xx * xx) * (1 - zz * zz)
        fy = face_y(xx, zz) + .0012
        if tufts:
            for i in range(tufts):
                for j in range(3):
                    bx, bz = (-.5 + j * .5) * h[0], (-.6 + 1.2 * (i + .5) / tufts) * h[2]
                    fy = fy - .006 * np.exp(-((fx - bx) ** 2 + (fz - bz) ** 2) / (.035 ** 2))
        G = c + np.stack([fx, fy, fz], -1).reshape(-1, 3) @ B.T
        k = np.arange(48 * 48).reshape(48, 48); a_, b2, d2, f2 = k[:-1, :-1].ravel(), k[1:, :-1].ravel(), k[1:, 1:].ravel(), k[:-1, 1:].ravel()
        GT = np.r_[np.stack([a_, b2, d2], 1), np.stack([a_, d2, f2], 1)]
        if np.dot(np.cross(G[b2[0]] - G[a_[0]], G[d2[0]] - G[a_[0]]), B[:, 1]) < 0: GT = GT[:, ::-1]
        p.add(G, GT, look(PLAIN, (1, 1, 1), .06), 80.0, _plaid(np.stack([fx, np.zeros_like(fx), fz], -1).reshape(-1, 3), base))
    # piping: a cord round the face's edge and the back's edge (where the sides turn)
    yv = sp(np.sin(ph), e)
    for yy in (.86, -.86):
        k = int(np.clip(np.argmin(np.abs(yv - yy)), 1, nv - 1)); ring = W.reshape(nu, nv + 1, 3)[:, k]
        nrm = unit(ring - (c + B[:, 1] * h[1] * yy)); tube(p, ring + nrm * .003, .0045, tone(pipe), 6, closed=True)
    if tufts:
        for i in range(tufts):
            for j in range(3):
                bx, bz = (-.5 + j * .5) * h[0], (-.6 + 1.2 * (i + .5) / tufts) * h[2]
                q = c + B @ np.array([bx, h[1] + crown * (1 - (bx / h[0]) ** 2) * (1 - (bz / h[2]) ** 2) - .006, bz]); ball(p, q, .009, tone(pipe), 10, 6)


def _drape(p, a, b, depth, folds, lk, sag=.0, bands=None):
    """Soft cloth hung from a to b (a towel, a blanket edge): a wavy sheet with folds. bands=(base, [(f0, f1, colour)])
    weaves stripes across it (f = share of the drop) and gives it a rolled hem and a terry ridge every centimetre."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    t = np.linspace(0, 1, folds * 4 + 1); w = np.sin(t * folds * 2 * np.pi) * .006
    top = a + (b - a) * t[:, None]; ks = np.linspace(0, 1, 6 if bands is None else 25)
    R = [top + np.array([0, -depth * k, 0]) + np.outer(w, [0, 0, 1]) * (1 + k) for k in ks]
    P = np.concatenate(R); m = len(t); T = []
    for r in range(len(ks) - 1):
        for i in range(m - 1): q = r * m + i; T += [(q, q + 1, q + m + 1), (q, q + m + 1, q + m)]
    T = np.array(T); col = None
    if bands is not None:
        base, stripes = bands; kk = np.repeat(ks, m); col = np.tile(np.asarray(base, float), (len(P), 1))
        for f0, f1, cc in stripes: col[(kk >= f0) & (kk <= f1)] = cc
        col = col * (1 + .05 * np.sin(kk * depth * 2 * np.pi / .01))[:, None]   # the terry's ridges
    p.add(P, T, lk, 80.0, col); p.add(P + np.array([.002, 0, 0]), T[:, ::-1], lk, 80.0, col)
    if bands is not None:   # the rolled hems top and bottom
        for row in (R[0], R[-1]): tube(p, row + np.array([.001, 0, 0]), .0025, lk, 6, col=np.tile(np.asarray(bands[0], float) * .92, (len(row), 1)))


def _magazine(p, c, ang, size, cover, picture, seed, lean=0.0):
    """A magazine lying open-side down: cover colour, a white masthead with its title in lines, a picture block, cover
    lines down one side, a spine and the page block showing on three edges."""
    rs = np.random.RandomState(seed); c = np.asarray(c, float); hx, hz = size
    tz = np.array([np.sin(ang), 0, np.cos(ang)]); up = unit(np.array([0, 1, lean])); tx = unit(np.cross(up, tz)); tz = np.cross(tx, up)
    B = np.stack([tx, up, tz], 1)
    box(p, c, (hx, .0016, hz), tone((.93, .92, .88)), B, .0008)   # the page block
    box(p, c + up * .0017, (hx, .0003, hz), tone(cover), B, 0)   # the cover
    box(p, c + up * .0021 + tz * (hz - .030), (hx - .008, .0002, .022), tone((.96, .95, .92)), B, 0)   # masthead band
    for k in range(rs.randint(5, 8)): box(p, c + up * .0024 + tz * (hz - .030) + tx * (-hx + .02 + .025 * k), (.010, .0002, .013), tone(cover), B, 0)   # its title letters
    box(p, c + up * .0022 + tz * -.010 + tx * .018, (hx - .030, .0002, hz - .075), tone(picture), B, 0)   # the cover picture
    box(p, c + up * .0024 + tz * -.010 + tx * .030, (hx * .35, .0002, hz * .35), tone(tuple(np.clip(np.asarray(picture) * 1.5 + .1, 0, 1))), B, 0)
    for k in range(4): box(p, c + up * .0024 + tx * (-hx + .016) + tz * (hz * .30 - .05 * k), (.010, .0002, .016 - .003 * k), tone((.98, .97, .94)), B, 0)   # cover lines
    box(p, c + up * .0021 + tz * (-hz + .012) + tx * (hx - .03), (.022, .0002, .008), tone((.98, .97, .94)), B, 0)   # the price box
    cyl(p, c - tx * hx - up * .0002 - tz * hz, c - tx * hx - up * .0002 + tz * hz, .0021, tone(cover), 6)   # the spine


def _fruit(p, o, kind, col, seed):
    """One piece of fruit with its own shape: an apple (dimpled top and a stalk), an orange (pitted peel, a navel), a
    pear, or a banana (a curved, faceted finger with dark tips)."""
    rs = np.random.RandomState(seed); o = np.asarray(o, float); col = np.asarray(col, float)
    def shade(n, a=.10): return np.clip(col * (1 + rs.uniform(-a, a, (n, 1))), 0, 1)
    if kind == "apple":
        pr = [(0, .002), (.012, 0), (.030, .008), (.037, .025), (.034, .048), (.020, .058), (.008, .054), (0, .050)]
        lathe(p, pr, o, Yu, tone(tuple(col)), 20, 60, col=shade(len(pr) * 20, .18))
        tube(p, [o + (0, .050, 0), o + (.003, .062, .002), o + (.006, .068, .003)], .0018, tone((.30, .20, .08)), 5)
    elif kind == "pear":
        pr = [(0, .002), (.016, 0), (.034, .016), (.032, .040), (.020, .060), (.016, .078), (.008, .088), (0, .090)]
        lathe(p, pr, o, Yu, tone(tuple(col)), 20, 60, col=shade(len(pr) * 20, .14))
        tube(p, [o + (0, .088, 0), o + (.004, .102, 0)], .0018, tone((.30, .20, .08)), 5)
    elif kind == "orange":
        q = Part("q"); ball(q, o + (0, .036, 0), (.038, .035, .038), tone(tuple(col)), 22, 14)
        for P, N, C, M, U, T in q.ch:
            P = P + N * (.0009 * np.sin(P[:, 0] * 900) * np.sin(P[:, 1] * 870) * np.sin(P[:, 2] * 910))[:, None]   # the pitted peel
            p.add(P, T, tone(tuple(col)), 60, shade(len(P), .06))
        ball(p, o + (0, .071, 0), .004, tone(tuple(col * .7)), 8, 5)
    elif kind == "banana":
        a = rs.uniform(0, np.pi); d = np.array([np.cos(a), 0, np.sin(a)])
        pts = [o + d * s_ + np.array([0, .022 + .09 * (s_ / .09) ** 2 * .35, 0]) for s_ in np.linspace(-.09, .09, 11)]
        r = .017 * np.sin(np.linspace(.25, np.pi - .25, 11)) + .003
        tube(p, pts, r, tone(tuple(col)), 5, crease=25)
        for e in (pts[0], pts[-1]): ball(p, e, .004, tone((.25, .18, .06)), 6, 4)


# --- hard things ------------------------------------------------------------------------------------------------

def _grain(p, c, half, B, base, seed, streaks=9):
    """Veneer grain: thin wavy streaks a shade darker or lighter, lying on the panel's face."""
    rs = np.random.RandomState(seed); c = np.asarray(c, float)
    for k in range(streaks):
        v0 = rs.uniform(-half[1], half[1]); amp = rs.uniform(.002, .010); ph = rs.uniform(0, 6.28); fr = rs.uniform(4, 11)
        u = np.linspace(-half[0], half[0], 14); v = v0 + amp * np.sin(u * fr + ph); v = np.clip(v, -half[1] + .003, half[1] - .003)
        pts = c + np.outer(u, B[:, 0]) + np.outer(v, B[:, 1]) + B[:, 2] * (half[2] + .0003)
        tube(p, pts, rs.uniform(.0008, .0018), tone(tuple(np.clip(np.asarray(base) * rs.uniform(.72, 1.18), 0, 1))), 4, flat=.15)


def _panel(p, c, half, B, base, seed, raised=True):
    lk = tone(base); box(p, c, half, lk, B, .003)
    if raised: box(p, np.asarray(c) + B[:, 2] * (half[2] + .0012), (half[0] - .035, half[1] - .035, .0015), tone(tuple(np.asarray(base) * 1.04)), B, .002)
    _grain(p, np.asarray(c) + B[:, 2] * (.0027 if raised else 0), (half[0] - .04, half[1] - .04, half[2]), B, base, seed)


class Fits:
    """The opening pieces: each a Part with how it moves."""
    def __init__(self): self.items = []
    def add(self, name, part, pivot, axis, deg=0., slide=None):
        self.items.append(dict(name=name, part=part, pivot=np.asarray(pivot, float), axis=unit(np.asarray(axis, float)), deg=deg, slide=None if slide is None else np.asarray(slide, float)))


def _cab_doors(F, tag, x, y0, y1, z0, z1, base, n, face, seed, louvre=False, drawer=False, hinge_side=None):
    """A row of n doors (or drawer fronts) on the plane x, facing face (+1/-1 in x): each a separate piece with its
    veneer, a chrome pull and two barrel hinges (doors) or a slide (drawers)."""
    zs = np.linspace(z0, z1, n + 1); B = np.stack([Zf, Yu, Xl * face], 1)
    for i, (a_, b_) in enumerate(zip(zs[:-1], zs[1:])):
        zm, hz = (a_ + b_) / 2, abs(b_ - a_) / 2 - .004; ym, hy = (y0 + y1) / 2, (y1 - y0) / 2 - .004; q = Part("q")
        o = np.array([x + face * .009, ym, zm])
        if louvre:
            box(q, o, (.009, hy, hz), tone(base), None, .003)
            for yy in np.arange(y0 + .05, y1 - .04, .035): box(q, (x + face * .019, yy, zm), (.003, .006, hz - .03), tone(tuple(np.asarray(base) * .9)), frame(np.array([face, -.6, 0])), .001)
        else: _panel(q, o, (hz, hy, .009), B, base, seed + i)
        side = (1 if i % 2 else -1) if hinge_side is None else hinge_side   # pairs open away from each other
        zp = zm + side * hz   # the hinge edge
        if drawer:
            cyl(q, (x + face * .020, ym, zm - .05), (x + face * .020, ym, zm + .05), .006, PULL, 10)
            for zz in (zm - .05, zm + .05): cyl(q, (x + face * .018, ym, zz), (x + face * .030, ym, zz), .005, PULL, 8)
            F.add("%s_drawer%d" % (tag, i), q, o, Xl, slide=Xl * face * min(.35, hz * 1.6))
        else:
            yh = ym + hy * .55 if y0 < 1.8 else y0 + .06; zh = zm - side * (hz - .04)
            box(q, (x + face * .022, yh, zh), (.006, .035, .006), PULL, None, .003)   # the pull
            for yy in (ym - hy + .06, ym + hy - .06): cyl(q, (x + face * .019, yy - .025, zp), (x + face * .019, yy + .025, zp), .005, HINGE, 10)
            F.add("%s_door%d" % (tag, i), q, (x + face * .019, ym, zp), Yu, deg=-side * face * 100)


# --- the room ---------------------------------------------------------------------------------------------------

def house(c, M):
    H = c.S.get("house")
    if c.lod != 0 or not H: return None
    B = M["body"]; p = Part("house"); F = Fits(); x1 = H["wall"]; fy = H["floor"]; yc = H["ceil"]; zf_, zb = H["front"], H["back"]; tub = H["tub"]
    TOP = tone(TOPC); CAB = tone(CABC); CUR = tone((.78, .52, .20)); VAL = tone((.42, .24, .10)); L = H["layout"]
    # floor: carpet off the tubs, a linoleum check through the galley and entry, a braided rug by the dinette
    for z0, z1, xa in ((zf_, tub[1], x1), (tub[1], tub[2], tub[0] - .01), (tub[2], zb, x1)):
        box(p, (0, fy + .006, (z0 + z1) / 2), (xa, .006, abs(z1 - z0) / 2), CARP, None, .002)
    for i, zz in enumerate(np.arange(zf_ - .15, -.45, -.15)):
        for j, xx in enumerate(np.arange(-x1 + .075, -.45, .15)): box(p, (xx, fy + .0125, zz), (.074, .0006, .074), LINO if (i + j) % 2 else LINO2, None, 0)
    for k, r in enumerate(np.arange(.06, .44, .03)): torus(p, (.25, fy + .016, .30), Yu, r, .012, tone(((.62, .30, .10), (.80, .66, .38), (.35, .18, .08))[k % 3]), 48, 5)
    # walls: grained veneer below the window line, pale vinyl above, an oak chair rail; the ceiling and its battens
    for sg in (-1, 1):
        box(p, (sg * (x1 + .003), (fy + 1.75) / 2, (zf_ + zb) / 2), (.003, (1.75 - fy) / 2, abs(zf_ - zb) / 2), VEN, None, 0)
        for zz in np.arange(zb + .1, zf_, .20): box(p, (sg * (x1 - .0005), (fy + 1.75) / 2, zz), (.001, (1.75 - fy) / 2, .003), VEN2, None, 0)
        for k, z0 in enumerate(np.arange(zb, zf_ - .1, .20)): _grain(p, (sg * (x1 - .0005), (fy + 1.75) / 2, z0 + .10), (.09, (1.75 - fy) / 2 - .02, 0), np.stack([Zf, Yu, -Xl * sg], 1), (.46, .29, .13), 50 + k + (sg > 0) * 40, 5)
        # the vinyl above the chair rail, with the side windows left open (their reveals close the gap to the outer skin)
        wins = sorted((zm - hz, zm + hz, y0, y1) for s2, zm, hz, y0, y1 in H.get("windows", ()) if s2 == sg)
        for ya, yb in ((1.75, min([w[2] for w in wins] or [yc])), (max([w[3] for w in wins] or [yc]), yc)):
            if yb > ya: box(p, (sg * (x1 + .003), (ya + yb) / 2, (zf_ + zb) / 2), (.003, (yb - ya) / 2, abs(zf_ - zb) / 2), VINYL_, None, 0)
        if wins:
            y0w, y1w = wins[0][2], wins[0][3]; edges = [zb] + [v for w in wins for v in w[:2]] + [zf_]
            for za, zz_ in zip(edges[::2], edges[1::2]):
                if zz_ > za: box(p, (sg * (x1 + .003), (y0w + y1w) / 2, (za + zz_) / 2), (.003, (y1w - y0w) / 2, (zz_ - za) / 2), VINYL_, None, 0)
            sk = H.get("skin", x1 + .06)
            for z0w, z1w, ya, yb in wins:   # the reveal round each window: wall to outer skin
                zm = (z0w + z1w) / 2; hz = (z1w - z0w) / 2; xm = sg * (x1 + sk) / 2; hx = (sk - x1) / 2 + .004
                for yy in (ya - .006, yb + .006): box(p, (xm, yy, zm), (hx, .006, hz + .012), VINYL_, None, .002)
                for zz in (z0w - .006, z1w + .006): box(p, (xm, (ya + yb) / 2, zz), (hx, (yb - ya) / 2, .006), VINYL_, None, .002)
        box(p, (sg * (x1 - .006), 1.75, (zf_ + zb) / 2), (.008, .012, abs(zf_ - zb) / 2), OAK, None, .003)
    box(p, (0, (fy + yc) / 2, zb - .003), (x1, (yc - fy) / 2, .003), VEN, None, 0)
    box(p, (0, yc + .003, (zf_ + zb) / 2), (x1, .003, abs(zf_ - zb) / 2), CEIL, None, 0)
    for zz in np.arange(zb + .3, zf_, .6): box(p, (0, yc - .004, zz), (x1, .004, .018), OAK, None, .002)
    for sg, zm, hz, y0, y1 in H.get("windows", ()): _curtain(p, sg * x1, -sg, y0, y1, zm - hz, zm + hz, CUR, VAL, see_through=H.get("glass", False))
    for zm, hw, y0, y1 in H.get("rear_windows", ()):
        box(p, (0, (y0 + y1) / 2, zb + .006), (hw, (y1 - y0) / 2, .004), tone((.04, .05, .07)), None, .002); box(p, (0, y1 + .07, zb + .05), (hw + .12, .06, .05), VAL, None, .008)
    if "entry" in H:
        sg, z0, z1, y0, y1 = H["entry"]; zm = (z0 + z1) / 2
        box(p, (sg * (x1 - .004), (y0 + y1) / 2, zm), (.006, (y1 - y0) / 2, (z1 - z0) / 2), VINYL_, None, .004); _panel(p, (sg * (x1 - .012), (y0 + y1) / 2 - .1, zm), ((z1 - z0) / 2 - .06, (y1 - y0) / 2 - .25, .003), np.stack([Zf, Yu, -Xl * sg], 1), (.46, .29, .13), 7, False)
        box(p, (sg * (x1 - .012), y0 + .85, zm - .02), (.012, .22, .16), tone((.04, .05, .07)), None, .003)
        cyl(p, (sg * (x1 - .015), y0 + .55, z0 + .08), (sg * (x1 - .05), y0 + .55, z0 + .08), .012, CHR, 12); tube(p, [(sg * (x1 - .004), y0 + .40, z0 - .06), (sg * (x1 - .06), y0 + .45, z0 - .06), (sg * (x1 - .06), y0 + 1.05, z0 - .06), (sg * (x1 - .004), y0 + 1.10, z0 - .06)], .013, CHR, 10)
        # a coat hook by the door, a jacket on it; the step light
        hk = np.array([sg * (x1 - .01), y0 + 1.45, z1 + .12]); cyl(p, hk, hk - Xl * sg * .05, .006, CHR, 8)
        _drape(p, hk - Xl * sg * .06 + (0, .01, -.12), hk - Xl * sg * .06 + (0, .01, .12), .55, 4, tone((.20, .28, .40)))
        box(p, (sg * (x1 - .006), fy + .12, zm), (.004, .02, .05), tone((.95, .92, .80)), None, .004)
    if "doghouse" in H:
        hx_, z0, z1, top = H["doghouse"]; zm = (z0 + z1) / 2; hz_ = abs(z0 - z1) / 2; box(p, (0, (fy - .02 + top) / 2, zm), (hx_, (top - fy + .02) / 2, hz_), CARP, None, .03)
        box(p, (0, top + .006, zm), (hx_ - .04, .006, hz_ - .04), tone((.18, .11, .05)), None, .01); [cyl(p, (sx, top + .004, z1 + .05), (sx, top + .02, z1 + .05), .011, CHR, 12) for sx in (-hx_ + .06, hx_ - .06)]
        for k in range(2): torus(p, (-.12 + .24 * k, top + .013, zm + .05), Yu, .035, .005, BLK, 24, 6)
        box(p, (.10, top + .02, zm - .08), (.11, .008, .15), tone((.86, .78, .50)), frame(np.array([0, 1., .02])), .004)   # a road atlas left on it
    # --- dinette: two benches with pillowed, piped, plaid cushions over a laminate table ---
    if "dinette" in L:
        sg, z0, z1, xi = L["dinette"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2
        for zb_, zs, dir_ in ((z0, z0 - .42, -1), (z1, z1 + .42, 1)):
            box(p, (xa, (fy + 1.0) / 2, (zb_ + zs) / 2), (hx, (1.0 - fy) / 2, .21), CAB, None, .01)
            _panel(p, (xa, (fy + .98) / 2, (zb_ + zs) / 2 - dir_ * .212), (hx - .03, (.98 - fy) / 2 - .03, .003), np.stack([Xl * -dir_, Yu, Zf * -dir_], 1), CABC, 11 + dir_)
            cushion(p, (xa, 1.06, (zb_ + zs) / 2 + dir_ * .01), (hx - .015, .055, .195))
            cushion(p, (xa, 1.40, zb_ + dir_ * .075), (hx - .02, .065, .27), np.stack([Xl, dir_ * Zf, -dir_ * Yu], 1), tufts=2)
        zt = (z0 + z1) / 2; hzt = (abs(z0 - z1) - .86) / 2 - .02
        box(p, (xa + sg * .02, 1.36, zt), (hx - .02, .018, hzt), TOP, None, .01); box(p, (xa + sg * .02, 1.3405, zt), (hx - .01, .004, hzt + .01), CHR, None, .002)
        rs = np.random.RandomState(3)
        for k in range(60): box(p, (xa + sg * .02 + rs.uniform(-hx + .04, hx - .06), 1.3785, zt + rs.uniform(-hzt + .03, hzt - .03)), (.0025, .0003, .0025), tone((.62, .56, .40)), None, 0)   # the laminate's speckle
        cyl(p, (xa, fy + .01, zt), (xa, 1.34, zt), .03, CHR, 16); cyl(p, (xa, fy + .01, zt), (xa, fy + .03, zt), .20, CHR, 24)
        # on the table: magazines fanned out, a mug, a fruit bowl
        for k, (cov, pic) in enumerate((((.82, .22, .10), (.25, .45, .60)), ((.20, .40, .70), (.70, .55, .35)), ((.92, .82, .30), (.20, .30, .20)))):
            _magazine(p, (xa - sg * .05 + k * .03, 1.381 + .0045 * k, zt + .10 - .04 * k), k * .3, (.105, .14), cov, pic, 70 + k)
        m0 = np.array([xa + sg * .12, 1.378, zt - .14]); lathe(p, [(0, 0), (.04, 0), (.042, .09), (.038, .09), (.036, .01), (0, .01)], m0, Yu, tone((.92, .90, .86)), 18); torus(p, m0 + (.05, .05, 0), Zf, .022, .006, tone((.92, .90, .86)), 12, 5)
        bw = np.array([xa - sg * .10, 1.378, zt - .10]); lathe(p, [(0, 0), (.06, 0), (.11, .05), (.115, .06), (.10, .055), (.055, .008), (0, .008)], bw, Yu, tone((.55, .33, .16)), 24)
        for k, (dx, dz, kind, col) in enumerate(((0, 0, "apple", (.78, .10, .06)), (.045, .03, "orange", (.95, .52, .08)), (-.045, .03, "pear", (.62, .68, .18)), (.01, -.045, "apple", (.55, .70, .15)), (0, .0, "banana", (.95, .80, .20)))):
            _fruit(p, bw + (dx, .010 if kind != "banana" else .045, dz), kind, col, 90 + k)
    # --- galley: base units (drawers over doors), laminate top, twin sink + tap, hob over an oven, hood, crockery ---
    if "galley" in L:
        sg, z0, z1, xi = L["galley"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; face = -sg; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2; xf = sg * xi
        box(p, (xa, (fy + 1.50) / 2, zm), (hx, (1.50 - fy) / 2, hz), CAB, None, .006); box(p, (xa, fy + .05, zm), (hx - .04, .05, hz), BLK, None, .003)
        hb_z = L.get("hob", zm - .35); oz0, oz1 = hb_z - .27, hb_z + .27
        # the oven under the hob: its own door (a piece), a window, a handle bar, knobs on the fascia over it
        ov = Part("oven"); o = np.array([xf + face * .010, .98, hb_z])
        box(ov, o, (.010, .26, .25), tone((.90, .88, .80)), None, .008); box(ov, o + (face * .011, .02, 0), (.002, .14, .17), tone((.05, .05, .06)), None, .01)
        tube(ov, [o + (face * .012, .22, -.18), o + (face * .045, .22, -.17), o + (face * .045, .22, .17), o + (face * .012, .22, .18)], .008, CHR, 10)
        F.add("oven_door", ov, (xf + face * .02, .72, hb_z), Zf, deg=face * -85)
        box(p, (xf + face * .006, 1.32, hb_z), (.006, .10, .27), tone((.90, .88, .80)), None, .006)
        for k in range(4): cyl(p, (xf + face * .010, 1.36, hb_z - .18 + .12 * k), (xf + face * .035, 1.36, hb_z - .18 + .12 * k), .017, BLK, 16, bevel=.004); box(p, (xf + face * .036, 1.36, hb_z - .18 + .12 * k), (.002, .012, .002), CHR, None, 0)
        box(p, (xf + face * .010, 1.28, hb_z), (.002, .012, .10), tone((.20, .20, .20)), None, 0)
        # cabinet doors and drawers either side of the oven
        for za, zz in ((z0, oz0 if z0 > z1 else oz1), (oz1 if z0 > z1 else oz0, z1)):
            if abs(za - zz) < .2: continue
            n_ = max(1, int(round(abs(za - zz) / .40)))
            _cab_doors(F, "galley%d" % int(za * 10), xf, fy + .12, 1.24, za, zz, CABC, n_, face, 20 + int(za * 10))
            _cab_doors(F, "galleyd%d" % int(za * 10), xf, 1.26, 1.47, za, zz, CABC, n_, face, 30 + int(za * 10), drawer=True)
        box(p, (xa + face * .02, 1.525, zm), (hx + .02, .022, hz + .01), TOP, None, .006); box(p, (sg * (x1 - .01), 1.62, zm), (.01, .08, hz), TOP, None, .003)
        box(p, (xf + face * .043, 1.525, zm), (.0025, .024, hz + .012), ALU, None, .001)   # the aluminium edge trim
        rs = np.random.RandomState(5)
        for k in range(80): box(p, (xa + face * .02 + rs.uniform(-hx + .02, hx - .02), 1.5475, zm + rs.uniform(-hz + .02, hz - .02)), (.0025, .0003, .0025), tone((.62, .56, .40)), None, 0)
        for dz in (-.13, .13):
            o = np.array([xa, 1.548, L.get("sink", zm + .3) + dz]); box(p, o - (0, .002, 0), (.18, .002, .115), BRUSH, None, .01); box(p, o - (0, .09, 0), (.16, .085, .10), BRUSH, None, .02); cyl(p, o - (0, .175, 0), o - (0, .172, 0), .022, STEEL, 16)
        t0 = np.array([sg * (x1 - .06), 1.55, L.get("sink", zm + .3)]); cyl(p, t0, t0 + (0, .03, 0), .025, CHR, 16); spout = Part("tap"); tube(spout, catmull([t0 + (0, .03, 0), t0 + (0, .20, 0), t0 + (face * .10, .24, 0), t0 + (face * .18, .18, 0)], 6), .011, CHR, 12)
        F.add("galley_tap", spout, t0, Yu, deg=60)
        for dz in (-.05, .05): cyl(p, t0 + (0, .03, dz), t0 + (face * .04, .06, dz), .007, CHR, 10); ball(p, t0 + (face * .045, .062, dz), .012, tone((.80, .10, .08)) if dz < 0 else tone((.10, .30, .80)), 10, 6)
        # the hob: an enamel top, three burners with their caps and cast grates, a kettle on one, a pan on another
        hb = np.array([xa, 1.55, hb_z]); box(p, hb + (0, .005, 0), (.24, .005, .27), tone((.90, .88, .80)), None, .006)
        for (dx, dz, r) in ((-.08, -.13, .055), (-.08, .13, .055), (.09, 0, .07)):
            o = hb + (dx * -sg, .010, dz)
            # a pressed spill bowl, the burner crown with its ring of flame ports, the cap on top
            lathe(p, [(r * 1.02, 0), (r * .96, .003), (r * .62, -.002), (r * .50, .000)], o, Yu, BRUSH, 32)
            lathe(p, [(0, .0), (r * .46, 0), (r * .46, .010), (r * .40, .016), (0, .016)], o, Yu, tone((.30, .29, .28)), 28)
            for a in np.linspace(0, 2 * np.pi, 18, endpoint=False): box(p, o + (np.cos(a) * r * .462, .007, np.sin(a) * r * .462), (.0016, .0018, .0016), tone((.03, .03, .03)), np.stack([unit(np.array([-np.sin(a), 0, np.cos(a)])), Yu, unit(np.array([np.cos(a), 0, np.sin(a)]))], 1), 0)
            lathe(p, [(0, .016), (r * .36, .016), (r * .37, .019), (r * .30, .024), (0, .025)], o, Yu, tone((.06, .06, .06)), 24)
            # the cast grate: a ring on four feet, four fingers reaching in to hold a pan over the flame
            torus(p, o + (0, .034, 0), Yu, r * .92, .0045, IRON, 32, 6)
            for a in range(4):
                an = np.pi / 2 * a + np.pi / 4; d = np.array([np.cos(an), 0, np.sin(an)])
                tube(p, [o + d * r * .92 + (0, .034, 0), o + d * r * .70 + (0, .038, 0), o + d * r * .42 + (0, .036, 0)], .0042, IRON, 6, flat=.7)
                cyl(p, o + d * r * .92 + (0, .002, 0), o + d * r * .92 + (0, .032, 0), .004, IRON, 8)
        k0 = hb + (-.08 * -sg, .049, -.13); lathe(p, [(0, 0), (.075, 0), (.085, .03), (.08, .13), (.05, .17), (.02, .18), (0, .18)], k0, Yu, tone((.80, .30, .08)), 24)
        tube(p, catmull([k0 + (-.05, .17, 0), k0 + (0, .23, 0), k0 + (.05, .17, 0)], 5), .008, BLK, 8); tube(p, [k0 + (.075, .06, 0), k0 + (.13, .13, 0)], .010, tone((.80, .30, .08)), 8)
        k1 = hb + (.09 * -sg, .049, 0); lathe(p, [(0, 0), (.10, 0), (.103, .004), (.104, .07), (.100, .072), (.097, .07), (.097, .005), (0, .005)], k1, Yu, BRUSH, 32)
        # the handle's joint: a forged bracket riveted to the pan wall, a ferrule, then the bakelite grip with a hanging hole
        hd = np.array([face, 0., 0.]); wall = k1 + hd * .104 + (0, .045, 0)
        box(p, wall + hd * .002, (.0025, .016, .020), BRUSH, None, .002)
        for dy in (-.008, .008): ball(p, wall + hd * .0045 + (0, dy, 0), (.0035, .0035, .0035), STEEL, 8, 5)
        tube(p, [wall + hd * .004, wall + hd * .022 + (0, .003, 0), wall + hd * .040 + (0, .006, 0)], [.008, .007, .0075], STEEL, 10, flat=.75)
        cyl(p, wall + hd * .040 + (0, .006, 0), wall + hd * .052 + (0, .007, 0), .0095, CHR, 14, bevel=.001)
        tube(p, [wall + hd * .052 + (0, .007, 0), wall + hd * .12 + (0, .012, 0), wall + hd * .20 + (0, .015, 0)], [.010, .011, .0105], BLK, 12, flat=.8)
        torus(p, wall + hd * .185 + (0, .015, 0), Yu, .006, .002, tone((.02, .02, .02)), 12, 4)
        box(p, (sg * (x1 - .17), 2.18, hb[2]), (.17, .05, .28), CAB, None, .01); box(p, (sg * (x1 - .17), 2.128, hb[2]), (.14, .002, .25), BRUSH, None, .004); box(p, (sg * (x1 - .17) + face * .14, 2.135, hb[2]), (.02, .006, .05), tone((.95, .93, .82)), None, .003)
        # a plate rack on the wall over the sink end, mugs on hooks under the lockers
        pr = np.array([sg * (x1 - .05), 1.72, L.get("sink", zm + .3) + .32]); box(p, pr, (.04, .005, .14), OAK, None, .002)
        for k in range(6): lathe(p, [(0, 0), (.09, .003), (.10, .012), (0, .012)], pr + (face * .01, .105, -.12 + .048 * k), Zf, tone(((.92, .90, .84), (.62, .78, .55))[k % 2]), 24)
        for k in range(4):
            hk = np.array([sg * (x1 - .25), 2.36, zm - .35 + .14 * k]); cyl(p, hk, hk - (0, .03, 0), .003, CHR, 6)
            mg = hk - (0, .13, 0); lathe(p, [(0, 0), (.04, 0), (.042, .09), (.038, .09), (.036, .01), (0, .01)], mg, Yu, tone(((.85, .40, .10), (.92, .90, .84), (.30, .50, .30), (.80, .70, .20))[k]), 18); torus(p, mg + (0, .05, .045), Xl, .022, .006, tone((.85, .80, .70)), 12, 5)
        _drape(p, (xf + face * .03, 1.50, zm + .10), (xf + face * .03, 1.50, zm + .26), .26, 3, tone((.90, .82, .40)), bands=((.94, .92, .86), [(0, .12, (.85, .25, .15)), (.20, .26, (.85, .25, .15)), (.74, .80, (.85, .25, .15)), (.88, 1, (.85, .25, .15))]))   # a tea towel, red-checked bands on the oven rail
    # --- lounge sofa ---
    if "sofa" in L:
        sg, z0, z1, xi = L["sofa"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2
        box(p, (xa, (fy + 1.0) / 2, zm), (hx, (1.0 - fy) / 2, hz), CAB, None, .01)
        _panel(p, (sg * xi - sg * .002, (fy + .98) / 2, zm), (hz - .03, (.98 - fy) / 2 - .03, .003), np.stack([Zf, Yu, -Xl * sg], 1), CABC, 41)
        for k in range(2): cushion(p, (xa, 1.06, zm - hz / 2 + k * hz), (hx - .015, .055, hz / 2 - .012))
        for k in range(2): cushion(p, (sg * (x1 - .085), 1.40, zm - hz / 2 + k * hz), (hz / 2 - .02, .065, .27), np.stack([Zf, -Xl * sg, -sg * Yu], 1), tufts=2)
        for e in (-1, 1): cushion(p, (xa, 1.20, zm + e * hz), (hx, .17, .04), plaid=False, base=(.45, .25, .10))
        cushion(p, (sg * (x1 - .20), 1.22, zm - hz * .4), (.14, .13, .045), frame(np.array([-sg * .3, .3, 1.])), base=(.85, .70, .30), plaid=False, pipe=(.55, .30, .08))
        _drape(p, (sg * (x1 - .03), 1.66, zm + hz * .1), (sg * (x1 - .03), 1.66, zm + hz * .9), .55, 5, tone((.62, .20, .10)))   # a knitted throw over the back
    # --- fridge: freezer and fridge doors as pieces ---
    if "fridge" in L:
        sg, z0, z1, xi = L["fridge"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2; xf = sg * xi; face = -sg
        box(p, (xa, (fy + 2.32) / 2, zm), (hx, (2.32 - fy) / 2, hz), CAB, None, .006)
        box(p, (xa + face * .02, 1.66, zm), (hx - .03, .60, hz - .04), tone((.95, .95, .93)), None, .01)   # the white liner inside
        for yy in (1.25, 1.55, 1.85): box(p, (xa + face * .02, yy, zm), (hx - .05, .004, hz - .06), metal((.8, .8, .8), .3), None, .001)
        for k, col in enumerate(((.95, .95, .92), (.85, .20, .10), (.95, .75, .15))): cyl(p, (xa + face * .05 - .05 * k * face, 1.26, zm - .1 + .1 * k), (xa + face * .05 - .05 * k * face, 1.26 + .18 - .04 * k, zm - .1 + .1 * k), .035, tone(col), 14)   # milk, ketchup, mustard
        for nm, y0_, y1_ in (("fridge_door", 1.06, 2.24), ("freezer_door", 2.24, 2.36)):
            q = Part("q"); ym, hy = (y0_ + y1_) / 2, (y1_ - y0_) / 2 - .004
            box(q, (xf + face * .010, ym, zm), (.010, hy, hz - .03), WHT, None, .02); box(q, (xf + face * .022, ym + hy - .05, zm - hz + .08), (.012, min(.10, hy * .6), .014), CHR, None, .004)
            box(q, (xf + face * .001, ym, zm), (.003, hy - .01, hz - .04), tone((.20, .20, .20)), None, .002)   # the door seal
            # the 1970s decor panel: a veneer insert matching the cabinets, held in a brushed trim frame
            n_ = np.array([face, 0., 0.]); B_ = np.stack([unit(np.cross(Yu, n_)), Yu, n_], 1); hy_i = hy - .035; hz_i = hz - .07
            if hy_i > .03:
                _panel(q, (xf + face * .0215, ym, zm), (hz_i, hy_i, .0015), B_, CABC, 64 + int(y0_ * 10), raised=hy_i > .2)
                for yy in (ym - hy_i - .004, ym + hy_i + .004): box(q, (xf + face * .022, yy, zm), (.003, .004, hz_i + .008), BRUSH, None, .001)
                for zz in (zm - hz_i - .004, zm + hz_i + .004): box(q, (xf + face * .022, ym, zz), (.003, hy_i + .008, .004), BRUSH, None, .001)
            F.add(nm, q, (xf + face * .012, ym, zm + hz - .03), Yu, deg=face * 110)
        _cab_doors(F, "fridgebase", xf, fy + .10, 1.02, z0, z1, CABC, 2, face, 60, louvre=True)
        # the housing: veneered end panels with their grain, a face frame round the doors, a cornice on top
        for ze, nz in ((max(z0, z1), 1.), (min(z0, z1), -1.)):
            n_ = np.array([0, 0, nz]); B_ = np.stack([unit(np.cross(Yu, n_)), Yu, n_], 1)
            _panel(p, (xa, (fy + 2.32) / 2, ze + nz * .004), (hx - .02, (2.32 - fy) / 2 - .04, .003), B_, CABC, 61 + (nz > 0))
            box(p, (xa, 1.04, ze + nz * .008), (hx - .02, .008, .004), OAK, None, .002)   # the rail at the fridge's foot
        for zz in (z0, z1): box(p, (xf + face * .006, (1.04 + 2.36) / 2, zz - np.sign(z1 - z0) * np.sign(zz - zm) * -.012), (.006, (2.36 - 1.04) / 2, .012), tone(CABC), None, .003)   # stiles
        box(p, (xa, 2.385, zm), (hx + .01, .025, hz + .012), tone(CABC), None, .008); box(p, (xf + face * .014, 2.395, zm), (.006, .010, hz + .014), OAK, None, .003)
        # the control strip over the door: a dial, a gas/electric switch, a pilot window and the maker's plate
        cs = np.array([xf + face * .022, 2.255, zm])
        box(p, cs, (.004, .016, hz - .05), tone((.78, .76, .70)), None, .003); box(p, cs + (face * .0045, 0, -hz * .45), (.001, .008, .04), tone((.18, .18, .18)), None, .001)
        cyl(p, cs + (face * .003, 0, hz * .35), cs + (face * .016, 0, hz * .35), .011, BLK, 16, bevel=.002); box(p, cs + (face * .0165, .006, hz * .35), (.0005, .004, .0012), CHR, None, 0)
        box(p, cs + (face * .005, 0, hz * .10), (.003, .007, .012), BLK, None, .002); box(p, cs + (face * .005, 0, -hz * .05), (.001, .006, .006), look(EMIT, (.25, .45, 1.0)), None, .001)
        # a lower vent grille in the base, slots and all
        for k in range(7): box(p, (xf + face * .004, fy + .055, zm - hz * .6 + k * hz * .2), (.003, .025, .010), tone((.08, .08, .08)), None, .002)
        # notes and a calendar on the fridge housing's side, held with magnets
        for k, (dy, dz, col) in enumerate(((.25, .10, (.98, .95, .60)), (-.05, -.08, (.96, .96, .96)))):
            ze = max(z0, z1) + .009; box(p, (xa + dz, 1.70 + dy, ze), (.07, .09, .0006), tone(col), None, 0)
            ball(p, (xa + dz, 1.78 + dy, ze + .003), (.010, .010, .004), tone(((.85, .15, .10), (.15, .45, .85))[k]), 10, 6)
    if "wardrobe" in L:
        sg, z0, z1, xi = L["wardrobe"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2
        box(p, (xa, (fy + 2.32) / 2, zm), (hx, (2.32 - fy) / 2, hz), CAB, None, .006)
        cyl(p, (xa, 2.10, z0 + .02), (xa, 2.10, z1 - .02), .010, CHR, 10)
        for k, col in enumerate(((.55, .20, .10), (.20, .30, .50), (.80, .75, .60), (.30, .30, .28))):
            hz2 = z0 + (z1 - z0) * (k + 1) / 5; torus(p, (xa, 2.11, hz2), Zf, .014, .003, CHR, 10, 4); _drape(p, (xa - .16, 2.05, hz2), (xa + .16, 2.05, hz2), .80, 3, tone(col))
        _cab_doors(F, "wardrobe", sg * xi, fy + .06, 2.28, z0, z1, CABC, 2, -sg, 70, louvre=True)
    # --- bathroom: pale laminate, a bright vanity lamp, a mirror cabinet, the shower tray, toilet, towels ---
    if "bath" in L:
        sg, z0, z1, xi = L["bath"]; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2; WALL = WALLB
        box(p, (sg * xi, (fy + 2.32) / 2, zm), (.012, (2.32 - fy) / 2, hz), WALL, None, .004)
        for zz in (z0, z1): box(p, (sg * (x1 + xi) / 2, (fy + 2.32) / 2, zz), ((x1 - xi) / 2, (2.32 - fy) / 2, .012), WALL, None, .004)
        # the partition's aisle face matches the house: veneer below the chair rail with raised panels, vinyl above
        n_ = np.array([-sg, 0., 0.]); B_ = np.stack([unit(np.cross(Yu, n_)), Yu, n_], 1)
        for k, (za, zz) in enumerate(zip(np.linspace(z0, z1, 4)[:-1], np.linspace(z0, z1, 4)[1:])):
            if abs(((za + zz) / 2) - (zm + .05)) < .30: continue   # the folding door's opening
            _panel(p, (sg * (xi - .013), (fy + 1.70) / 2, (za + zz) / 2), (abs(zz - za) / 2 - .01, (1.70 - fy) / 2 - .03, .002), B_, CABC, 85 + k)
        box(p, (sg * (xi - .016), 1.75, zm), (.006, .012, hz), OAK, None, .003); box(p, (sg * (xi - .014), 2.04, zm), (.002, .28, hz - .01), VINYL_, None, 0)
        box(p, (sg * (xi - .016), fy + .05, zm), (.006, .05, hz), VEN2, None, .003)   # the kick board
        # inside: the laminate in sheets (their seams in aluminium H-bars), coved corner strips, a tiled-look shower surround
        for zz in np.linspace(z0, z1, 5)[1:-1]: box(p, (sg * (x1 - .004), (fy + 2.32) / 2, zz), (.002, (2.32 - fy) / 2, .006), ALU, None, .001)
        for zz in (z0, z1): box(p, (sg * (x1 - .006), (fy + 2.32) / 2, zz - np.sign(zz - zm) * .014), (.006, (2.32 - fy) / 2, .006), ALU, None, .003)
        box(p, (sg * (x1 + xi) / 2, fy + .03, z0 - np.sign(z0 - zm) * .014), ((x1 - xi) / 2 - .015, .03, .004), tone((.80, .80, .78)), None, .002)
        sh_ = L["shower"]
        for yy in np.arange(sh_[3] + .15, 2.25, .15): box(p, (sg * (x1 - .0035), yy, (sh_[1] + sh_[2]) / 2), (.0008, .0012, abs(sh_[1] - sh_[2]) / 2 - .01), tone((.72, .74, .74)), None, 0)
        for zz in np.arange(min(sh_[1], sh_[2]) + .15, max(sh_[1], sh_[2]), .15): box(p, (sg * (x1 - .0035), (sh_[3] + 2.25) / 2, zz), (.0008, (2.25 - sh_[3]) / 2, .0012), tone((.72, .74, .74)), None, 0)
        # a light switch and a robe hook on the partition
        sw = np.array([sg * (xi + .014), 1.45, z0 - np.sign(z0 - zm) * .10]); box(p, sw, (.004, .045, .030), tone((.95, .94, .90)), None, .004); box(p, sw + (sg * .005, 0, 0), (.003, .012, .006), tone((.85, .84, .80)), None, .002)
        hk = np.array([sg * (xi + .014), 1.85, zm - hz * .5]); cyl(p, hk, hk + (sg * .05, .02, 0), .006, CHR, 8); ball(p, hk + (sg * .05, .02, 0), .010, CHR, 8, 6)
        _drape(p, hk + (sg * .055, .00, -.10), hk + (sg * .055, .00, .10), .70, 4, tone((.92, .90, .86)), bands=((.92, .90, .86), [(.80, .86, (.30, .55, .62)), (.88, .90, (.30, .55, .62))]))   # a bathrobe
        # inside faces: pale laminate over the dark veneer, a white floor
        box(p, (sg * (x1 - .002), (fy + 2.32) / 2, zm), (.002, (2.32 - fy) / 2, hz - .012), WALL, None, 0)
        box(p, (sg * (x1 + xi) / 2, fy + .014, zm), ((x1 - xi) / 2 - .012, .002, hz - .012), tone((.90, .90, .88)), None, 0)
        box(p, (sg * (x1 + xi) / 2, 2.33, zm), ((x1 - xi) / 2, .004, hz), WALL, None, 0)
        cyl(p, (sg * (x1 + xi) / 2, 2.33, zm), (sg * (x1 + xi) / 2, 2.30, zm), .10, CHR, 24, bevel=.004); ball(p, (sg * (x1 + xi) / 2, 2.30, zm), (.09, .03, .09), look(EMIT, (1.0, .95, .82)), 20, 8, .5)
        # the folding door: a piece, pleated, hinged on the partition
        dq = Part("q"); dz0 = zm + .05
        for k in range(6): box(dq, (sg * (xi - .02 - .015 * (k % 2)), (fy + 2.0) / 2 + .03, dz0 + (k - 2.5) * .085), (.045, (2.0 - fy) / 2, .006), VEN, frame(np.array([1., 0, .25 * (-1) ** k])), .002)
        cyl(dq, (sg * (xi - .03), 1.30, dz0 + .20), (sg * (xi - .06), 1.30, dz0 + .20), .012, CHR, 10)
        F.add("bath_door", dq, (sg * (xi - .02), 1.3, dz0 - .25), Yu, slide=Zf * -.30)
        box(p, (sg * (xi - .012), 2.12, zm), (.006, .20, hz), WALL, None, .002)
        sh = L["shower"]; cx, cz = sg * (x1 + sh[0]) / 2, (sh[1] + sh[2]) / 2; hx2, hz2 = (x1 - sh[0]) / 2, abs(sh[1] - sh[2]) / 2
        box(p, (cx, (fy + sh[3]) / 2, cz), (hx2, (sh[3] - fy) / 2, hz2), WHT, None, .02)
        box(p, (cx, sh[3] + .005, cz), (hx2 - .04, .005, hz2 - .04), tone((.92, .92, .90)), None, .01); cyl(p, (cx, sh[3] + .006, cz), (cx, sh[3] + .011, cz), .025, CHR, 16)
        for k in range(5): box(p, (cx, sh[3] + .0105, cz - hz2 + .08 + k * (hz2 * 2 - .16) / 4), (hx2 - .07, .0005, .004), tone((.80, .80, .78)), None, 0)   # anti-slip ribs
        tube(p, [(sg * sh[0], 2.25, sh[1]), (sg * sh[0], 2.25, sh[2])], .008, CHR, 8)
        for k, zz in enumerate(np.linspace(sh[1] + .03, sh[1] + (sh[2] - sh[1]) * .35, 7)): cyl(p, (sg * (sh[0] + .015 * (k % 2)), sh[3] + .10, zz), (sg * (sh[0] + .015 * (k % 2)), 2.24, zz), .014, tone((.70, .82, .86)), 8)
        o = np.array([sg * (x1 - .05), 2.0, cz]); cyl(p, o, o + (-sg * .06, .02, 0), .010, CHR, 10); lathe(p, [(.0, 0), (.04, 0), (.045, .02), (.0, .025)], o + (-sg * .06, .02, 0), -Yu, CHR, 18)
        tube(p, catmull([o + (-sg * .02, -.05, 0), o + (-sg * .04, -.40, .05), o + (-sg * .03, -.70, .02)], 5), .006, CHR, 8)   # its hose down the wall
        t = L["toilet"]; o = np.array([sg * t[0], fy, t[1]]); lathe(p, [(.11, 0), (.12, .02), (.13, .30), (.17, .40), (.17, .42), (0, .42)], o, Yu, WHT, 32); box(p, o + (sg * .18, .40, 0), (.05, .12, .18), WHT, None, .02)
        lid = Part("q"); ball(lid, o + (0, .44, 0), (.18, .02, .17), WHT, 24, 8, .5); F.add("toilet_lid", lid, o + (sg * .14, .44, 0), Zf, deg=sg * -95)
        box(p, o + (sg * .135, .57, 0), (.004, .04, .02), CHR, None, .003)
        tr = o + (sg * .21, .55, -.14); cyl(p, tr, tr + Xl * -sg * .02, .006, CHR, 8); cyl(p, tr + Xl * -sg * .05 + (0, -.05, 0), tr + Xl * -sg * .05 + (0, .05, 0), .045, WHT, 18)   # the toilet roll
        v = L["vanity"]; vz0, vz1 = v[1], v[2]; vm = (vz0 + vz1) / 2; vh = abs(vz0 - vz1) / 2; vx = sg * (x1 + v[0]) / 2
        box(p, (vx, (fy + 1.40) / 2, vm), ((x1 - v[0]) / 2, (1.40 - fy) / 2, vh), tone((.92, .90, .84)), None, .006)
        _cab_doors(F, "vanity", sg * v[0], fy + .1, 1.36, vz0, vz1, (.92, .90, .84), 1, -sg, 80)
        box(p, (vx, 1.42, vm), ((x1 - v[0]) / 2 + .01, .02, vh + .01), tone((.93, .92, .88)), None, .006); o = np.array([vx, 1.44, vm])
        lathe(p, [(.0, -.09), (.12, -.08), (.15, -.01), (.16, 0)], o, Yu, WHT, 28); cyl(p, (sg * (x1 - .04), 1.44, vm), (sg * (x1 - .04), 1.52, vm), .012, CHR, 12); tube(p, [(sg * (x1 - .04), 1.52, vm), (sg * (x1 - .12), 1.53, vm)], .007, CHR, 8)
        # the mirror cabinet (its mirrored door a piece) and the lamp bar over it
        box(p, (sg * (x1 - .05), 1.80, vm), (.05, .235, vh), tone((.92, .90, .84)), None, .004)
        md = Part("q"); box(md, (sg * (x1 - .102), 1.80, vm), (.003, .22, vh - .02), MIR, None, .004); box(md, (sg * (x1 - .104), 1.80, vm), (.0025, .23, vh - .005), CHR, None, .002)
        F.add("mirror_door", md, (sg * (x1 - .105), 1.80, vm - vh + .01), Yu, deg=-sg * 100)
        box(p, (sg * (x1 - .06), 2.07, vm), (.05, .025, vh), CHR, None, .006)
        for k in range(3): ball(p, (sg * (x1 - .085), 2.045, vm - vh * .6 + vh * .6 * k), .028, look(EMIT, (1.0, .96, .86)), 14, 8)
        for k, col in enumerate(((.95, .95, .95), (.30, .70, .80), (.85, .30, .40))): cyl(p, (vx - sg * .03 * k, 1.44, vm + vh - .04 - .03 * k), (vx - sg * .03 * k, 1.44 + .10 + .03 * k, vm + vh - .04 - .03 * k), .015, tone(col), 10)   # toothbrush mug, bottles
        # towels: a bath towel on the rail by the toilet, a hand towel by the basin
        box(p, (sg * (x1 - .006), 1.95, t[1]), (.03, .006, .12), CHR, None, .003)
        tube(p, [(sg * (x1 - .03), 1.95, t[1] - .14), (sg * (x1 - .03), 1.95, t[1] + .14)], .006, CHR, 8)
        _drape(p, (sg * (x1 - .035), 1.96, t[1] - .13), (sg * (x1 - .035), 1.96, t[1] + .13), .55, 5, tone((.30, .55, .62)), bands=((.30, .55, .62), [(.06, .10, (.92, .90, .86)), (.12, .14, (.92, .90, .86)), (.86, .88, (.92, .90, .86)), (.90, .94, (.92, .90, .86))]))
        tube(p, [(sg * (x1 - .03), 1.62, vm + vh + .02), (sg * (x1 - .03), 1.62, vm + vh + .20)], .006, CHR, 8); _drape(p, (sg * (x1 - .035), 1.63, vm + vh + .03), (sg * (x1 - .035), 1.63, vm + vh + .19), .30, 3, tone((.95, .80, .40)), bands=((.95, .80, .40), [(.10, .16, (.75, .45, .15)), (.84, .90, (.75, .45, .15))]))
    # --- the bed: its base with drawers (pieces), a mattress with a sheet, a blanket turned down, pillows, books ---
    if "bed" in L:
        z0, z1 = L["bed"]; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2
        box(p, (0, (fy + 1.06) / 2, zm), (x1 - .01, (1.06 - fy) / 2, hz), CAB, None, .008)
        for k in range(3):
            q = Part("q"); xx = -x1 + (k + .5) * 2 * x1 / 3; B_ = np.stack([Xl, Yu, Zf], 1)
            _panel(q, (xx, .86, z0 + .009), (x1 / 3 - .02, .14, .009), B_, CABC, 95 + k); cyl(q, (xx - .05, .92, z0 + .02), (xx + .05, .92, z0 + .02), .006, PULL, 10)
            for xs in (xx - .05, xx + .05): cyl(q, (xs, .92, z0 + .018), (xs, .92, z0 + .030), .005, PULL, 8)
            F.add("bed_drawer%d" % k, q, (xx, .86, z0), Zf, slide=Zf * .40)
        cushion(p, (0, 1.15, zm), (x1 - .03, .09, hz - .02), base=(.94, .92, .86), plaid=False, pipe=(.80, .76, .66), crown=.006, e=.18, n=(40, 12))
        box(p, (0, 1.245, zm + hz * .25), (x1 - .02, .012, hz * .75), tone((.55, .30, .10)), None, .03)
        for k in range(8): box(p, (0, 1.258, zm + hz * .25 - hz * .7 + k * hz * .2), (x1 - .025, .0008, .012), tone((.75, .45, .15)), None, 0)   # the blanket's stripe
        box(p, (0, 1.264, zm + hz * .25 + hz * .74), (x1 - .01, .022, .06), tone((.94, .92, .86)), None, .02)   # the sheet turned down over it
        for sx in (-.45, .45): cushion(p, (sx, 1.31, zb + .25), (.30, .065, .17), base=(.95, .94, .90), plaid=False, pipe=(.80, .76, .66), crown=.02, e=.35)
        box(p, (0, 1.60, zb + .03), (x1 - .02, .26, .03), VEN2, None, .02); box(p, (0, 1.92, zb + .14), (x1 - .02, .02, .14), CAB, None, .006)
        for k in range(9): box(p, (-.6 + .045 * k, 2.00, zb + .14), (.018, .06 + .015 * (k % 3), .10), tone(((.6, .1, .1), (.1, .3, .5), (.8, .7, .4), (.2, .4, .2))[k % 4]), None, .003)   # books on the shelf
        rd = np.array([.55, 1.94, zb + .14]); box(p, rd + (0, .06, 0), (.12, .06, .05), tone((.55, .35, .18)), None, .01); box(p, rd + (0, .07, .051), (.08, .03, .001), tone((.85, .80, .65)), None, 0); [cyl(p, rd + (.09, .04 + .03 * k, .05), rd + (.09, .04 + .03 * k, .06), .01, CHR, 10) for k in range(2)]   # the radio
        for sx in (-.30, -.18): box(p, (sx, fy + .03, z1 + .12), (.045, .02, .12), tone((.55, .20, .25)), None, .015)   # slippers by the bed
    for sg, z0, z1 in H.get("lockers", ()):
        xa = sg * (x1 - .19); box(p, (xa, (2.38 + yc) / 2, (z0 + z1) / 2), (.19, (yc - 2.38) / 2, abs(z0 - z1) / 2), CAB, None, .006)
        _cab_doors(F, "locker%d%d" % (sg > 0, int(z0 * 10)), sg * (x1 - .38), 2.40, yc - .03, z0, z1, CABC, max(1, int(abs(z0 - z1) / .45)), -sg, 100 + int(z0 * 10), hinge_side=None)
    for kind, x, z in H.get("ceiling", ()):
        if kind == "ac": box(p, (x, yc - .03, z), (.30, .03, .30), WHT, None, .02); [box(p, (x, yc - .062, z + d), (.26, .002, .012), tone((.62, .62, .62)), None, .001) for d in np.linspace(-.22, .22, 9)]
        elif kind == "sky": box(p, (x, yc - .02, z), (.24, .02, .24), WHT, None, .01); box(p, (x, yc - .041, z), (.21, .001, .21), look(EMIT, (.80, .82, .78)), None, .006)
        elif kind == "vent": box(p, (x, yc - .015, z), (.20, .015, .20), WHT, None, .01); [box(p, (x, yc - .031, z + d), (.18, .001, .006), tone((.30, .30, .30)), None, 0) for d in np.linspace(-.15, .15, 8)]
        elif kind == "lamp": cyl(p, (x, yc, z), (x, yc - .025, z), .09, CHR, 24, bevel=.004); ball(p, (x, yc - .025, z), (.08, .03, .08), look(EMIT, (1.0, .94, .80)), 20, 8, .5)
    B.ch += p.ch
    return F


def open_pose(F, share=1.0, only=None):
    """The pieces turned (or slid) open by share of their travel: a Part to show them open."""
    out = Part("open")
    for it in F.items:
        if only and not any(it["name"].startswith(o) for o in only): s = 0.0
        else: s = share
        for ch in it["part"].ch:
            P, N, C, M, U, T = ch
            if it["slide"] is not None: P2 = P + it["slide"] * s; N2 = N
            else:
                R = rot(it["axis"], it["deg"] * s); P2 = (P - it["pivot"]) @ R.T + it["pivot"]; N2 = N @ R.T
            out.ch.append((P2, N2, C, M, U, T))
    return out
