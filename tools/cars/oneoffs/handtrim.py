"""The cabin trim pass for a handed-over car (detail raise, round 3): material panels over its own dash, console,
door cards, seats, pillars and floor (trim.skin), stitching along the seats' seams (trim.seam_stitch), and the
fittings a model usually leaves as dark shapes: turbine vents, a switch panel, drilled pedal faces, a pedal box.

trim(m, spec) adds to the pack dict m in place (body and door chunks) and returns the triangles added.
A spec names each surface by a box its piece fits inside (pieces = connected parts of the mesh), what it becomes,
and where on it (by height or by the way it faces).
"""
import sys
import numpy as np
sys.path.insert(0, '/tmp/bar')
import trim as TR
from kit import Part
from parts import cyl, box, torus, lathe, frame, bolt, unit
from looks import tone, metal, BRUSH, STEEL, BLK, CHR, ALU, RUB, look, PLAIN

THREAD = (.22, .78, .68)

FALKE = {
    "thread": THREAD,
    # (piece box lo, hi), part, rule, material, stitched
    "panels": [
        # the dash top: soft leather, stitched along its edges
        (((-.70, .68, .90), (.70, .88, 1.36)), "body", None, ("leather", (.095, .088, .082)), True),
        # the dash face: a carbon band across the top, suede below it
        (((-.70, .42, .93), (.70, .70, 1.37)), "body", ("y>", .60), ("carbon",), False),
        (((-.70, .42, .93), (.70, .70, 1.37)), "body", ("y<", .60), ("suede", (.205, .198, .190)), True),
        # the console: carbon sides, leather on top
        (((-.12, .14, .05), (.12, .66, 1.07)), "body", ("side", .6), ("carbon",), False),
        (((-.12, .14, .05), (.12, .66, 1.07)), "body", ("up", .6), ("leather", (.40, .39, .37)), True),
        (((-.11, .28, .01), (.11, .37, .29)), "body", ("up", .6), ("leather", (.40, .39, .37)), True),   # the armrest
        # the seats: suede bolsters (the faces that turn sideways), carbon on the shells' backs
        (((-.62, .15, .00), (-.10, .35, .53)), "body", ("side", .45), ("leather", (.40, .39, .37)), True),
        (((.10, .15, .00), (.62, .35, .53)), "body", ("side", .45), ("leather", (.40, .39, .37)), True),
        (((-.62, .20, -.26), (-.10, .79, .11)), "body", ("side", .45), ("leather", (.40, .39, .37)), True),
        (((.10, .20, -.26), (.62, .79, .11)), "body", ("side", .45), ("leather", (.40, .39, .37)), True),
        (((-.59, .17, -.33), (-.12, .79, -.02)), "body", ("back", .3), ("carbon",), False),
        (((.12, .17, -.33), (.59, .79, -.02)), "body", ("back", .3), ("carbon",), False),
        # the pillars and roof rails: suede
        (((-.69, .81, -.41), (-.49, 1.15, .94)), "body", None, ("suede", (.150, .146, .140)), False),
        (((.49, .81, -.41), (.69, 1.15, .94)), "body", None, ("suede", (.150, .146, .140)), False),
        # the floor: carpet, tunnel sides and footwells
        (((-.98, .09, -.89), (.98, .28, .96)), "body", ("cabin",), ("carpet", (.200, .192, .182)), False),
        # the lower dash under the carbon band, each side of the console: suede, whichever piece it's part of
        (((-.66, .36, .90), (-.13, .60, 1.40)), "body", ("tri", "y<", .60), ("suede", (.205, .198, .190)), True),
        (((.13, .36, .90), (.66, .60, 1.40)), "body", ("tri", "y<", .60), ("suede", (.205, .198, .190)), True),
        # the kick panels: carbon on the footwells' side walls
        (((.46, .12, .82), (.80, .47, 1.40)), "body", ("tri",), ("carbon",), False),
        (((-.80, .12, .82), (-.46, .47, 1.40)), "body", ("tri",), ("carbon",), False),
        # the door cards: leather above the armrest line, a suede insert, carbon below
        (((.44, .20, -.29), (.85, .84, 1.00)), "door_front_L", ("y>", .66), ("leather", (.40, .39, .37)), True),
        (((.44, .20, -.29), (.85, .84, 1.00)), "door_front_L", ("band", .50, .66), ("suede", (.205, .198, .190)), True),
        (((.44, .20, -.29), (.85, .84, 1.00)), "door_front_L", ("y<", .50), ("carbon",), False),
        (((-.85, .20, -.29), (-.44, .84, 1.00)), "door_front_R", ("y>", .66), ("leather", (.40, .39, .37)), True),
        (((-.85, .20, -.29), (-.44, .84, 1.00)), "door_front_R", ("band", .50, .66), ("suede", (.205, .198, .190)), True),
        (((-.85, .20, -.29), (-.44, .84, 1.00)), "door_front_R", ("y<", .50), ("carbon",), False),
    ],
    # stitching along the seats' own seams (cushions and backs)
    "seams": [((-.62, .15, -.27), (-.10, .80, .54)), ((.10, .15, -.27), (.62, .80, .54))],
    "vents": [(.555, .63), (-.555, .63)],              # turbine vents in the dash's ends: x, height
    "switches": (0.0, .52, .70),                        # the switch panel on the console: x, z from, z to
    "pedals": ("pedal_brake", "pedal_throttle"),
    "pedal_box": ((.18, .52, 1.20), (.44, .62, 1.33)),
    "cabin_z": (-.40, 1.40),
    # the dash's shapes: the cowl over the driver's screens (x0, x1, top y, back z, depth), the passenger blade
    # (x0, x1, height), the padded knee layer (height from, to), the footwell edge welt
    "dash": dict(cowl=(.20, .52, .79, .975, .085), blade=(-.62, -.08, .605), knee=(.47, .58), welt=True),
}


