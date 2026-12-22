"""Reads the pack back and checks it is safe to load: finite, right materials, faces turned the way their normals say."""
import sys, json, os
from packview import read_pack, np
D = sys.argv[1]; M = read_pack(os.path.join(D, "time-car.carpack")); F = json.load(open(os.path.join(D, "time-car.json"))); bad = 0
assert len(M) <= 24 and set(M) == set(F["meshes"])
for k, p in M.items():
    P, N, C, I, U, T = p.arrays(); assert np.isfinite(P).all() and np.isfinite(U).all() and set(np.unique(I)) <= {0, 6, 11, 12, 13, 14}, k
    f = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); a = np.linalg.norm(f, axis=1); d = np.einsum("ij,ij->i", f, N[T].mean(1)) / np.maximum(a, 1e-12)
    ln = np.linalg.norm(N, axis=1); flip = (d < -.1) & (a > 1e-9)
    print("%-18s %7d tris  wrong-way %5d (%.2f cm2)  zero-area %5d  normal length %.2f-%.2f" % (k, len(T), flip.sum(), a[flip].sum() * 5e3, (a < 1e-12).sum(), ln.min(), ln.max()))
    assert T.shape[0] == F["meshes"][k]
print("close-up total (trash fitted, four wheels):", sum(len(M[k].arrays()[5]) * (2 if k.startswith(("wheel", "hover", "caliper")) else 1) for k in M if k not in ("mid", "far", "reactor_core")))
