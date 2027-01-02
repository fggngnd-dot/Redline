"""Fits parts from this library into a car pack in place of the stand-ins it replaces.

    python fit.py SLUG SRC.near.carpack SRC.parts DST.near.carpack

Each car has a spec (SPECS below): every entry names the library part, the box of stand-in pieces it takes out
(a welded piece goes only when every one of its points lies in that box, so body panels and hoses running through
stay), where the part's base sits in car space and which way it faces. Parts are built in Blender (library space:
X across, Y back to front, Z up) and written into the pack's body with their own colours; metal parts stay metal.
After fitting, every new part is checked against the closed hood and against the pieces left in the bay."""
import os, sys, math, json
HERE = os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x")))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'oneoffs'))
import numpy as np, bpy
import pack
from kit import Part, look, PLAIN, METAL
from common import clear
import battery as _bat, airbox as _abx, underhood as _uh, ignition as _ign, battery2 as _bat2, airbox2 as _abx2, fusebox2 as _fb2, coils2 as _cop, clamps2 as _clp
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

SPECS = {
    # Hoshida Serene (Toyoyo Calmly): 2.5 twin cam, battery front right, air box front left with the fuse box behind it
    "toyoyo-calmly-hand": [
        dict(part="battery", take=((-.56, .52, 1.88), (-.37, .76, 2.24)), at=(-.465, .53, 2.022), yaw=90, mirror=True,
             args=dict(L=.25, W=.165, H=.15, label_rgb=(.10, .30, .62), leads='neg'),
             # the car's own red cable comes in over the old battery's top: its last 7 cm come down into the new post's boot
             bend=[((-.493, .757, 1.93), .07, (0, -.045, 0))]),
        dict(part="airbox", take=((.29, .62, 1.73), (.51, .79, 1.99)), at=(.40, .635, 1.86), yaw=0,
             args=dict(L=.20, W=.235, H=.136, bellows=False, snorkel=False)),
        dict(part="fusebox", take=((.32, .76, 1.51), (.45, .86, 1.745)), at=(.385, .772, 1.59), yaw=0,
             args=dict(L=.17, W=.11, H=.078)),
    ],
}

def build(part, args):
    clear()
    if part == "battery2": _bat2.battery2(**args)
    elif part == "airbox2": _abx2.airbox2(**args)
    elif part == "fusebox2": _fb2.fusebox2(**args)
    elif part == "battery": _bat.battery(**args)
    elif part == "airbox": _abx.airbox(**args)
    elif part == "fusebox": _uh.fusebox(**args)
    elif part == "alternator": _uh.alternator(**args)
    elif part == "master_cylinder": _uh.master_cylinder(**args)
    elif part == "reservoir": _uh.reservoir(**args)
    elif part == "coil_rail": _ign.coil_rail(**args)
    else: raise SystemExit("unknown part " + part)
    return list(bpy.data.objects)

def arrays(ob):
    """One Blender object -> (P, N, T, colour, metal) in library space, split at hard edges."""
    me = ob.data; me.calc_loop_triangles()
    co = np.array([v.co[:] for v in me.vertices]); cn = np.array([c.vector[:] for c in me.corner_normals])
    lt = me.loop_triangles; vi = np.array([t.vertices[:] for t in lt]); li = np.array([t.loops[:] for t in lt])
    key = np.c_[vi.ravel(), np.round(cn[li.ravel()] * 1000)]
    uk, inv = np.unique(key, axis=0, return_inverse=True); inv = inv.ravel()
    P = co[uk[:, 0].astype(int)]; N = np.zeros((len(uk), 3)); N[inv] = cn[li.ravel()]
    m = ob.data.materials[0]
    return P, N, inv.reshape(-1, 3), np.array(m.diffuse_color[:3]), m.metallic > .5

def to_car(P, yaw, at, mirror=False):
    if mirror: P = P * np.array([1, -1, 1])
    a = math.radians(yaw); c, s = math.cos(a), math.sin(a)
    X = P[:, 0] * c - P[:, 1] * s; Y = P[:, 0] * s + P[:, 1] * c
    return np.c_[-X, P[:, 2], Y] + np.asarray(at)          # library (X, Y, Z) -> car (-X, Z, Y): a turn, not a mirror

def to_lib(Q, yaw, at, mirror=False):
    """Car space back to library space (the inverse of to_car)."""
    Q = np.atleast_2d(np.asarray(Q, float)) - np.asarray(at); Xr, Yr, Z = -Q[:, 0], Q[:, 2], Q[:, 1]
    a = math.radians(yaw); c, s = math.cos(a), math.sin(a)
    X = Xr * c + Yr * s; Y = -Xr * s + Yr * c
    if mirror: Y = -Y
    return np.c_[X, Y, Z]