def _mat(desc):
    import os
    if os.environ.get("TRIMDBG"):
        c = {"leather": (.9, .1, .1), "suede": (.1, .9, .1), "carpet": (.9, .9, .1), "carbon": (.1, .3, .9)}[desc[0]]
        return TR.leather(c)
    # the shaders draw them (eracab's trim codes: the leather, suede and carpet scans, carbon's twill), one colour each
    import supercab
    if desc[0] == "leather": return supercab._trim(desc[1], 1)
    if desc[0] == "suede": return supercab._trim(desc[1], 3)
    if desc[0] == "carpet": return supercab._trim(desc[1], 4)
    return supercab._trim(desc[1] if len(desc) > 1 else (.16, .16, .17), 11)


def _pieces(P, T):
    from comps import comps
    lab, k = comps(P, T)
    order = np.argsort(lab); bounds = np.searchsorted(lab[order], np.arange(k + 1))
    lo = np.full((k, 3), np.inf); hi = np.full((k, 3), -np.inf)
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if len(idx):
            Q = P[T[idx].ravel()]; lo[i], hi[i] = Q.min(0), Q.max(0)
    return lab, lo, hi


def trim(m, spec, verbose=True):
    added = {}
    cache = {}
    taken = {}   # triangles an earlier panel already covers: never skinned twice (two skins in one place flicker)
    def pieces(part):
        if part not in cache: cache[part] = _pieces(m[part][0], m[part][5])
        return cache[part]
    for (blo, bhi), part, rule, desc, stitched in spec["panels"]:
        P, N, C, M, U, T = m[part]; lab, lo, hi = pieces(part)
        blo, bhi = np.array(blo), np.array(bhi)
        inbox = np.where(np.all(lo >= blo - 1e-4, 1) & np.all(hi <= bhi + 1e-4, 1))[0]
        sel = np.isin(lab, inbox)
        if rule and rule[0] == "tri":     # any triangles in the box, whatever piece they're part of
            cen = P[T].mean(1); sel = np.all(cen >= blo, 1) & np.all(cen <= bhi, 1); rule = rule[1:] or None
        if rule and rule[0] == "cabin":   # the floor's big piece: only its cabin part
            cen = P[T].mean(1); z0, z1 = spec["cabin_z"]
            big = np.where(np.ptp(np.stack([lo, hi]), 0).max(1) > 1.0)[0]
            sel = np.isin(lab, big) & (cen[:, 2] > z0) & (cen[:, 2] < z1) & (cen[:, 1] < .30) & (np.abs(cen[:, 0]) < .60)
        # only the dark plain surfaces: coloured inserts, glow strips, metal and screens stay as the car has them
        sel &= (M[T[:, 0]] == PLAIN) & (C[T[:, 0]].max(1) < .16)
        sel &= ~taken.setdefault(part, np.zeros(len(T), bool))
        tris = np.where(sel)[0]
        if not len(tris):
            if verbose: print("TRIM none", part, desc[0], rule); continue
        A, B, Cc = P[T[tris, 0]], P[T[tris, 1]], P[T[tris, 2]]; fn = TR._unit(np.cross(B - A, Cc - A))
        fn *= np.sign((fn * N[T[tris]].sum(1)).sum(1))[:, None]
        # only faces that look into the cabin (not a panel's hidden back or the floor's underside)
        cen = (A + B + Cc) / 3
        if rule and rule[0] == "cabin": face = fn[:, 1] > .25
        elif rule and rule[0] == "back": face = np.ones(len(fn), bool)
        else: face = (fn * TR._unit(np.array([0, .55, .35]) - cen)).sum(1) > -.15
        tris, fn, A, B, Cc = tris[face], fn[face], A[face], B[face], Cc[face]
        if rule and rule[0] in ("side", "up", "back"):
            w = {"side": np.abs(fn[:, 0]), "up": fn[:, 1], "back": -fn[:, 2]}[rule[0]]
            tris = tris[w > rule[1]]
            inside = lambda Q: np.ones(len(Q), bool)  # noqa: E731
        elif rule and rule[0] == "y>": inside = lambda Q, v=rule[1]: Q[:, 1] > v  # noqa: E731
        elif rule and rule[0] == "y<": inside = lambda Q, v=rule[1]: Q[:, 1] < v  # noqa: E731
        elif rule and rule[0] == "band": inside = lambda Q, a=rule[1], b=rule[2]: (Q[:, 1] > a) & (Q[:, 1] < b)  # noqa: E731
        else: inside = lambda Q: np.ones(len(Q), bool)  # noqa: E731
        # a panel stays inside its box (so its cut edges are clean)
        inside2 = lambda Q, f=inside, a=blo, b=bhi: f(Q) & np.all(Q >= a - .002, 1) & np.all(Q <= b + .002, 1)  # noqa: E731
        h = {"carbon": .0068, "carpet": .016, "suede": .015, "leather": .016}[desc[0]]
        planes = []
        if rule and rule[0] == "y>": planes.append((1, rule[1], True))
        if rule and rule[0] == "y<": planes.append((1, rule[1], False))
        if rule and rule[0] == "band": planes += [(1, rule[1], True), (1, rule[2], False)]
        if rule and rule[0] == "cabin": planes += [(0, -.60, True), (0, .60, False), (2, spec["cabin_z"][0], True), (2, spec["cabin_z"][1], False)]
        taken[part][tris] = True
        t = TR.skin(P, N, T, tris, inside2, _mat(desc), h=h, lift=.0012 if desc[0] != "carpet" else .0018,
                    stitch=spec["thread"] if stitched else None, planes=planes)
        added.setdefault(part, Part(part)).ch += t.ch
        if verbose: print("TRIM", part, desc[0], rule, "tris", t.tris())
    # stitching along the seats' seams
    P, N, C, M, U, T = m["body"]; lab, lo, hi = pieces("body")
    for blo, bhi in spec["seams"]:
        inbox = np.where(np.all(lo >= np.array(blo) - 1e-4, 1) & np.all(hi <= np.array(bhi) + 1e-4, 1) & (np.ptp(np.stack([lo, hi]), 0).max(1) > .2))[0]
        tris = np.where(np.isin(lab, inbox))[0]
        s = TR.seam_stitch(P, N, T, tris, spec["thread"])
        added.setdefault("body", Part("body")).ch += s.ch
        if verbose: print("TRIM seams", s.tris())
    F = Part("fit")
    _vents(F, m, spec); _switches(F, m, spec)
    if spec.get("dash"): _dash(F, m, spec)
    if spec.get("pedal_box"): _pedal_box(F, spec["pedal_box"])
    added.setdefault("body", Part("body")).ch += F.ch
    for pn in spec.get("pedals", ()):
        q = _pedal_face(m[pn]); added.setdefault(pn, Part(pn)).ch += q.ch
    return added


