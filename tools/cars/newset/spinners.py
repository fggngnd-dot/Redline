"""Cuts a fan out of a handed-over car's body as a piece of its own that spins with the motor (spin:engine), where
the file modelled it into the body: the Ventaire Cyclas's two tail turbines (the blades and hub in each duct).

    python -I spinners.py PACK_DIR SLUG NAME CX CY CZ RADIUS DEPTH [NAME CX CY CZ RADIUS DEPTH ...]

Each fan: the loose pieces of the near pack's body lying wholly within RADIUS of the axis through (CX, CY) along z,
within DEPTH of CZ. They move to a near-pack piece NAME, and the .parts file gets `piece NAME - spin:engine` turning
about that axis. Run relight.py after it, so the light pack takes the same piece.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lamps import arrays  # noqa: E402
from rig import mesh, pieces_of  # noqa: E402
from wear import read_pack, write_pack  # noqa: E402


def cut(m, c, radius, depth):
    P, N, C, M, U, T = arrays(m)
    lab, _, _ = pieces_of(m)
    take = np.zeros(len(T), bool)
    for k in np.unique(lab):
        g = lab == k
        Q = P[np.unique(T[g].ravel())]
        r = np.hypot(Q[:, 0] - c[0], Q[:, 1] - c[1])
        if r.max() < radius and np.abs(Q[:, 2] - c[2]).max() < depth:
            take |= g
    def part(sel):
        used = np.unique(T[sel].ravel())
        remap = -np.ones(len(P), np.int64)
        remap[used] = np.arange(len(used))
        return mesh(P[used], N[used], C[used], M[used], U[used], remap[T[sel]])
    return part(~take), part(take), int(take.sum())


def main(argv):
    folder, slug, rest = argv[0], argv[1], argv[2:]
    path = os.path.join(folder, slug, slug + ".near.carpack")
    meshes = read_pack(path)
    d = dict(meshes)
    lines = []
    for i in range(0, len(rest), 6):
        name = rest[i]
        cx, cy, cz, radius, depth = map(float, rest[i + 1:i + 6])
        body, fan, n = cut(d["body"], (cx, cy, cz), radius, depth)
        if n == 0:
            sys.exit("%s: nothing found at %s" % (name, (cx, cy, cz)))
        d["body"] = body
        meshes = [(k, body if k == "body" else v) for k, v in meshes if k != name] + [(name, fan)]
        lines.append("piece %s - spin:engine %.4f %.4f %.4f 0 0 1 1 0 -1 0" % (name, cx, cy, cz))
        print("%s: %d faces at %.3f %.3f %.3f" % (name, n, cx, cy, cz))
    write_pack(path, meshes)
    parts = os.path.join(folder, slug, slug + ".parts")
    keep = [l for l in open(parts).read().splitlines() if not any(l.startswith("piece %s " % rest[i]) for i in range(0, len(rest), 6))]
    open(parts, "w").write("\n".join(keep + lines) + "\n")


if __name__ == "__main__":
    main(sys.argv[1:])
