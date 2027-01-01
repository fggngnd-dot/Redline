"""One sheet for every patch, name tape, rank, badge face and piece of lettering the city's services wear (gear.py sews them on).
To change a name: edit SURNAME in service.py or ROWS here, run this again inside Blender and copy the three pictures. Nobody has
to be rebuilt, each thing keeps its place on the sheet.

    blender -b --factory-startup --python-use-system-env -P signs.py -- kitfolder [size]

All of it is made up for Redline. The lettering is Inter (SIL Open Font License), the one that comes with Blender.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from service import SURNAME

SIZE = 2048
# name -> millimetres wide and high
CELLS = dict(patch_police=(88, 104), patch_fire=(96, 96), patch_ems=(92, 92), shield_fire=(108, 128), back_police=(262, 72), back_ems=(300, 44), front_police=(150, 42), front_fire=(92, 92), seal_police=(40, 40), seal_detective=(40, 40), bar_top=(52, 10), chevrons=(76, 98),
             plain=(24, 24), pale=(24, 24), steel=(24, 24), brass=(24, 24), swat=(96, 26), flag=(0, 0))
ROWS = [n for n in SURNAME if not n.startswith("swat")] + ["ems_tag", "police_tag", "sgt", "lt"]
for n_ in ROWS: CELLS["name_" + n_] = (124, 25)
CELLS.pop("flag")


def px(n):
    """Sheet pixels to a millimetre: big lettering needs fewer."""
    return dict(name=4.3, back=4.3, shie=4.4, chev=3.9, swat=4.6, seal=7.0, bar_=7.0, plai=3.4, pale=3.4, stee=3.4, bras=3.4, patc=5.2).get(n[:4], 4.6)


def places():
    """Where everything lies: pixels (left, top, width, height) on the 2048 sheet, filled shelf by shelf."""
    out, shelves, foot = {}, [], 8                                               # a shelf: top, height, how far it is filled
    for n, (w, h) in sorted(CELLS.items(), key=lambda q: (-q[1][1] * px(q[0]), -q[1][0], q[0])):
        w, h = int(round(w * px(n))), int(round(h * px(n))); s = next((s for s in shelves if s[2] + w + 8 <= SIZE and s[1] >= h), None)
        if s is None: s = [foot, h, 8]; shelves.append(s); foot += h + 12
        out[n] = (s[2], s[0], w, h); s[2] += w + 12
    assert foot < SIZE, foot; return out


AT = places()


def uv(cell, x, y):
    """Sheet coordinates (v counted from the top, as the packs keep them) of a point x right and y up of the cell's middle, in millimetres."""
    l, t, w, h = AT[cell]; PX = px(cell); return np.stack([(l + w / 2 + np.asarray(x) * PX) / SIZE, (t + h / 2 - np.asarray(y) * PX) / SIZE], -1)


def polygon(kind, n=96):
    """Outlines, x right and y up, millimetres."""
    t = np.linspace(0, 2 * np.pi, n, endpoint=False)
    if kind == "police":                                                         # a shield with a flat top and shoulders, to a point
        R = [(0, 50), (20, 47.5), (37, 50), (41, 38), (42, 18), (41, -4), (35, -24), (22, -40), (0, -50.5)]
    elif kind == "fire": a = 46 * (1 - 0.055 * np.cos(4 * t)); return np.column_stack([a * np.sin(t), a * np.cos(t)])
    elif kind == "ems": a = 44 / np.maximum(np.abs(np.cos((t + np.pi / 8) % (np.pi / 4) - np.pi / 8)), 0.5) * 0.97; return np.column_stack([a * np.sin(t), a * np.cos(t)])
    elif kind == "badge": R = [(0, 40), (9, 36.5), (19, 39), (28, 33), (26, 22), (29, 10), (28.5, -6), (23, -22), (12, -32), (0, -40)]
    elif kind == "front": R = [(0, 62), (20, 60), (36, 52), (38, 34), (46, 20), (50, -4), (50, -40), (44, -54), (22, -60), (0, -62)]
    R = np.array(R, float); return np.vstack([R, R[-2:0:-1] * [-1, 1]])


