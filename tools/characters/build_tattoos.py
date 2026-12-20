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
    """A bear cub's head, a nod to the city's ball club (our own, the Grubs)."""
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
    c.text(0.5, 0.86, "GRUBS", 0.055)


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
    if preview:
        skin = np.array([0.80, 0.62, 0.50], np.float32)
        sheet = skin * (1 - cover[..., None]) + albedo * cover[..., None]
        Image.fromarray((sheet * 255).astype(np.uint8)).resize((1024, 1024), Image.LANCZOS).save(preview)
    print("tattoo atlas written to", out)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "assets", "characters", "tattoos"))
    ap.add_argument("--preview", default=None)
    a = ap.parse_args()
    build(os.path.normpath(a.out), a.preview)
