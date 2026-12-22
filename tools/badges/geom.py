"""2D shapes for badges, built with shapely.

A logo is drawn in its own unit space: x to the right, y up, roughly -1..1 across. Everything here
returns shapely geometry, so shapes can be joined (|), cut (-) and outlined (ring) the way a
badge maker cuts and stacks metal.
"""
import math
import os

import numpy as np
from shapely import affinity
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import unary_union

RES = 16  # segments per quarter circle


def circle(r, x=0.0, y=0.0):
    return Point(x, y).buffer(r, quad_segs=RES)


def ellipse(rx, ry, x=0.0, y=0.0):
    return affinity.translate(affinity.scale(circle(1.0), rx, ry), x, y)


def ring(r_out, width, x=0.0, y=0.0):
    return circle(r_out, x, y) - circle(r_out - width, x, y)


def oval_ring(rx, ry, width, x=0.0, y=0.0):
    return ellipse(rx, ry, x, y) - ellipse(rx - width, ry - width, x, y)


def outline(shape, width):
    """A band of the given width just inside the shape's edge."""
    return shape - shape.buffer(-width, quad_segs=RES)


def rect(w, h, x=0.0, y=0.0, r=0.0):
    b = box(x - w / 2, y - h / 2, x + w / 2, y + h / 2)
    if r > 0:
        b = b.buffer(-r, join_style='mitre').buffer(r, quad_segs=RES)
    return b


def poly(pts):
    return Polygon(pts).buffer(0)


def mirror_x(pts):
    """Points given for the right half (x >= 0), mirrored into a closed symmetric outline."""
    right = list(pts)
    left = [(-x, y) for x, y in reversed(right)]
    return Polygon(right + left).buffer(0)


