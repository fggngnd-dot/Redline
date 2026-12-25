"""Tools for painting textures texel by texel: noise, cells, which triangle
owns which texel, and heights turned into normal maps in the frame the game's
shader builds (perturbNormal in engine/src/d3d12/D3D12Shaders.inl)."""
import math
import os

import numba as nb
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt


# ---- noise ---------------------------------------------------------------------
@nb.njit(cache=True, inline="always")
def _h(x, y, z, s):
    n = (x * 374761393 + y * 668265263 + z * 2147483647 + s * 1274126177) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = ((n ^ (n >> 16)) * 2246822519) & 0xFFFFFFFF
    return ((n ^ (n >> 13)) & 0xFFFFFF) / 16777215.0


@nb.njit(cache=True, parallel=True)
def noise(P, scale, octaves, seed):
    """Smooth value noise in 3D, 0..1."""
    out = np.zeros(len(P), np.float32)
    for i in nb.prange(len(P)):
        a, t, f, v = 1.0, 0.0, scale, 0.0
        for o in range(octaves):
            x, y, z = P[i, 0] * f + 31.7 * o, P[i, 1] * f + 11.3 * o, P[i, 2] * f + 5.1 * o
            ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
            fx, fy, fz = x - ix, y - iy, z - iz
            fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10); fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10); fz = fz * fz * fz * (fz * (fz * 6 - 15) + 10)
            s = 0.0
            for dx in range(2):
                for dy in range(2):
                    for dz in range(2):
                        w = (fx if dx else 1 - fx) * (fy if dy else 1 - fy) * (fz if dz else 1 - fz)
                        s += w * _h(ix + dx, iy + dy, iz + dz, seed + o)
            v += a * s; t += a; a *= 0.55; f *= 2.03
        out[i] = min(1.0, max(0.0, 0.5 + (v / t - 0.5) * 1.6))
    return out


@nb.njit(cache=True, parallel=True)
def cells(P, scale, seed):
    """Distance to the nearest cell middle, and to the nearest cell wall."""
    n = len(P); a = np.zeros(n, np.float32); e = np.zeros(n, np.float32)
    for i in nb.prange(n):
        x, y, z = P[i, 0] * scale, P[i, 1] * scale, P[i, 2] * scale
        ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
        d1, d2 = 9.0, 9.0
        for dx in range(-1, 2):
            for dy in range(-1, 2):
                for dz in range(-1, 2):
                    cx, cy, cz = ix + dx, iy + dy, iz + dz
                    q = (cx + _h(cx, cy, cz, seed) - x) ** 2 + (cy + _h(cx, cy, cz, seed + 1) - y) ** 2 + (cz + _h(cx, cy, cz, seed + 2) - z) ** 2
                    if q < d1: d1, d2 = q, d1
                    elif q < d2: d2 = q
        a[i] = math.sqrt(d1); e[i] = 0.5 * (math.sqrt(d2) - math.sqrt(d1))
    return a, e


# ---- which triangle paints which texel -------------------------------------------
@nb.njit(cache=True)
def raster(uv, n):
    tri = np.full((n, n), -1, np.int32); bar = np.zeros((n, n, 3), np.float32)
    for t in range(len(uv)):
        a, b, c = uv[t, 0] * n - 0.5, uv[t, 1] * n - 0.5, uv[t, 2] * n - 0.5
        d = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(d) < 1e-9: continue
        x0, x1 = max(0, int(min(a[0], b[0], c[0]))), min(n - 1, int(max(a[0], b[0], c[0])) + 1)
        y0, y1 = max(0, int(min(a[1], b[1], c[1]))), min(n - 1, int(max(a[1], b[1], c[1])) + 1)
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                w1 = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / d
                w2 = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / d
                w0 = 1 - w1 - w2
                if w0 > -1e-4 and w1 > -1e-4 and w2 > -1e-4:
                    tri[y, x] = t; bar[y, x, 0] = w0; bar[y, x, 1] = w1; bar[y, x, 2] = w2
    return tri, bar


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def mix(a, b, t):
    return a + (np.asarray(b, np.float32) - a) * t[:, None].astype(np.float32)


