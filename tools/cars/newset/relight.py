"""Rebuild a machine's light pack (<slug>.carpack) from its own rigged near pack, so the model drawn parked or
driving is the same model the move demo poses (the near one), not the hand-over's separate LOD meshes.

    python -I relight.py PACK_DIR [PACK_DIR...]     (ufo-venv: needs bpy + scipy)

Per level: 1 = body + glass + lp1:<piece>, 2 = mid + lp2:, 3 = far + lp3:. A piece whose .parts driver moves it
(aim, work, strap, spin, steer, tread, dangle...) gets its own lpN: entry, posed by the game like the near piece;
everything else (body, doors, hood, wiper, fixed pieces) is joined into the level's body.
level 1 is the near model itself, unchanged (the same model up close, parked or in the demo); levels 2
and 3 are decimated with Blender's collapse decimate; each new corner takes colour, material, uv and normal from the nearest original corner of
a like-facing surface, so paint, wear and lamp kinds carry over. Lamp triangles are kept whole in levels 1 and 2
(their light comes from the lamp itself). Glass: kept in level 1, dropped in the mid body, dark tint in the far.
"""
import os
import sys

import numpy as np
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wear import read_pack, write_pack  # noqa: E402
from rig import points, decode_oct, mesh  # noqa: E402

GLASS, LAMP = 13, 14
STILL = {"fixed", "door0", "door1", "hood", "wiper"}
BASE = {1: 1.0, 2: 0.1, 3: 0.015}
RATIO = dict(BASE)
BUDGET = {1: 1e12, 2: 120000, 3: 12000}  # most triangles a level may have (the ratio shrinks to fit)
FAR_SMALL = 0.5  # (past ~40 m a moving piece under 50 cm stays still in the far body: keeps packs under
                 # OneOffCars' 512 meshes; the Ox's track shoes and rollers made 608)
FAR_GONE = 0.35  # (and a moving piece under 35 cm is left out there)
FAR_SCALE = [1.0]
FAR_MAX = 11800  # (DrivingChecks: a far body under 12k triangles)
FLOOR = {1: 400, 2: 120, 3: 24}      # pieces this small or smaller are kept whole
GLASS_TINT = (0.02, 0.022, 0.025)


def flat(m):
    P = points(m)
    return dict(P=P, N=decode_oct(m["oct"]), C=m["C"], M=m["M"], U=m["U"], T=m["T"].astype(np.int64))


def sub(f, keep):
    T = f["T"][keep]
    used, inv = np.unique(T.ravel(), return_inverse=True)
    return dict(P=f["P"][used], N=f["N"][used], C=f["C"][used], M=f["M"][used], U=f["U"][used], T=inv.reshape(-1, 3))


def cat(parts):
    parts = [p for p in parts if p is not None and len(p["T"])]
    if not parts:
        return None
    o, n = {k: [] for k in "PNCMUT"}, 0
    for p in parts:
        for k in "PNCMU":
            o[k].append(p[k])
        o["T"].append(p["T"] + n)
        n += len(p["P"])
    return {k: np.concatenate(v) for k, v in o.items()}


def bl_decimate(V, F, target):
    """Blender's collapse decimate (pyfqmr stalls on these thin, many-part meshes)."""
    import bpy
    me = bpy.data.meshes.new("d")
    me.vertices.add(len(V))
    me.vertices.foreach_set("co", V.astype(np.float32).ravel())
    me.loops.add(len(F) * 3)
    me.loops.foreach_set("vertex_index", F.astype(np.int32).ravel())
    me.polygons.add(len(F))
    me.polygons.foreach_set("loop_start", np.arange(0, len(F) * 3, 3, dtype=np.int32))
    me.polygons.foreach_set("loop_total", np.full(len(F), 3, np.int32))
    me.update()
    me.validate()
    ob = bpy.data.objects.new("d", me)
    bpy.context.scene.collection.objects.link(ob)
    md = ob.modifiers.new("x", "DECIMATE")
    md.ratio = min(1.0, target / max(len(me.polygons), 1))
    md.use_collapse_triangulate = True
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
    m2 = ev.to_mesh()
    m2.calc_loop_triangles()
    V2 = np.empty(len(m2.vertices) * 3, np.float32)
    m2.vertices.foreach_get("co", V2)
    T = np.empty(len(m2.loop_triangles) * 3, np.int32)
    m2.loop_triangles.foreach_get("vertices", T)
    ev.to_mesh_clear()
    bpy.data.objects.remove(ob)
    bpy.data.meshes.remove(me)
    return V2.reshape(-1, 3).astype(np.float64), T.reshape(-1, 3)