def line(pts, width, cap='round', join='round'):
    caps = {'round': 'round', 'flat': 'flat', 'square': 'square'}
    return LineString(pts).buffer(width / 2, quad_segs=RES // 2, cap_style=caps[cap], join_style=join)


def arc_pts(r, a0, a1, x=0.0, y=0.0, n=None):
    """Points on a circle from angle a0 to a1 (degrees, counter-clockwise from +x)."""
    n = n or max(8, int(abs(a1 - a0) / 3))
    return [(x + r * math.cos(math.radians(a)), y + r * math.sin(math.radians(a))) for a in np.linspace(a0, a1, n)]


def arc(r, a0, a1, width, x=0.0, y=0.0, cap='round'):
    return line(arc_pts(r, a0, a1, x, y), width, cap=cap)


def bezier(p0, p1, p2, p3=None, n=40):
    t = np.linspace(0, 1, n)[:, None]
    p0, p1, p2 = map(np.array, (p0, p1, p2))
    if p3 is None:
        pts = (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2
    else:
        p3 = np.array(p3)
        pts = (1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t ** 2 * p2 + t ** 3 * p3
    return [tuple(p) for p in pts]


def path(*segments):
    """Joins point lists (from bezier, arc_pts or plain lists) into one list."""
    out = []
    for s in segments:
        for p in s:
            if not out or (abs(out[-1][0] - p[0]) > 1e-9 or abs(out[-1][1] - p[1]) > 1e-9):
                out.append(tuple(p))
    return out


def star(n, r_out, r_in, x=0.0, y=0.0, rot=90.0):
    pts = []
    for i in range(2 * n):
        r = r_out if i % 2 == 0 else r_in
        a = math.radians(rot + 180.0 * i / n)
        pts.append((x + r * math.cos(a), y + r * math.sin(a)))
    return Polygon(pts)


def ngon(n, r, x=0.0, y=0.0, rot=90.0):
    return Polygon([(x + r * math.cos(math.radians(rot + 360.0 * i / n)),
                     y + r * math.sin(math.radians(rot + 360.0 * i / n))) for i in range(n)])


def shield(w, h, kind='heater', y=0.0):
    """Heraldic shields: heater (pointed base), french (square with a point), round (U base), swiss."""
    hw = w / 2
    top = y + h / 2
    if kind == 'heater':
        pts = path([(hw, top)], bezier((hw, top - 0.35 * h), (hw, top - 0.75 * h), (0.0, y - h / 2)))
    elif kind == 'french':
        pts = path([(hw, top), (hw, y - 0.2 * h)], bezier((hw, y - 0.38 * h), (0.15 * w, y - 0.38 * h), (0.0, y - h / 2)))
    elif kind == 'round':
        pts = path([(hw, top), (hw, y - 0.05 * h)], bezier((hw, y - h / 2), (0.0, y - h / 2), (0.0, y - h / 2)))
    elif kind == 'swiss':
        pts = path([(hw, top + 0.06 * h)], bezier((hw * 0.6, top - 0.02 * h), (hw * 0.3, top), (0.0, top - 0.04 * h)))
        pts = [(-x, yy) for x, yy in reversed(pts)] + pts
        body = path(bezier((hw, top + 0.06 * h), (hw, y - 0.3 * h), (hw * 0.5, y - 0.45 * h), (0.0, y - h / 2)))
        allp = pts + body
        return mirror_x([p for p in allp if p[0] >= 0])
    else:
        raise ValueError(kind)
    return mirror_x(pts)


def move(g, x=0.0, y=0.0):
    return affinity.translate(g, x, y)


def scale(g, sx, sy=None, origin=(0, 0)):
    return affinity.scale(g, sx, sy if sy is not None else sx, origin=origin)


def rotate(g, deg, origin=(0, 0)):
    return affinity.rotate(g, deg, origin=origin)


def skew(g, xs=0.0, ys=0.0, origin=(0, 0)):
    return affinity.skew(g, xs, ys, origin=origin)


def union(*gs):
    flat = []
    for g in gs:
        if isinstance(g, (list, tuple)):
            flat.extend(g)
        else:
            flat.append(g)
    return unary_union([g for g in flat if g is not None and not g.is_empty])


def fit(g, w=None, h=None, x=0.0, y=0.0):
    """Scales g (keeping its proportions) to the given width or height and centres it on (x, y)."""
    x0, y0, x1, y1 = g.bounds
    s = min(w / (x1 - x0) if w else 1e9, h / (y1 - y0) if h else 1e9)
    g = affinity.scale(g, s, s, origin=((x0 + x1) / 2, (y0 + y1) / 2))
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    return affinity.translate(g, x - cx, y - cy)


def polys(g):
    """The polygons of a geometry, as a list."""
    if g is None or g.is_empty:
        return []
    if isinstance(g, Polygon):
        return [g]
    if isinstance(g, MultiPolygon):
        return list(g.geoms)
    return [p for p in getattr(g, 'geoms', []) if isinstance(p, Polygon)]


# ---------------------------------------------------------------------------------------------
# Lettering. Fonts are SIL OFL faces (tools/badges/fonts.txt says where each comes from); the
# letters are turned into outlines here, so the game never ships the font files themselves.

FONT_DIR = os.environ.get('REDLINE_BADGE_FONTS', os.path.join(os.path.dirname(__file__), '.fonts'))
_fonts = {}


def _font(name):
    if name not in _fonts:
        from fontTools.ttLib import TTFont
        f = TTFont(os.path.join(FONT_DIR, name + '.ttf'))
        if 'fvar' in f:
            from fontTools.varLib import instancer
            axes = {a.axisTag: a.defaultValue for a in f['fvar'].axes}
            if 'wght' in axes:
                axes['wght'] = _WEIGHTS.get(name, axes['wght'])
            f = instancer.instantiateVariableFont(f, axes)
        _fonts[name] = f
    return _fonts[name]


_WEIGHTS = {'Cinzel': 700, 'Oswald': 600, 'Orbitron': 700, 'PlayfairDisplay': 700, 'Saira': 700}


class _FlatPen:
    def __init__(self, glyphset, steps=10):
        from fontTools.pens.basePen import BasePen

        outer = self

        class P(BasePen):
            def _moveTo(self, p):
                outer.cur = [p]

            def _lineTo(self, p):
                outer.cur.append(p)

            def _curveToOne(self, p1, p2, p3):
                p0 = outer.cur[-1]
                outer.cur.extend(bezier(p0, p1, p2, p3, steps + 1)[1:])

            def _qCurveToOne(self, p1, p2):
                p0 = outer.cur[-1]
                outer.cur.extend(bezier(p0, p1, p2, None, steps + 1)[1:])

            def _closePath(self):
                if len(outer.cur) >= 3:
                    outer.contours.append(outer.cur)
                outer.cur = []

            _endPath = _closePath

        self.contours = []
        self.cur = []
        self.pen = P(glyphset)


def glyph_shape(font, ch):
    f = _font(font)
    cmap = f.getBestCmap()
    gs = f.getGlyphSet()
    name = cmap.get(ord(ch))
    if name is None:
        return None, 0
    fp = _FlatPen(gs)
    gs[name].draw(fp.pen)
    g = Polygon()
    for c in fp.contours:
        p = Polygon(c).buffer(0)
        g = g.symmetric_difference(p)
    return g, gs[name].width


def text(s, font, size=1.0, x=0.0, y=0.0, align='center', tracking=0.0, valign='middle'):
    """Outlined text. size is the cap height; tracking adds space between letters (in cap heights)."""
    f = _font(font)
    upm = f['head'].unitsPerEm
    cap = getattr(f['OS/2'], 'sCapHeight', 0) or 0.7 * upm
    k = size / cap
    pen_x = 0.0
    parts = []
    for ch in s:
        if ch == ' ':
            gs = f.getGlyphSet()
            pen_x += gs[f.getBestCmap()[32]].width * k + tracking * size
            continue
        g, adv = glyph_shape(font, ch)
        if g is not None and not g.is_empty:
            parts.append(affinity.translate(affinity.scale(g, k, k, origin=(0, 0)), pen_x, 0))
        pen_x += adv * k + tracking * size
    pen_x -= tracking * size
    g = unary_union(parts) if parts else Polygon()
    dx = {'center': -pen_x / 2, 'left': 0.0, 'right': -pen_x}[align]
    dy = {'middle': -size / 2, 'baseline': 0.0, 'top': -size}[valign]
    return affinity.translate(g, x + dx, y + dy)


def text_on_arc(s, font, size, r, centre_deg=90.0, x=0.0, y=0.0, tracking=0.08, inside=False):
    """Letters set round a circle of radius r (their baseline on it), centred at centre_deg.
    inside=False reads clockwise across the top; inside=True reads anticlockwise along the bottom."""
    f = _font(font)
    upm = f['head'].unitsPerEm
    cap = getattr(f['OS/2'], 'sCapHeight', 0) or 0.7 * upm
    k = size / cap
    gs = f.getGlyphSet()
    cmap = f.getBestCmap()
    widths = []
    for ch in s:
        widths.append(gs[cmap.get(ord(ch), cmap[32])].width * k + tracking * size)
    total = sum(widths) - tracking * size
    rr = r if not inside else r + size  # bottom text: tops of letters on the inner side
    span = math.degrees(total / rr)
    parts = []
    pos = 0.0
    for ch, w in zip(s, widths):
        mid = pos + (w - tracking * size) / 2
        if ch != ' ':
            g, adv = glyph_shape(font, ch)
            if g is not None and not g.is_empty:
                g = affinity.scale(g, k, k, origin=(0, 0))
                g = affinity.translate(g, -adv * k / 2, 0)
                if not inside:
                    a = centre_deg + span / 2 - math.degrees(mid / rr)
                    g = affinity.translate(g, 0, r)
                    g = affinity.rotate(g, a - 90.0, origin=(0, 0))
                else:
                    a = centre_deg - span / 2 + math.degrees(mid / rr)
                    g = affinity.translate(g, 0, -r - size)
                    g = affinity.rotate(g, a + 90.0, origin=(0, 0))
                parts.append(affinity.translate(g, x, y))
        pos += w
    return unary_union(parts)
