"""Era cabins: a car's interior built the way a real one is put together, from parts (vvslov 12-25, "crazy
detailed"; the coordinator's rule after the Falke One: real parts, not surfaces patched onto a shell).

Every part is a closed shape with thickness and rounded edges, and the joins between parts are real: a seat is a
frame, a cushion insert sewn between two bolsters with piping down each seam, a back that wraps round you, a
headrest on two posts in their guides, a plastic side shield with the recline lever on it. The dash is a padded top
roll over a binnacle hood, a centre stack, knee pads and a glovebox lid with its shut line; the console carries a
leather gear boot, cup holders and an armrest lid stitched round its edge; the door cards get an armrest, a pull
cup, a speaker grille, a stitched top roll and a map pocket.

Everything is placed from the spec's cabin numbers (S["cab"]: hip, floor, dash, dashy, hx, sw, sback, w...), so one
kit serves every car of an era and reshapes to each: spec key cab["era"] picks it ("modern" = 2000s on), and
parts.cabin() then keeps only the floor, kick panels, pedals, column and mirror for itself.

Cabin parts carry uv.y = -1: the shader keeps road mud, wear and grime off them.
"""
import numpy as np
from parts import *

# Pack colours are sRGB (the game's vertex shader turns them linear: pow 2.2). The kit's first colours were picked as
# if they were linear, so its blacks came out darker than black velvet (DARK .045 is 0.3% reflectance) and its
# reds lost all their green and blue (round 6c). The cabin's own blacks, as real trim measures: moulded black
# plastic about 2.5% (sRGB .17), the blackest parts (knobs, rubber, deep recesses) about 1.3% (.12).
DARK = tone((.17, .17, .172)); BLK = tone((.12, .12, .122))

# --- the one shape everything is made of -----------------------------------------------------------------------------

def _ring(n, e):
    a = np.linspace(0, 2 * np.pi, n, endpoint=False); c, s = np.cos(a), np.sin(a)
    return np.sign(c) * np.abs(c) ** (2 / e), np.sign(s) * np.abs(s) ** (2 / e)


def in_(col, sheen=0.):
    """A cabin colour: no road mud or grime on it."""
    return look(PLAIN, tuple(col), sheen, -1.)


def vary(lk, rng, k=.06):
    """The same look a little lighter or darker and a hair warmer or cooler (no two hides or panels are alike)."""
    f = 1 + rng.uniform(-k, k); h = rng.uniform(-k, k) * .3; c = np.clip(np.array(lk[1]) * f * (1 + np.array([h, 0, -h])), 0, 1)
    return (lk[0], tuple(float(v) for v in c), lk[2], lk[3])


def trim_look(col, code, sheen=0.):
    """A cabin colour in one of the game's scanned trims (game/src/Surfaces.h CarTrim: 1 leather, 2 worn leather,
    3 suede, 4 carpet, 5 vinyl, 6 cloth, 7 moulded plastic, 8 soft-touch, 9 brushed aluminium, 10 grille, 11 carbon): uv.x carries the code, uv.y -1 the inside."""
    return look(PLAIN, tuple(col), float(code), -1.)


LEATHER, WORN, SUEDE, CARPET, VINYL, CLOTH, MOULDED = 1, 2, 3, 4, 5, 6, 7
SOFT, BRUSHED, MESH, CARBON = 8, 9, 10, 11   # drawn by the shaders alone, like MOULDED: soft-touch pebble grain, brushed aluminium
# lines, a perforated grille, 2x2 twill carbon fibre in its clear coat

# check_seats.py sets this to a list: the seats then note which of a part's pieces are covers and which the solid
# parts under them (label, kind "cover"/"solid", first and last piece index), so it can test that no cover cuts
# through a pan or a shell.
TRACE = None
# How far a seat cover's sides turn down below the cushion's and the back's surface (m): a real seat's sides are
# about 10 cm deep; the pan and the back shell sit under them (bucket, bench).
FLOORS = (-.055, -.050)
# The upholstered covers' grid (m between points, along and across): 4 mm shows every crease and seam valley up close
# (the Collection's near packs). A traffic car's cabin (tools/cars/era_cabin.py) is drawn by every one of that model
# in the street, so it takes a coarser grid (the shader's grain carries the fine detail); GRID_REAR for its rear seat.
GRID = .004
GRID_REAR = None


def _traced(p, label, kind, f):
    i0 = len(p.ch); f()
    if TRACE is not None: TRACE.append((label, kind, p, i0, len(p.ch)))


def _soften(R, Lr, X, Y, soft):
    """A padded part as a real one wears: the top sags where you sit (flatter and lower in the middle), the cover
    creases across it where it bends (narrow grooves with a soft rise either side, at random spacing, deepest in
    the sitting area) and the sides pull in a little toward the seams. R: rings (m x n x 3) before the ends, Lr: the
    path's length in metres."""
    m, n, _ = R.shape; rng = np.random.default_rng(soft.get("seed", 1)); t = np.linspace(0, 1, m)[:, None]
    c = R.mean(1, keepdims=True)
    nrm = R - c; nrm /= np.linalg.norm(nrm, axis=2, keepdims=True) + 1e-12   # out from the section's middle
    top = np.clip(Y, 0, 1)[None, :] ** 1.5; mid = (1 - np.abs(X) ** 2)[None, :]
    d = -soft.get("sag", 0.) * np.sin(np.pi * t) ** 1.3 * top * mid
    a = soft.get("crease", 0.)
    if a > 0:
        k = max(2, int(Lr / soft.get("pitch", .045))); cs = np.sort(rng.uniform(.06, .94, k)) * Lr
        x = t * Lr; jit = rng.uniform(-.35, .35, (k, 1)); amp = rng.uniform(.45, 1.0, k)
        for c_, j_, a_ in zip(cs, jit, amp):
            w_ = rng.uniform(.003, .0055); dx = x - (c_ + j_ * X[None, :] * .02)   # each crease runs a little askew
            d += a * a_ * (-np.exp(-(dx / w_) ** 2) + .35 * np.exp(-(dx / (w_ * 3.2)) ** 2)) * (.35 + .65 * top) * (.3 + .7 * np.sin(np.pi * t))
    g = soft.get("grooves")
    if g is not None and len(g):   # a sewn insert: the cover drawn down into each seam, each channel between puffed up
        gd, gw, pf = soft.get("gdepth", .007), soft.get("gwidth", .0035), soft.get("puff", .003); x = t * Lr
        G = np.zeros_like(x * top)
        for c_ in g: G = np.maximum(G, np.exp(-((x - c_) / gw) ** 2))
        edges = np.r_[0., np.asarray(g, float), Lr]; ph = np.interp(x, edges, np.arange(len(edges)))   # which channel, and where in it
        d = d + (-gd * G + pf * np.sin(np.pi * (ph % 1)) ** .6) * top * (.6 + .4 * mid)
    pull = soft.get("pull", 0.)
    if pull > 0:   # the seams at each end draw the cover in, a centimetre or so back from the end (none at the end itself)
        f = lambda x: x * np.exp(1 - x); d = d - pull * (f(t * Lr / .012) + f((1 - t) * Lr / .012)) * (.5 + .5 * top)
    return R + nrm * d[..., None]


def pod(part, path, W, H, up, lk, e=4.0, n=32, ends=(True, True), endr=.8, lean=None, crease=50, soft=None):
    """A closed padded shape along path (N x 3): half width W and half height H at each point (scalars or N
    arrays), its height along up (a vector or N x 3). Rounded ends: the section shrinks on a quarter circle
    of endr x its smaller half size. e: section squareness (2 round, 4 a soft box, 8 nearly square).
    lean: N x 2 (side, up) offsets of each section (to bulge a bolster, crown a cushion).
    soft: dict(sag, crease, pitch, pull, seed) to wear it like a real padded part (_soften): the path is then
    resampled every 7 mm and the section given 48 points, so the creases have the points to show."""
    P = np.asarray(path, float); m = len(P); W = np.broadcast_to(np.asarray(W, float), (m,)); H = np.broadcast_to(np.asarray(H, float), (m,))
    U = np.broadcast_to(np.asarray(up, float), (m, 3)) if np.ndim(up) == 1 else np.asarray(up, float)
    L = np.zeros((m, 2)) if lean is None else np.broadcast_to(np.asarray(lean, float), (m, 2))
    if soft:
        seg = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; m2 = max(m, int(seg[-1] / (.0025 if soft.get("grooves") else .007)) + 2); q = np.linspace(0, seg[-1], m2)
        res = lambda A: np.stack([np.interp(q, seg, A[:, k]) for k in range(A.shape[1])], 1)
        P = res(P); W = np.interp(q, seg, W); H = np.interp(q, seg, H); U = res(np.asarray(U, float)); L = res(np.asarray(L, float))
        m = m2; n = max(n, 48)
    T = np.gradient(P, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True) + 1e-12
    u = U - (U * T).sum(1, keepdims=True) * T; u /= np.linalg.norm(u, axis=1, keepdims=True) + 1e-12; s = np.cross(T, u)
    X, Y = _ring(n, e)
    rings = [P[i] + s[i] * (L[i, 0] + W[i] * X[:, None]) + u[i] * (L[i, 1] + H[i] * Y[:, None]) for i in range(m)]
    if soft:
        rings = list(_soften(np.array(rings), seg[-1], X, Y, soft))
    def end(i, sgn):
        r = endr * min(W[i], H[i]); out = []
        for th in np.linspace(0, np.pi / 2, 5)[1:]:
            k = max(np.cos(th), .04); dW, dH = W[i] - r * (1 - k), H[i] - r * (1 - k)   # only the corners round off: a flat end with a radius round it
            out.append(P[i] + sgn * T[i] * r * np.sin(th) + s[i] * (L[i, 0] + dW * X[:, None]) + u[i] * (L[i, 1] + dH * Y[:, None]))
        return out
    R = rings
    if ends[0]: R = end(0, -1)[::-1] + R
    if ends[1]: R = R + end(m - 1, 1)
    # wound to face out whichever way the path runs and the section turns (round 8: a pod's handedness came from
    # its path and up vector, and a third of the cabin's pods were built inside out, drawn only by pack.face_out's
    # reversed copies, which shadow themselves in torn patches): the closed skin's volume must come out positive
    return loft(part, R, lk, cap0=ends[0], cap1=ends[1], crease=crease, flip=_inside_out(R))


