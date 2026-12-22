"""What a badge is made of, and how a make's mark is dressed for each era.

A badge is a stack of layers. Each layer is a flat shape (shapely geometry in the logo's unit
space, about -1..1 across) with a finish and a height: it sits on z0 and its top is at z1 (in the
same units as the shape, so 0.06 is 3% of the badge's width). The 3D builder extrudes each layer
with a bevelled top edge; the flat renderer draws them in order with shading.

Finishes:
  chrome, dark_chrome, gold, copper, brass   polished metal (game material Metal, 12)
  satin                                      brushed metal
  black, white, ('enamel', '#rrggbb')       hard enamel or plastic (Plain, 0)
  paint                                      the car's own body colour (Paint, 11)
  ('glow', '#rrggbb')                        lit (Emissive, 6): EV light badges
"""
from dataclasses import dataclass, field

import geom as G

METALS = {
    # colour, roughness (0..1)
    'chrome': ((0.92, 0.93, 0.95), 0.06),
    'dark_chrome': ((0.30, 0.31, 0.34), 0.10),
    'gold': ((0.95, 0.74, 0.36), 0.12),
    'brass': ((0.83, 0.66, 0.38), 0.22),
    'copper': ((0.93, 0.55, 0.38), 0.14),
    'satin': ((0.78, 0.79, 0.81), 0.35),
}


def hexrgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


@dataclass
class Layer:
    shape: object
    finish: object
    z0: float
    z1: float
    bevel: float = 0.012  # how far the top edge rounds in (logo units)
    tag: str = ''  # 'wings': the 1950s side spears, left off where a round cap needs the badge alone


@dataclass
class Badge:
    layers: list = field(default_factory=list)

    def add(self, shape, finish, z0, z1, bevel=0.012, tag=''):
        if shape is not None and not shape.is_empty:
            self.layers.append(Layer(shape, finish, z0, z1, bevel, tag))
        return self

    def bounds(self):
        b = [l.shape.bounds for l in self.layers]
        return (min(x[0] for x in b), min(x[1] for x in b), max(x[2] for x in b), max(x[3] for x in b))


def era_of(year):
    if year < 1946:
        return 'classic'
    if year < 1970:
        return 'chrome'
    if year < 1990:
        return 'plastic'
    if year < 2015:
        return 'jewel'
    return 'flat'


ERAS = [('classic', 1930), ('chrome', 1960), ('plastic', 1980), ('jewel', 2000), ('flat', 2022)]


# The make being drawn (set by makes.make's wrapper), so dress can letter its name and pick its
# modern style without every make passing them.
CURRENT = None


def _beads(frame, inset, r, spacing):
    """A row of small domes just inside a frame's edge (pre-war enamel badges)."""
    ring = frame.buffer(-inset, quad_segs=G.RES).exterior
    n = max(8, int(ring.length / spacing))
    return G.union([G.circle(r, *ring.interpolate(i / n, normalized=True).coords[0]) for i in range(n)])


def _ribbon(frame, name, font):
    """A scroll across the foot of the badge with the make's name on it."""
    x0, y0, x1, y1 = frame.bounds
    w = (x1 - x0) * 1.18
    h = 0.3
    y = y0 + 0.1
    band = G.poly([(-w / 2, y - h / 2), (w / 2, y - h / 2), (w / 2 + 0.12, y - h / 2 - 0.06), (w / 2 + 0.02, y),
                   (w / 2 + 0.12, y + h / 2 - 0.06), (w / 2, y + h / 2), (-w / 2, y + h / 2), (-w / 2 - 0.12, y + h / 2 - 0.06),
                   (-w / 2 - 0.02, y), (-w / 2 - 0.12, y - h / 2 - 0.06)])
    t = G.text(name.upper(), font, 0.14, y=y, tracking=0.1)
    tx0, _, tx1, _ = t.bounds
    if tx1 - tx0 > w * 0.9:
        t = G.scale(t, w * 0.9 / (tx1 - tx0), 1.0, origin=(0, y))
    return band, t


