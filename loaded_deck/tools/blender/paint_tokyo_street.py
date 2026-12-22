"""Paints the street kit's texture sheets: python paint_tokyo_street.py <fonts dir> <out dir>

Everything is drawn here by code: worn wood, metal, concrete and cloth from filtered
noise; signs, posters and noren from shapes and lettering. No photographs and no
AI-generated images. Every company, film and product named is invented.
Needs numpy, Pillow and these fonts (SIL Open Font License, github.com/google/fonts, ofl/):
DelaGothicOne, YujiSyuku, ShipporiMincho-ExtraBold, ZenKakuGothicNew-Black, ReggaeOne, Limelight.
Writes street_{wood,metal,print}_{color,normal,arm}.jpg (ARM = occlusion, roughness, metalness).
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

from tokyo_street_layout import METAL, PRINT, SIZE, WOOD

FONTS, OUT = sys.argv[1], sys.argv[2]
rng = np.random.default_rng(1964)


def noise(h, w, along=8.0, across=8.0):
    """Smooth noise, about -1..1, that repeats at the edges; feature size in pixels."""
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.rfftfreq(w)[None, :]
    f = np.fft.rfft2(rng.standard_normal((h, w))) * np.exp(-6.0 * ((fx * along) ** 2 + (fy * across) ** 2))
    f[0, 0] = 0
    n = np.fft.irfft2(f, s=(h, w))
    return n / (n.std() * 2.0 + 1e-9)


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a * (1 - t[..., None]) + np.asarray(b, float) * t[..., None]


def flat(h, w, c):
    return np.broadcast_to(np.asarray(c, float), (h, w, 3)).copy()


def edge(h, w, px):
    """1 at a strip's two long edges, 0 inside, with a ragged boundary."""
    y = np.arange(h)[:, None] + 0.5
    d = np.minimum(y, h - y) + noise(h, w, 30, 6) * px * 0.7
    return 1 - step(d, 0, px)


# Every strip returns colour, height, roughness, metalness, occlusion.
def wood(h, w, dark, light, grain=1.0, checks=0.0, stain=None):
    fine, wide = noise(h, w, 260, 1.6), noise(h, w, 700, 14)
    warp = noise(h, w, 420, 40)
    y = np.arange(h)[:, None]
    rings = np.sin(y * 0.42 + warp * 5.5) * 0.5 + 0.5
    t = np.clip(0.45 + fine * 0.28 * grain + wide * 0.22 + (rings - 0.5) * 0.35, 0, 1)
    c = mix(flat(h, w, dark), light, t)
    height = fine * 0.5 + rings * 0.4
    if checks:  # drying cracks along the grain
        k = step(noise(h, w, 330, 1.5) + noise(h, w, 500, 20) * 0.6, 1.35 - checks, 1.65 - checks)
        c *= (1 - 0.75 * k)[..., None]
        height -= k * 3.2
    if stain is not None:
        c = mix(c, stain, step(noise(h, w, 130, 45), 0.1, 1.2) * 0.55)
    e = edge(h, w, 9)
    c *= (1 - 0.35 * e)[..., None]
    return c, height, 0.78 + 0.1 * fine, np.zeros((h, w)), 1 - 0.3 * e


def concrete(h, w, base=(0.56, 0.55, 0.52)):
    big, mid, fine = noise(h, w, 170, 120), noise(h, w, 24, 24), noise(h, w, 1.6, 1.6)
    c = flat(h, w, base) * (1 + 0.10 * big + 0.05 * mid + 0.05 * fine)[..., None]
    c = mix(c, (0.24, 0.23, 0.21), step(noise(h, w, 14, 420) + big * 0.4, 0.5, 1.7) * 0.42)
    pits = step(noise(h, w, 3.2, 3.2), 1.05, 1.35)
    c *= (1 - 0.45 * pits)[..., None]
    return c, fine * 0.35 + mid * 0.3 - pits * 2.2, 0.86 + 0.05 * mid, np.zeros((h, w)), 1 - 0.4 * pits


def tile(h, w):
    # 1950s mosaic: 45 mm glazed squares with grimy joints.
    ny, nx = round(h / 23), round(w / 23)
    yy, xx = np.mgrid[0:h, 0:w]
    ty, tx = yy * ny / h, xx * nx / w
    joint = step(np.maximum(np.abs(ty % 1 - 0.5), np.abs(tx % 1 - 0.5)), 0.42, 0.47)
    v = rng.standard_normal((ny, nx))[ty.astype(int) % ny, tx.astype(int) % nx]
    dirt = step(noise(h, w, 60, 180), 0.2, 1.6)
    c = flat(h, w, (0.74, 0.70, 0.60)) * (1 + 0.055 * v)[..., None]
    c = mix(c, (0.36, 0.33, 0.27), joint * 0.85)
    c = mix(c, (0.40, 0.36, 0.29), dirt * 0.35)
    return c, -joint * 2.4 + noise(h, w, 9, 9) * 0.12, 0.28 + 0.55 * joint + 0.2 * dirt, np.zeros((h, w)), 1 - 0.5 * joint