def _ray(P, T, o, d, tmax=1.0):
    """The nearest hit of the ray o + t d on the mesh (P, T): (t, normal) or None."""
    A, B, C = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    near = np.linalg.norm((A + B + C) / 3 - (o + d * tmax / 2), axis=1) < tmax / 2 + .3
    A, B, C = A[near], B[near], C[near]
    e1, e2 = B - A, C - A; p = np.cross(d, e2); det = (e1 * p).sum(1); ok = np.abs(det) > 1e-12
    inv = np.where(ok, 1 / np.where(ok, det, 1), 0); s = o - A; u = (s * p).sum(1) * inv; q = np.cross(s, e1)
    v = (q * d).sum(1) * inv; t = (e2 * q).sum(1) * inv
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-4) & (t < tmax)
    if not hit.any(): return None
    i = np.where(hit)[0][np.argmin(t[hit])]; n = unit(np.cross(e1[i], e2[i]))
    return float(t[i]), (n if n @ d < 0 else -n)


def _vents(F, m, spec):
    """Turbine vents: a brushed bezel, a dark throat, eight twisted vanes round a knurled centre that turns them."""
    P, T = m["body"][0], m["body"][5]
    for x, y in spec.get("vents", ()):
        r = _ray(P, T, np.array([x, y, .55]), np.array([0, 0, 1.0]))
        if r is None: print("TRIM vent miss", x); continue
        t, n = r; c = np.array([x, y, .55 + t]) + n * .002; R = .036; B = frame(n)
        torus(F, c, n, R, .0055, BRUSH, 36, 8)
        lathe(F, [(R - .002, 0), (R - .004, -.018), (.010, -.024), (0, -.024)], c, n, tone((.018, .018, .019)), 32)
        for k in range(8):
            a = 2 * np.pi * k / 8; u = B[:, 0] * np.cos(a) + B[:, 1] * np.sin(a); w = np.cross(n, u)
            p0 = c - n * .006 + u * .016; Bv = np.stack([u, unit(w * .8 + n * .6), unit(np.cross(u, unit(w * .8 + n * .6)))], 1)
            box(F, p0, (.013, .0009, .006), metal((.10, .10, .11), .35), Bv, 0)
        cyl(F, c - n * .004, c + n * .004, .011, BRUSH, 20)
        for k in range(24):
            a = 2 * np.pi * k / 24; u = B[:, 0] * np.cos(a) + B[:, 1] * np.sin(a)
            box(F, c + u * .011, (.0006, .0006, .0035), metal((.50, .51, .53), .3), np.stack([np.cross(n, u), u, n], 1), 0)


