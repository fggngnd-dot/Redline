"""Doors, hoods and trunks of the handed-over packs: what moves with each, and whether it swings clear.

    python doors.py [--csv OUT] PACK_FOLDER [slugs...]

PACK_FOLDER holds vehicles/<slug>/ folders (<slug>.near.carpack + <slug>.parts). For every door (door0-3), the
hood and the trunk:

  carried  pieces of other parts that ride along: chunks of the moving meshes (welded triangles) that lie outside
           the panel's own outline, its biggest painted skin grown by 6 cm: fore and aft for a door (its window
           frame stands above the skin), fore, aft and sideways for a lid. A front fender, a mirror base on the body, a pillar or a seat that swings away with
           the door leaves a hole in the car. Fails at CARRY_CM2 of surface.
  clip     the panel swung on its hinge from shut to open in 12 steps must not pass into the body, the glass or
           the other panels by more than CLIP_MM at CLIP_POINTS or more of its sampled points (check_swing.py's test: behind every surface within 3 cm).
           Points already behind something when shut (seals, latches) and the 6 cm round the hinge are left out.
  hinge    (side doors) a hinge that doesn't sit on the panel's edge: its distance from the panel's nearest point. A pivot in
           the middle of the door turns it about itself, through the body (the "tweak").

Needs numpy and scipy (tools/cars/oneoffs/pack.py reads RLCARPK3).
"""
import glob, math, os, sys
import numpy as np
from scipy.spatial import cKDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../oneoffs"))
import pack  # noqa: E402

CLIP_MM = 8.0
CLIP_POINTS = 40   # a few corners of a seal or a trim end brushing the dash end cap near the hinge make no clip
CARRY_CM2 = 40.0
HINGE_CM = 12.0
STEPS = 12
PAINT, GLASS = 11, 13
NAMES = ("door_", "hood", "trunk", "liftgate", "engine_lid", "bonnet", "boot", "tailgate")  # a work truck's tilt cab or bridge rides on these drivers too, whole
PANELS = ("door0", "door1", "door2", "door3", "hood", "trunk")


def parts_file(path):
    pieces, paths = [], {}
    for line in open(path):
        w = line.split()
        if not w:
            continue
        if w[0] == "piece" and len(w) >= 14:
            pieces.append({"name": w[1], "parent": w[2], "driver": w[3], "pivot": np.array(w[4:7], float),
                           "axis": np.array(w[7:10], float), "degrees": float(w[10]), "slide": float(w[11])})
        elif w[0] == "path":
            q = np.array(w[2:], float)
            if len(q) % 3 == 0:
                paths[w[1]] = q.reshape(-1, 3)
    return pieces, paths


def rot(axis, deg):
    a = np.asarray(axis, float); a = a / max(np.linalg.norm(a), 1e-9); t = math.radians(deg)
    c, s = math.cos(t), math.sin(t); x, y, z = a
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def depth(tree, N, P, k=12):
    d, i = tree.query(P, k=k, distance_upper_bound=.03)
    ok = np.isfinite(d); out = np.zeros(len(P))
    ii = np.where(ok, i, 0); v = P[:, None, :] - tree.data[ii]; dn = np.einsum("ijk,ijk->ij", v, N[ii])
    dn = np.where(ok, dn, -np.inf); behind = np.all(dn < 0, axis=1) & (ok.sum(1) >= 6)
    out[behind] = -dn[behind, 0]
    return out


def chunks(P, T):
    """Welded pieces: labels per triangle (union of triangles that share a corner, or a corner within 0.5 mm)."""
    q = np.round(P / 5e-4).astype(np.int64)
    _, weld = np.unique(q, axis=0, return_inverse=True)
    weld = weld.ravel()
    par = np.arange(weld.max() + 1)

    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]; a = par[a]
        return a
    W = weld[T]
    # union by repeated min-propagation (vectorised): fast enough for a few 100k corners
    lab = np.arange(len(par))
    for _ in range(200):
        m = lab[W].min(1)
        new = lab.copy()
        np.minimum.at(new, W[:, 0], m); np.minimum.at(new, W[:, 1], m); np.minimum.at(new, W[:, 2], m)
        new = new[new]
        if np.array_equal(new, lab):
            break
        lab = new
    return lab[W[:, 0]]


def area(P, T):
    return 0.5 * np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1)