def straw(h, w):
    y, x = np.mgrid[0:h, 0:w]
    twist, fibre = np.sin((x * 128 / w + y / h * 8) * math.tau), noise(h, w, 34, 1.4)
    c = flat(h, w, (0.60, 0.49, 0.29)) * (0.86 + 0.14 * twist + 0.18 * fibre)[..., None]
    return c, twist * 1.1 + fibre * 0.8, np.full((h, w), 0.93), np.zeros((h, w)), 0.8 + 0.2 * twist


def weave(h, w):
    y, x = np.mgrid[0:h, 0:w]
    return np.sin(x * math.pi / 2) * 0.5 + np.sin(y * math.pi / 2) * 0.5


def canvas(h, w, base=(0.70, 0.66, 0.55)):
    t, s = weave(h, w), step(noise(h, w, 90, 60), 0.2, 1.5)
    c = flat(h, w, base) * (1 + 0.03 * t + 0.06 * noise(h, w, 80, 50))[..., None]
    return mix(c, (0.38, 0.35, 0.28), s * 0.4), t * 0.5 + noise(h, w, 60, 30), np.full((h, w), 0.92), np.zeros((h, w)), np.ones((h, w))


def granite(h, w):
    a, b = noise(h, w, 3, 3), noise(h, w, 5, 5)
    c = flat(h, w, (0.52, 0.51, 0.50)) * (1 + 0.12 * a + 0.06 * noise(h, w, 200, 80))[..., None]
    c = mix(c, (0.13, 0.13, 0.14), step(b, 0.75, 1.0) * 0.8)
    c = mix(c, (0.78, 0.76, 0.73), step(-b, 0.75, 1.05) * 0.6)
    e = edge(h, w, 7)
    return c * (1 - 0.3 * e)[..., None], a * 0.6 - e, 0.72 + 0.08 * a, np.zeros((h, w)), 1 - 0.3 * e


def rubber(h, w):
    d = step(noise(h, w, 80, 24), 0.1, 1.5)
    c = mix(flat(h, w, (0.055, 0.055, 0.058)), (0.23, 0.21, 0.18), d * 0.45)
    return c, noise(h, w, 3, 3) * 0.3, 0.82 + 0.08 * d, np.zeros((h, w)), np.ones((h, w))


def galv(h, w):
    # Zinc spangle, dulled by coal smoke.
    a, b = noise(h, w, 11, 11), noise(h, w, 17, 14)
    s = np.floor((a + b * 0.7) * 3) / 3
    d = step(noise(h, w, 40, 160), 0.0, 1.6)
    c = flat(h, w, (0.55, 0.56, 0.57)) * (1 + 0.09 * s)[..., None]
    c = mix(c, (0.27, 0.23, 0.19), d * 0.5)
    r = step(noise(h, w, 9, 14), 1.05, 1.35)
    c = mix(c, (0.33, 0.16, 0.08), r * 0.7)
    return c, a * 0.12 - r * 0.6, 0.46 + 0.10 * s + 0.25 * d + 0.2 * r, 0.9 - 0.6 * np.maximum(d * 0.6, r), 1 - 0.15 * d


def rust(h, w):
    a, b = noise(h, w, 22, 22), noise(h, w, 2.4, 2.4)
    c = mix(flat(h, w, (0.19, 0.095, 0.055)), (0.42, 0.20, 0.09), np.clip(0.45 + a * 0.4 + b * 0.2, 0, 1))
    return c, b * 0.9 + a * 0.6, 0.88 + 0.05 * b, np.full((h, w), 0.15), 1 - 0.1 * np.abs(b)


def paint(h, w, base, gloss=0.38, wear=1.0, under=(0.30, 0.15, 0.08)):
    """Brushed enamel: faded, sooty in streaks, chipped to rust at the edges."""
    fade, soot = noise(h, w, 200, 60), step(noise(h, w, 70, 50) + noise(h, w, 260, 12) * 0.6, 0.35, 1.9)
    base, under = np.asarray(base), np.asarray(under)
    c = flat(h, w, base) * (1 + 0.07 * fade)[..., None]
    c = mix(c, base * 0.42 + 0.02, soot * 0.40)
    n = noise(h, w, 9, 8) + 0.5 * noise(h, w, 3, 3) + edge(h, w, 14) * 1.0
    hi = 2.3 - 0.35 * wear
    c = mix(c, base * 0.6 + under * 0.3, step(n, hi - 0.6, hi) * 0.4)
    chip = step(n, hi - 0.1, hi + 0.1)
    c = mix(c, under, chip)
    return c, noise(h, w, 160, 2.0) * 0.4 - chip * 1.8, gloss + 0.05 * fade + 0.28 * soot + 0.45 * chip, np.zeros((h, w)), 1 - 0.2 * chip