def _switches(F, m, spec):
    """A carbon switch panel on the console: toggle switches (the middle one under a red flip guard), a knurled
    drive-mode dial with its lit marks, two rubber push buttons."""
    if not spec.get("switches"): return
    x, z0, z1 = spec["switches"]; P, T = m["body"][0], m["body"][5]
    pts = []
    for z in (z0, (z0 + z1) / 2, z1):
        r = _ray(P, T, np.array([x, 1.0, z]), np.array([0, -1.0, 0]))
        if r is None: print("TRIM switches miss", z); return
        pts.append(np.array([x, 1.0 - r[0], z]))
    a, b = pts[0], pts[-1]; fwd = unit(b - a); n = unit(np.cross(fwd, np.array([1.0, 0, 0]))); n = n if n[1] > 0 else -n
    c = (a + b) / 2 + n * .004; L = np.linalg.norm(b - a) / 2; B = np.stack([np.array([1.0, 0, 0]), n, fwd], 1)
    box(F, c, (.070, .003, L), metal((.06, .06, .065), .22), B, .004)
    box(F, c + n * .0032, (.066, .0004, L - .004), metal((.035, .036, .04), .18), B, 0)
    for i, xx in enumerate((-.045, -.015, .015, .045)):
        p = c + n * .0035 + B[:, 0] * xx - fwd * L * .45
        cyl(F, p, p + n * .004, .007, BRUSH, 18)
        tip = p + n * .004 + unit(n * .9 + fwd * .45) * .016
        cyl(F, p + n * .004, tip, .0022, CHR, 10); cyl(F, tip, tip + unit(n * .9 + fwd * .45) * .004, .0032, tone((.03, .03, .03)), 10)
        box(F, p - fwd * .016 + n * .0005, (.006, .0003, .002), tone((.80, .80, .78)), B, 0)    # its label
        if i == 1:   # the guard
            g = p + n * .012 + fwd * .002
            box(F, g, (.010, .0012, .012), look(PLAIN, (.60, .03, .03)), np.stack([B[:, 0], unit(n * .95 - fwd * .3), unit(np.cross(B[:, 0], unit(n * .95 - fwd * .3)))], 1), .002)
    d = c + n * .0035 + fwd * L * .25
    cyl(F, d, d + n * .014, .020, ALU, 40, bevel=.002)
    for k in range(40):
        u = B[:, 0] * np.cos(2 * np.pi * k / 40) + fwd * np.sin(2 * np.pi * k / 40)
        box(F, d + n * .007 + u * .0202, (.0007, .0062, .0007), metal((.55, .56, .58), .3), np.stack([np.cross(n, u), n, u], 1), 0)
    box(F, d + n * .0142 + fwd * .012, (.0012, .0003, .004), tone((.9, .9, .88)), B, 0)
    for k in range(5):
        a = np.radians(-60 + 30 * k); u = B[:, 0] * np.sin(a) + fwd * np.cos(a)
        cyl(F, d + u * .028, d + u * .028 + n * .0007, .0016, look(6, (.25, .85, .75)), 10)
    for xx in (-.035, .035):
        q = c + n * .0035 + B[:, 0] * xx + fwd * L * .72
        cyl(F, q, q + n * .005, .008, RUB, 20, bevel=.002); cyl(F, q + n * .005, q + n * .0056, .0035, tone((.75, .75, .72)), 12)