def occlusion(V, T, N, rays=72, reach=260.0):
    """How much sky each vertex sees, from the mesh itself."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    tree = BVHTree.FromPolygons([tuple(v) for v in V], [tuple(t) for t in T.tolist()])
    k = np.arange(rays) + 0.5; z = np.sqrt(1 - k / rays); r = np.sqrt(k / rays); a = k * 2.399963
    out = np.zeros(len(V))
    for i in range(len(V)):
        n = N[i]; t = unit(np.cross(n, [0, 1.0, 0] if abs(n[1]) < 0.9 else [1.0, 0, 0])); b = np.cross(n, t)
        D = (r * np.cos(a))[:, None] * t + (r * np.sin(a))[:, None] * b + z[:, None] * n
        o = Vector(V[i] + n * 0.35); s = 0.0
        for d in D:
            h = tree.ray_cast(o, Vector(d), reach)[3]
            s += 1.0 if h is None else min(1.0, h / reach) ** 0.7
        out[i] = s / rays
    return out


class Chart:
    """One texture and the triangles painted on it."""
    def __init__(self, V, T, UV, N, size):
        self.size = size; tri, bar = raster(UV.astype(np.float64), size)
        self.ok = tri >= 0; t = self.t = tri[self.ok]; self.b = bar[self.ok][..., None].astype(np.float64)
        self.V, self.T, self.UV = V, T, UV.astype(np.float64)
        self.P = self.of(V); self.N = unit(self.of(N))
        self.near = distance_transform_edt(~self.ok, return_distances=False, return_indices=True)
        e1, e2 = V[T[t, 1]] - V[T[t, 0]], V[T[t, 2]] - V[T[t, 0]]; d1, d2 = self.UV[t, 1] - self.UV[t, 0], self.UV[t, 2] - self.UV[t, 0]
        fn = unit(np.cross(e1, e2)); det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]; det = np.where(np.abs(det) < 1e-12, 1e-12, det)[:, None]
        Pu = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) / det; Pv = (e2 * d1[:, :1] - e1 * d2[:, :1]) / det
        area = (np.cross(Pu, Pv) * fn).sum(1, keepdims=True); area = np.where(np.abs(area) < 1e-9, 1e-9, area)
        self.Gu, self.Gv = np.cross(Pv, fn) / area, np.cross(fn, Pu) / area          # surface gradients of u and v

    def of(self, A):
        """A per-vertex quantity at every texel."""
        return (A[self.T[self.t]] * (self.b if A.ndim > 1 else self.b[..., 0])).sum(1)

    def tangent(self, height, normal=None):
        """height (mm) over the surface normal -> tangent-space normals."""
        full = np.zeros((self.size, self.size)); full[self.ok] = height; full = full[self.near[0], self.near[1]]
        gv, gu = np.gradient(full); gu, gv = gu[self.ok][:, None] * self.size, gv[self.ok][:, None] * self.size
        N = self.N; want = unit((N if normal is None else normal) - self.Gu * gu - self.Gv * gv)
        Tu, Tv = self.Gu - N * (self.Gu * N).sum(1, keepdims=True), self.Gv - N * (self.Gv * N).sum(1, keepdims=True)
        k = np.maximum(np.maximum(np.linalg.norm(Tu, axis=1), np.linalg.norm(Tv, axis=1)), 1e-12)[:, None]; Tu /= k; Tv /= k
        z = np.clip((want * N).sum(1), 0.15, 1); flat = want - N * (want * N).sum(1, keepdims=True)
        uu, vv, uv = (Tu * Tu).sum(1), (Tv * Tv).sum(1), (Tu * Tv).sum(1); D = np.maximum(uu * vv - uv ** 2, 0.05)
        fu, fv = (flat * Tu).sum(1), (flat * Tv).sum(1)
        return unit(np.column_stack([(fu * vv - fv * uv) / D, (fv * uu - fu * uv) / D, z]))

    def image(self, A):
        out = np.zeros((self.size, self.size, 3), np.float32); out[self.ok] = A; return out

    def save(self, path, img, quality, grain=0.0):
        """grain: the game's block compression keeps 32 levels of red and blue; without
        a little noise a smooth dark cloth comes out in flat patches with hard edges."""
        if grain:
            rng = np.random.default_rng(self.size); img = img + (rng.normal(size=img.shape[:2])[..., None] * 0.8 + rng.normal(size=img.shape) * 0.45) * grain
        img = img[self.near[0], self.near[1]]                                         # past the seams, so no gaps show
        Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)[::-1]).save(path, quality=quality, subsampling=0)

    def write(self, folder, name, colour, normal, ao, rough, metal=0.0):
        """colour: an image already (linear) or one row per texel."""
        c = colour if colour.ndim == 3 else self.image(colour)
        self.save(os.path.join(folder, name + "_albedo.jpg"), np.where(c <= 0.0031308, c * 12.92, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - 0.055), 95, 0.016)
        self.save(os.path.join(folder, name + "_normal.jpg"), self.image(normal * 0.5 + 0.5), 95)
        self.save(os.path.join(folder, name + "_arm.jpg"), self.image(np.column_stack([ao, rough, np.broadcast_to(metal, len(ao))])), 93, 0.012)
