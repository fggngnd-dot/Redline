"""Tiling skin micro-detail (pores + microrelief) for close-ups.

The 2048 face/body bakes can't carry pores: each would be 3-4 texels, and at
any game distance the mip chain averages them out. This builds one small
tileable patch of skin surface at about 0.025 mm per texel that the shader
repeats over the body UVs and blends in by distance.

What real skin's surface looks like under a loupe (dermatoglyphics / skin
microrelief): a network of fine furrows cutting the surface into small
polygonal plateaus, primary furrows ~0.3-0.8 mm apart and a shallower
secondary network inside them, the deeper lines following one direction
(Langer's lines), with pores and hair follicles sitting where furrows meet.
All of it is procedural here: no photos, no scans, no AI.

Outputs (in --out):
  skin_micro_normal.png  tangent-space normal, RG = x/y (pack as BC5), B = z
  skin_micro_cavity.png  0 = deepest furrow/pore, 1 = plateau (spec breakup)

Usage: python3 build_skin_micro.py --out assets/characters/skin [--size 1024] [--mm 25]
"""
import argparse
import os

import numpy as np
from PIL import Image
from scipy.spatial import cKDTree


def periodic_noise(size, period_px, rng):
    """Smooth tileable noise in [-1, 1] at about the given feature size."""
    m = max(2, int(round(size / period_px)))
    f = np.fft.fftfreq(size) * size
    fx, fy = np.meshgrid(f, f)
    r = np.hypot(fx, fy)
    spec = np.exp(-(r / m) ** 2) * (rng.standard_normal((size, size)) + 1j * rng.standard_normal((size, size)))
    spec[0, 0] = 0
    n = np.real(np.fft.ifft2(spec)).astype(np.float32)
    return n / (np.abs(n).max() + 1e-6)


def network(size, spacing_px, stretch, rng, k=3, warp=None):
    """Periodic Voronoi distances: returns d1, d2, d3 and nearest-cell id per pixel.
    warp = (dx, dy) per-pixel offsets that bend the cell walls like real skin's."""
    n = int((size / spacing_px) ** 2 * stretch)
    pts = rng.random((n, 2)) * size
    # Relax a little (two Lloyd-ish passes on a coarse grid) so cells are even, like real skin.
    yy, xx = np.mgrid[0:size:4, 0:size:4].astype(np.float32)
    grid = np.stack([xx.ravel(), yy.ravel()], 1)
    for _ in range(2):
        t = cKDTree(pts * [1.0, stretch], boxsize=[size, size * stretch])
        _, idx = t.query(grid * [1.0, stretch], k=1)
        sums = np.zeros_like(pts); cnt = np.zeros(n)
        np.add.at(sums, idx, grid); np.add.at(cnt, idx, 1)
        ok = cnt > 0
        pts[ok] = sums[ok] / cnt[ok, None]
    pts %= size
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    if warp is not None:
        xx = (xx + warp[0]) % size; yy = (yy + warp[1]) % size
    q = np.stack([xx.ravel(), yy.ravel()], 1) * [1.0, stretch]
    t = cKDTree(pts * [1.0, stretch], boxsize=[size, size * stretch])
    d, idx = t.query(q, k=k)
    d = d.reshape(size, size, k).astype(np.float32)
    return d, idx[:, 0].reshape(size, size)


