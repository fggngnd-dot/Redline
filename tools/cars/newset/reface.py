"""Runs the facing fix (facing.py) over a finished car's near pack, for cars converted before convert.py had it.

Shells built inside out are turned round, and sheets seen from both sides are doubled where they're seen from
behind, exactly as convert.py's faced() does on the way in; the sight lines include the front seats' eyes (the
.parts file's seats), so a roof, pillar or windscreen frame that vanished from inside gets its inner side. Only
the near pack changes (the light pack is drawn from outside, past ~15 m). inside.py is the check.

    python reface.py SRC_FOLDER OUT_FOLDER SLUG [SLUG ...]

reads SRC_FOLDER/<slug>/ and writes OUT_FOLDER/<slug>/ (the near pack refaced, the light pack and the .parts
copied). Needs bpy (the ufo venv), like facing.py.
"""
import os
import shutil
import sys

import numpy as np

KEEP = ("wheel", "brake", "caliper", "tyre", "rim", "steering", "pedal", "needle", "gear", "wiper", "arm_", "axle")
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def two_sided(P, N, T):
    """Whether a sheet is already doubled: most triangles have one facing the other way within 2 mm."""
    from scipy.spatial import cKDTree
    if len(T) < 8:
        return False
    q = P[T]
    c = q.mean(1)
    n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    d, j = cKDTree(c).query(c, k=4, distance_upper_bound=0.002)
    paired = np.zeros(len(T), bool)
    for col in range(1, 4):
        ok = np.isfinite(d[:, col])
        paired[ok] |= np.einsum("ij,ij->i", n[ok], n[j[ok, col]]) < -0.9
    return paired.mean() > 0.5


def reface(src, out, slug):
    import check
    import convert
    import facing
    import inside
    near = check.read(os.path.join(src, slug, slug + ".near.carpack"))
    seats = [hip for _, hip in inside.seats_of(os.path.join(src, slug), slug)]
    pieces = {}
    for name, m in near.items():
        if name.startswith(KEEP) or "glass" in name:
            continue  # (glass has its own facing, convert.py's panes_out; a wheel is drawn mirrored on the far side;
            # the moving controls are small, never the see-through roof, and the check wants their normals as they are)
        pieces[name] = (np.zeros(3), [(m["P"].astype(float), m["N"].astype(float), m["T"].astype(np.int64),
                                       {"name": name, "m": 0, "from": np.arange(len(m["P"]))})])
    # Swinging panels convert.py already doubled all over (after faced()) are left as they are: another layer 1 mm
    # in would brush the frame as they swing (check.py). Packs from the trucks' scripts (service.py, heavy.py) left
    # some single: those go through like the body, so a driver's door seen from behind round its frame is doubled.
    whole = tuple(n for n in pieces if n.startswith(convert.TWO_SIDED) and two_sided(*pieces[n][1][0][:3]))
    did = facing.face_out(pieces, seats=seats, whole=whole)
    meshes = []
    for name, m in near.items():
        if name not in pieces:
            meshes.append((name, (m["P"], m["N"], m["C"], m["M"], m["U"], m["T"].astype(np.uint32))))
            continue
        P, N, T, mt = pieces[name][1][0]
        src_of = mt["from"]
        meshes.append((name, (P, N, m["C"][src_of], m["M"][src_of], m["U"][src_of], T.astype(np.uint32))))
    os.makedirs(os.path.join(out, slug), exist_ok=True)
    convert.write_pack(os.path.join(out, slug, slug + ".near.carpack"), meshes)
    for f in os.listdir(os.path.join(src, slug)):
        if not f.endswith(".near.carpack"):
            shutil.copy2(os.path.join(src, slug, f), os.path.join(out, slug, f))
    return did


def main(argv):
    src, out = argv[0], argv[1]
    for slug in argv[2:]:
        did = reface(src, out, slug)
        print("%-28s %s" % (slug, ", ".join("%s %d" % kv for kv in sorted(did.items())) or "nothing to do"), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