def welded(P, T):
    key = np.round(P / .001).astype(np.int64); _, w = np.unique(key, axis=0, return_inverse=True); w = w.ravel(); WT = w[T]; n = WT.max() + 1
    r = np.r_[WT[:, 0], WT[:, 1], WT[:, 2]]; c = np.r_[WT[:, 1], WT[:, 2], WT[:, 0]]
    _, lab = connected_components(coo_matrix((np.ones(len(r)), (r, c)), shape=(n, n)), directed=False)
    return lab[WT[:, 0]]

# Round 2: what each make fits (kind, maker's name, size print, colours). Makes and eras differ: Japanese cars carry
# pale translucent flooded batteries, American ones black top-posts, German ones low AGM boxes with the posts sunk in.
MAKES = {
    "toyoyo": dict(battery=dict(kind="flooded", brand="ARATA", spec="12V  45Ah  430 CCA", case_rgb=(.74, .74, .70), lid_rgb=(.20, .20, .21), accent=(.10, .30, .65)),
                   airbox=dict(kind="panel", brand="TOYOYO   2.5  DOHC"), fusebox=dict(kind="jp"), coils="jp"),
    "hondont": dict(battery=dict(kind="flooded", brand="KOMORI", spec="12V  40Ah  390 CCA", case_rgb=(.80, .80, .78), lid_rgb=(.12, .12, .13), accent=(.75, .10, .08)),
                    airbox=dict(kind="panel", brand="HONDONT   i-VT", rgb=(.045, .045, .05)), fusebox=dict(kind="jp"), coils="jp"),
    "dodgy": dict(battery=dict(kind="agm", brand="MAXWELL", spec="12V  80Ah  800 CCA", accent=(.80, .10, .08)),
                  airbox=dict(kind="panel", brand="DODGY   5.7  V8"), fusebox=dict(kind="us"), coils="us"),
    "fraud": dict(battery=dict(kind="flooded", brand="TRUCORE", spec="12V  75Ah  750 CCA", case_rgb=(.05, .05, .055), lid_rgb=(.10, .22, .50), accent=(.92, .92, .90)),
                  airbox=dict(kind="panel", brand="FRAUD   MOTOR CRAFT", rgb=(.05, .05, .055)), fusebox=dict(kind="us"), coils="us"),
    "bmv": dict(battery=dict(kind="euro", brand="VOLTHAUS", spec="12V  90Ah  900A EN", accent=(.75, .75, .78), holddown="foot"),
                airbox=dict(kind="long", brand="BMV   M-SIX"), fusebox=dict(kind="de"), coils="de"),
}
def make_of(slug):
    return MAKES.get(slug.split("-")[0])

# The handed-over cars' engine kit repeats the same stand-in boxes (sorted sizes, m), placed per car.
KIT = {"battery": (.169, .179, .249), "airbox": (.129, .199, .239), "fusebox": (.079, .119, .219)}