def _pedal_face(pm):
    """Drilled faces on a pedal: a brushed plate with holes through to its dark arm and rubber strips between them."""
    P, N, C, M, U, T = pm; out = Part("pedal")
    from comps import comps
    lab, k = comps(P, T); best = None
    for l in range(k):
        s = lab == l; Q = P[T[s].ravel()]
        if M[T[s][0, 0]] == 12 and np.ptp(Q, 0).max() < .2 and np.ptp(Q[:, 1]) < .12 and Q[:, 1].mean() < .4:
            best = s
    if best is None: return out
    tri = T[best]; A, B, Cc = P[tri[:, 0]], P[tri[:, 1]], P[tri[:, 2]]; fn = np.cross(B - A, Cc - A)
    n = unit(fn.sum(0)); n = n if n[2] < 0 else -n
    Q = P[tri.ravel()]; c = Q.mean(0); up = unit(np.array([0, 1.0, 0]) - n * n[1]); side = unit(np.cross(up, n))
    hw = np.ptp(Q @ side) / 2 - .002; hh = np.ptp(Q @ up) / 2 - .002
    face = (Q - c) @ n; c = c + n * (face.max() + .0012)
    Bm = np.stack([side, up, n], 1)
    box(out, c, (hw, hh, .0012), BRUSH, Bm, .003)
    for i in range(-2, 3):
        for j in range(-3, 4):
            p = c + side * (i * hw * .38) + up * (j * hh * .27) + n * .0006
            if abs(i) == 2 and abs(j) == 3: continue
            cyl(out, p, p + n * .0009, min(hw, hh) * .09, tone((.015, .015, .016)), 12)
    for j in (-2.5, -.5, 1.5):
        box(out, c + up * (j * hh * .27 + hh * .135) + n * .0013, (hw * .8, .0018, .0007), RUB, Bm, 0)
    return out


