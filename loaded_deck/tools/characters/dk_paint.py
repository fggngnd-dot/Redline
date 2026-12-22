"""Cloth, leather and metal, painted in numbers: every pattern piece gets a rectangle
of its atlas true to scale, with its weave, seams, stitches, buttons and wear.

Fabrics are neutral and light, so a garment can be dyed any colour by the game
(outfitTint multiplies them). The student's uniform and the police cap keep their
own colours, because dyeing them would dye the brass."""

import zlib

import numpy as np

from dk_form import blur, sm

# Atlas -> garments. Each atlas is one 2048 x 2048 set of maps.
ATLASES = {
    "suits": ["trousers", "waistcoat", "jacket"],
    "coats": ["student", "raincoat"],
    "whites": ["shirt", "tie", "bowtie", "barman", "workshirt", "worktrousers"],
    "ladies": ["blouse", "skirt", "dress", "raincoat_w"],
    "small": ["shoes", "tabi", "fedora", "cap", "pumps"],
}
SIZE = 2048

# weave, colour (sRGB), roughness, how much it creases (mm), wear 0..1
CLOTH = {
    "shirt": ("broadcloth", (0.90, 0.90, 0.89), 0.80, 0.35, 0.0), "blouse": ("broadcloth", (0.91, 0.90, 0.88), 0.72, 0.30, 0.0),
    "trousers": ("worsted", (0.80, 0.80, 0.80), 0.84, 0.22, 0.05), "jacket": ("worsted", (0.80, 0.80, 0.80), 0.84, 0.16, 0.03),
    "waistcoat": ("barathea", (0.80, 0.80, 0.80), 0.80, 0.12, 0.0), "barman": ("drill", (0.89, 0.885, 0.87), 0.82, 0.22, 0.0),
    "student": ("serge", (0.150, 0.150, 0.160), 0.80, 0.18, 0.08), "raincoat": ("gabardine", (0.82, 0.81, 0.79), 0.62, 0.30, 0.05),
    "raincoat_w": ("gabardine", (0.84, 0.83, 0.82), 0.60, 0.28, 0.0), "workshirt": ("slub", (0.80, 0.79, 0.76), 0.92, 0.45, 0.6),
    "worktrousers": ("slub", (0.76, 0.75, 0.73), 0.93, 0.45, 0.8), "skirt": ("flannel", (0.80, 0.80, 0.80), 0.90, 0.10, 0.0),
    "dress": ("crepe", (0.84, 0.835, 0.83), 0.78, 0.18, 0.0), "cap": ("serge", (0.175, 0.200, 0.290), 0.82, 0.10, 0.0),
    "tie": ("rep", (0.80, 0.80, 0.80), 0.48, 0.0, 0.0), "bowtie": ("rep", (0.80, 0.80, 0.80), 0.46, 0.0, 0.0),
}
GROW = {"button": 3.0, "pearl": 3.0, "brass": 3.0, "badge": 4.0, "lace": 2.0, "buckle": 2.0, "gilt": 1.6, "leather": 1.0, "silk": 1.7, "canvas": 0.9}


def rng(*k):
    return np.random.default_rng(zlib.crc32("|".join(map(str, k)).encode()))


def noise(shape, cell, r, aniso=1.0):
    """Smooth noise of about -1..1; features `cell` pixels wide, `aniso` times longer down the cloth."""
    h, w = shape
    ch, cw = max(cell * aniso, 1.0), max(cell, 1.0)
    gh, gw = int(np.ceil(h / ch)) + 3, int(np.ceil(w / cw)) + 3
    g = r.standard_normal((gh, gw)) * 0.55
    y, x = np.arange(h) / ch, np.arange(w) / cw
    yi, xi = y.astype(int), x.astype(int)
    fy, fx = y - yi, x - xi
    fy, fx = (fy * fy * (3 - 2 * fy))[:, None], (fx * fx * (3 - 2 * fx))[None]
    a = g[yi][:, xi] * (1 - fx) + g[yi][:, xi + 1] * fx
    b = g[yi + 1][:, xi] * (1 - fx) + g[yi + 1][:, xi + 1] * fx
    return a * (1 - fy) + b * fy


