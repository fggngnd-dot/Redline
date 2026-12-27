"""Supercar cabins: the era cabin kit (eracab.py) in its supercar form, for the Falke One and the ~20 handed-over
supercars that share its style (vvslov 12-25, "crazy detailed"; the coordinator's rule after the Falke One: model the
cabin new from real parts, reshapeable, not patched onto the model's own surfaces).

Every part is a closed shape placed from a cabin spec (FALKE below), so one kit reshapes to each car:
  - carbon-shell racing buckets: a moulded shell with wings round the cushion and the back, suede channels between
    leather bolsters, piping in every seam, an integrated head support with harness slots, a four-point harness
    lying in the seat with its cam-lock buckle, the shell on rails bolted to the floor;
  - a slim dash: a soft leather top roll stitched along its edge, a carbon band across its face, suede below, the
    driver's display under its own carbon hood (a lit page: rev band, speed, gear, fuel, temperature), a screen
    floating on the face (navigation page), round turbine vents, a glovebox shut line round the car's own lid;
  - a bridge console: carbon sides, a leather top stitched round its edge, a carbon spine arching over a storage
    tray, gear buttons, a red start button under a flip guard, a drive-mode dial, the armrest;
  - the steering column shroud, floor mats with their bound edges.

Everything carries uv.y -1 (no road mud or grime; the game's car-inside light).
"""
import numpy as np
import trim as TR
from parts import *
from eracab import pod, line, stitch, in_, nav_page, trim_look, LEATHER, SUEDE, CARPET, MOULDED, SOFT, BRUSHED, CARBON

# --- the Falke One --------------------------------------------------------------------------------------------------
FALKE = dict(
    hip=(.356, .332, .1653),          # driver's H-point (x, y, z); the passenger mirrors it
    floor=.164,                       # cabin floor height (the seat rails stand on it)
    sw=.245,                          # seat half width
    back=.70, tilt=22,                # seat back height above the H-point line, its lean (deg)
    dash_z=1.00, dash_y=.77, dash_w=.57,   # the dash face, its top, its half width (the doors swing past its ends)
    screen_base=((0, .777, 1.254), (.30, .767, 1.206), (.55, .791, 1.126)),   # the windscreen's foot (x, y, z)
    wheel=(.356, .67, .755), wheel_axis=(0, .4067, .9135),
    glovebox=(-.356, .556, 1.0117),   # the car's own glovebox lid hinge (its lid is a moving piece)
    console_w=.085,
    lea=(.34, .33, .31), lea_dash=(.13, .128, .126), suede=(.17, .166, .162), accent=(.04, .43, .40), thread=(.22, .78, .68),
    harness=(.82, .42, .06), maker="FALKE",
)


# --- materials ---------------------------------------------------------------------------------------------------------
def _trim(col, code):
    """A trim the shaders draw (eracab's codes: the scans for leather, suede, carpet; carbon's twill), in one colour."""
    c = np.asarray(col, float)
    return trim_look(c, code), lambda P, N: np.broadcast_to(c, (len(P), 3)).copy()


def _mats(C):
    # (sRGB colours, as everywhere in the packs: the vertex shader takes them to linear)
    return dict(lea=_trim(C["lea"], LEATHER), dlea=_trim(C.get("lea_dash", C["lea"]), SOFT), suede=_trim(C["suede"], SUEDE), accent=_trim(C["accent"], SUEDE),
                carbon=_trim(C.get("carbon", (.16, .16, .17)), CARBON), carpet=_trim(C.get("carpet", (.15, .145, .14)), CARPET), plastic=_trim(C.get("plastic", (.13, .13, .135)), MOULDED))


