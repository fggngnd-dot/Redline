"""Fabrics and sewing: paints a piece's patch of the atlas at true size.

Every painter gets a Patch (x, y in metres from its lower left corner) and draws on it: cloth from a CC0
Poly Haven photo or a woven pattern of our own, then seams, stitches, hems, pockets, prints.
"""

import os

import numpy as np

from cloth import TAU, bump, smooth

_photos = {}
FOLDER = None


def photo(name):
    if name not in _photos:
        from PIL import Image
        d = os.path.join(FOLDER, name)
        rgb = np.asarray(Image.open(os.path.join(d, name + "_diff.jpg")).convert("RGB"), np.float32) / 255
        nor = np.asarray(Image.open(os.path.join(d, name + "_nor_gl.jpg")).convert("RGB"), np.float32) / 127.5 - 1
        grey = rgb.mean(axis=2)
        _photos[name] = (rgb / rgb.mean(axis=(0, 1)), grey / grey.mean(), nor[..., :2])
    return _photos[name]


def rough_noise(x, y, scale, seed=0):
    """Smooth value noise, 0..1."""
    rs = np.random.default_rng(seed)
    g = rs.random((64, 64))
    u, v = x / scale, y / scale
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = smooth(0, 1, u - i), smooth(0, 1, v - j)
    s = lambda a, b: g[(j + b) % 64, (i + a) % 64]
    return (s(0, 0) * (1 - fu) + s(1, 0) * fu) * (1 - fv) + (s(0, 1) * (1 - fu) + s(1, 1) * fu) * fv


