"""Raises a handed-over car's own cabin to the detail raise's level (batch 1: the traffic cars), keeping what makes it
that car: its seats, dash, console, wheel and door cards keep their shapes and their colours; what changes is what
they're made of and the finish on them.

  recab.py SLUG NEAR_IN NEAR_OUT [--parts PARTS]

  * Every plain surface inside the cabin gets a trim code (the pack's PLAIN vertex with uv.y -1 and uv.x = code, as
    the era cabin kit's parts carry it; the lit shaders lay the material on in the car's own frame, see
    game/src/Surfaces.h CarTrim): the seats the car's cloth or leather scan (bolsters one, the inserts the other,
    told apart by the model's own two tones), the floor carpet, the dash top soft-touch, the dash face, console and
    pillars moulded plastic, the headliner cloth, the wheel's rim leather worn by hands at ten to two, the door
    cards soft-touch over a cloth or leather insert over moulded plastic.
  * Its colours are brought into the range the cabins' exposure expects (pack colours are sRGB: a near-white seat
    insert read as a lamp once the cabin exposure opened up), keeping each tone's hue.
  * The seats' own seams get twin-needle stitching (oneoffs/trim.py seam_stitch), the car's thread colour.
  * A vertex shared by two surfaces of different trim is split, so no trim code is ever blended across a face.

Nothing of the car's shape is taken away and nothing outside the cabin changes. Each car's choices are in SPECS below
(make and era: what its seats are covered in, its thread, how dark its plastics run).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "oneoffs"))
import numpy as np  # noqa: E402
import pack  # noqa: E402
import trim as TR  # noqa: E402
from kit import Part  # noqa: E402

PLAIN = 0
KEEP = 32   # added to a code: the trim goes on, the model's own colour stays (coloured inserts)
# trim codes (game/src/Surfaces.h CarTrim; the shader draws 7-11 itself)
LEATHER, WORN, SUEDE, CARPET, VINYL, CLOTH, MOULDED, SOFT, BRUSHED, MESH, CARBON = range(1, 12)
SATIN = 14      # a mirror-chrome console made satin (brushed) metal in its own colour
HEADLINER = 13  # the roof's inside drawn in the body's paint (it took each car's colour): made the headliner's cloth
GLOSS = 12  # not a trim: the part in a full clear coat (uv (0, -2)), a painted trim panel's gloss

# Per car: seat covers (bolster, insert), thread, the darkest and lightest a cabin tone may be (sRGB), carpet tone.
SPECS = {
    # Hoshida Serene: the plain family sedan, 2016. Grey herringbone cloth seats, cloth insert, soft dash.
    "toyoyo-calmly": dict(seat=(CLOTH, SUEDE), band=LEATHER, crease=44.0, stitch_min=.012, thread=(.66, .63, .56), lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                          name="Serene", make="Hoshida", year=2016, price="mid", cluster=(.75, .90, 1.0),
                          cabx=dict(screen="none", vents="band", dials="flat", climate="buttons"),
                          steer=dict(style="airbag", r=.185, rim=(0, (.10, .10, .105), 1.0012, -1.), mark="H")),
    # Sorano Pace: the compact, 2019. Black cloth with suede-like inserts, red stitching.
    "hondont-civic-duty": dict(seat=(CLOTH, SUEDE), band=GLOSS, thread=(.62, .12, .10), lo=.05, hi=.62, carpet=.11, wheel=LEATHER,
                               name="Pace", make="Sorano", year=2019, price="mid", wheel_shape="flatbottom", cluster=(1.0, .30, .22), shifter="manual", gears="123456",
                               cabx=dict(screen="none", vents="rect", dials="digital", climate="knobs", glow=(.85, .20, .10), dtop=(.10, .10, .105), dlow=(.11, .11, .115), gsur=(.12, .12, .125)),
                               steer=dict(style="airbag", r=.178, rim=(0, (.08, .08, .085), 1.0012, -1.), seam=(.62, .12, .10), mark="S")),
    # Halden Brawler (traffic): leather, worn on the driver's entry side.
    "dodgy-chargeback": dict(seat=(LEATHER, LEATHER), band=GLOSS, crease=50.0, cluster=(1.0, .70, .35), thread=(.85, .36, .12), lo=.05, hi=.62, carpet=.11, wheel=LEATHER),
    # Garland Trailmaster: the big SUV. Leather, contrast stitching.
    "fraud-exploiter": dict(seat=(LEATHER, LEATHER), band=LEATHER, wheel_scale=1.06, cluster=(.85, 1.0, .85), thread=(.55, .50, .42), lo=.05, hi=.62, carpet=.12, wheel=LEATHER),
    # Garland G-1500: the work truck. Vinyl-backed cloth, hard plastics.
    "fraud-f-1500": dict(seat=(VINYL, CLOTH), band=SOFT, wheel_scale=1.08, cluster=(.60, 1.0, .55), thread=(.28, .28, .29), lo=.05, hi=.62, carpet=.11, wheel=VINYL),
    # Albrecht 920 Kestrel: the sports coupe. Leather bolsters, suede inserts.
    "porch-912-carrion": dict(seat=(LEATHER, SUEDE), band=LEATHER, wheel_shape="flatbottom", cluster=(1.0, .85, .55), thread=(.62, .60, .56), lo=.05, hi=.62, carpet=.10, wheel=LEATHER),
    # Rhenwald R5: the executive saloon. Leather throughout.
    "bmv-5-serious": dict(seat=(LEATHER, LEATHER), band=LEATHER, headliner=(.62, .58, .50), cluster=(1.0, .55, .25), thread=(.48, .46, .42), lo=.05, hi=.62, carpet=.11, wheel=LEATHER),
    # Voltaic Lumen: the EV. Synthetic leather (vinyl), light.
    "tezla-model-ex": dict(seat=(LEATHER, LEATHER), band=SOFT, headliner=(.70, .70, .68), wheel_shape="squircle", cluster=(.55, .80, 1.0), thread=(.50, .50, .50), lo=.05, hi=.62, carpet=.12, wheel=LEATHER),
}


def _unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def _comps(P, T):
    """Connected pieces of a mesh, welded by position (meshes are split by normals): a label per triangle."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    key = np.round(P / 1e-4).astype(np.int64)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.ravel()
    e = np.r_[T[:, [0, 1]], T[:, [1, 2]]]
    E = inv[e]
    n = inv.max() + 1
    k, lab = connected_components(coo_matrix((np.ones(len(E)), (E[:, 0], E[:, 1])), shape=(n, n)), directed=False)
    return lab[inv[T[:, 0]]], k