def check(folder, slug):
    near = os.path.join(folder, slug, slug + ".near.carpack"); pf = os.path.join(folder, slug, slug + ".parts")
    if not (os.path.exists(near) and os.path.exists(pf)):
        return None
    pieces, paths = parts_file(pf)
    meshes = pack.read(near)
    byname = {p["name"]: p for p in pieces}

    def panel_of(name):
        seen = 0
        while name in byname and seen < 8:
            if byname[name]["driver"] in PANELS and name.startswith(NAMES):
                return byname[name]
            name = byname[name]["parent"]; seen += 1
        return None
    moving = {}  # panel name -> [mesh names]
    still = []
    for mname in meshes:
        if mname.startswith(("wheel_", "brake_")):
            continue
        part = mname[6:] if mname.startswith("glass_") else mname
        pn = panel_of(part)
        if pn is not None:
            moving.setdefault(pn["name"], []).append(mname)
        elif part in byname and byname[part]["driver"] != "fixed":
            continue  # steering, pedals, wipers, arms: they move themselves
        else:
            still.append(mname)
    Q = np.concatenate([meshes[k][0] for k in still]); NQ = np.concatenate([meshes[k][1] for k in still])
    full_tree = cKDTree(Q)
    half = float(np.abs(Q[:, 0]).max())
    out = []
    for pname, mnames in sorted(moving.items()):
        h = byname[pname]
        P = np.concatenate([meshes[k][0] for k in mnames]); N = np.concatenate([meshes[k][1] for k in mnames])
        Ts, M, base = [], [], 0
        for k in mnames:
            Ts.append(meshes[k][5] + base); M.append(meshes[k][3]); base += len(meshes[k][0])
        T = np.concatenate(Ts); M = np.concatenate(M)
        # --- carried: chunks outside the skin's outline
        lab = chunks(P, T); A = area(P, T)
        paintT = M[T[:, 0]] == PAINT
        carried_cm2, carried_at = 0.0, None
        if paintT.any():
            la = np.bincount(lab[paintT], weights=A[paintT])
            skin = int(np.argmax(la))
            S = P[np.unique(T[lab == skin])]
            lo, hi = S.min(0) - .06, S.max(0) + .06
            side = h["driver"].startswith("door")
            C = P[T].mean(1)
            if side:
                # a door's window frame and glass stand above its skin and its trim reaches in: only fore and aft count
                outside = (C[:, 2] < lo[2]) | (C[:, 2] > hi[2])
            else:
                outside = (C[:, 0] < lo[0]) | (C[:, 0] > hi[0]) | (C[:, 2] < lo[2]) | (C[:, 2] > hi[2])
            cl = np.bincount(lab[outside], weights=A[outside], minlength=lab.max() + 1)
            # a chunk counts when most of its surface is outside
            tot = np.bincount(lab, weights=A, minlength=lab.max() + 1)
            bad = np.where((cl > .5 * tot) & (cl * 1e4 >= 4.0))[0]
            carried_cm2 = float(cl[bad].sum() * 1e4)
            if len(bad):
                big = bad[np.argmax(cl[bad])]
                carried_at = C[lab == big].mean(0)
        # --- hinge: pivot to the panel
        piv, ax = h["pivot"], h["axis"] / max(np.linalg.norm(h["axis"]), 1e-9)
        sub = P[::7]
        off = sub - piv; radial = np.linalg.norm(off - np.outer(off @ ax, ax), axis=1)
        hinge_cm = float(radial.min() * 100) if h["degrees"] > 0 and h["driver"].startswith("door") else 0.0
        # --- clip
        Ps = P[::3]
        keep = np.linalg.norm((Ps - piv) - np.outer((Ps - piv) @ ax, ax), axis=1) >= .06
        Ps = Ps[keep]
        offq = Q - piv; nearax = np.linalg.norm(offq - np.outer(offq @ ax, ax), axis=1) < .06
        tree = cKDTree(Q[~nearax]); NQk = NQ[~nearax]
        shut = depth(tree, NQk, Ps) * 1000 > CLIP_MM * .5
        worst, at, many = 0.0, 0.0, 0
        for s in range(1, STEPS + 1):
            t = s / STEPS
            if h["degrees"] > 0:
                Pk = (Ps - piv) @ rot(ax, h["degrees"] * t).T + piv; a = h["degrees"] * t
            elif pname in paths:
                W = paths[pname]; seg = t * (len(W) - 1); i0 = min(int(seg), len(W) - 2); f = seg - i0
                Pk = Ps + W[i0] * (1 - f) + W[i0 + 1] * f; a = t * 100
            else:
                break
            dd = depth(tree, NQk, Pk)[~shut] * 1000
            n = int((dd > CLIP_MM).sum())
            if n >= CLIP_POINTS and (n > many or dd.max() > worst):
                worst, at, many = max(worst, float(dd.max())), a, max(many, n)
        out.append({"slug": slug, "panel": pname, "driver": h["driver"], "meshes": len(mnames),
                    "carried_cm2": round(carried_cm2, 1), "carried_at": None if carried_at is None else [round(float(v), 2) for v in carried_at],
                    "clip_mm": round(worst, 1), "clip_at": round(at, 1), "clip_points": many, "hinge_cm": round(hinge_cm, 1),
                    "fail": carried_cm2 >= CARRY_CM2 or worst > CLIP_MM or hinge_cm > HINGE_CM})
    return out


def main():
    args = sys.argv[1:]
    csv = None
    if args[:1] == ["--csv"]:
        csv = args[1]; args = args[2:]
    folder = args[0]
    slugs = args[1:] or sorted(os.path.basename(p) for p in glob.glob(os.path.join(folder, "*")) if os.path.isdir(p))
    rows, failed = [], 0
    for s in slugs:
        try:
            r = check(folder, s)
        except Exception as e:  # noqa: BLE001
            print("%-34s ERROR %s" % (s, e)); failed += 1; continue
        if not r:
            continue
        for x in r:
            rows.append(x)
            flag = "FAIL" if x["fail"] else "ok  "
            print("%s %-34s %-16s carried %6.1f cm2 %-20s clip %5.1f mm at %5.1f (%d pts)  hinge %4.1f cm" % (
                flag, s, x["panel"], x["carried_cm2"], x["carried_at"] or "", x["clip_mm"], x["clip_at"], x["clip_points"], x["hinge_cm"]), flush=True)
            failed += x["fail"]
    if csv:
        with open(csv, "w") as f:
            f.write("slug,panel,driver,carried_cm2,carried_x,carried_y,carried_z,clip_mm,clip_at,clip_points,hinge_cm,fail\n")
            for x in rows:
                c = x["carried_at"] or ["", "", ""]
                f.write("%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%d\n" % (x["slug"], x["panel"], x["driver"], x["carried_cm2"], *c, x["clip_mm"], x["clip_at"], x["clip_points"], x["hinge_cm"], x["fail"]))
    print("%d panels, %d fail" % (len(rows), failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