def hazard(h, w):
    y, x = np.mgrid[0:h, 0:w]
    k = step(np.abs((x + y) % 256 - 128), 62, 66)
    c, hgt, r, m, ao = paint(h, w, (0.85, 0.62, 0.05), 0.5, 1.1, (0.42, 0.33, 0.2))
    dark = paint(h, w, (0.055, 0.055, 0.06), 0.5, 0.8, (0.42, 0.33, 0.2))[0]
    return c * (1 - k)[..., None] + dark * k[..., None], hgt, r, m, ao


def bright(h, w, base, rough, tarnish):
    t = step(noise(h, w, 30, 30) + noise(h, w, 5, 5) * 0.4, 0.3, 1.6)
    return mix(flat(h, w, base), tarnish, t * 0.55), noise(h, w, 200, 1.5) * 0.15, rough + 0.35 * t, 1 - 0.25 * t, np.ones((h, w))


def plastic(h, w, base, rough):
    s, d = step(noise(h, w, 260, 1.5), 1.1, 1.4), step(noise(h, w, 60, 60), 0.3, 1.8)
    c = flat(h, w, base) * (1 + 0.03 * noise(h, w, 90, 90) + 0.12 * s)[..., None]
    return mix(c, (0.25, 0.23, 0.2), d * 0.3), noise(h, w, 25, 25) * 0.2, rough + 0.25 * d + 0.1 * s, np.zeros((h, w)), np.ones((h, w))


STRIPS_WOOD = {
    "concrete": concrete, "tile": tile,
    "creosote": lambda h, w: wood(h, w, (0.075, 0.052, 0.04), (0.27, 0.18, 0.12), 1.2, 0.55, (0.05, 0.04, 0.035)),
    "plank": lambda h, w: wood(h, w, (0.26, 0.19, 0.13), (0.56, 0.44, 0.30), 1.0, 0.2, (0.17, 0.14, 0.11)),
    "log": lambda h, w: wood(h, w, (0.44, 0.32, 0.19), (0.72, 0.58, 0.38), 0.7, 0.25, (0.33, 0.27, 0.2)),
    "straw": straw, "canvas": canvas, "granite": granite, "rubber": rubber,
}
STRIPS_METAL = {
    "galv": galv, "rust": rust,
    "iron": lambda h, w: paint(h, w, (0.05, 0.052, 0.055), 0.42, 0.7),
    "green": lambda h, w: paint(h, w, (0.075, 0.17, 0.13), 0.42, 0.9),
    "cream": lambda h, w: paint(h, w, (0.80, 0.73, 0.55), 0.34, 0.8),
    "red": lambda h, w: paint(h, w, (0.62, 0.045, 0.035), 0.26, 0.4),
    "white": lambda h, w: paint(h, w, (0.80, 0.79, 0.75), 0.36, 0.9),
    "grey": lambda h, w: paint(h, w, (0.42, 0.45, 0.45), 0.45, 0.9),
    "navy": lambda h, w: paint(h, w, (0.05, 0.10, 0.22), 0.30, 0.7),
    "poly": lambda h, w: plastic(h, w, (0.05, 0.27, 0.58), 0.42),
    "hazard": hazard,
    "chrome": lambda h, w: bright(h, w, (0.78, 0.78, 0.79), 0.16, (0.38, 0.33, 0.28)),
    "brass": lambda h, w: bright(h, w, (0.74, 0.56, 0.27), 0.26, (0.26, 0.19, 0.10)),
    "porcelain": lambda h, w: plastic(h, w, (0.84, 0.83, 0.79), 0.14),
    "oxide": lambda h, w: paint(h, w, (0.52, 0.16, 0.07), 0.6, 1.2),
    "bottle": lambda h, w: plastic(h, w, (0.16, 0.065, 0.02), 0.08),
}


def normal_of(height, strength=0.45):
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
    dy = np.gradient(height, axis=0)
    n = np.dstack([-dx * strength, dy * strength, np.ones_like(height)])
    return n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5


def save(name, colour, normal, arm):
    for kind, a in (("color", colour), ("normal", normal), ("arm", arm)):
        im = Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
        im.save(os.path.join(OUT, f"street_{name}_{kind}.jpg"), quality=90, subsampling=0)