def read_parts(path):
    seats, size = [], None
    for line in open(path):
        w = line.split()
        if not w:
            continue
        if w[0] == "seat":
            seats.append(np.array([float(v) for v in w[2:5]]))
        elif w[0] == "size":
            size = [float(v) for v in w[1:4]]
    return seats, size


class Cabin:
    """Where the cabin is, from the car's seats (.parts) and its body."""

    def __init__(self, seats, size):
        S = np.array(seats)
        self.front = S[S[:, 2] > S[:, 2].max() - .3]
        self.rear = S[S[:, 2] < S[:, 2].max() - .3]
        self.hipy = float(S[:, 1].mean())
        self.zf = float(self.front[:, 2].mean())
        self.zr = float(self.rear[:, 2].mean()) if len(self.rear) else self.zf
        self.halfw = size[1] * .5 - .12
        self.floor = self.hipy - .32
        self.roof = self.hipy + .80
        self.z0 = self.zr - .65          # behind the rear bench's back
        self.z1 = self.zf + 1.25         # the dash's front edge at the windscreen
        self.dash = self.zf + .48        # the dash begins (knees)

    def inside(self, Q):
        return (np.abs(Q[:, 0]) < self.halfw) & (Q[:, 1] > self.floor - .12) & (Q[:, 1] < self.roof + .15) & (Q[:, 2] > self.z0) & (Q[:, 2] < self.z1)

    def seat_of(self, lo, hi):
        """Is a piece (box lo..hi) a seat's, or part of one? (In a seat's room, not reaching the floor's width.)"""
        for s in np.r_[self.front, self.rear] if len(self.rear) else self.front:
            r = np.array([.34, 0, .0])
            a = s + (-.34, -.34, -.60)
            b = s + (.34, .72, .52)
            if len(self.rear) and s[2] < self.zf - .3:
                a = s + (-.40, -.34, -.62)
                b = s + (.40, .72, .40)
            if np.all(lo >= a - 1e-3) and np.all(hi <= b + 1e-3):
                return True
            del r
        if len(self.rear):                                    # a bench: one cushion or back across the whole rear row
            a = np.array([self.rear[:, 0].min() - .40, self.hipy - .34, self.zr - .62])
            b = np.array([self.rear[:, 0].max() + .40, self.hipy + .72, self.zr + .50])
            if np.all(lo >= a - 1e-3) and np.all(hi <= b + 1e-3):
                return True
        return False


def _lum(C):
    return C @ np.array([.2126, .7152, .0722])


def _tone(C, lo, hi, knee=None):
    """Keeps the model's own colours: only a near-white is eased down under hi (it read as a lamp once the cabin
    exposure opened up) and a pitch black lifted to lo, hue kept. (Round 3 squeezed every tone into lo..hi and the
    cabins came out grey: the coordinator, 12-26 22:10Z, wants vvslov's colours kept.)"""
    L = np.maximum(_lum(C), 1e-4)
    k = hi * .72 if knee is None else knee
    over = np.maximum(L - k, 0)
    Lt = np.where(L > k, k + (hi - k) * (1 - np.exp(-over / max(hi - k, 1e-3))), L)
    Lt = np.where(L < lo, lo * .6 + L * .4, Lt)
    return np.clip(C * (Lt / L)[:, None], 0, 1)


def classify_body(P, N, C, M, U, T, cab, spec):
    """A trim code per triangle of the body (0: leave it as it is)."""
    code = np.zeros(len(T), np.float64)
    cen = P[T].mean(1)
    plain = M[T[:, 0]] == PLAIN
    A, B, Cc = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = _unit(np.cross(B - A, Cc - A))
    fn *= np.sign((fn * N[T].sum(1)).sum(1))[:, None]
    # a coloured trim (wood grain, a painted accent strip, the model's own coloured inserts) stays as the car has it
    Cf = C[T[:, 0]]
    tinted = (Cf.max(1) - Cf.min(1)) > .12
    ins = cab.inside(cen) & plain & ~tinted
    tinted_in = cab.inside(cen) & plain & tinted
    lab, k = _comps(P, T)
    order = np.argsort(lab)
    bounds = np.searchsorted(lab[order], np.arange(k + 1))
    seat = np.zeros(len(T), bool)
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if not len(idx) or not ins[idx].any():
            continue
        Q = P[T[idx].ravel()]
        lo, hi = Q.min(0), Q.max(0)
        if cab.seat_of(lo, hi) and hi[1] > cab.hipy - .05:
            seat[idx] = True
    seat_tinted = seat & tinted_in   # a coloured seat insert: the insert's cover, in its own colour
    seat &= ins
    # seats: the model's lighter tone is the insert, its darker the bolster
    sl = _lum(C[T[:, 0]])
    if seat.any():
        mid = np.median(sl[seat])
        two = seat & (sl > mid + .08)
        code[seat] = spec["seat"][0]
        code[two] = spec["seat"][1]
    code[seat_tinted] = spec["seat"][1] + KEEP
    rest = ins & ~seat
    # the floor: everything facing up below the seat cushions (a model's floor often sits higher than the seats'
    # nominal floor; coded as moulded plastic, it took the shader's dust and came out in pale clouds)
    floor = rest & (fn[:, 1] > .6) & (cen[:, 1] < cab.hipy - .12)
    code[floor] = CARPET
    head = rest & (fn[:, 1] < -.5) & (cen[:, 1] > cab.roof - .15)
    code[head] = CLOTH
    painted_roof = (M[T[:, 0]] == 11) & (fn[:, 1] < -.5) & (cen[:, 1] > cab.roof - .25) & \
        (np.abs(cen[:, 0]) < cab.halfw - .05) & (cen[:, 2] > cab.z0) & (cen[:, 2] < cab.z1)
    code[painted_roof] = HEADLINER
    chrome_console = (M[T[:, 0]] == 12) & (np.abs(cen[:, 0]) < .16) & (cen[:, 2] > cab.zr + .15) & \
        (cen[:, 2] < cab.z1) & (cen[:, 1] > cab.floor) & (cen[:, 1] < cab.hipy + .40)
    code[chrome_console] = SATIN
    if painted_roof.any() and "headliner" not in spec:
        hc = C[T[head, 0]].mean(0) if head.sum() > 20 else np.array([.16, .16, .155])
        spec["headliner"] = tuple(np.clip(hc, .10, .45))     # the model's own headliner tone, a little lifted from black
    other = rest & ~floor & ~head
    dash = other & (cen[:, 2] > cab.dash)
    code[other] = MOULDED
    code[dash & (fn[:, 1] > .45) & (cen[:, 1] > cab.hipy + .30)] = SOFT          # the dash top
    console = other & (np.abs(cen[:, 0]) < .14) & (cen[:, 2] > cab.zr) & (fn[:, 1] > .6) & (cen[:, 1] < cab.hipy + .30)
    code[console] = SOFT                                                          # the armrest, the console's top
    # the coloured bands (the Serene's wood, the Pace's red across the dash and down the console): the make's finish
    # on them (leather, satin, brushed), their own colour kept
    band = tinted_in & ~seat_tinted & ~seat & (cen[:, 2] > cab.zf + .15)
    if spec.get("band"):
        code[band] = spec["band"] + KEEP
    return code, seat