def _inside_out(R):
    """True when rings R, lofted as kit.loft winds them, would make a closed skin facing in (negative volume)."""
    A = np.asarray(R, float); V = (A - A.reshape(-1, 3).mean(0)).reshape(-1, 3); tri = ring_tris(len(A), A.shape[1], True)
    return bool(np.einsum("ij,ij->i", V[tri[:, 0]], np.cross(V[tri[:, 1]], V[tri[:, 2]])).sum() < 0)


def line(part, pts, r, lk, n=6): tube(part, np.asarray(pts, float), r, lk, n)


def stitch(part, pts, nrm, col=(.62, .60, .55), pitch=.0045, w=.0013):   # (a real seat is sewn about 4-5 mm a stitch)
    """Thread dashes along a polyline lying on surfaces of normal nrm (a vector or one per point)."""
    import trim
    P = np.asarray(pts, float); seg = np.cumsum(np.r_[0, np.linalg.norm(np.diff(P, axis=0), axis=1)])
    if seg[-1] < pitch * 2: return
    t = np.arange(pitch / 2, seg[-1], pitch); q = np.stack([np.interp(t, seg, P[:, k]) for k in range(3)], 1)
    e = np.gradient(q, axis=0); e /= np.linalg.norm(e, axis=1, keepdims=True) + 1e-12
    N = np.broadcast_to(np.asarray(nrm, float), q.shape) if np.ndim(nrm) == 1 else np.stack([np.interp(t, seg, np.asarray(nrm)[:, k]) for k in range(3)], 1)
    trim.stitches(part, q + N * .0006, e, N, np.full(len(q), pitch * .60), np.asarray(col, float), w, .0007)


def arc(a, b, bulge, n=12, axis=Yu):
    """n points from a to b, bowed bulge along axis at the middle."""
    a, b = np.asarray(a, float), np.asarray(b, float); t = np.linspace(0, 1, n)[:, None]
    return a + (b - a) * t + np.asarray(axis, float) * bulge * np.sin(np.pi * t)


# --- seats -------------------------------------------------------------------------------------------------------

def bucket(p, c, w, back, lea, insert, thread, tilt=16, dep=.50, fine=True, side=1, headrest=True, channels=5):
    """A modern bucket seat at H-point c: frame and runners, cushion and back each an insert of sewn channels
    between two bolsters, piping down every seam, a headrest on posts, a side shield with its recline lever."""
    c = np.asarray(c, float); n = 28 if fine else 10; a = np.radians(tilt); rng = np.random.default_rng(int(abs(c[0]) * 1000) + 7)
    hide = lambda lk: vary(lk, rng)   # each panel cut from its own part of the hide: a touch lighter or darker
    sft = lambda **k: dict(k, seed=int(rng.integers(1 << 30))) if fine else None
    shell = trim_look(DARK[1], MOULDED) if fine else DARK
    fw = unit((0, .10, 1.)); up_c = unit(np.cross(fw, Xl)); up_c = up_c if up_c[1] > 0 else -up_c   # the cushion runs forward, a little nose-up
    bu = np.array([0, np.cos(a), -np.sin(a)]); bf = np.array([0, np.sin(a), np.cos(a)])   # the back leans back by tilt
    o = c + (0, -.105, -.12)   # cushion's back middle, at its top surface
    zs = np.linspace(0, dep, 9 if fine else 4); cp = o + zs[:, None] * fw
    # cushion insert: channels across the seat, each its own sewn tube
    iw = w * .58; kc = channels if fine else 2; zz = np.linspace(.03, dep - .05, kc + 1)
    b0 = c + (0, -.03, -.165); hs = np.linspace(.06, back - .04, 9 if fine else 4); bp = b0 + hs[:, None] * bu
    kb = channels + 1 if fine else 2; hh = np.linspace(.08, back - .10, kb + 1)
    if fine:   # one upholstered body: cushion, back and bolsters sewn together (seat_body)
        seat_body(p, c, w, back, lea, insert, thread, tilt=tilt, dep=dep, side=side, seed=int(rng.integers(1 << 30)), floors=FLOORS)
    else:   # far off: the simple shapes
        for k in range(kc):
            a0, a1 = zz[k], zz[k + 1]; m_ = (a0 + a1) / 2; q = o + fw * m_ - up_c * .028
            pod(p, [q - Xl * iw, q + Xl * iw], (a1 - a0) / 2 - .002, .030, fw, insert, 4, n, endr=.4, crease=60)
        for sx in (-1, 1):
            bx = sx * (iw + (w - iw) / 2); hb = np.linspace(.050, .062, len(zs)); hb[-2:] = [.060, .052]
            pod(p, [q + Xl * bx for q in cp - up_c * .010], (w - iw) / 2, hb, up_c, lea, 3.2, n, endr=.9, lean=np.c_[np.zeros(len(zs)), np.linspace(.008, .020, len(zs))])
        pod(p, [o + fw * (dep - .012) - up_c * .030 + Xl * x for x in (-iw, iw)], .022, .036, up_c, lea, 3.0, n, endr=.5)
        for k in range(kb):
            q = b0 + bu * (hh[k] + hh[k + 1]) / 2 + bf * .010; pod(p, [q - Xl * iw, q + Xl * iw], (hh[k + 1] - hh[k]) / 2 - .002, .032, bu, insert, 4, n, endr=.4, crease=60)
        for sx in (-1, 1):
            bx = sx * (iw + (w - iw) / 2); wrap = .035 + .030 * np.sin(np.linspace(.2, 2.6, len(hs)))
            pod(p, [q + Xl * bx - bf * .005 for q in bp], (w - iw) / 2, .055, bf, lea, 3.2, n, endr=.9, lean=np.c_[np.zeros(len(hs)), wrap])
        tq = b0 + bu * (back - .035) + bf * .005; pod(p, [tq - Xl * w * .82, tq + Xl * w * .82], .040, .048, bu, lea, 3.0, n, endr=.8)
    k_ = 1.12 if fine else .94   # the upholstered body's sides turn down under these: the pan and the back's shell close it off
    # (fine: seat_body's sides turn down to FLOORS below the cover, its underside 5 mm under that; the pan's top and
    # the shell's face sit 4 mm further: the cover meets them without cutting through. check_seats.py tests it.)
    ph = .020 if fine else .042; pz = .028 + .009 - FLOORS[0] + ph if fine else .085; sz = -.010 + .009 - FLOORS[1] + .026 if fine else .060
    _traced(p, "seat pan", "solid", lambda: pod(p, [o - up_c * pz + fw * dep * .5 + Xl * x for x in (-w * k_, w * k_)], dep * .50, ph, up_c, shell, 6, n, endr=.5))   # the pan beneath, its trim round it
    _traced(p, "back shell", "solid", lambda: pod(p, [b0 + bu * h_ - bf * sz for h_ in ((-.06 if fine else .04), back * .5, back - .01)], w * (1.24 if fine else .93), .026, bf, shell, 5, n, endr=.4))   # moulded back shell
    if headrest:   # two chrome posts in plastic guides, the headrest on them, its front face a step proud
        hb = b0 + bu * (back + .015)
        for sx in (-1, 1): g = hb + Xl * sx * .055; cyl(p, g - bu * .03, g + bu * .004, .011, DARK, 14, bevel=.002); cyl(p, g, g + bu * .085, .0055, CHR, 10)
        hc = hb + bu * .135 + bf * .015; pod(p, [hc - Xl * .115, hc + Xl * .115], .060, .042, bf, hide(lea), 3.0, n, endr=.95, lean=[(0, 0), (0, 0)], soft=sft(sag=0., crease=.0004, pitch=.06, pull=.003))
        if fine: stitch(p, [hc + Xl * x + bf * .040 + bu * .045 for x in np.linspace(-.09, .09, 9)], bf, thread)
    # frame, tracks and the side shield with the recline lever on the outboard side
    for sx in (-1, 1):
        r0 = c + (sx * w * .62, -.235, -.05); box(p, r0 + (0, 0, .10), (.016, .012, .27), STEEL, None, .003); box(p, r0 + (0, -.016, .10), (.020, .004, .29), DARK, None, .002)
        for dz in (-.15, .36): bolt(p, r0 + (0, -.010, dz), Yu, .006, STEEL)
    s0 = c + (side * (w * 1.061 + .022 if fine else w + .008), -.13, -.06)   # (fine: clear of the cover's side, 1.04 x 1.02 w; the shield is drawn 16 mm inward from here)
    _traced(p, "side shield", "solid", lambda: prism(p, fillet([(-.17, -.04), (.20, -.04), (.21, .06), (.0, .10), (-.17, .09)], .02, 4), s0, Zf, Yu, .016 * side, shell, .004))
    lv = s0 + (side * .018, .03, .12); pod(p, [lv, lv + (0, .012, .085)], .008, .013, Xl, BLK, 3, 14, endr=.9)
    if side: lathe(p, [(.020, 0), (.020, .012), (0, .016)], s0 + (side * .018, .06, -.10), Xl * side, BLK, 18)   # the lumbar knob


