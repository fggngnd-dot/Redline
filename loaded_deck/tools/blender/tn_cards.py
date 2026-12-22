"""Kabufuda for oicho-kabu: forty small stiff cards, ranks 1 to 10 four times over, no suits.

Size from real packs (54 x 33 mm, thicker than Western cards). The faces are drawn here
after the old pattern: bold black batons counted in ones to nines, a seated figure for ten,
one red and gilt 1 and one gilt-jewelled 4 in each pack, plain dark backs. The box and its
maker are invented.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import PI, R, S, T, box, extrude, fillet, place, rad, rrect, spread
from fk_kit import meta, propset
from tn_common import decal, jtext, printed, vtext

CW, CH, CT = 0.0330, 0.0540, 0.0008
INK, RED, PAPER, SILVER, GOLD = "#15110f", "#c3271f", "#f1e6cb", "#b9bcc0", "#d9a950"
KAN = "一二三四五六七八九十"


def baton(a, x, y, w, h, rot=0, col=INK, cut=PAPER):
    """One stylised club: a waisted bar with knots and a slash of light."""
    c, s = math.cos(rad(rot)), math.sin(rad(rot))
    P = lambda q: [(x + u * c - v * s, y + u * s + v * c) for u, v in q]
    half = [(0.32, -0.50), (0.50, -0.42), (0.50, -0.26), (0.26, -0.18), (0.26, 0.18), (0.50, 0.26), (0.50, 0.42), (0.32, 0.50)]
    o = [(u * w, v * h) for u, v in half] + [(-u * w, v * h) for u, v in half[::-1]]
    a.poly(P(fillet(o, w * 0.10, 3, True)), col)
    a.poly(P([(-0.07 * w, -0.40 * h), (0.10 * w, -0.40 * h), (0.07 * w, 0.40 * h), (-0.10 * w, 0.40 * h)]), cut)
    for v in (-0.34, 0.34):
        a.line(P([(-0.40 * w, v * h), (0.40 * w, v * h)]), h * 0.030, cut)


def face(a, x, y, k, special=False):
    a.rect(x - CW / 2, y - CH / 2, x + CW / 2, y + CH / 2, RED if special and k == 1 else PAPER, 0.0012)
    if k == 1:
        cut, col = (GOLD, INK) if special else (PAPER, INK)
        if special:
            for q in range(26):
                a.disc(x + 0.0135 * math.sin(q * 2.4) * (0.35 + 0.65 * (q / 25)), y + 0.0235 * math.cos(q * 2.4) * (0.35 + 0.65 * (q / 25)), 0.0011, GOLD, foil=1, n=14)
        baton(a, x, y, 0.0165, 0.044, 0, col, cut)
        a.disc(x, y, 0.0072, col, ry=0.0092)
        a.disc(x, y, 0.0046, cut, ry=0.0062, foil=1 if special else 0)
        a.disc(x, y, 0.0021, col, ry=0.0030)
    elif k == 10:  # a seated figure, all sleeves and hat
        a.poly(fillet([(x - 0.0140, y - 0.0235), (x + 0.0140, y - 0.0235), (x + 0.0125, y - 0.0060), (x + 0.0050, y + 0.0060), (x - 0.0050, y + 0.0060), (x - 0.0125, y - 0.0060)], 0.003, 4, True), INK)
        a.poly(fillet([(x - 0.0105, y - 0.0215), (x - 0.0010, y - 0.0215), (x - 0.0022, y + 0.0035), (x - 0.0095, y - 0.0070)], 0.002, 3, True), RED)
        for q in range(4):
            a.line([(x + 0.0015 + 0.0025 * q, y - 0.0210), (x + 0.0010 + 0.0016 * q, y + 0.0025 - 0.0022 * q)], 0.0008, PAPER)
        a.disc(x, y + 0.0105, 0.0058, INK, ry=0.0066)
        a.disc(x, y + 0.0100, 0.0045, PAPER, ry=0.0053)
        a.line([(x - 0.0024, y + 0.0112), (x - 0.0008, y + 0.0115)], 0.0006, INK)
        a.line([(x + 0.0008, y + 0.0115), (x + 0.0024, y + 0.0112)], 0.0006, INK)
        a.line([(x - 0.0008, y + 0.0070), (x + 0.0010, y + 0.0070)], 0.0008, RED)
        a.poly(fillet([(x - 0.0095, y + 0.0140), (x + 0.0095, y + 0.0140), (x + 0.0050, y + 0.0190), (x + 0.0020, y + 0.0242), (x - 0.0035, y + 0.0225), (x - 0.0055, y + 0.0180)], 0.001, 3, True), INK)
        a.line([(x - 0.0060, y + 0.0165), (x + 0.0058, y + 0.0165)], 0.0010, RED)
        baton(a, x + 0.0118, y + 0.0085, 0.0052, 0.0270, -8)
    else:
        lay = {2: [(0, 0.5), (0, -0.5)], 3: [(0, 0.62), (0, 0), (0, -0.62)], 4: [(-0.5, 0.5), (0.5, 0.5), (-0.5, -0.5), (0.5, -0.5)], 5: [(-0.5, 0.58), (0.5, 0.58), (0, 0), (-0.5, -0.58), (0.5, -0.58)],
               6: [(i, j) for i in (-0.5, 0.5) for j in (-0.64, 0, 0.64)], 7: [(i, j) for i in (-0.55, 0.55) for j in (-0.64, 0, 0.64)] + [(0, 0.0)], 8: [(i, j) for i in (-0.5, 0.5) for j in (-0.72, -0.24, 0.24, 0.72)], 9: [(i, j) for i in (-0.64, 0, 0.64) for j in (-0.64, 0, 0.64)]}[k]
        w, h = {2: (0.0150, 0.0225), 3: (0.0180, 0.0134), 4: (0.0118, 0.0222), 5: (0.0108, 0.0138), 6: (0.0118, 0.0148), 7: (0.0076, 0.0142), 8: (0.0118, 0.0104), 9: (0.0084, 0.0148)}[k]
        for i, (u, v) in enumerate(lay):
            baton(a, x + u * 0.0148, y + v * 0.0240, w, h)
        if k == 4 and special:  # the wishing jewel, printed over the middle
            a.disc(x, y - 0.0005, 0.0092, RED, n=48)
            a.disc(x, y - 0.0005, 0.0080, GOLD, n=48, foil=1)
            a.poly([(x - 0.0036, y + 0.0050), (x, y + 0.0118), (x + 0.0036, y + 0.0050)], GOLD, foil=1)
            for r in (0.0055, 0.0030):
                a.ring(x, y - 0.0005, r, 0.0008, RED)
        elif k in (3, 7):
            a.disc(x, y, 0.0024, RED, n=28)
    a.frame(x - CW / 2 + 0.0006, y - CH / 2 + 0.0006, x + CW / 2 - 0.0006, y + CH / 2 - 0.0006, 0.0010, INK, 0.0010)


def where(i):
    return 0.036 * (i % 6), -0.057 * (i // 6)


def art_cards(cache):
    a = Art("kabu", -0.019, -0.180, 0.200, 0.030, 8192)
    for i in range(12):
        x, y = where(i)
        face(a, x, y, {10: 1, 11: 4}.get(i, i + 1), i >= 10)
    # Box label and the back.
    x, y = where(12)
    a.rect(x - 0.017, y - 0.028, x + 0.017, y + 0.028, "#8f1f18")
    a.frame(x - 0.0155, y - 0.0265, x + 0.0155, y + 0.0265, 0.0006, GOLD, foil=1)
    vtext(a, "株札", x, y + 0.0225, 0.0165, GOLD, "brush", 1.04, foil=1)
    a.disc(x, y - 0.0185, 0.0050, GOLD, foil=1)
    jtext(a, "鴎", x, y - 0.0185, 0.0070, "#8f1f18", "jpfat")
    x, y = where(13)
    a.rect(x - CW / 2, y - CH / 2, x + CW / 2, y + CH / 2, "#23201f")
    a.render(cache)


printed("kabu", (0.24, 0.42), grime=0.12, h=0.00002)


@propset("kabufuda")
def _(cache):
    art_cards(cache)
    out = {}
    o = rrect(CW, CH, 0.0014, 3)

    def card(i):
        x, y = where(i)
        bx, by = where(13)
        d = 0.00005
        # Lying flat, face up, its top away from the player.
        fr = extrude(o, CT, "card_edge", "z", r=0.00018, seg=1, dens=1.5)
        f = decal("kabu", x - CW / 2 + d, y - CH / 2 + d, x + CW / 2 - d, y + CH / 2 - d, w=CW - 0.0010, h=CH - 0.0010, dens=3.2).at(T(0, 0, CT / 2 + 0.00003))
        return [fr, f]
    first = None
    for i in range(12):
        nm = f"kabu_{i + 1}" if i < 10 else ("kabu_1_red" if i == 10 else "kabu_4_gold")
        c = card(i)
        if first is None:
            first = c[0]
            body = first.at(R("x", -90))
        else:
            body = first.dup(R("x", -90))
        out[nm] = [body, c[1].at(R("x", -90))]
        k = i + 1 if i < 10 else (1 if i == 10 else 4)
        meta(nm, value=k % 10, copies=3 if nm in ("kabu_1", "kabu_4") else 1 if i >= 10 else 4, size=[CW, CT, CH], origin="its middle, lying flat, face up, top toward -z")
    # The pack squared up, face down, and its box.
    rng = np.random.default_rng(40)
    out["kabu_deck"] = [first.dup(T(rng.normal(0, 0.00025), CT * (k + 0.5) * 1.02, rng.normal(0, 0.0003)) @ R("y", rng.normal(0, 0.5)) @ R("x", 90)) for k in range(40)]
    meta("kabu_deck", cards=40, height=round(40 * CT * 1.02, 4), origin="under its middle, face down")
    bw, bd, bh = CW + 0.0030, CH + 0.0030, 0.0360
    x, y = where(12)
    out["kabu_box"] = [box(bw, bh, bd, "paper", 0.0010, 2, at=(0, bh / 2, 0), dens=1.2), box(bw + 0.0016, bh * 0.58, bd + 0.0016, "boxlid", 0.0010, 2, at=(0, bh * 0.73, 0), dens=1.2),
                       decal("kabu", x - 0.017, y - 0.028, x + 0.017, y + 0.028, w=0.0325, h=0.0535, dens=3.0).at(T(0, bh * 1.02 + 0.00008, 0) @ R("x", -90))]
    meta("kabu_box", origin="under its middle", about="closed box for a pack of forty")
    return out


from fk_surface import SURF, smudge  # noqa: E402
SURF["card_edge"] = lambda n: dict(c=n.mix("#23201f", "#3a3431", n.ss(n.noise(n.P, 300, 3), 0.4, 0.75)), r=smudge(n, 0.3, 0.5), bevel=0.0001)
SURF["boxlid"] = lambda n: dict(c=n.mix("#6d1712", "#4a0f0c", n.ss(n.noise(n.P, 40, 4), 0.35, 0.7)), r=0.8, h=n.noise(n.P, 900, 2) * 0.00004)