def classify_door(P, N, C, M, U, T, cab, spec, side):
    """A door's inside: its card (faces turned toward the middle of the car, inside the glass line)."""
    code = np.zeros(len(T), np.float64)
    cen = P[T].mean(1)
    A, B, Cc = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = _unit(np.cross(B - A, Cc - A))
    fn *= np.sign((fn * N[T].sum(1)).sum(1))[:, None]
    Cf = C[T[:, 0]]
    tinted = (Cf.max(1) - Cf.min(1)) > .12
    plain = M[T[:, 0]] == PLAIN
    inward = fn[:, 0] * side < -.25
    xo = np.abs(cen[:, 0])
    card = plain & inward & (xo < np.abs(P[:, 0]).max() - .06) & (cen[:, 1] < cab.hipy + .55) & (cen[:, 1] > cab.floor - .05)
    belt = cab.hipy + .38
    sl = _lum(C[T[:, 0]])
    code[card] = MOULDED
    code[card & tinted] = spec["seat"][1] + KEEP   # its coloured insert keeps its colour
    code[card & ~tinted & (cen[:, 1] > belt - .10)] = SOFT
    if card.any():
        mid = np.median(sl[card])
        code[card & ~tinted & (cen[:, 1] > cab.hipy + .02) & (cen[:, 1] < belt - .10) & (sl > mid + .06)] = spec["seat"][1]
        code[card & (fn[:, 1] > .55) & (cen[:, 1] > cab.hipy) & (cen[:, 1] < belt - .05)] = SOFT   # the armrest
    return code


def apply(mesh, code, spec, wear=None):
    """Sets the trim codes (splitting vertices shared by two codes) and tones the cabin's colours."""
    P, N, C, M, U, T = (np.array(a) for a in mesh)
    sel = code > 0
    if not sel.any():
        return (P, N, C, M, U, T)
    # every corner of a coded triangle: a vertex of its own code (one copy per (vertex, code))
    corners = T[sel].ravel()
    cc = np.repeat(code[sel], 3)
    key = corners.astype(np.int64) * 64 + cc.astype(np.int64)
    uk, inv = np.unique(key, return_inverse=True)
    src = (uk // 64).astype(np.int64)
    kc = (uk % 64).astype(np.float64)
    keep = kc >= KEEP
    kc[keep] -= KEEP
    base = len(P)
    P = np.r_[P, P[src]]
    N = np.r_[N, N[src]]
    C2 = _tone(C[src], spec["lo"], spec["hi"])
    carpet = kc == CARPET
    if carpet.any():
        C2[carpet] = _tone(C[src][carpet], spec["carpet"] * .7, spec["carpet"])
    C2[keep] = C[src][keep]
    C = np.r_[C, C2]
    M = np.r_[M, M[src]]
    if carpet.any():
        # the floor's own normals were authored lumpy: lit, they made pale clouds on the carpet. Its normals again from
        # its triangles (area-weighted), so the floor lights evenly.
        Tn = (base + inv).reshape(-1, 3)
        cf = carpet[inv.reshape(-1, 3)[:, 0]]
        tc = Tn[cf]
        fa = np.cross(P[tc[:, 1]] - P[tc[:, 0]], P[tc[:, 2]] - P[tc[:, 0]])
        acc = np.zeros((len(P), 3))
        for j in range(3):
            np.add.at(acc, tc[:, j], fa)
        lens = np.linalg.norm(acc, axis=1)
        okn = lens > 1e-12
        flip = (acc * N).sum(1) < 0
        acc[flip] *= -1
        N = N.copy()
        N[okn] = acc[okn] / lens[okn, None]
    U2 = np.c_[kc, np.full(len(src), -1.0)]
    if wear is not None:
        # hand wear darkens: on a white or cream rim that read as grime, so light colours take a sixth of it
        U2[:, 0] += wear(P[base:], kc) * np.where(_lum(C[src]) > .40, .15, 1.0)
    U2[kc == GLOSS] = (0.0, -2.0)
    sat = kc == SATIN
    if sat.any():
        U2[sat, 0] = BRUSHED
        M = M.copy(); M[base:][sat] = PLAIN
        # its own colour, a little darker and warmer: brushed metal at roughness .3 picks up the sky, and the chrome's
        # pale grey went sky blue
        C = C.copy(); C[base:][sat] = np.clip(C[src][sat] * .62 * np.array([1.0, .97, .91]), 0, 1)
    # light trim (white, cream): the moulded plastic's scuffs and dust read as dirt on it; the soft-touch grain instead
    light = (kc == MOULDED) & (_lum(C[base:]) > .40)
    U2[light, 0] = SOFT
    # and worn hide on white or cream (door tops, console sides, seat edges) shows its scuffs as grey speckle: the
    # unworn hide there
    U2[(kc == WORN) & (_lum(C[base:]) > .40), 0] = LEATHER
    # white and near-white hide: the scan's grain itself reads as grey speckle (it did in vvslov's original too), so
    # the shader's own fine pebble grain there
    U2[np.isin(kc, (LEATHER, WORN, VINYL)) & (_lum(C[base:]) > .55), 0] = SOFT
    hl = kc == HEADLINER
    if hl.any():
        U2[hl, 0] = CLOTH
        M = M.copy(); M[base:][hl] = PLAIN
        C = C.copy(); C[base:][hl] = spec.get("headliner", (.16, .16, .155))
    U = np.r_[U, U2]
    T = T.copy()
    T[sel] = (base + inv).reshape(-1, 3)
    # vertices nothing uses any more stay (harmless); the writer keeps them
    return (P, N, C, M, U, T)


# --- dressing: what the cabin was missing, on the model's own cabin ---

def _floor_y(P, T, code, x, z, r=None, ytop=None):
    """The carpet's height at (x, z): where a line straight down there meets the highest carpet (or moulded floor)
    triangle under the seat cushion's height (or None)."""
    sel = np.where(code == CARPET)[0]
    A, B, C = P[T[sel, 0]], P[T[sel, 1]], P[T[sel, 2]]
    # 2D barycentrics in the x-z plane
    v0, v1 = (B - A)[:, [0, 2]], (C - A)[:, [0, 2]]
    v2 = np.array([x, z]) - A[:, [0, 2]]
    den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
    ok = np.abs(den) > 1e-12
    u = np.where(ok, (v2[:, 0] * v1[:, 1] - v1[:, 0] * v2[:, 1]) / np.where(ok, den, 1), -1)
    v = np.where(ok, (v0[:, 0] * v2[:, 1] - v2[:, 0] * v0[:, 1]) / np.where(ok, den, 1), -1)
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1)
    if not hit.any():
        return None
    y = A[hit, 1] + u[hit] * (B - A)[hit, 1] + v[hit] * (C - A)[hit, 1]
    if ytop is not None:
        y = y[y < ytop]
    if r == "all":
        return y
    return float(y.max()) if len(y) else None