def skin(p, k0, mat):
    """Gives the chunks p added since k0 a trim material (its look and its patterned colour)."""
    lk, colf = mat
    for j in range(k0, len(p.ch)):
        P, N, C, M, U, T = p.ch[j]
        uv = (lk[2], lk[3] if lk[3] < -.5 else -1.)   # inside the car (uv.y -1): no road mud, the car-inside light
        p.ch[j] = (P, N, np.clip(colf(P, N), 0, 1), np.full(len(P), lk[0], np.int32), np.tile(uv, (len(P), 1)), T)


def _with(p, mat, fn, *a, **k):
    k0 = len(p.ch); fn(*a, **k); skin(p, k0, mat)


def strap(p, pts, nrm, w, lk, t=.0016):
    """A flat webbing strap along pts lying on a surface of normal nrm (one per point or one for all)."""
    P = np.asarray(pts, float); Nn = np.broadcast_to(np.asarray(nrm, float), P.shape)
    for a, b, n in zip(P[:-1], P[1:], Nn[:-1]):
        e = b - a; L = np.linalg.norm(e)
        if L < 1e-4: continue
        e = e / L; s = unit(np.cross(n, e)); u = np.cross(e, s); B = np.stack([s, u, e], 1)
        box(p, (a + b) / 2 + u * t, (w, t, L / 2 + .0015), lk, B)