def auto_spec(P, C, T, tl, bay_lo, bay_hi, tol=.008, make=None):
    """Spec entries for every kit stand-in found in the bay: each is taken out with whatever lies on it (lid, ribs,
    clips, terminal caps) and the library part goes on the same footing, sized to the same room."""
    n = tl.max() + 1; lo = np.full((n, 3), 9.); hi = np.full((n, 3), -9.)
    np.minimum.at(lo, tl, P[T].min(1)); np.maximum.at(hi, tl, P[T].max(1)); s = hi - lo; c = (lo + hi) / 2
    inbay = np.all((c > bay_lo) & (c < bay_hi), 1)
    cnt = np.bincount(tl, minlength=n); col = np.zeros((n, 3)); np.add.at(col, tl, C[T].mean(1)); col /= np.maximum(cnt, 1)[:, None]
    red = (col[:, 0] > .45) & (col[:, 1] < .25)
    ops = []
    for kind, dims in KIT.items():
        for k in np.nonzero(inbay & (np.abs(np.sort(s, 1) - np.array(dims)).max(1) < tol) & (col.max(1) < .2))[0]:
            a, b = lo[k].copy(), hi[k].copy()
            # what lies on it goes with it: pieces whose footprint is inside its own (+1.2 cm) and sit within 6 cm above its top
            on = inbay & np.all((lo[:, [0, 2]] > a[[0, 2]] - .012) & (hi[:, [0, 2]] < b[[0, 2]] + .012), 1) & (lo[:, 1] > b[1] - .03) & (hi[:, 1] < b[1] + .06)
            top = max(b[1], hi[on, 1].max() if on.any() else b[1])
            take = (a - .012, np.r_[b[0] + .012, top + .004, b[2] + .012]); base = np.r_[c[k][0], a[1], c[k][2]]
            sx, sz = s[k][0], s[k][2]; along_z = sz > sx; room = top - a[1]
            if kind == "battery":
                L, W = (sz, sx) if along_z else (sx, sz); H = room - .036
                if make:
                    op = dict(part="battery2", take=take, at=tuple(base), args=dict(make["battery"], L=L - .004, W=W - .004, H=H + .012))
                    pk = op["args"]["kind"]   # (the car's red lead comes into the back of the + boot)
                    postf = lambda L, W, H: (L * .5 - (.035 if pk == "euro" else .045) - .07, W * .5 - (.024 if pk == "euro" else .03), H - (.018 if pk == "euro" else 0) + .0105)
                else:
                    op = dict(part="battery", take=take, at=tuple(base), args=dict(L=L - .004, W=W - .004, H=H, leads="neg"))
                    postf = lambda L, W, H: (-L * .38, W * .28, H + .02)
                # which way round: the positive post under the car's own red lead, whose end is then brought onto it
                lead = None
                for j in np.nonzero(red & inbay)[0]:
                    V = P[np.unique(T[tl == j].ravel())]
                    q = np.all((V[:, [0, 2]] > a[[0, 2]] - .04) & (V[:, [0, 2]] < b[[0, 2]] + .04), 1) & (V[:, 1] > b[1] - .03) & (V[:, 1] < top + .07)
                    if q.sum() > 3 and not on[j]:                 # its end: the window point farthest along the lead
                        far = V[q][np.argmax(np.linalg.norm(V[q] - V.mean(0), axis=1))]
                        lead = V[np.linalg.norm(V - far, axis=1) < .02].mean(0)
                best = None
                for yaw in ((90, 270) if along_z else (0, 180)):
                    for mi in (False, True):
                        post = to_car(np.array([postf(L, W, H)]), yaw, base, mi)[0]
                        d = 0 if lead is None else np.linalg.norm((post - lead)[[0, 2]])
                        if best is None or d < best[0]: best = (d, yaw, mi, post)
                op.update(yaw=best[1], mirror=best[2])
                if lead is not None:
                    if make:   # the car's red lead is cut back 8 cm from its end; a new cable runs from the boot to the cut
                        op["cut"] = (tuple(lead), .08)
                    else:
                        op["bend"] = [(tuple(lead), .09, tuple(best[3] + np.r_[0, .008, 0] - lead))]
            elif kind == "airbox":
                if make:
                    op = dict(part="airbox2", take=take, at=tuple(base), yaw=0, args=dict(make["airbox"], L=sx, W=sz, H=room * .97, snorkel=False, boot_len=.05))
                else:
                    op = dict(part="airbox", take=take, at=tuple(base), yaw=0, args=dict(L=sx, W=sz, H=room * .97, bellows=False, snorkel=False))
            else:
                L, W = (sz, sx) if along_z else (sx, sz)
                if make:
                    op = dict(part="fusebox2", take=take, at=tuple(base), yaw=90 if along_z else 0, args=dict(make["fusebox"], L=L - .02 - (.06 if make["fusebox"]["kind"] in ("jp", "de") else 0), W=W, H=room * .92))
                else:
                    op = dict(part="fusebox", take=take, at=tuple(base), yaw=90 if along_z else 0, args=dict(L=L - .02, W=W, H=room * .92))
            if not any(o["part"] == op["part"] and np.linalg.norm(np.subtract(o["at"], op["at"])) < .02 for o in ops):
                ops.append(op)                              # (some packs carry a second copy of a piece: one part each)
    return ops