def fbm(shape, cell, r, octaves=4, aniso=1.0):
    out, amp, tot = np.zeros(shape), 1.0, 0.0
    for _ in range(octaves):
        out += noise(shape, cell, r, aniso) * amp
        tot += amp; amp *= 0.5; cell /= 2
        if cell < 1: break
    return out / tot


class Canvas:
    """One piece's rectangle: S across and T down, in metres."""

    def __init__(self, p, w, h, seed):
        self.p, self.w, self.h = p, w, h
        self.S, self.T = np.meshgrid((np.arange(w) + 0.5) / w * p.s[-1], (np.arange(h) + 0.5) / h * p.t[-1])
        self.ppm = w / max(p.s[-1], 1e-6)
        self.r = rng(*seed)
        self.col = np.ones((h, w, 3)); self.z = np.zeros((h, w)); self.rough = np.full((h, w), 0.8); self.metal = np.zeros((h, w))
        self.L, self.H = p.s[-1], p.t[-1]

    def grid(self, G):
        """Values on the piece's points, spread over the pixels."""
        p = self.p
        a = np.stack([np.interp(self.S[0], p.s, G[i]) for i in range(len(p.t))])
        i = np.clip(np.searchsorted(p.t, self.T[:, 0]) - 1, 0, len(p.t) - 2)
        f = ((self.T[:, 0] - p.t[i]) / np.maximum(p.t[i + 1] - p.t[i], 1e-9))[:, None]
        return a[i] * (1 - f) + a[i + 1] * f

    def side(self, k):
        return {"t": self.T, "b": self.H - self.T, "l": self.S, "r": self.L - self.S}[k]

    def groove(self, d, width=0.0010, depth=0.0005, dark=0.10, where=1.0):
        """A seam: cloth turned in along a line (d: signed distance to it, metres)."""
        w = max(width, 0.75 / self.ppm)
        g = np.exp(-(d / w) ** 2) * where
        self.z -= depth * g
        self.z += depth * 0.35 * np.exp(-((np.abs(d) - 2.6 * w) / (1.6 * w)) ** 2) * where
        self.col *= (1 - dark * g)[..., None]

    def stitches(self, d, along, where=1.0, pitch=0.0030, width=0.0005, tone=0.94):
        w = max(width, 0.6 / self.ppm)
        pitch = max(pitch, 4 / self.ppm)
        on = sm(-0.25, 0.25, np.cos(along / pitch * 2 * np.pi) + 0.35)
        g = np.exp(-(d / w) ** 2) * where
        self.z += 0.00022 * g * (on * 2 - 1.2)
        self.col *= (1 - (1 - tone) * g * on - 0.07 * g * (1 - on))[..., None]
        self.z -= 0.00010 * np.exp(-(d / (w * 3)) ** 2) * where      # the thread draws the cloth in

    def border_stitch(self, k, inset, **kw):
        d = self.side(k)
        self.stitches(d - inset, self.S if k in "tb" else self.T, **kw)


# ---------------------------------------------------------------- weaves