def trim(name, layout, strips):
    colour, normal, arm = (np.zeros((SIZE, SIZE, 3)) for _ in range(3))
    for key, (y, h) in layout.items():
        c, hgt, r, m, ao = strips[key](h, SIZE)
        colour[y:y + h], normal[y:y + h] = c, normal_of(hgt)
        arm[y:y + h] = np.dstack([ao, np.clip(r, 0.05, 1), np.clip(m, 0, 1)])
    save(name, colour, normal, arm)


# --- Print ---------------------------------------------------------------------------
SS = 2  # drawn at twice the size, then scaled down
FACES = {"dela": "DelaGothicOne-Regular.ttf", "brush": "YujiSyuku-Regular.ttf", "mincho": "ShipporiMincho-ExtraBold.ttf",
         "gothic": "ZenKakuGothicNew-Black.ttf", "reggae": "ReggaeOne-Regular.ttf", "deco": "Limelight-Regular.ttf"}


class Card:
    """A drawing surface in the atlas's own pixels."""

    def __init__(self, w, h, bg):
        self.w, self.h = w, h
        self.im = Image.new("RGB", (w * SS, h * SS), self.c(bg))
        self.d = ImageDraw.Draw(self.im)

    @staticmethod
    def c(v):
        return "#" + v if isinstance(v, str) else v

    def s(self, pts):
        return [(x * SS, y * SS) for x, y in pts]

    def rect(self, x0, y0, x1, y1, fill=None, line=None, lw=2, r=0):
        self.d.rounded_rectangle([x0 * SS, y0 * SS, x1 * SS - 1, y1 * SS - 1], r * SS, fill=fill and self.c(fill),
                                 outline=line and self.c(line), width=int(lw * SS))

    def poly(self, pts, fill):
        self.d.polygon(self.s(pts), fill=self.c(fill))

    def disc(self, x, y, r, fill=None, line=None, lw=2):
        self.d.ellipse([(x - r) * SS, (y - r) * SS, (x + r) * SS, (y + r) * SS], fill=fill and self.c(fill),
                       outline=line and self.c(line), width=int(lw * SS))

    def lines(self, pts, fill, lw):
        self.d.line(self.s(pts), fill=self.c(fill), width=int(lw * SS), joint="curve")

    def text(self, s, x, y, w, h, face, fill):
        """Lettering fitted into a box, centred."""
        size = int(h * SS * 1.5)
        while True:
            f = ImageFont.truetype(os.path.join(FONTS, FACES[face]), size)
            b = self.d.textbbox((0, 0), s, font=f)
            if size <= 6 or (b[2] - b[0] <= w * SS and b[3] - b[1] <= h * SS):
                break
            size = int(size * 0.95)
        self.d.text(((x + w / 2) * SS - (b[0] + b[2]) / 2, (y + h / 2) * SS - (b[1] + b[3]) / 2), s, font=f, fill=self.c(fill))

    def down(self, s, x, y, w, h, face, fill):
        """The same, written downwards."""
        gap = h / len(s)
        f = ImageFont.truetype(os.path.join(FONTS, FACES[face]), int(min(w * 0.98, gap * 0.96) * SS))
        for i, ch in enumerate(s):
            b = self.d.textbbox((0, 0), ch, font=f)
            self.d.text(((x + w / 2) * SS - (b[0] + b[2]) / 2, (y + gap * (i + 0.5)) * SS - (b[1] + b[3]) / 2), ch, font=f, fill=self.c(fill))


def lantern(w, h, paper, ink, words):
    """The whole skin of a paper lantern: the lettering twice round, a black hoop at each end."""
    k = Card(w, h, paper)
    for i in (0, 1):
        k.down(words, w * (0.25 + 0.5 * i) - 62, h * 0.12, 124, h * 0.76, "brush", ink)
    return k


def noren(w, h, dye, ink, words, face):
    k = Card(w, h, dye)
    p = w / 4
    for i, ch in enumerate(words):
        k.text(ch, i * p + p * 0.14, h * 0.24, p * 0.72, h * 0.58, face, ink)
        k.rect(i * p + 6, h - 12, (i + 1) * p - 6, h - 10, fill=ink)  # the hem's stitching
    return k