def decimate(f, ratio, floor):
    """f decimated to ratio of its triangles (whole if at most floor); ratio 1 keeps it exactly."""
    nt = len(f["T"])
    if nt <= floor or ratio >= 1.0:
        return f
    key = np.round(f["P"] / 0.0004).astype(np.int64)
    _, first, weld = np.unique(key, axis=0, return_index=True, return_inverse=True)
    weld = weld.ravel()
    V = f["P"][first]
    F = weld[f["T"]]
    F = F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]
    V2, F2 = bl_decimate(V, F, max(int(nt * ratio), floor))
    if len(F2) == 0:
        return f
    # Corner looks from the nearest original corner whose normal faces the same way as the new face.
    A, B, Cc = V2[F2[:, 0]], V2[F2[:, 1]], V2[F2[:, 2]]
    fn = np.cross(B - A, Cc - A)
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    corners = V2[F2.ravel()]
    cn = np.repeat(fn, 3, axis=0)
    k = min(12, len(f["P"]))
    d, idx = cKDTree(f["P"]).query(corners, k=k)
    idx, d = idx.reshape(len(corners), k), d.reshape(len(corners), k)
    dots = np.einsum("ijk,ik->ij", f["N"][idx], cn)
    score = d - 0.01 * np.clip(dots, -1, 1)
    score[dots < 0.3] += 1.0
    pick = idx[np.arange(len(corners)), np.argmin(score, axis=1)]
    N = f["N"][pick]
    N = np.where((np.einsum("ij,ij->i", N, cn) < 0)[:, None], cn, N)
    return dict(P=corners, N=N, C=f["C"][pick], M=f["M"][pick], U=f["U"][pick],
                T=np.arange(len(corners)).reshape(-1, 3))


def level_mesh(f, level, glass):
    """One piece at one level: lamps kept whole (levels 1-2), glass per the level's rule, the rest decimated."""
    tm = f["M"][f["T"]]
    is_glass = np.all(tm == GLASS, axis=1)
    is_lamp = np.any(tm == LAMP, axis=1)
    out, gl = [], None
    solid = ~is_glass & ~(is_lamp if level < 3 else np.zeros_like(is_lamp))
    if solid.any():
        out.append(decimate(sub(f, solid), RATIO[level], FLOOR[level]))
    if level < 3 and (is_lamp & ~is_glass).any():
        out.append(sub(f, is_lamp & ~is_glass))
    if is_glass.any():
        g = sub(f, is_glass)
        if level == 1:
            gl = g if glass else None
        elif level == 3:
            g = decimate(g, RATIO[3] * 4, FLOOR[3])
            g["C"] = np.tile(GLASS_TINT, (len(g["P"]), 1))
            out.append(g)
    return cat(out), gl


def packed(f):
    return mesh(f["P"], f["N"], f["C"], f["M"], f["U"], f["T"])


def moving_pieces(parts_path):
    moving = set()
    for line in open(parts_path):
        w = line.split()
        if len(w) > 3 and w[0] == "piece" and w[3].split(":")[0] not in STILL:
            moving.add(w[1])
    return moving