# --- dash ---------------------------------------------------------------------------------------------------------

def bench(p, c, w, back, C, fine=True, tilt=20, dep=.46):
    """The rear seat in the same trim as the front buckets: two places of sewn channels each between its bolsters and
    a centre section, piping down every seam, a front roll, a top roll across the full width, stitching."""
    lea = in_(C.get("lea", (.06, .06, .065)), C.get("sheen", .25)); ins = in_(C.get("two", C.get("lea", (.06, .06, .065))), C.get("sheen", .25) * .6); th = C.get("thread", (.62, .60, .55))
    c = np.asarray(c, float); n = 28 if fine else 10; a = np.radians(tilt)
    fw = unit((0, .08, 1.)); up_c = unit(np.cross(fw, Xl)); up_c = up_c if up_c[1] > 0 else -up_c
    bu = np.array([0, np.cos(a), -np.sin(a)]); bf = np.array([0, np.sin(a), np.cos(a)])
    o = c + (0, -.105, -.12); pw = w / 2 - .01; iw = pw * .60
    zs = np.linspace(0, dep, 9 if fine else 4); cp = o + zs[:, None] * fw
    b0 = c + (0, -.03, -.165); hs = np.linspace(.06, back - .04, 9 if fine else 4); bp = b0 + hs[:, None] * bu
    kc = 5 if fine else 2; zz = np.linspace(.03, dep - .05, kc + 1); kb = 6 if fine else 2; hh = np.linspace(.08, back - .12, kb + 1)
    if fine and C.get("era") == "modern":
        # Round 6: the bench in the front seats' style, each place one upholstered body (seat_body) with softer
        # bolsters (a rear seat holds you less), the outer one the worn side you slide in by; the two places meet
        # at a sewn crease, a centre filler under it, the base and the back's back trimmed like the rest.
        tr = C.get("trim", LEATHER); col = C.get("lea", (.06, .06, .065))
        lea_t = trim_look(col, tr) if tr else lea; ins_t = trim_look(C.get("two", col), C.get("trim2", tr)) if tr else ins
        rng = np.random.default_rng(int(abs(c[2]) * 1000) + 11)
        sw_ = (w / 2 - .004) / (1.04 * 1.02)   # each place's half width: its side stops 4 mm short of the middle
        global GRID
        g0_ = GRID; GRID = GRID_REAR or GRID
        for xc in (w / 2, -w / 2):   # (floors: on the base's top and the back's back, below)
            seat_body(p, c + Xl * xc, sw_, back, lea_t, ins_t, th, tilt=tilt, dep=dep, side=1 if xc > 0 else -1, seed=int(rng.integers(1 << 30)), bol=.55, ins_w=.56)
        GRID = g0_
        shell = trim_look(DARK[1], MOULDED)
        _traced(p, "bench base", "solid", lambda: pod(p, [o - up_c * (.028 + .009 - FLOORS[0] + .020) + fw * dep * .5 + Xl * x for x in (-w * 1.02, w * 1.02)], dep * .50, .020, up_c, lea_t, 6, n, endr=.5))   # the base
        _traced(p, "bench back", "solid", lambda: pod(p, [b0 + bu * h_ - bf * (-.010 + .009 - FLOORS[1] + .022) for h_ in (.02, back * .5, back - .02)], w * 1.02, .022, bf, shell, 5, n, endr=.4))   # the back's own back
        for sx in (-1, 1):    # a seat-belt buckle at each place's inboard side, in the crease
            q = o + Xl * sx * .06 + up_c * .02 + fw * .01; box(p, q, (.012, .030, .008), BLK, None, .003); box(p, q + (0, .028, 0), (.010, .004, .006), CHR, None, .001)
        return
    for xc in (w / 2, -w / 2):
        X = Xl * xc
        for k in range(kc):   # cushion channels
            q = o + X + fw * (zz[k] + zz[k + 1]) / 2 - up_c * .026; pod(p, [q - Xl * iw, q + Xl * iw], (zz[k + 1] - zz[k]) / 2 - .002, .028, fw, ins, 4, n, endr=.4, crease=60)
        for k in range(kb):   # back channels
            q = b0 + X + bu * (hh[k] + hh[k + 1]) / 2 + bf * .010; pod(p, [q - Xl * iw, q + Xl * iw], (hh[k + 1] - hh[k]) / 2 - .002, .030, bu, ins, 4, n, endr=.4, crease=60)
        for sx in (-1, 1):    # the bolster either side of the place (the outer ones fuller), piping in each seam
            bw = (pw - iw) / 2 + (.006 if sx * xc > 0 else 0); bx = sx * (iw + bw)
            pod(p, [q + X + Xl * bx for q in cp - up_c * .010], bw, np.linspace(.040, .050, len(zs)), up_c, lea, 3.2, n, endr=.9)
            pod(p, [q + X + Xl * bx - bf * .005 for q in bp], bw, .045, bf, lea, 3.2, n, endr=.9, lean=np.c_[np.zeros(len(hs)), .012 + .014 * np.sin(np.linspace(.2, 2.6, len(hs))) * (sx * xc > 0)])
            line(p, [q + X + Xl * sx * (iw + .002) + up_c * .008 for q in cp[1:-1]], .0040, lea); line(p, [q + X + Xl * sx * (iw + .002) + bf * .038 for q in bp[1:-1]], .0040, lea)
            if fine: stitch(p, [q + X + Xl * sx * (iw + .014) + bf * .046 for q in bp[1:-1]], bf, th); stitch(p, [q + X + Xl * sx * (iw + .014) + up_c * .040 for q in cp[1:-1]], up_c, th)
    pod(p, [o + fw * (dep - .012) - up_c * .030 + Xl * x for x in (-w * .97, w * .97)], .022, .036, up_c, lea, 3.0, n, endr=.5)   # front roll
    pod(p, [o - up_c * .080 + fw * dep * .5 + Xl * x for x in (-w, w)], dep * .48, .042, up_c, lea, 6, n, endr=.5)   # the base, trimmed like the rest
    tq = b0 + bu * (back - .045) + bf * .004; pod(p, [tq - Xl * w * .97, tq + Xl * w * .97], .045, .050, bu, lea, 3.0, n, endr=.8)   # top roll
    pod(p, [b0 + bu * h_ - bf * .055 for h_ in (.04, back * .5, back - .03)], w, .022, bf, lea, 5, n, endr=.4)   # the back's own back
    if fine: stitch(p, [tq + Xl * x + bf * .046 + bu * .02 for x in np.linspace(-w * .92, w * .92, 24)], bf, th)
    for sx in (-1, 1):        # a seat-belt buckle at each place's inboard side, in the crease
        q = o + Xl * sx * .06 + up_c * .02 + fw * .01; box(p, q, (.012, .030, .008), BLK, None, .003); box(p, q + (0, .028, 0), (.010, .004, .006), CHR, None, .001)