def dial(w, h):
    k = Card(w, h, "9c1010")
    k.disc(w / 2, h / 2, 124, "e9e2cf", "3a3a3a", 3)
    for i in range(10):
        a = math.radians(-62 - i * 30)
        x, y = w / 2 + 94 * math.cos(a), h / 2 + 94 * math.sin(a)
        k.disc(x, y, 20, "f7f3e6", "555049", 2)
        k.text(str((i + 1) % 10), x - 11, y - 12, 22, 24, "gothic", "15161a" if i < 9 else "a01010")
    k.disc(w / 2, h / 2, 54, "d9d0ba", "777064", 2)
    k.text("公衆電話", w / 2 - 42, h / 2 - 12, 84, 24, "gothic", "8c1212")
    a = math.radians(38)
    k.lines([(w / 2 + r * math.cos(a), h / 2 + r * math.sin(a)) for r in (122, 78)], "8a8a8a", 9)
    return k


def card(bg, rows, line=None):
    def draw(w, h):
        k = Card(w, h, bg)
        if line:
            k.rect(5, 5, w - 5, h - 5, line=line, lw=3)
        for s, x, y, tw, th, face, ink in rows:
            k.text(s, x * w, y * h, tw * w, th * h, face, ink)
        return k
    return draw


def zebra(w, h):
    # The green and white backing board of the time.
    k = Card(w, h, "e4e2d8")
    for i in range(-8, 16, 2):
        k.poly([(i * 48, h), ((i + 1) * 48, h), ((i + 1) * 48 + h, 0), (i * 48 + h, 0)], "14573a")
    return k


def awning(w, h):
    k = Card(w, h, "e8dfc8")
    for i in range(0, 8, 2):
        k.rect(i * w / 8, 0, (i + 1) * w / 8, h, fill="9e2a22")
    return k


def valance(w, h):
    k = awning(w, h)
    k.rect(w * 0.10, 22, w * 0.90, h - 34, fill="e8dfc8", line="9e2a22", lw=4)
    k.text("喫茶  みなとや", w * 0.14, 34, w * 0.72, h - 80, "mincho", "3a1a14")
    return k


CRATE = "8f6f47"


def crate(w, h):
    k = Card(w, h, CRATE)
    k.text("夜汐ビール", w * 0.06, h * 0.10, w * 0.62, h * 0.50, "dela", "7c1712")
    k.text("YOSHIO BEER  TOKYO", w * 0.06, h * 0.68, w * 0.62, h * 0.18, "gothic", "2a1710")
    k.disc(w * 0.84, h * 0.5, h * 0.36, None, "7c1712", 5)
    for i in range(3):  # three waves under a moon
        k.lines([(w * 0.84 - 40 + x, h * (0.52 + 0.10 * i) + 5 * math.sin(x / 40 * math.tau)) for x in range(0, 81, 4)], "7c1712", 4)
    k.disc(w * 0.84, h * 0.34, 11, "7c1712")
    return k