# --- seats ---------------------------------------------------------------------------------------------------------------
def shell_seat(p, c, C, M, side=1, fine=True):
    """A carbon-shell racing bucket at H-point c (side +1 driver, -1 passenger: which side the harness buckle leans)."""
    c = np.asarray(c, float); n = 28 if fine else 10; w = C["sw"]; back = C["back"]; a = np.radians(C["tilt"])
    fw = unit((0, .12, 1.)); up_c = unit(np.cross(fw, Xl)); up_c = up_c if up_c[1] > 0 else -up_c
    bu = np.array([0, np.cos(a), -np.sin(a)]); bf = np.array([0, np.sin(a), np.cos(a)])
    o = c + (0, -.100, -.115); dep = .46; zs = np.linspace(0, dep, 9); cp = o + zs[:, None] * fw
    b0 = c + (0, -.04, -.17); hs = np.linspace(.05, back - .05, 10); bp = b0 + hs[:, None] * bu
    iw = w * .50; th = C["thread"]
    # the shell: pan under the cushion, its back, and the wings that wrap round both (one moulding, carbon)
    k0 = len(p.ch)
    pod(p, [o - up_c * .060 + fw * z for z in (.0, dep * .55, dep - .02)], w + .012, .018, up_c, DARK, 6, n, endr=.5)
    pod(p, [b0 + bu * h - bf * .062 for h in (.0, back * .45, back - .02)], w + .012, .018, bf, DARK, 6, n, endr=.5)
    for sx in (-1, 1):
        wing = np.linspace(.050, .095, len(zs)); wing[-2:] = [.085, .070]
        pod(p, [q + Xl * sx * (w + .004) - up_c * .010 for q in cp], .010, wing, up_c, DARK, 4, n, endr=.8, lean=np.c_[np.zeros(len(zs)), wing * .45])
        wb = .070 + .040 * np.sin(np.linspace(.2, 2.8, len(hs)))   # the back's wings come forward most at the ribs and the shoulders
        pod(p, [q + Xl * sx * (w + .004) - bf * .030 for q in bp], .010, wb, bf, DARK, 4, n, endr=.8, lean=np.c_[np.zeros(len(hs)), wb * .55])
    skin(p, k0, M["carbon"])
    # cushion: suede channels across it between leather bolsters, the middle channel in the accent colour
    kc = 6 if fine else 2; zz = np.linspace(.03, dep - .06, kc + 1)
    for k in range(kc):
        q = o + fw * (zz[k] + zz[k + 1]) / 2 - up_c * .020
        # (flat, boxy channels sewn edge to edge, a stitched seam between each: round ones read as rubber rollers)
        _with(p, M["suede"], pod, p, [q - Xl * iw, q + Xl * iw], (zz[k + 1] - zz[k]) / 2 - .003, .016, up_c, BLK, 7, n, endr=.35, crease=60)   # (half its depth along the seat, its thickness up)
        if fine and k: stitch(p, [o + fw * zz[k] - up_c * .006 + Xl * x for x in np.linspace(-iw + .01, iw - .01, 9)], up_c, th)
    q0 = o + fw * dep * .5 - up_c * .002; _with(p, M["accent"], pod, p, [q0 - fw * dep * .42, q0 + fw * dep * .40], .028, .0035, up_c, BLK, 4, n, endr=.8)   # the accent band down the middle
    for sx in (-1, 1):
        bx = sx * (iw + (w - iw) / 2); hb = np.linspace(.042, .060, len(zs)); hb[-2:] = [.058, .050]
        _with(p, M["lea"], pod, p, [q + Xl * bx for q in cp - up_c * .012], (w - iw) / 2, hb, up_c, BLK, 3.2, n, endr=.9, lean=np.c_[np.zeros(len(zs)), np.linspace(.010, .026, len(zs))])
        _with(p, M["accent"], line, p, [q + Xl * sx * (iw + .002) + up_c * .010 for q in cp[1:-1]], .0040, BLK)   # piping in the seam
        if fine: stitch(p, [q + Xl * sx * (iw + .014) + up_c * .046 for q in cp[1:-1]], up_c, th)
    _with(p, M["lea"], pod, p, [o + fw * (dep - .014) - up_c * .032 + Xl * x for x in (-iw, iw)], .020, .034, up_c, BLK, 3.0, n, endr=.5)   # front roll
    # back: channels up it between the wrap-round bolsters; the integrated head support with its harness slots
    kb = 7 if fine else 2; hh = np.linspace(.07, back - .26, kb + 1)
    for k in range(kb):
        q = b0 + bu * (hh[k] + hh[k + 1]) / 2 + bf * .012
        _with(p, M["suede"], pod, p, [q - Xl * iw, q + Xl * iw], (hh[k + 1] - hh[k]) / 2 - .003, .016, bf, BLK, 7, n, endr=.35, crease=60)
        if fine and k: stitch(p, [b0 + bu * hh[k] + bf * .026 + Xl * x for x in np.linspace(-iw + .01, iw - .01, 9)], bf, th)
    q0 = b0 + bu * (hh[0] + hh[-1]) / 2 + bf * .036; _with(p, M["accent"], pod, p, [q0 - bu * (hh[-1] - hh[0]) * .46, q0 + bu * (hh[-1] - hh[0]) * .46], .028, .0035, bf, BLK, 4, n, endr=.8)
    hs2 = hs[hs < back - .20]
    for sx in (-1, 1):
        bx = sx * (iw + (w - iw) / 2); wrap = .030 + .028 * np.sin(np.linspace(.2, 2.6, len(hs2)))
        _with(p, M["lea"], pod, p, [b0 + bu * h + Xl * bx - bf * .004 for h in hs2], (w - iw) / 2, .050, bf, BLK, 3.2, n, endr=.9, lean=np.c_[np.zeros(len(hs2)), wrap])
        _with(p, M["accent"], line, p, [b0 + bu * h + Xl * sx * (iw + .002) + bf * .040 for h in hs2[1:-1]], .0040, BLK)
        if fine: stitch(p, [b0 + bu * h + Xl * sx * (iw + .015) + bf * .050 for h in hs2[1:-1]], bf, th)
    # the head support: a padded leather pad across the shell's top, wings either side of the head
    hc = b0 + bu * (back - .10) + bf * .004
    _with(p, M["lea"], pod, p, [hc - Xl * w * .52, hc + Xl * w * .52], .085, .040, bu, BLK, 3.0, n, endr=.95)
    for sx in (-1, 1): _with(p, M["lea"], pod, p, [hc + Xl * sx * w * .78 - bu * .06, hc + Xl * sx * w * .78 + bu * .07], .030, .055, bf, BLK, 3.0, n, endr=.9, lean=[(0, .02), (0, .03)])
    if fine:
        stitch(p, [hc + Xl * x + bf * .040 - bu * .072 for x in np.linspace(-w * .48, w * .48, 12)], bf, th)
        text(p, C["maker"], .026, hc + bf * .0405 + bu * .012, Xl, bu, look(PLAIN, C["accent"], 0, -1), .0006, bold=.04)
    # harness slots through the shell under the head support, the shoulder straps coming out of them
    sl = [b0 + bu * (back - .225) + Xl * sx * .075 for sx in (-1, 1)]
    for q in sl: box(p, q + bf * .036, (.032, .008, .006), BLK, np.stack([Xl, bu, bf], 1), .003)
    hz = trim_look(C["harness"], 6); bk = o + fw * .17 + up_c * .012 + Xl * side * .012   # the buckle sits on the cushion's middle
    for k, q in enumerate(sl):
        down = [q + bf * .042 + bu * .01, b0 + bu * .30 + Xl * (q[0] - c[0]) * .90 + bf * .046, b0 + bu * .08 + Xl * (q[0] - c[0]) * .7 + bf * .050,
                o + fw * .05 + up_c * .010 + Xl * (q[0] - c[0]) * .5, bk + Xl * (q[0] - c[0]) * .25]
        strap(p, down, [bf, bf, (bf + up_c) / 2, up_c, up_c], .022, hz)
        adj = b0 + bu * .36 + Xl * (q[0] - c[0]) * .9 + bf * .052; box(p, adj, (.026, .006, .016), ALU, np.stack([Xl, bf, bu], 1), .002)   # the adjuster
    for sx in (-1, 1):   # lap straps from the shell's sides, the crotch strap from its front edge
        strap(p, [o + Xl * sx * (w - .03) + up_c * .034 + fw * .03, o + Xl * sx * (w * .55) + up_c * .020 + fw * .10, bk + Xl * sx * .03], up_c, .024, hz)
    strap(p, [o + fw * (dep - .03) + up_c * .004, o + fw * .30 + up_c * .010, bk], up_c, .020, hz)
    lathe(p, [(.038, 0), (.038, .010), (.034, .016), (0, .017)], bk + up_c * .004, up_c, ALU, 36)   # cam-lock buckle
    lathe(p, [(.018, 0), (.018, .004), (0, .005)], bk + up_c * .021, up_c, look(PLAIN, (.70, .05, .04), 0, -1), 24)
    # rails under the shell, bolted to the floor
    yf = C["floor"]
    for sx in (-1, 1):
        r0 = np.array([c[0] + sx * w * .62, yf + .012, o[2] + .20]); box(p, r0, (.016, .012, .27), STEEL, None, .003)
        for dz in (-.20, .22):
            q = r0 + (0, 0, dz); bolt(p, q + (0, .012, 0), Yu, .006, STEEL)
            top = o + fw * (q[2] - o[2]) - up_c * .078; top = np.array([q[0], top[1], q[2]])
            if top[1] > q[1] + .03: box(p, (q + top) / 2, (.010, (top[1] - q[1]) / 2, .022), STEEL, None, .002)   # the bracket up to the shell