def dash(p, S, C, w, fine=True):
    """A padded modern dash: top roll, binnacle hood over the dials, centre stack, knee pads, glovebox lid."""
    n = 28 if fine else 10; zd, dy, hx = C["dash"], C["dashy"], C.get("hx", .37); fy = C["floor"]; W_ = w - .045   # (the ends stop short of the door cards, which swing past them)
    top = trim_look(C.get("dtop", (.19, .19, .19)), SOFT); face = C.get("dface", DARK) if isinstance(C.get("dface"), tuple) and len(C["dface"]) == 3 and isinstance(C["dface"][0], int) else C.get("dface", DARK)
    lo = trim_look(C.get("dlow", (.16, .16, .162)), MOULDED); thread = C.get("thread", (.55, .54, .50)); trimlk = C.get("decor", trim_look((.66, .66, .67), BRUSHED))
    cowl = S.get("_cowl", dy + .2); yt = min(dy + .035, cowl - .04)
    xs = np.linspace(-W_, W_, 17 if fine else 5); bow = lambda x: -.05 * (x / W_) ** 2
    # the dash moulding itself: one closed section swept door to door (windscreen base, padded top, the roll over
    # its face, the face, the knee pads, its underside back to the firewall), its ends rounded off against the doors
    ya = cowl - .035 - dy; dd = C.get("ddep", .27)   # (how far forward it runs to the windscreen's foot: less where the wheel sits far forward)
    def section(x):
        k = np.clip((abs(x) - .12) / .10, 0, 1); kd = np.exp(-((x - hx) / .20) ** 4)   # the face steps down to the stack in the middle
        P = [(dd, ya), (.12 * dd / .27, .030 + .012 * kd), (-.010, .036 + .016 * kd), (-.060, .022), (-.074, -.012), (-.058, -.046), (-.068, -.060), (-.074, -.150),
             (-.060, -.215 - .02 * (1 - k)), (-.010, -.262 - .03 * (1 - k)), (.10 * dd / .27, -.255), (dd, -.20)]
        return catmull(np.array(P), 4, closed=True)
    xs_ = np.linspace(-W_, W_, 41 if fine else 9); R = []
    for i, x in enumerate(xs_):
        pr = section(x); ce = pr.mean(0); e = min(i, len(xs_) - 1 - i); sc = [.72, .88, .96][e] if e < 3 else 1.   # rounded ends
        pr = ce + (pr - ce) * sc; R.append(np.c_[np.full(len(pr), x), dy + pr[:, 1], zd + pr[:, 0] + bow(x)])
    loft(p, R, face, cap0=True, cap1=True, crease=40, flip=_inside_out(R))
    # each end of the moulding closed by its own end panel (round 8: the open-door view showed a bare block end):
    # a soft-touch plate a little inside the end's outline, a shut line round it, and on the driver's end the
    # fuse cover's shut line and its finger notch
    for side in (1, -1):
        x0 = side * W_; pr = section(x0); ce = pr.mean(0); pr = ce + (pr - ce) * .72 * .86
        o = np.array([x0, dy, zd + bow(x0)]); poly = np.c_[pr[:, 1], pr[:, 0]]
        prism(p, poly, o, Yu, Zf, side * .005, top, .002)
        ring = np.array([o + (side * .0052, y, z) for y, z in np.r_[poly, poly[:1]]]); line(p, ring, .0011, BLK, 5)
        if side * hx > 0 and fine:
            fz, fyy = ce[0] - .02, ce[1] - .04; q = fillet(np.array([(-.045, -.03), (.045, -.03), (.045, .03), (-.045, .03)]), .3, 4)
            line(p, [o + (side * .0054, fyy + b_, fz + a_) for a_, b_ in np.r_[q, q[:1]]], .0008, BLK, 4)
            box(p, o + (side * .0055, fyy + .03, fz), (.0012, .004, .012), BLK, None, .0005)
    # knee pads: a soft-touch bolster across the face under the dials and one under the glovebox, each sewn along
    # its top edge, with the shut line where it meets the moulding
    for kx, kw, ky in ((hx, .20, -.178), (-.40, .17, -.190)):
        k_ = np.linspace(kx - kw, kx + kw, 19); row = np.array([(x, dy + ky, zd - .079 + bow(x)) for x in k_])
        pod(p, row, .022, .040, unit((0, 1., .15)), top, 3.2, n, endr=.9)
        line(p, row + (0, .044, .006), .0022, BLK, 5)
        if fine: stitch(p, row + (0, .030, -.020), unit((0, .15, -1.)), thread)
    TOP = [r for r in R]; mk = lambda j, d: np.array([r[j] for r in R[2:-2]]) + d
    # the padded top as its own soft skin over the moulding, and the seam where it meets the face, stitched
    for x0, x1 in ((-W_ + .02, W_ - .02),):
        roll = np.array([(x, dy + .006, zd - .028 + bow(x)) for x in np.linspace(x0, x1, 25)]); pod(p, roll, .042, .030, Yu, top, 3.0, n, endr=.9, lean=np.c_[np.zeros(25), .012 * np.exp(-((roll[:, 0] - hx) / .20) ** 4)])
        if fine: stitch(p, roll + (0, -.004, -.043), unit((0, .2, -1.)), thread)
    line(p, [(x, dy - .052, zd - .060 + bow(x)) for x in np.linspace(-W_ + .03, W_ - .03, 25)], .0035, BLK)   # the shut line under the roll
    # binnacle hood over the dials: an arched cowl, and the dial panel set back under it
    gc = np.array([hx, dy + .012, zd - .104]); gnz = unit(np.array([0, .25, -1.])); Bn = frame(gnz)
    hood = [gc + (.205 * np.sin(t), .058 * np.cos(t) + .030, -.030 * np.cos(t) - .004) for t in np.linspace(-1.40, 1.40, 15)]
    pod(p, hood, .032, .012, unit((0, 1., .35)), top, 3.5, n, endr=.8)   # the hood, out over the dials
    pod(p, [gc + Bn[:, 0] * x - gnz * .024 for x in (-.19, .19)], .070, .022, gnz, BLK, 6, n, endr=.5)   # the dial tub it covers
    box(p, gc - gnz * .004, (.192, .066, .002), BLK, Bn, .008)
    box(p, gc - gnz * .006, (.205, .074, .002), in_(C.get("gsur", (.20, .20, .205)), .55), Bn, .010)   # the satin panel round the dials, apart from the pad over them
    # the glovebox lid: its shut line, its latch
    gb = np.array([-.42, dy - .105, zd - .072 + bow(-.42)]); nf = unit((0, .1, -1.)); Bg = frame(nf)
    q = [gb + Bg[:, 0] * a_ * .15 + Bg[:, 1] * b_ * .045 + nf * .002 for a_, b_ in fillet(np.array([(-1, -1), (1, -1), (1, 1), (-1, 1)]), .2, 4)]; tube(p, np.r_[q, q[:1]], .0022, BLK, 5)
    box(p, gb + Bg[:, 1] * .030 + nf * .006, (.040, .007, .006), trimlk, Bg, .003); box(p, gb + Bg[:, 1] * .030 + nf * .010, (.030, .004, .003), BLK, Bg, .001)
    cw = np.array(C["wheel"]); sh = [cw + (0, -.080, .10), cw + (0, -.100, .21)]; pod(p, sh, .050, .036, Yu, lo, 3, n, endr=.6)
    # the centre stack: from the roll down to the console, a screen at the top, the climate below it
    sp = [(0, dy - .05, zd - .045), (0, dy - .18, zd - .055), (0, dy - .32, zd - .02), (0, fy + .23, zd + .05)]
    pod(p, catmull(np.array(sp), 3), .115, .040, Zf, in_(C.get("stack", (.25, .25, .255)), .75), 5, n, endr=.5)   # the stack in its own gloss black, so it parts from the dash round it
    nz = unit(np.array([0, .25, -1.])); B = frame(nz); sc = np.array([0, dy - .095, zd - .094])
    # the make's screen (C["screen"]): "stack" in the stack under the roll (default), "float" a tablet standing on the
    # dash top, "none" (the car keeps its own: a handed-over cabin's screen stays where its maker put it)
    scr = C.get("screen", "stack")
    if scr == "stack":
        box(p, sc, (.090, .052, .006), BLK, B, .005); box(p, sc + nz * .0065, (.082, .045, .0006), look(LAMP, (.018, .022, .028), 4.0), B)
        nav_page(p, sc + nz * .0071, nz, .082, .045, fine)
    elif scr == "float":
        nzf = unit(np.array([0, .18, -1.])); Bf = frame(nzf); fc_ = np.array([0, dy + .095, zd - .020])
        box(p, fc_, (.130, .060, .007), BLK, Bf, .006); box(p, fc_ + nzf * .0075, (.122, .053, .0006), look(LAMP, (.018, .022, .028), 4.0), Bf)
        nav_page(p, fc_ + nzf * .0081, nzf, .122, .053, fine)
        box(p, np.array([0, dy + .035, zd - .012]), (.040, .030, .012), BLK, Bf, .006)   # its foot on the dash top
    if fine:   # vents either side of the screen and at each end: chrome surround, slats, a thumb tab
        # the make's vents (C["vents"]): "rect" chrome-ringed boxes (default), "round" eyeball vents in turned rings
        # (the German makers), "band" one slim slot across the middle (and boxes at the ends)
        vst = C.get("vents", "rect")
        if vst == "band":
            vc = np.array([0, dy - .040, zd - .090]); box(p, vc, (.215, .013, .010), trimlk, B, .004); box(p, vc + nz * .004, (.209, .009, .010), BLK, B, .002)
            for k in range(3): box(p, vc + nz * .012 + B[:, 1] * (-.005 + .005 * k), (.205, .0011, .006), DARK, B)
            for k in range(-3, 4): box(p, vc + nz * .014 + B[:, 0] * k * .060, (.0012, .009, .005), DARK, B)
        for vx in ((-W_ + .11, W_ - .11) if vst == "band" else (-.165, .165, -W_ + .11, W_ - .11)):
            vc = np.array([vx, dy - .065, zd - .088 + bow(vx) * .8])
            if vst == "round":
                lathe(p, [(.036, 0), (.036, .010), (.031, .012), (.030, .004)], vc, -nz, trimlk, 36); lathe(p, [(.029, .002), (.029, .008)], vc, -nz, BLK, 32)
                ball(p, vc + nz * .006, (.026, .026, .012), BLK, 24, 8, .9)
                for k in range(4): box(p, vc + nz * .016 + B[:, 1] * (-.012 + .008 * k), (.022, .0012, .003), DARK, B)
                box(p, vc + nz * .020, (.004, .007, .004), trimlk, B, .001)
                continue
            box(p, vc, (.048, .028, .010), trimlk, B, .006); box(p, vc + nz * .004, (.042, .022, .010), BLK, B, .003)
            for k in range(5): box(p, vc + nz * .012 + B[:, 1] * (-.016 + .008 * k), (.040, .0013, .006), DARK, B)
            box(p, vc + nz * .016, (.004, .006, .004), trimlk, B, .001)
        cc = np.array([0, dy - .235, zd - .088]); nz2 = unit(np.array([0, .05, -1.])); B2 = frame(nz2)
        box(p, cc, (.098, .050, .006), in_((.06, .06, .065), .3), B2, .005)
        if C.get("climate", "knobs") == "buttons":   # two knobs either side of a lit read-out, a row of keys (the 2010s)
            dsp = cc + nz2 * .0062; box(p, dsp, (.032, .014, .0006), look(LAMP, (.012, .016, .022), 4.0), B2)
            if fine: text(p, "72", .012, dsp + nz2 * .0004 + B2[:, 0] * -.012, B2[:, 0], B2[:, 1], look(LAMP, (.85, .92, 1.), 4.0), 0); text(p, "AUTO", .0055, dsp + nz2 * .0004 + B2[:, 0] * .014, B2[:, 0], B2[:, 1], look(LAMP, (.85, .92, 1.), 4.0), 0)
        for dx in ((-.072, .072) if C.get("climate", "knobs") == "buttons" else (-.060, 0, .060)):   # climate knobs, a knurled ring each, a pointer
            k0 = cc + B2[:, 0] * dx + nz2 * .006; lathe(p, [(.022, 0), (.022, .016), (.019, .020), (0, .021)], k0, nz2, trimlk, 28); lathe(p, [(.0225, .003), (.0225, .012)], k0, nz2, BLK, 28)
            box(p, k0 + nz2 * .0215 + B2[:, 1] * .012, (.0015, .006, .0003), look(LAMP, (1., .45, .15), 4.0), B2)
        for k in range(6): box(p, cc + B2[:, 0] * (-.075 + .030 * k) + B2[:, 1] * -.038 + nz2 * .006, (.011, .006, .004), DARK, B2, .002)
        # the panel's print: temperature blue to red round the first knob, fan speeds round the second, the vents'
        # settings round the third, and each button's label
        ink_ = in_((.80, .80, .78)); pz = cc + nz2 * .0100
        for a_, col_ in ((-.026, (.10, .30, .85)), (.026, (.85, .14, .08))): box(p, pz + B2[:, 0] * (-.060 + a_) + B2[:, 1] * .026, (.006, .0016, .0002), in_(col_), B2)
        for i_, ch_ in enumerate("0123"): text(p, ch_, .0070, pz + B2[:, 0] * (.026 * np.cos(np.radians(140 - 33 * i_))) + B2[:, 1] * (.028 * np.sin(np.radians(140 - 33 * i_))), B2[:, 0], B2[:, 1], ink_, .0002)
        for i_, ch_ in enumerate(("FACE", "FEET", "DEF")): text(p, ch_, .0050, pz + B2[:, 0] * (.060 + .022 * np.cos(np.radians(135 - 45 * i_))) + B2[:, 1] * (.030 * np.sin(np.radians(135 - 45 * i_))), B2[:, 0], B2[:, 1], ink_, .0002)
        for k, lab_ in enumerate(("A/C", "MAX", "REC", "AUTO", "R", "OFF")): text(p, lab_, .0052, cc + B2[:, 0] * (-.075 + .030 * k) + B2[:, 1] * -.038 + nz2 * .0102, B2[:, 0], B2[:, 1], ink_, .0002)
        hz_ = sc + B[:, 1] * .068 + nz * .004; box(p, hz_, (.016, .010, .006), BLK, B, .003); prism(p, np.array([[-.007, -.005], [.007, -.005], [0, .007]]), hz_ + nz * .0065, B[:, 0], B[:, 1], .0012, look(PLAIN, (.75, .05, .04), 0, -1), 0)
    # the dials, each sunk in its own hood (Halden's cue)
    gs = C.get("gauges", "two"); fc, ink = C.get("gface", (.09, .09, .095)), C.get("gink", (.9, .9, .85)); gn = gnz; gz = gc + gnz * .001
    # the make's dials (C["dials"]): "hooded" each big dial sunk in its own hood (default, Halden's cue), "flat" two
    # dials flush under the one hood with a lit read-out between them (the 2010s family car), "digital" one screen
    dl = C.get("dials", "hooded")
    if gs in ("two", "three") and dl == "digital":
        box(p, gz, (.175, .060, .004), BLK, Bn, .004); box(p, gz + gn * .0045, (.168, .054, .0006), look(LAMP, (.012, .014, .018), 4.0), Bn)
        if fine:
            ring_c = look(LAMP, C.get("glow", (.85, .25, .12)), 4.0); wht = look(LAMP, (.88, .90, .92), 4.0)
            for dx, r_ in ((.095, .046), (-.095, .046)): torus(p, gz + gn * .0052 + Bn[:, 0] * dx, gn, r_, .0016, ring_c, 56, 5)
            text(p, "0", .034, gz + gn * .0052 + Bn[:, 0] * -.095, Bn[:, 0], Bn[:, 1], wht, 0); text(p, "MPH", .008, gz + gn * .0052 + Bn[:, 0] * -.095 - Bn[:, 1] * .024, Bn[:, 0], Bn[:, 1], wht, 0)
            text(p, "P", .022, gz + gn * .0052 + Bn[:, 0] * .095, Bn[:, 0], Bn[:, 1], wht, 0)
            for k in range(14): box(p, gz + gn * .0052 + Bn[:, 0] * (-.026 + .004 * k) + Bn[:, 1] * -.040, (.0014, .004, .0003), wht if k < 9 else ring_c, Bn)
    elif gs in ("two", "three"):
        for dx, r_, lab, nd in ((.075, .055, [0, 1, 2, 3, 4, 5, 6, 7, 8], .12), (-.075, .055, [0, 20, 40, 60, 80, 100, 120, 140, 160], .03)):
            gauge(p, gz + (dx, 0, 0), gn, r_, lab, needle=nd, face=fc, ink=ink, fine=fine, bez=trimlk, lit=True)
            if dl == "hooded": lathe(p, [(.064, -.004), (.064, .030), (.061, .033), (.058, .004)], gz + (dx, 0, 0) - gn * .002, gn, top, 36 if fine else 10, a0=-25, a1=205)
        if dl == "flat":   # the read-out between them: trip, fuel range, the outside temperature
            box(p, gz + gn * .002, (.020, .040, .0006), look(LAMP, (.012, .016, .022), 4.0), Bn)
            if fine: text(p, "412", .009, gz + gn * .0026 + Bn[:, 1] * .012, Bn[:, 0], Bn[:, 1], look(LAMP, (.85, .90, .95), 4.0), 0); text(p, "38F", .007, gz + gn * .0026 - Bn[:, 1] * .014, Bn[:, 0], Bn[:, 1], look(LAMP, (.85, .90, .95), 4.0), 0)
        for i, (lab, nd) in enumerate(((["E", "", "F"], .7), (["C", "", "H"], .5))):
            if dl != "digital": gauge(p, gz + ((-1) ** i * .165, -.012, .004), gn, .024, lab, (200, -20), nd, fc, ink, fine=fine, bez=trimlk, lit=True)


