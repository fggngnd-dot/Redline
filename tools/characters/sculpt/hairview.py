"""A quick drawing of the grown hair alone (his right three-quarter, front, his left three-quarter, his left), to shape it without a game build.

blender -b -P hairview.py -- head.npz out.png"""
import os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import groom
from PIL import Image, ImageDraw
H = np.load(sys.argv[-2]); hairs, g = groom.grow(H["rest"], H["head_v"], H["head_f"], scalp=int(os.environ.get("HAIRS", 80000))); P = hairs["scalp"][0][..., :3]
V, F = H["head_v"], H["head_f"]
if abs(V[:, 1].mean() - P[..., 1].mean()) > 500: V = V - [0, V[:, 1].max() - P[..., 1].max(), 0]
print(P.shape, P.min((0, 1)), P.max((0, 1)), V.min(0), V.max(0))
S = 7; W = 1000; out = Image.new("RGB", (4 * W, 900), "white")
for j, a in enumerate((-40, 0, 40, 85)):
    c, s = np.cos(np.radians(a)), np.sin(np.radians(a))
    def pr(q): return np.stack([(q[..., 0] * c - (q[..., 2] - 0) * s) * S + W / 2 + (s * 40 * S), 1000 - (q[..., 1] + 0) * S - 0], -1), q[..., 0] * s + q[..., 2] * c
    zb = np.full((900, W), -1e9)
    q, d = pr(V); T = F.reshape(len(F), -1)[:, :3]
    for w in ((1, 0, 0), (0, 1, 0), (0, 0, 1), (.5, .5, 0), (0, .5, .5), (.5, 0, .5), (.34, .33, .33)):
        pp = sum(k * q[T[:, i]] for i, k in enumerate(w)); dd = sum(k * d[T[:, i]] for i, k in enumerate(w)); x, y = pp.astype(int).T; ok = (x >= 0) & (x < W) & (y >= 0) & (y < 900); np.maximum.at(zb, (y[ok], x[ok]), dd[ok])
    img = np.full((900, W, 3), 255, np.uint8); img[zb > -1e8] = (230, 195, 170)
    from scipy.ndimage import grey_closing
    zc = grey_closing(np.where(zb > -1e8, zb, -300), 7); img[zc > -200] = (230, 195, 170)
    n = 40; seg = P[:, 1:] - P[:, :-1]; Q = np.concatenate([P[:, :-1] + seg * t for t in np.linspace(0, 1, n, endpoint=False)], 1).reshape(-1, 3); q, d = pr(Q)
    x, y = q.astype(int).T; ok = (x >= 0) & (x < W) & (y >= 0) & (y < 900); ok[ok] &= d[ok] > zc[y[ok], x[ok]] - 2
    # lit from the upper front, brightest where a hair runs across the light, so the locks show; the nearest hair wins
    T = groom.unit(np.tile(seg, (1, n, 1)).reshape(-1, 3)); lit = np.sqrt(np.clip(1 - (T @ groom.unit(np.array([0.35, 0.62, 0.70]))) ** 2, 0, 1)); tone = np.repeat(groom.scalp_hair.tone if hasattr(groom.scalp_hair, "tone") else np.ones((len(P), 1)), Q.shape[0] // len(P), 0)
    k = np.where(ok)[0]; k = k[np.argsort(d[k], kind="stable")]; img[y[k], x[k]] = np.clip(np.array([[60, 38, 27]]) * (0.35 + 1.0 * lit[k, None] ** 3 + 1.5 * lit[k, None] ** 24) * tone[k], 0, 255)
    out.paste(Image.fromarray(img), (j * W, 0))
out.resize((2000, 450), 3).save(sys.argv[-1])