def coil_banks(P, C, T, tl, engine):
    """The car's stand-in coil boxes on the cam covers: rows of three or more like dark cubes (1.5-4.5 cm) evenly
    spaced over the engine. Returns the pieces to take out and, per bank, the plug points in order plus the way the
    loom lies off it."""
    n = tl.max() + 1; lo = np.full((n, 3), 9.); hi = np.full((n, 3), -9.)
    np.minimum.at(lo, tl, P[T].min(1)); np.maximum.at(hi, tl, P[T].max(1)); s = hi - lo; c = (lo + hi) / 2
    cnt = np.bincount(tl, minlength=n); col = np.zeros((n, 3)); np.add.at(col, tl, C[T].mean(1)); col /= np.maximum(cnt, 1)[:, None]
    ex, ey, ez = engine
    cand = (s.max(1) > .015) & (s.max(1) < .045) & (col.max(1) < .12) & (np.abs(c[:, 0] - ex) < .42) & (np.abs(c[:, 2] - ez) < .5) & (c[:, 1] > ey + .2)
    groups = {}
    for k in np.nonzero(cand)[0]: groups.setdefault((tuple(np.round(np.sort(s[k]), 2)), cnt[k]), []).append(k)
    rows = []
    for ks in groups.values():
        ks = [k for i, k in enumerate(ks) if all(np.linalg.norm(c[k] - c[j]) > .012 for j in ks[:i])]   # (doubled copies)
        for ax, other in ((2, 0), (0, 2)):                                   # rows along the car, or across it
            by = {}
            for k in ks: by.setdefault(round(c[k][other] / .02), []).append(k)
            for r in by.values():
                if len(r) < 3: continue
                r = sorted(r, key=lambda k: c[k][ax]); d = np.diff([c[k][ax] for k in r])
                if d.min() > .065 and d.max() < .135 and d.max() - d.min() < .03 and np.ptp([c[k][1] for k in r]) < .02:
                    rows.append((ax, other, r))
    # one row per bank: the tallest stand-ins of a bank are its coils; others within 3 cm go with them
    banks = []; take = set()
    for ax, other, r in sorted(rows, key=lambda t: -np.mean([s[k].max() for k in t[2]])):
        if any(abs(np.mean([c[k][other] for k in r]) - b["line"]) < .05 and b["ax"] == ax for b in banks): continue
        pts = []
        for k in r:
            near = np.nonzero(cand & (np.linalg.norm(c - c[k], axis=1) < .03))[0]
            # (and the rest of the stand-in: its side plates and lid, dark pieces wholly within 2 cm of its footprint)
            a0 = lo[near].min(0) - (.012, .008, .012); b0 = hi[near].max(0) + (.012, .03, .012)
            box = np.nonzero(np.all((lo > a0) & (hi < b0), 1) & (col.max(1) < .2) & (s.max(1) < .066))[0]
            # (and the frame the stand-in sat in: a low dark surround centred on it, up to 10 cm across)
            fr = np.nonzero((col.max(1) < .2) & (s.max(1) < .10) & (s[:, 1] < .03) & np.all(np.abs(c[:, [0, 2]] - c[k][[0, 2]]) < .015, 1) & (lo[:, 1] > lo[near, 1].min() - .012))[0]
            brc = c[(col.max(1) > .45) & (s.max(1) < .12)]       # (not a filler cap's body: it has its bright handle on it)
            fr = [f for f in fr if not np.any(np.all((brc > lo[f] - .002) & (brc < hi[f] + .012), 1))]
            take.update(near.tolist()); take.update(box.tolist()); take.update(fr)
            pts.append(np.r_[c[k][0], lo[near, 1].min(), c[k][2]])
        banks.append(dict(ax=ax, other=other, line=float(np.mean([c[k][other] for k in r])), pts=np.array(pts)))
    for b in banks:
        o = b["other"]; dirv = np.zeros(3)
        if len(banks) > 1: dirv[o] = -np.sign(b["line"] - (ex if o == 0 else ez)) or 1     # toward the valley
        else: dirv[o] = np.sign(b["line"] - (ex if o == 0 else ez)) or -1                 # away from the engine's middle
        b["side"] = dirv
        # a filler cap standing on a plug spot (bright handle on a dark cap) moves off the plug line, beside it
        bright = (col.max(1) > .45) & (s.max(1) < .12)
        b["move"] = []
        for q in b["pts"]:
            on = bright & np.all(np.abs(c[:, [0, 2]] - q[[0, 2]]) < .03, 1) & (lo[:, 1] > q[1] - .01)
            if on.any():
                cc = c[on].mean(0); grp = np.all(np.abs(c[:, [0, 2]] - cc[[0, 2]]) < .045, 1) & (lo[:, 1] > q[1] - .012) & (s.max(1) < .09)
                grp &= ~np.isin(np.arange(n), list(take)); b["move"] += np.nonzero(grp)[0].tolist()
        # the car's own engine loom, if one runs along the bank close by: the coils plug into it
        ax, line = b["ax"], b["line"]; pa = b["pts"][:, ax]; top = b["pts"][:, 1].max() + .03
        long_ = (col.max(1) < .12) & (lo[:, ax] < pa.min() + .03) & (hi[:, ax] > pa.max() - .03) & (s[:, o] < .04) & (s[:, o] > .008) & (s[:, 1] > .5 * s[:, o]) & (s[:, 1] < 2.2 * s[:, o]) & (np.abs(c[:, 1] - top) < .045)
        acr = c[:, o] - line; ok = long_ & (np.abs(acr) > .03) & (np.abs(acr) < .11)
        if ok.any():
            k = np.nonzero(ok)[0][np.argmin(np.abs(acr[ok]))]; b["side"] = np.zeros(3); b["side"][o] = np.sign(acr[k])
            b["loom_off"] = float(abs(acr[k])); b["loom_y"] = float(c[k, 1])
    return sorted(take), banks

