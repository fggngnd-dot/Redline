#!/usr/bin/env python3
"""Paints the valuables' printed and struck art (GemProject G1), all original:

  paper.png        2048 px atlas: Federal Reservation Notes ($100 and $20, front and
                   back), currency straps, a bearer bond, a property deed, a stock
                   certificate, a sealed envelope, a rare stamp, a cash-brick label,
                   deposit-bag canvas, a flash-drive label, the edge of a stack of notes
  metal_normal.png 1024 px atlas: relief of bar hallmarks and coin faces (as a normal map)
  metal_arm.png    the same atlas's occlusion / roughness / metal

The money is a parody of Kaskaw's own United Stakes of America: "Federal Reservation
Note", "In Debt We Trust", portraits of made-up founders (Ambrose Quill on the $100,
Horace Dunmore on the $20) engraved line by line, the Hall of Accounts on the back. No
real note, person or design is copied: GemProject's photos of real dollars stay out.

Fonts (SIL Open Font Licence, Google Fonts): Cinzel and UnifrakturMaguntia are
fetched into a cache the first time; Bebas Neue and Abril Fatface come from the game's
own assets. Plain Python 3 + Pillow + numpy:

  python3 tools/valuables/make_valuables_art.py [assets/models/valuables] [font cache]

Writes `atlas.txt` beside the images: every slot's pixel rectangle, which
make_valuables_kit.py reads to lay out its UVs.
"""

import math
import os
import random
import sys
import urllib.request

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "assets", "models", "valuables")
CACHE = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "out", "fontcache")
GAME_FONTS = [os.path.join(ROOT, "out", "build", p, "bin", "assets", "fonts") for p in ("unix-release", "x64-release", "unix-debug")]

FETCH = {
    "cinzel": "https://raw.githubusercontent.com/google/fonts/main/ofl/cinzel/Cinzel%5Bwght%5D.ttf",
    "fraktur": "https://raw.githubusercontent.com/google/fonts/main/ofl/unifrakturmaguntia/UnifrakturMaguntia-Book.ttf",
    "bebas": "https://raw.githubusercontent.com/google/fonts/ff5f6bca9517e1875f133deba6cc680c1212a936/ofl/bebasneue/BebasNeue-Regular.ttf",
    "abril": "https://raw.githubusercontent.com/google/fonts/ff5f6bca9517e1875f133deba6cc680c1212a936/ofl/abrilfatface/AbrilFatface-Regular.ttf",
    "barlow": "https://raw.githubusercontent.com/google/fonts/ff5f6bca9517e1875f133deba6cc680c1212a936/ofl/barlow/Barlow-SemiBold.ttf",
    "script": "https://raw.githubusercontent.com/google/fonts/main/ofl/herrvonmuellerhoff/HerrVonMuellerhoff-Regular.ttf",
}


def font_file(key):
    os.makedirs(CACHE, exist_ok=True)
    path = os.path.join(CACHE, key + ".ttf")
    if not os.path.exists(path):
        urllib.request.urlretrieve(FETCH[key], path)
    return path


_fonts = {}


def F(key, size):
    k = (key, int(size))
    if k not in _fonts:
        _fonts[k] = ImageFont.truetype(font_file(key), int(size))
    return _fonts[k]


RNG = random.Random(1907)

# ---------------------------------------------------------------- engraving helpers


def hatch(dark, period=3.2, angle=0.0, wave=0.0, wave_len=60.0, ink=1.0):
    """Line engraving of a darkness map (0 paper .. 1 ink): parallel lines whose width
    follows the darkness, as a burin cuts them. Returns ink coverage 0..1."""
    h, w = dark.shape
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    c, s = math.cos(angle), math.sin(angle)
    u = -x * s + y * c
    v = x * c + y * s
    u = u + wave * np.sin(v / wave_len * 2 * math.pi)
    phase = (u / period) % 1.0
    width = np.clip(dark, 0.0, 1.0) * 0.5
    dist = np.abs(phase - 0.5)
    cov = np.clip((width - dist) * period * 1.6 + 0.5, 0.0, 1.0)
    return cov * ink


def cross_hatch(dark, period=3.2):
    a = hatch(dark, period, 0.35)
    b = hatch(np.clip(dark * 1.6 - 0.6, 0, 1), period, -0.6)
    return np.maximum(a, b)


def blur_mask(mask, r):
    img = Image.fromarray((np.clip(mask, 0, 1) * 255).astype(np.uint8))
    return np.asarray(img.filter(ImageFilter.GaussianBlur(r)), dtype=np.float32) / 255.0


def shade_from_mask(mask, r, light=(-0.6, -0.7)):
    """A pillow-like height from a mask, lit from the upper left: the engraver's modelling."""
    hgt = blur_mask(mask, r)
    gy, gx = np.gradient(hgt)
    nx, ny = -gx * r * 1.4, -gy * r * 1.4
    nz = np.ones_like(nx)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    lx, ly = light
    lz = 0.6
    ln = math.sqrt(lx * lx + ly * ly + lz * lz)
    lam = (nx * lx + ny * ly + nz * lz) / (n * ln)
    return np.clip(lam, 0, 1), hgt


def guilloche(w, h, cx, cy, r0, r1, petals, turns, lines=40, width=1.0):
    """A rosette of interlaced sine loops, the anti-copy pattern of every banknote."""
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    for k in range(lines):
        ph = k / lines * 2 * math.pi
        pts = []
        for i in range(721):
            t = i / 720 * 2 * math.pi * turns
            r = r0 + (r1 - r0) * (0.5 + 0.5 * math.sin(petals * t / turns + ph))
            pts.append((cx + r * math.cos(t / turns + ph * 0.05), cy + r * math.sin(t / turns + ph * 0.05)))
        d.line(pts, fill=255, width=max(1, int(width)))
    return np.asarray(img, dtype=np.float32) / 255.0


def wave_band(w, h, count, amp, freq, width=1):
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    for k in range(count):
        y0 = (k + 0.5) / count * h
        pts = [(x, y0 + amp * math.sin(x * freq + k * 0.7) * math.sin(x * freq * 0.21 + k)) for x in range(0, w + 1, 2)]
        d.line(pts, fill=255, width=width)
    return np.asarray(img, dtype=np.float32) / 255.0


def compose(base_rgb, layers):
    """base: HxWx3 float paper; layers: list of (coverage HxW, rgb ink)."""
    out = base_rgb.copy()
    for cov, ink in layers:
        a = cov[..., None]
        out = out * (1 - a) + np.array(ink, np.float32)[None, None, :] * a
    return out


def to_img(arr):
    return Image.fromarray((np.clip(arr, 0, 1) * 255).astype(np.uint8))


def text_mask(w, h, items):
    """items: (text, font, (x, y), anchor). White on black."""
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    for text, font, at, anchor in items:
        d.text(at, text, font=font, fill=255, anchor=anchor)
    return np.asarray(img, dtype=np.float32) / 255.0