def _wings(frame):
    """Jet-age chrome spears out of each side of the badge (1950s-60s bonnet badges)."""
    x0, y0, x1, y1 = frame.bounds
    cy = (y0 + y1) / 2 + 0.05 * (y1 - y0)
    hw = (x1 - x0) / 2
    L = 0.75 * hw + 0.35
    right = G.poly([(hw * 0.6, cy + 0.14), (hw + L, cy + 0.02), (hw + L - 0.04, cy - 0.02), (hw * 0.6, cy - 0.12)])
    grooves = G.union([G.line([(hw + 0.08, cy + 0.06 - 0.06 * i), (hw + L * (0.85 - 0.15 * i), cy + 0.03 - 0.025 * i)], 0.018)
                       for i in range(3)])
    right = right - grooves
    return G.union(right, G.scale(right, -1, 1)) - frame.buffer(-0.02)


def _simplify(mark):
    """Today's flatter drawing: small notches filled, points softened."""
    return mark.buffer(0.03, quad_segs=8).buffer(-0.045, quad_segs=8).buffer(0.015, quad_segs=8)


def dress(year, frame, mark, colour, field_colour=None, accent=None, lettering=None, glow=None,
          metal='chrome', frame_inner=0.07, flat_frame=True, rim_colour='#121212', modern=None, ribbon=True):
    """The usual way a make's badge changes over the decades. The mark is the same idea in every
    era, but each era builds it differently, the way real badges went:

    classic  cloisonne enamel in a metal rim with a row of beads, the mark in chrome, and a scroll
             with the make's name across the foot (or lettering round the rim)
    chrome   the jet age: a tall polished frame with chrome spears out of both sides
    plastic  black plastic: the mark in the make's colour on black, a thin chrome pinstripe
    jewel    rounded chrome frame and a deep-bevelled chrome mark over enamel
    flat     today. Each make picks one (Make.modern):
               colour   flat colour field, the simplified mark in bright satin
               black    gloss black, the simplified mark in dark chrome
               outline  no plate: the mark alone, drawn as a chrome line
               glow     like outline, lit (EVs)

    frame: the badge's outline shape. mark: the emblem inside it (already sized to fit).
    colour: the make's colour (enamel). accent: geometry drawn in the accent finish on the field.
    lettering: geometry set in the rim (replaces the scroll).
    """
    e = era_of(year)
    m = CURRENT
    modern = modern or (m.modern if m is not None else 'black')
    if glow:
        modern = 'glow'
    b = Badge()
    enamel = ('enamel', colour)
    fld = ('enamel', field_colour) if field_colour else enamel
    inner = frame.buffer(-frame_inner, quad_segs=G.RES) if frame is not None else None
    band = None
    if lettering is not None and frame is not None:
        band = frame.buffer(-0.06, quad_segs=G.RES) - inner.buffer(0.03, quad_segs=G.RES)
    rim = G.outline(frame, (frame_inner if lettering is None else 0.06) + 0.012) if frame is not None else None
    if e == 'classic':
        # A pressed metal plate with a raised rim; the enamel fills it.
        b.add(frame, metal, 0.0, 0.03, 0.006)
        b.add(rim, metal, 0.0, 0.055, 0.02)
        b.add(band, ('enamel', rim_colour), 0.03, 0.045, 0.0)
        b.add(inner, fld, 0.03, 0.045, 0.0)
        if frame is not None:
            b.add(_beads(frame, frame_inner * 0.5 if lettering is None else 0.035, 0.018, 0.075), metal, 0.03, 0.07, 0.012)
        if accent is not None:
            b.add(accent[0], accent[1], 0.045, 0.055, 0.004)
        if lettering is not None:
            b.add(lettering, metal, 0.045, 0.065, 0.004)
        b.add(G.outline(mark, 0.02), metal, 0.045, 0.1, 0.006)
        b.add(mark.buffer(-0.02), metal, 0.045, 0.09, 0.012)
        if lettering is None and ribbon and frame is not None and m is not None:
            rb, rt = _ribbon(frame, m.name, m.font)
            b.add(rb, metal, 0.06, 0.11, 0.01)
            b.add(rb.buffer(-0.025), ('enamel', rim_colour), 0.11, 0.12, 0.0)
            b.add(rt, metal, 0.12, 0.14, 0.004)
    elif e == 'chrome':
        if frame is not None:
            b.add(_wings(frame), metal, 0.0, 0.07, 0.03, tag='wings')
        b.add(frame, metal, 0.0, 0.04, 0.01)
        b.add(rim, metal, 0.0, 0.095, 0.045)
        b.add(band, ('enamel', rim_colour), 0.04, 0.055, 0.0)
        b.add(inner, fld, 0.04, 0.055, 0.0)
        if lettering is not None:
            b.add(lettering, metal, 0.055, 0.075, 0.004)
        if accent is not None:
            b.add(accent[0], accent[1], 0.055, 0.065, 0.004)
        b.add(mark, metal, 0.055, 0.15, 0.03)
    elif e == 'plastic':
        if frame is not None:
            b.add(frame, 'black', 0.0, 0.04, 0.006)
            b.add(G.outline(frame.buffer(-0.05), 0.018), metal, 0.04, 0.05, 0.004)
        if accent is not None:
            b.add(accent[0], 'black' if accent[1] == enamel else accent[1], 0.04, 0.048, 0.003)
        b.add(mark.buffer(0.012), metal, 0.04, 0.06, 0.004)
        b.add(mark.buffer(-0.008), enamel if frame is not None else metal, 0.06, 0.07, 0.003)
    elif e == 'jewel':
        b.add(frame, metal, 0.0, 0.03, 0.006)
        b.add(rim, metal, 0.0, 0.075, 0.035)
        b.add(inner, fld, 0.03, 0.045, 0.0)
        if accent is not None:
            b.add(accent[0], accent[1], 0.045, 0.055, 0.006)
        b.add(mark, metal, 0.045, 0.12, 0.035)
    else:  # flat
        simple = _simplify(mark)
        if modern == 'colour' and frame is not None and flat_frame:
            b.add(frame, enamel, 0.0, 0.025, 0.004)
            b.add(simple, 'satin', 0.025, 0.045, 0.004)
        elif modern in ('outline', 'glow') or frame is None or not flat_frame:
            fin = ('glow', glow or (m.glow if m is not None and m.glow else '#9fe6ff')) if modern == 'glow' else 'chrome'
            line = G.outline(simple, 0.045) if simple.area > 0.25 else simple
            if frame is not None and flat_frame:
                line = G.union(line, G.outline(frame, 0.04))
            if modern == 'glow':
                b.add(line.buffer(0.02), 'dark_chrome', 0.0, 0.025, 0.006)
                b.add(line, fin, 0.025, 0.035, 0.002)
            else:
                b.add(line, fin, 0.0, 0.035, 0.006)
        else:  # black
            b.add(frame, 'black', 0.0, 0.025, 0.004)
            b.add(G.outline(frame, 0.03), 'dark_chrome', 0.025, 0.04, 0.004)
            if accent is not None:
                b.add(accent[0], accent[1], 0.025, 0.032, 0.003)
            b.add(simple, 'chrome', 0.025, 0.05, 0.004)
    return b