# --- dash -------------------------------------------------------------------------------------------------------------
def _screen_base(C):
    S = np.array(C["screen_base"], float); xs = S[:, 0]
    return lambda x: (np.interp(abs(x), xs, S[:, 1]), np.interp(abs(x), xs, S[:, 2]))


def vent(p, c, nz, R=.034, fine=True):
    """A round turbine vent: brushed bezel, dark throat, twisted vanes round a knurled centre."""
    B = frame(nz); torus(p, c, nz, R, .0055, BRUSH, 36, 8)
    lathe(p, [(R, 0), (R * .96, -.030), (0, -.032)], c, nz, BLK, 32)
    for k in range(8 if fine else 4):
        t = k * np.pi / 4; d = B[:, 0] * np.cos(t) + B[:, 1] * np.sin(t); s = np.cross(nz, d)
        box(p, c - nz * .006 + d * R * .50, (R * .44, .0012, .008), DARK, np.stack([d, unit(s * .8 + nz * .6), unit(np.cross(d, s * .8 + nz * .6))], 1))
    lathe(p, [(.010, 0), (.010, .008), (0, .010)], c - nz * .002, nz, BRUSH, 20)


def dash(p, C, M, fine=True):
    zd, dy, W = C["dash_z"], C["dash_y"], C["dash_w"]; base = _screen_base(C); n = 28 if fine else 10; th = C["thread"]
    hx = C["hip"][0]; gx, gy, gz = C["glovebox"]
    xs = np.linspace(-W, W, 41 if fine else 9); bow = lambda x: .035 * (x / W) ** 2   # the ends sweep back toward the doors
    def section(x):
        by, bz = base(x); top = dy + .012 * np.exp(-((abs(x) - hx) / .22) ** 2)
        P = [(bz - .008, by - .010), (zd + .14, top + .002), (zd + .03, top + .010), (zd - .020, top + .002), (zd - .036, top - .022),   # top roll over the face
             (zd - .030, dy - .070), (zd - .016, dy - .084),                                                                       # the carbon band, a shadow line under it
             (gz - .004 - (dy - .100 - gy) * .17, dy - .100), (gz + .004, gy - .040),                                            # the lower face, through the glovebox hinge line
             (zd + .14, gy + .060), (bz + .02, gy + .070)]                                                                       # its underside back to the bulkhead
        return np.asarray(catmull(np.array(P), 3, closed=True))
    R = []
    for i, x in enumerate(xs):
        pr = section(x); ce = pr.mean(0); e = min(i, len(xs) - 1 - i); sc = [.70, .86, .95][e] if e < 3 else 1.
        pr = ce + (pr - ce) * sc; R.append(np.c_[np.full(len(pr), x), pr[:, 1], pr[:, 0] + bow(x)])
    k0 = len(p.ch); loft(p, R, BLK, cap0=True, cap1=True, crease=40); skin(p, k0, M["suede"])
    # the top roll: soft leather over the moulding, stitched along its front edge
    roll = np.array([(x, dy + .004 + .012 * np.exp(-((abs(x) - hx) / .22) ** 2), zd + .010 + bow(x)) for x in np.linspace(-W + .03, W - .03, 31)])
    _with(p, M["dlea"], pod, p, roll, .040, .016, Yu, BLK, 3.0, n, endr=.9)
    if fine: stitch(p, roll + (0, .000, -.041), unit((0, .3, -1.)), th)
    # the carbon band across the face, an accent line under it
    band = np.array([(x, dy - .045, zd - .036 + bow(x)) for x in np.linspace(-W + .05, W - .05, 31)])
    _with(p, M["carbon"], pod, p, band, .006, .024, Yu, BLK, 6, n, endr=.6)
    _with(p, M["accent"], line, p, band + (0, -.028, .004), .0022, BLK)
    # the driver's display under its carbon hood, tilted to the driver's eyes
    nz = unit(np.array([0, .30, -1.])); Bd = frame(nz); dc = np.array([hx, dy + .062, zd - .010])
    hood = [dc + (.175 * np.sin(t), .050 * np.cos(t) + .006, -.035 * np.cos(t) + .020) for t in np.linspace(-1.45, 1.45, 17)]
    _with(p, M["carbon"], pod, p, hood, .040, .010, unit((0, 1., .30)), BLK, 3.5, n, endr=.8)
    pod(p, [dc + Bd[:, 0] * x - nz * .022 for x in (-.165, .165)], .058, .020, nz, BLK, 6, n, endr=.5)   # the display's housing
    box(p, dc - nz * .001, (.158, .052, .002), BLK, Bd, .004)
    cluster(p, dc + nz * .0015, nz, Bd, C, fine)
    # the column shroud, from the wheel's hub into the dash
    wc, wa = np.array(C["wheel"]), unit(np.array(C["wheel_axis"]))
    pod(p, [wc + wa * .070, wc + wa * .16, wc + wa * .26], np.array([.040, .046, .056]), np.array([.036, .042, .050]), unit(np.cross(wa, Xl)), BLK, 3.0, n, endr=.6)
    for sx in (-1, 1):   # the stalks
        q = wc + wa * .085 + Xl * sx * .040; pod(p, [q, q + Xl * sx * .085 + (0, -.010, -.010)], .006, .008, Yu, DARK, 3, 12, endr=.9)
    # the screen floating on the face in the middle, the vents beside it and at the dash's ends
    nm = unit(np.array([0, .18, -1.])); Bm = frame(nm); sc = np.array([0, dy - .010, zd - .052])
    box(p, sc - nm * .010, (.030, .020, .010), DARK, Bm, .004)   # its mount
    box(p, sc, (.108, .062, .006), BLK, Bm, .004); box(p, sc + nm * .0065, (.100, .055, .0006), look(LAMP, (.045, .058, .072), 4.0), Bm)
    nav_page(p, sc + nm * .0071, nm, .100, .055, fine)
    for vx in (-.18, .18, -W + .10, W - .10):
        vc = np.array([vx, dy - .058, zd - .040 + bow(vx) * .9]); vent(p, vc, unit(np.array([np.sign(vx) * .12 * (abs(vx) > .3), .10, -1.])), .032, fine)
    # the glovebox lid's shut line round the car's own lid, the maker's name on the passenger side
    gq = [(gx + a_ * .172, gy + .002 + b_, gz - .005 - b_ * .17) for a_, b_ in ((-1, .0), (1, .0), (1, .094), (-1, .094), (-1, .0))]
    line(p, gq, .0022, BLK)
    if fine: text(p, C["maker"], .024, np.array([-.30, dy - .045, zd - .043 + bow(.30)]), Xl * -1, Yu, look(PLAIN, (.62, .64, .66), 0, -1), .0008, bold=.04)