def paper(w, h, tint, fibres=True, seed=0):
    rng = np.random.default_rng(seed)
    base = np.ones((h, w, 3), np.float32) * np.array(tint, np.float32)
    grain = rng.normal(0, 1, (h, w)).astype(np.float32)
    grain = blur_mask(grain * 0.5 + 0.5, 1.2) - 0.5
    base *= (1 + grain[..., None] * 0.05)
    if fibres:  # the red and blue security fibres of note paper
        img = Image.new("RGB", (w, h), (0, 0, 0))
        d = ImageDraw.Draw(img)
        for _ in range(int(w * h / 5000)):
            x, y = rng.uniform(0, w), rng.uniform(0, h)
            a = rng.uniform(0, math.pi)
            L = rng.uniform(4, 11)
            col = (190, 40, 40) if rng.random() < 0.5 else (40, 60, 190)
            d.line([(x, y), (x + L * math.cos(a), y + L * math.sin(a))], fill=col, width=1)
        f = np.asarray(img, np.float32) / 255.0
        m = (f.sum(axis=2) > 0)[..., None] * 0.35
        base = base * (1 - m) + f * m
    return base


# ---------------------------------------------------------------- the founders, engraved


PORTRAITS = os.path.join(HERE, "portraits")


def render_source(which, w, h):
    """A clay render from Blender (tools/valuables/render_portraits.py for the founders,
    render_hall.py for the Hall of Accounts): light, alpha and depth (near = bright),
    fitted to w x h. Float arrays 0..1."""
    shade = Image.open(os.path.join(PORTRAITS, which + "_shade.png")).convert("LA")
    depth = Image.open(os.path.join(PORTRAITS, which + "_depth.png")).convert("L")
    shade = shade.resize((w, h), Image.LANCZOS)
    depth = depth.resize((w, h), Image.LANCZOS)
    la = np.asarray(shade, np.float32) / 255.0
    return la[..., 0], la[..., 1], np.asarray(depth, np.float32) / 255.0


def burin(tone, angle, push, period, ss, x, y):
    """One family of engraved lines: parallel cuts at `angle` whose width follows `tone`
    (0 paper .. 1 ink) and whose phase is pushed by `push` (pixels) so they ride the form."""
    c, s_ = math.cos(angle), math.sin(angle)
    u = y * c - x * s_ + push
    phase = (u / period) % 1.0
    width = np.clip(tone, 0.0, 1.0) * 0.5
    return np.clip((width - np.abs(phase - 0.5)) * period * 1.5 / ss + 0.5, 0.0, 1.0)