def cap(badge, year, metal='chrome'):
    """A round centre cap (wheels) or horn button (steering wheels) carrying the badge: a domed
    disc with the badge scaled to sit inside it, its side spears left off."""
    from shapely import affinity
    layers = [l for l in badge.layers if l.tag != 'wings']
    b0 = Badge(layers)
    x0, y0, x1, y1 = b0.bounds()
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    k = 1.36 / max(x1 - x0, y1 - y0)  # fits within a 0.68 radius
    e = era_of(year)
    out = Badge()
    disc_fin = {'classic': metal, 'chrome': metal, 'plastic': 'black', 'jewel': 'satin', 'flat': 'black'}[e]
    out.add(G.circle(1.0), disc_fin, 0.0, 0.1, 0.06)
    out.add(G.circle(0.82), 'black' if e != 'flat' else 'black', 0.1, 0.11, 0.0)
    for l in layers:
        s = affinity.scale(affinity.translate(l.shape, -cx, -cy), k, k, origin=(0, 0))
        out.add(s, l.finish, 0.11 + l.z0 * k, 0.11 + l.z1 * k, l.bevel * k)
    return out


def word(shape, year, finish=None):
    """Model lettering: chrome letters standing a little proud, with a thin black backing in the
    1970s-80s (as stick-on letters were)."""
    e = era_of(year)
    b = Badge()
    if e == 'plastic':
        b.add(shape.buffer(0.015), 'black', 0.0, 0.02, 0.003)
        b.add(shape, finish or 'chrome', 0.02, 0.045, 0.006)
    else:
        b.add(shape, finish or 'chrome', 0.0, 0.05 if e in ('classic', 'chrome') else 0.035, 0.01 if e != 'flat' else 0.004)
    return b
