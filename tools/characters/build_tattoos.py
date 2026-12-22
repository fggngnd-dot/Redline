#!/usr/bin/env python3
"""Draws the tattoo atlas (C6): the nine designs a tattoo parlour in Shy Town
offers (game/src/body/Body.cpp tattooDesigns()), as healed ink in skin.

    python tools/characters/build_tattoos.py [--out assets/characters/tattoos] [--preview sheet.png]

Every design is our own, drawn here from shapes (no fonts but DejaVu, which
ships with the script's text; no photos). Healed ink looks like this in real
skin, so the drawing copies it:

  * black ink settles blue-black and a little soft (it spreads in the dermis),
  * colour ink is less saturated than paint, and lighter where it is thin,
  * shading is whip-shaded: stippled grey that thins out, not a smooth fill,
  * nothing is pure white: the skin is the lightest thing in a tattoo.

Out: tattoos_albedo.jpg, tattoos_normal.jpg, tattoos_arm.jpg (2048 x 2048).
ARM red = how much ink shows (the game's Material::Decal coverage), green =
roughness. Layout (image rows from the top):

  rows 0-1279: two rows of four cells, 512 x 640 each, designs in the order
               of tattooDesigns() skipping the band: skyline, anchor, rose and
               dagger, skull with dice, MOM heart, koi, bear cub, star;
  rows 1408-1855: the barbed wire band, tiling across the whole width every
               1024 px (so it can wrap right round an arm).
The game's side of this is game/src/CharacterGrime.cpp (tattooAtlasUV).
"""

import argparse
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ATLAS = 2048
CELL_W, CELL_H = 512, 640
BAND_Y0, BAND_H, BAND_PERIOD = 1408, 448, 1024
SS = 4  # supersampling

INK = (24, 28, 38)          # healed black: blue-black
RED = (150, 32, 36)
DEEP_RED = (105, 20, 28)
ORANGE = (204, 98, 40)
YELLOW = (214, 170, 60)
GREEN = (46, 92, 58)
BLUE = (88, 140, 182)
BROWN = (112, 72, 46)
GREY = (24, 28, 38)          # grey wash = black ink, thinner