def weave(c, kind, base, rough, crease, wear, bias=False):
    r, sh, px = c.r, (c.h, c.w), c.ppm / 1000       # px: pixels in a millimetre
    U, V = (c.S + c.T, c.T - c.S) if bias else (c.S, c.T)
    fibre = noise(sh, 1.2, r) * 0.6 + noise(sh, 2.5, r) * 0.4
    tone = 1 + 0.018 * fibre
    lines = lambda period, slope: np.sin(2 * np.pi * (U + V * slope) / max(period, 3.2 / c.ppm))
    z = np.zeros(sh)
    if kind in ("worsted", "serge", "gabardine", "drill"):
        period, slope, amp, contrast = {"worsted": (0.0018, 1.0, 5e-5, 0.030), "serge": (0.0020, 1.2, 7e-5, 0.045),
                                        "gabardine": (0.0017, 1.7, 6e-5, 0.022), "drill": (0.0022, 1.0, 7e-5, 0.016)}[kind]
        t = lines(period, slope)
        z += amp * t; tone += contrast * 0.5 * t
        if kind == "worsted":                          # yarns of a slightly mixed grey
            tone += 0.035 * noise(sh, 1.6, r, 7) + 0.030 * noise(sh, 5 * px, r)
        if kind == "serge":
            tone += 0.05 * noise(sh, 1.5, r, 5)
    elif kind == "barathea":
        a, b = lines(0.0024, 0.0), np.sin(2 * np.pi * V / max(0.0024, 3.2 / c.ppm))
        z += 5e-5 * a * b; tone += 0.022 * a * b + 0.02 * noise(sh, 3 * px, r)
    elif kind == "broadcloth":
        z += 2.0e-5 * noise(sh, 1.3, r, 0.7); tone += 0.010 * noise(sh, 1.5, r, 6) + 0.008 * noise(sh, 1.5, r, 0.17)
    elif kind == "slub":                               # uneven hand-spun yarns, both ways
        a, b = noise(sh, 1.6, r, 22), noise(sh, 24, r, 0.07)
        z += 6e-5 * (a + b); tone += 0.050 * a + 0.045 * b + 0.03 * noise(sh, 8 * px, r)
    elif kind == "flannel":
        n = fbm(sh, 5 * px, r, 4)
        z += 5e-5 * fibre; tone += 0.055 * n + 0.03 * fibre
    elif kind == "crepe":
        n = noise(sh, 2.2, r) + 0.6 * noise(sh, 4, r)
        z += 6e-5 * n; tone += 0.018 * n
    elif kind == "rep":                                # a silk rep: fine ribs, and a small woven figure
        t = lines(0.0021, 0.0)
        z += 5e-5 * t
        k = 0.012
        a, b = (U / k) % 1 - 0.5, (V / k + 0.5 * (np.floor(U / k) % 2)) % 1 - 0.5
        fig = sm(0.0, 0.05, 0.16 - np.hypot(a, b))
        tone += 0.02 * t + 0.13 * fig
        c.rough -= 0.0; rough = rough - 0.10 * fig
    c.z += z
    if crease:                                         # worn creases, softer than any the cloth simulation makes
        n1 = fbm(sh, 34 * px, r, 3, 0.7)
        n2 = noise(sh, 16 * px, r, 2.2)
        ridge = 1 - np.abs(np.clip(n1 * 1.6, -1, 1))
        c.z += crease * 1e-3 * (0.8 * n1 + 0.45 * n2 + 0.30 * ridge ** 4)
    if wear:
        n = fbm(sh, 60 * px, r, 5)
        tone -= wear * 0.13 * sm(0.0, 0.6, n)
        tone += wear * 0.05 * sm(0.1, 0.6, -n)
    c.col = c.col * (np.array(base)[None, None] * tone[..., None])
    c.rough = np.clip(rough + 0.04 * fibre - 0.02 * tone, 0.05, 1) if np.isscalar(rough) else np.clip(rough + 0.03 * fibre, 0.05, 1)


# ---------------------------------------------------------------- what is sewn on each piece

def column(c, j):
    p = c.p
    return float(np.interp(j, np.arange(len(p.s)), p.s))