def blur_periodic(a, r):
    """Cheap periodic box blur (3 passes ~ gaussian)."""
    for _ in range(3):
        for ax in (0, 1):
            acc = np.zeros_like(a)
            for s in range(-r, r + 1):
                acc += np.roll(a, s, ax)
            a = acc / (2 * r + 1)
    return a


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", type=int, default=1024)
    ap.add_argument("--mm", type=float, default=25.0, help="tile width in millimetres")
    ap.add_argument("--seed", type=int, default=7)
    a = ap.parse_args()
    S = a.size
    px_mm = S / a.mm
    rng = np.random.default_rng(a.seed)

    # Primary furrows: cells ~0.55 mm, stretched along x (Langer direction) so the deeper
    # lines run mostly one way.
    warp = (periodic_noise(S, 1.5 * px_mm, rng) * 0.18 * px_mm,
            periodic_noise(S, 1.5 * px_mm, rng) * 0.18 * px_mm)
    d, cell = network(S, 0.6 * px_mm, 1.35, rng, warp=warp)
    edge = d[..., 1] - d[..., 0]
    # V-shaped furrow profile, soft at the lip (not a crisp crack).
    w1 = 0.05 * px_mm
    furrow1 = np.exp(-edge / w1) * (1 - 0.35 * np.exp(-(edge / (0.3 * w1)) ** 2))
    # Big skin "fields": a coarser, deeper set of lines every ~1.5 mm along the Langer
    # direction, which the eye reads first.
    dB, cellB = network(S, 1.6 * px_mm, 2.2, rng, k=2,
                        warp=(warp[0] * 1.5, warp[1] * 1.5))
    furrowB = np.exp(-(dB[..., 1] - dB[..., 0]) / (0.07 * px_mm))
    # Depth varies cell to cell (some furrows faint, some deep).
    depth1 = 0.55 + 0.45 * rng.random(cell.max() + 1)[cell]
    # Junctions: where a third cell is nearly as close.
    junc = np.exp(-((d[..., 2] - d[..., 0]) / (0.09 * px_mm)) ** 2)

    # Secondary network inside the plateaus: finer, shallower, isotropic.
    d2, cell2 = network(S, 0.25 * px_mm, 1.0, rng, k=2, warp=warp)
    furrow2 = np.exp(-(d2[..., 1] - d2[..., 0]) / (0.03 * px_mm))

    # Pores: at about a third of the primary junctions, round pits 0.05-0.1 mm radius.
    # Pores: round pits, ~1 per 0.6 mm^2, 0.04-0.09 mm radius, most pulled onto a
    # furrow junction (where follicles open), each with a soft funnel rim.
    npore = int((a.mm ** 2) / 0.6)
    pp = rng.random((npore, 2)) * S
    t1 = cKDTree(np.stack([np.argwhere(junc > 0.8)[:, 1], np.argwhere(junc > 0.8)[:, 0]], 1).astype(float),
                 boxsize=[S, S])
    _, jn = t1.query(pp)
    jpts = t1.data[jn]
    pp = np.where(rng.random((npore, 1)) < 0.7, jpts, pp) % S
    rad = (0.04 + 0.05 * rng.random(npore) ** 2) * px_mm
    tp = cKDTree(pp, boxsize=[S, S])
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dp, ip = tp.query(np.stack([xx.ravel(), yy.ravel()], 1), k=1)
    rr = (dp / rad[ip]).reshape(S, S).astype(np.float32)
    pore = np.exp(-rr ** 2 * 1.5)

    # Plateaus are slightly domed (surface between furrows bulges up a little).
    dome = np.clip(d[..., 1] - d[..., 0], 0, 0.3 * px_mm) / (0.3 * px_mm)
    dome = blur_periodic(dome, 3)

    # Tiny surface grain so plateaus aren't perfectly smooth.
    grain = blur_periodic(rng.standard_normal((S, S)).astype(np.float32), 1)
    grain /= grain.std() + 1e-6

    # Height in millimetres (approx; real furrows 20-70 um, pores ~50-100 um deep).
    h = (0.006 * dome
         - 0.030 * furrow1 * depth1
         - 0.030 * furrowB
         - 0.006 * furrow2
         - 0.070 * pore
         + 0.0015 * grain)

    # Normal from periodic central differences (height and texel size both in mm).
    texel = 1.0 / px_mm
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * texel)
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * texel)
    n = np.stack([-gx, -gy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    rgb = np.clip((n * 0.5 + 0.5) * 255 + rng.random(n.shape) - 0.5, 0, 255).astype(np.uint8)

    cav = h - h.min()
    cav = np.clip(cav / np.percentile(cav, 99), 0, 1) ** 0.8
    cav8 = np.clip(cav * 255 + rng.random(cav.shape) - 0.5, 0, 255).astype(np.uint8)

    os.makedirs(a.out, exist_ok=True)
    Image.fromarray(rgb, "RGB").save(os.path.join(a.out, "skin_micro_normal.png"))
    Image.fromarray(cav8, "L").save(os.path.join(a.out, "skin_micro_cavity.png"))
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    print("[skin-micro] %d px over %.1f mm (%.3f mm/texel); slope mean %.1f deg, p99 %.1f deg"
          % (S, a.mm, texel, slope.mean(), np.percentile(slope, 99)))


if __name__ == "__main__":
    main()