def _pedal_box(F, bb):
    """The pedal box under the dash: a cast housing with ribs and bolts, the brake's master cylinder and its
    reservoir, where the hanging pedals pivot."""
    lo, hi = np.array(bb[0]), np.array(bb[1]); c = (lo + hi) / 2; e = (hi - lo) / 2
    CAST = metal((.30, .30, .31), .55)
    box(F, c, e, CAST, None, .006)
    for k in range(5): box(F, (lo[0] + (k + .5) * 2 * e[0] / 5, c[1] - e[1] - .004, c[2]), (.003, .004, e[2] * .9), CAST, None, .001)
    for x in (lo[0] + .015, hi[0] - .015):
        for z in (lo[2] + .015, hi[2] - .015): bolt(F, (x, hi[1], z), np.array([0, 1.0, 0]), .005, STEEL)
    cyl(F, (.356, c[1], hi[2]), (.356, c[1], hi[2] + .06), .014, ALU, 18)
    cyl(F, (.33, hi[1], hi[2] + .02), (.33, hi[1] + .04, hi[2] + .02), .012, look(PLAIN, (.75, .72, .60)), 18)


def _extrude(part, rows, lk, closed=False, col=None):
    """A surface through rows of points (each row one cross-section, all the same length): quads between them."""
    R = np.asarray(rows, float); n, k = R.shape[:2]; V = R.reshape(-1, 3); F = []
    for i in range(n - 1):
        for j in range(k - (0 if closed else 1)):
            a, b, c, d = i * k + j, i * k + (j + 1) % k, (i + 1) * k + (j + 1) % k, (i + 1) * k + j
            F += [(a, b, c), (a, c, d)]
    F = np.array(F)
    # both faces, the back one a millimetre behind the front (two faces in one place flicker against each other)
    fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]); vn = np.zeros_like(V)
    for i in range(3): np.add.at(vn, F[:, i], fn)
    vn = vn / np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    for VV, FF in ((V, F), (V - vn * .001, F[:, ::-1])):
        part.add(VV, FF, lk, 40.0, col=None if col is None else np.tile(col, (len(V), 1)))