def sewing(c, g):
    p, i = c.p, c.p.info
    n = p.name.rstrip("R")
    where = lambda a, b, x: sm(a - 0.003, a, x) * (1 - sm(b, b + 0.003, x))
    if "cols" in i:                                    # the trunk's side seam
        kf, l = i["cols"]
        s = column(c, kf + l * 0.5)
        c.groove(c.S - s, where=1.0)
        if g in ("workshirt", "raincoat", "raincoat_w"):
            c.stitches(c.S - s - 0.005, c.T)
    if n == "sleeve":
        c.groove(c.T, 0.0012, 0.0006)                  # the armhole
        if g in ("workshirt", "shirt", "blouse", "raincoat", "raincoat_w"):
            c.stitches(c.T - 0.006, c.S)
        c.groove(np.minimum(c.S, c.L - c.S), where=1.0)
        if "two_piece" in i:
            c.groove(c.S - c.L * 0.82, where=1.0)
    if n in ("front", "back") and g not in ("tie",):
        c.groove(c.T, 0.0011, 0.0004)                  # the shoulder
        if g in ("shirt", "workshirt", "blouse", "raincoat", "raincoat_w"):
            c.stitches(c.T - 0.005, c.S)
    if n == "back" and g not in ("shirt", "blouse", "workshirt", "raincoat_w"):
        c.groove(c.S, 0.0011, 0.0005)                  # centre back
    if n == "body" and g in ("jacket", "waistcoat", "barman", "student", "raincoat", "dress"):
        c.groove(c.L - c.S, 0.0011, 0.0005)
    if "yoke" in i:
        c.groove(c.T - 0.085, 0.0010, 0.0006); c.stitches(c.T - 0.0875, c.S)
    if "placket" in i:
        c.groove(c.S - 0.0145, 0.0009, 0.0006); c.stitches(c.S - 0.0115, c.T)
    if "hem" in i:
        c.groove(c.H - c.T - i["hem"], 0.0010, 0.0003, 0.04); c.stitches(c.H - c.T - i["hem"], c.S)
    if "darts" in i and "cols" in i:
        kf, l = i["cols"]
        for s, lo, hi in ((column(c, kf * 0.62), 0.03, 0.75), (c.L - (c.L - column(c, kf + l)) * 0.45, 0.05, 0.75)):
            y = c.T / c.H
            c.groove(c.S - s, 0.0009, 0.0004, where=where(lo, hi, y))
    if "waist_seam" in i:
        c.groove(c.H - c.T - i["waist_seam"], 0.0011, 0.0004)
    if "jacket_body" in i:                             # the front dart, from under the breast to the pocket
        s = column(c, i["jacket_body"][0] * 0.60)
        c.groove(c.S - s, 0.0009, 0.0004, where=where(0.06, 0.48, c.T / c.H))
    if "trouser_top" in i:
        c.groove(c.S, 0.0011, 0.0006); c.groove(c.L - c.S, 0.0011, 0.0006)
        c.groove(c.S - c.L * 0.5, 0.0010, 0.0005)
        fly = 0.034 * np.sqrt(np.clip(1 - (np.clip(c.T - 0.115, 0, 1) / 0.035) ** 2, 0, 1))
        c.stitches(c.S - fly, c.T, where=(c.T < 0.15) * 1.0)
        # Slanted front pockets and a welted back pocket.
        a = c.S - (c.L * 0.5 - 0.034 + 0.034 * np.clip((c.T - 0.035) / 0.155, 0, 1))
        c.groove(a, 0.0013, 0.0009, 0.22, where(0.036, 0.19, c.T)); c.stitches(a + 0.005, c.T, where(0.036, 0.19, c.T))
        x = np.abs(c.S - c.L * 0.77)
        w = where(-1, 0.062, x)
        c.groove(c.T - 0.082, 0.0012, 0.0010, 0.28, w); c.z += 0.0004 * np.exp(-((np.abs(c.T - 0.082) - 0.0045) / 0.003) ** 2) * w
    if "leg" in i:
        nn = len(p.s) - 1
        half = 26
        c.groove(c.S - column(c, half * 0.5), 0.0010, 0.0005)
        c.groove(c.S - column(c, half + (nn - half) * 0.5), 0.0010, 0.0005)
        if g == "worktrousers":
            c.stitches(c.S - column(c, half * 0.5) - 0.006, c.T); c.stitches(c.H - c.T - 0.02, c.S)
    if "pleats" in i:                                  # knife edges, pressed sharp
        for k in range(1, (len(p.s) - 1) // i["pleats"] + 1):
            s = column(c, k * i["pleats"] - 1)
            w = sm(0.05, 0.13, c.T)
            c.z += 0.0010 * np.exp(-np.abs(c.S - s) / 0.004) * w
            c.col *= (1 + 0.05 * np.exp(-((c.S - s) / 0.0016) ** 2) * w - 0.16 * np.exp(-((c.S - s - 0.0045) / 0.003) ** 2) * w)[..., None]
        c.stitches(c.T - 0.055, c.S, where=0.0)
    for k, inset in i.get("stitch", ()):
        c.border_stitch(k, inset)
    if i.get("liner"):                                 # (the student's collar: see the export for its white inside)
        c.stitches(c.H - c.T - 0.004, c.S)


# ---------------------------------------------------------------- everything that is not cloth

def leather(c, base, rough, grain=1.0):
    r, sh, px = c.r, (c.h, c.w), c.ppm / 1000
    n = np.abs(noise(sh, 1.1 * px, r)) + 0.5 * np.abs(noise(sh, 0.6 * px, r))
    c.z -= 3.0e-5 * n * grain
    t = 1 + 0.05 * fbm(sh, 24 * px, r, 4) - 0.03 * n * grain
    c.col = c.col * (np.array(base) * t[..., None])
    c.rough = np.clip(rough + 0.06 * n * grain + 0.05 * fbm(sh, 18 * px, r, 3), 0.08, 1)


def shoe_upper(c, g):
    i = c.p.info
    Lg, thr = i["length"], i["throat"]
    t, x = c.grid(i["aux"][..., 0]), c.grid(i["aux"][..., 1])
    up = 1 - c.T / c.H                                 # 0 at the sole .. 1 at the topline
    kind = i["shoe"]
    if kind == "tabi":
        weave(c, "slub", (0.78, 0.77, 0.75), 0.92, 0.35, 0.8)
        d = (t - 0.10) * Lg
        c.groove((t - 0.03) * Lg, 0.0010, 0.0005)
        for k in range(5):                             # the metal clasps up the back
            y = 0.40 + 0.11 * k
            m = (np.abs(d) < 0.0075) & (np.abs((up - y) * c.H) < 0.0030) & (x < 0)
            c.metal[m] = 1.0; c.rough[m] = 0.35; c.col[m] = (0.72, 0.68, 0.58); c.z[m] += 0.0007
        c.stitches((up - 0.965) * c.H, c.S)
        rub = 1 - sm(0.10, 0.12, up)                   # the rubber foot
        c.col = c.col * (1 - rub[..., None]) + np.array([0.34, 0.33, 0.32]) * rub[..., None]
        c.rough = c.rough * (1 - rub) + 0.70 * rub
        return
    leather(c, (0.80, 0.80, 0.80), 0.30 if kind == "oxford" else 0.24, 0.8 if kind == "oxford" else 0.45)
    if kind == "oxford":
        cap = (t - 0.795 + 1.1 * x ** 2 * 8) * Lg      # the toecap, stitched twice
        c.groove(cap, 0.0009, 0.0005, 0.18); c.stitches(cap + 0.0022, x); c.stitches(cap + 0.0042, x)
        f = np.hypot(np.abs(x) / 0.021, np.clip(t - 0.52, 0, 1) / 0.115)   # the facings round the laces
        e = (f - 1) * 0.021
        w = sm(thr - 0.02, thr, t)
        c.groove(e, 0.0009, 0.0005, 0.18, w); c.stitches(e - 0.0024, t * Lg, w); c.stitches(e - 0.0044, t * Lg, w)
        slit = np.exp(-(x / 0.0012) ** 2) * sm(thr - 0.01, thr, t) * (1 - sm(0.60, 0.62, t))
        c.z -= 0.0012 * slit; c.col *= (1 - 0.55 * slit)[..., None]
        for k in range(5):                             # eyelets
            tt = thr + 0.012 + k * 0.034
            q = np.hypot((t - tt) * Lg, np.abs(x) - 0.0122)
            hole = np.exp(-(q / 0.0014) ** 2)
            c.z -= 0.0006 * hole; c.col *= (1 - 0.7 * hole)[..., None]
        h = (t - 0.27 - 0.10 * (up - 0.5)) * Lg        # the quarter's seam
        c.groove(h, 0.0008, 0.0004, 0.14, 1 - sm(0.5, 0.6, np.abs(t - 0.27) * 5)); c.stitches(h + 0.0022, up * c.H)
        for k in range(4):                             # where the shoe bends when walking
            b = (t - 0.665 - 0.017 * k + 0.6 * np.abs(x) * (0.35 - 0.1 * k)) * Lg
            c.z -= 0.00035 * np.exp(-(b / 0.0016) ** 2) * (1 - sm(0.02, 0.04, np.abs(x)))
    c.stitches((1 - up) * c.H - 0.0028, c.S, 1 - sm(thr, thr + 0.02, t))
    edge = 1 - sm(0.0, 0.05, up)
    c.col *= (1 - 0.30 * edge)[..., None]


def paint(c, g):
    """Fills a canvas for a piece of garment g."""
    p, kind = c.p, c.p.paint
    r, sh, px = c.r, (c.h, c.w), c.ppm / 1000
    if kind in ("button", "pearl", "brass", "badge"):
        R = p.info["radius"]
        q = c.H - c.T                                  # roughly the distance from the middle
        a = c.S / c.L * 2 * np.pi
        if kind in ("button", "pearl"):
            col = np.array([0.30, 0.285, 0.27]) if kind == "button" else np.array([0.88, 0.87, 0.84])
            swirl = noise(sh, max(c.w / 5, 2), r) + 0.5 * noise(sh, max(c.w / 9, 2), r)
            c.col = c.col * col * (1 + 0.14 * swirl[..., None])
            c.rough[:] = 0.34 if kind == "button" else 0.22
            hx, hy = q * np.cos(a), q * np.sin(a)
            for sx in (1, -1):                         # four holes, and the thread between them
                for sy in (1, -1):
                    h = np.exp(-(np.hypot(hx - sx * R * 0.20, hy - sy * R * 0.20) / (R * 0.095)) ** 2)
                    c.z -= R * 0.10 * h; c.col *= (1 - 0.65 * h)[..., None]
            thread = np.exp(-(np.abs(np.abs(hy) - R * 0.20) / (R * 0.07)) ** 2) * (np.abs(hx) < R * 0.2)
            c.col = c.col * (1 - 0.6 * thread[..., None]) + np.array([0.52, 0.5, 0.48]) * 0.6 * thread[..., None]
        else:
            c.metal[:] = 1.0
            c.col[:] = np.array([0.78, 0.60, 0.28]); c.rough[:] = 0.30
            c.rough += 0.05 * noise(sh, 3, r)
            if kind == "badge":                        # an invented device: sixteen plain rays round a boss
                ray = np.cos(a * 16) * sm(R * 0.30, R * 0.42, q) * (1 - sm(R * 0.80, R * 0.90, q))
                c.z += R * 0.030 * ray; c.col *= (1 + 0.16 * np.minimum(ray, 0))[..., None]
                c.z += R * 0.05 * (1 - sm(R * 0.22, R * 0.28, q))
            else:                                      # a five-petalled flower, as school buttons have
                pet = R * (0.30 + 0.34 * np.abs(np.cos(a * 2.5)) ** 0.6)
                c.z += R * 0.045 * (1 - sm(pet * 0.88, pet, q)); c.col *= (1 - 0.32 * np.exp(-((q - pet) / (R * 0.05)) ** 2))[..., None]
        return
    if kind == "leather" or kind == "canvas":
        return shoe_upper(c, g)
    if kind == "sole":
        c.col *= np.array([0.30, 0.285, 0.27]) * (1 + 0.10 * fbm(sh, 10 * px, r, 4))[..., None]; c.rough[:] = 0.62 + 0.1 * noise(sh, 3, r)
        if p.name.startswith("sole"):
            c.stitches(c.T - 0.0016, c.S, tone=1.2)
        elif p.name.startswith("heel"):
            for k in range(1, 4): c.groove(c.T - c.H * k / 4, 0.0005, 0.0002, 0.15)
        return
    if kind == "lace":
        t = np.sin((c.S * 3 + c.T) / 0.0011 * 2 * np.pi / 3)
        c.z += 1e-4 * t; c.col *= 0.34 * (1 + 0.1 * t)[..., None]; c.rough[:] = 0.85
        return
    if kind == "buckle":
        leather(c, (0.42, 0.36, 0.31), 0.32, 0.4)
        return
    if kind == "gilt":
        c.metal[:] = 1; c.col[:] = (0.80, 0.62, 0.30); c.rough[:] = 0.38
        k = np.sin(2 * np.pi * (c.S + c.T) / 0.0045) * np.sin(2 * np.pi * (c.S - c.T) / 0.0045)
        c.z += 1.5e-4 * k; c.col *= (1 + 0.10 * k)[..., None]
        return
    if kind == "patent":
        c.col *= np.array([0.05, 0.05, 0.055]); c.rough[:] = 0.13 + 0.03 * fbm(sh, 20 * px, r, 3)
        c.groove(c.H - c.T - 0.004, 0.0008, 0.0004, 0.1); return
    if kind == "ribbon":
        base = (0.09, 0.09, 0.10) if g == "cap" else (0.30, 0.30, 0.30)
        k = np.sin(2 * np.pi * c.S / max(0.0016, 3.2 / c.ppm))
        c.col *= np.array(base) * (1 + 0.10 * k + 0.05 * noise(sh, 1.5, r))[..., None]
        c.z += 6e-5 * k; c.rough[:] = 0.55
        return
    if kind == "felt":
        n = fbm(sh, 4 * px, r, 4)
        c.col *= np.array([0.80, 0.80, 0.80]) * (1 + 0.05 * n + 0.04 * noise(sh, 1.3, r))[..., None]
        c.z += 4e-5 * noise(sh, 1.5, r) + 1.2e-4 * n; c.rough[:] = 0.95
        for k, inset in p.info.get("stitch", ()): c.border_stitch(k, inset)
        return
    # Cloth, silk included.
    fabric, base, rough, crease, wear = CLOTH[g]
    main = p.name.rstrip("R") in ("body", "front", "back", "sleeve", "hip", "leg", "skirt")
    weave(c, fabric, base, rough, crease * (1.0 if main else 0.45), wear, bias="bias" in p.info)
    if g == "worktrousers" and p.name.startswith("leg"):  # knees rubbed pale, hems dirty
        n = fbm(sh, 40 * px, r, 4)
        k = np.exp(-((c.T / c.H - 0.62) / 0.13) ** 2) * np.exp(-((np.minimum(c.S, c.L - c.S)) / 0.10) ** 2)
        c.col *= (1 + 0.10 * k * (1 + 0.5 * n) - 0.18 * sm(0.80, 1.0, c.T / c.H + 0.08 * n))[..., None]
    if g == "tie" and p.name == "blade":
        c.groove(np.minimum(c.S, c.L - c.S) - 0.0, 0.0010, 0.0002)
    sewing(c, g)


# ---------------------------------------------------------------- the atlas

def pack(rects, size=SIZE, pad=5):
    """rects: [(key, w metres, h metres)] -> {key: (x, y, w, h) pixels}, pixels per metre."""
    order = sorted(rects, key=lambda q: -q[2])

    def lay(ppm):
        out, shelves = {}, []                          # shelves: [y, height, next x]
        y = 0
        for key, w, h in order:
            pw, ph = max(int(np.ceil(w * ppm)), 6), max(int(np.ceil(h * ppm)), 6)
            if pw + 2 * pad > size: return None
            best = None
            for s in shelves:
                if s[1] >= ph + 2 * pad and s[2] + pw + 2 * pad <= size and (best is None or s[1] < best[1]):
                    best = s
            if best is None:
                if y + ph + 2 * pad > size: return None
                best = [y, ph + 2 * pad, 0]; shelves.append(best); y += best[1]
            # Stack small pieces inside tall shelves.
            stack = best[3] if len(best) > 3 else None
            if stack and stack[1] >= pw + 2 * pad and stack[2] + ph + 2 * pad <= best[0] + best[1]:
                out[key] = (stack[0] + pad, stack[2] + pad, pw, ph); stack[2] += ph + 2 * pad
                continue
            out[key] = (best[2] + pad, best[0] + pad, pw, ph)
            col = [best[2], pw + 2 * pad, best[0] + ph + 2 * pad]
            if len(best) > 3: best[3] = col
            else: best.append(col)
            best[2] += pw + 2 * pad
        return out
    lo, hi, good = 200.0, 6000.0, None
    for _ in range(24):
        m = 0.5 * (lo + hi)
        r = lay(m)
        if r: good, lo = (r, m), m
        else: hi = m
    return good


def spread(a, pad):
    return np.pad(a, ((pad, pad), (pad, pad)) + ((0, 0),) * (a.ndim - 2), mode="edge")


def normals(z, ppm):
    """A tangent-space map, green up, from heights in metres."""
    gy, gx = np.gradient(z)
    n = np.stack([-gx * ppm, gy * ppm, np.ones_like(z)], -1)
    return n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5


def blurred(a, k):
    return blur(blur(a, k, 0), k, 1)