def engrave(which, w, h, ground="oval", ss=3, bend=46.0, contrast=1.25, seed=17):
    """A line engraving of a rendered model, the way a siderographer cuts a note's
    vignette: parallel burin lines that swell in the shadows and bend over the form
    (their phase is pushed by the surface's depth), a second family crossing them in the
    darks and a third in the deepest, stipple in the half lights, a fine outline, and a
    ruled ground: an oval darkening toward its rim behind a portrait, or a sky of level
    lines, darker overhead, behind a building. Drawn at ss times the size and filtered
    down so the lines keep their weight without stair steps."""
    W, H = w * ss, h * ss
    lum, alpha, depth = render_source(which, W, H)
    depth = blur_mask(depth, 2 * ss)
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    inside = alpha > 0.5
    dark = np.clip((1.0 - lum - 0.08) * contrast, 0.0, 1.0) ** 0.9
    dark = np.where(inside, 0.04 + dark * 0.92, 0.0)
    if ground == "oval":
        # a bust fades out at the bottom into the oval's ground, as on old notes
        fade = np.clip((y / H - 0.8) / 0.14, 0.0, 1.0)
        dark = dark * (1.0 - fade * 0.65)
    push = depth * bend * ss
    period = 3.1 * ss
    first = burin(dark, 0.42, push, period, ss, x, y)
    second = burin(np.clip(dark * 1.7 - 0.75, 0, 1), -0.55, push * 0.6, period * 1.05, ss, x, y)
    third = burin(np.clip(dark * 2.2 - 1.55, 0, 1), 1.25, push * 0.3, period * 0.95, ss, x, y)
    rng = np.random.default_rng(seed)
    dots = (rng.random((H, W)) < (np.clip(dark - 0.12, 0, 0.25) * 0.05)).astype(np.float32)
    dots = np.clip(blur_mask(dots, 0.6 * ss) * 3.0, 0, 1)
    fig = np.maximum(np.maximum(first, second), np.maximum(third, dots)) * inside
    edge = blur_mask(alpha, 0.8 * ss)
    gy, gx = np.gradient(edge)
    outline = np.clip(np.sqrt(gx * gx + gy * gy) * 2.2 * ss, 0, 1) * 0.8
    if ground == "oval":
        outline *= 1.0 - np.clip((y / H - 0.82) / 0.1, 0.0, 1.0)
        r = np.sqrt(((x - W / 2) / (W / 2)) ** 2 + ((y - H / 2) / (H / 2)) ** 2)
        halo = blur_mask(alpha, 14 * ss)
        bg_tone = np.clip(0.32 + 0.55 * r ** 2.5 - halo * 0.22, 0.05, 0.92)
        ground_cov = np.maximum(burin(bg_tone, 0.0, 0.0, 2.6 * ss, ss, x, y),
                                burin(np.clip(bg_tone * 1.8 - 0.9, 0, 1), math.pi / 2, 0.0, 2.6 * ss, ss, x, y))
        keep = r < 1.0
    else:
        # sky: level lines, heavier overhead and paling to nothing at the horizon
        sky = 0.42 * np.clip(1.0 - y / (H * 0.75), 0.0, 1.0) ** 1.6
        ground_cov = burin(sky, 0.0, 0.0, 2.6 * ss, ss, x, y)
        keep = np.ones_like(inside)
    cov = np.maximum(np.maximum(fig, ground_cov * ~inside), outline) * keep
    small = Image.fromarray((np.clip(cov, 0, 1) * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS)
    return np.asarray(small, np.float32) / 255.0


def engraved_portrait(w, h, which):
    return engrave(which, w, h, "oval", seed=17 if which == "quill" else 23)


def hall_of_accounts(w, h):
    """The back's vignette: the made-up domed Hall of Accounts (render_hall.py), engraved."""
    return engrave("hall", w, h, "sky", bend=30.0, contrast=1.35, seed=5)


def seal(size, ring_text, centre_text, inner):
    img = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(img)
    c = size / 2
    d.ellipse([2, 2, size - 3, size - 3], outline=255, width=max(2, size // 40))
    d.ellipse([size * 0.17, size * 0.17, size * 0.83, size * 0.83], outline=255, width=max(1, size // 60))
    for k in range(72):  # sawtooth rim
        a0 = k / 72 * 2 * math.pi
        a1 = (k + 0.5) / 72 * 2 * math.pi
        d.polygon([(c + c * 0.98 * math.cos(a0), c + c * 0.98 * math.sin(a0)),
                   (c + c * 0.9 * math.cos((a0 + a1) / 2), c + c * 0.9 * math.sin((a0 + a1) / 2)),
                   (c + c * 0.98 * math.cos(a1), c + c * 0.98 * math.sin(a1))], fill=255)
    f = F("cinzel", size * 0.085)
    n = len(ring_text)
    for i, ch in enumerate(ring_text):
        a = -math.pi * 0.95 + i / max(n - 1, 1) * math.pi * 1.9
        x, y = c + c * 0.72 * math.cos(a - math.pi / 2), c + c * 0.72 * math.sin(a - math.pi / 2)
        g = Image.new("L", (int(size * 0.14), int(size * 0.14)), 0)
        ImageDraw.Draw(g).text((g.width / 2, g.height / 2), ch, font=f, fill=255, anchor="mm")
        g = g.rotate(-math.degrees(a), resample=Image.BICUBIC)
        img.paste(255, (int(x - g.width / 2), int(y - g.height / 2)), g)
    d.text((c, c), centre_text, font=F(inner, size * 0.32), fill=255, anchor="mm")
    return np.asarray(img, dtype=np.float32) / 255.0


def signature(w, h, name):
    """A made-up official's signature: their name in a fast copperplate hand, a flourish under it."""
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    f = fit_font("script", name, w * 0.95, h * 0.85)
    d.text((w * 0.5, h * 0.5), name, font=f, fill=255, anchor="mm")
    x0, x1 = w * 0.08, w * 0.92
    pts = [(x0 + (x1 - x0) * t, h * 0.86 - math.sin(t * math.pi) * h * 0.06) for t in np.linspace(0, 1, 40)]
    d.line(pts, fill=255, width=max(1, h // 30))
    return np.asarray(img, dtype=np.float32) / 255.0


def fit_font(key, text, max_w, size):
    """The font at `size`, or smaller until `text` fits in max_w pixels."""
    size = int(size)
    while size > 6:
        f = F(key, size)
        l, t, r, b = f.getbbox(text)
        if r - l <= max_w:
            return f
        size -= 1
    return F(key, 6)


def paste(canvas_cov, layer, x, y):
    h, w = layer.shape
    region = canvas_cov[y:y + h, x:x + w]
    np.maximum(region, layer[:region.shape[0], :region.shape[1]], out=region)


# ---------------------------------------------------------------- notes


NOTES = {
    100: {"word": "ONE HUNDRED DOLLARS", "who": "quill", "name": "AMBROSE QUILL", "ink": (0.11, 0.18, 0.15),
          "tint": (0.87, 0.9, 0.84), "accent": (0.16, 0.5, 0.52), "shift": (0.55, 0.38, 0.16), "thread": (0.78, 0.6, 0.2),
          "letter": "G", "dist": "7"},
    20: {"word": "TWENTY DOLLARS", "who": "dunmore", "name": "HORACE DUNMORE", "ink": (0.12, 0.17, 0.13),
         "tint": (0.9, 0.9, 0.81), "accent": (0.78, 0.55, 0.4), "shift": (0.2, 0.42, 0.3), "thread": (0.55, 0.62, 0.68),
         "letter": "G", "dist": "7"},
}
TREASURER, SECRETARY = "Imogen Halvorsen", "Cyrus Wexmoor"  # made-up officials
SIGNERS = [("Wendell Ashcombe", "Prudence Calloway"), ("Mortimer Vane", "Odessa Brightwater"),
           ("Lucius Penhallow", "Greta Lindqvist"), ("Silas Merriweather", "Harriet Okonedo")]


def frame(W, H, value):
    """The border every note shares: a ruled double line, a lattice band between two rules,
    microtext along the top and bottom edges."""
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    m = int(H * 0.04)
    band = int(H * 0.035)
    d.rectangle([m, m, W - m, H - m], outline=255, width=2)
    d.rectangle([m + band, m + band, W - m - band, H - m - band], outline=255, width=1)
    cov = np.asarray(img, np.float32) / 255.0
    # the lattice: two families of sine lines crossing inside the band
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    inner = (x > m + 2) & (x < W - m - 2) & (y > m + 2) & (y < H - m - 2)
    inside = (x > m + band - 1) & (x < W - m - band + 1) & (y > m + band - 1) & (y < H - m - band + 1)
    ring = inner & ~inside
    t = x + y
    lat = np.maximum(np.clip(1.4 - np.abs(((t / 5.0 + 0.8 * np.sin(x / 9.0)) % 1.0) - 0.5) * 6, 0, 1),
                     np.clip(1.4 - np.abs((((x - y) / 5.0 + 0.8 * np.sin(y / 9.0)) % 1.0) - 0.5) * 6, 0, 1))
    cov = np.maximum(cov, lat * ring * 0.75)
    micro = Image.new("L", (W, H), 0)
    dm = ImageDraw.Draw(micro)
    mf = F("barlow", max(6, int(H * 0.017)))
    s = ("THE UNITED STAKES OF AMERICA " + str(value) + " ") * 40
    dm.text((m + band + 4, m + band + 2), s, font=mf, fill=210)
    dm.text((m + band + 4, H - m - band - 2), s, font=mf, fill=210, anchor="ls")
    cov = np.maximum(cov, (np.asarray(micro, np.float32) / 255.0) * (x < W - m - band - 4))
    return cov, m + band


def note_front(value, W, H, seed):
    """The face: title over a portrait in its oval, the Federal Reservation Bank's seal and the
    Treasurer's signature on the left, the Treasury's seal and the Secretary's signature on the
    right, serials upper right and lower left, a colour-shifting numeral in the lower right,
    a security thread through the left."""
    n = NOTES[value]
    ink = n["ink"]
    base = paper(W, H, n["tint"], seed=seed)
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    wash = np.exp(-(((x - W * 0.5) / (W * 0.33)) ** 2 + ((y - H * 0.5) / (H * 0.55)) ** 2)) * 0.45
    base = compose(base, [(wash, n["accent"])])
    # the printed background: fine waves and three light rosettes, under everything
    g1 = guilloche(W, H, W * 0.5, H * 0.52, H * 0.2, H * 0.46, 13, 7, 30, 1)
    g2 = guilloche(W, H, W * 0.2, H * 0.53, H * 0.05, H * 0.16, 9, 5, 18, 1)
    g3 = guilloche(W, H, W * 0.79, H * 0.5, H * 0.05, H * 0.15, 11, 5, 18, 1)
    waves = wave_band(W, H, 70, H * 0.01, 0.045)
    layers = [(waves * 0.14, n["accent"]), (g1 * 0.16, n["accent"]), (g2 * 0.22, n["accent"]), (g3 * 0.22, n["accent"])]
    cov, inset = frame(W, H, value)
    # the portrait in its oval, with a ribbon for the name under it
    ph = int(H * 0.6)
    pw = int(ph * 0.81)
    px, py = int(W * 0.5 - pw / 2), int(H * 0.19)
    paste(cov, engraved_portrait(pw, ph, n["who"]), px, py)
    ov = Image.new("L", (W, H), 0)
    do = ImageDraw.Draw(ov)
    do.ellipse([px - 6, py - 6, px + pw + 6, py + ph + 6], outline=255, width=3)
    do.ellipse([px - 11, py - 11, px + pw + 11, py + ph + 11], outline=255, width=1)
    rw, ry = pw * 0.78, py + ph + 4
    do.rectangle([W / 2 - rw / 2, ry - H * 0.035, W / 2 + rw / 2, ry + H * 0.035], fill=0, outline=255, width=1)
    cov = np.maximum(cov, np.asarray(ov, np.float32) / 255.0)
    clear = Image.new("L", (W, H), 0)
    ImageDraw.Draw(clear).rectangle([W / 2 - rw / 2 + 1, ry - H * 0.035 + 1, W / 2 + rw / 2 - 1, ry + H * 0.035 - 1], fill=255)
    cov *= 1.0 - np.asarray(clear, np.float32) / 255.0
    L = W * 0.205  # the left column's middle
    R = W * 0.795  # the right column's
    colw = W * 0.27
    items = [
        ("THE UNITED STAKES OF AMERICA", fit_font("cinzel", "THE UNITED STAKES OF AMERICA", W * 0.62, H * 0.075), (W * 0.5, H * 0.125), "mm"),
        (n["name"], fit_font("cinzel", n["name"], rw * 0.9, H * 0.04), (W * 0.5, ry), "mm"),
        (n["word"], fit_font("cinzel", n["word"], W * 0.42, H * 0.055), (W * 0.5, H * 0.875), "mm"),
        ("Federal Reservation Note", fit_font("fraktur", "Federal Reservation Note", colw, H * 0.075), (L, H * 0.23), "mm"),
        ("THIS NOTE IS LEGAL TENDER", F("barlow", H * 0.026), (L, H * 0.305), "mm"),
        ("FOR ALL DEBTS, PUBLIC, PRIVATE AND ILL-GOTTEN", fit_font("barlow", "FOR ALL DEBTS, PUBLIC, PRIVATE AND ILL-GOTTEN", colw, H * 0.026), (L, H * 0.34), "mm"),
        ("Treasurer of the United Stakes", F("barlow", H * 0.024), (W * 0.25, H * 0.815), "mm"),
        ("Secretary of the Treasury", F("barlow", H * 0.024), (R, H * 0.71), "mm"),
        ("SERIES 2026", F("cinzel", H * 0.028), (R, H * 0.33), "mm"),
        (str(value), F("cinzel", H * 0.13), (inset + W * 0.055, inset + H * 0.085), "mm"),
        (str(value), F("cinzel", H * 0.13), (W - inset - W * 0.055, inset + H * 0.085), "mm"),
        (str(value), F("cinzel", H * 0.13), (inset + W * 0.055, H - inset - H * 0.085), "mm"),
    ]
    cov = np.maximum(cov, text_mask(W, H, items))
    paste(cov, signature(int(W * 0.16), int(H * 0.09), TREASURER), int(W * 0.25 - W * 0.08), int(H * 0.705))
    paste(cov, signature(int(W * 0.16), int(H * 0.09), SECRETARY), int(R - W * 0.08), int(H * 0.6))
    s1 = int(H * 0.23)
    paste(cov, seal(s1, "FEDERAL RESERVATION BANK OF SHY TOWN", n["letter"], "cinzel"), int(L - s1 / 2), int(H * 0.38))
    layers.append((cov, ink))
    tre = np.zeros((H, W), np.float32)
    s2 = int(H * 0.22)
    paste(tre, seal(s2, "THE DEPARTMENT OF THE TREASURY 1847", "$", "abril"), int(R - s2 / 2), int(H * 0.4))
    layers.append((tre * 0.9, (0.16, 0.42, 0.22)))
    serial = "%s%s %08d %s" % (n["letter"], "BCDEFKL"[seed % 7], RNG.randrange(10 ** 7, 10 ** 8), "ABCDEF"[seed % 6])
    sf = F("bebas", H * 0.062)
    layers.append((text_mask(W, H, [(serial, sf, (R, H * 0.26), "mm"), (serial, sf, (L, H * 0.655), "mm")]), (0.14, 0.4, 0.2)))
    # the colour-shifting numeral (copper turning green as the note tilts: here, its face colour)
    num = text_mask(W, H, [(str(value), F("abril", H * 0.17), (W * 0.865, H * 0.82), "mm")])
    layers.append((num * 0.92, n["shift"]))
    thread = np.zeros((H, W), np.float32)
    tx = int(W * 0.345)
    thread[inset:H - inset, tx:tx + max(3, W // 240)] = 0.4
    layers.append((thread, n["thread"]))
    return compose(base, layers)


def note_back(value, W, H, seed):
    """The back: the Hall of Accounts in a ruled panel, the motto over it, numerals in the
    corners and a large one on the right."""
    n = NOTES[value]
    base = paper(W, H, n["tint"], seed=seed + 1)
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    g = guilloche(W, H, W * 0.5, H * 0.5, H * 0.22, H * 0.48, 17, 9, 34, 1)
    waves = wave_band(W, H, 60, H * 0.012, 0.03)
    layers = [(waves * 0.16, n["accent"]), (g * 0.14, n["accent"])]
    cov, inset = frame(W, H, value)
    vw, vh = int(W * 0.5), int(H * 0.5)
    vx, vy = int(W * 0.46 - vw / 2), int(H * 0.27)
    paste(cov, hall_of_accounts(vw, vh), vx, vy)
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    d.rectangle([vx - 5, vy - 5, vx + vw + 5, vy + vh + 5], outline=255, width=2)
    d.rectangle([vx - 9, vy - 9, vx + vw + 9, vy + vh + 9], outline=255, width=1)
    cov = np.maximum(cov, np.asarray(img, np.float32) / 255.0)
    cx = vx + vw / 2
    items = [
        ("THE UNITED STAKES OF AMERICA", fit_font("cinzel", "THE UNITED STAKES OF AMERICA", W * 0.6, H * 0.075), (cx, H * 0.13), "mm"),
        ("IN DEBT WE TRUST", F("cinzel", H * 0.045), (cx, H * 0.215), "mm"),
        ("HALL OF ACCOUNTS", F("cinzel", H * 0.038), (cx, vy + vh + H * 0.05), "mm"),
        (n["word"], fit_font("cinzel", n["word"], W * 0.42, H * 0.055), (cx, H * 0.88), "mm"),
        (str(value), F("cinzel", H * 0.13), (inset + W * 0.055, inset + H * 0.085), "mm"),
        (str(value), F("cinzel", H * 0.13), (W - inset - W * 0.055, inset + H * 0.085), "mm"),
        (str(value), F("cinzel", H * 0.13), (inset + W * 0.055, H - inset - H * 0.085), "mm"),
        (str(value), F("cinzel", H * 0.13), (W - inset - W * 0.055, H - inset - H * 0.085), "mm"),
    ]
    cov = np.maximum(cov, text_mask(W, H, items))
    layers.append((cov, n["ink"]))
    big = text_mask(W, H, [(str(value), fit_font("abril", str(value), W * 0.2, H * 0.34), (W * 0.84, H * 0.52), "mm")])
    layers.append((big * 0.85, n["accent"]))
    return compose(base, layers)


# ---------------------------------------------------------------- papers


def certificate(W, H, title, lines, seed, tint=(0.95, 0.92, 0.82), ink=(0.12, 0.16, 0.3), coupons=False, landscape=False):
    base = paper(W, H, tint, fibres=False, seed=seed)
    layers = []
    border = np.zeros((H, W), np.float32)
    g = guilloche(W, H, W * 0.5, H * 0.5, min(W, H) * 0.25, min(W, H) * 0.48, 21, 11, 30, 1)
    layers.append((g * 0.18, ink))
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    m = int(min(W, H) * 0.05)
    for k in range(3):
        d.rectangle([m + k * 6, m + k * 6, W - m - k * 6, H - m - k * 6], outline=255, width=3 if k == 1 else 1)
    # a band of interlaced waves inside the border
    band = wave_band(W - 2 * m, int(m * 0.9), 6, m * 0.12, 0.06)
    border = np.maximum(border, np.asarray(img, np.float32) / 255.0)
    paste(border, band, m, m + 20)
    paste(border, band, m, H - m - 20 - band.shape[0])
    items = [(title, F("fraktur", min(W, H) * 0.075), (W * 0.5, H * 0.16), "mm")]
    y = H * 0.27
    for text, size, font in lines:
        items.append((text, fit_font(font, text, W - 2 * m - 40, min(W, H) * size), (W * 0.5, y), "mm"))
        y += min(W, H) * size * 1.55
    cov = np.maximum(border, text_mask(W, H, items))
    if coupons:  # the coupons along the bottom, each with its date and dotted cut line
        cimg = Image.new("L", (W, H), 0)
        cd = ImageDraw.Draw(cimg)
        cy = H * 0.74
        cw = (W - 2 * m) / 6
        for i in range(6):
            x0 = m + i * cw
            cd.rectangle([x0 + 6, cy, x0 + cw - 6, H - m - 30], outline=255, width=1)
            cd.text((x0 + cw / 2, cy + 22), "COUPON %d" % (i + 1), font=F("barlow", W * 0.022), fill=255, anchor="mm")
            cd.text((x0 + cw / 2, cy + 50), "$1,250", font=F("cinzel", W * 0.03), fill=255, anchor="mm")
            cd.text((x0 + cw / 2, cy + 78), "JUNE 1, %d" % (2027 + i), font=F("barlow", W * 0.018), fill=255, anchor="mm")
        cov = np.maximum(cov, np.asarray(cimg, np.float32) / 255.0)
    names = SIGNERS[seed % len(SIGNERS)]
    paste(cov, signature(int(W * 0.25), int(H * 0.05), names[0]), int(W * 0.12), int(H * 0.62))
    paste(cov, signature(int(W * 0.25), int(H * 0.05), names[1]), int(W * 0.62), int(H * 0.62))
    sl = seal(int(min(W, H) * 0.2), "STATE OF KASKAW - CROOK COUNTY - RECORDED", "K", "fraktur")
    sc = np.zeros((H, W), np.float32)
    paste(sc, sl, int(W * 0.5 - sl.shape[1] / 2), int(H * 0.56))
    layers += [(cov, ink), (sc * 0.85, (0.55, 0.12, 0.1))]
    return compose(base, layers)


def envelope(W, H, seed):
    base = paper(W, H, (0.93, 0.89, 0.8), fibres=False, seed=seed)
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    d.text((W * 0.12, H * 0.25), "To be opened only by", font=F("abril", H * 0.09), fill=255)
    d.text((W * 0.12, H * 0.42), "my lawyer, Mr. D. Featherstone,", font=F("abril", H * 0.09), fill=255)
    d.text((W * 0.12, H * 0.59), "upon my death.  - R.V.", font=F("abril", H * 0.09), fill=255)
    cov = np.asarray(img, np.float32) / 255.0
    wax = np.zeros((H, W), np.float32)
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    r = np.sqrt((x - W * 0.85) ** 2 + (y - H * 0.5) ** 2)
    wax = np.clip((H * 0.2 - r) / 3, 0, 1)
    return compose(base, [(cov * 0.85, (0.1, 0.1, 0.25)), (wax, (0.55, 0.06, 0.06))])


def rare_stamp(W, H):
    """1869 Kaskaw Territory two-cent: a heron printed upside down in its frame."""
    base = np.ones((H, W, 3), np.float32) * np.array((0.94, 0.92, 0.85), np.float32)
    perf = np.zeros((H, W), np.float32)
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    for edge in (x, W - 1 - x, y, H - 1 - y):
        holes = (np.sin((y if edge is x or edge is W - 1 - x else x) / 4.2 * math.pi) > 0.4) & (edge < 3)
        perf = np.maximum(perf, holes.astype(np.float32))
    frame = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(frame)
    d.rectangle([7, 7, W - 8, H - 8], fill=255)
    d.rectangle([16, 26, W - 17, H - 30], fill=0)
    d.text((W / 2, 16), "KASKAW TERR.", font=F("cinzel", 11), fill=0, anchor="mm")
    d.text((W / 2, H - 18), "TWO CENTS", font=F("cinzel", 11), fill=0, anchor="mm")
    heron = Image.new("L", (W - 34, H - 58), 0)
    hd = ImageDraw.Draw(heron)
    hw, hh = heron.size
    hd.line([(hw * 0.5, hh * 0.9), (hw * 0.5, hh * 0.55)], fill=255, width=2)       # legs
    hd.ellipse([hw * 0.25, hh * 0.3, hw * 0.75, hh * 0.58], fill=255)               # body
    hd.line([(hw * 0.65, hh * 0.38), (hw * 0.72, hh * 0.15), (hw * 0.62, hh * 0.08)], fill=255, width=3)  # neck
    hd.line([(hw * 0.62, hh * 0.08), (hw * 0.38, hh * 0.1)], fill=255, width=2)    # bill
    heron = heron.rotate(180)  # the famous error
    f = np.asarray(frame, np.float32) / 255.0
    hmask = np.zeros((H, W), np.float32)
    hmask[29:29 + hh, 17:17 + hw] = np.asarray(heron, np.float32) / 255.0
    sky = hatch(np.full((H, W), 0.25, np.float32), 2.4) * (f == 0)
    out = compose(base, [(f, (0.62, 0.16, 0.14)), (sky * 0.6, (0.62, 0.16, 0.14)), (hmask, (0.12, 0.18, 0.4))])
    out = out * (1 - perf[..., None]) + perf[..., None] * np.array((0.2, 0.2, 0.2))
    return out


def strap_band(W, H, colour, text):
    base = np.ones((H, W, 3), np.float32) * np.array(colour, np.float32)
    txt = text_mask(W, H, [(text, F("bebas", H * 0.62), (W / 2, H / 2), "mm"),
                           ("FEDERAL RESERVATION", F("barlow", H * 0.22), (W * 0.12, H / 2), "mm"),
                           ("FEDERAL RESERVATION", F("barlow", H * 0.22), (W * 0.88, H / 2), "mm")])
    return compose(base, [(txt, (0.08, 0.06, 0.04))])


def note_edges(W, H):
    rng = np.random.default_rng(5)
    rows = np.clip(rng.normal(0.85, 0.06, H), 0, 1).astype(np.float32)
    shade = (rows[:, None] * np.ones((1, W), np.float32))
    shade *= 0.9 + 0.1 * (np.arange(H) % 2)[:, None]
    tint = np.array((0.84, 0.88, 0.8), np.float32)
    return shade[..., None] * tint


def canvas_weave(W, H):
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    weave = 0.5 + 0.25 * np.sin(x * 1.6) * np.sign(np.sin(y * 0.8)) + 0.25 * np.sin(y * 1.6) * np.sign(np.sin(x * 0.8))
    base = np.ones((H, W, 3), np.float32) * np.array((0.46, 0.42, 0.33), np.float32)
    base *= (0.8 + 0.3 * weave)[..., None]
    txt = text_mask(W, H, [("UNION LAKE BANK", F("bebas", H * 0.16), (W / 2, H * 0.38), "mm"),
                           ("DEPOSIT", F("bebas", H * 0.12), (W / 2, H * 0.56), "mm")])
    return compose(base, [(txt * 0.85, (0.1, 0.12, 0.28))])


def brick_label(W, H):
    base = np.ones((H, W, 3), np.float32) * np.array((0.96, 0.96, 0.94), np.float32)
    lines = [("FEDERAL RESERVATION", "bebas", 0.13, 0.14), ("BANK OF SHY TOWN", "bebas", 0.1, 0.27),
             ("$100 x 1000", "abril", 0.13, 0.46), ("$100,000", "abril", 0.16, 0.64), ("G7 - 2026 - 04418", "barlow", 0.07, 0.84)]
    txt = text_mask(W, H, [(t, F(f, H * s), (W / 2, H * y), "mm") for t, f, s, y in lines])
    bars = np.zeros((H, W), np.float32)
    rng = random.Random(3)
    x = W * 0.12
    while x < W * 0.88:  # barcode
        bw = rng.choice([1, 2, 3])
        if rng.random() < 0.55:
            bars[int(H * 0.72):int(H * 0.78), int(x):int(x) + bw] = 1
        x += bw + 1
    return compose(base, [(txt, (0.05, 0.05, 0.05)), (bars, (0.05, 0.05, 0.05))])


def drive_label(W, H):
    base = np.ones((H, W, 3), np.float32) * np.array((0.92, 0.9, 0.84), np.float32)
    txt = text_mask(W, H, [("LEDGER 2", F("abril", H * 0.34), (W / 2, H * 0.36), "mm"),
                           ("DO NOT COPY", F("abril", H * 0.24), (W / 2, H * 0.72), "mm")])
    return compose(base, [(txt, (0.05, 0.05, 0.3))])


# ---------------------------------------------------------------- struck metal (relief)


def watch_dial(S, kind):
    """Watch faces. 'pocket': white enamel, black Roman hours, a railway minute track, a small
    seconds dial at six, signed by a made-up Shy Town maker. 'wrist': the Kronwell Meridian's
    deep blue sunburst with applied baton indices, a date window and its lume dots."""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    c = S / 2
    r = np.sqrt((x - c) ** 2 + (y - c) ** 2) / c
    a = np.arctan2(y - c, x - c)
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    if kind == "pocket":
        base = np.stack([np.full((S, S), 0.96), np.full((S, S), 0.95), np.full((S, S), 0.9)], -1).astype(np.float32)
        base *= (1.0 - 0.05 * r[..., None] ** 4)
        for i in range(60):  # the minute track
            t = i / 60 * 2 * math.pi
            r0, r1 = (0.8, 0.9) if i % 5 == 0 else (0.84, 0.9)
            d.line([(c + c * r0 * math.sin(t), c - c * r0 * math.cos(t)), (c + c * r1 * math.sin(t), c - c * r1 * math.cos(t))],
                   fill=255, width=max(1, S // 170))
        d.ellipse([c - c * 0.9, c - c * 0.9, c + c * 0.9, c + c * 0.9], outline=255, width=max(1, S // 200))
        d.ellipse([c - c * 0.84, c - c * 0.84, c + c * 0.84, c + c * 0.84], outline=255, width=max(1, S // 260))
        romans = ["XII", "I", "II", "III", "IIII", "V", "VI", "VII", "VIII", "IX", "X", "XI"]
        f = F("cinzel", S * 0.085)
        for i, txt in enumerate(romans):
            if i == 6:
                continue  # the seconds dial sits there
            t = i / 12 * 2 * math.pi
            g = Image.new("L", (int(S * 0.2), int(S * 0.2)), 0)
            ImageDraw.Draw(g).text((g.width / 2, g.height / 2), txt, font=f, fill=255, anchor="mm")
            g = g.rotate(-math.degrees(t), resample=Image.BICUBIC)
            px, py = c + c * 0.66 * math.sin(t), c - c * 0.66 * math.cos(t)
            img.paste(255, (int(px - g.width / 2), int(py - g.height / 2)), g)
        sx, sy, sr = c, c + c * 0.45, c * 0.2
        d.ellipse([sx - sr, sy - sr, sx + sr, sy + sr], outline=255, width=max(1, S // 260))
        for i in range(12):
            t = i / 12 * 2 * math.pi
            d.line([(sx + sr * 0.8 * math.sin(t), sy - sr * 0.8 * math.cos(t)), (sx + sr * math.sin(t), sy - sr * math.cos(t))], fill=255, width=1)
        d.text((c, c - c * 0.32), "H. ASHBY & SONS", font=F("cinzel", S * 0.045), fill=255, anchor="mm")
        d.text((c, c - c * 0.22), "SHY TOWN", font=F("cinzel", S * 0.032), fill=255, anchor="mm")
        ink = np.asarray(img, np.float32)[..., None] / 255.0
        return base * (1 - ink) + np.array([0.06, 0.06, 0.07], np.float32) * ink
    # the wristwatch: sunburst blue, brighter along a band that turns with the light
    burst = 0.5 + 0.5 * np.cos(2 * a) * 0.35 + 0.08 * np.sin(a * 90)
    blue = np.stack([0.03 + 0.05 * burst, 0.08 + 0.1 * burst, 0.22 + 0.22 * burst], -1).astype(np.float32)
    blue *= (1.0 - 0.35 * r[..., None] ** 3)
    for i in range(12):
        t = i / 12 * 2 * math.pi
        if i == 3:
            continue  # the date window
        r0, r1 = (0.6, 0.86) if i % 3 else (0.56, 0.88)
        wdt = S * (0.028 if i % 3 else 0.04)
        x0, y0 = c + c * r0 * math.sin(t), c - c * r0 * math.cos(t)
        x1, y1 = c + c * r1 * math.sin(t), c - c * r1 * math.cos(t)
        d.line([(x0, y0), (x1, y1)], fill=255, width=int(wdt))
    for i in range(60):
        t = i / 60 * 2 * math.pi
        d.line([(c + c * 0.9 * math.sin(t), c - c * 0.9 * math.cos(t)), (c + c * 0.95 * math.sin(t), c - c * 0.95 * math.cos(t))], fill=170, width=1)
    d.text((c, c - c * 0.3), "KRONWELL", font=F("cinzel", S * 0.06), fill=255, anchor="mm")
    d.text((c, c + c * 0.3), "MERIDIAN", font=F("barlow", S * 0.04), fill=230, anchor="mm")
    d.text((c, c + c * 0.4), "AUTOMATIC  200 m", font=F("barlow", S * 0.03), fill=200, anchor="mm")
    ink = np.asarray(img, np.float32)[..., None] / 255.0
    out = blue * (1 - ink) + np.array([0.9, 0.9, 0.92], np.float32) * ink
    # the date window at three: a white wheel with "17"
    w = Image.new("L", (S, S), 0)
    dw = ImageDraw.Draw(w)
    wx, wy = c + c * 0.72, c
    dw.rectangle([wx - S * 0.045, wy - S * 0.035, wx + S * 0.045, wy + S * 0.035], fill=255)
    win = np.asarray(w, np.float32)[..., None] / 255.0
    out = out * (1 - win) + np.array([0.95, 0.95, 0.93], np.float32) * win
    t = Image.new("L", (S, S), 0)
    ImageDraw.Draw(t).text((wx, wy), "17", font=F("barlow", S * 0.05), fill=255, anchor="mm")
    num = np.asarray(t, np.float32)[..., None] / 255.0
    return out * (1 - num) + np.array([0.05, 0.05, 0.05], np.float32) * num


def coin_relief(S, kind):
    """A coin face's height (0..1): rim, beads, legend, and a design in the middle."""
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    c = S / 2
    d.ellipse([S * 0.03, S * 0.03, S * 0.97, S * 0.97], fill=40)   # field
    d.ellipse([S * 0.03, S * 0.03, S * 0.97, S * 0.97], outline=255, width=int(S * 0.035))  # rim
    for k in range(90):  # bead ring
        a = k / 90 * 2 * math.pi
        x, y = c + S * 0.42 * math.cos(a), c + S * 0.42 * math.sin(a)
        d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=200)
    legend = {"gold_ob": "KASKAW EAGLE - 1 OZ FINE GOLD -", "gold_rev": "STATE OF KASKAW - IN DEBT WE TRUST -",
              "silver_ob": "LAKESHORE DOLLAR - ONE OUNCE .999 SILVER -", "silver_rev": "SHY TOWN - THE UNITED STAKES -",
              "old_ob": "THE UNITED STAKES OF AMERICA - 1907 -", "old_rev": "TWENTY DOLLARS - IN DEBT WE TRUST -"}[kind]
    f = F("cinzel", S * 0.065)
    n = len(legend)
    for i, ch in enumerate(legend):
        a = i / n * 2 * math.pi - math.pi / 2
        x, y = c + S * 0.35 * math.cos(a), c + S * 0.35 * math.sin(a)
        g = Image.new("L", (int(S * 0.1), int(S * 0.1)), 0)
        ImageDraw.Draw(g).text((g.width / 2, g.height / 2), ch, font=f, fill=255, anchor="mm")
        g = g.rotate(-math.degrees(a) - 90, resample=Image.BICUBIC)
        img.paste(220, (int(x - g.width / 2), int(y - g.height / 2)), g)
    inner = Image.new("L", (S, S), 0)
    di = ImageDraw.Draw(inner)
    if kind.endswith("_ob"):
        if kind.startswith("silver"):  # the Shy Town skyline over the lake
            rng = random.Random(4)
            x = S * 0.24
            while x < S * 0.76:
                bw = rng.uniform(S * 0.03, S * 0.06)
                top = rng.uniform(S * 0.3, S * 0.55)
                if abs(x - S * 0.47) < S * 0.03:
                    top = S * 0.22  # Sentinel Tower
                di.rectangle([x, top, x + bw, S * 0.62], fill=230)
                x += bw + 1
            for k in range(4):
                di.line([(S * 0.24, S * (0.66 + k * 0.03)), (S * 0.76, S * (0.66 + k * 0.03))], fill=150, width=2)
        else:  # a heron in flight over Lake Kaskaw (gold) / a standing heron (old)
            di.ellipse([S * 0.36, S * 0.4, S * 0.62, S * 0.52], fill=240)
            di.polygon([(S * 0.4, S * 0.44), (S * 0.18, S * 0.28), (S * 0.3, S * 0.46)], fill=210)
            di.polygon([(S * 0.58, S * 0.44), (S * 0.82, S * 0.26), (S * 0.7, S * 0.47)], fill=210)
            di.line([(S * 0.36, S * 0.45), (S * 0.27, S * 0.5), (S * 0.22, S * 0.5)], fill=250, width=int(S * 0.02))
            di.line([(S * 0.62, S * 0.48), (S * 0.75, S * 0.6)], fill=200, width=int(S * 0.012))
            for k in range(3):
                di.line([(S * 0.25, S * (0.66 + k * 0.035)), (S * 0.75, S * (0.66 + k * 0.035))], fill=140, width=2)
    else:  # the reverse: the state seal or the value, in a wreath
        for k in range(16):
            a = k / 16 * math.pi + math.pi * 0.5
            for side in (-1, 1):
                x = c + side * S * 0.24 * math.cos(a - math.pi / 2)
                y = c + S * 0.24 * math.sin(a - math.pi / 2) * -1
                di.ellipse([x - S * 0.025, y - S * 0.012, x + S * 0.025, y + S * 0.012], fill=200)
        di.text((c, c), "K" if kind.startswith("gold") else ("$20" if kind.startswith("old") else "1"),
                font=F("abril" if not kind.startswith("gold") else "fraktur", S * 0.26), fill=245, anchor="mm")
    h = np.maximum(np.asarray(img, np.float32), np.asarray(inner, np.float32)) / 255.0
    return blur_mask(h, max(1, S / 180))


def bar_relief(W, H, lines, serial, border=True):
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    if border:
        d.rounded_rectangle([W * 0.04, H * 0.06, W * 0.96, H * 0.94], radius=H * 0.12, outline=200, width=max(2, H // 40))
    y = H * 0.24
    for text, size in lines:
        d.text((W / 2, y), text, font=F("cinzel", H * size), fill=255, anchor="mm")
        y += H * size * 1.35
    d.text((W / 2, H * 0.84), serial, font=F("bebas", H * 0.13), fill=255, anchor="mm")
    # the refiner's mark: a K in a hexagon
    cx, cy, r = W * 0.13, H * 0.5, H * 0.2
    d.polygon([(cx + r * math.cos(a), cy + r * math.sin(a)) for a in [k * math.pi / 3 for k in range(6)]], outline=255, width=3)
    d.text((cx, cy), "K", font=F("fraktur", H * 0.28), fill=255, anchor="mm")
    h = np.asarray(img, np.float32) / 255.0
    # struck letters are pressed in: the stamp is a dent
    return 1.0 - blur_mask(h, 1.2) * 0.9


def normal_from_height(h, strength=4.0):
    gy, gx = np.gradient(h)
    nx, ny = -gx * strength, -gy * strength
    nz = np.ones_like(nx)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    # glTF / OpenGL convention: +y up in the image is green up
    return np.stack([nx / n * 0.5 + 0.5, -ny / n * 0.5 + 0.5, nz / n * 0.5 + 0.5], axis=-1)


# ---------------------------------------------------------------- the atlases


def main():
    os.makedirs(OUT, exist_ok=True)
    slots = {}
    A = 2048
    atlas = np.ones((A, A, 3), np.float32) * 0.9

    def put(name, arr, x, y):
        h, w = arr.shape[:2]
        atlas[y:y + h, x:x + w] = arr[:, :, :3]
        slots[name] = ("paper", x, y, w, h)

    NW, NH = 1024, 434
    put("note_100_front", note_front(100, NW, NH, 11), 0, 0)
    put("note_100_back", note_back(100, NW, NH, 11), 1024, 0)
    put("note_20_front", note_front(20, NW, NH, 23), 0, 434)
    put("note_20_back", note_back(20, NW, NH, 23), 1024, 434)
    put("bearer_bond", certificate(512, 662, "Bearer Bond", [
        ("KASKAW MUNICIPAL WATERWORKS", 0.05, "cinzel"), ("SERIES 1998-B  No. 004417", 0.035, "barlow"),
        ("FIFTY THOUSAND DOLLARS", 0.06, "cinzel"), ("PAYABLE TO BEARER", 0.04, "cinzel"),
        ("at the Office of the Treasurer, Shy Town, Kaskaw", 0.03, "barlow"),
        ("interest at five per centum, payable each June", 0.03, "barlow")], 31, coupons=True), 0, 868)
    put("property_deed", certificate(512, 662, "Warranty Deed", [
        ("CROOK COUNTY RECORDER OF DEEDS", 0.045, "cinzel"), ("Doc. No. 2611804417", 0.035, "barlow"),
        ("The Grantor conveys and warrants to", 0.032, "barlow"), ("ROSALIND VANTERPOOL", 0.05, "cinzel"),
        ("Lot 14, Block 6, Gold Coast Addition", 0.032, "barlow"), ("Shy Town, State of Kaskaw", 0.032, "barlow")], 37,
        tint=(0.96, 0.95, 0.9), ink=(0.1, 0.1, 0.1)), 512, 868)
    put("stock_certificate", certificate(662, 512, "Lakeshore & Western Railway", [
        ("INCORPORATED UNDER THE LAWS OF THE STATE OF KASKAW", 0.032, "barlow"), ("THIS CERTIFIES THAT", 0.04, "cinzel"),
        ("EMMETT OKAFOR", 0.06, "cinzel"), ("is the owner of FIVE HUNDRED fully paid shares", 0.034, "barlow"),
        ("No. LW 08812           500 SHARES", 0.04, "cinzel")], 41, tint=(0.9, 0.93, 0.88), ink=(0.1, 0.32, 0.2)), 1024, 868)
    put("sealed_envelope", envelope(512, 223, 5), 1024, 1380)
    put("rare_stamp", rare_stamp(128, 154), 1536, 1380)
    put("strap_100", strap_band(512, 64, (0.85, 0.68, 0.22), "$10,000"), 1024, 1610)
    put("strap_20", strap_band(512, 64, (0.55, 0.42, 0.72), "$2,000"), 1024, 1680)
    put("note_edge", note_edges(512, 64), 1024, 1750)
    put("brick_label", brick_label(256, 256), 1686, 868)
    put("canvas", canvas_weave(256, 256), 1686, 1124)
    put("drive_label", drive_label(128, 64), 1536, 1540)
    put("dial_pocket", watch_dial(256, "pocket"), 1700, 1400)
    put("dial_wrist", watch_dial(256, "wrist"), 1700, 1680)
    # plain white for the rest of the paper (backs of documents, envelope back)
    atlas[1530:2048, 0:1024] = paper(1024, 518, (0.95, 0.94, 0.9), fibres=False, seed=99)
    slots["blank"] = ("paper", 0, 1530, 1024, 518)
    to_img(atlas).save(os.path.join(OUT, "paper.png"))
    arm = np.zeros((A, A, 3), np.float32)
    arm[..., 0] = 1.0   # occlusion
    arm[..., 1] = 0.82  # paper is matt
    arm[..., 2] = 0.0
    arm[1610:1750, 1024:1536, 1] = 0.45  # the bands are glossy paper
    arm[1400:1936, 1700:1956, 1] = 0.22  # watch dials: enamel and lacquer
    to_img(arm).save(os.path.join(OUT, "paper_arm.png"))

    # metal: relief only (albedo is white: the vertex colour says gold or silver)
    M = 1024
    height = np.ones((M, M), np.float32) * 0.5
    coins = ["gold_ob", "gold_rev", "silver_ob", "silver_rev", "old_ob", "old_rev"]
    for i, kind in enumerate(coins):
        x, y = (i % 4) * 256, (i // 4) * 256
        height[y:y + 256, x:x + 256] = coin_relief(256, kind)
        slots["coin_" + kind] = ("metal", x, y, 256, 256)
    height[512:512 + 234, 0:512] = bar_relief(512, 234, [("KASKAW ASSAY WORKS", 0.11), ("1 KILO", 0.17), ("FINE GOLD 999.9", 0.11)], "No. 2026  K 07731")
    slots["bar_kilo"] = ("metal", 0, 512, 512, 234)
    height[512:512 + 160, 512:1024] = bar_relief(512, 160, [("KASKAW ASSAY WORKS", 0.12), ("FINE GOLD 999.9", 0.14)], "400.112 OZ  K 1189", border=False)
    slots["bar_400"] = ("metal", 512, 512, 512, 160)
    height[760:760 + 150, 512:1024] = bar_relief(512, 150, [("KASKAW ASSAY WORKS", 0.13), ("PLATINUM 999.5", 0.15)], "1 KG  P 00418")
    slots["bar_platinum"] = ("metal", 512, 760, 512, 150)
    height[760:760 + 150, 0:512] = bar_relief(512, 150, [("LAKESHORE MINT", 0.13), ("100 OZ .999 SILVER", 0.15)], "S 58210")
    slots["bar_silver"] = ("metal", 0, 760, 512, 150)
    ing = bar_relief(144, 256, [("KASKAW", 0.09), ("100 g", 0.14), ("FINE GOLD", 0.08), ("999.9", 0.09)], "A 33871")
    height[256:512, 768:912] = ing
    slots["ingot_100g"] = ("metal", 768, 256, 144, 256)
    # cast metal elsewhere: a little orange-peel texture
    rng = np.random.default_rng(8)
    peel = blur_mask(rng.random((M, M)).astype(np.float32), 2.0) * 0.08
    plain = np.ones((M, M), bool)
    for name, (atl, x, y, w, h) in slots.items():
        if atl == "metal":
            plain[y:y + h, x:x + w] = False
    height = np.where(plain, 0.5 + peel, height)
    slots["metal_plain"] = ("metal", 912, 0, 112, 256)
    nrm = normal_from_height(height, 6.0)
    to_img(nrm).save(os.path.join(OUT, "metal_normal.png"))
    marm = np.zeros((M, M, 3), np.float32)
    marm[..., 0] = np.clip(0.75 + height * 0.25, 0, 1)  # dents hold a little dirt
    marm[..., 1] = 0.16 + (1 - height) * 0.15            # worn high, rougher in the dents
    marm[..., 2] = 1.0
    to_img(marm).save(os.path.join(OUT, "metal_arm.png"))
    to_img(np.ones((64, 64, 3), np.float32)).save(os.path.join(OUT, "metal_white.png"))

    with open(os.path.join(OUT, "atlas.txt"), "w") as f:
        f.write("# slot atlas x y w h (pixels; paper atlas 2048, metal atlas 1024). Written by make_valuables_art.py\n")
        for name, (atl, x, y, w, h) in sorted(slots.items()):
            f.write(f"{name} {atl} {x} {y} {w} {h}\n")
    print("wrote", len(slots), "slots to", OUT)


if __name__ == "__main__":
    main()