def poster(i, w, h):
    if i == 0:  # the ship herself
        k = Card(w, h, "0b1c2c")
        for y in range(0, 330, 4):
            t = y / 330
            k.rect(0, y, w, y + 4, fill=(int(11 + 40 * t), int(28 + 52 * t), int(44 + 48 * t)))
        k.disc(w * 0.70, 120, 52, "efe3c8")
        k.poly([(20, 268), (322, 246), (300, 318), (52, 318)], "15161a")
        k.poly([(70, 262), (270, 248), (262, 226), (84, 238)], "efe3c8")
        for x in (120, 172, 224):
            k.poly([(x, 236), (x + 26, 234), (x + 20, 188), (x - 6, 190)], "c4523a")
            k.poly([(x - 6, 190), (x + 20, 188), (x + 19, 176), (x - 7, 178)], "15161a")
        for x in range(60, 300, 14):
            k.disc(x, 284 - (x - 60) * 0.03, 2.6, "f7cf6a")
        for r in range(4):
            k.lines([(x, 322 + r * 12 + 5 * math.sin(x / 26 + r)) for x in range(0, w + 8, 6)], "2d6c70", 4)
        k.rect(0, 366, w, h, fill="11464b")
        k.text("FATHOM CLUB", 18, 376, w - 36, 48, "deco", "c9a24d")
        k.text("S.S. BELLWETHER", 40, 428, w - 80, 22, "deco", "efe3c8")
        k.text("東京湾沖 夜毎開場", 30, 462, w - 60, 30, "mincho", "efe3c8")
        k.text("今宵、海の上で。", 26, 24, 190, 34, "mincho", "efe3c8")
    elif i == 1:  # beer
        k = Card(w, h, "d9a21b")
        for a in range(0, 360, 20):
            r0, r1 = math.radians(a), math.radians(a + 10)
            k.poly([(170, 250)] + [(170 + 600 * math.cos(r), 250 + 600 * math.sin(r)) for r in (r0, r1)], "e8bb3f")
        k.poly([(106, 160), (236, 160), (222, 400), (120, 400)], "f3d57a")
        k.poly([(110, 196), (232, 196), (221, 392), (121, 392)], "c97a10")
        for x, y, r in ((118, 160, 26), (150, 148, 30), (188, 150, 30), (222, 160, 26), (170, 168, 34)):
            k.disc(x, y, r, "fbf5e4")
        k.text("夜汐ビール", 16, 22, w - 32, 82, "dela", "7c1712")
        k.text("ひと汐、飲もう。", 40, 424, w - 80, 34, "mincho", "3b1a0c")
        k.text("YOSHIO BEER", 70, 470, w - 140, 24, "deco", "7c1712")
    elif i == 2:  # a crime film
        k = Card(w, h, "17181d")
        k.poly([(0, 0), (w, 0), (w, 190), (0, 330)], "a01b1b")
        k.poly([(228, 300), (0, 430), (0, 500), (228, 316)], "e8cf8a")  # torch beam
        k.poly([(210, 512), (210, 190), (238, 150), (292, 150), (318, 196), (330, 512)], "0b0b0e")  # coat
        k.disc(264, 128, 28, "0b0b0e")
        k.poly([(216, 116), (314, 108), (312, 98), (290, 96), (284, 72), (246, 74), (242, 100), (216, 106)], "0b0b0e")
        k.down("霧の第三埠頭", 18, 24, 84, 400, "reggae", "f4ecda")
        k.text("総天然色  近日公開", 20, 462, 180, 24, "gothic", "f4ecda")
        k.text("海鳴映画", 112, 30, 80, 22, "mincho", "f4ecda")
    elif i == 3:  # soap
        k = Card(w, h, "bfe0df")
        for x, y, r in ((70, 120, 40), (262, 90, 54), (290, 220, 30), (60, 250, 24), (140, 70, 18), (210, 180, 16)):
            k.disc(x, y, r, "dff1ee", "ffffff", 4)
            k.disc(x - r * 0.35, y - r * 0.35, r * 0.18, "ffffff")
        k.rect(76, 262, 266, 372, fill="f7f4ea", line="2b7d8c", lw=6, r=26)
        k.text("白波", 100, 282, 142, 70, "brush", "2b7d8c")
        k.text("白波石鹸", 24, 396, w - 48, 66, "dela", "1d5866")
        k.text("手も心も、さっぱりと。", 40, 472, w - 80, 24, "gothic", "1d5866")
    elif i == 4:  # typhoon warning
        k = Card(w, h, "efe6cc")
        k.rect(0, 0, w, 116, fill="1d3557")
        k.text("台風接近", 18, 18, w - 36, 80, "dela", "f7f1dc")
        for arm in range(3):
            pts = []
            for t in range(60):
                a, r = arm * math.tau / 3 + t * 0.075, 12 + t * 2.1
                pts.append((170 + r * math.cos(a), 246 + r * math.sin(a) * 0.9))
            k.lines(pts, "1d3557", 15)
        k.disc(170, 246, 11, "a01b1b")
        k.text("戸締り・火の元・灯り", 24, 386, w - 48, 34, "gothic", "a01b1b")
        k.text("懐中電灯とラジオの御用意を", 24, 430, w - 48, 24, "gothic", "1a1a1a")
        k.text("区役所", 120, 468, 100, 26, "mincho", "1a1a1a")
    else:  # savings
        k = Card(w, h, "e9d9b2")
        k.rect(14, 14, w - 14, h - 14, line="20603f", lw=7)
        k.disc(170, 226, 92, "20603f")
        k.disc(170, 226, 74, "d8b24a")
        k.rect(150, 206, 190, 246, fill="20603f")
        k.text("積立貯金", 34, 40, w - 68, 74, "mincho", "20603f")
        k.text("こつこつ、九百万円。", 34, 344, w - 68, 40, "mincho", "7a2116")
        k.text("海鳴信用金庫", 44, 420, w - 88, 46, "gothic", "20603f")
    return k


def pole_ad(i, w, h):
    bg, ink, words, foot = [("1c4a8a", "f4efe0", "質", "山田屋"), ("f0ead8", "a01b1b", "歯科", "はま田"),
                            ("a01b1b", "f4efe0", "旅館", "潮見荘"), ("f0ead8", "1f5a3c", "薬局", "みどり")][i]
    k = Card(w, h, bg)
    k.rect(5, 5, w - 5, h - 5, line=ink, lw=3)
    k.down(words, 18, 22, w - 36, 176, "dela", ink)
    k.down(foot, 40, 206, w - 80, 100, "gothic", ink)
    return k