class Patch:
    def __init__(self, w, h, U, V):
        x = (np.arange(w) + 0.5) / w * U
        y = (h - 1 - np.arange(h) + 0.5) / h * V
        self.x, self.y = np.meshgrid(x, y)
        self.U, self.V, self.px = U, V, U / w
        self.col = np.ones((h, w, 3), np.float32)
        self.h = np.zeros((h, w), np.float32)      # metres
        self.rough = np.full((h, w), 0.85, np.float32)
        self.dark = np.ones((h, w), np.float32)    # hollows
        self.nor = np.zeros((h, w, 2), np.float32)

    # --- cloth ---
    def cloth(self, name, colour, tile, contrast=1.0, rough=0.85, bumpy=0.6, turn=False, hue=0.0):
        rgb, grey, nor = photo(name)
        H, W = grey.shape
        x, y = (self.y, self.x) if turn else (self.x, self.y)
        i, j = (np.floor(x / tile * W).astype(int) % W), (H - 1 - np.floor(y / tile * H).astype(int) % H)
        g = 1 + (grey[j, i] - 1) * contrast
        self.col[:] = np.asarray(colour, np.float32) * g[..., None]
        if hue:
            self.col *= 1 + (rgb[j, i] - 1) * hue
        n = nor[j, i] * bumpy
        self.nor[:] = n[..., ::-1] * [1, -1] if turn else n
        self.rough[:] = rough
        return self

    def poplin(self, colour, rough=0.8, slub=0.03, seed=1):
        """Plain cotton, finer than a texel: only its slubs and a soft crumple show."""
        n = rough_noise(self.x, self.y, 0.0016, seed) * 0.5 + rough_noise(self.x * 0.12, self.y, 0.0022, seed + 1) * 0.25 + \
            rough_noise(self.x, self.y * 0.12, 0.0022, seed + 2) * 0.25
        self.col[:] = np.asarray(colour, np.float32) * (1 + (n - 0.5) * 2 * slub)[..., None]
        self.h += (0.0007 * rough_noise(self.x, self.y, 0.035, seed + 3) + 0.0004 * rough_noise(self.x, self.y, 0.013, seed + 4)).astype(np.float32)
        self.rough[:] = rough
        return self

    def felt(self, colour, rough=0.92, seed=5):
        n = rough_noise(self.x, self.y, 0.0012, seed) * 0.6 + rough_noise(self.x, self.y, 0.006, seed + 1) * 0.4
        self.col[:] = np.asarray(colour, np.float32) * (0.95 + 0.1 * n)[..., None]
        self.h += (0.00012 * n).astype(np.float32)
        self.rough[:] = rough
        return self

    def straw(self, colour, pitch=0.004):
        a, b = np.floor(self.x / pitch), np.floor(self.y / pitch)
        over = (a + b) % 2 == 0
        fx, fy = self.x / pitch % 1, self.y / pitch % 1
        hump = np.where(over, np.sin(np.pi * fy), np.sin(np.pi * fx))
        n = rough_noise(a * 1.0, b * 1.0, 1.0, 9)
        self.col[:] = np.asarray(colour, np.float32) * (0.72 + 0.28 * hump)[..., None] * (0.9 + 0.2 * n)[..., None]
        self.h += (0.0005 * hump).astype(np.float32)
        self.rough[:] = 0.6
        return self

    def leather(self, colour, rough=0.35, grain=0.35, seed=3):
        rgb, grey, nor = photo("brown_leather")
        H, W = grey.shape
        i, j = np.floor(self.x / 0.18 * W).astype(int) % W, np.floor(self.y / 0.18 * H).astype(int) % H
        self.col[:] = np.asarray(colour, np.float32) * (1 + (grey[j, i] - 1) * 0.5)[..., None]
        self.nor[:] = nor[j, i] * grain
        self.rough[:] = rough + 0.15 * (rough_noise(self.x, self.y, 0.02, seed) - 0.5)
        return self

    # --- colour ---
    def dye(self, mask, colour):
        """Paints a colour where the mask (0..1) is, keeping the weave."""
        m = np.asarray(mask, np.float32)[..., None]
        base = self.col / np.maximum(self.col.mean(axis=(0, 1)), 1e-3)
        self.col[:] = self.col * (1 - m) + base * np.asarray(colour, np.float32) * m
        return self

    def stripe(self, d, half, soft=None):
        return 1 - smooth(half - (soft or self.px * 0.6), half + (soft or self.px * 0.6), np.abs(d))

    # --- sewing (d: metres from the line) ---
    def seam(self, d, deep=0.0009, wide=0.0012):
        g = bump(d, 0, wide).astype(np.float32)
        self.h -= deep * g
        self.dark *= 1 - 0.30 * g
        return self

    def stitch(self, d, along, colour=None, pitch=0.0032, w=0.0007):
        w = max(w, self.px * 0.6)
        on = bump(d, 0, w) * (0.35 + 0.65 * (np.sin(TAU * along / max(pitch, self.px * 2.6)) > -0.3))
        self.h += (0.0002 * on - 0.0004 * bump(d, 0, w * 3)).astype(np.float32)
        if colour is not None:
            m = (0.75 * on)[..., None].astype(np.float32)
            self.col[:] = self.col * (1 - m) + np.asarray(colour, np.float32) * m
        else:
            self.dark *= (1 - 0.13 * on).astype(np.float32)
        return self

    def step(self, inside, high=0.0014, soft=0.0015):
        """A layer on top where `inside` (metres in from its edge) is positive: a patch pocket, a hem."""
        self.h += (high * smooth(-soft * 0.5, soft * 0.5, inside)).astype(np.float32)
        self.dark *= (1 - 0.22 * bump(inside, -soft * 0.9, soft)).astype(np.float32)
        return self

    def hem(self, y, colour=None):
        """A turned hem whose stitches run at this height."""
        self.stitch(self.y - y, self.x, colour)
        self.step(y - self.y, 0.0007, 0.002)
        return self

    def creases(self, f, amount):
        """Wrinkles from a height function (metres)."""
        self.h += (amount * f).astype(np.float32)
        return self

    def pocket(self, cx, cy, w, h, colour=None, point=0.0):
        d = np.minimum(w / 2 - np.abs(self.x - cx), np.minimum(cy + h / 2 - self.y, self.y - (cy - h / 2) - point * np.abs(self.x - cx) / (w / 2)))
        self.step(d)
        self.stitch(d - 0.002, self.x + self.y, colour)
        self.stitch(np.where(np.abs(self.x - cx) < w / 2, self.y - (cy + h / 2 - 0.022), 1), self.x, colour)
        return self

    def maps(self):
        """Albedo, normal and AO/roughness/metal pixels."""
        gy, gx = np.gradient(self.h, self.px)
        n = np.stack([-gx + self.nor[..., 0], gy + self.nor[..., 1], np.ones_like(gx)], -1)
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        col = np.clip(self.col * (0.55 + 0.45 * self.dark)[..., None], 0, 1)
        return col, n, np.clip(self.rough, 0.05, 1), np.clip(self.dark, 0, 1)