def cluster(p, o, nz, B, C, fine=True):
    """The driver's display page: a rev band arching over the speed, the gear beside it, fuel and temperature bars,
    warning marks along the foot. All lit (LAMP kind 4: on while the car is driven)."""
    lit = lambda col: look(LAMP, col, 4.0)   # noqa: E731
    box(p, o, (.152, .047, .0004), lit((.020, .026, .034)), B)
    u, v = B[:, 0], B[:, 1]; acc = C["accent"]
    cz = o + nz * .0005 - v * .006
    for k in range(34):   # the rev band: ticks along an arc, white to the accent to red at the top
        t = np.radians(200 - 220 * k / 33); d = u * np.cos(t) + v * np.sin(t); col = (.92, .93, .95) if k < 22 else (acc if k < 28 else (.95, .10, .06))
        q = cz + d * .040; Bk = np.stack([d, np.cross(nz, d), nz], 1); box(p, q, (.0045 if k % 3 == 0 else .0028, .0010, .0003), lit(col), Bk)
    text(p, "0", .028, cz + nz * .0003, u, v, lit((.95, .96, .97)), .0002, bold=.02)
    text(p, "km/h", .006, cz + nz * .0003 - v * .022, u, v, lit((.55, .60, .62)), .0002)
    text(p, "N", .020, o + nz * .0008 + u * .085 + v * .004, u, v, lit(acc), .0002, bold=.03)
    for i, (lab, f) in enumerate((("FUEL", .72), ("TEMP", .45))):
        sx = -1 if i == 0 else 1; b0 = o + nz * .0008 + u * sx * .118 - v * .028
        for k in range(10): box(p, b0 + v * k * .0055, (.008, .0018, .0003), lit((.80, .84, .86) if k < f * 10 else (.12, .14, .16)), B)
        text(p, lab, .0045, b0 - v * .008, u, v, lit((.55, .60, .62)), .0002)
    for k, col in enumerate(((.10, .85, .30), (.95, .60, .05), (.95, .10, .06), (.20, .55, .95))):
        box(p, o + nz * .0008 - v * .040 + u * (-.030 + .020 * k), (.0040, .0028, .0003), lit(col), B)
    text(p, "SPORT", .006, o + nz * .0008 - u * .085 + v * .010, u, v, lit(acc), .0002)
    text(p, "8:30", .006, o + nz * .0008 - u * .085 - v * .006, u, v, lit((.80, .84, .86)), .0002)