def _floor_level(P, T, code, x, zc, hw, hz, ytop):
    """The floor's height under a mat: the height most of a grid of points over it come down onto (seat rails and
    the tunnel's edge catch a few; the floor most), or None when under half of them find it there."""
    ys = []
    for gx in np.linspace(-hw * .8, hw * .8, 5):
        for gz in np.linspace(-hz * .8, hz * .8, 5):
            h = _floor_y(P, T, code, x + gx, zc + gz, r="all", ytop=ytop)
            if h is not None:
                ys += list(np.round(np.asarray(h) / .01).astype(int))
    if not ys:
        return None
    v, n = np.unique(ys, return_counts=True)
    if n.max() < 12:
        return None
    sel = np.abs(np.array(ys) - v[np.argmax(n)]) <= 1
    return float(np.mean(np.array(ys)[sel]) * .01)


def dress(m, cab, spec, body_code, parts_txt):
    """Floor mats in each footwell, the seat belts stowed down the B-pillars with their buckles beside the seats, and
    (where the make has one) its own shifter. Returns (part for the body, {moving piece: new mesh})."""
    import parts as P_
    from kit import look, box, cyl, prism
    from eracab import trim_look, text, ball, torus, lathe, Yu, Xl, Zf
    P, N, C, M, U, T = m["body"]
    out = Part("dress")
    # floor mats: a clear shape with rounded corners, darker than the carpet, a pale bound edge round them standing a
    # few millimetres proud, the carpet's pile on top, a rubber heel pad under the driver's heel
    mat = trim_look(spec.get("mat", (.045, .045, .048)), CARPET)
    edge = trim_look(spec.get("mat_edge", (.20, .20, .205)), VINYL)
    heel = trim_look((.035, .035, .037), MOULDED)
    rows = [(s, .52, .30, .24) for s in cab.front] + [(s, .42, .21, .21) for s in cab.rear if abs(s[0]) > .15]
    n_mats = 0
    for s, dz, hz, hw in rows:
        x = float(s[0]); zc = float(s[2]) + dz
        yf = _floor_level(P, T, body_code, x, zc, hw, hz, cab.hipy - .12)
        if yf is None:
            continue
        B = np.eye(3)
        c = np.array([x, yf + .006, zc])
        box(out, c - B[:, 1] * .001, (hw + .012, .0045, hz + .012), edge, B, .030)   # the binding, all round
        box(out, c + B[:, 1] * .002, (hw, .004, hz), mat, B, .026)                    # the pile, inside it
        if s[0] > .15 and s[2] > cab.zf - .3:                                       # the driver's heel pad
            hp = c + B[:, 1] * .0062 + B[:, 2] * (hz * .40) - B[:, 0] * .03
            box(out, hp, (.085, .0010, .065), heel, B, .010)
            for k in range(7):                                                      # its ribs
                box(out, hp + B[:, 1] * .0012 + B[:, 2] * (-.05 + .0167 * k), (.075, .0008, .003), heel, B, .001)
        n_mats += 1
    # seat belts: the webbing flat against the B-pillar's face from shoulder height down to the sill, kept below the
    # side window so it never stands up in the driver's view; a dark plastic D-ring cover at its top; a buckle on a
    # stalk inboard of each seat
    web = trim_look(spec.get("belt", (.07, .07, .072)), CLOTH)
    plate = look(12, (.40, .40, .41))                                                 # METAL (the latch plate)
    blk = trim_look((.05, .05, .052), MOULDED)
    red = look(0, (.55, .06, .05))
    d = m.get("door_front_L")
    n_belts = 0
    if d is not None:
        dP = d[0]
        zb = float(dP[:, 2].min()) - .030                                             # just behind the door: the B-pillar
        S = np.array(cab.front)
        for s in S:
            side = np.sign(s[0])
            band = (np.abs(dP[:, 1] - (cab.hipy + .25)) < .12)
            xin = float(np.abs(dP[band, 0]).min()) - .006 if band.any() else abs(s[0]) + .30
            sill = float(dP[band, 1].max()) if band.any() else cab.hipy + .45
            top = min(cab.hipy + .50, sill - .02)                                     # under the window line
            bot = cab.floor + .10
            xs = side * xin
            box(out, (xs - side * .004, top + .012, zb), (.006, .022, .020), blk, None, .006)   # D-ring cover
            Bk = np.array([[0, 0, 1], [0, 1, 0], [-1, 0, 0]], float).T
            box(out, (xs - side * .0015, (top + bot) / 2, zb), (.019, (top - bot) / 2, .0011), web, Bk, 0)
            box(out, (xs - side * .0045, cab.hipy + .10, zb), (.0025, .026, .015), plate, None, .003)   # latch plate
            bx = s[0] - side * .27
            b0 = np.array([bx, cab.hipy - .04, s[2] - .06])
            cyl(out, b0, b0 + (0, .10, .02), .010, blk, 10)
            box(out, b0 + (0, .13, .025), (.014, .030, .020), blk, None, .006)
            box(out, b0 + (0, .161, .025), (.008, .002, .010), red, None, .001)
            n_belts += 1
    # the footwells' front wall: a dark panel closing the toe board up to the dash's underside (light from the bay
    # showed through as a thin bright line)
    cp = (U[:, 1] < -.5) if False else None
    for side in (1, -1):
        sel = (body_code == CARPET)
        cen = P[T].mean(1)
        q = cen[sel & (cen[:, 0] * side > .08)]
        if len(q) < 3:
            continue
        zf = float(q[:, 2].max()) + .004
        x0, x1 = .08, (abs(np.array(cab.front)[:, 0]).max() + .28)
        y0, y1 = float(q[q[:, 2] > zf - .06][:, 1].min()) - .01, cab.hipy + .22
        box(out, (side * (x0 + x1) / 2, (y0 + y1) / 2, zf), ((x1 - x0) / 2, (y1 - y0) / 2, .004), trim_look((.05, .05, .052), CARPET), None, 0)
    # a clutch (a manual's third pedal): the brake's own pedal, to its left
    if spec.get("shifter") == "manual" and "pedal_brake" in m and not any(k.startswith("pedal_clutch") for k in m):
        bp = m["pedal_brake"]
        side = 1.0 if np.array(cab.front)[:, 0].max() > 0 else -1.0
        q = Part("clutch")
        Pc = np.array(bp[0], float) + (side * spec.get("clutch_dx", .12), 0, 0)
        q.ch = [(Pc, np.array(bp[1]), np.array(bp[2]), np.array(bp[3]), np.array(bp[4]), np.array(bp[5]))]
        out.ch += q.ch
    # screws: the door cards' and kick panels' own, small dark crosshead screws where a trim panel would be held
    door_add = {}

    def screw(c, nrm, into=None):
        into = out if into is None else into
        nrm = np.asarray(nrm, float); nrm /= np.linalg.norm(nrm)
        cyl(into, c - nrm * .0008, c + nrm * .0012, .0042, look(12, (.16, .16, .17)), 12)
        t = np.cross(nrm, (0, 1, 0) if abs(nrm[1]) < .9 else (1, 0, 0)); t /= np.linalg.norm(t); u = np.cross(nrm, t)
        Bx = np.c_[t, u, nrm]
        box(into, c + nrm * .0013, (.0028, .0005, .0004), look(0, (.02, .02, .02)), Bx, 0)
        box(into, c + nrm * .0013, (.0005, .0028, .0004), look(0, (.02, .02, .02)), Bx, 0)
    n_screws = 0
    for dn in ("door_front_L", "door_front_R", "door_rear_L", "door_rear_R"):
        if dn not in m:
            continue
        dPn = m[dn][0]
        sd = 1.0 if dPn[:, 0].mean() > 0 else -1.0
        xi = float(np.abs(dPn[:, 0]).min())
        z0, z1 = float(dPn[:, 2].min()), float(dPn[:, 2].max())
        # along the card's lower edge, where the card meets the door's bottom
        yb = cab.floor + .14
        for zz in (z0 + .09, z1 - .12):
            near = (np.abs(dPn[:, 1] - yb) < .03) & (np.abs(dPn[:, 2] - zz) < .03)
            if near.any():
                xx = float(np.abs(dPn[near, 0]).min()) - .0015
                screw(np.array([sd * xx, yb, zz]), (-sd, 0, 0), door_add.setdefault(dn, Part(dn))); n_screws += 1
    # switch markings: a small pale arrow on each window switch's top (the doors' little dark keys on the armrest)
    n_marks = 0
    wht = look(0, (.78, .78, .76))
    for dn in ("door_front_L", "door_front_R", "door_rear_L", "door_rear_R"):
        if dn not in m:
            continue
        Pd, Nd, Cd, Md, Ud, Td = m[dn]
        lab, k = _comps(Pd, Td)
        order = np.argsort(lab)
        bounds = np.searchsorted(lab[order], np.arange(k + 1))
        for i in range(k):
            idx = order[bounds[i]:bounds[i + 1]]
            if len(idx) < 8:
                continue
            Q = Pd[Td[idx].ravel()]
            lo, hi = Q.min(0), Q.max(0)
            ext = hi - lo
            if ext.max() > .035 or ext.max() < .008 or not (cab.hipy + .05 < hi[1] < cab.hipy + .45):
                continue
            if _lum(Cd[Td[idx, 0]]).mean() > .25:
                continue
            c = np.array([(lo[0] + hi[0]) / 2, hi[1] + .0004, (lo[2] + hi[2]) / 2])
            q = door_add.setdefault(dn, Part(dn))
            box(q, c + (0, 0, .002), (.0012, .0003, .0035), wht, None, 0)                  # the arrow's stem
            box(q, c + (.0016, 0, .0045), (.0020, .0003, .0007), wht, np.array([[.7, 0, -.7], [0, 1, 0], [.7, 0, .7]]).T, 0)
            box(q, c + (-.0016, 0, .0045), (.0020, .0003, .0007), wht, np.array([[.7, 0, .7], [0, 1, 0], [-.7, 0, .7]]).T, 0)
            n_marks += 1
    print("dress: screws", n_screws, "switch marks", n_marks)
    moved = {}
    if spec.get("shifter") == "manual" and "gear_lever" in m:
        piv = read_pivots(parts_txt)["gear_lever"][0]
        g = Part("gear_lever")
        g0 = np.array(piv, float)
        lea = trim_look(spec.get("boot", (.06, .06, .062)), LEATHER)
        chrome = look(12, (.80, .80, .82))
        torus(g, g0 + (0, .004, 0), Yu, .056, .006, chrome, 36, 8)
        prof = [(.054, 0)] + [(.054 - .032 * t + .004 * np.sin(t * 9 * np.pi), .080 * t) for t in np.linspace(.08, 1, 14)] + [(.012, .086)]
        lathe(g, prof, g0, Yu, lea, 28)
        cyl(g, g0 + (0, .084, 0), g0 + (0, .14, -.012), .007, chrome, 10)
        kb = g0 + (0, .16, -.014)
        ball(g, kb, (.024, .028, .026), look(0, (.05, .05, .052)), 22, 14, .9)
        cyl(g, kb + (0, .025, 0), kb + (0, .029, 0), .016, chrome, 20)
        for i, ch_ in enumerate(spec.get("gears", "123456")):
            text(g, ch_, .006, kb + (-.008 + .008 * (i % 3), .0295, .006 - .010 * (i // 3)), Xl, -Zf, look(0, (.92, .92, .9)), .0002)
        if spec.get("thread"):
            pass
        moved["gear_lever"] = g
    print("dress: mats", n_mats, "belts", n_belts, "shifter", "gear_lever" in moved, out.tris(), "triangles")
    return out, moved, door_add


# --- rebuilding: the car's shell stays, its seats, dash, console and wheel are the era kit's (oneoffs/eracab.py) ---

def _tiny(at):
    """A single 1 mm triangle where a moving piece's mesh was (the game keeps the piece; nothing of it shows)."""
    P = np.array([at, at + (.001, 0, 0), at + (0, .001, 0)], float)
    N = np.tile((0., 0., -1.), (3, 1))
    return (P, N, np.full((3, 3), .05), np.zeros(3, np.int32), np.zeros((3, 2)), np.array([[0, 1, 2]]))


def measure(m, seats, size, pivots):
    """The car's own numbers the kit lays its parts out by."""
    g = m["glass_body"][0]
    f = g[g[:, 2] > .3]
    cowl = float(f[:, 1].min())
    win = float(f[f[:, 1] < cowl + .03][:, 2].max())          # the windscreen's foot
    d = m["door_front_L"][0]
    S = np.array(seats)
    hip = S[np.argmax(S[:, 0] * 10 + S[:, 2])]                # the driver's (left, front)
    band = (d[:, 1] > hip[1] + .05) & (d[:, 1] < hip[1] + .40)
    inner = float(np.abs(d[band, 0]).min())                   # the front door card's face
    return dict(cowl=cowl, win=win, inner=inner, hip=hip, wheel=np.array(pivots["steering_wheel"][0]),
                tilt=float(np.degrees(np.arctan2(-pivots["steering_wheel"][1][1], pivots["steering_wheel"][1][2]))))


def read_pivots(path):
    out = {}
    for line in open(path):
        w = line.split()
        if len(w) >= 10 and w[0] == "piece":
            out[w[1]] = ([float(v) for v in w[4:7]], [float(v) for v in w[7:10]])
    return out


def kit_spec(spec, me, parts_txt):
    """An oneoffs spec (S) for the era kit from what was measured and the make's choices (spec["cab"])."""
    axles, tyre, track = None, None, None
    for line in open(parts_txt):
        w = line.split()
        if w and w[0] == "axles":
            axles = [float(v) for v in w[1:3]]
        elif w and w[0] == "tyre":
            tyre = [float(v) for v in w[1:3]]
        elif w and w[0] == "track":
            track = [float(v) for v in w[1:3]]
    hip, wc = me["hip"], me["wheel"]
    C = {
        "era": "modern",
        "hip": (float(hip[2]) - .01, float(hip[1]) + .133),
        "hx": float(hip[0]),
        "floor": float(hip[1]) - .30,
        "wheel": tuple(wc),
        "dash": float(wc[2]) + .27,
        "dashy": me["cowl"] - .06,
        "ddep": max(.12, min(.27, me["win"] - (wc[2] + .27) + .10)),
        "sw": .25, "sback": .62, "headrest": True,
    }
    C.update(spec.get("cab", {}))
    S = {"cab": C, "name": spec["name"], "maker": spec["make"], "year": spec["year"], "zf": axles[0], "zr": axles[1],
         "R": tyre[0], "tw": tyre[1], "trf": track[0], "trr": track[1], "_cowl": me["cowl"] - .035}
    return S


def rebuild(m, cab, spec, parts_txt, verbose=True):
    """Takes the model's own seats, dash, console and wheel out and puts the era kit's in. Returns the kit's part
    (for the body) and the changed moving pieces."""
    import eracab
    import parts as P_
    seats, size = read_parts(parts_txt)
    piv = read_pivots(parts_txt)
    me = measure(m, seats, size, piv)
    S = kit_spec(spec, me, parts_txt)
    C = S["cab"]
    w = me["inner"] - .02
    P, N, Co, M, U, T = m["body"]
    lab, k = _comps(P, T)
    order = np.argsort(lab)
    bounds = np.searchsorted(lab[order], np.arange(k + 1))
    dz0 = cab.zf + .30                                        # the dash's room: from the knees to the windscreen's foot
    drop = np.zeros(len(T), bool)
    n = {"seats": 0, "dash": 0, "console": 0}
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if not len(idx):
            continue
        Q = P[T[idx].ravel()]
        lo, hi = Q.min(0), Q.max(0)
        if (hi - lo)[[0, 2]].min() > 1.0:
            continue                                          # the floor pan, the roof: the shell
        if cab.seat_of(lo, hi) and hi[1] > cab.hipy - .05:
            drop[idx] = True; n["seats"] += 1
        elif np.all(lo >= (-w - .10, cab.floor + .02, dz0)) and np.all(hi <= (w + .10, me["cowl"] + .05, me["win"] + .06)):
            drop[idx] = True; n["dash"] += 1
        elif np.all(lo >= (-.20, cab.floor - .02, cab.zr + .15)) and np.all(hi <= (.20, cab.hipy + .30, dz0 + .10)):
            drop[idx] = True; n["console"] += 1
    if verbose:
        print("taken out:", n, int(drop.sum()), "triangles")
    m["body"] = (P, N, Co, M, U, T[~drop])
    kitp = Part("kit")
    eracab.GRID, eracab.GRID_REAR = spec.get("grid", (.006, .010))
    eracab.build(kitp, S, w, True)
    if len(cab.rear):
        rw = min(w - .12, .68)
        eracab.bench(kitp, (0, C["hip"][1] + .02, float(cab.zr) - .01), rw, C["sback"] * .96, C, True)
    # the firewall behind the dash (the model's went with its dash)
    from looks import tone
    P_.box(kitp, (0, (me["cowl"] + C["floor"]) / 2, C["dash"] + .30), (w - .02, (me["cowl"] - C["floor"]) / 2, .008), tone((.10, .10, .105)))
    for ch in range(len(kitp.ch)):                            # the cabin's own: no road mud, the cabin's light
        Pk, Nk, Ck, Mk, Uk, Tk = kitp.ch[ch]
        bare = (Uk[:, 1] > -.5) & (Mk == PLAIN)              # (a lamp's, a screen's or metal's uv says what it is: those stay)
        if bare.any():
            Uk = Uk.copy(); Uk[bare] = (0., -1.); kitp.ch[ch] = (Pk, Nk, Ck, Mk, Uk, Tk)
    # its shading: ambient occlusion baked with the car's shell round it (the model's own parts carry theirs), lifted
    # as the cabins of our own cars are (the game lights a cabin again: build.inside_lift)
    shell = Part("shell")
    shell.ch = [m["body"]] + [m[k] for k in m if k.startswith("door_")]
    import bpy
    for ob in list(bpy.data.objects):                         # (Blender's start-up scene: its cube would join the bake)
        bpy.data.objects.remove(ob, do_unlink=True)
    ao = pack.bake({"c": kitp}, 32, .30, others=[shell])
    kitp = pack.shade(kitp, .70 + .30 * ao["c"])
    st = dict(spec.get("steer", {}))
    wheel, _ = P_.steering(me["wheel"], tilt=me["tilt"], fine=True, **st)
    moved = {"steering_wheel": wheel}
    for name in ("needle_speed", "needle_tach", "glovebox", "gear_lever"):
        if name in m and name in piv:
            moved[name] = _tiny(np.array(piv[name][0]) + (0, -.05, .05))
    if verbose:
        print("kit:", kitp.tris(), "triangles; wheel", wheel.tris(), "; hip", C["hip"], "dash", round(C["dash"], 3), "w", round(w, 3))
    return kitp, moved


def _wheel_frame(piv):
    c = np.array(piv[0], float)
    ax = np.array(piv[1], float); ax /= np.linalg.norm(ax)
    up = np.array([0, 1., 0]) - ax * ax[1]; up /= np.linalg.norm(up)
    side = np.cross(up, ax)
    return c, ax, up, side


def reshape_wheel(mesh, piv, spec):
    """Sets the makes' wheels apart on the model's own wheel: a sports make's rim flattened across the bottom, an
    electric car's flattened top and bottom (a squared-off wheel), a truck's a size up."""
    shape, k = spec.get("wheel_shape"), spec.get("wheel_scale", 1.0)
    if not shape and k == 1.0:
        return mesh
    P, N, C, M, U, T = (np.array(a) for a in mesh)
    c, ax, up, side = _wheel_frame(piv)
    d = P - c
    a, v, h = d @ ax, d @ up, d @ side
    r = np.sqrt(v * v + h * h).max()
    def flat(v, lim):
        over = np.maximum(-v - lim, 0)
        return np.where(-v > lim, -(lim + over * .18), v)
    if shape in ("flatbottom", "squircle"):
        v = flat(v, .80 * r)
    if shape == "squircle":
        v = -flat(-v, .84 * r)
    v, h = v * k, h * k
    P = c + np.outer(a, ax) + np.outer(v, up) + np.outer(h, side)
    return (P, N, C, M, U, T)


def tint_cluster(mesh, piv, tint):
    """The make's instrument light: the lit marks of the dials behind the wheel take its colour (same brightness)."""
    P, N, C, M, U, T = (np.array(a) for a in mesh)
    c, ax, up, side = _wheel_frame(piv)
    d = P - c
    a, v, h = d @ ax, d @ up, d @ side
    lit = (M == 14) & (np.abs(h) < .20) & (v > -.06) & (v < .26) & (a > .03) & (a < .40)
    lit &= (C.max(1) - C.min(1)) < .25                       # the white and pale marks, not the red needles
    if lit.any():
        L = _lum(C[lit])
        t = np.asarray(tint, float); t = t / max(_lum(t[None])[0], 1e-3)
        C = C.copy(); C[lit] = np.clip(L[:, None] * t, 0, 1)
    print("cluster: tinted", int(lit.sum()), "lit points")
    return (P, N, C, M, U, T)


def bake_cabin(out, added, first):
    """Ambient occlusion on the cabin: the trimmed surfaces of the body and doors, what dress() added and the wheel,
    baked with the whole car round them, lifted as our own cars' cabins are (.70 + .30 ao)."""
    import bpy
    for ob in list(bpy.data.objects):                         # (Blender's start-up cube would join the bake)
        bpy.data.objects.remove(ob, do_unlink=True)
    subs, back = {}, {}
    for name in ["body"] + [k for k in out if k.startswith("door_")]:
        P, N, C, M, U, T = out[name].ch[0]
        sel = (T >= first[name]).all(1)
        if not sel.any():
            continue
        used, inv = np.unique(T[sel], return_inverse=True)
        q = Part(name)
        q.ch = [(P[used], N[used], C[used], M[used], U[used], inv.reshape(-1, 3))]
        subs[name] = q
        back[name] = used
    for i, a in enumerate(added):
        subs["add%d" % i] = a
    for k in ("steering_wheel", "gear_lever"):
        if k in out:
            subs[k] = out[k]
    shell = Part("shell")
    shell.ch = [out[k].ch[0] for k in out if k == "body" or k.startswith("door_")]
    ao = pack.bake(subs, 32, .30, others=[shell])
    for k, q in subs.items():
        # light colours take half the shading: on white the bake's noise in tight corners read as dirty smudges
        lum = _lum(np.concatenate([c[2] for c in q.ch]))
        sh = pack.shade(q, np.where(lum > .55, .93 + .07 * ao[k], np.where(lum > .40, .85 + .15 * ao[k], .70 + .30 * ao[k])))
        if k in back:
            P, N, C, M, U, T = out[k].ch[0]
            C = C.copy()
            C[back[k]] = sh.ch[0][2]
            out[k].ch[0] = (P, N, C, M, U, T)
        elif k.startswith("add"):
            added[int(k[3:])].ch = sh.ch
        else:
            out[k].ch = sh.ch
    print("cabin AO baked:", {k: q.tris() for k, q in subs.items()})


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    slug, src, dst = args[:3]
    parts = sys.argv[sys.argv.index("--parts") + 1] if "--parts" in sys.argv else os.path.join(os.path.dirname(src), slug + ".parts")
    spec = dict(SPECS[slug])
    # the make's cabin choices (colours, trim codes, gauges, shift) as its build_car style gives them
    sty = os.path.join(HERE, "..", "styles", slug + ".json")
    if os.path.exists(sty):
        import json
        cabs = json.load(open(sty)).get("cab", {})
        spec["cab"] = {k: (tuple(v) if isinstance(v, list) and not (v and isinstance(v[0], int) and isinstance(v[1], list)) else
                           ((v[0], tuple(v[1]), *v[2:]) if isinstance(v, list) else v)) for k, v in cabs.items()}
    spec["cab"] = dict(spec.get("cab", {}), **spec.get("cabx", {}))   # the make's dash: screen, vents, dials, climate
    seats, size = read_parts(parts)
    cab = Cabin(seats, size)
    m = pack.read(src)
    out = {}
    added = []
    kitp, moved = (None, {})
    if "--rebuild" in sys.argv:
        kitp, moved = rebuild(m, cab, spec, parts)
        added.append(kitp)
    door_add = {}
    first = {}                                               # per mesh: where its trimmed (cabin) vertices begin
    for name, mesh in m.items():
        P, N, C, M, U, T = mesh
        first[name] = len(P)
        if name == "body" and "--rebuild" not in sys.argv:
            # a thin shelf the model has across both footwells under the dash, seen edge-on as a pale line floating
            # over the footwells' front wall: taken out (the footwell wall dress() closes stands behind it)
            lab, k = _comps(P, T)
            order = np.argsort(lab)
            bounds = np.searchsorted(lab[order], np.arange(k + 1))
            gone = np.zeros(len(T), bool)
            for i in range(k):
                idx = order[bounds[i]:bounds[i + 1]]
                if not len(idx):
                    continue
                Q = P[T[idx].ravel()]
                lo, hi = Q.min(0), Q.max(0)
                if (hi - lo)[1] < .015 and (hi - lo)[0] > .9 and lo[2] > cab.zf + .8 and cab.floor + .15 < lo[1] < cab.hipy + .25:
                    gone[idx] = True
            if gone.any():
                print("body: took out", int(gone.sum()), "triangles of an edge-on shelf")
                T = T[~gone]
                mesh = (P, N, C, M, U, T)
                m["body"] = mesh
        if name == "body":
            code, seat = classify_body(P, N, C, M, U, T, cab, spec)
            if "--rebuild" not in sys.argv:
                dp, dmoved, door_add = dress(m, cab, spec, code, parts)
                added.append(dp)
                moved.update(dmoved)
            st = TR.seam_stitch(P, N, T, np.where(seat)[0], spec["thread"], crease=spec.get("crease", 44.0),
                                min_len=spec.get("stitch_min", .012), max_turn=spec.get("stitch_turn", 100.0),
                                min_run=spec.get("stitch_run", .12), fcol=C[T[np.where(seat)[0], 0]],
                                valley_run=spec.get("valley_run", .35))
            added.append(st)
            print("body: coded", int((code > 0).sum()), "of", len(T), "triangles; seats", int(seat.sum()), "stitches", st.tris())
            mesh = apply(mesh, code, spec)
            if spec.get("cluster"):
                mesh = tint_cluster(mesh, read_pivots(parts)["steering_wheel"], spec["cluster"])
        elif name.startswith("door_"):
            side = 1.0 if P[:, 0].mean() > 0 else -1.0
            code = classify_door(P, N, C, M, U, T, cab, spec, side)
            print(name + ": coded", int((code > 0).sum()), "of", len(T))
            mesh = apply(mesh, code, spec)
        elif name in moved:
            q = Part(name)
            q.ch = moved[name].ch if hasattr(moved[name], "ch") else [moved[name]]
            out[name] = q
            continue
        elif name == "steering_wheel":
            code = np.where(M[T[:, 0]] == PLAIN, float(spec["wheel"]), 0.0)
            hub = P[T].mean(1)
            c0 = P.mean(0)
            # the rim (the ring's outer half), not the hub and spokes: moulded plastic there
            r = np.linalg.norm((hub - c0)[:, [0, 1]], axis=1)
            code[(code > 0) & (r < .75 * r.max())] = MOULDED

            def wear(Q, kc, c0=c0):
                # hands at ten to two: the rim's upper sides
                d = Q - c0
                a = np.arctan2(d[:, 1], np.abs(d[:, 0]))
                return np.where(kc == spec["wheel"], .0018 * np.clip(1 - np.abs(a - .6) / .5, 0, 1), 0.0)
            mesh = apply(mesh, code, spec, wear)
            mesh = reshape_wheel(mesh, read_pivots(parts)["steering_wheel"], spec)
            print("steering wheel: coded", int((code > 0).sum()), "shape", spec.get("wheel_shape", "round"))
        elif name.startswith(("gear_lever", "glovebox", "visor_")):
            code = np.where(M[T[:, 0]] == PLAIN, float(MOULDED), 0.0)
            mesh = apply(mesh, code, spec)
        q = Part(name)
        q.ch = [tuple(np.asarray(a) for a in mesh)]
        out[name] = q
    if "--rebuild" not in sys.argv and "--no-ao" not in sys.argv:
        bake_cabin(out, added, first)
    for st in added:
        out["body"].ch += st.ch
    for dn, q in (door_add.items() if "--rebuild" not in sys.argv else []):
        out[dn].ch += q.ch
    pack.write(dst, out)
    print("wrote", dst)


if __name__ == "__main__":
    main()