def tram_sign(w, h):
    k = Card(w, h, "f0ebdc")
    k.rect(0, 0, w, 84, fill="1d3557")
    k.text("電車のりば", 16, 16, w - 32, 52, "gothic", "f7f1dc")
    k.down("安全地帯", 78, 96, 100, 186, "mincho", "a01b1b")
    k.text("TRAM STOP", 40, 288, w - 80, 20, "gothic", "1d3557")
    return k


def tram_lines(w, h):
    k = Card(w, h, "f0ebdc")
    k.text("系統", 70, 10, 100, 34, "gothic", "1d3557")
    for i, (n, a) in enumerate((("1", "品川 - 上野"), ("4", "五反田 - 銀座"), ("40", "神明町 - 銀座"))):
        y = 56 + i * 64
        k.disc(36, y + 26, 24, "a01b1b")
        k.text(n, 20, y + 12, 32, 28, "gothic", "f7f1dc")
        k.text(a, 70, y + 10, 160, 32, "gothic", "15161a")
    k.rect(10, 256, w - 10, 259, fill="15161a")
    k.text("終車  午後十一時四十分", 14, 270, w - 28, 26, "gothic", "15161a")
    return k


def works_sign(w, h):
    k = Card(w, h, "e2a916")
    k.rect(10, 10, w - 10, h - 10, line="15161a", lw=8)
    k.text("工事中", 34, 40, w - 68, 130, "gothic", "15161a")
    k.text("徐  行", 70, 200, w - 140, 78, "gothic", "a01b1b")
    return k


def works_board(w, h):
    k = Card(w, h, "efeadb")
    k.rect(0, 0, w, 60, fill="20603f")
    k.text("御通行中の皆様へ", 20, 12, w - 40, 36, "gothic", "f7f1dc")
    for i, s in enumerate(("地下埋設工事のため", "御迷惑をおかけ致して", "おります。何卒御協力", "下さいますよう。")):
        k.text(s, 24, 76 + i * 40, w - 48, 28, "mincho", "15161a")
    k.text("自 九月一日  至 十月五日", 24, 244, w - 48, 24, "gothic", "a01b1b")
    k.text("海鳴建設株式会社", 40, 280, w - 80, 26, "gothic", "15161a")
    return k


def post_label(w, h):
    k = Card(w, h, "a4110d")
    k.rect(8, 8, w - 8, h - 8, fill="efeadb", r=4)
    k.text("郵便", 26, 24, w - 52, 60, "mincho", "a4110d")
    k.text("毎日六回", 26, 100, w - 52, 30, "gothic", "15161a")
    return k


def beer_label(w, h):
    k = Card(w, h, "efe3c8")
    k.rect(5, 5, w - 5, h - 5, line="c9a24d", lw=4)
    k.disc(w / 2, 46, 24, "7c1712")
    k.text("夜汐", 24, 76, w - 48, 48, "dela", "7c1712")
    k.text("YOSHIO", 34, 130, w - 68, 18, "gothic", "15161a")
    return k


def notice(w, h):
    k = Card(w, h, "f3ecd6")
    k.text("御注意", 24, 16, w - 48, 58, "mincho", "a01b1b")
    for i, s in enumerate(("今夜半 台風二十号", "接近の見込み", "看板 植木鉢等は", "屋内へ入れること", "夜間の外出は", "見合わせること")):
        k.text(s, 22, 88 + i * 32, w - 44, 24, "gothic", "15161a")
    k.text("派出所", 120, 286, 96, 24, "mincho", "15161a")
    return k


