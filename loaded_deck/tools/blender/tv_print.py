"""Printed and painted sheets shared by several vehicles. All names are invented.

Number plates use the 1964 layout (office and class above, kana and number below) with
the kana that is never issued, so none of them can be anybody's.
"""
import math

from tv_art import Art
from tv_surface import decal

GREEN, IVORY = "#0f4a33", "#e9e6da"


def plate_sheet(cache, name, office, digits, commercial=False, w=0.33, h=0.165):
    a = Art("plate_" + name, 0, 0, w, h, px=768)
    bg, ink = (GREEN, IVORY) if commercial else (IVORY, GREEN)
    a.rect(0, 0, w, h, bg)
    a.frame(0.006, 0.006, w - 0.006, h - 0.006, 0.0022, ink, r=0.01)
    a.text(office, w / 2, h * 0.79, h * 0.20, ink, "jp")
    a.text("し", w * 0.10, h * 0.34, h * 0.17, ink, "jp")
    a.text(digits, w * 0.58, h * 0.34, h * 0.42, ink, "sans", fit=w * 0.72, sx=1.15, spacing=1.05)
    a.render(cache)
    decal("plate_" + name, "plate_" + name, base=bg)


def dial_sheet(cache):
    """One 0.1 m gauge per square: speedometer, fuel, water, clock."""
    a = Art("dials", 0, 0, 0.4, 0.1, px=1024)
    a.rect(0, 0, 0.4, 0.1, "#101312")
    for i, (marks, label) in enumerate(((12, "km/h"), (4, "燃料"), (4, "水温"), (12, "時計"))):
        x, y = 0.05 + i * 0.1, 0.05
        a.disc(x, y, 0.049, "#14191a")
        clock = i == 3
        for k in range(marks * 2 + (0 if clock else 1)):
            t = math.radians(90 - k * 180 / marks if clock else 225 - 270 * k / (marks * 2))
            r0 = 0.037 if k % 2 == 0 else 0.041
            a.line([(x + r0 * math.cos(t), y + r0 * math.sin(t)), (x + 0.045 * math.cos(t), y + 0.045 * math.sin(t))], 0.0014 if k % 2 == 0 else 0.0008, "#dfe6d6")
            if i == 0 and k % 4 == 0:
                a.text(str(k // 2 * 10), x + 0.028 * math.cos(t), y + 0.028 * math.sin(t), 0.0065, "#dfe6d6", "sans")
        a.text(label, x, y - 0.018, 0.006, "#dfe6d6", "jp")
        for t, r in (((-60, 0.026), (160, 0.034)) if clock else ((215 if i == 0 else 60, 0.036),)):
            t = math.radians(t)
            a.line([(x, y), (x + r * math.cos(t), y + r * math.sin(t))], 0.0016, "#d8552a")
        a.disc(x, y, 0.004, "#2a2a2a")
    a.render(cache)
    decal("dials", "dials", base="#101312")


def word_sheet(cache, name, items, w, h, base=None, scheme=None, px=1024):
    """items: (text, x, y, height, colour, font[, options]) or a function that draws on the sheet."""
    a = Art(name, 0, 0, w, h, px=px)
    for it in items:
        if callable(it):
            it(a)
        else:
            s, x, y, th, col, f = it[:6]
            a.text(s, x, y, th, col, f, **(it[6] if len(it) > 6 else {}))
    a.render(cache)
    decal(name, name, scheme=scheme, base=base or "#ffffff")
