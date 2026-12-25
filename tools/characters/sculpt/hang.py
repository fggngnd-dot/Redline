"""Lets a draped skirt hang free: run once after kit.py has made it, in plain Python.

    python hang.py kit-women/skirt.npz skirt
"""
import sys

import numpy as np

from field import normals
from groom import smooth


def pressed(J, wide=170.0, top=1000):
    """A hanging cloth with only its broad folds left: whatever is much narrower than `wide` mm goes, so a hem that caught on itself in the drape hangs free again. Its turned-up strip (40 mm)
    goes too: pack.py's add() lines the whole inside instead."""
    from scipy.sparse import coo_matrix, diags, identity
    from scipy.sparse.csgraph import dijkstra
    from scipy.sparse.linalg import bicgstab
    V, T = J["v"], J["t"]; _, i, inv = np.unique(np.round(V, 3), axis=0, return_index=True, return_inverse=True); inv = inv.reshape(-1); P = V[i].astype(float); F = inv[T]; ok = (F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2]); T, F = T[ok], F[ok]
    def edges(F): return np.unique(np.sort(np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]), 1), axis=0, return_counts=True)
    e, n = edges(F); rim = np.unique(e[n == 1]); rim = rim[P[rim][:, 1] < 800]; far = dijkstra(coo_matrix((np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1), e.T), (len(P),) * 2).tocsr(), directed=False, indices=rim, min_only=True)
    keep = ~(far[F] < 40).any(1); T, F = T[keep], F[keep]; e, n = edges(F); border = e[n == 1]; onrim = np.zeros(len(P), bool); onrim[border] = True; inner = e[~onrim[e].all(1)]
    r = np.r_[inner[:, 0], inner[:, 1], border[:, 0], border[:, 1]]; c = np.r_[inner[:, 1], inner[:, 0], border[:, 1], border[:, 0]]; good = ~onrim[r] | np.r_[np.zeros(2 * len(inner), bool), np.ones(2 * len(border), bool)]      # an edge is smoothed along itself, or it would creep up
    A = coo_matrix((np.ones(good.sum()), (r[good], c[good])), (len(P),) * 2).tocsr(); used = np.asarray(A.sum(1)).ravel(); L = diags((used > 0).astype(float)) - diags(1 / np.maximum(used, 1)) @ A
    h = np.median(np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1)); eig = np.where(onrim, 0.5, 0.25) * (2 * np.pi * h / wide) ** 2; free = 1 - smooth(P[:, 1], top - 80, top)
    M = (identity(len(P)) + diags(free / eig ** 2) @ L @ L).tocsr(); Q = np.column_stack([bicgstab(M, P[:, k], x0=P[:, k], rtol=1e-7, maxiter=6000, M=diags(1 / M.diagonal()))[0] for k in range(3)]); v, n = Q[inv], normals(Q, F)[inv]; use, t = np.unique(T, return_inverse=True)      # (points left without a triangle go: they have no normal)
    return {k: (t.reshape(-1, 3) if k == "t" else v[use] if k == "v" else n[use] if k == "n" else a[use] if isinstance(a, np.ndarray) and len(a) == len(V) else a) for k, a in J.items()}


if __name__ == "__main__":
    k = dict(np.load(sys.argv[1], allow_pickle=True)); g = sys.argv[2]
    if "hung" in k: sys.exit("already hung")
    k[g] = np.array(pressed(k[g].item()), dtype=object); k["hung"] = np.array(True); np.savez_compressed(sys.argv[1], **k)