def relight(folder):
    slug = os.path.basename(os.path.normpath(folder))
    near = read_pack(os.path.join(folder, slug + ".near.carpack"))
    old = dict(read_pack(os.path.join(folder, slug + ".carpack")))
    moving = moving_pieces(os.path.join(folder, slug + ".parts"))
    pieces = {}
    for name, m in near:
        if name in ("wheel_front", "wheel_rear", "brake_front", "brake_rear"):
            continue
        base = name[6:] if name.startswith("glass_") else name
        pieces.setdefault(base, []).append(flat(m))
    pieces = {k: cat(v) for k, v in pieces.items()}
    total = sum(len(f["T"]) for f in pieces.values())
    for level in (1, 2, 3):
        RATIO[level] = min(BASE[level], BUDGET[level] / total) * (FAR_SCALE[0] if level == 3 else 1.0)
    light, counts = [], {}
    for level in (1, 2, 3):
        bodies, glass, lps = [], [], []
        for name, f in sorted(pieces.items()):
            body, gl = level_mesh(f, level, True)
            small = level == 3 and np.ptp(f["P"], 0).max() < FAR_SMALL
            if name in moving and name != "body" and not small:
                both = cat([body, gl])
                if both is not None:
                    lps.append(("lp%d:%s" % (level, name), packed(both)))
            else:
                if small and name in moving and np.ptp(f["P"], 0).max() < FAR_GONE:
                    continue  # (a hose link or a lever: past 40 m it is under a pixel)
                bodies.append(body)
                glass.append(gl)
        b = cat(bodies)
        aim = 0.95
        while level == 3 and len(b["T"]) > FAR_MAX and aim > 0.3:
            # (the far body must stay under the game's 12k triangles: again, as a whole, until it fits)
            b = decimate(b, FAR_MAX * aim / len(b["T"]), 0)
            aim -= 0.15
        counts[level] = len(b["T"]) + sum(len(m["T"]) for _, m in lps)
        counts["body%d" % level] = len(b["T"])
        if level == 1:
            light.append(("body", packed(b)))
            g = cat(glass)
            if g is not None:
                light.append(("glass", packed(g)))
        else:
            light.append(("mid" if level == 2 else "far", packed(b)))
        light += lps
    if counts["body3"] > FAR_MAX and FAR_SCALE[0] > 0.2:
        FAR_SCALE[0] *= 0.9 * FAR_MAX / counts["body3"]  # (over the 12k: all of level 3 again, thinner)
        return relight(folder)
    nd = dict(near)
    for name, src, level in (("wheel_front", "wheel_front", 1), ("wheel_rear", "wheel_rear", 1),
                             ("wheel_front_far", "wheel_front", 2), ("wheel_rear_far", "wheel_rear", 2),
                             ("brake_front", "brake_front", 1), ("brake_rear", "brake_rear", 1)):
        if src in nd:
            w, _ = level_mesh(flat(nd[src]), level, False)
            light.append((name, packed(w)))
        elif name in old:
            light.append((name, old[name]))
    write_pack(os.path.join(folder, slug + ".carpack"), light)
    print("%s: light pack rebuilt from the near pack, triangles level 1 %d, 2 %d, 3 %d (far body %d; old: body %d, mid %d, far %d)"
          % (slug, counts[1], counts[2], counts[3], counts["body3"], len(old["body"]["T"]), len(old["mid"]["T"]), len(old["far"]["T"])))


if __name__ == "__main__":
    args = sys.argv[1:]
    if args and args[0].startswith("--near-budget="):
        # (a road car seen in traffic: its level 1 thinned to this many triangles, not the near model itself)
        BUDGET[1] = float(args[0].split("=")[1])
        BASE[1] = 0.5
        BUDGET[2] = 45000  # (and its level 2 a road car's, as the handed-over lighter versions are)
        args = args[1:]
    for d in args:
        FAR_SCALE[0] = 1.0
        relight(d)