def hose_ends(P, C, T, tl, engine, keep):
    """Ends of the car's own hoses where they push onto a neck or pipe: dark tube pieces (1.6-6 cm across) whose two
    far ends (found along the mesh) each sit against another piece. Returns (centre, axis into the hose, radius)."""
    from scipy.sparse.csgraph import dijkstra
    key = np.round(P / .001).astype(np.int64); _, w = np.unique(key, axis=0, return_inverse=True); w = w.ravel()
    Pw = np.zeros((w.max() + 1, 3)); Pw[w] = P; WT = w[T]
    n = tl.max() + 1; lo = np.full((n, 3), 9.); hi = np.full((n, 3), -9.)
    np.minimum.at(lo, tl, P[T].min(1)); np.maximum.at(hi, tl, P[T].max(1)); s = hi - lo; c = (lo + hi) / 2
    cnt = np.bincount(tl, minlength=n); col = np.zeros((n, 3)); np.add.at(col, tl, C[T].mean(1)); col /= np.maximum(cnt, 1)[:, None]
    ex, ey, ez = engine
    cand = (col.max(1) < .12) & (s.max(1) > .12) & (s.max(1) < .9) & (cnt > 60) & (np.abs(c[:, 0]) < .8) & (c[:, 1] > ey - .25) & (np.abs(c[:, 2] - ez) < .9)
    other = np.unique(WT[keep].ravel()); out = []
    redc = P[T].mean(1)[(C[T].mean(1)[:, 0] > .45) & (C[T].mean(1)[:, 1] < .25)]   # (a part a red cable runs to is electric: a starter, not a hose)
    cand &= np.array([not (len(redc) and np.any(np.all((redc > lo[k] - .02) & (redc < hi[k] + .02), 1))) for k in range(n)])
    for k in np.nonzero(cand)[0]:
        TT = WT[tl == k]; vs = np.unique(TT); idx = {v: i for i, v in enumerate(vs)}; loc = np.vectorize(idx.get)(TT); V = Pw[vs]
        r_ = np.r_[loc[:, 0], loc[:, 1], loc[:, 2]]; c_ = np.r_[loc[:, 1], loc[:, 2], loc[:, 0]]
        G = coo_matrix((np.linalg.norm(V[r_] - V[c_], axis=1) + 1e-9, (r_, c_)), shape=(len(V), len(V))).tocsr()
        d0 = dijkstra(G, directed=False, indices=0); d0[~np.isfinite(d0)] = -1; A = int(np.argmax(d0))
        dA = dijkstra(G, directed=False, indices=A); dA[~np.isfinite(dA)] = -1; B = int(np.argmax(dA))
        if dA[B] < .22: continue                           # (a hose, not a short part like the starter)
        dB = dijkstra(G, directed=False, indices=B)
        mine = np.isin(other, vs); oth = Pw[other[~mine]]
        for dd in (dA, dB):
            e1 = V[(dd >= 0) & (dd < .02)]; e2 = V[(dd >= .02) & (dd < .045)]
            if len(e1) < 6 or len(e2) < 6: continue
            ce = e1.mean(0); ax = e2.mean(0) - ce; L = np.linalg.norm(ax)
            if L < 1e-4: continue
            ax /= L; X = e2 - e2.mean(0); rr = np.linalg.norm(X - np.outer(X @ ax, ax), axis=1)
            r = float(np.median(rr))
            if not (.008 < r < .03) or rr.std() > .35 * r: continue
            at = ce + ax * .012
            if abs(at[0]) > .6 or not (ey - .2 < at[1] < ey + .5) or abs(at[2] - ez) > .8: continue   # (in the bay only)
            near = np.linalg.norm(oth - ce, axis=1) < r + .012
            if near.sum() < 4: continue                     # an end in the air (or into the hood): no clamp
            out.append((at, ax, r + .0005))
    return out