def prints():
    red, cream, ink = "a01b1b", "f4ecda", "15161a"
    make = {
        "lantern_red": lambda w, h: lantern(w, h, "c22a1c", "17100d", "おでん"),
        "lantern_white": lambda w, h: lantern(w, h, "efe0ba", "17100d", "酒処"),
        "dial": dial,
        "phone_card": card("efe6cc", [("10円", 0.06, 0.14, 0.34, 0.7, "gothic", red),
                                      ("ダイヤルする前に", 0.44, 0.2, 0.5, 0.22, "gothic", ink),
                                      ("お入れ下さい", 0.44, 0.54, 0.5, 0.22, "gothic", ink)], ink),
        "coin_label": card(ink, [("返却口", 0.12, 0.22, 0.76, 0.56, "gothic", "e9e2cf")]),
        "sign_police": card("efe9d8", [("派 出 所", 0.08, 0.12, 0.84, 0.58, "mincho", ink),
                                       ("POLICE BOX", 0.3, 0.76, 0.4, 0.13, "gothic", ink)], "1d3557"),
        "sign_phone": card("efe6cc", [("公衆電話", 0.05, 0.16, 0.48, 0.68, "gothic", red),
                                      ("TELEPHONE", 0.57, 0.3, 0.38, 0.4, "gothic", ink)]),
        "sign_oden": card("f3e2b4", [("中華そば", 0.06, 0.14, 0.88, 0.7, "reggae", red)], red),
        "zebra": zebra,
        "noren_indigo": lambda w, h: noren(w, h, "1b2d4f", "e6dfcc", "やきとり", "brush"),
        "noren_red": lambda w, h: noren(w, h, "a3241a", cream, "中華そば", "reggae"),
        "noren_white": lambda w, h: noren(w, h, "ddd3b8", "1b2430", "御食事処", "mincho"),
        "awning": awning, "valance": valance, "crate": crate,
        **{f"poster_{i}": (lambda w, h, i=i: poster(i, w, h)) for i in range(6)},
        **{f"pole_ad_{i}": (lambda w, h, i=i: pole_ad(i, w, h)) for i in range(4)},
        "tram_sign": tram_sign, "tram_lines": tram_lines, "works_sign": works_sign, "works_board": works_board,
        "post_label": post_label, "beer_label": beer_label, "typhoon_notice": notice,
    }
    assert set(make) == set(PRINT), set(make) ^ set(PRINT)
    colour, arm = np.full((SIZE, SIZE, 3), 0.3), np.tile(np.array([1, 0.7, 0.0]), (SIZE, SIZE, 1))
    normal = np.tile(np.array([0.5, 0.5, 1.0]), (SIZE, SIZE, 1))
    for name, (x, y, w, h) in PRINT.items():
        im = make[name](w, h).im.filter(ImageFilter.GaussianBlur(0.6)).resize((w, h), Image.LANCZOS)
        c = np.asarray(im, float) / 255
        raw = c
        soot = step(noise(h, w, 14, 200) + noise(h, w, 90, 90) * 0.6, 0.3, 1.8)
        c = c * (1 + 0.04 * noise(h, w, 120, 120))[..., None]
        yy, xx = np.mgrid[0:h, 0:w]
        near = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
        rim = 1 - step(near + noise(h, w, 12, 12) * 4, 0, 12)
        if name.startswith(("noren", "awning", "valance")):
            t = weave(h, w)
            c = mix(c * (1 + 0.05 * t)[..., None], (0.2, 0.18, 0.15), soot * 0.22 + rim * 0.12)
            hgt, r = t * 0.5 + noise(h, w, 18, 90) * 2.0, np.full((h, w), 0.93)
        elif name.startswith("lantern"):  # bamboo hoops under paper
            ribs = np.abs(np.sin(yy / h * math.pi * 22))
            c = mix(c, c.mean(axis=(0, 1)) * 0.3, (1 - step(ribs, 0.0, 0.28)) * 0.5)
            c *= (1 + 0.05 * noise(h, w, 60, 3))[..., None]
            hgt, r, rim = ribs * 5, np.full((h, w), 0.8), rim * 0
        elif name.startswith(("poster", "typhoon")):  # pasted up: creased, dirty at the rim
            crease = step(np.abs(noise(h, w, 70, 70)), 0.0, 0.05)
            c = mix(c * (0.93 + 0.07 * crease)[..., None], (0.45, 0.41, 0.33), np.clip(rim * 0.5 + soot * 0.18, 0, 1))
            hgt, r = crease * 0.6, np.full((h, w), 0.82)
        elif name == "crate":  # stencilled on boards, half worn off
            wc, hgt, r, _, _ = STRIPS_WOOD["plank"](h, w)
            bg = np.array([int(CRATE[i:i + 2], 16) for i in (0, 2, 4)]) / 255
            ink_ = step(np.abs(raw - bg).sum(axis=2), 0.08, 0.3) * (0.86 - 0.5 * step(noise(h, w, 40, 3), 0.7, 1.4))
            c = wc * (1 - ink_)[..., None] + raw * ink_[..., None]
        else:  # enamel on steel, chipped at the rim
            chip = step(noise(h, w, 9, 9) + rim * 1.5, 1.9, 2.1)
            c = mix(c, (0.23, 0.12, 0.07), chip)
            c = mix(c, (0.25, 0.22, 0.18), soot * 0.28)
            hgt, r = -chip * 1.5, 0.30 + 0.3 * soot + 0.5 * chip
        colour[y:y + h, x:x + w] = c
        normal[y:y + h, x:x + w] = normal_of(hgt)
        arm[y:y + h, x:x + w] = np.dstack([1 - 0.25 * rim, np.clip(r, 0.05, 1), np.zeros((h, w))])
    save("print", colour, normal, arm)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    trim("wood", WOOD, STRIPS_WOOD)
    trim("metal", METAL, STRIPS_METAL)
    prints()
    print("painted", OUT)