def smooth_line(P, n=160):
    """The outline rounded (closed spline), keeping its points."""
    Q = np.vstack([P[-3:], P, P[:3]]); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(Q, axis=0), axis=1))]; t = np.linspace(s[3], s[3 + len(P)], n, endpoint=False); i = np.clip(np.searchsorted(s, t, side="right") - 1, 1, len(Q) - 3); u = (t - s[i]) / (s[i + 1] - s[i])
    a, b, c, d = Q[i - 1], Q[i], Q[i + 1], Q[i + 2]; u = u[:, None]; return 0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u ** 2 + (3 * b - a - 3 * c + d) * u ** 3) * 0.85 + 0.15 * (b + (c - b) * u)


NAVY, WHITE, BLUE, RED, GOLD, BLACK, SILVER = (16, 24, 52), (222, 224, 222), (38, 84, 168), (128, 20, 22), (196, 148, 52), (16, 16, 18), (176, 178, 182)


def draw(size=SIZE):
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    import bpy
    font = os.path.join(bpy.utils.system_resource("DATAFILES"), "fonts", "Inter.woff2"); S = 2; PX = 5.0; W = SIZE * S
    col, high, metal, thread = Image.new("RGB", (W, W), (30, 30, 34)), Image.new("L", (W, W), 0), Image.new("L", (W, W), 0), Image.new("L", (W, W), 0)            # colour, relief, what is metal, what is embroidered
    pens = [ImageDraw.Draw(i) for i in (col, high, metal, thread)]

    class Cell:
        def __init__(s, name):
            l, t, w, h = AT[name]; s.c = np.array([l + w / 2, t + h / 2]) * S; s.w, s.h = CELLS[name]; s.K = px(name) * S

        def px(s, P): return [tuple(q) for q in s.c + np.atleast_2d(np.asarray(P, float)) * [s.K, -s.K]]

        def poly(s, P, rgb, z=None, m=None, e=None):
            for d, v in zip(pens, (rgb, z, m, e)):
                if v is not None: d.polygon(s.px(P), fill=v)

        def rect(s, x0, y0, x1, y1, rgb, z=None, m=None, e=None): s.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], rgb, z, m, e)

        def line(s, P, w, rgb, z=None, m=None, e=None):
            K = s.K
            for d, v in zip(pens, (rgb, z, m, e)):
                if v is not None:
                    q = s.px(P); d.line(q, fill=v, width=max(1, int(w * K)), joint="curve")
                    for x, y in (q[0], q[-1]): d.ellipse([x - w * K / 2, y - w * K / 2, x + w * K / 2, y + w * K / 2], fill=v)

        def disc(s, x, y, r, rgb, z=None, m=None, e=None): t = np.linspace(0, 2 * np.pi, 90); s.poly(np.column_stack([x + r * np.cos(t), y + r * np.sin(t)]), rgb, z, m, e)

        def text(s, words, x, y, tall, rgb, z=None, m=None, e=None, weight=800, wide=None, space=0.0, arc=None, flip=False):
            """Capitals `tall` mm high, middle at x, y; wide: squeezed or spread to that; arc: round a circle of that radius about x, y."""
            K = s.K; f = ImageFont.truetype(font, int(tall * K / 0.727)); f.set_variation_by_axes([32, weight]); adv = [f.getlength(ch) + space * K for ch in words]; total = sum(adv) - space * K; k = 1.0 if wide is None else min(1.35, wide * K / total) if arc is None else 1.0
            at = 0.0; cy = f.getbbox("H"); mid = (cy[1] + cy[3]) / 2
            for ch, a in zip(words, adv):
                w = int(a + 40); g = Image.new("L", (w, int(f.size * 1.5)), 0); ImageDraw.Draw(g).text((20, g.height / 2 - mid), ch, font=f, fill=255); c0 = at + (a - space * K) / 2 - total / 2; at += a
                off = 20 + (a - space * K) / 2
                if arc is None:
                    if k != 1: g = g.resize((max(1, int(g.width * k)), g.height), Image.LANCZOS)
                    px, py = s.c[0] + x * K + c0 * k - off * k, s.c[1] - y * K - g.height / 2; spot = (int(round(px)), int(round(py)))
                else:
                    th = c0 / (arc * K) * (-1 if flip else 1); pad = Image.new("L", (int(2 * max(off, w - off)) + 2, g.height), 0); pad.paste(g, (int(pad.width / 2 - off), 0)); g = pad.rotate(np.degrees(-th), expand=True, resample=Image.BICUBIC); r = arc * (-1 if flip else 1); spot = (int(s.c[0] + (x + r * np.sin(th) * (1 if not flip else 1)) * K - g.width / 2), int(s.c[1] - (y + r * np.cos(th)) * K - g.height / 2))
                for im, v in zip((col, high, metal, thread), (rgb, z, m, e)):
                    if v is not None: im.paste(v, spot, g)

    def checks(c, y0, n, x0, x1, rows=2, a=WHITE, b=BLUE, clip=None, z=150, e=255):
        s = (x1 - x0) / n
        for j in range(rows):
            for i in range(n): c.rect(x0 + i * s, y0 - (j + 1) * s, x0 + (i + 1) * s, y0 - j * s, a if (i + j) % 2 else b, z, None, e)

    def edged(c, P, field, border, w=3.2, e=255):
        mid = P.mean(0); c.poly(P * 1.03, border, 230, None, e); N = P - mid; c.poly(P - N / np.linalg.norm(N, axis=1, keepdims=True) * w, field, 90, None, e)

    def skyline(c, x, y, k, rgb, z, m=None, e=None):
        """Three towers over water: the city's own mark."""
        for x0, x1, h in ((-15, -8, 11), (-6.5, 1.5, 20), (3, 7.5, 14), (9, 15, 8)): c.rect(x + x0 * k, y, x + x1 * k, y + h * k, rgb, z, m, e)
        c.line([(x - 2.5 * k, y + 20 * k), (x - 2.5 * k, y + 27 * k)], 1.1 * k, rgb, z, m, e); t = np.linspace(-17, 17, 60)
        for j in (0, 1): c.line(np.column_stack([x + t * k * (1 - 0.14 * j), y - (3.4 + 3.6 * j) * k + 1.0 * k * np.sin(t * 0.72 + j * 2)]), 1.5 * k, rgb, z, m, e)

    # ---- shoulder patches
    c = Cell("patch_police"); P = smooth_line(polygon("police")); edged(c, P, NAVY, WHITE); inner = P * 0.90
    c.text("SHY TOWN", 0, 34.5, 8.2, WHITE, 190, None, 255, wide=58); c.text("POLICE", 0, 22.5, 11.0, WHITE, 200, None, 255, weight=900, wide=66)
    checks(c, 14.0, 20, -40, 40); c.rect(-39.0, 14.0, 39.0, 15.2, WHITE, 170, None, 255); c.rect(-38.5, 4.8, 38.5, 6.0, WHITE, 170, None, 255); skyline(c, 0, -19, 0.92, WHITE, 190, None, 255); c.text("SERVE ALL", 0, -33.5, 3.6, GOLD, 180, None, 255, weight=700)
    ring = np.vstack([P, P[:1]]); c.line(ring * 0.972, 3.0, WHITE, 235, None, 255)
    c = Cell("patch_fire"); P = polygon("fire"); edged(c, P, RED, GOLD); c.disc(0, 0, 25.5, GOLD, 190, None, 255); c.disc(0, 0, 23.7, NAVY, 100, None, 255); c.text("SHY TOWN", 0, 0, 7.6, WHITE, 200, None, 255, arc=33.6, space=0.9); c.text("FIRE DEPT", 0, 0, 7.2, WHITE, 200, None, 255, arc=33.6, space=0.8, flip=True)
    for s in (1, -1):
        R = np.array([[np.cos(0.72 * s), np.sin(0.72 * s)], [-np.sin(0.72 * s), np.cos(0.72 * s)]]); q = lambda A: (np.array(A, float) * [s, 1] @ R * [1, 1])                       # noqa: E731,B023
        c.line(q([(0, -20), (0, 17)]), 2.4, GOLD, 170, None, 255); c.poly(q([(-1.5, 17.5), (5, 20), (10, 18), (9, 10.5), (5, 11.5), (1.2, 10.5), (-1.2, 10.5), (-7, 13.5), (-1.2, 16)]), SILVER, 210, None, 255)
    c.poly([(0, 8), (3.5, 3), (6, -3), (4.5, -8), (0, -10.5), (-4.5, -8), (-6, -3), (-2.5, 0)], (214, 92, 28), 230, None, 255); c.line(np.vstack([P, P[:1]]) * 0.965, 3.0, GOLD, 235, None, 255)
    c = Cell("patch_ems"); P = polygon("ems"); edged(c, P, NAVY, WHITE); c.disc(0, 0, 25.5, WHITE, 180, None, 255); c.disc(0, 0, 23.8, BLUE, 100, None, 255); c.text("SHY TOWN", 0, 0, 7.4, WHITE, 200, None, 255, arc=33.0, space=0.9); c.text("PARAMEDIC", 0, 0, 6.2, WHITE, 200, None, 255, arc=33.0, space=0.8, flip=True)
    c.text("EMS", 0, 7.5, 11, WHITE, 210, None, 255, weight=900); c.line([(-20, -7), (-8, -7), (-5, -2), (-1, -17), (4, 2), (7, -7), (20, -7)], 1.9, (240, 190, 60), 220, None, 255); c.line(np.vstack([P, P[:1]]) * 0.965, 3.0, WHITE, 235, None, 255)
    # ---- big lettering: pale reflective print on dark cloth
    for n, words, tall in (("back_police", "POLICE", 52), ("front_police", "POLICE", 27), ("back_ems", "PARAMEDIC", 33), ("swat", "TACTICAL", 14)):
        c = Cell(n); c.rect(-c.w / 2, -c.h / 2, c.w / 2, c.h / 2, (22, 24, 32) if n != "back_ems" else (26, 32, 58), 60); c.text(words, 0, 0, tall, (206, 208, 204), 120, None, None, weight=900, wide=c.w * 0.88)
    c = Cell("front_fire"); c.rect(-c.w / 2, -c.h / 2, c.w / 2, c.h / 2, (214, 216, 212), 60); c.text("SHY TOWN", 0, 0, 9.0, NAVY, 90, None, None, arc=35.5, space=1.2); c.text("FIRE DEPT", 0, 0, 9.0, NAVY, 90, None, None, arc=35.5, space=1.0, flip=True); c.disc(0, 0, 27, NAVY, 90); c.disc(0, 0, 25, (222, 224, 222), 60); skyline(c, 0, -5, 1.15, NAVY, 90)
    # ---- a helmet's front piece: leather, painted
    c = Cell("shield_fire"); P = smooth_line(polygon("front")); c.poly(P * 1.03, GOLD, 150); c.poly(P * [0.94, 0.95], (20, 18, 18), 90); c.poly(smooth_line(polygon("front")) * [0.90, 0.915], (150, 22, 22), 90); c.rect(-44, 22, 44, 41, (232, 230, 222), 150); c.text("SHY TOWN", 0, 31.5, 9.5, BLACK, 190, wide=62); c.rect(-48, -50, 48, -30, (232, 230, 222), 150); c.text("FIRE DEPT", 0, -40, 9.5, BLACK, 190, wide=72)
    c.text("27", 0, -5, 27, (232, 230, 222), 210, weight=900); c.text("", 0, 0, 5, WHITE)
    # ---- metal
    for n, rgb, dark, a, b in (("seal_police", (206, 208, 212), (24, 40, 92), "SHY TOWN", "POLICE"), ("seal_detective", (214, 170, 82), (24, 40, 92), "DETECTIVE", "SHY TOWN")):
        c = Cell(n); c.rect(-20, -20, 20, 20, rgb, 110, 255); c.disc(0, 0, 19, dark, 90, 0); c.disc(0, 0, 11.6, rgb, 170, 255); c.disc(0, 0, 10.6, tuple(int(q * 0.80) for q in rgb), 110, 255); c.text(a, 0, 0, 3.9, rgb, 190, 255, arc=15.1, space=0.5); c.text(b, 0, 0, 3.9, rgb, 190, 255, arc=15.1, space=0.5, flip=True); skyline(c, 0, -2.0, 0.42, (70, 74, 84), 200, 255)
    c = Cell("bar_top"); c.rect(-26, -5, 26, 5, (24, 40, 92), 90); c.text("SHY TOWN", 0, 0, 5.2, (206, 208, 212), 180, 255, wide=40)
    for n, rgb in (("steel", (196, 198, 202)), ("brass", (206, 160, 76))): c = Cell(n); c.rect(-12, -12, 12, 12, rgb, 100, 255)
    c = Cell("plain"); c.rect(-12, -12, 12, 12, (230, 230, 230), 100); c = Cell("pale"); c.rect(-12, -12, 12, 12, (212, 214, 208), 100)
    c = Cell("chevrons"); c.rect(-38, -42, 38, 42, NAVY, 60, None, 255)
    for j in range(3): y = 27 - 19 * j; c.poly([(-35, y - 16), (0, y + 18), (35, y - 16), (35, y - 28), (0, y + 6), (-35, y - 28)], WHITE, 200, None, 255); c.poly([(-33.5, y - 17.6), (0, y + 15), (33.5, y - 17.6), (33.5, y - 26), (0, y + 8.4), (-33.5, y - 26)], BLUE, 215, None, 255)
    # ---- name tapes
    words = {n: SURNAME.get(n) for n in ROWS}; words.update(ems_tag="PARAMEDIC", police_tag="POLICE", sgt="SERGEANT", lt="LIEUTENANT")
    for n, w in words.items():
        c = Cell("name_" + n); thread_ = (214, 216, 214) if not n.startswith("detective") else GOLD; c.rect(-62, -12.5, 62, 12.5, NAVY, 60, None, 120); c.line([(-60.3, -10.8), (60.3, -10.8), (60.3, 10.8), (-60.3, 10.8), (-60.3, -10.8)], 1.3, thread_, 150, None, 255); c.text(w, 0, 0, 11.5, thread_, 220, None, 255, weight=850, wide=min(108, 11.5 * len(w) * 0.95))
    # ---- thread, then the three pictures
    f = lambda i: np.asarray(i.resize((SIZE, SIZE), Image.LANCZOS), np.float32) / 255; C, Z, M, E = f(col), f(high), f(metal), f(thread); y, x = np.mgrid[0:SIZE, 0:SIZE] / PX; rng = np.random.default_rng(3)                    # noqa: E731
    from scipy.ndimage import gaussian_filter
    grain = gaussian_filter(rng.normal(size=(SIZE, SIZE)), 0.8); grain /= np.abs(grain).max(); satin = 0.5 + 0.5 * np.sin((x * 0.94 + y * 0.34) * 2 * np.pi / 0.62); cloth = 0.5 + 0.5 * np.sin(x * 2 * np.pi / 0.9) * np.sin(y * 2 * np.pi / 0.9)
    lin = C ** 2.2 * (1 - 0.20 * E * (1 - satin) + 0.10 * E * grain)[..., None] * (1 - 0.06 * (1 - E) * (1 - M) * (1 - cloth))[..., None]; lin *= (0.90 + 0.16 * gaussian_filter(rng.normal(size=(SIZE, SIZE)), 24)[..., None] * 24) ** 0.5
    Zs = gaussian_filter(Z, 0.9); relief = 0.8 * Zs + 0.10 * E * satin + 0.03 * (1 - E) * (1 - M) * cloth; gy, gx = np.gradient(relief * PX); N = np.stack([-gx, gy, np.ones_like(gx)], -1); N /= np.linalg.norm(N, axis=-1, keepdims=True)
    rough = 0.86 * (1 - M) + 0.34 * M + 0.04 * grain * M; ao = np.clip(1 - 1.4 * np.clip(gaussian_filter(Z, 4) - Z, 0, 1), 0.45, 1)
    return lin.clip(0, 1) ** (1 / 2.2), N * 0.5 + 0.5, np.stack([ao, rough, 0 * ao], -1)


if __name__ == "__main__":
    from PIL import Image
    a = sys.argv[sys.argv.index("--") + 1:]
    for n, im in zip(("albedo", "normal", "arm"), draw()):
        I = Image.fromarray((im.clip(0, 1) * 255 + 0.5).astype(np.uint8)); s = int(a[1]) if len(a) > 1 else SIZE; I = I if s == SIZE else I.resize((s, s), Image.LANCZOS); I.save(os.path.join(a[0], "xsigns_%s.jpg" % n), quality=95, subsampling=0)
    print("signs painted", {k: v for k, v in AT.items() if k[:4] == "patc"})