def place(op):
    objs = build(op["part"], op["args"]); new = []; mi = op.get("mirror", False)
    for ob in objs:
        p, n, t, col, metal = arrays(ob)
        q = to_car(p, op["yaw"], op["at"], mi); nn = to_car(n, op["yaw"], (0, 0, 0), mi)
        new.append(dict(P=q, N=nn, T=t[:, ::-1] if mi else t, col=col, metal=metal, name=ob.name))
    return new

SOLID = ("case", "shell", "body", "lid")
def clash(new, Q, sh=.004):
    """Kept bay points inside the solid pieces (case, shell, body, lid) of a new part."""
    hit = np.zeros(len(Q), bool)
    for x in new:
        if any(k in x["name"] for k in SOLID):
            a, b = x["P"].min(0), x["P"].max(0); hit |= np.all((Q > a + sh) & (Q < b - sh), 1)
    return hit

def hood_gap(new, hood):
    if hood is None: return None
    allq = np.concatenate([x["P"] for x in new]); lo, hi = allq.min(0), allq.max(0); H = hood[0]
    over = (H[:, 0] > lo[0]) & (H[:, 0] < hi[0]) & (H[:, 2] > lo[2]) & (H[:, 2] < hi[2])
    return float(H[over, 1].min() - hi[1]) if over.any() else None