# --- console -----------------------------------------------------------------------------------------------------------
def console(p, C, M, fine=True):
    """Bridge console: from the dash's middle down between the seats to the armrest."""
    n = 28 if fine else 10; xc = C["console_w"]; yf = C["floor"]; zd, dy = C["dash_z"], C["dash_y"]; hz = C["hip"][2]; th = C["thread"]
    zs = np.array([zd + .04, zd - .10, .70, .50, .30, hz + .02, hz - .14, hz - .30]); yt = np.array([dy - .17, dy - .27, .49, .44, .43, .43, .44, .44]); y0 = yf + .065
    path = np.c_[np.zeros(len(zs)), (y0 + yt) / 2, zs]; Hh = (yt - y0) / 2
    _with(p, M["carbon"], pod, p, path, xc, Hh, Yu, BLK, 6, n, endr=.4)
    # the leather top: a soft pad along its upper edge from the bridge back, stitched both sides
    tp = np.c_[np.zeros(6), yt[2:] + .006, zs[2:]]
    _with(p, M["lea"], pod, p, tp, xc - .006, .012, Yu, BLK, 3.5, n, endr=.8)
    if fine:
        for sx in (-1, 1): stitch(p, tp + (sx * (xc - .012), .012, 0), Yu, th)
    # the armrest lid, higher, at the back between the seats
    ar = [(0, .475, hz - .02), (0, .478, hz - .28)]; _with(p, M["lea"], pod, p, ar, xc + .004, .022, Yu, BLK, 3.5, n, endr=.9)
    if fine:
        for sx in (-1, 1): stitch(p, [(sx * (xc - .002), .499, z) for z in np.linspace(hz - .03, hz - .27, 10)], Yu, th)
    line(p, [(x, .466, hz - .01) for x in np.linspace(-xc, xc, 8)], .0025, BLK)   # its hinge line
    # the carbon spine: an arch from the dash over a storage tray to the console top, the controls on it
    sp = np.array([(0, dy - .14, zd - .02), (0, dy - .19, zd - .14), (0, dy - .245, .78), (0, .500, .62), (0, .462, .53)])
    spine = catmull(sp, 4)
    _with(p, M["carbon"], pod, p, spine, .042, .013, unit((0, 1., .55)), BLK, 5, n, endr=.6)
    _with(p, M["accent"], line, p, spine + (0, .014, 0), .0018, BLK)
    tray = np.array([0, .445, .80]); box(p, tray, (.060, .004, .085), in_((.03, .03, .033)), None, .004)   # the storage tray under it, rubber-lined
    for dz in (-.05, .05): box(p, tray + (0, .006, dz), (.050, .0015, .002), BLK, None)
    # on the spine: the gear buttons, the start button under its flip guard, the drive-mode dial
    def on_spine(t):
        i = int(np.clip(t * (len(spine) - 1), 0, len(spine) - 2)); a, b = spine[i], spine[i + 1]; e = unit(b - a)
        nup = unit(np.cross(e, Xl)); nup = nup if nup[1] > 0 else -nup; return a, nup, e
    for k, lab in enumerate(("R", "N", "D")):
        q, nu, e = on_spine(.30 + .09 * k); Bq = np.stack([Xl, -e, nu], 1)
        box(p, q + nu * .015, (.016, .010, .004), DARK, Bq, .003); text(p, lab, .011, q + nu * .0195, -Xl, -e, look(LAMP, (.92, .93, .95), 4.0), .0003, bold=.03)
    q, nu, e = on_spine(.12); Bq = np.stack([Xl, -e, nu], 1)
    cyl(p, q + nu * .012, q + nu * .020, .016, BRUSH, 28); cyl(p, q + nu * .020, q + nu * .024, .012, look(PLAIN, (.75, .04, .03), .3, -1), 24)
    text(p, "START", .0045, q + nu * .0243, -Xl, -e, WHT, .0002)
    box(p, q + nu * .034 + e * .012, (.019, .002, .020), look(PLAIN, (.65, .05, .04), .5, -1), np.stack([Xl, nu, e], 1) @ np.array([[1, 0, 0], [0, .82, -.57], [0, .57, .82]]), .002)   # the flip guard, tipped up
    q, nu, e = on_spine(.62)
    lathe(p, [(.024, 0), (.024, .014), (.021, .018), (0, .019)], q + nu * .012, nu, BRUSH, 36); lathe(p, [(.0245, .002), (.0245, .010)], q + nu * .012, nu, BLK, 36)
    box(p, q + nu * .0315 - e * .012, (.0015, .006, .0003), look(LAMP, C["accent"], 4.0), np.stack([Xl, -e, nu], 1))
    for k, lab in enumerate(("WET", "SPORT", "RACE")):
        a_ = np.radians(-50 + 50 * k); d = -e * np.cos(a_) + Xl * np.sin(a_)
        text(p, lab, .0042, q + nu * .0125 + d * .036, unit(np.cross(nu, d)) * -1, d, look(LAMP, (.80, .84, .86), 4.0), .0002)
    # a row of switches across the console's top, ahead of the armrest
    for k in range(4):
        q = np.array([-.045 + .030 * k, .438, .40]); box(p, q, (.010, .004, .016), DARK, None, .003); box(p, q + (0, .005, .008), (.006, .002, .003), look(LAMP, C["accent"], 4.0), None)