class Canvas:
    """One design, drawn in a unit box (x right, y down) at SS x the cell size.
    Two layers: colour (RGB) and ink amount (0..255)."""

    def __init__(self, w, h):
        self.w, self.h = w * SS, h * SS
        self.col = Image.new("RGB", (self.w, self.h), INK)
        self.ink = Image.new("L", (self.w, self.h), 0)
        self.dc = ImageDraw.Draw(self.col)
        self.di = ImageDraw.Draw(self.ink)

    def p(self, x, y):
        return (x * self.w, y * self.h)

    def pts(self, seq):
        return [self.p(x, y) for x, y in seq]

    def poly(self, seq, colour=INK, ink=255, outline=None, width=0.0):
        pts = self.pts(seq)
        if colour is not None:
            self.dc.polygon(pts, fill=colour)
            self.di.polygon(pts, fill=ink)
        if outline is not None:
            self.line(seq + [seq[0]], width, outline)

    def line(self, seq, width, colour=INK, ink=255):
        pts = self.pts(seq)
        w = max(1, int(width * self.w))
        self.dc.line(pts, fill=colour, width=w, joint="curve")
        self.di.line(pts, fill=ink, width=w, joint="curve")
        r = w / 2
        for q in (pts[0], pts[-1]):
            self.dc.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=colour)
            self.di.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=ink)

    def ellipse(self, cx, cy, rx, ry, colour=INK, ink=255, outline=None, width=0.0):
        box = [self.p(cx - rx, cy - ry), self.p(cx + rx, cy + ry)]
        box = [box[0][0], box[0][1], box[1][0], box[1][1]]
        if colour is not None:
            self.dc.ellipse(box, fill=colour)
            self.di.ellipse(box, fill=ink)
        if outline is not None:
            w = max(1, int(width * self.w))
            self.dc.ellipse(box, outline=outline, width=w)
            self.di.ellipse(box, outline=255, width=w)

    def erase(self, seq):
        """Cuts skin back out (negative space)."""
        self.di.polygon(self.pts(seq), fill=0)

    def erase_ellipse(self, cx, cy, rx, ry):
        a, b = self.p(cx - rx, cy - ry), self.p(cx + rx, cy + ry)
        self.di.ellipse([a[0], a[1], b[0], b[1]], fill=0)

    def erase_line(self, seq, width):
        self.di.line(self.pts(seq), fill=0, width=max(1, int(width * self.w)), joint="curve")

    def text(self, cx, cy, s, size, colour=INK, bold=True):
        path = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf" if bold else \
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
        font = ImageFont.truetype(path, int(size * self.h))
        x, y = self.p(cx, cy)
        self.dc.text((x, y), s, font=font, fill=colour, anchor="mm")
        self.di.text((x, y), s, font=font, fill=255, anchor="mm")

    def shade(self, polys=(), ellipses=(), density_fn=lambda x, y: 0.5, colour=GREY, seed=1, dot=0.0022):
        """Whip shading: fine stippled dots, as dense as density_fn(x, y) (0..1),
        only inside the given polygons / ellipses (cx, cy, rx, ry)."""
        mask = Image.new("L", (self.w, self.h), 0)
        dm = ImageDraw.Draw(mask)
        for poly in polys:
            dm.polygon(self.pts(poly), fill=255)
        for cx, cy, rx, ry in ellipses:
            a, b = self.p(cx - rx, cy - ry), self.p(cx + rx, cy + ry)
            dm.ellipse([a[0], a[1], b[0], b[1]], fill=255)
        m = np.asarray(mask) > 0
        rng = np.random.default_rng(seed)
        n = int(220000 * (self.w * self.h) / (2048 * 2560))
        xs, ys = rng.random(n), rng.random(n)
        r = dot * self.w
        for x, y in zip(xs, ys):
            if not m[min(self.h - 1, int(y * self.h)), min(self.w - 1, int(x * self.w))]:
                continue
            if rng.random() > density_fn(x, y):
                continue
            px, py = self.p(x, y)
            a = int(140 + 90 * rng.random())
            self.dc.ellipse([px - r, py - r, px + r, py + r], fill=colour)
            self.di.ellipse([px - r, py - r, px + r, py + r], fill=a)

    def finish(self, blur=1.2):
        col = self.col.resize((self.w // SS, self.h // SS), Image.LANCZOS)
        ink = self.ink.resize((self.w // SS, self.h // SS), Image.LANCZOS)
        # Ink spreads a little under the skin as it heals.
        ink = ink.filter(ImageFilter.GaussianBlur(blur))
        col = col.filter(ImageFilter.GaussianBlur(blur * 0.6))
        return np.asarray(col, np.float32) / 255.0, np.asarray(ink, np.float32) / 255.0


def arc(cx, cy, rx, ry, a0, a1, n=48):
    return [(cx + rx * math.cos(a), cy + ry * math.sin(a)) for a in np.linspace(a0, a1, n)]


# ---- The designs (each in its own cell: x 0..1 across, y 0..1 down) --------

def skyline(c):
    """A round badge: Shy Town's towers over the lake, the name on a ribbon."""
    cx, cy, r = 0.5, 0.44, 0.40
    c.ellipse(cx, cy, r, r * 0.8, colour=None, outline=INK, width=0.022)
    c.ellipse(cx, cy, r - 0.035, (r - 0.035) * 0.8, colour=None, outline=INK, width=0.008)
    # Towers, left to right: (x, width, height, top shape)
    towers = [(0.18, 0.06, 0.16, "flat"), (0.24, 0.05, 0.24, "flat"), (0.29, 0.06, 0.30, "step"),
              (0.355, 0.07, 0.46, "twin"), (0.43, 0.055, 0.34, "spire"), (0.49, 0.07, 0.38, "flat"),
              (0.565, 0.05, 0.28, "slope"), (0.62, 0.075, 0.42, "crown"), (0.70, 0.05, 0.25, "flat"),
              (0.75, 0.06, 0.18, "flat")]
    base = 0.62
    for x, w, h, top in towers:
        y0 = base - h * 0.8
        c.poly([(x, base), (x, y0), (x + w, y0), (x + w, base)])
        if top == "twin":  # two masts on a stepped top (our own tallest tower)
            c.poly([(x + 0.012, y0), (x + 0.012, y0 - 0.03), (x + w - 0.012, y0 - 0.03), (x + w - 0.012, y0)])
            c.line([(x + 0.02, y0 - 0.03), (x + 0.02, y0 - 0.10)], 0.006)
            c.line([(x + w - 0.02, y0 - 0.03), (x + w - 0.02, y0 - 0.085)], 0.006)
        elif top == "spire":
            c.poly([(x, y0), (x + w / 2, y0 - 0.07), (x + w, y0)])
        elif top == "step":
            c.poly([(x + 0.01, y0), (x + 0.01, y0 - 0.025), (x + w - 0.01, y0 - 0.025), (x + w - 0.01, y0)])
        elif top == "slope":
            c.poly([(x, y0), (x + w, y0 - 0.05), (x + w, y0)])
        elif top == "crown":
            c.poly([(x, y0), (x + 0.012, y0 - 0.04), (x + w / 2, y0 - 0.02), (x + w - 0.012, y0 - 0.04), (x + w, y0)])
        # Lit windows: skin left showing in a grid.
        rows = int(h * 0.8 / 0.022)
        for i in range(1, rows):
            for j in range(int(w / 0.016)):
                if (i * 7 + j * 3 + int(x * 100)) % 5 == 0:
                    continue
                wx = x + 0.008 + j * 0.016
                wy = base - i * 0.022
                if wx + 0.006 < x + w - 0.004:
                    c.erase([(wx, wy), (wx + 0.006, wy), (wx + 0.006, wy - 0.009), (wx, wy - 0.009)])
    # The lake: lines of waves under the city.
    for k in range(4):
        y = base + 0.03 + k * 0.032
        half = math.sqrt(max(0.0, 1 - ((y - cy) / (r * 0.8 - 0.04)) ** 2)) * (r - 0.06)
        xs = np.linspace(cx - half, cx + half, 40)
        c.line([(x, y + 0.006 * math.sin(x * 70 + k)) for x in xs], 0.007 - k * 0.001)
    # The moon above (shaded crescent).
    c.ellipse(0.68, 0.2, 0.045, 0.036, colour=INK)
    c.erase_ellipse(0.665, 0.195, 0.04, 0.032)
    # Ribbon with the name.
    rib = [(0.08, 0.80), (0.92, 0.80), (0.88, 0.86), (0.92, 0.92), (0.08, 0.92), (0.12, 0.86)]
    c.poly(rib, colour=RED, outline=INK, width=0.012)
    c.text(0.5, 0.86, "SHY TOWN", 0.05, colour=INK)


def anchor(c):
    """A sailor's anchor with a rope round it and a ribbon reading the lake's name."""
    sx = 0.5
    c.ellipse(sx, 0.12, 0.05, 0.04, colour=None, outline=INK, width=0.02)  # ring
    c.poly([(sx - 0.02, 0.16), (sx + 0.02, 0.16), (sx + 0.025, 0.74), (sx - 0.025, 0.74)], outline=INK, width=0.01)  # shank
    c.poly([(sx - 0.2, 0.23), (sx + 0.2, 0.23), (sx + 0.21, 0.26), (sx - 0.21, 0.26)])  # stock
    c.ellipse(sx - 0.215, 0.245, 0.018, 0.022)
    c.ellipse(sx + 0.215, 0.245, 0.018, 0.022)
    # The arms: a curve under the crown, ending in flukes.
    pts = arc(sx, 0.56, 0.27, 0.2, math.radians(15), math.radians(165), 60)
    c.line(pts, 0.04)
    for side in (-1, 1):
        tip = pts[-1] if side < 0 else pts[0]
        c.poly([(tip[0] + side * 0.05, tip[1] - 0.10), (tip[0] - side * 0.045, tip[1] - 0.005),
                (tip[0] + side * 0.03, tip[1] + 0.03)])
    c.poly([(sx - 0.04, 0.74), (sx, 0.80), (sx + 0.04, 0.74)])  # crown point
    # Grey shading down the right edge of the shank and arms.
    c.shade(polys=[[(sx, 0.17), (sx + 0.022, 0.17), (sx + 0.026, 0.73), (sx, 0.73)]],
            density_fn=lambda x, y: 0.25 + 0.6 * (x - sx) / 0.025, seed=2)
    # Rope twisting round the shank.
    ys = np.linspace(0.18, 0.7, 160)
    rope = [(sx + 0.09 * math.sin(y * 28) * (0.5 + 0.5 * math.cos(y * 5)), y) for y in ys]
    c.line(rope, 0.012, colour=BROWN)
    c.line(rope, 0.004, colour=INK)
    # Ribbon.
    rib = [(0.1, 0.84), (0.9, 0.84), (0.86, 0.89), (0.9, 0.94), (0.1, 0.94), (0.14, 0.89)]
    c.poly(rib, colour=BLUE, outline=INK, width=0.012)
    c.text(0.5, 0.89, "KASKAW", 0.048)


def rose_dagger(c):
    """A dagger through a red rose, leaves either side."""
    # Blade (down), with a fuller line and grey shading on one side.
    c.poly([(0.47, 0.30), (0.53, 0.30), (0.535, 0.82), (0.5, 0.94), (0.465, 0.82)], colour=None, outline=INK, width=0.012)
    c.line([(0.5, 0.33), (0.5, 0.84)], 0.004)
    c.shade(polys=[[(0.5, 0.31), (0.53, 0.31), (0.533, 0.82), (0.5, 0.93)]],
            density_fn=lambda x, y: 0.2 + 0.6 * (x - 0.5) / 0.033, seed=3)
    # Guard and grip.
    c.poly([(0.33, 0.27), (0.67, 0.27), (0.69, 0.305), (0.31, 0.305)], outline=INK, width=0.008)
    c.ellipse(0.32, 0.287, 0.022, 0.022)
    c.ellipse(0.68, 0.287, 0.022, 0.022)
    c.poly([(0.475, 0.08), (0.525, 0.08), (0.53, 0.27), (0.47, 0.27)], colour=BROWN, outline=INK, width=0.008)
    for k in range(7):
        y = 0.1 + k * 0.025
        c.line([(0.475, y), (0.525, y + 0.012)], 0.004)
    c.ellipse(0.5, 0.06, 0.03, 0.026)
    # Leaves.
    for side in (-1, 1):
        lx, ly = 0.5 + side * 0.2, 0.62
        leaf = [(0.5 + side * 0.07, 0.56), (lx, ly - 0.06), (lx + side * 0.08, ly + 0.02), (lx, ly + 0.03)]
        c.poly(leaf, colour=GREEN, outline=INK, width=0.008)
        c.line([(0.5 + side * 0.07, 0.56), (lx + side * 0.07, ly + 0.015)], 0.004)
    # Rose: spiralling petals, darker at the heart.
    rx, ry = 0.5, 0.5
    c.ellipse(rx, ry, 0.16, 0.13, colour=RED, outline=INK, width=0.012)
    for k, (a0, a1, rr) in enumerate([(200, 340, 0.13), (20, 170, 0.12), (230, 400, 0.09), (60, 200, 0.07),
                                      (250, 420, 0.045), (90, 260, 0.03)]):
        pts = arc(rx + 0.008 * (k % 2), ry - 0.01, rr, rr * 0.8, math.radians(a0), math.radians(a1), 40)
        c.line(pts, 0.008)
    c.ellipse(rx, ry - 0.01, 0.03, 0.022, colour=DEEP_RED)
    c.shade(ellipses=[(rx, ry, 0.15, 0.12)], density_fn=lambda x, y: max(0.0, (y - ry) / 0.12) * 0.8,
            colour=DEEP_RED, seed=4)


def skull_dice(c):
    """A grinning skull with a pair of dice showing a lucky seven."""
    # Cranium and cheekbones.
    c.ellipse(0.5, 0.3, 0.24, 0.22, colour=None, outline=INK, width=0.014)
    c.poly([(0.33, 0.38), (0.67, 0.38), (0.63, 0.55), (0.37, 0.55)], colour=None, outline=INK, width=0.014)
    c.erase([(0.34, 0.37), (0.66, 0.37), (0.625, 0.54), (0.375, 0.54)])
    c.erase_ellipse(0.5, 0.3, 0.226, 0.206)
    # Eye sockets, nose.
    for side in (-1, 1):
        c.ellipse(0.5 + side * 0.1, 0.36, 0.075, 0.065)
    c.poly([(0.5, 0.42), (0.47, 0.48), (0.53, 0.48)])
    # Teeth.
    c.line([(0.38, 0.53), (0.62, 0.53)], 0.008)
    for k in range(7):
        x = 0.4 + k * 0.033
        c.line([(x, 0.5), (x, 0.56)], 0.006)
    # Shading on the temples and under the cheeks.
    c.shade(ellipses=[(0.5, 0.3, 0.22, 0.2)], density_fn=lambda x, y: max(0.0, abs(x - 0.5) - 0.11) * 7.0, seed=5)
    c.shade(polys=[[(0.35, 0.4), (0.65, 0.4), (0.62, 0.5), (0.38, 0.5)]],
            density_fn=lambda x, y: max(0.0, abs(x - 0.5) - 0.08) * 5.0, seed=12)
    # Cracks.
    c.line([(0.56, 0.1), (0.58, 0.16), (0.555, 0.2), (0.575, 0.24)], 0.005)
    # Two dice, drawn as cubes.

    def die(x, y, s, top_pips, face_pips, tilt):
        a = (x, y)
        b = (x + s, y + tilt)
        d = (x, y + s)
        e = (x + s, y + s + tilt)
        t1 = (x + s * 0.45, y - s * 0.35)
        t2 = (x + s * 1.45, y - s * 0.35 + tilt)
        side = [(x + s, y + tilt), t2, (x + s * 1.45, y + s * 0.65 + tilt), (x + s, y + s + tilt)]
        c.poly([a, b, e, d], colour=None, outline=INK, width=0.01)
        c.poly([a, t1, t2, b], colour=None, outline=INK, width=0.01)
        c.poly(side, colour=GREY, ink=120, outline=INK, width=0.01)
        for (u, v) in face_pips:
            c.ellipse(x + u * s, y + v * s + tilt * u, s * 0.09, s * 0.09, colour=RED)
        for (u, v) in top_pips:
            c.ellipse(x + s * 0.45 * (1 - v) + u * s, y - s * 0.35 * (1 - v) + tilt * u, s * 0.07, s * 0.05)

    die(0.2, 0.68, 0.16, [(0.5, 0.5)], [(0.25, 0.25), (0.75, 0.25), (0.25, 0.5), (0.75, 0.5), (0.25, 0.75), (0.75, 0.75)], 0.02)
    die(0.56, 0.7, 0.15, [(0.3, 0.3), (0.7, 0.7)], [(0.5, 0.5)], -0.02)


def mom_heart(c):
    """The old classic: a red heart with a ribbon across it."""
    pts = []
    for t in np.linspace(0, 2 * math.pi, 200):
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((0.5 + x * 0.024, 0.42 - y * 0.024))
    c.poly(pts, colour=RED, outline=INK, width=0.016)
    # Shine (skin left bare) and shading at the bottom.
    c.erase(arc(0.36, 0.3, 0.06, 0.04, math.radians(200), math.radians(300), 12) +
            arc(0.36, 0.3, 0.045, 0.028, math.radians(300), math.radians(200), 12))
    c.shade(polys=[pts], density_fn=lambda x, y: min(1.0, max(0.0, y - 0.55) * 3.2), colour=DEEP_RED, seed=6)
    # Banner.
    rib = [(0.04, 0.44), (0.96, 0.44), (0.9, 0.51), (0.96, 0.58), (0.04, 0.58), (0.1, 0.51)]
    c.poly(rib, colour=YELLOW, outline=INK, width=0.012)
    c.text(0.5, 0.51, "MOM", 0.085)
    # Little flourishes.
    for side in (-1, 1):
        c.line(arc(0.5 + side * 0.2, 0.85, 0.06, 0.04, 0, math.pi * 1.5, 30), 0.006)


def koi(c):
    """A koi swimming up through curling waves, orange and black."""
    ts = np.linspace(0, 1, 90)
    spine = [(0.5 + 0.09 * math.sin(t * 4.0 + 0.6) - 0.05 * t, 0.1 + t * 0.6) for t in ts]

    def half(t):  # body half-width: round head, full belly, a slim wrist before the tail
        return 0.012 + 0.115 * math.sin(min(1.0, t * 1.25 + 0.08) * math.pi) ** 0.7 * (1 - 0.6 * max(0.0, t - 0.6) / 0.4)
    left, right, nrm = [], [], []
    for i, (x, y) in enumerate(spine):
        a, b = spine[max(0, i - 1)], spine[min(len(spine) - 1, i + 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy) or 1
        nx, ny = -dy / ln, dx / ln
        nrm.append((nx, ny))
        w = half(ts[i])
        left.append((x + nx * w, y + ny * w))
        right.append((x - nx * w, y - ny * w))
    # Tail: a flowing two-lobed fan off the wrist.
    tx, ty = spine[-1]
    tail = [(tx - 0.02, ty - 0.01), (tx - 0.17, ty + 0.12), (tx - 0.12, ty + 0.2), (tx - 0.03, ty + 0.12),
            (tx + 0.02, ty + 0.21), (tx + 0.12, ty + 0.2), (tx + 0.04, ty - 0.01)]
    c.poly(tail, colour=ORANGE, outline=INK, width=0.009)
    for k in range(5):
        c.line([(tx, ty), (tx - 0.13 + k * 0.06, ty + 0.17 + 0.02 * math.sin(k))], 0.0035)
    # Side fins and the long back fin.
    for i, side in ((18, 1), (18, -1), (44, 1), (44, -1)):
        x, y = spine[i]
        nx, ny = nrm[i]
        w = half(ts[i])
        base = (x + side * nx * w * 0.9, y + side * ny * w * 0.9)
        c.poly([base, (base[0] + side * nx * 0.09, base[1] + 0.05), (base[0] + side * nx * 0.05, base[1] + 0.1),
                (x + side * nx * w * 0.6, y + 0.05)], colour=ORANGE, outline=INK, width=0.007)
    body = left + right[::-1]
    c.poly(body, colour=ORANGE, outline=INK, width=0.011)
    # Scales: rows of little arcs, tighter toward the tail.
    for i in range(12, 76, 4):
        x, y = spine[i]
        w = half(ts[i])
        for k in range(-2, 3):
            off = k * w * 0.38
            sx_, sy_ = x + nrm[i][0] * off, y + nrm[i][1] * off
            r = 0.018 * (1.2 - ts[i] * 0.6)
            c.line(arc(sx_, sy_, r, r * 0.75, math.radians(15), math.radians(165), 10), 0.003)
    # Black patches (the kohaku-black pattern) and belly shading.
    for i, side in ((26, 1), (40, -1), (58, 1)):
        x, y = spine[i]
        c.ellipse(x + side * 0.03, y, 0.035, 0.045, colour=INK, ink=235)
    c.shade(polys=[left[5:80] + [spine[80], spine[5]]], density_fn=lambda x, y: 0.55, colour=(150, 60, 30), seed=7)
    # Head: eye, gill line, whiskers.
    hx, hy = spine[3]
    c.ellipse(hx - 0.035, hy + 0.02, 0.012, 0.012)
    c.line(arc(hx, hy + 0.03, 0.08, 0.05, math.radians(20), math.radians(160), 20), 0.004)
    for side in (-1, 1):
        c.line([(hx + side * 0.02, hy - 0.01), (hx + side * 0.06, hy - 0.06), (hx + side * 0.05, hy - 0.09)], 0.004)
    # Waves: curls with a pale blue wash in their hollows.
    for x0, y0, s in ((0.2, 0.86, 1.6), (0.8, 0.88, 1.3), (0.2, 0.24, 1.2), (0.8, 0.14, 1.4)):
        curl = [(x0 + s * 0.09 * math.cos(a) * (1 - a / 14), y0 + s * 0.06 * math.sin(a) * (1 - a / 14))
                for a in np.linspace(0, 4.5 * math.pi / 2, 50)]
        c.poly([(x0 - s * 0.12, y0 + s * 0.05)] + curl, colour=BLUE, ink=150)
        c.line(curl, 0.008)
        c.line([(x0 - s * 0.14, y0 + s * 0.06), (x0 + s * 0.12, y0 + s * 0.06)], 0.006)


def bear(c):
    """A bear cub's head, a nod to the city's ball club (our own, the Ivies)."""
    c.ellipse(0.27, 0.2, 0.1, 0.1, colour=BROWN, outline=INK, width=0.012)  # ears
    c.ellipse(0.73, 0.2, 0.1, 0.1, colour=BROWN, outline=INK, width=0.012)
    c.ellipse(0.27, 0.21, 0.05, 0.05, colour=DEEP_RED, ink=220)
    c.ellipse(0.73, 0.21, 0.05, 0.05, colour=DEEP_RED, ink=220)
    c.ellipse(0.5, 0.45, 0.3, 0.28, colour=BROWN, outline=INK, width=0.014)  # head
    c.ellipse(0.5, 0.56, 0.14, 0.11, colour=YELLOW, ink=200, outline=INK, width=0.01)  # muzzle
    c.poly([(0.44, 0.5), (0.56, 0.5), (0.5, 0.56)])  # nose
    c.line([(0.5, 0.56), (0.5, 0.6), (0.46, 0.63)], 0.007)
    c.line([(0.5, 0.6), (0.54, 0.63)], 0.007)
    for side in (-1, 1):
        c.ellipse(0.5 + side * 0.12, 0.4, 0.035, 0.04)
        c.erase_ellipse(0.5 + side * 0.12 - 0.01, 0.39, 0.01, 0.012)
        c.line([(0.5 + side * 0.07, 0.33), (0.5 + side * 0.17, 0.32)], 0.01)  # brows
    c.shade(ellipses=[(0.5, 0.45, 0.29, 0.27)], density_fn=lambda x, y: max(0.0, abs(x - 0.5) - 0.16) * 4.5, seed=8)
    # A ball club's banner underneath.
    rib = [(0.12, 0.8), (0.88, 0.8), (0.84, 0.86), (0.88, 0.92), (0.12, 0.92), (0.16, 0.86)]
    c.poly(rib, colour=BLUE, outline=INK, width=0.012)
    c.text(0.5, 0.86, "IVIES", 0.055)


def star(c):
    """A red six-pointed star between two pale blue bars (the city flag's star)."""
    cx, cy = 0.5, 0.5
    pts = []
    for k in range(12):
        r = 0.3 if k % 2 == 0 else 0.13
        a = -math.pi / 2 + k * math.pi / 6
        pts.append((cx + r * math.cos(a) * 1.25, cy + r * math.sin(a)))  # cells are 4:5, so this is round on skin
    c.poly(pts, colour=RED, outline=INK, width=0.014)
    # Bevel lines from the middle to each point.
    for k in range(0, 12, 2):
        c.line([(cx, cy), pts[k]], 0.004)
    # Every other facet in shadow (the star cut like a gem).
    for k in range(0, 12, 2):
        c.shade(polys=[[(cx, cy), pts[k], pts[(k + 1) % 12]]], density_fn=lambda x, y: 0.75, colour=DEEP_RED, seed=9 + k)
    for y in (0.12, 0.88):
        c.poly([(0.06, y - 0.03), (0.94, y - 0.03), (0.94, y + 0.03), (0.06, y + 0.03)], colour=BLUE, ink=230,
               outline=INK, width=0.008)


def band(width, height):
    """Barbed wire: two strands twisted round each other, with a barb every
    ~quarter period (two short wires wound on, ends cut at an angle)."""
    c = Canvas(width, height)
    period = BAND_PERIOD / width
    xs = np.linspace(0, 1, 1600)
    twist = 9  # twists per period
    for phase in (0.0, math.pi):
        pts = [(x, 0.5 + 0.075 * math.sin(x / period * 2 * math.pi * twist + phase)) for x in xs]
        c.line(pts, 0.011)  # ~2.5 mm on the skin
    for k in range(int(4 / period)):
        x = (k + 0.5) * period / 4
        c.ellipse(x, 0.5, 0.009, 0.13, colour=INK)
        for dx, dy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
            c.line([(x, 0.5), (x + dx * 0.02, 0.5 + dy * 0.3), (x + dx * 0.026, 0.5 + dy * 0.36)], 0.0075)
    return c



# ---- Flash pages 2-4 (LB3): twelve cells and four knuckle words a page ------
#
# Same 512 x 640 cells (four across, three down, rows 0-1919), then a strip
# of four 512 x 128 knuckle words along the bottom (rows 1920-2047). The
# designs are classic tattoo-shop flash drawn our own way, plus Shy Town's own.

SCRIPT_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"
SANS_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
SKIN_PINK = (176, 96, 92)


def heart_pts(cx, cy, s, n=160):
    pts = []
    for t in np.linspace(0, 2 * math.pi, n):
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((cx + x * s, cy - y * s * 1.0))
    return pts


def flame(c, x, y, h, w, colour=RED, seed=0):
    """A licking flame, tip up, base at (x, y)."""
    rng = np.random.default_rng(seed)
    lean = (rng.random() - 0.5) * w
    pts = [(x - w / 2, y), (x - w * 0.45, y - h * 0.35), (x - w * 0.1 + lean * 0.5, y - h * 0.6),
           (x + lean, y - h), (x + w * 0.2 + lean * 0.4, y - h * 0.55), (x + w * 0.45, y - h * 0.3), (x + w / 2, y)]
    c.poly(pts, colour=colour, outline=INK, width=0.008)
    c.poly([(x - w * 0.2, y), (x - w * 0.12, y - h * 0.3), (x + lean * 0.4, y - h * 0.55),
            (x + w * 0.15, y - h * 0.25), (x + w * 0.2, y)], colour=YELLOW, ink=230)


def swallow(c):
    """A traditional swallow in flight: navy back, red breast, forked tail."""
    body = [(0.30, 0.52), (0.42, 0.44), (0.58, 0.42), (0.70, 0.46), (0.74, 0.52), (0.66, 0.58), (0.50, 0.62), (0.36, 0.60)]
    wing_up = [(0.44, 0.46), (0.30, 0.22), (0.18, 0.12), (0.30, 0.14), (0.46, 0.24), (0.58, 0.42)]
    wing_dn = [(0.48, 0.58), (0.40, 0.76), (0.26, 0.90), (0.40, 0.86), (0.58, 0.72), (0.62, 0.56)]
    tail = [(0.34, 0.55), (0.10, 0.40), (0.20, 0.52), (0.06, 0.56), (0.30, 0.60)]
    for poly in (wing_up, wing_dn, tail):
        c.poly(poly, colour=BLUE, outline=INK, width=0.012)
    c.poly(body, colour=BLUE, outline=INK, width=0.014)
    c.poly([(0.52, 0.56), (0.62, 0.52), (0.72, 0.52), (0.66, 0.58), (0.52, 0.61)], colour=RED, outline=INK, width=0.008)
    c.poly([(0.73, 0.50), (0.82, 0.52), (0.73, 0.54)])  # beak
    c.ellipse(0.66, 0.48, 0.016, 0.013)
    for k in range(4):  # feather lines
        c.line([(0.34 + k * 0.03, 0.2 + k * 0.04), (0.46 + k * 0.02, 0.38)], 0.004)
        c.line([(0.44 + k * 0.03, 0.82 - k * 0.04), (0.54 + k * 0.01, 0.64)], 0.004)
    c.shade(polys=[wing_up, wing_dn], density_fn=lambda x, y: 0.35, seed=21)


def panther(c):
    """A snarling panther's head, the old-school way: black with blue shine."""
    head = [(0.22, 0.30), (0.30, 0.16), (0.40, 0.22), (0.60, 0.22), (0.70, 0.16), (0.78, 0.30), (0.80, 0.50),
            (0.70, 0.70), (0.60, 0.80), (0.40, 0.80), (0.30, 0.70), (0.20, 0.50)]
    c.poly(head, colour=INK, outline=INK, width=0.012)
    for side in (-1, 1):  # ears' inside, eyes, shine
        c.poly([(0.5 + side * 0.24, 0.27), (0.5 + side * 0.2, 0.2), (0.5 + side * 0.14, 0.26)], colour=SKIN_PINK, ink=200)
        c.poly([(0.5 + side * 0.06, 0.40), (0.5 + side * 0.18, 0.36), (0.5 + side * 0.16, 0.43)], colour=YELLOW)
        c.ellipse(0.5 + side * 0.12, 0.40, 0.01, 0.018)
        c.line([(0.5 + side * 0.24, 0.48), (0.5 + side * 0.14, 0.56)], 0.008, colour=BLUE)
    # Open mouth: red, white fangs (skin), tongue.
    mouth = [(0.36, 0.62), (0.64, 0.62), (0.60, 0.76), (0.40, 0.76)]
    c.poly(mouth, colour=DEEP_RED)
    c.ellipse(0.5, 0.72, 0.06, 0.03, colour=RED)
    for x in (0.39, 0.61):
        c.erase([(x - 0.025, 0.62), (x + 0.025, 0.62), (x, 0.72)])
        c.erase([(x - 0.02, 0.76), (x + 0.02, 0.76), (x, 0.69)])
    c.poly([(0.46, 0.52), (0.54, 0.52), (0.5, 0.57)], colour=SKIN_PINK, ink=200)  # nose
    c.line([(0.5, 0.57), (0.5, 0.62)], 0.006, colour=BLUE)
    for side in (-1, 1):  # whisker dots
        for k in range(3):
            c.erase_ellipse(0.5 + side * (0.08 + k * 0.03), 0.58 + (k % 2) * 0.02, 0.006, 0.005)


def eagle(c):
    """An eagle, wings spread, gripping a banner."""
    for side in (-1, 1):
        wing = [(0.5, 0.40)]
        for k in range(7):
            x = 0.5 + side * (0.08 + k * 0.055)
            wing += [(x, 0.18 + k * 0.025 - (0.03 if k % 2 else 0)), (x + side * 0.02, 0.30 + k * 0.035)]
        wing += [(0.5 + side * 0.44, 0.56), (0.5 + side * 0.12, 0.54)]
        c.poly(wing, colour=BROWN, outline=INK, width=0.01)
        for k in range(6):
            x = 0.5 + side * (0.1 + k * 0.055)
            c.line([(x, 0.26 + k * 0.02), (x + side * 0.04, 0.48)], 0.004)
        c.shade(polys=[wing], density_fn=lambda x, y: max(0.0, y - 0.3) * 1.6, seed=30 + side)
    c.ellipse(0.5, 0.48, 0.09, 0.14, colour=BROWN, outline=INK, width=0.012)
    c.ellipse(0.5, 0.28, 0.06, 0.07, colour=None, outline=INK, width=0.01)  # white head
    c.poly([(0.52, 0.28), (0.6, 0.3), (0.53, 0.34)], colour=YELLOW, outline=INK, width=0.006)
    c.ellipse(0.51, 0.26, 0.01, 0.009)
    c.poly([(0.42, 0.62), (0.58, 0.62), (0.62, 0.74), (0.38, 0.74)], colour=BROWN, outline=INK, width=0.01)  # tail
    for x in (0.44, 0.56):
        c.line([(x, 0.6), (x, 0.7)], 0.012, colour=YELLOW)
    rib = [(0.08, 0.76), (0.92, 0.76), (0.86, 0.82), (0.92, 0.88), (0.08, 0.88), (0.14, 0.82)]
    c.poly(rib, colour=RED, outline=INK, width=0.012)
    c.text(0.5, 0.82, "FREE BIRD", 0.045)


def snake(c):
    """A green snake coiled in an S, fangs out."""
    ts = np.linspace(0, 1, 140)
    spine = [(0.5 + 0.26 * math.sin(t * 2.6 * math.pi) * (1 - 0.3 * t), 0.86 - t * 0.66) for t in ts]
    left, right = [], []
    for i, (x, y) in enumerate(spine):
        a, b = spine[max(0, i - 1)], spine[min(len(spine) - 1, i + 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy) or 1
        nx, ny = -dy / ln, dx / ln
        w = 0.012 + 0.04 * math.sin(min(1.0, ts[i] * 1.1) * math.pi * 0.9)
        left.append((x + nx * w, y + ny * w))
        right.append((x - nx * w, y - ny * w))
    c.poly(left + right[::-1], colour=GREEN, outline=INK, width=0.01)
    for i in range(6, 128, 6):  # belly bands
        c.line([left[i], right[i]], 0.004)
    c.shade(polys=[left + right[::-1]], density_fn=lambda x, y: 0.3, seed=33)
    hx, hy = spine[-1]
    c.ellipse(hx, hy - 0.04, 0.07, 0.06, colour=GREEN, outline=INK, width=0.01)
    c.ellipse(hx - 0.025, hy - 0.06, 0.012, 0.012, colour=YELLOW)
    c.ellipse(hx + 0.025, hy - 0.06, 0.012, 0.012, colour=YELLOW)
    c.poly([(hx - 0.03, hy - 0.0), (hx + 0.03, hy - 0.0), (hx, hy + 0.07)], colour=DEEP_RED)
    c.line([(hx, hy + 0.06), (hx - 0.02, hy + 0.1)], 0.004, colour=RED)
    c.line([(hx, hy + 0.06), (hx + 0.02, hy + 0.1)], 0.004, colour=RED)


def horseshoe(c):
    """A lucky horseshoe, open end up, with stars."""
    outer = arc(0.5, 0.48, 0.3, 0.32, math.radians(-30), math.radians(210), 80)
    inner = arc(0.5, 0.48, 0.19, 0.21, math.radians(210), math.radians(-30), 80)
    shoe = outer + inner
    c.poly(shoe, colour=GREY, ink=200, outline=INK, width=0.014)
    c.shade(polys=[shoe], density_fn=lambda x, y: 0.2 + 0.6 * max(0.0, y - 0.45), seed=40)
    for k in range(7):  # nail holes
        a = math.radians(-15 + k * 35)
        c.erase_ellipse(0.5 + 0.245 * math.cos(a), 0.48 + 0.265 * math.sin(a), 0.014, 0.012)
    for x, y, r in ((0.5, 0.2, 0.06), (0.32, 0.14, 0.035), (0.68, 0.14, 0.035)):
        pts = []
        for k in range(10):
            rr = r if k % 2 == 0 else r * 0.42
            a = -math.pi / 2 + k * math.pi / 5
            pts.append((x + rr * math.cos(a), y + rr * math.sin(a) * 0.8))
        c.poly(pts, colour=YELLOW, outline=INK, width=0.008)
    rib = [(0.14, 0.86), (0.86, 0.86), (0.82, 0.9), (0.86, 0.94), (0.14, 0.94), (0.18, 0.9)]
    c.poly(rib, colour=GREEN, outline=INK, width=0.01)
    c.text(0.5, 0.9, "LUCKY", 0.04)


def flaming_heart(c):
    """A heart in flames, wrapped in thorns."""
    for k, x in enumerate((0.34, 0.42, 0.5, 0.58, 0.66)):
        flame(c, x, 0.36, 0.18 + 0.06 * (k % 2), 0.12, seed=k)
    pts = heart_pts(0.5, 0.52, 0.018)
    c.poly(pts, colour=RED, outline=INK, width=0.016)
    c.shade(polys=[pts], density_fn=lambda x, y: min(1.0, max(0.0, y - 0.55) * 3.0), colour=DEEP_RED, seed=41)
    c.erase(arc(0.4, 0.44, 0.04, 0.03, math.radians(200), math.radians(320), 10) +
            arc(0.4, 0.44, 0.028, 0.018, math.radians(320), math.radians(200), 10))
    xs = np.linspace(0.18, 0.82, 120)
    c.line([(x, 0.56 + 0.03 * math.sin(x * 40)) for x in xs], 0.01, colour=GREEN)
    for k in range(10):
        x = 0.2 + k * 0.065
        y = 0.56 + 0.03 * math.sin(x * 40)
        c.poly([(x, y - 0.01), (x + 0.02, y - 0.04), (x + 0.012, y)])


def lighthouse(c):
    """A striped lighthouse on rocks, its beam across the lake."""
    tower = [(0.42, 0.78), (0.46, 0.30), (0.54, 0.30), (0.58, 0.78)]
    c.poly(tower, colour=None, outline=INK, width=0.012)
    for k in range(4):
        y0 = 0.36 + k * 0.11
        f0, f1 = (y0 - 0.30) / 0.48, (y0 + 0.055 - 0.30) / 0.48
        c.poly([(0.46 - 0.04 * f0, y0), (0.54 + 0.04 * f0, y0), (0.54 + 0.04 * f1, y0 + 0.055), (0.46 - 0.04 * f1, y0 + 0.055)], colour=RED)
    c.poly([(0.44, 0.30), (0.56, 0.30), (0.56, 0.22), (0.44, 0.22)], colour=YELLOW, outline=INK, width=0.008)
    c.poly([(0.43, 0.22), (0.5, 0.15), (0.57, 0.22)])
    for side in (-1, 1):  # beams
        c.poly([(0.5, 0.26), (0.5 + side * 0.46, 0.12), (0.5 + side * 0.46, 0.34)], colour=YELLOW, ink=110)
    c.poly([(0.2, 0.84), (0.32, 0.74), (0.44, 0.78), (0.6, 0.76), (0.72, 0.8), (0.82, 0.84)], colour=GREY, ink=210)
    for k in range(3):
        y = 0.86 + k * 0.035
        xs = np.linspace(0.12, 0.88, 40)
        c.line([(x, y + 0.008 * math.sin(x * 60 + k)) for x in xs], 0.006, colour=BLUE)


def nautical_star(c):
    """The sailor's five-point star, half its facets dark."""
    cx, cy = 0.5, 0.5
    outer, inner = [], []
    for k in range(5):
        a = -math.pi / 2 + k * 2 * math.pi / 5
        outer.append((cx + 0.36 * math.cos(a), cy + 0.29 * math.sin(a) * 1.0))
        b = a + math.pi / 5
        inner.append((cx + 0.15 * math.cos(b), cy + 0.12 * math.sin(b)))
    for k in range(5):
        o, i0, i1 = outer[k], inner[k - 1], inner[k]
        c.poly([(cx, cy), i0, o], colour=INK)
        c.poly([(cx, cy), o, i1], colour=RED, outline=INK, width=0.006)
    star = []
    for k in range(5):
        star += [outer[k], inner[k]]
    c.poly(star, colour=None, outline=INK, width=0.012)


def hourglass(c):
    """An hourglass with wings: time flies."""
    frame = [(0.36, 0.18), (0.64, 0.18), (0.64, 0.22), (0.36, 0.22)]
    c.poly(frame, colour=BROWN, outline=INK, width=0.008)
    c.poly([(0.36, 0.78), (0.64, 0.78), (0.64, 0.82), (0.36, 0.82)], colour=BROWN, outline=INK, width=0.008)
    glass = [(0.39, 0.22), (0.61, 0.22), (0.52, 0.5), (0.61, 0.78), (0.39, 0.78), (0.48, 0.5)]
    c.poly(glass, colour=None, outline=INK, width=0.01)
    c.poly([(0.44, 0.38), (0.56, 0.38), (0.505, 0.49), (0.495, 0.49)], colour=YELLOW)
    c.poly([(0.42, 0.78), (0.5, 0.64), (0.58, 0.78)], colour=YELLOW)
    c.line([(0.5, 0.49), (0.5, 0.66)], 0.004, colour=YELLOW)
    for x in (0.37, 0.63):
        c.line([(x, 0.22), (x, 0.78)], 0.012, colour=BROWN)
    for side in (-1, 1):
        for k in range(5):
            y = 0.36 + k * 0.05
            c.poly([(0.5 + side * 0.14, y), (0.5 + side * (0.42 - k * 0.04), y - 0.08 + k * 0.01),
                    (0.5 + side * (0.36 - k * 0.04), y + 0.03)], colour=GREY, ink=150, outline=INK, width=0.005)


def spider_web(c):
    """A spider web spun from one corner (made to sit over a joint)."""
    cx, cy = 0.5, 0.52
    spokes = 10
    for k in range(spokes):
        a = k * 2 * math.pi / spokes
        c.line([(cx, cy), (cx + 0.46 * math.cos(a), cy + 0.4 * math.sin(a))], 0.005)
    for r in (0.07, 0.15, 0.24, 0.34, 0.44):
        pts = []
        for k in range(spokes + 1):
            a0, a1 = k * 2 * math.pi / spokes, (k + 1) * 2 * math.pi / spokes
            for t in np.linspace(0, 1, 8)[:-1]:
                a = a0 + (a1 - a0) * t
                sag = 1 - 0.12 * math.sin(t * math.pi)
                pts.append((cx + r * sag * math.cos(a), cy + r * 0.87 * sag * math.sin(a)))
        c.line(pts, 0.004)
    # The spider, dropping on a thread.
    c.line([(0.72, 0.2), (0.72, 0.08)], 0.003)
    c.ellipse(0.72, 0.22, 0.02, 0.02)
    c.ellipse(0.72, 0.25, 0.026, 0.028)
    for side in (-1, 1):
        for k in range(4):
            y = 0.21 + k * 0.014
            c.line([(0.72, y), (0.72 + side * 0.05, y - 0.02 + k * 0.008), (0.72 + side * 0.065, y + 0.02)], 0.004)


def el_train(c):
    """Shy Town's El: a train car on the elevated track, a bridge girder under it."""
    c.poly([(0.08, 0.30), (0.92, 0.30), (0.92, 0.58), (0.08, 0.58)], colour=GREY, ink=150, outline=INK, width=0.012)
    c.poly([(0.06, 0.26), (0.94, 0.26), (0.92, 0.30), (0.08, 0.30)], colour=INK)
    c.shade(polys=[[(0.08, 0.3), (0.92, 0.3), (0.92, 0.48), (0.08, 0.48)]], density_fn=lambda x, y: 0.15, seed=50)
    for k in range(5):
        x = 0.12 + k * 0.16
        c.erase([(x, 0.34), (x + 0.12, 0.34), (x + 0.12, 0.44), (x, 0.44)])
    c.poly([(0.08, 0.48), (0.92, 0.48), (0.92, 0.51), (0.08, 0.51)], colour=RED)
    c.text(0.5, 0.545, "LAKE ST", 0.03, colour=INK)
    for x in (0.2, 0.32, 0.68, 0.8):
        c.ellipse(x, 0.6, 0.03, 0.025)
    c.poly([(0.0, 0.62), (1.0, 0.62), (1.0, 0.66), (0.0, 0.66)])
    c.poly([(0.0, 0.76), (1.0, 0.76), (1.0, 0.79), (0.0, 0.79)])
    for k in range(9):
        x = k * 0.125
        c.line([(x, 0.66), (x + 0.0625, 0.76), (x + 0.125, 0.66)], 0.006)
    for x in (0.18, 0.82):
        c.poly([(x - 0.025, 0.79), (x + 0.025, 0.79), (x + 0.03, 0.95), (x - 0.03, 0.95)], colour=INK)


def great_wave(c):
    """A cresting lake wave in the Japanese style, claws of foam."""
    base = [(0.05, 0.9), (0.95, 0.9), (0.95, 0.7)]
    crest = [(0.95, 0.7), (0.8, 0.5), (0.62, 0.3), (0.42, 0.2), (0.26, 0.22), (0.16, 0.32), (0.18, 0.42),
             (0.28, 0.42), (0.3, 0.34), (0.38, 0.36), (0.36, 0.48), (0.24, 0.6), (0.12, 0.74), (0.05, 0.9)]
    c.poly(base + crest, colour=BLUE, outline=INK, width=0.014)
    c.shade(polys=[base + crest], density_fn=lambda x, y: 0.2 + 0.5 * max(0.0, 0.9 - y), colour=(30, 56, 96), seed=51)
    for k in range(5):  # foam claws on the lip
        x, y = 0.2 + k * 0.05, 0.22 + abs(k - 2) * 0.02
        c.erase_ellipse(x, y, 0.018, 0.014)
        c.ellipse(x, y, 0.018, 0.014, colour=None, outline=INK, width=0.004)
    for k in range(6):  # inner lines
        pts = arc(0.6 - k * 0.02, 0.72, 0.36 - k * 0.04, 0.4 - k * 0.04, math.radians(200), math.radians(290), 24)
        c.line(pts, 0.004)
    for x, y in ((0.7, 0.16), (0.8, 0.24), (0.86, 0.12)):  # spray
        c.ellipse(x, y, 0.012, 0.01, colour=None, outline=INK, width=0.004)


def peony(c):
    """A full peony, Japanese style: layered petals, red with dark hearts."""
    cx, cy = 0.5, 0.48
    for ring, (r, n, col) in enumerate(((0.32, 9, RED), (0.24, 8, RED), (0.16, 7, (190, 70, 80)), (0.08, 5, DEEP_RED))):
        for k in range(n):
            a = k * 2 * math.pi / n + ring * 0.4
            px, py = cx + r * 0.7 * math.cos(a), cy + r * 0.56 * math.sin(a)
            pet = arc(px, py, r * 0.45, r * 0.4, a - 2.2, a + 2.2, 24) + [(cx, cy)]
            c.poly(pet, colour=col, outline=INK, width=0.007)
    c.shade(ellipses=[(cx, cy, 0.3, 0.25)], density_fn=lambda x, y: max(0.0, 0.6 - math.hypot(x - cx, (y - cy) * 1.25) * 2.2),
            colour=DEEP_RED, seed=52)
    for side in (-1, 1):
        leaf = [(cx + side * 0.18, cy + 0.2), (cx + side * 0.38, cy + 0.3), (cx + side * 0.42, cy + 0.42),
                (cx + side * 0.26, cy + 0.36)]
        c.poly(leaf, colour=GREEN, outline=INK, width=0.007)
        c.line([(cx + side * 0.2, cy + 0.22), (cx + side * 0.38, cy + 0.38)], 0.004)
    for k in range(4):  # wind bars behind (black)
        y = 0.86 + k * 0.025
        c.line([(0.1 + k * 0.05, y), (0.9 - k * 0.05, y)], 0.008)


def cherry_branch(c):
    """A cherry blossom branch, petals falling."""
    branch = [(0.12, 0.9), (0.28, 0.74), (0.36, 0.6), (0.5, 0.48), (0.62, 0.32), (0.8, 0.12)]
    c.line(branch, 0.03, colour=BROWN)
    c.line([(0.36, 0.6), (0.2, 0.46), (0.14, 0.34)], 0.016, colour=BROWN)
    c.line([(0.5, 0.48), (0.72, 0.5), (0.86, 0.44)], 0.014, colour=BROWN)
    rng = np.random.default_rng(53)
    for (x, y) in ((0.2, 0.44), (0.15, 0.32), (0.38, 0.56), (0.55, 0.42), (0.66, 0.3), (0.76, 0.48), (0.84, 0.42),
                   (0.76, 0.16), (0.3, 0.72), (0.6, 0.36)):
        for k in range(5):
            a = k * 2 * math.pi / 5 + rng.random()
            c.ellipse(x + 0.028 * math.cos(a), y + 0.022 * math.sin(a), 0.022, 0.018, colour=(214, 140, 150), ink=220,
                      outline=INK, width=0.003)
        c.ellipse(x, y, 0.008, 0.007, colour=DEEP_RED)
    for k in range(6):
        x, y = 0.3 + rng.random() * 0.5, 0.7 + rng.random() * 0.25
        c.ellipse(x, y, 0.014, 0.01, colour=(214, 140, 150), ink=200, outline=INK, width=0.003)


def mandala(c):
    """A dotwork mandala: rings of petals, all black."""
    cx, cy = 0.5, 0.5
    for ring, (r, n) in enumerate(((0.06, 8), (0.13, 12), (0.21, 16), (0.3, 20), (0.38, 24))):
        for k in range(n):
            a = k * 2 * math.pi / n + (math.pi / n if ring % 2 else 0)
            tip = (cx + r * math.cos(a), cy + r * 0.8 * math.sin(a))
            w = math.pi / n * 0.9
            r0 = r - 0.07 if ring else 0.0
            pts = [(cx + r0 * math.cos(a - w), cy + r0 * 0.8 * math.sin(a - w)), tip,
                   (cx + r0 * math.cos(a + w), cy + r0 * 0.8 * math.sin(a + w))]
            c.poly(pts, colour=None, outline=INK, width=0.005)
            if ring % 2 == 0:
                c.ellipse(tip[0], tip[1], 0.008, 0.0065)
    c.ellipse(cx, cy, 0.03, 0.024)
    c.shade(ellipses=[(cx, cy, 0.38, 0.3)], density_fn=lambda x, y: 0.35 * (0.5 + 0.5 * math.cos(math.hypot(x - cx, (y - cy) * 1.25) * 60)),
            seed=54, dot=0.003)


def peaks(c):
    """Blackwork geometry: Kaskaw's mountains in a triangle, a sun over them."""
    tri = [(0.5, 0.1), (0.9, 0.82), (0.1, 0.82)]
    c.poly(tri, colour=None, outline=INK, width=0.014)
    c.ellipse(0.5, 0.42, 0.1, 0.08, colour=None, outline=INK, width=0.008)
    for k in range(8):
        a = k * math.pi / 4
        c.line([(0.5 + 0.13 * math.cos(a), 0.42 + 0.1 * math.sin(a)), (0.5 + 0.17 * math.cos(a), 0.42 + 0.13 * math.sin(a))], 0.006)
    mtn = [(0.16, 0.78), (0.32, 0.56), (0.4, 0.64), (0.54, 0.46), (0.66, 0.6), (0.72, 0.56), (0.84, 0.78)]
    c.poly(mtn, colour=INK)
    c.erase([(0.54, 0.46), (0.5, 0.52), (0.52, 0.53), (0.55, 0.5), (0.58, 0.54), (0.6, 0.53)])
    c.erase([(0.32, 0.56), (0.29, 0.6), (0.33, 0.61)])
    c.line([(0.14, 0.86), (0.86, 0.86)], 0.004)
    for k in range(9):
        c.ellipse(0.18 + k * 0.08, 0.9, 0.008, 0.006)


def pocket_watch(c):
    """Black-and-grey: a pocket watch on its chain, a rose beside it."""
    c.ellipse(0.46, 0.46, 0.27, 0.22, colour=None, outline=INK, width=0.02)
    c.ellipse(0.46, 0.46, 0.235, 0.19, colour=None, outline=INK, width=0.005)
    for k in range(12):
        a = k * math.pi / 6
        c.line([(0.46 + 0.19 * math.cos(a), 0.46 + 0.153 * math.sin(a)), (0.46 + 0.22 * math.cos(a), 0.46 + 0.177 * math.sin(a))],
               0.007 if k % 3 == 0 else 0.004)
    c.line([(0.46, 0.46), (0.46, 0.33)], 0.008)
    c.line([(0.46, 0.46), (0.56, 0.5)], 0.006)
    c.ellipse(0.46, 0.46, 0.012, 0.01)
    c.ellipse(0.46, 0.215, 0.03, 0.022, colour=None, outline=INK, width=0.01)
    c.line([(0.46, 0.19)] + [(0.46 + 0.3 * t, 0.19 - 0.1 * math.sin(t * math.pi)) for t in np.linspace(0, 1, 30)], 0.008)
    for k in range(10):
        t = k / 10
        c.ellipse(0.46 + 0.3 * t, 0.19 - 0.1 * math.sin(t * math.pi), 0.012, 0.009, colour=None, outline=INK, width=0.004)
    c.shade(ellipses=[(0.46, 0.46, 0.235, 0.19)], density_fn=lambda x, y: max(0.0, (x - 0.46) * 2.4 + (y - 0.46) * 1.4), seed=55)
    rx, ry = 0.74, 0.74
    c.ellipse(rx, ry, 0.13, 0.1, colour=None, outline=INK, width=0.01)
    for k, (a0, a1, rr) in enumerate([(200, 340, 0.1), (20, 170, 0.09), (230, 400, 0.065), (60, 220, 0.04)]):
        c.line(arc(rx, ry - 0.01, rr, rr * 0.8, math.radians(a0), math.radians(a1), 30), 0.006)
    c.shade(ellipses=[(rx, ry, 0.12, 0.09)], density_fn=lambda x, y: max(0.0, (y - ry) / 0.09) * 0.8 + 0.15, seed=56)


def feather(c):
    """A fine-line feather, its tip breaking into birds."""
    p0, p1 = np.array([0.3, 0.9]), np.array([0.66, 0.2])
    ax = (p1 - p0) / np.linalg.norm(p1 - p0)
    nrm = np.array([-ax[1], ax[0]])
    c.line([tuple(p0), tuple(p1)], 0.007)
    for k in range(34):
        t = 0.08 + 0.9 * k / 34
        base = p0 + (p1 - p0) * t
        ln = 0.13 * math.sin(math.pi * min(1.0, t * 1.05)) ** 0.7
        for side in (-1, 1):
            if side > 0 and 0.42 < t < 0.5:
                continue  # a split in the vane
            tip = base + nrm * side * ln * 0.8 + ax * ln * 0.55
            mid = base + nrm * side * ln * 0.45 + ax * ln * 0.18
            c.line([tuple(base), tuple(mid), tuple(tip)], 0.0028)
    for x, y, s in ((0.74, 0.14, 1.0), (0.81, 0.07, 0.8), (0.88, 0.12, 0.6)):
        c.line([(x - 0.04 * s, y - 0.01 * s), (x, y + 0.01 * s), (x + 0.04 * s, y - 0.015 * s)], 0.006)


def script_word(c, word, size=0.14):
    """Lettering in a slanted bold serif with a flourish under it."""
    font = ImageFont.truetype(SCRIPT_FONT, int(size * c.h))
    layer = Image.new("L", (c.w, c.h), 0)
    d = ImageDraw.Draw(layer)
    d.text((c.w / 2, c.h * 0.5), word, font=font, fill=255, anchor="mm")
    # Slant it (italic) and fit it across the cell.
    bbox = layer.getbbox()
    if bbox:
        crop = layer.crop(bbox)
        crop = crop.transform(crop.size, Image.AFFINE, (1, 0.25, -crop.size[1] * 0.25, 0, 1, 0), Image.BICUBIC)
        scale = min(0.88 * c.w / crop.size[0], 0.5 * c.h / crop.size[1])
        crop = crop.resize((int(crop.size[0] * scale), int(crop.size[1] * scale)), Image.LANCZOS)
        layer = Image.new("L", (c.w, c.h), 0)
        layer.paste(crop, ((c.w - crop.size[0]) // 2, (c.h - crop.size[1]) // 2))
    c.ink.paste(255, mask=layer)
    c.col.paste(INK, mask=layer)
    xs = np.linspace(0.14, 0.86, 80)
    c.line([(x, 0.7 + 0.02 * math.sin((x - 0.14) * 14)) for x in xs], 0.006)
    c.ellipse(0.12, 0.7, 0.012, 0.01)
    c.ellipse(0.88, 0.7, 0.012, 0.01)


def loyalty(c):
    script_word(c, "Loyalty", 0.16)


def no_regrets(c):
    script_word(c, "No Regrets", 0.12)


def moth(c):
    """A death's-head-style moth (our own markings), wings open."""
    for side in (-1, 1):
        up = [(0.5, 0.36), (0.5 + side * 0.2, 0.16), (0.5 + side * 0.42, 0.18), (0.5 + side * 0.4, 0.34), (0.5 + side * 0.06, 0.48)]
        dn = [(0.5, 0.5), (0.5 + side * 0.3, 0.5), (0.5 + side * 0.34, 0.68), (0.5 + side * 0.18, 0.76), (0.5 + side * 0.04, 0.6)]
        c.poly(up, colour=None, outline=INK, width=0.01)
        c.poly(dn, colour=None, outline=INK, width=0.01)
        c.shade(polys=[up, dn], density_fn=lambda x, y: 0.15 + 0.5 * abs(x - 0.5) * 2, seed=60 + side)
        c.ellipse(0.5 + side * 0.26, 0.28, 0.04, 0.035, colour=None, outline=INK, width=0.006)
        c.ellipse(0.5 + side * 0.22, 0.62, 0.035, 0.03)
        c.line([(0.5, 0.26), (0.5 + side * 0.08, 0.12), (0.5 + side * 0.12, 0.1)], 0.004)
    c.ellipse(0.5, 0.48, 0.04, 0.2, colour=INK)
    c.erase_ellipse(0.5, 0.4, 0.025, 0.025)
    for k in range(4):
        c.erase_line([(0.47, 0.52 + k * 0.04), (0.53, 0.52 + k * 0.04)], 0.004)


def moon_stars(c):
    """A crescent moon with a face, stars round it."""
    c.ellipse(0.46, 0.48, 0.28, 0.23, colour=YELLOW, outline=INK, width=0.014)
    c.shade(ellipses=[(0.46, 0.48, 0.27, 0.22)], density_fn=lambda x, y: max(0.0, 0.5 - (x - 0.2) * 1.5), colour=BROWN, seed=62)
    c.erase_ellipse(0.58, 0.42, 0.24, 0.2)
    c.ellipse(0.27, 0.44, 0.012, 0.01)
    c.line([(0.24, 0.52), (0.28, 0.54)], 0.005)
    for (x, y, r) in ((0.74, 0.2, 0.05), (0.82, 0.5, 0.035), (0.66, 0.78, 0.04), (0.88, 0.34, 0.02), (0.3, 0.14, 0.025)):
        pts = []
        for k in range(8):
            rr = r if k % 2 == 0 else r * 0.3
            a = k * math.pi / 4
            pts.append((x + rr * math.cos(a), y + rr * math.sin(a) * 0.8))
        c.poly(pts, colour=INK)


def lightning(c):
    """A lightning bolt out of a storm cloud."""
    for (x, y, r) in ((0.32, 0.24, 0.12), (0.5, 0.18, 0.14), (0.68, 0.24, 0.12), (0.42, 0.3, 0.1), (0.6, 0.3, 0.1)):
        c.ellipse(x, y, r, r * 0.8, colour=GREY, ink=180, outline=INK, width=0.008)
    c.shade(ellipses=[(0.5, 0.26, 0.3, 0.12)], density_fn=lambda x, y: max(0.0, (y - 0.2) * 3.0), seed=63)
    bolt = [(0.52, 0.34), (0.40, 0.58), (0.5, 0.58), (0.38, 0.88), (0.64, 0.52), (0.53, 0.52), (0.62, 0.34)]
    c.poly(bolt, colour=YELLOW, outline=INK, width=0.012)


def aces(c):
    """Two cards fanned: the ace of spades and the ace of hearts."""
    def card(cx, cy, ang, suit):
        ca, sa = math.cos(ang), math.sin(ang)

        def r(x, y):
            return (cx + x * ca - y * sa * 0.8, cy + x * sa * 1.25 + y * ca)
        c.poly([r(-0.17, -0.27), r(0.17, -0.27), r(0.17, 0.27), r(-0.17, 0.27)], colour=None, outline=INK, width=0.01)
        if suit == "h":
            pts = [r(x * 0.009, -y * 0.009) for x, y in [(16 * math.sin(t) ** 3, 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) for t in np.linspace(0, 2 * math.pi, 80)]]
            c.poly(pts, colour=RED, outline=INK, width=0.006)
        else:
            pts = [r(x * 0.009, y * 0.009 - 0.02) for x, y in [(16 * math.sin(t) ** 3, 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) for t in np.linspace(0, 2 * math.pi, 80)]]
            c.poly(pts, colour=INK)
            c.poly([r(0, 0.06), r(-0.04, 0.14), r(0.04, 0.14)], colour=INK)
        c.text(*r(-0.12, -0.21), "A", 0.05, colour=RED if suit == "h" else INK)
    card(0.4, 0.5, -0.2, "s")
    card(0.6, 0.5, 0.22, "h")


def money_bag(c):
    """A tied money bag, a dollar sign on it, bills spilling."""
    bag = [(0.3, 0.84), (0.22, 0.64), (0.3, 0.42), (0.42, 0.32), (0.58, 0.32), (0.7, 0.42), (0.78, 0.64), (0.7, 0.84)]
    c.poly(bag, colour=BROWN, outline=INK, width=0.014)
    c.poly([(0.42, 0.32), (0.36, 0.18), (0.46, 0.24), (0.5, 0.14), (0.54, 0.24), (0.64, 0.18), (0.58, 0.32)], colour=BROWN, outline=INK, width=0.01)
    c.line([(0.4, 0.31), (0.6, 0.31)], 0.012, colour=YELLOW)
    c.text(0.5, 0.6, "$", 0.26, colour=GREEN)
    c.shade(polys=[bag], density_fn=lambda x, y: max(0.0, abs(x - 0.5) - 0.1) * 3.5, seed=70)
    for k, (x, y, a) in enumerate(((0.16, 0.88, -0.3), (0.84, 0.86, 0.35))):
        ca, sa = math.cos(a), math.sin(a)
        pts = [(x + dx * ca - dy * sa, y + dx * sa + dy * ca) for dx, dy in ((-0.1, -0.04), (0.1, -0.04), (0.1, 0.04), (-0.1, 0.04))]
        c.poly(pts, colour=GREEN, ink=200, outline=INK, width=0.006)


def crossed_pistols(c):
    """Two old six-shooters crossed at the barrels, grips down, a banner under."""
    for side in (-1, 1):
        a = side * math.radians(55) - math.pi / 2  # barrel points up and across
        ca, sa = math.cos(a), math.sin(a)

        def r(x, y):  # gun space (x along the barrel, y down the grip) -> cell, round on skin
            X, Y = x * ca - y * sa * side, x * sa + y * ca * side
            return (0.5 - side * 0.17 + X, 0.62 + Y * 0.8)
        barrel = [r(0.06, -0.02), r(0.44, -0.02), r(0.44, 0.02), r(0.06, 0.02)]
        c.poly(barrel, colour=GREY, ink=210, outline=INK, width=0.008)
        c.poly([r(0.42, -0.02), r(0.42, -0.04), r(0.44, -0.04), r(0.44, -0.02)])  # front sight
        c.poly([r(-0.06, -0.04), r(0.07, -0.04), r(0.07, 0.05), r(-0.06, 0.05)], colour=GREY, ink=210, outline=INK, width=0.008)
        for k in range(3):  # cylinder flutes
            c.line([r(-0.04 + k * 0.04, -0.03), r(-0.04 + k * 0.04, 0.04)], 0.004)
        grip = [r(-0.06, 0.02), r(-0.12, 0.03), r(-0.2, 0.18), r(-0.13, 0.21), r(-0.05, 0.06)]
        c.poly(grip, colour=BROWN, outline=INK, width=0.008)
        c.line([r(-0.02, 0.05), r(0.01, 0.1), r(0.04, 0.05)], 0.005)  # trigger guard
        c.poly([r(-0.1, -0.04), r(-0.08, -0.07), r(-0.05, -0.04)])  # hammer
        c.shade(polys=[barrel], density_fn=lambda x, y: 0.35, seed=74 + side)
    rib = [(0.08, 0.84), (0.92, 0.84), (0.86, 0.89), (0.92, 0.94), (0.08, 0.94), (0.14, 0.89)]
    c.poly(rib, colour=RED, outline=INK, width=0.01)
    c.text(0.5, 0.89, "RIDE OR DIE", 0.038)


def teardrop(c):
    """A single outlined teardrop (sits under the eye)."""
    pts = [(0.5, 0.12)] + arc(0.5, 0.62, 0.2, 0.22, math.radians(-30), math.radians(210), 60) + [(0.5, 0.12)]
    c.poly(pts, colour=None, outline=INK, width=0.05)


def barcode(c):
    """A barcode with a number under it."""
    rng = np.random.default_rng(71)
    x = 0.12
    while x < 0.86:
        w = [0.008, 0.016, 0.026][int(rng.random() * 3)]
        c.poly([(x, 0.24), (x + w, 0.24), (x + w, 0.7), (x, 0.7)])
        x += w + [0.01, 0.018][int(rng.random() * 2)]
    c.text(0.5, 0.8, "312 0451 77", 0.06, colour=INK, bold=False)


def cassette(c):
    """A mixtape: cassette with its tape pulled out in a loop."""
    c.poly([(0.12, 0.3), (0.88, 0.3), (0.88, 0.72), (0.12, 0.72)], colour=None, outline=INK, width=0.014)
    c.poly([(0.2, 0.36), (0.8, 0.36), (0.8, 0.56), (0.2, 0.56)], colour=ORANGE, ink=220, outline=INK, width=0.008)
    c.text(0.5, 0.4, "SHY TOWN MIX", 0.03)
    c.poly([(0.34, 0.44), (0.66, 0.44), (0.66, 0.53), (0.34, 0.53)], colour=None, outline=INK, width=0.006)
    for x in (0.38, 0.62):
        c.ellipse(x, 0.485, 0.04, 0.035, colour=None, outline=INK, width=0.008)
    c.poly([(0.3, 0.72), (0.34, 0.64), (0.66, 0.64), (0.7, 0.72)], colour=None, outline=INK, width=0.008)
    loop = [(0.5 + 0.3 * math.sin(t) * (1 - t / 9), 0.78 + 0.08 * math.cos(t * 1.3) + t * 0.006) for t in np.linspace(0, 8, 80)]
    c.line(loop, 0.008, colour=BROWN)
    c.shade(polys=[[(0.12, 0.3), (0.88, 0.3), (0.88, 0.72), (0.12, 0.72)]], density_fn=lambda x, y: 0.12, seed=72)


def kaskaw(c):
    """The state of Kaskaw's outline, a star on Shy Town."""
    shape = [(0.42, 0.08), (0.66, 0.08), (0.7, 0.2), (0.68, 0.34), (0.72, 0.46), (0.7, 0.6), (0.64, 0.74), (0.6, 0.86),
             (0.54, 0.94), (0.5, 0.88), (0.44, 0.8), (0.36, 0.7), (0.3, 0.56), (0.32, 0.44), (0.28, 0.3), (0.36, 0.2)]
    c.poly(shape, colour=None, outline=INK, width=0.014)
    c.shade(polys=[shape], density_fn=lambda x, y: 0.12 + 0.25 * max(0.0, y - 0.5), seed=73)
    x, y, r = 0.64, 0.18, 0.05
    pts = []
    for k in range(10):
        rr = r if k % 2 == 0 else r * 0.42
        a = -math.pi / 2 + k * math.pi / 5
        pts.append((x + rr * math.cos(a), y + rr * math.sin(a) * 0.8))
    c.poly(pts, colour=RED, outline=INK, width=0.006)
    c.ellipse(0.8, 0.2, 0.05, 0.12, colour=BLUE, ink=150)  # the lake


def fresh_halo(c):
    """Not a design: the red, raised skin round fresh ink (laid under a new tattoo, fading as it heals)."""
    yy, xx = np.mgrid[0:c.h, 0:c.w]
    u = (xx / c.w - 0.5) / 0.5
    v = (yy / c.h - 0.5) / 0.5
    d = np.sqrt(u * u + v * v)
    a = np.clip(1.0 - d / 0.88, 0, 1) ** 1.1 * 0.62
    c.ink = Image.fromarray((a * 255).astype(np.uint8))
    c.col = Image.new("RGB", (c.w, c.h), (196, 92, 84))


def scar(c, kind):
    """Healed scars: pale, a little shiny, pink at the edges (kind as body::ScarKind)."""
    PALE, PINK = (214, 170, 156), (186, 112, 108)
    if kind == "bullet":  # a puckered round scar, wrinkles radiating
        c.ellipse(0.5, 0.5, 0.16, 0.13, colour=PINK, ink=200)
        c.ellipse(0.5, 0.5, 0.1, 0.08, colour=PALE, ink=235)
        for k in range(10):
            a = k * math.pi / 5 + 0.2
            c.line([(0.5 + 0.1 * math.cos(a), 0.5 + 0.08 * math.sin(a)), (0.5 + 0.26 * math.cos(a), 0.5 + 0.21 * math.sin(a))],
                   0.006, colour=PALE, ink=140)
    elif kind == "cut":  # a long thin line, a little wavy, wider in the middle
        ts = np.linspace(0, 1, 60)
        pts = [(0.12 + t * 0.76, 0.5 + 0.03 * math.sin(t * 7)) for t in ts]
        c.line(pts, 0.03, colour=PINK, ink=170)
        c.line(pts[6:-6], 0.016, colour=PALE, ink=235)
    elif kind == "surgery":  # a straight incision with stitch marks either side
        c.line([(0.5, 0.1), (0.5, 0.9)], 0.024, colour=PINK, ink=180)
        c.line([(0.5, 0.12), (0.5, 0.88)], 0.012, colour=PALE, ink=235)
        for k in range(12):
            y = 0.14 + k * 0.064
            for side in (-1, 1):
                c.ellipse(0.5 + side * 0.08, y, 0.01, 0.008, colour=PALE, ink=190)
    elif kind == "roadrash":  # a patch of pale, mottled skin
        rng = np.random.default_rng(80)
        for k in range(70):
            x, y = 0.2 + rng.random() * 0.6, 0.2 + rng.random() * 0.6
            r = 0.02 + rng.random() * 0.05
            c.ellipse(x, y, r, r * 0.6, colour=PALE if k % 3 else PINK, ink=int(120 + rng.random() * 100))
    elif kind == "claws":  # three parallel gashes
        for k in range(3):
            x = 0.32 + k * 0.16
            pts = [(x - 0.06 + t * 0.12, 0.14 + t * 0.72) for t in np.linspace(0, 1, 30)]
            c.line(pts, 0.03, colour=PINK, ink=170)
            c.line(pts[4:-4], 0.014, colour=PALE, ink=230)


def knuckle_word(word, w=512, h=128):
    """Four block letters, one per finger (the gaps fall between the knuckles)."""
    c = Canvas(w, h)
    font = ImageFont.truetype(SANS_FONT, int(0.62 * c.h))
    d = ImageDraw.Draw(c.col)
    di = ImageDraw.Draw(c.ink)
    for k, ch in enumerate(word[:4]):
        x = (k + 0.5) / 4 * c.w
        d.text((x, c.h * 0.52), ch, font=font, fill=INK, anchor="mm")
        di.text((x, c.h * 0.52), ch, font=font, fill=255, anchor="mm")
    return c


PAGES = [
    # (cells in order, knuckle words)
    ([swallow, panther, eagle, snake, horseshoe, flaming_heart, lighthouse, nautical_star, hourglass, spider_web, el_train,
      great_wave], ["HOLD", "FAST", "LOVE", "HATE"]),
    ([peony, cherry_branch, mandala, peaks, pocket_watch, feather, loyalty, no_regrets, moth, moon_stars, lightning, aces],
     ["LAKE", "SIDE", "CASH", "ONLY"]),
    ([money_bag, crossed_pistols, teardrop, barcode, cassette, kaskaw, fresh_halo,
      lambda c: scar(c, "bullet"), lambda c: scar(c, "cut"), lambda c: scar(c, "surgery"), lambda c: scar(c, "roadrash"),
      lambda c: scar(c, "claws")], ["GOOD", "LUCK", "TRUE", "GRIT"]),
]


def build_page(cells, words):
    albedo = np.zeros((ATLAS, ATLAS, 3), np.float32)
    albedo[:] = np.array(INK, np.float32) / 255.0
    cover = np.zeros((ATLAS, ATLAS), np.float32)
    rough = np.full((ATLAS, ATLAS), 118, np.uint8)
    for i, fn in enumerate(cells):
        col, row = i % 4, i // 4
        c = Canvas(CELL_W, CELL_H)
        fn(c)
        halo = fn is fresh_halo
        scarry = i >= 7 and cells is PAGES[2][0]
        rgb, a = c.finish(blur=6.0 if halo else 1.2)
        m = 26
        a[:m, :] = 0
        a[-m:, :] = 0
        a[:, :m] = 0
        a[:, -m:] = 0
        y0, x0 = row * CELL_H, col * CELL_W
        albedo[y0:y0 + CELL_H, x0:x0 + CELL_W] = rgb
        cover[y0:y0 + CELL_H, x0:x0 + CELL_W] = a
        if halo:
            rough[y0:y0 + CELL_H, x0:x0 + CELL_W] = 70  # ointment on fresh ink: glossy
        elif scarry:
            rough[y0:y0 + CELL_H, x0:x0 + CELL_W] = 96  # scar tissue is smoother than skin
    for k, wd in enumerate(words):
        c = knuckle_word(wd)
        rgb, a = c.finish(blur=1.0)
        m = 8
        a[:m, :] = 0
        a[-m:, :] = 0
        a[:, :m] = 0
        a[:, -m:] = 0
        y0, x0 = 3 * CELL_H, k * 512
        albedo[y0:y0 + 128, x0:x0 + 512] = rgb
        cover[y0:y0 + 128, x0:x0 + 512] = a
    return albedo, cover, rough


def write_page(out, stem, albedo, cover, rough):
    rng = np.random.default_rng(11)
    mottle = np.asarray(Image.fromarray((rng.random((256, 256)) * 255).astype(np.uint8)).resize(
        (ATLAS, ATLAS), Image.BICUBIC), np.float32) / 255.0
    cover = np.clip(cover * (0.86 + 0.14 * mottle), 0, 1)
    Image.fromarray((np.clip(albedo, 0, 1) * 255).astype(np.uint8)).save(os.path.join(out, stem + "_albedo.jpg"), quality=92)
    normal = np.zeros((ATLAS, ATLAS, 3), np.uint8)
    normal[:] = (128, 128, 255)
    Image.fromarray(normal).save(os.path.join(out, stem + "_normal.jpg"), quality=90)
    arm = np.zeros((ATLAS, ATLAS, 3), np.uint8)
    arm[..., 0] = (cover * 255).astype(np.uint8)
    arm[..., 1] = rough
    Image.fromarray(arm).save(os.path.join(out, stem + "_arm.jpg"), quality=95)
    return cover


def build(out, preview=None):
    albedo = np.zeros((ATLAS, ATLAS, 3), np.float32)
    albedo[:] = np.array(INK, np.float32) / 255.0
    cover = np.zeros((ATLAS, ATLAS), np.float32)
    designs = [skyline, anchor, rose_dagger, skull_dice, mom_heart, koi, bear, star]
    for i, fn in enumerate(designs):
        col, row = i % 4, i // 4
        c = Canvas(CELL_W, CELL_H)
        fn(c)
        rgb, a = c.finish()
        # Keep an empty margin round every cell (mipmaps and the body's triangles
        # reaching a little past the design never pick up a neighbour).
        m = 26  # 5%: the game lets the skin's triangles reach 4% past a design
        a[:m, :] = 0
        a[-m:, :] = 0
        a[:, :m] = 0
        a[:, -m:] = 0
        y0, x0 = row * CELL_H, col * CELL_W
        albedo[y0:y0 + CELL_H, x0:x0 + CELL_W] = rgb
        cover[y0:y0 + CELL_H, x0:x0 + CELL_W] = a
    c = band(ATLAS, BAND_H)
    rgb, a = c.finish()
    albedo[BAND_Y0:BAND_Y0 + BAND_H] = rgb
    cover[BAND_Y0:BAND_Y0 + BAND_H] = a
    # Healed ink is a little patchy: a faint mottling of how much shows.
    rng = np.random.default_rng(11)
    mottle = np.asarray(Image.fromarray((rng.random((256, 256)) * 255).astype(np.uint8)).resize(
        (ATLAS, ATLAS), Image.BICUBIC), np.float32) / 255.0
    cover = np.clip(cover * (0.86 + 0.14 * mottle), 0, 1)

    os.makedirs(out, exist_ok=True)
    Image.fromarray((np.clip(albedo, 0, 1) * 255).astype(np.uint8)).save(os.path.join(out, "tattoos_albedo.jpg"), quality=92)
    normal = np.zeros((ATLAS, ATLAS, 3), np.uint8)
    normal[:] = (128, 128, 255)
    Image.fromarray(normal).save(os.path.join(out, "tattoos_normal.jpg"), quality=90)
    arm = np.zeros((ATLAS, ATLAS, 3), np.uint8)
    arm[..., 0] = (cover * 255).astype(np.uint8)
    arm[..., 1] = 118  # about skin's own roughness (x the layer's roughness)
    Image.fromarray(arm).save(os.path.join(out, "tattoos_arm.jpg"), quality=95)
    sheets = [(albedo, cover)]
    for n, (cells, words) in enumerate(PAGES):
        alb, cov, rough = build_page(cells, words)
        cov = write_page(out, "tattoos%d" % (n + 2), alb, cov, rough)
        sheets.append((alb, cov))
    if preview:
        skin = np.array([0.80, 0.62, 0.50], np.float32)
        tiles = [Image.fromarray(((skin * (1 - c[..., None]) + a * c[..., None]) * 255).astype(np.uint8)).resize(
            (1024, 1024), Image.LANCZOS) for a, c in sheets]
        sheet = Image.new("RGB", (2048, 2048))
        for i, t in enumerate(tiles):
            sheet.paste(t, ((i % 2) * 1024, (i // 2) * 1024))
        sheet.save(preview)
    print("tattoo atlas written to", out)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "assets", "characters", "tattoos"))
    ap.add_argument("--preview", default=None)
    a = ap.parse_args()
    build(os.path.normpath(a.out), a.preview)