# --- console --------------------------------------------------------------------------------------------------------

def nav_page(p, o, nz, w, h, fine=True):
    """The centre screen's navigation page, lit with the ignition: Shy Town's street grid with a diagonal avenue, the
    lake along one side with the shore drive beside it, a park, the route in blue to a flag, the car's arrow, a bar
    with the time and the outside temperature, and the next turn with its distance and street name."""
    R = -Xl; U = unit(np.cross(nz, R)); L = lambda col: look(LAMP, col, 4.0)
    Bf = np.c_[R, U, nz]
    def seg(a, b, wd, col, lay):   # a flat lit strip from a to b (screen u, v), wd its half-width, lay its layer
        a, b = np.asarray(a, float), np.asarray(b, float); d = b - a; ln = np.hypot(*d)
        if ln < 1e-5: return
        t = d / ln; Bs = np.c_[R * t[0] + U * t[1], -R * t[1] + U * t[0], nz]; m_ = (a + b) / 2
        box(p, o + R * m_[0] + U * m_[1] + nz * (.0001 + lay * .00016), (ln / 2 + wd, wd, .00006), L(col), Bs)
    top, bot = h - .009, -h + .015                               # the map between the status bar and the turn panel
    shore = lambda v: .040 + .010 * np.sin(v * 70 + .6) + .006 * np.sin(v * 190)   # the lake's edge (screen u)
    vs = np.linspace(bot, top, 14 if fine else 5)
    for v0, v1 in zip(vs[:-1], vs[1:]):                           # the lake, strip by strip out to the screen's edge
        u0 = shore((v0 + v1) / 2); box(p, o + R * (u0 + w) / 2 + U * (v0 + v1) / 2 + nz * .00008, ((w - u0) / 2, (v1 - v0) / 2 + .0002, .00005), L((.06, .17, .33)), Bf)
    box(p, o + R * -.040 + U * .010 + nz * .00010, (.014, .009, .00005), L((.08, .22, .11)), Bf)   # a park
    if fine:
        for u in np.arange(-w + .006, .060, .0105):            # the grid: thin side streets, every ~8th a main road in amber
            vt = top if u < .02 else min(top, top)
            seg((u, bot), (u, vt), .0006 if round((u + w) / .0105) % 4 else .0009, (.42, .45, .48) if round((u + w) / .0105) % 4 else (.80, .62, .26), 1 + (round((u + w) / .0105) % 4 == 0))
        for v in np.arange(bot + .004, top, .0090):
            ue = shore(v) - .003; seg((-w, v), (ue, v), .0006 if round((v - bot) / .009) % 3 else .0009, (.42, .45, .48) if round((v - bot) / .009) % 3 else (.80, .62, .26), 1 + (round((v - bot) / .009) % 3 == 0))
        seg((-w + .004, bot + .004), (.010, top - .003), .0008, (.80, .62, .26), 3)   # the diagonal avenue
        sv = np.linspace(bot, top, 18); [seg((shore(a) - .0045, a), (shore(b) - .0045, b), .0012, (.95, .74, .30), 4) for a, b in zip(sv[:-1], sv[1:])]   # the shore drive
    route = [(-.030, bot + .006), (-.030, -.004), (.009, -.004), (.009, .015), (shore(.015) - .0045, .015), (shore(.024) - .0045, .024)]
    for a, b in zip(route[:-1], route[1:]): seg(a, b, .0015, (.16, .62, 1.0), 6)
    f = np.array(route[-1]); seg(f, f + (0, .007), .0005, (.9, .9, .9), 7); seg(f + (.0015, .0062), f + (.004, .0062), .0012, (.95, .25, .2), 7)   # the flag
    c0 = np.array(route[0]) + (0, .002)
    seg(c0 + (-.0035, -.004), c0 + (0, .003), .0011, (.95, .95, .95), 8); seg(c0 + (.0035, -.004), c0 + (0, .003), .0011, (.95, .95, .95), 8)   # the car's arrow
    # status bar and the next-turn panel
    box(p, o + U * (h - .0045) + nz * .00012, (w, .0045, .00005), L((.015, .016, .02)), Bf)
    box(p, o + U * (-h + .0075) + nz * .00012, (w, .0075, .00005), L((.015, .016, .02)), Bf)
    box(p, o + R * (-w + .019) + U * (-h + .0075) + nz * .00020, (.018, .0062, .00005), L((.05, .30, .62)), Bf)
    q = np.array((-w + .009, -h + .0055)); seg(q, q + (0, .0065), .0010, (.95, .95, .95), 9); seg(q + (0, .0065), q + (.0055, .0065), .0010, (.95, .95, .95), 9)   # turn right
    tx = lambda s_, size, u, v, col, al="LEFT": text(p, s_, size, o + R * u + U * v, R, U, L(col), .0016, align=al, bold=.04)
    tx("0.3 mi", .0060, -w + .017, -h + .0072, (.95, .95, .95)); tx("LAKE SHORE THRIVE", .0055, -w + .041, -h + .0072, (.85, .87, .9))
    tx("8:30", .0058, -w + .004, h - .0047, (.85, .87, .9)); tx("62\u00b0F", .0058, w - .004, h - .0047, (.85, .87, .9), "RIGHT")