def _dash(F, m, spec):
    D = spec["dash"]; P, T = m["body"][0], m["body"][5]
    LEA = TR.leather((.40, .39, .37)); BLKL = TR.leather((.095, .088, .082)); SUE = TR.suede((.205, .198, .190)); CF = TR.carbon()
    zf = lambda x, y: (lambda r: None if r is None else .40 + r[0])(_ray(P, T, np.array([x, y, .40]), np.array([0, 0, 1.0]), 1.2))  # noqa: E731
    th = np.array(spec["thread"])
    # --- the cowl: a hood over the driver's screens, leather over a stiff shell, its lip stitched ---
    x0, x1, yt, zb, dep = D["cowl"]; cx, rx = (x0 + x1) / 2, (x1 - x0) / 2; ry = .075
    a = np.linspace(np.radians(8), np.radians(172), 25); rows_o, rows_i = [], []
    for z in np.linspace(zb + .01, zb - dep, 6):
        bulge = 1.0 + .06 * (zb - z) / dep
        rows_o.append([(cx + np.cos(t) * rx * bulge, yt - .02 + np.sin(t) * ry * bulge, z) for t in a])
        rows_i.append([(cx + np.cos(t) * (rx * bulge - .012), yt - .02 + np.sin(t) * (ry * bulge - .012), z) for t in a[::-1]])
    q = Part("q"); _extrude(q, rows_o, LEA[0]); _extrude(q, rows_i, BLKL[0])
    lip = [(cx + np.cos(t) * (rx * 1.06 - .006), yt - .02 + np.sin(t) * (ry * 1.06 - .006), zb - dep) for t in a]
    from kit import tube
    tube(q, np.array(lip), .0065, LEA[0], 10)
    for k in range(len(lip) - 1):
        for f in (.25, .75):
            pnt = np.array(lip[k]) + (np.array(lip[k + 1]) - np.array(lip[k])) * f + np.array([0, 0, .0105])
            e = unit(np.array(lip[k + 1]) - np.array(lip[k])); n = unit(np.array([np.cos(a[k]), np.sin(a[k]), 0]))
            TR.stitches(q, pnt[None], e[None], n[None], np.array([.004]), th)
    _paint(q, LEA, BLKL); F.ch += q.ch
    # --- the passenger blade: a carbon wing across the dash, a brushed edge, a lit strip under it, a name plate ---
    bx0, bx1, by = D["blade"]; rows, top, glow = [], [], []
    for x in np.linspace(bx0, bx1, 40):
        z = zf(x, by)
        if z is None: continue
        f = 1.0 - abs((x - (bx0 + bx1) / 2) / ((bx1 - bx0) / 2)) ** 3   # it tapers at the ends
        d = .012 + .026 * f; h = .007 + .006 * f
        rows.append([(x, by - h, z + .002), (x, by - h, z - d), (x, by - h * .3, z - d - .006), (x, by + h, z - d), (x, by + h, z + .002)])
        top.append((x, by + h + .0005, z - d + .002)); glow.append((x, by - h - .0006, z - d * .6))
    if len(rows) > 4:
        q = Part("q"); _extrude(q, rows, CF[0]); _paint(q, CF, None)
        tube(q, np.array(top), .0018, metal((.72, .73, .75), .30), 8)
        tube(q, np.array(glow), .0016, look(6, (.25, .85, .75)), 8)
        mid = rows[len(rows) // 2]; c = np.array(mid[3]) + np.array([0, -.004, -.002])
        box(q, c + np.array([0, 0, -.0006]), (.045, .004, .0008), BRUSH, None, 0)
        F.ch += q.ch
    # --- the knee layer: a padded suede panel standing proud of the lower dash, stitched round ---
    y0, y1 = D["knee"]
    def smooth(zs):
        z = np.array([np.nan if v is None else v for v in zs], float); med = np.nanmedian(z)
        bad = np.isnan(z) | (np.abs(z - med) > .05); z[bad] = np.interp(np.where(bad)[0], np.where(~bad)[0], z[~bad]) if (~bad).sum() > 1 else med
        return z
    for xs in ((-.58, -.16), (.16, .58)):
        rows = []
        for y in np.linspace(y0, y1, 6):
            X = np.linspace(xs[0], xs[1], 30); Z = smooth([zf(x, y) for x in X])
            rows.append([(x, y, z - .016) for x, z in zip(X, Z)])
        q = Part("q"); _extrude(q, rows, SUE[0]); _paint(q, SUE, None)
        R = np.asarray(rows)
        for edge in (R[0], R[-1], R[:, 0], R[:, -1]):
            tube(q, edge, .004, BLKL[0], 8)
        for edge, nrm in ((R[0], (0, -1, 0)), (R[-1], (0, 1, 0))):
            for k in range(len(edge) - 1):
                e = unit(edge[k + 1] - edge[k]); pnt = (edge[k] + edge[k + 1]) / 2 + np.array([0, -np.sign(nrm[1]) * .008, -.0012])
                TR.stitches(q, pnt[None], e[None], np.array([[0, 0, -1.0]]), np.array([.0045]), th)
        F.ch += q.ch
    # --- the footwell edge: a leather welt along the dash's lower edge ---
    if D.get("welt"):
        for xs in ((-.58, -.16), (.16, .58)):
            X = np.linspace(xs[0], xs[1], 26); Y, Z = [], []
            for x in X:
                best = None
                for y in np.linspace(.40, .50, 21):
                    z = zf(x, y)
                    if z is not None and z < 1.3: best = (y, z - .004); break
                Y.append(None if best is None else best[0]); Z.append(None if best is None else best[1])
            Y, Z = smooth(Y), smooth(Z); pts = [(x, y, z) for x, y, z in zip(X, Y, Z)]
            if len(pts) > 5:
                q = Part("q"); tube(q, np.array(pts), .0075, BLKL[0], 10); _paint(q, BLKL, None); F.ch += q.ch


def _paint(q, a, b):
    """Gives a part's chunks their material's vertex colours and the cabin's uv (fixed colour, satin or gloss)."""
    out = []
    for (P, N, C, M, U, T) in q.ch:
        mat = a
        if b is not None and np.allclose(C[0], b[0][1]): mat = b
        if M[0] == mat[0][0] and np.allclose(C[0], mat[0][1]):
            C = np.clip(mat[1](P, N), 0, 1); U = np.tile((mat[0][2], mat[0][3] if mat[0][3] < -.5 else -1.0), (len(P), 1))
        out.append((P, N, C, M, U, T))
    q.ch = out
