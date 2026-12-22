"""What make_tokyo_landmarks.py builds with: surfaces painted by code, walls that
follow any line on the ground, and a small glTF writer.

Everything is in the game's own axes: metres, +x right, +y up, +z the front.
"""
import json
import math
import os
import random

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

TAU = math.tau

# --- Surfaces, painted by code (seamless) ------------------------------------
N = 1024


def noise(seed, beta, lo=1, hi=400, stretch=(1.0, 1.0)):
    """Seamless noise, 0 mean, about -1..1. beta: how soft (0 grain, 2 clouds)."""
    r = np.random.default_rng(seed)
    f = np.fft.fft2(r.standard_normal((N, N)))
    fy = np.fft.fftfreq(N, 1 / N)[:, None] * stretch[1]
    fx = np.fft.fftfreq(N, 1 / N)[None, :] * stretch[0]
    k = np.hypot(fx, fy)
    k[0, 0] = 1
    f *= k ** -beta * (k >= lo) * (k <= hi)
    f[0, 0] = 0
    o = np.fft.ifft2(f).real
    return np.clip(o / (o.std() * 2.5), -1.4, 1.4)


def cells(rows, joint, seed):
    """Courses of blocks. rows: (height, block width px, offset px), heights in any unit.
    Returns how far inside a block each pixel is (0 joint .. 1 face) and a value per block."""
    face, val = np.zeros((N, N)), np.zeros((N, N))
    r = np.random.default_rng(seed)
    X = np.arange(N)
    y = 0.0
    total = sum(h for h, _, _ in rows)
    for h, w, off in rows:
        y0, y1 = y * N / total, (y + h) * N / total
        y += h
        x = (X + off) % N
        dx = np.minimum(x % w, w - (x % w))
        v = r.uniform(-1, 1, int(N // w) + 2)[(x // w).astype(int)]
        for yy in range(int(round(y0)), int(round(y1))):
            dy = min(yy + .5 - y0, y1 - yy - .5)
            face[yy] = np.clip(np.minimum(dx, dy) / joint - .5, 0, 1)
            val[yy] = v
    return face, val


STREAK = (1, .06)  # rain marks: long down the wall


def T_ashlar():
    f, v = cells([(1, 512, 0), (1, 512, 256)] * 2, 4, 1)
    g, c, s = noise(2, .25, 20), noise(3, 1.6), noise(4, 1.0, 1, 200, STREAK)
    a = (.80 + .045 * v + .05 * g + .05 * c - .07 * np.clip(s, 0, 1)) * (.62 + .38 * f)
    return a[..., None] * np.array([1, .985, .955]), f * 6 + g * .5, .82 - .05 * f, .7 + .3 * f


def T_stone():  # smaller, rougher courses: render scored to look like stone
    f, v = cells([(1, 256, 0), (1, 256, 128), (1, 256, 64)] * 2, 4, 5)
    g, c, s = noise(6, .4, 10), noise(7, 1.5), noise(8, 1.0, 1, 200, STREAK)
    a = (.78 + .07 * v + .08 * g + .07 * c - .13 * np.clip(s, 0, 1)) * (.6 + .4 * f)
    return a[..., None] * np.array([1, .97, .91]), f * 5 + g * 1.4, .9, .65 + .35 * f


def T_tile():
    f, v = cells([(1, 128, 0), (1, 128, 64)] * 16, 2.2, 9)
    c, s = noise(10, 1.5), noise(11, 1.0, 1, 200, STREAK)
    a = (.82 + .05 * v + .04 * c - .10 * np.clip(s, 0, 1)) * (.72 + .28 * f)
    return a[..., None] * np.array([1, .985, .94]), f * 3, .75 - .37 * f, .8 + .2 * f


def T_plaster():
    g, c, s = noise(12, .6, 8), noise(13, 1.7), noise(14, 1.1, 1, 260, STREAK)
    a = .84 + .025 * g + .05 * c - .11 * np.clip(s, 0, 1.2)
    return a[..., None] * np.array([1, .99, .965]), g * .9, .88, 1.0


def T_concrete():  # board marks and tie holes
    y, x = np.arange(N)[:, None], np.arange(N)[None, :]
    b = np.random.default_rng(15).uniform(-1, 1, 16)[y // 64]
    seam = np.clip(np.minimum(y % 64, 64 - y % 64) / 2.5, 0, 1)
    grain, c, s = noise(16, .7, 4, 400, (.06, 1)), noise(17, 1.6), noise(18, 1.1, 1, 260, STREAK)
    hole = np.clip(np.hypot((x % 256) - 128, (y % 512) - 256) / 6 - .6, 0, 1)
    a = (.66 + .03 * b + .035 * grain + .06 * c - .14 * np.clip(s, 0, 1.2)) * (.9 + .1 * seam) * (.45 + .55 * hole)
    return a[..., None] * np.array([1, .99, .96]), b * .9 + seam * 1.5 + grain * .8 + hole * 5, .88, .8 + .2 * hole


def T_brick():  # English bond: a course of stretchers, a course of headers
    f, v = cells([(1, 128, 0), (1, 64, 32)] * 12, 3.2, 19)
    g, c, s = noise(20, .3, 20), noise(21, 1.5), noise(22, 1.0, 1, 200, STREAK)
    br = np.array([.52, .235, .165]) * (1 + .22 * v + .16 * g + .10 * c)[..., None]
    mo = np.array([.50, .47, .42]) * (1 + .12 * g)[..., None]
    a = (mo + (br - mo) * f[..., None]) * (1 - .28 * np.clip(s, 0, 1.2))[..., None]
    return a, f * 5 + g * 1.1, .9, .7 + .3 * f


def T_kawara():  # smoked grey roof tiles: four rows of pans across, eight courses up
    y, x = np.arange(N)[:, None], np.arange(N)[None, :]
    p = (x % 256) / 256.0
    pan = 1 - 4 * p * (1 - p)  # low in the middle, high beside the rolls
    q = 1 - (y % 128) / 128.0  # each course steps down over the next
    butt = np.clip(np.minimum(y % 128, 128 - y % 128) / 5.0, 0, 1)
    v = np.random.default_rng(23).uniform(-1, 1, (8, 4))[(y // 128) % 8, x // 256]
    g, c = noise(24, .5, 8), noise(25, 1.6)
    a = (.43 + .07 * v + .035 * g + .06 * c) * (.45 + .55 * butt)
    return a[..., None] * np.array([.97, 1, 1.04]), pan * 14 - q * 9 + g * .5, .52 + .08 * v, .55 + .45 * butt * (.7 + .3 * pan)


def T_copper():  # standing seams gone green
    x, y = np.meshgrid(np.arange(N), np.arange(N))
    seam = np.clip(1 - np.minimum(x % 256, 256 - x % 256) / 9.0, 0, 1)
    lap = np.clip(np.minimum(y % 512, 512 - y % 512) / 3.0, 0, 1)
    c, s, g = noise(26, 1.6), noise(27, 1.1, 1, 300, STREAK), noise(28, .5, 10)
    t = np.clip(.5 + .35 * c + .4 * s, 0, 1)[..., None]
    a = np.array([.36, .60, .52]) * (1 - t) + np.array([.24, .40, .35]) * t
    a = a * (1 + .06 * g)[..., None] * (.75 + .25 * lap)[..., None]
    return a, seam * 12 + lap * 2, .72 + .1 * c, .8 + .2 * lap


def T_steel():  # painted plate with rivet rows and a little rust at the seams
    x, y = np.meshgrid(np.arange(N), np.arange(N))
    dx, dy = np.minimum(x % 512, 512 - x % 512), np.minimum(y % 512, 512 - y % 512)
    r1 = np.hypot(dx - 26, (y % 51.2) - 25.6)
    r2 = np.hypot(dy - 26, (x % 51.2) - 25.6)
    riv = np.sqrt(np.clip(1 - (np.minimum(r1, r2) / 8.5) ** 2, 0, 1))
    seam = np.clip(np.minimum(dx, dy) / 2.0, 0, 1)
    c, s, g = noise(29, 1.6), noise(30, 1.1, 1, 300, STREAK), noise(31, .6, 10)
    rust = np.clip((c + s * .8) * 1.6 - 1.25, 0, .55) * np.clip(1.4 - np.minimum(dx, dy) / 120.0, .25, 1)
    a = (.86 + .03 * c + .02 * g - .06 * np.clip(s, 0, 1)) * (.6 + .4 * seam)
    a = a[..., None] * (1 - rust[..., None]) + np.array([.34, .20, .13]) * rust[..., None]
    return a, riv * 8 + seam * 3, .48 + .35 * rust + .05 * c, .75 + .25 * seam


def T_asphalt():
    g, c, p = noise(32, .1, 60), noise(33, 1.7), noise(34, .9, 6, 200)
    a = .26 + .05 * g + .03 * c + .02 * p
    return a[..., None] * np.array([1, 1, 1.01]), g * 1.6, .86 - .06 * c, .9


def T_ballast():
    r = np.random.default_rng(35)
    n = 900
    px, py, v = r.uniform(0, N, n), r.uniform(0, N, n), r.uniform(-1, 1, n)
    best, sec, val = np.full((N, N), 1e9), np.full((N, N), 1e9), np.zeros((N, N))
    X, Y = np.meshgrid(np.arange(N), np.arange(N))
    for i in range(n):
        dx, dy = np.abs(X - px[i]), np.abs(Y - py[i])
        d = np.hypot(np.minimum(dx, N - dx), np.minimum(dy, N - dy))
        closer = d < best
        sec = np.where(closer, best, np.minimum(sec, d))
        val = np.where(closer, v[i], val)
        best = np.where(closer, d, best)
    e = np.clip((sec - best) / 14, 0, 1)
    a = (.36 + .10 * val + .03 * noise(36, .4, 10)) * (.35 + .65 * e)
    return a[..., None] * np.array([1.06, .98, .90]), e * 12, .92, .4 + .6 * e


def T_paving():
    f, v = cells([(1, 256, 0), (1, 256, 128)] * 2, 3, 37)
    g, c = noise(38, .4, 12), noise(39, 1.6)
    a = (.62 + .05 * v + .05 * g + .06 * c) * (.65 + .35 * f)
    return a[..., None] * np.array([1, .985, .95]), f * 3 + g * .6, .85, .8 + .2 * f


# name: (painter giving colour, height, roughness, occlusion; metres one repeat covers; bump)
TEXTURES = {"ashlar": (T_ashlar, 3.2, 1.0), "stone": (T_stone, 3.0, 1.2), "tile": (T_tile, 1.92, .8), "plaster": (T_plaster, 4.0, .8),
            "concrete": (T_concrete, 3.6, 1.0), "brick": (T_brick, 1.84, 1.2), "kawara": (T_kawara, 1.8, 1.0), "copper": (T_copper, 2.0, .8),
            "steel": (T_steel, 2.0, 1.0), "asphalt": (T_asphalt, 3.0, .8), "ballast": (T_ballast, 1.6, 1.2), "paving": (T_paving, 1.6, .8)}


def save_image(path, rgb, quality):
    im = bpy.data.images.new("t", N, N, alpha=False)
    im.colorspace_settings.name = "Non-Color"
    px = np.ones((N, N, 4), np.float32)
    px[..., :3] = np.clip(rgb, 0, 1)[::-1]  # row 0 is the top of the picture; Blender's is the bottom
    im.pixels.foreach_set(px.ravel())
    im.filepath_raw, im.file_format = path, "JPEG"
    im.save(quality=quality)
    bpy.data.images.remove(im)


def paint_textures(folder):
    os.makedirs(folder, exist_ok=True)
    one = np.ones((N, N))
    for name, (fn, _, bump) in TEXTURES.items():
        a, h, rough, ao = fn()
        h = h * one
        dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .5 * bump * .35
        dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .5 * bump * .35  # down the picture
        n = np.dstack([-dx, dy, one])
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        save_image(f"{folder}/{name}_albedo.jpg", a, 88)
        save_image(f"{folder}/{name}_normal.jpg", n * .5 + .5, 90)
        save_image(f"{folder}/{name}_arm.jpg", np.dstack([one * ao, one * rough, one * 0]), 85)


# --- Materials: name -> (texture or None, sRGB colour, roughness, metalness, glow) ---
MATS = {}


def material(name, tex, color, rough=1.0, metal=0.0, glow=0.0):
    MATS[name] = (tex, color, rough, metal, glow)
    return name


def lin(c):
    return tuple(((v + .055) / 1.055) ** 2.4 if v > .04045 else v / 12.92 for v in c)


# --- Building ----------------------------------------------------------------
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def mix(a, b, t): return tuple(p + (q - p) * t for p, q in zip(a, b))


def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def table(points):
    """A line through (x, y) points."""
    def f(x):
        if x <= points[0][0]:
            return points[0][1]
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            if x <= x1:
                return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
        return points[-1][1]
    return f


class Mesh:
    """Faces with a material and texture coordinates in metres."""

    def __init__(self, far=False):
        self.v, self.f, self.m, self.uv = [], [], [], []
        self.far = far
        self.both = set()  # faces that have a second side, and those second sides

    def face(self, pts, mat, uv=None):
        if uv is None:
            n = norm(cross(sub(pts[1], pts[0]), sub(pts[-1], pts[0])))
            if abs(n[1]) > .8:
                uv = [(p[0], -p[2]) for p in pts]
            else:
                t = norm((n[2], 0, -n[0]))
                up = cross(n, t)
                uv = [(dot(p, t), dot(p, up)) for p in pts]
        i = len(self.v)
        self.v += pts
        self.f.append(tuple(range(i, i + len(pts))))
        self.m.append(mat)
        self.uv.append(uv)

    def box(self, a, b, mat, skip=""):
        """Corners a (low) and b (high). skip: faces left out (f b l r t d)."""
        (x0, y0, z0), (x1, y1, z1) = a, b
        if "f" not in skip: self.face([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], mat)
        if "b" not in skip: self.face([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], mat)
        if "r" not in skip: self.face([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], mat)
        if "l" not in skip: self.face([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], mat)
        if "t" not in skip: self.face([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], mat)
        if "d" not in skip: self.face([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], mat)

    def cbox(self, c, s, mat, skip=""):
        """By the centre of its base and its size."""
        self.box((c[0] - s[0] / 2, c[1], c[2] - s[2] / 2), (c[0] + s[0] / 2, c[1] + s[1], c[2] + s[2] / 2), mat, skip)

    def beam(self, p, q, w, h, mat, up=(0, 1, 0), caps=False):
        d = norm(sub(q, p))
        if abs(dot(d, up)) > .97:
            up = (0, 0, 1) if abs(d[2]) < .9 else (1, 0, 0)
        s = norm(cross(d, up))
        t = cross(s, d)
        c = [add(mul(s, a * w / 2), mul(t, b * h / 2)) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        L = math.dist(p, q)
        k = 0.0
        for i in range(4):
            a, b = c[i], c[(i + 1) % 4]
            e = w if i % 2 == 0 else h
            self.face([add(p, b), add(p, a), add(q, a), add(q, b)], mat, [(k + e, 0), (k, 0), (k, L), (k + e, L)])
            k += e
        if caps:
            self.face([add(p, c[i]) for i in (0, 1, 2, 3)], mat)
            self.face([add(q, c[i]) for i in (3, 2, 1, 0)], mat)

    def tube(self, pts, r, mat, n=8, caps=False):
        """A round bar along a line of points."""
        rings = []
        for i, p in enumerate(pts):
            d = norm(sub(pts[min(i + 1, len(pts) - 1)], pts[max(i - 1, 0)]))
            up = (0, 1, 0) if abs(d[1]) < .9 else (0, 0, 1)
            s = norm(cross(d, up))
            t = cross(s, d)
            rr = r[i] if isinstance(r, (list, tuple)) else r
            rings.append([add(p, add(mul(s, rr * math.cos(TAU * k / n)), mul(t, rr * math.sin(TAU * k / n)))) for k in range(n)])
        for a, b in zip(rings, rings[1:]):
            for k in range(n):
                j = (k + 1) % n
                self.face([a[j], a[k], b[k], b[j]], mat)
        if caps:
            self.face(list(rings[0]), mat)
            self.face(list(reversed(rings[-1])), mat)

    def lathe(self, c, profile, n, mat, a0=0.0, a1=TAU):
        """Turned about the upright through c. profile: (radius, height), bottom to top on the outside."""
        def P(r, y, k):
            a = a0 + (a1 - a0) * k / n
            return (c[0] + r * math.sin(a), c[1] + y, c[2] + r * math.cos(a))
        v = 0.0
        for (r0, y0), (r1, y1) in zip(profile, profile[1:]):
            l = math.hypot(r1 - r0, y1 - y0)
            for k in range(n):
                R = max(r0, r1) * (a1 - a0) / n
                u0, u1 = R * k, R * (k + 1)
                if r0 < 1e-5:
                    self.face([P(r0, y0, k), P(r1, y1, k + 1), P(r1, y1, k)], mat, [(u0, v), (u1, v + l), (u0, v + l)])
                elif r1 < 1e-5:
                    self.face([P(r0, y0, k), P(r0, y0, k + 1), P(r1, y1, k)], mat, [(u0, v), (u1, v), (u0, v + l)])
                else:
                    self.face([P(r0, y0, k), P(r0, y0, k + 1), P(r1, y1, k + 1), P(r1, y1, k)], mat, [(u0, v), (u1, v), (u1, v + l), (u0, v + l)])
            v += l

    def flat(self, outline, y, mat, up=True):
        """A level floor or roof. outline: (x, z), left to right seen from outside, as Wall takes it."""
        p = [(x, y, z) for x, z in outline]
        self.face(p if up else p[::-1], mat)


class Wall:
    """A wall along a line on the ground. u runs along it (left to right for someone
    outside looking at it), v is up, w is outward. The line may bend: everything follows."""

    def __init__(self, path, closed=False):
        self.closed = closed
        p = list(path) + ([path[0]] if closed else [])
        self.p, self.s = p, [0.0]
        d = []
        for a, b in zip(p, p[1:]):
            l = math.dist(a, b)
            self.s.append(self.s[-1] + l)
            d.append(((b[0] - a[0]) / l, (b[1] - a[1]) / l))
        self.length = self.s[-1]
        nn = [(-e[1], e[0]) for e in d]
        self.n = []
        for i in range(len(p)):
            a = nn[i - 1] if i > 0 else (nn[-1] if closed else nn[0])
            b = nn[i] if i < len(nn) else (nn[0] if closed else nn[-1])
            m = (a[0] + b[0], a[1] + b[1])
            k = 2 / max(m[0] * m[0] + m[1] * m[1], .3)
            self.n.append((m[0] * k, m[1] * k))

    def P(self, u, v, w=0.0):
        i = 0
        while i < len(self.s) - 2 and u > self.s[i + 1]:
            i += 1
        t = (u - self.s[i]) / (self.s[i + 1] - self.s[i])
        a, b, na, nb = self.p[i], self.p[i + 1], self.n[i], self.n[i + 1]
        return (a[0] + (b[0] - a[0]) * t + (na[0] + (nb[0] - na[0]) * t) * w, v,
                a[1] + (b[1] - a[1]) * t + (na[1] + (nb[1] - na[1]) * t) * w)

    def cuts(self, u0, u1):
        return [u0] + [s for s in self.s if u0 + .02 < s < u1 - .02] + [u1]

    def rect(self, m, u0, u1, v0, v1, w, mat, local=False):
        """A flat piece of wall face. local: texture coordinates start at its own corner."""
        c = self.cuts(u0, u1)
        du, dv = (u0, v0) if local else (0, 0)
        for a, b in zip(c, c[1:]):
            m.face([self.P(a, v0, w), self.P(b, v0, w), self.P(b, v1, w), self.P(a, v1, w)], mat,
                   [(a - du, v0 - dv), (b - du, v0 - dv), (b - du, v1 - dv), (a - du, v1 - dv)])

    def box(self, m, u0, u1, v0, v1, w0, w1, mat, ends=True, top=True, bottom=True):
        c = self.cuts(u0, u1)
        for a, b in zip(c, c[1:]):
            m.face([self.P(a, v0, w1), self.P(b, v0, w1), self.P(b, v1, w1), self.P(a, v1, w1)], mat, [(a, v0), (b, v0), (b, v1), (a, v1)])
            t = [(a, 0), (b, 0), (b, w1 - w0), (a, w1 - w0)]
            if top:
                m.face([self.P(a, v1, w1), self.P(b, v1, w1), self.P(b, v1, w0), self.P(a, v1, w0)], mat, t)
            if bottom:
                m.face([self.P(a, v0, w0), self.P(b, v0, w0), self.P(b, v0, w1), self.P(a, v0, w1)], mat, t)
        if ends:
            for u, right in ((u0, False), (u1, True)):
                q = [self.P(u, v0, w1), self.P(u, v0, w0), self.P(u, v1, w0), self.P(u, v1, w1)]
                t = [(0, v0), (w1 - w0, v0), (w1 - w0, v1), (0, v1)]
                m.face(q if right else q[::-1], mat, t if right else t[::-1])

    def moulding(self, m, u0, u1, v0, profile, mat, ends=True):
        """A cornice: profile is (w, v above v0) from the bottom to the top."""
        c = self.cuts(u0, u1)
        k = 0.0
        for (w0, y0), (w1, y1) in zip(profile, profile[1:]):
            l = math.hypot(w1 - w0, y1 - y0)
            for a, b in zip(c, c[1:]):
                m.face([self.P(a, v0 + y0, w0), self.P(b, v0 + y0, w0), self.P(b, v0 + y1, w1), self.P(a, v0 + y1, w1)], mat, [(a, k), (b, k), (b, k + l), (a, k + l)])
            k += l
        if ends and not self.closed:
            for u, left in ((u0, True), (u1, False)):
                q = [self.P(u, v0 + y, w) for w, y in profile]
                m.face(q if left else q[::-1], mat)

    def outline(self, w=0.0, u0=0.0, u1=None):
        c = self.cuts(u0, u1 or self.length)
        if self.closed:
            c = c[:-1]
        return [(q[0], q[2]) for q in (self.P(u, 0, w) for u in c)]

    def shape(self, o):
        """An opening's outline, the way round that faces out."""
        u0, u1, v0, v1 = o["at"]
        s = o.get("shape", "rect")
        r = (u1 - u0) / 2
        if s == "arch":
            k = o.get("rise", r)
            n = 10
            return [(u0, v0), (u1, v0)] + [(u0 + r + r * math.cos(math.pi * i / n), v1 - k + k * math.sin(math.pi * i / n)) for i in range(n + 1)]
        if s == "ogee":  # the flower-headed window of a temple
            k = r * 1.15
            side = [(1.0, 0.0), (.97, .30), (.80, .55), (.55, .70), (.30, .80), (.12, .90), (0.0, 1.0)]
            return [(u0, v0), (u1, v0)] + [(u0 + r + r * a, v1 - k + k * b) for a, b in side] + [(u0 + r - r * a, v1 - k + k * b) for a, b in side[-2::-1]]
        if s == "round":
            n = 16
            return [(u0 + r + r * math.cos(TAU * i / n - math.pi / 2), v0 + r + r * math.sin(TAU * i / n - math.pi / 2)) for i in range(n)]
        return [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]

    def facade(self, k, u0, u1, v0, v1, mat, openings=(), w=0.0, frame="frame_dark"):
        """A wall with real, deep openings, onto the parts of kit k. From afar: a flat wall
        with its panes laid on it."""
        m = k.main
        if m.far:
            self.rect(m, u0, u1, v0, v1, w, mat)
            for o in openings:
                if not o.get("minor"):
                    a, b, c, d = o["at"]
                    k.pane(lambda t, mt: self.rect(t, a, b, c, d, w + .08, mt, True), o)
            return
        us = sorted({u0, u1, *[x for o in openings for x in o["at"][:2]]})
        vs = sorted({v0, v1, *[x for o in openings for x in o["at"][2:]]})
        us = [a for i, a in enumerate(us) if i == 0 or a - us[i - 1] > 1e-4]
        vs = [a for i, a in enumerate(vs) if i == 0 or a - vs[i - 1] > 1e-4]
        for a, b in zip(vs, vs[1:]):
            y = (a + b) / 2
            row = [o["at"] for o in openings if o["at"][2] < y < o["at"][3]]
            start = None
            for i in range(len(us)):
                solid = i < len(us) - 1 and not any(r[0] < (us[i] + us[i + 1]) / 2 < r[1] for r in row)
                if solid and start is None:
                    start = us[i]
                if not solid and start is not None:
                    self.rect(m, start, us[i], a, b, w, mat)
                    start = None
        for o in openings:
            self.opening(k, o, mat, w, frame)

    def opening(self, k, o, mat, w, frame):
        m = k.main
        a, b, c, d = o["at"]
        q = self.shape(o)
        dp = o.get("depth", .35)
        s = o.get("shape", "rect")
        if s != "rect":  # the wall round a curved head
            ring = q + q[:1] if s == "round" else q[2:]
            for (x0, y0), (x1, y1) in zip(ring, ring[1:]):
                if abs(x0 - x1) < 1e-5:
                    continue
                t = [(x1, y1), (x0, y0), (x0, d), (x1, d)] if x1 < x0 else [(x0, c), (x1, c), (x1, y1), (x0, y0)]
                m.face([self.P(e, f, w) for e, f in t], mat, t)
        for i in range(len(q)):  # the reveal
            e, f = q[i], q[(i + 1) % len(q)]
            L = math.dist(e, f)
            if L > 1e-4:
                m.face([self.P(*e, w), self.P(*f, w), self.P(*f, w - dp), self.P(*e, w - dp)], o.get("reveal", mat), [(0, 0), (L, 0), (L, dp), (0, dp)])
        back = w - dp
        if s == "rect":
            k.pane(lambda t, mt: self.rect(t, a, b, c, d, back, mt, True), o)
        else:
            k.pane(lambda t, mt: t.face([self.P(e, f, back) for e, f in q], mt, [(e - a, f - c) for e, f in q]), o)
        fr = o.get("frame", frame)
        if fr:
            nx, ny = o.get("bars", (1, 1))
            t = o.get("bar", .07)
            if s == "round":
                for j in range(1, max(nx, 2)):
                    x = a + (b - a) * j / max(nx, 2)
                    self.box(m, x - t / 2, x + t / 2, c + .04, d - .04, back, back + .06, fr, True, False, False)
                nx = ny = -1
            top = d if s == "rect" else d - (b - a) * .3
            for i in range(nx + 1):
                x = min(max(a + (b - a) * i / nx, a + t / 2), b - t / 2)
                self.box(m, x - t / 2, x + t / 2, c, d - .02 if 0 < i < nx and 2 * i == nx else top, back, back + .08, fr, True, False, False)
            for i in range(ny + 1):
                y = min(max(c + (top - c) * i / ny, c + t / 2), top - t / 2)
                self.box(m, a, b, y - t / 2, y + t / 2, back, back + .065, fr, False)
        if o.get("sill"):
            self.box(m, a - .12, b + .12, c - .16, c, w, w + .14, o["sill"])


class Kit:
    """One landmark at one level of detail. Parts: main; glass (dark panes); lit (panes
    and lamps that shine); and any others by name."""

    def __init__(self, name, far=False, seed=1964):
        self.name, self.far = name, far
        self.parts, self.pivot = {}, {}
        self.floor, self.bay = 0.0, None  # ground level (None: seen from below too); half length of a bay that joins the next
        self.main, self.glass, self.lit = self.part(""), self.part("glass"), self.part("lit")
        self.rng = random.Random(seed)

    def part(self, name, pivot=None):
        if name not in self.parts:
            self.parts[name] = Mesh(self.far)
            if pivot:
                self.pivot[name] = pivot
        return self.parts[name]

    def pane(self, put, o):
        g = o.get("glass")
        if g:
            put(self.lit if MATS[g][4] else self.glass if g.startswith("glass") else self.main, g)
        elif self.rng.random() < o.get("lit", .35):
            put(self.lit, self.rng.choice(o.get("glow", ["lit_warm", "lit_warm", "lit_cool", "lit_dim"])))
        else:
            put(self.glass, "glass_dark")


# --- Every face seen from its front -------------------------------------------
def _rays(n):
    """Directions spread evenly over the half sphere about +z, none too close to the rim."""
    out = []
    for i in range(n):
        z, a = 1 - (i + .5) / n * .93, i * math.pi * (3 - math.sqrt(5))
        r = math.sqrt(1 - z * z)
        out.append((r * math.cos(a), r * math.sin(a), z))
    return out


RAYS = _rays(24)


def face_out(k):
    """The game hides the backs of faces, so a face with open air behind it is a hole when
    seen from there. Looks back from every face: rays that get away, or meet the front of
    something, went through air; rays that meet backs went through the inside of something
    solid. A face with air behind it gets a second side. Returns how many did."""
    solid = [k.parts[n] for n in ("", "glass", "lit")]
    doubled = 0
    for name, mesh in k.parts.items():
        if not mesh.f or name == "end":
            continue
        around = [mesh] if name in k.pivot else solid + ([mesh] if mesh not in solid else [])
        v, f = [], []
        for m in around:
            for q, mt in zip(m.f, m.m):
                if mt != "glass_clear":
                    f.append(tuple(range(len(v), len(v) + len(q))))
                    v += [m.v[i] for i in q]
        tree = BVHTree.FromPolygons(v, f)
        bay = k.bay if name not in k.pivot else None
        lo, hi = [min(p[i] for p in v) for i in range(3)], [max(p[i] for p in v) for i in range(3)]

        def cast(p, d):
            """None: away. Else whether it met a front. A ray that leaves a bay by its end comes in at the other."""
            for _ in range(8 if bay else 1):
                hit, fn, _i, _d = tree.ray_cast(p, d)
                if hit is not None and (not bay or abs(hit.x) <= bay + .3):
                    return fn.dot(d) < 0
                if not bay or abs(d.x) < 1e-6:
                    return None
                c = p + d * (((bay if d.x > 0 else -bay) - p.x) / d.x)
                if not (lo[1] < c.y < hi[1] and lo[2] < c.z < hi[2]):
                    return None
                p = Vector((-c.x, c.y, c.z)) + d * 1e-4
            return False

        def air(p, n):
            t = Vector((0, 1, 0) if abs(n.y) < .9 else (1, 0, 0)).cross(n).normalized()
            b = n.cross(t)
            away = through = known = 0
            for x, y, z in RAYS:
                d = t * x + b * y + n * z
                r = cast(p, d)
                if r is None and k.floor is not None and d.y < 0:
                    continue  # runs into the ground
                known += 1
                away += r is None
                through += r is None or r
            return away > 1 or through > .55 * known

        for i in range(len(mesh.f)):
            pts = [Vector(mesh.v[j]) for j in mesh.f[i]]
            n = Vector((0, 0, 0))
            for a, b in zip(pts, pts[1:] + pts[:1]):
                n += a.cross(b)
            area = n.length / 2
            if area < 1e-6 or mesh.m[i] == "glass_clear":
                continue
            n.normalize()
            mid = sum(pts, Vector((0, 0, 0))) / len(pts)
            some = pts[::max(1, len(pts) // 4)] if area > .02 else []
            if any(air(p - n * .006, -n) for p in [mid] + [mid.lerp(p, t) for t in (.7, .96) for p in some]):
                second_side(mesh, i, n)
                doubled += 1
    return doubled


def second_side(mesh, i, n):
    """A millimetre behind, so that to_blender doesn't weld the two into one."""
    mesh.both |= {i, len(mesh.f)}
    new = [tuple(Vector(mesh.v[j]) - n * .001) for j in mesh.f[i]][::-1]
    mesh.f.append(tuple(range(len(mesh.v), len(mesh.v) + len(new))))
    mesh.v += new
    mesh.m.append(mesh.m[i])
    mesh.uv.append(list(mesh.uv[i])[::-1])


def look_round(k, eyes=240, rays=2500):
    """Then looks at the thing itself from all round, high and low, and gives a second side
    to any face still seen from behind. Returns how many needed it, look by look."""
    rng, found = random.Random(7), []
    groups = [[n for n in k.parts if n not in k.pivot and n != "end"]] + [[n] for n in k.pivot]
    for g in groups:
        for turn in range(4):
            v, f, own = [], [], []
            for shift in (0, -2 * k.bay, 2 * k.bay) if k.bay else (0,):
                for name in g:
                    m = k.parts[name]
                    for i, (q, mt) in enumerate(zip(m.f, m.m)):
                        if mt != "glass_clear":
                            f.append(tuple(range(len(v), len(v) + len(q))))
                            v += [(m.v[j][0] + shift, m.v[j][1], m.v[j][2]) for j in q]
                            own.append((name, i))
            if not f:
                break
            tree, near = BVHTree.FromPolygons(v, f), v[:len(v) // 3] if k.bay else v
            lo, hi = [min(p[i] for p in near) for i in range(3)], [max(p[i] for p in near) for i in range(3)]
            big, bad = max(hi[0] - lo[0], hi[2] - lo[2]), {}
            for _ in range(eyes):
                a, out = rng.random() * TAU, big * rng.uniform(.55, 1.3) + 3
                e = Vector((rng.uniform(lo[0], hi[0]) if k.bay else (lo[0] + hi[0]) / 2 + out * math.sin(a),
                            rng.choice((1.7, rng.uniform(1, hi[1] * 1.6 + 4))) if k.floor is not None else rng.uniform(lo[1] - 4, hi[1] + 25),
                            (lo[2] + hi[2]) / 2 + (rng.choice((-1, 1)) * out if k.bay else out * math.cos(a))))
                for _ in range(rays):
                    d = (Vector([rng.uniform(p, q) for p, q in zip(lo, hi)]) - e).normalized()
                    hit, n, i, _d = tree.ray_cast(e, d)
                    if hit is not None and n.dot(d) > .02 and (k.floor is None or hit.y > k.floor + .01) and own[i][1] not in k.parts[own[i][0]].both:
                        bad[own[i]] = n
            for (name, i), n in sorted(bad.items(), key=lambda b: b[0]):
                second_side(k.parts[name], i, n)
            found.append(len(bad))
            if not bad:
                break
    return found


# --- To Blender and to glTF ---------------------------------------------------
def to_blender(name, mesh):
    """Game axes to Blender's (x, -z, y); welds, and smooths the shallow angles."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([(x, -z, y) for x, y, z in mesh.v], [], mesh.f)
    names = sorted(set(mesh.m))
    slot = {n: i for i, n in enumerate(names)}
    me.polygons.foreach_set("material_index", [slot[m] for m in mesh.m])
    uv = me.uv_layers.new(name="UVMap")
    flat = []
    for m, t in zip(mesh.m, mesh.uv):
        s = 1 / TEXTURES[MATS[m][0]][1] if MATS[m][0] else 1.0
        for a, b in t:
            flat += [a * s, b * s]
    uv.data.foreach_set("uv", flat)
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.0008)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.set_sharp_from_angle(angle=math.radians(32))
    me["materials"] = names
    return me


class Gltf:
    def __init__(self):
        self.bin = bytearray()
        self.j = {"asset": {"version": "2.0", "generator": "loaded_deck/tools/blender/make_tokyo_landmarks.py"},
                  "extensionsUsed": ["KHR_mesh_quantization", "KHR_materials_emissive_strength"], "extensionsRequired": ["KHR_mesh_quantization"],
                  "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "materials": [], "accessors": [], "bufferViews": [], "buffers": [{}],
                  "textures": [], "images": [], "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]}
        self.mat, self.img, self.stats = {}, {}, {}

    def texture(self, uri):
        if uri not in self.img:
            self.img[uri] = len(self.j["textures"])
            self.j["images"].append({"uri": uri})
            self.j["textures"].append({"sampler": 0, "source": len(self.j["images"]) - 1})
        return {"index": self.img[uri]}

    def material(self, name):
        if name not in self.mat:
            tex, c, rough, metal, glow = MATS[name]
            b = {"baseColorFactor": [round(v, 5) for v in lin(c)] + [1], "roughnessFactor": rough, "metallicFactor": metal}
            m = {"name": name, "pbrMetallicRoughness": b}
            if tex:
                b["baseColorTexture"] = self.texture(f"landmark_textures/{tex}_albedo.jpg")
                b["metallicRoughnessTexture"] = self.texture(f"landmark_textures/{tex}_arm.jpg")
                b["metallicFactor"] = 1.0
                m["normalTexture"] = self.texture(f"landmark_textures/{tex}_normal.jpg")
                m["occlusionTexture"] = self.texture(f"landmark_textures/{tex}_arm.jpg")
            if glow:
                m["emissiveFactor"] = [round(v, 5) for v in lin(c)]
                m["extensions"] = {"KHR_materials_emissive_strength": {"emissiveStrength": glow}}
            self.mat[name] = len(self.j["materials"])
            self.j["materials"].append(m)
        return self.mat[name]

    def view(self, data, target, stride=None):
        while len(self.bin) % 4:
            self.bin.append(0)
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data), "target": target}
        if stride:
            v["byteStride"] = stride
        self.bin += data
        self.j["bufferViews"].append(v)
        return len(self.j["bufferViews"]) - 1

    def accessor(self, **a):
        self.j["accessors"].append(a)
        return len(self.j["accessors"]) - 1

    def node(self, name, me, pivot=None):
        nl = len(me.loops)
        co, nr, uv = np.empty(len(me.vertices) * 3, np.float32), np.empty(nl * 3, np.float32), np.empty(nl * 2, np.float32)
        vi, mi = np.empty(nl, np.int32), np.empty(len(me.polygons), np.int32)
        me.vertices.foreach_get("co", co)
        me.loops.foreach_get("vertex_index", vi)
        me.corner_normals.foreach_get("vector", nr)
        me.uv_layers[0].data.foreach_get("uv", uv)
        me.polygons.foreach_get("material_index", mi)
        P = co.reshape(-1, 3)[vi]
        P = np.column_stack([P[:, 0], P[:, 2], -P[:, 1]])
        Q = nr.reshape(-1, 3)
        Q = np.column_stack([Q[:, 0], Q[:, 2], -Q[:, 1]])
        T = uv.reshape(-1, 2) * [1, -1]  # glTF counts v from the top
        lo, hi = P.min(0), P.max(0)
        if pivot:
            P = P - np.array(pivot, np.float32)
        prims, tris = [], 0
        for s, mname in enumerate(me["materials"]):
            pick = np.flatnonzero(np.repeat(mi, 3) == s)
            p, q, t = P[pick], Q[pick], T[pick]
            tri = p.reshape(-1, 3, 3)
            ok = np.repeat(np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) > 1e-7, 3)  # no slivers
            p, q, t = p[ok], q[ok], t[ok]
            if not len(p):
                continue
            rec = np.column_stack([np.round(p, 4) + 0.0, np.round(q * 127) + 0.0, np.round(t, 4) + 0.0]).astype(np.float32)
            u, inv = np.unique(rec, axis=0, return_inverse=True)
            inv = inv.ravel()
            first = np.full(len(u), len(inv), np.int64)  # in first-use order, which suits the vertex cache
            np.minimum.at(first, inv, np.arange(len(inv)))
            order = np.argsort(first)
            rank = np.empty(len(u), np.int64)
            rank[order] = np.arange(len(u))
            u, idx = u[order], rank[inv]
            pos = u[:, :3].astype("<f4")
            nb = np.zeros((len(u), 4), np.int8)
            nb[:, :3] = u[:, 3:6]
            big = len(u) > 65535
            A = {"POSITION": self.accessor(bufferView=self.view(pos.tobytes(), 34962), componentType=5126, count=len(u), type="VEC3",
                                           min=[float(v) for v in pos.min(0)], max=[float(v) for v in pos.max(0)]),
                 "NORMAL": self.accessor(bufferView=self.view(nb.tobytes(), 34962, 4), componentType=5120, normalized=True, count=len(u), type="VEC3"),
                 "TEXCOORD_0": self.accessor(bufferView=self.view(u[:, 6:].astype("<f4").tobytes(), 34962), componentType=5126, count=len(u), type="VEC2")}
            ix = self.accessor(bufferView=self.view(idx.astype("<u4" if big else "<u2").tobytes(), 34963), componentType=5125 if big else 5123, count=len(idx), type="SCALAR")
            prims.append({"attributes": A, "indices": ix, "material": self.material(mname), "mode": 4})
            tris += len(idx) // 3
        if not prims:
            return
        self.j["meshes"].append({"name": name, "primitives": prims})
        n = {"name": name, "mesh": len(self.j["meshes"]) - 1}
        if pivot:
            n["translation"] = list(pivot)
        self.j["nodes"].append(n)
        self.j["scenes"][0]["nodes"].append(len(self.j["nodes"]) - 1)
        self.stats[name] = {"triangles": tris, "min": [round(float(v), 2) for v in lo], "max": [round(float(v), 2) for v in hi]}

    def save(self, path):
        b = os.path.splitext(path)[0] + ".bin"
        self.j["buffers"][0] = {"uri": os.path.basename(b), "byteLength": len(self.bin)}
        with open(b, "wb") as f:
            f.write(self.bin)
        with open(path, "w", newline="\n") as f:
            json.dump(self.j, f, separators=(",", ":"))