def fit(slug, src, parts_path, dst):
    meshes = pack.read(src); P, N, C, M, U, T = meshes["body"]; hood = meshes.get("hood")
    tl = welded(P, T); keep = np.ones(len(T), bool); added = []; report = []
    spec = SPECS.get(slug)
    if spec is None:
        hz = hood[0][:, 2]
        spec = auto_spec(P, C, T, tl, np.array([-.85, .15, hz.min() - .05]), np.array([.85, 1.4, hz.max() + .05]), make=make_of(slug))
    for op in spec:
        lo, hi = map(np.asarray, op["take"])
        inside = np.all((P >= lo) & (P <= hi), 1)
        comp_all = np.bincount(tl, weights=(~inside[T]).sum(1), minlength=tl.max() + 1) == 0   # every point inside
        gone = comp_all[tl] & keep
        uv = U[np.unique(T[gone].ravel())]; op_uv = tuple(np.median(uv, 0)) if len(uv) else (0.0, -1.0)
        keep &= ~gone
        kv = np.unique(T[keep].ravel())
        # too tall for the closed hood: lower the part's height until it clears by 8 mm
        new = place(op)
        for _ in range(6):
            g = hood_gap(new, hood)
            if g is None or g >= .008 or "H" not in op["args"]: break
            op["args"]["H"] += g - .008; new = place(op)
        # clear of the pieces that stay: slide it up to 8 cm along the floor until nothing of theirs is inside it
        if op["part"] not in ("airbox", "airbox2"):                          # (the car's own ducts run into an air box: meant)
            base = np.asarray(op["at"], float); best = None
            for r in (0, .01, .02, .03, .04, .05, .06, .08):
                for dx, dz in ((0, 0),) if r == 0 else ((r, 0), (-r, 0), (0, r), (0, -r)):
                    op["at"] = tuple(base + (dx, 0, dz)); new = place(op); n_in = int(clash(new, P[kv]).sum())
                    if best is None or n_in < best[0]: best = (n_in, op["at"])
                    if n_in == 0: break
                if best[0] == 0: break
            if op["at"] != best[1]: op["at"] = best[1]; new = place(op)
            if "bend" in op and tuple(base) != tuple(op["at"]):
                sh = np.asarray(op["at"]) - base; op["bend"] = [(c, r, tuple(np.asarray(d) + sh)) for c, r, d in op["bend"]]
        if op["part"] == "airbox2" and "duct_at" not in op["args"]:
            # The car's own intake duct runs into the box: find where it enters (the biggest kept piece inside it) and
            # give it a collar, its hose clamp and a plug-in MAF sensor there.
            sol = [x for x in new if x["name"] in ("ab2_shell", "ab2_lid")]
            if sol:
                a = np.min([x["P"].min(0) for x in sol], 0); b = np.max([x["P"].max(0) for x in sol], 0)
                Q = P[kv]; ins = np.all((Q > a + .004) & (Q < b - .004), 1)
                if ins.sum() > 30:
                    pid = tl[keep][np.isin(T[keep], kv[ins]).any(1)]; big = np.bincount(pid).argmax()
                    V = P[np.unique(T[keep][tl[keep] == big].ravel())]
                    vin = np.all((V > a + .004) & (V < b - .004), 1); grow = np.all((V > a - .03) & (V < b + .03), 1) & ~vin
                    if vin.sum() > 10 and grow.sum() > 10:
                        e = V[grow].mean(0); dv = e - V[vin].mean(0); dv /= max(np.linalg.norm(dv), 1e-6)
                        at = np.asarray(op["at"]); lib = lambda q: (-(q[0]), q[2], q[1])
                        op["args"].update(duct_at=lib(e - at), duct_dir=lib(dv), duct_r=float(min(.045, max(.025, np.ptp(V[grow], 0)[[0, 1, 2]].min() / 2))))
                        new = place(op)
                        for _ in range(6):                   # (the sensor on top counts for the hood too)
                            g = hood_gap(new, hood)
                            if g is None or g >= .008: break
                            op["args"]["H"] += g - .008; op["args"]["duct_at"] = tuple(np.add(op["args"]["duct_at"], (0, 0, g - .008))); new = place(op)
        if "cut" in op:
            # Everything of the car's red lead over and round the new battery (its old loop onto the stand-in's post)
            # goes; the lead now ends where it reaches the battery, and the new cable runs from the boot to that end.
            c, rad = op["cut"]; c = np.asarray(c)
            sol = [x for x in new if x["name"] == "b2_case"]
            lo_b = sol[0]["P"].min(0) - (.035, .01, .035); hi_b = sol[0]["P"].max(0) + (.035, .16, .035)
            inreg = np.all((P > lo_b) & (P < hi_b), 1)
            redt = (C[T].mean(1)[:, 0] > .45) & (C[T].mean(1)[:, 1] < .25)
            near_pcs = np.unique(tl[keep & redt & (np.linalg.norm(P[T].mean(1) - c, axis=1) < rad)])
            cut_t = keep & redt & np.isin(tl, near_pcs) & inreg[T].all(1)
            if cut_t.any():
                keep &= ~cut_t; kv = np.unique(T[keep].ravel())
                shared = np.intersect1d(np.unique(T[cut_t].ravel()), np.unique(T[keep & np.isin(tl, near_pcs)].ravel()))
                if len(shared):
                    # the open ends (welded groups of shared points): the one nearest the old end is where it is joined
                    g = np.round(P[shared] / .03).astype(int); _, gi = np.unique(g, axis=0, return_inverse=True); gi = gi.ravel()
                    # (the open end that carries on into the longest stretch of lead that is left: the real run, not a stub)
                    rest = keep & np.isin(tl, near_pcs); RT = T[rest]; lab = welded(P, RT); size = np.bincount(lab)
                    vlab = np.full(len(P), -1); vlab[RT[:, 0]] = lab; vlab[RT[:, 1]] = lab; vlab[RT[:, 2]] = lab
                    best_k = max(range(gi.max() + 1), key=lambda k: max(size[vlab[shared[gi == k]]].max() if (vlab[shared[gi == k]] >= 0).any() else 0, 0))
                    e = P[shared[gi == best_k]].mean(0)
                    op["args"]["pos_lead"] = tuple(to_lib(e, op["yaw"], op["at"], op.get("mirror", False))[0])
                    op["args"]["pos_cable"] = True
                    new = place(op)
        for c, rad, d in op.get("bend", ()):               # a kept cable or hose end brought onto its new fitting
            ax = np.asarray(d) == 0                         # distance measured square to the move, so a cable's cross-section moves as one
            if not ax.any(): ax = ~ax
            dist = np.linalg.norm((P - np.asarray(c))[:, ax], axis=1); w = np.clip(1 - dist / rad, 0, 1); w = w * w * (3 - 2 * w)
            vk = np.zeros(len(P), bool); vk[kv] = True
            P = P + np.outer(w * vk, d)
        for x in new: x["uv"] = op_uv
        added += new
        hit = clash(new, P[kv]); allq = np.concatenate([x["P"] for x in new])
        r = dict(part=op["part"], at=np.round(op["at"], 3).tolist(), yaw=op["yaw"], mirror=op.get("mirror", False),
                 args={k: (round(v, 3) if isinstance(v, float) else v) for k, v in op["args"].items()},
                 took=int(gone.sum()), tris=int(sum(len(x["T"]) for x in new)), hood_gap=hood_gap(new, hood), kept_pts_inside=int(hit.sum()))
        if hit.any():
            vt = np.zeros(len(P), bool); vt[kv[hit]] = True; ids, cnt = np.unique(tl[keep][vt[T[keep]].any(1)], return_counts=True)
            r["by_piece"] = {int(i): int(c) for i, c in zip(ids, cnt)}
        report.append(r)
    mk = make_of(slug); eng = None
    for ln in open(parts_path):
        w = ln.split()
        if len(w) == 5 and w[0].lower() == "point" and w[1] == "engine": eng = tuple(map(float, w[2:]))
    if mk and mk.get("coils") and eng and not os.environ.get("FIT_NO_COILS"):
        take, banks = coil_banks(P, C, T, tl, eng)
        if banks:
            for b in banks:                              # (filler caps off the plug line: 7 cm to the side away from the loom)
                if b["move"]:
                    vm = np.unique(T[np.isin(tl, b["move"])].ravel()); P = P.copy(); P[vm] -= b["side"] * .07
            gone = keep & np.isin(tl, take); uv = U[np.unique(T[gone].ravel())]; cuv = tuple(np.median(uv, 0)) if len(uv) else (0.0, -1.0)
            keep &= ~gone; kv = np.unique(T[keep].ravel())
            clear()
            for b in banks:
                lp = to_lib(b["pts"], 0, (0, 0, 0)); sd = to_lib(np.atleast_2d(b["side"]), 0, (0, 0, 0))[0]
                end = b["pts"][np.argmin(b["pts"][:, 2])] if b["ax"] == 2 else b["pts"][np.argmin(b["pts"][:, 0] * np.sign(b["pts"][:, 0].mean() or 1))]
                drop = to_lib(end + b["side"] * .09 + (0, -.12, -.04), 0, (0, 0, 0))[0]
                if b["ax"] == 2 and lp[0, 1] < lp[-1, 1]: lp = lp[::-1]      # (the loom's drop at the firewall end)
                _cop.cop_row([tuple(q) for q in lp], (sd[0], sd[1]), mk["coils"], drop=tuple(drop), loom_off=b.get("loom_off"))
            new = []
            for ob in list(bpy.data.objects):
                p_, n_, t_, col, metal = arrays(ob)
                new.append(dict(P=to_car(p_, 0, (0, 0, 0)), N=to_car(n_, 0, (0, 0, 0)), T=t_, col=col, metal=metal, name=ob.name, uv=cuv))
            added += new; hit = clash(new, P[kv])
            report.append(dict(part="coils2", banks=[dict(n=len(b["pts"]), line=round(b["line"], 3), ax=b["ax"], mid=np.round(b["pts"].mean(0), 3).tolist(), own_loom=b.get("loom_off")) for b in banks],
                               took=int(gone.sum()), tris=int(sum(len(x["T"]) for x in new)), hood_gap=hood_gap(new, hood)))
    if mk and eng and not os.environ.get("FIT_NO_CLAMPS"):
        ends = hose_ends(P, C, T, tl, eng, keep)
        if ends:
            clear(); kind = "spring" if mk.get("coils") == "jp" else "worm"
            for at, ax, r in ends:
                _clp.hose_clamp(tuple(to_lib(at, 0, (0, 0, 0))[0]), tuple(to_lib(np.atleast_2d(ax), 0, (0, 0, 0))[0]), r, kind)
            new = []
            for ob in list(bpy.data.objects):
                p_, n_, t_, col, metal = arrays(ob)
                new.append(dict(P=to_car(p_, 0, (0, 0, 0)), N=to_car(n_, 0, (0, 0, 0)), T=t_, col=col, metal=metal, name=ob.name, uv=(0.0, -1.0)))
            added += new
            report.append(dict(part="clamps2", kind=kind, n=len(ends), at=[np.round(a, 3).tolist() for a, _, _ in ends], tris=int(sum(len(x["T"]) for x in new))))
    body = Part("body"); body.ch.append((P, N, C, M.astype(np.int32), U, T[keep]))
    for x in added:
        q = x["P"]; body.raw(q, x["N"], x["T"], look(METAL if x["metal"] else PLAIN, x["col"]), np.tile(x["col"], (len(q), 1)), np.tile(x["uv"], (len(q), 1)))
    out = {}
    for name, (p, n, c, m, u, t) in meshes.items():
        if name == "body": out[name] = body; continue
        o = Part(name); o.ch.append((p, n, c, m.astype(np.int32), u, t)); out[name] = o
    pack.write(dst, out)
    for r in report: print(json.dumps(r))
    return report

if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    fit(*a[:4])