def console(p, C, lea, thread, fine=True):
    """Tunnel console from the stack back between the seats: gear boot, cup holders, a stitched armrest lid."""
    n = 28 if fine else 10; fy, hz, hy, zd = C["floor"], C["hip"][0], C["hip"][1], C["dash"]; tun = C.get("tunnel", .12); hx, sw = abs(C.get("hx", .37)), C.get("sw", .25)
    xc = min(.095, hx - sw - .02); y0 = fy + tun; yt = hy + .05; trimlk = C.get("decor", trim_look((.66, .66, .67), BRUSHED)); face = trim_look(C.get("dlow", (.16, .16, .162)), MOULDED)
    if xc < .05: return
    path = [(0, (y0 + yt) / 2, z) for z in np.linspace(hz - .30, zd + .02, 8)]; Hh = np.linspace((yt - y0) / 2, (yt - y0) / 2 - .02, 8)
    pod(p, path, xc, Hh, Yu, face, 6, n, endr=.4, lean=np.c_[np.zeros(8), np.linspace(0, -.015, 8)])
    top = yt - .01; lid = [(0, top + .020, z) for z in (hz - .28, hz - .06)]; pod(p, lid, xc + .006, .022, Yu, lea, 3.5, n, endr=.9)   # armrest lid
    if fine: stitch(p, [(sx * (xc - .004), top + .042, z) for sx in (-1, 1) for z in ([hz - .29, hz - .05] if sx < 0 else [hz - .05, hz - .29])], Yu, thread)
    # shifter: chrome ring, wrinkled leather boot, lever, knob with the shift pattern on its top
    g0 = np.array([0, top + .003, hz + .14])
    if C.get("shift", "manual") == "auto":
        # an automatic's selector: a gloss plate with the gate cut in it, P R N D lit beside the slot, the lever in a
        # brush seal, its grip a padded handle with the release button on the driver's side
        plate = in_(C.get("stack", (.08, .08, .085)), .8); box(p, g0 + (0, .004, 0), (.050, .004, .085), plate, None, .010)
        box(p, g0 + (.004, .0085, -.010), (.007, .0008, .055), BLK, None, .0008)
        lv = g0 + (.004, .008, .030); cyl(p, lv, lv + (0, .075, -.010), .008, DARK, 12)
        kb = lv + (0, .095, -.016); pod(p, [kb + (0, -.024, .010), kb + (0, .014, -.006)], .020, .028, Zf, lea, 3.0, 22, endr=.9)
        box(p, kb + (.024 * np.sign(C.get("hx", .37)), .002, .004), (.004, .008, .010), trimlk, None, .002)
        if fine:
            for i, ch_ in enumerate("PRND"): text(p, ch_, .0075, g0 + (-.026, .0087, .052 - .022 * i), Xl, -Zf, look(LAMP, (1., .97, .9), 4.0), .0002)
    else:
        torus(p, g0, Yu, .052, .006, trimlk, 36, 8)
        prof = [(.050, 0)] + [(.050 - .030 * t + .004 * np.sin(t * 9 * np.pi), .075 * t) for t in np.linspace(.08, 1, 12)] + [(.012, .080)]
        lathe(p, prof, g0, Yu, lea, 28); cyl(p, g0 + (0, .078, 0), g0 + (0, .13, -.012), .007, CHR, 10)
        kb = g0 + (0, .15, -.014); ball(p, kb, (.024, .028, .026), C.get("knoblk", BLK), 22, 14, .9); cyl(p, kb + (0, .025, 0), kb + (0, .029, 0), .016, trimlk, 20)
        if fine:
            for i, ch_ in enumerate(C.get("gears", "12345R")): text(p, ch_, .006, kb + (-.008 + .008 * (i % 3), .0295, .006 - .010 * (i // 3)), Xl, -Zf, WHT, .0002)
    # cup holders ahead of the lid, a switch row by the shifter
    for k, dz in enumerate((-.03, .05)):
        cq = np.array([0, top + .002, hz + dz]); torus(p, cq, Yu, .036, .004, DARK, 28, 6); cyl(p, cq, cq - (0, .07, 0), .033, BLK, 22)
    for k in range(3): box(p, (-.040 + .040 * k, top + .002, hz + .25), (.012, .004, .016), BLK, None, .003)
    # the parking brake: a padded handle, its button, the slot in the console it rises out of
    h0 = np.array([xc * .0, top + .005, hz - .02])
    box(p, (xc + .004, (y0 + top) / 2, hz + .10), (.003, (top - y0) / 2 - .02, .10), trimlk, None, .002)   # bright strip down each side
    box(p, (-xc - .004, (y0 + top) / 2, hz + .10), (.003, (top - y0) / 2 - .02, .10), trimlk, None, .002)


# --- door cards -------------------------------------------------------------------------------------------------------

def _even(pts):
    """A run of points probed off a card, smoothed to a gentle curve (the probe's own facets would make it wave)."""
    P = np.asarray(pts, float)
    if len(P) < 4: return P
    t = np.linspace(0, 1, len(P)); return np.stack([np.polyval(np.polyfit(t, P[:, k], 2), t) for k in range(3)], 1)


def door_card(c, p, at, mid, ln, y1, lea, insert, thread, yr):
    """On a door's inner card (at(z, y, o) -> point, inward normal): stitched top roll, armrest, pull cup,
    switch pod, speaker grille, map pocket."""
    import dress
    trimlk = c.S["cab"].get("decor", trim_look((.66, .66, .67), BRUSHED)); n = 24
    # top roll along the belt
    pts = [at(z_, y1 - .055, .020)[0] for z_ in np.linspace(mid - ln * .44, mid + ln * .34, 10)]   # (stops short of the dash end the door swings past); pts = _even([q for q in pts if q is not None])
    if len(pts) > 3:
        nn = at(mid, y1 - .055)[1]; pod(p, pts, .026, .022, Yu, lea, 3.0, n, endr=.8); stitch(p, [q + nn * .019 + (0, .012, 0) for q in pts], nn, thread)
    # insert panel between the roll and the armrest
    # (a grid probed off the card itself, so the panel follows the card's curve both ways: a straight pod across
    # the card's tumblehome cut into it along one edge)
    fine = True; zs = np.linspace(mid - ln * .36, mid + ln * .30, 16); ys = np.linspace(y1 - .238, y1 - .102, 9)
    G = [[at(z_, y_, 0.) for z_ in zs] for y_ in ys]
    if all(q[0] is not None for row in G for q in row):
        Q = np.array([[q[0] for q in row] for row in G]); Nn = unit(np.array([[q[1] for q in row] for row in G]).reshape(-1, 3)).reshape(Q.shape)
        Q = np.stack([_even(r) for r in Q]); Q = np.stack([_even(cl) for cl in Q.transpose(1, 0, 2)], 1)   # smoothed both ways (the card's facets)
        su, sv = np.meshgrid(np.linspace(-1, 1, len(zs)), np.linspace(-1, 1, len(ys))); puff = (1 - su ** 8) * (1 - sv ** 4)   # padded: full in the middle, down to the card at the edge
        S_ = Q + Nn * (.0045 + .0075 * puff)[..., None]; g = Surf.grid(S_); g = g if (g.N @ Nn.reshape(-1, 3).mean(0)).mean() > 0 else Surf(g.P, -g.N, g.T[:, ::-1]); g.put(p, insert)
        ring = np.r_[S_[0], S_[1:, -1], S_[-1, ::-1], S_[-2:0:-1, 0]]; nr = np.r_[Nn[0], Nn[1:, -1], Nn[-1, ::-1], Nn[-2:0:-1, 0]]
        tube(p, np.r_[ring, ring[:1]] - np.r_[nr, nr[:1]] * .001, .0040, lea, 6)   # the piping round its edge, sat on the card
        if fine:
            for r_, k in ((S_[1], Nn[1]), (S_[-2], Nn[-2])): stitch(p, r_ + k * .0025, k[len(k) // 2], thread)
    # armrest: a padded roll that swells toward its front, the pull cup sunk behind it, switches on top
    q0, nn = at(mid, y1 - .26, .0)
    if q0 is None: return
    pts = [at(z_, y1 - .26, .045)[0] for z_ in np.linspace(mid - ln * .30, mid + ln * .22, 8)]; pts = _even([q for q in pts if q is not None])
    if len(pts) > 3:
        pod(p, pts, np.linspace(.030, .042, len(pts)), .030, Yu, lea, 3.2, n, endr=.9); stitch(p, [q + (0, .031, 0) + nn * .02 for q in pts], Yu, thread)
        cup = at(mid - ln * .18, y1 - .215, .028)[0]
        if cup is not None: pod(p, [cup + (0, 0, -.05), cup + (0, 0, .05)], .016, .022, Yu, BLK, 3, 18, endr=.9); line(p, [cup + nn * .016 + (0, .022, z) for z in np.linspace(-.05, .05, 6)], .003, trimlk)
        sq, sn = at(mid + ln * .12, y1 - .225, .04)
        if sq is not None and yr >= 1975: dress.door_switches(p, sq, sn, ln, yr)
    # the inside handle in a chrome cup ahead of the armrest
    hq, hn = at(mid + ln * .30, y1 - .13, .006)
    if hq is not None:
        pod(p, [hq + (0, 0, -.045), hq + (0, 0, .045)], .016, .010, hn, trimlk, 4, 18, endr=.9); pod(p, [hq + hn * .008 + (0, 0, -.030), hq + hn * .008 + (0, 0, .030)], .006, .006, hn, CHR, 3, 12, endr=.9)
    # speaker grille low and forward, a map pocket along the foot
    gq, gn = at(mid + ln * .26, y1 - .43, .004)
    if gq is not None and gq[1] > c.yb(mid) + .17:
        torus(p, gq, gn, .070, .005, trimlk, 40, 6); lathe(p, [(.068, 0), (0, .004)], gq, gn, trim_look((.16, .16, .165), MESH), 40)   # a perforated grille (drawn by the shader)
        B = frame(gn)
        for a_ in (45, 225):   # the two screws holding the card, either side of the grille
            sq = gq + B[:, 0] * .095 * np.cos(np.radians(a_)) + B[:, 1] * .095 * np.sin(np.radians(a_)); lathe(p, [(.0042, 0), (.0040, .0012), (.0025, .0022), (0, .0024)], sq, gn, in_((.10, .10, .10), .5), 16)
            box(p, sq + gn * .0024, (.0030, .0005, .0003), BLK, B)
    pq, pn = at(mid - ln * .12, y1 - .44, .022)
    if pq is not None and pq[1] > c.yb(mid) + .13:
        pod(p, [pq + (0, 0, -ln * .26), pq + (0, 0, ln * .14)], .018, .045, Yu, insert if False else in_((.04, .04, .043)), 5, n, endr=.6)
        stitch(p, [pq + pn * .019 + (0, .045, z) for z in np.linspace(-ln * .24, ln * .12, 10)], pn, thread)


# --- floor -------------------------------------------------------------------------------------------------------------

def mats(p, C, maker="", fine=True):
    fy, zd, hx = C["floor"], C["dash"], abs(C.get("hx", .37)); mat = trim_look(C.get("matc", (.15, .15, .148)), CARPET) if fine else in_(C.get("matc", (.15, .15, .148))); bind = in_((.12, .12, .12))   # (sRGB: see DARK)
    for sx in (hx, -hx):
        o = np.array([sx, fy + .022, zd - .17]); poly = fillet([(-.20, -.23), (.20, -.23), (.18, .20), (-.18, .20)], .035, 5); prism(p, poly, o, Xl, -Zf, .006, mat, .002)
        pl = np.array([o + Xl * a + (0, .007, 0) - Zf * b for a, b in poly]); tube(p, np.r_[pl, pl[:1]], .004, bind, 6)
        if fine and maker: text(p, maker.split(" ")[0].upper(), .022, o + (0, .0068, -.16), Xl, -Zf, tone((.5, .5, .52)), .0004)


def build(p, S, w, fine=True):
    """Everything the era cabin adds to parts.cabin's floor: seats, dash, console, mats."""
    C = S["cab"]; tr = C.get("trim", LEATHER) if fine else 0
    lea = trim_look(C.get("lea", (.06, .06, .065)), tr) if tr else in_(C.get("lea", (.06, .06, .065)), C.get("sheen", .25))
    ins = trim_look(C.get("two", C.get("lea", (.06, .06, .065))), C.get("trim2", tr)) if tr else in_(C.get("two", C.get("lea", (.06, .06, .065))), C.get("sheen", .25) * .6)
    th = C.get("thread", (.62, .60, .55))
    hz, hy = C["hip"]; hx = abs(C.get("hx", .37)); sw = C.get("sw", .25)
    for sx in (hx, -hx): bucket(p, (sx, hy, hz), sw, C.get("sback", .62), lea, ins, th, fine=fine, side=1 if sx > 0 else -1, headrest=C.get("headrest", True))
    if C.get("rear") is not None and C.get("rear_buckets"):
        for sx in (hx - .02, -hx + .02): bucket(p, (sx, hy + .02, C["rear"]), sw - .01, C.get("sback", .62) * .9, lea, ins, th, fine=fine, side=0, headrest=True)
    dash(p, S, C, w, fine); console(p, C, lea, th, fine); mats(p, C, S.get("maker", ""), fine)


# --- the upholstered seat body ----------------------------------------------------------------------------------------

def _upholster(p, path, U, Sx, prof, looks, stitch_x=(), thread=None, pipe_x=(), pipe=None):
    """One upholstered surface: cross-sections along path (N x 3) whose shape across is prof(i, x) (height along
    U[i] at side offset x along Sx[i]), cut into strips at the seams (looks: [(x0, x1, look)], sharing the points on
    each seam, so a seam is a tight sewn valley with no gap). stitch_x: seam offsets to sew a row of thread along."""
    P = np.asarray(path, float); m = len(P); rows = []
    def at(i, x): return P[i] + Sx[i] * x + U[i] * prof(i, x)
    for x0, x1, lk in looks:
        n = max(6, int(abs(x1 - x0) / GRID) + 1); xs = np.linspace(x0, x1, n)
        R = np.array([[at(i, x) for x in xs] for i in range(m)])
        a, b, c = R[m // 2, n // 2], R[m // 2 + 1, n // 2], R[m // 2, n // 2 + 1]   # wound so the cover faces out (along U)
        flip = np.dot(np.cross(b - a, c - a), U[m // 2]) > 0   # (loft winds its rings the other way round: round 7 found
        # every cover built inside out, drawn in the game only by the reversed copies pack.face_out added)
        loft(p, R, lk, closed=False, crease=62, flip=bool(flip))
        # the cover's underside, 5 mm in (the foam's back, dark): seen from below or behind the seat is solid, and
        # the cover isn't a single sheet that would need a second, reversed side (which shadows itself in blotches)
        loft(p, R - U[:, None, :] * .005, BLK, closed=False, crease=62, flip=not bool(flip))
        rows.append(R)
    # ...and its edges closed between the two, so the cover is a closed slab: a sight line can't slip into the gap and
    # see it from behind, so pack.face_out never gives it a reversed second side (a doubled sheet shadows itself in
    # torn black patches, round 7; check_seats.py counts them)
    first, last = rows[0], rows[-1]
    _close(p, first[:, 0], first[:, 0] - U * .005, -Sx[0])
    _close(p, last[:, -1], last[:, -1] - U * .005, Sx[0])
    top0 = np.concatenate([r[0] for r in rows]); top1 = np.concatenate([r[-1] for r in rows])
    _close(p, top0, top0 - U[0] * .005, P[0] - P[1])
    _close(p, top1, top1 - U[-1] * .005, P[-1] - P[-2])
    if thread is not None:
        for x in stitch_x:
            pts = np.array([at(i, x) for i in range(m)]); stitch(p, pts + U * .0006, U, thread)
    for x in pipe_x:   # the welt sewn into the seam: a cord a few millimetres thick, lying in the valley
        pts = np.array([at(i, x) for i in range(m)]); line(p, pts + U * .0018, .0024, pipe)


def _close(p, A, B, out):
    """A narrow wall from edge A down to edge B (two point rows), facing out (a direction)."""
    A, B = np.asarray(A, float), np.asarray(B, float); k = len(A); i = np.arange(k - 1)
    T = np.r_[np.c_[i, i + 1, k + i + 1], np.c_[i, k + i + 1, k + i]]; V = np.vstack([A, B])
    nrm = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]).sum(0)
    p.add(V, T if nrm @ np.asarray(out, float) > 0 else T[:, ::-1], BLK, 62)


def _floor(h, f, k=.004):
    """h, but never below f: a smooth maximum (k m wide), so the cover rounds onto what it lies on."""
    d = h - f; return f + .5 * (d + np.sqrt(d * d + k * k))


def seat_body(p, c, w, back, lea, insert, thread, tilt=16, dep=.50, side=1, fine=True, seed=1, bol=1.0, ins_w=.52,
              floors=None, reach=1.02):
    """A bucket seat as one upholstered body (the coordinator's round 6 note, from real seats): the bolsters rise out
    of the cushion, widest and fullest low down, thinning to an edge, and meet the insert at a tight sewn valley;
    the cushion's front rolls over and down; the back's top rolls over backward; the cover sags and creases where
    you sit and the entry bolster is the worn one; sewn channels across the insert; stitching beside every seam.
    floors: how far (m) the cover's sides may turn down below the cushion's and the back's surface before they lie
    on the parts under them (the pan's top, the back shell's face, a few mm proud of them): a cover that turned
    down further cut through those parts and showed their plastic in torn black patches (round 6c). reach: how
    far out the sides go, in bolster widths (they stop short of the pan's and the shell's edges)."""
    rng = np.random.default_rng(seed); c = np.asarray(c, float); a = np.radians(tilt); floors = floors or FLOORS
    fw = unit((0, .10, 1.)); up_c = unit(np.cross(fw, Xl)); up_c = up_c if up_c[1] > 0 else -up_c
    bu = np.array([0, np.cos(a), -np.sin(a)]); bf = np.array([0, np.sin(a), np.cos(a)])
    iw = w * ins_w; W = w * 1.04
    wear = trim_look(lea[1], WORN) if lea[2] == LEATHER else lea
    def creases(k, Lr, pitch, amp):
        cs = np.sort(rng.uniform(.08, .92, k)) * Lr; ws = rng.uniform(.004, .007, k); am = rng.uniform(.5, 1, k) * amp; sk = rng.uniform(-.25, .25, k)
        return lambda s, x: sum(-a_ * np.exp(-((s - c_ - sk_ * x) / w_) ** 2) + .3 * a_ * np.exp(-((s - c_ - sk_ * x) / (3 * w_)) ** 2) for c_, w_, a_, sk_ in zip(cs, ws, am, sk))
    def bolster(ax, hb, bw):   # height across a bolster from the valley (ax = iw) out to the side, where it turns down under the trim
        t = np.clip((ax - iw) / bw, 0, 1.2)
        q = np.clip(t / .55, 0, 1); rise = -.010 + (hb + .010) * (3 * q ** 2 - 2 * q ** 3) ** .6   # a wedge rising out of the valley
        fall = np.where(t > .55, (hb + .050) * ((t - .55) / .45) ** 2.2, 0)   # turning down under the side trim
        return rise - fall
    def insert_h(ax, s_, grooves, gd=.0075, gw=.0030):
        h = .004 * (1 - (ax / iw) ** 2) - .010 * (ax / iw) ** 8   # crowned, drawn down into the valley at its sides
        g = 0
        for g_ in grooves: g = max(g, np.exp(-((s_ - g_) / gw) ** 2)) if np.isscalar(s_) else np.maximum(g, np.exp(-((s_ - g_) / gw) ** 2))
        return h - gd * g * (1 - (ax / iw) ** 6)
    # --- cushion: back edge tucked under the backrest, flat run, front roll over and down
    r = .040; run = np.linspace(-.03, dep - r, int((dep - r + .03) / GRID) + 1); th = np.radians(np.linspace(0, 105, 18))[1:]
    o = c + (0, -.105, -.12) - up_c * .028
    P = [o + fw * s for s in run] + [o + fw * (dep - r) - up_c * r + fw * r * np.sin(t) + up_c * r * np.cos(t) for t in th]
    U = [up_c] * len(run) + [up_c * np.cos(t) + fw * np.sin(t) for t in th]
    S = np.r_[run, (dep - r) + r * th]; P, U = np.array(P), np.array(U); Sx = np.tile(Xl, (len(P), 1)); Lc = S[-1]
    kc = 5; zz = np.linspace(.03, dep - .06, kc + 1)[1:-1]; cr = creases(9, dep, .05, .0011); crb = creases(7, Lc, .05, .0018)
    sitk = np.clip(np.sin(np.pi * np.clip(S / dep, 0, 1)), 0, 1)
    front = np.clip((S - (dep - r)) / (r * 1.8), 0, 1)   # the bolsters fall away round the front roll
    ff = np.clip((S - (dep - r - .06)) / .06, 0, 1)   # (the sides' floor comes up before the roll starts)
    def cush(i, x):
        ax = abs(x); s_ = S[i]
        if ax <= iw:
            return insert_h(ax, s_, zz) - .011 * sitk[i] * (1 - (ax / iw) ** 2) + cr(s_, x) * sitk[i] * (1 - front[i])
        entry = (x > 0) == (side > 0)
        hb = (.030 + .014 * (S[i] / dep) if S[i] < dep else .044) * (1 - .75 * front[i]) * bol; bw = W - iw
        return _floor(bolster(ax, hb, bw) - (.006 if entry else .002) * sitk[i] + (crb(s_, x) if entry else .5 * crb(s_, x)) * (1 - front[i]), floors[0] * (1 - ff[i]) - .8 * r * ff[i])   # (round the front roll the sides turn down less than its radius, or the rows would cross)
    lk_in, lk_l, lk_r = vary(insert, rng), vary(wear if side < 0 else lea, rng), vary(wear if side > 0 else lea, rng)
    _traced(p, "cushion cover", "cover", lambda: _upholster(p, P, U, Sx, cush, [(-W * reach, -iw, lk_l), (-iw, iw, lk_in), (iw, W * reach, lk_r)], stitch_x=(-iw - .007, iw + .007) if fine else (), thread=thread if fine else None, pipe_x=(-iw, iw) if fine else (), pipe=lea))
    # --- back: from under the cushion's rear up, the top rolling over backward; bolsters full at the ribs, thin at the shoulders
    b0 = c + (0, -.03, -.165) + bf * .010; rb = .035; run = np.linspace(-.10, back - rb, int((back - rb + .10) / GRID) + 1); th = np.radians(np.linspace(0, 110, 18))[1:]
    P = [b0 + bu * s for s in run] + [b0 + bu * (back - rb) - bf * rb + bu * rb * np.sin(t) + bf * rb * np.cos(t) for t in th]
    U = [bf] * len(run) + [bf * np.cos(t) + bu * np.sin(t) for t in th]
    S = np.r_[run, (back - rb) + rb * th]; P, U = np.array(P), np.array(U); Sx = np.tile(Xl, (len(P), 1))
    kb = 6; hh = np.linspace(.08, back - .10, kb + 1)[1:-1]; crk = creases(6, back, .06, .0008); crs = creases(6, back, .05, .0012)
    low = np.clip(1 - np.maximum(S, 0) / back, 0, 1); top = np.clip((S - (back - rb)) / (rb * 1.6), 0, 1); tf = np.clip((S - (back - rb - .06)) / .06, 0, 1)
    def bk(i, x):
        ax = abs(x); s_ = S[i]; ribs = np.sin(np.pi * np.clip(s_ / back * .9 + .05, 0, 1)) ** .7
        iw_ = iw
        if ax <= iw_:
            return insert_h(ax * iw / iw_, s_, hh) - .006 * low[i] * (1 - (ax / iw_) ** 2) + crk(s_, x) * low[i]
        hb = (.035 + .075 * ribs * (.55 + .45 * low[i])) * (1 - .6 * top[i]) * bol; bw = (W - iw) * (1.15 - .35 * (1 - low[i]))
        entry = (x > 0) == (side > 0)
        return _floor(bolster(iw + (ax - iw_) * (W - iw) / bw, hb, W - iw) + (crs(s_, x) if entry else .4 * crs(s_, x)) * (1 - top[i]), floors[1] * (1 - tf[i]) - .8 * rb * tf[i])   # (likewise over the top roll)
    lk_in, lk_l, lk_r = vary(insert, rng), vary(lea, rng), vary(lea, rng)
    _traced(p, "back cover", "cover", lambda: _upholster(p, P, U, Sx, bk, [(-W * reach, -iw, lk_l), (-iw, iw, lk_in), (iw, W * reach, lk_r)], stitch_x=(-iw - .007, iw + .007) if fine else (), thread=thread if fine else None, pipe_x=(-iw, iw) if fine else (), pipe=lea))
    return fw, up_c, bu, bf, o, b0