# --- floor ---------------------------------------------------------------------------------------------------------------
def mats(p, C, M, fine=True):
    yf = C["floor"]; hx = C["hip"][0]
    for sx in (hx, -hx):
        o = np.array([sx, yf + .006, .86]); poly = fillet([(-.17, -.26), (.17, -.26), (.16, .24), (-.16, .24)], .035, 5)
        k0 = len(p.ch); prism(p, poly, o, Xl, -Zf, .005, BLK, .002); skin(p, k0, M["carpet"])
        pl = np.array([o + Xl * a + (0, .0055, 0) - Zf * b for a, b in poly]); _with(p, M["dlea"], tube, p, np.r_[pl, pl[:1]], .0035, BLK, 6)
        if fine: text(p, C["maker"], .020, o + (0, .0058, .21), Xl, -Zf, look(PLAIN, C["accent"], 0, -1), .0004)
        if sx > 0:   # a heel pad under the pedals on the driver's side
            box(p, o + (-.02, .004, -.20), (.09, .002, .06), in_((.10, .10, .105), .3), None, .002)
            for k in range(-4, 5): box(p, o + (-.02 + .019 * k, .0065, -.20), (.004, .0008, .055), in_((.16, .16, .17), .3), None)


def build(p, C, fine=True):
    """The whole cabin into part p: two seats, the dash, the console, the mats."""
    M = _mats(C); hx, hy, hz = C["hip"]
    for sx in (1, -1): shell_seat(p, (sx * hx, hy, hz), C, M, side=sx, fine=fine)
    dash(p, C, M, fine); console(p, C, M, fine); mats(p, C, M, fine)
    return p
