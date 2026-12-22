"""Every make's badge, drawn in code.

Each make has one mark that carries it through the decades (the way real makers keep a badge and
restyle it), dressed for its era by badge.dress, and its own lettering for the make's name and its
models. All shapes, names and colours are our own; none copies a real maker's or another game's.

Register a make with @make(...); its function takes the year and returns a Badge.
"""
import math

import geom as G
from badge import Badge, dress, era_of

MAKES = {}


class Make:
    def __init__(self, slug, name, country, founded, known, colour, font, script=None, metal='chrome',
                 group='car', ev=False, families=(), glow=None, modern='black'):
        self.slug, self.name, self.country, self.founded, self.known = slug, name, country, founded, known
        self.colour, self.font, self.script, self.metal, self.group = colour, font, script, metal, group
        self.ev, self.families, self.glow, self.modern = ev, families, glow, modern
        self.draw = None

    def badge(self, year=None):
        return self.draw(max(year or 2024, self.founded))

    def wordmark(self, text=None, year=None):
        """The make's name (or a model's) in the make's lettering. Chrome scripts in the 1950s-60s
        if the make has a script face, the make's own face otherwise."""
        year = year or 2024
        t = text or self.name
        if self.script and era_of(year) in ('chrome', 'classic'):
            return G.text(t, self.script, 0.32)
        return G.text(t.upper(), self.font, 0.2, tracking=0.18 if era_of(year) == 'flat' else 0.08)

    def eras(self):
        """The badge years worth showing: the make's eras from its founding on."""
        from badge import ERAS
        out = [y for _, y in ERAS if y >= self.founded - 5]
        return out or [2022]


def make(slug, *a, **k):
    def reg(fn):
        m = Make(slug, *a, **k)
        def draw(year, m=m):
            import badge
            badge.CURRENT = m
            try:
                return fn(m, year)
            finally:
                badge.CURRENT = None
        m.draw = draw
        MAKES[slug] = m
        return fn
    return reg


def lettering_ring(m, r=0.86, size=0.13, bottom=None, font=None):
    t = G.text_on_arc(m.name.upper(), font or m.font, size, r - size, 90.0, tracking=0.12)
    if bottom:
        t = G.union(t, G.text_on_arc(bottom, font or m.font, size * 0.8, r - size, 270.0, inside=True,
                                     tracking=0.12))
    return t


def slats(shape, n, gap, vertical=False):
    """Cuts a shape into n bars with gaps between them (grille-like)."""
    x0, y0, x1, y1 = shape.bounds
    cuts = []
    for i in range(1, n):
        if vertical:
            x = x0 + (x1 - x0) * i / n
            cuts.append(G.rect(gap, (y1 - y0) * 1.2, x, (y0 + y1) / 2))
        else:
            y = y0 + (y1 - y0) * i / n
            cuts.append(G.rect((x1 - x0) * 1.2, gap, (x0 + x1) / 2, y))
    return shape - G.union(cuts)


# ============================================================================================
# The guide's makes (families.md)

@make('valdoro', 'Valdoro', 'Italy', 1963, 'Wedges and loud mid-engine cars', '#e2621b', 'Michroma',
      families=('Cuneo', 'Kestrel', 'Tauron'))
def valdoro(m, year):
    # An elongated hexagon, pointed top and bottom like a cut stone; inside it a V of slats (the
    # make's slatted faces), its arms as sharp as a wedge's nose.
    frame = G.poly([(0, 1.0), (0.62, 0.66), (0.62, -0.48), (0, -1.0), (-0.62, -0.48), (-0.62, 0.66)])
    v = G.poly([(-0.44, 0.52), (-0.24, 0.52), (0, -0.16), (0.24, 0.52), (0.44, 0.52), (0.07, -0.62), (-0.07, -0.62)])
    mark = slats(v, 6, 0.045)
    top = G.text('VALDORO', m.font, 0.075, y=0.7, tracking=0.12) if era_of(year) in ('classic', 'chrome') else None
    return dress(year, frame, G.union(mark, top), m.colour, field_colour='#16120f',
                 accent=(G.poly([(0, 0.86), (0.5, 0.58), (0.5, 0.5), (0, 0.76), (-0.5, 0.5), (-0.5, 0.58)]), ('enamel', m.colour)))


@make('serafino', 'Serafino', 'Italy', 1961, 'Hand-built curves, jewel-like metal', '#123a7a', 'Cinzel',
      script='GreatVibes', families=('Serafino',))
def serafino(m, year):
    # Six feathers in three pairs (a seraph's wings) round a small jewel, in a flat oval.
    frame = G.ellipse(1.0, 0.62)

    def feather(angle, length):
        p = G.path(G.bezier((0.1, 0.0), (0.35, 0.16), (0.6, 0.12), (length, 0.05)),
                   G.bezier((length, 0.05), (0.62, -0.02), (0.35, -0.06), (0.1, 0.0)))
        return G.rotate(G.poly(p), angle, origin=(0, 0))

    wings = []
    for a, ln in ((28, 0.74), (0, 0.82), (-28, 0.7)):
        f = feather(a, ln)
        wings += [f, G.scale(f, -1, 1)]
    jewel = G.circle(0.1)
    mark = G.union(wings) - G.circle(0.13)
    return dress(year, frame, G.union(mark, G.ring(0.13, 0.03)), m.colour, field_colour='#0c1a33',
                 accent=(jewel, ('enamel', '#b0122a')))


@make('montresca', 'Montresca', 'Italy', 1922, 'Rally cars, fast small cars, bikes', '#1f6b3a', 'Cinzel',
      families=('Volpe', 'Nightjar'))
def montresca(m, year):
    # Three sharp peaks (the hills over the works) with a snow line cut across them, in a round
    # badge whose rim names the make in the early years.
    frame = G.circle(1.0)
    peaks = G.union(G.poly([(-0.62, -0.32), (-0.3, 0.2), (0.0, -0.32)]),
                    G.poly([(-0.2, -0.32), (0.08, 0.48), (0.38, -0.32)]),
                    G.poly([(0.18, -0.32), (0.42, 0.1), (0.66, -0.32)]))
    snow = G.union(G.line([(-0.42, 0.0), (-0.3, -0.06), (-0.18, 0.02)], 0.035),
                   G.line([(-0.09, 0.18), (0.04, 0.1), (0.16, 0.2), (0.24, 0.16)], 0.035))
    base = G.rect(1.4, 0.07, 0, -0.42)
    mark = G.union(peaks - snow, base)
    e = era_of(year)
    ring_l = lettering_ring(m, 0.9, 0.14, bottom='1922') if e in ('classic', 'chrome') else None
    if ring_l is not None:
        mark = G.scale(mark, 0.78)
    return dress(year, frame, mark, m.colour, lettering=ring_l, frame_inner=0.07 if ring_l is None else 0.28,
                 accent=(G.rect(1.6, 0.1, 0, -0.62) & G.circle(0.72), ('enamel', '#c9161f')))


@make('sovrano', 'Sovrano', 'France', 1909, 'Huge engines, art deco', '#141414', 'PoiretOne', metal='gold',
      families=('Sovrano',))
def sovrano(m, year):
    # A tall art-deco lozenge; inside it the raised centre spine of the make's bodies, stepped
    # shoulders like a skyscraper's crown and rays fanning out behind.
    frame = G.poly([(0, 1.0), (0.34, 0.86), (0.46, 0.5), (0.46, -0.5), (0.34, -0.86), (0, -1.0),
                    (-0.34, -0.86), (-0.46, -0.5), (-0.46, 0.5), (-0.34, 0.86)])
    spine = G.rect(0.1, 1.5, 0, -0.02)
    steps = G.union(G.rect(0.3, 0.12, 0, 0.36), G.rect(0.5, 0.12, 0, 0.18), G.rect(0.66, 0.12, 0, 0.0))
    rays = G.union([G.line([(0, -0.1), (0.62 * math.cos(math.radians(a)), -0.1 - 0.62 * math.sin(math.radians(a)))],
                           0.035) for a in (25, 50, 75, 105, 130, 155)]) & G.rect(0.7, 0.8, 0, -0.45)
    mark = G.union(spine, steps, rays) & frame.buffer(-0.12)
    sv = G.text('S', 'Limelight', 0.3, y=0.62) if era_of(year) in ('classic', 'chrome') else None
    return dress(year, frame, G.union(mark, sv), m.colour, field_colour='#0d0d0d', metal=m.metal)


def _falcon_head():
    pts = [(-0.5, -0.66), (-0.6, -0.1), (-0.52, 0.32), (-0.3, 0.58), (0.02, 0.68), (0.32, 0.58), (0.52, 0.38),
           (0.66, 0.16), (0.72, -0.04), (0.66, -0.24), (0.56, -0.12), (0.46, -0.06), (0.32, -0.08),
           (0.16, -0.22), (0.04, -0.46), (-0.04, -0.66)]
    head = G.poly(pts)
    eye = G.circle(0.075, 0.28, 0.26)
    brow = G.line([(0.06, 0.38), (0.4, 0.4)], 0.04)
    stripe = G.poly(G.path(G.bezier((0.18, 0.16), (0.06, 0.0), (0.0, -0.2)), G.bezier((0.0, -0.2), (0.14, -0.08), (0.26, 0.14))))
    return head - eye - brow - stripe


@make('falke', 'Falke', 'Germany', 1948, 'Rear engines and endurance racing', '#b3121b', 'Saira',
      families=('Falke',))
def falke(m, year):
    # A falcon's head in profile, facing forward, with the dark stripe under its eye.
    frame = G.circle(1.0)
    head = G.fit(_falcon_head(), h=1.2, x=0.02, y=-0.02)
    e = era_of(year)
    ring_l = lettering_ring(m, 0.9, 0.14) if e in ('chrome',) else None
    if ring_l is not None:
        head = G.fit(_falcon_head(), h=0.95, x=0.02, y=-0.08)
    return dress(year, frame, head, m.colour, field_colour='#1a1a1a' if e == 'flat' else None,
                 lettering=ring_l, frame_inner=0.07 if ring_l is None else 0.26)


@make('hartwin', 'Hartwin', 'Germany', 1926, 'Fast saloons, precise engineering, boxer bikes', '#1b2f5e', 'Oswald',
      families=('Baron', 'Reise'))
def hartwin(m, year):
    # A six-sided nut; in it an H whose uprights are two pistons with their rings, joined by a rod.
    frame = G.ngon(6, 1.0, rot=0)
    piston = G.union(G.rect(0.24, 0.86, 0, 0.02, r=0.05), G.rect(0.3, 0.06, 0, 0.32), G.rect(0.3, 0.06, 0, 0.2))
    piston = piston - G.rect(0.3, 0.02, 0, 0.26)
    left, right = G.move(piston, -0.3), G.move(piston, 0.3)
    rod = G.rect(0.44, 0.13, 0, -0.04)
    pin = G.union(G.circle(0.05, -0.3, -0.04), G.circle(0.05, 0.3, -0.04))
    mark = G.union(left, right, rod) - pin
    return dress(year, frame, mark, m.colour, field_colour='#dfe3ea' if era_of(year) == 'classic' else None)


@make('lindau', 'Lindau', 'Germany', 1937, 'Simple air-cooled people\'s cars', '#22406e', 'Marcellus',
      families=('Eins', 'Wander', 'Strand'))
def lindau(m, year):
    # A linden leaf (the town's tree): heart-shaped, with a stem and its veins cut in.
    frame = G.circle(1.0)
    leaf = G.union(G.circle(0.3, -0.2, 0.1), G.circle(0.3, 0.2, 0.1),
                   G.poly([(-0.47, 0.0), (0.47, 0.0), (0.0, -0.62)]))
    leaf = leaf - G.circle(0.08, 0, 0.42)
    leaf = G.rotate(leaf, 180, origin=(0, -0.05))
    veins = G.union(G.line([(0, -0.38), (0, 0.5)], 0.035),
                    G.line([(0, 0.0), (-0.24, 0.24)], 0.03), G.line([(0, 0.0), (0.24, 0.24)], 0.03),
                    G.line([(0, -0.2), (-0.26, 0.0)], 0.03), G.line([(0, -0.2), (0.26, 0.0)], 0.03))
    stem = G.line([(0, -0.38), (0.06, -0.7)], 0.05)
    mark = G.union(leaf - veins, stem)
    return dress(year, frame, G.fit(mark, h=1.3), m.colour)


@make('nordlund', 'Nordlund', 'Sweden', 1927, 'All-wheel drive for bad weather', '#2d6fa8', 'Oswald',
      families=('Boreal', 'Kodiak', 'Fjell'))
def nordlund(m, year):
    # A four-pointed north star over a snowy ridge, in a square with rounded corners.
    frame = G.rect(1.8, 1.8, r=0.34)
    st = G.star(4, 0.5, 0.11, 0, 0.26)
    ridge = G.poly([(-0.72, -0.62), (-0.72, -0.34), (-0.4, -0.06), (-0.18, -0.26), (0.08, 0.02), (0.36, -0.22),
                    (0.72, -0.4), (0.72, -0.62)])
    snow = G.line([(-0.62, -0.38), (-0.4, -0.2), (-0.2, -0.36), (0.08, -0.1), (0.36, -0.32), (0.62, -0.44)], 0.05)
    mark = G.union(st, ridge - snow) & frame.buffer(-0.12)
    return dress(year, frame, mark, m.colour)


def _wolf():
    right = [(0.0, 0.34), (0.16, 0.44), (0.36, 0.96), (0.5, 0.36), (0.66, 0.24), (0.5, 0.06), (0.58, -0.12),
             (0.36, -0.36), (0.16, -0.76), (0.0, -0.84)]
    head = G.mirror_x(right)
    eyes = G.union(G.poly([(0.12, 0.1), (0.32, 0.2), (0.34, 0.14), (0.14, 0.04)]),
                   G.poly([(-0.12, 0.1), (-0.32, 0.2), (-0.34, 0.14), (-0.14, 0.04)]))
    ears = G.union(G.poly([(0.22, 0.46), (0.34, 0.8), (0.4, 0.42)]), G.poly([(-0.22, 0.46), (-0.34, 0.8), (-0.4, 0.42)]))
    snout = G.union(G.line([(0.0, 0.3), (0.0, -0.5)], 0.035))
    nose = G.poly([(-0.09, -0.58), (0.09, -0.58), (0.0, -0.7)])
    return head - eyes - ears - snout - nose


@make('vargr', 'Vargr', 'Sweden', 1994, 'Top-speed records', '#111111', 'ZenDots', families=('Vargr',))
def vargr(m, year):
    # A small wolf's head seen from the front, cut in facets; no surround, as the make's cars wear it.
    w = G.fit(_wolf(), h=1.8)
    b = Badge()
    b.add(w, 'dark_chrome' if era_of(year) == 'flat' else 'chrome', 0.0, 0.08, 0.02)
    b.add(G.outline(w, 0.04), 'chrome', 0.08, 0.1, 0.006)
    return b


@make('voltra', 'Voltra', 'Estonia', 2011, 'Electric hypercars', '#b86b3d', 'Orbitron', metal='copper', ev=True,
      families=('E-One', 'E-Two', 'Haul'), glow='#ffd2a8')
def voltra(m, year):
    # One continuous light loop drawn as a V (the make's closed noses carry it as their only light).
    v = G.poly([(-0.9, 0.5), (0.9, 0.5), (0.0, -0.7)])
    loop = G.outline(v.buffer(0.08), 0.11)
    b = Badge()
    b.add(loop.buffer(0.03), 'copper', 0.0, 0.05, 0.01)
    b.add(loop, ('glow', m.glow), 0.05, 0.07, 0.004)
    return b


@make('ashcombe', 'Ashcombe', 'England', 1913, 'Front-engine grand tourers and GT racing', '#0f4a35', 'Cinzel',
      script='Yesteryear', families=('Vesper', 'Apex'))
def ashcombe(m, year):
    # A wide-topped plaque, the shape of the make's mouth grille, and an A built from two bonnet
    # ridges with a ducktail flick for its crossbar.
    frame = G.poly(G.path([(-1.0, 0.42), (1.0, 0.42)], G.bezier((1.0, 0.42), (0.9, -0.2), (0.4, -0.46)),
                          [(-0.4, -0.46)], G.bezier((-0.4, -0.46), (-0.9, -0.2), (-1.0, 0.42))))
    left = G.poly([(-0.06, 0.3), (0.04, 0.3), (-0.22, -0.38), (-0.34, -0.38)])
    right = G.scale(left, -1, 1)
    bar = G.poly([(-0.26, -0.12), (0.3, -0.12), (0.4, -0.02), (-0.22, -0.06)])
    wordl = G.text('ASHCOMBE', m.font, 0.09, y=0.3, tracking=0.2)
    mark = G.union(left, right, bar)
    if era_of(year) in ('classic', 'chrome', 'jewel'):
        mark = G.union(G.move(G.scale(mark, 0.8), 0, -0.06), wordl - G.rect(0.36, 0.2, 0, 0.3))
    return dress(year, frame, mark, m.colour, frame_inner=0.06)


@make('regent', 'Regent', 'England', 1906, 'The quietest car in the world', '#5c1020', 'Cinzel',
      families=('Sovereign', 'Marquise'))
def regent(m, year):
    # A temple front (the make's upright grille): pediment, four columns, a stepped base.
    frame = G.union(G.rect(1.2, 1.5, 0, -0.18), G.poly([(-0.72, 0.56), (0.72, 0.56), (0, 1.0)]))
    ped = G.poly([(-0.5, 0.5), (0.5, 0.5), (0, 0.78)]) - G.poly([(-0.32, 0.54), (0.32, 0.54), (0, 0.7)])
    lintel = G.rect(1.0, 0.08, 0, 0.42)
    cols = G.union([G.rect(0.1, 0.68, x, 0.02) for x in (-0.36, -0.12, 0.12, 0.36)])
    base = G.union(G.rect(1.0, 0.08, 0, -0.38), G.rect(0.84, 0.06, 0, -0.48))
    r = G.text('R', m.font, 0.2, y=-0.68) if era_of(year) != 'classic' else None
    mark = G.union(ped, lintel, cols, base, r)
    return dress(year, frame, mark, m.colour, frame_inner=0.06)


@make('lancet', 'Lancet', 'England', 1952, 'Light weight above all', '#c1272d', 'Michroma', families=('S1', 'LT', 'R', 'Elf'))
def lancet(m, year):
    # A pointed lancet-arch window with a slim lance point standing in it.
    frame = G.union(G.circle(1.0, -0.35, 0.0) & G.circle(1.0, 0.35, 0.0) & G.rect(2, 2, 0, 0.5), G.rect(1.3, 0.9, 0, -0.45))
    frame = frame & G.rect(1.3, 2, 0, 0)
    blade = G.poly(G.path(G.bezier((0, 0.78), (0.2, 0.4), (0.14, 0.12)), [(0.05, -0.02), (0.05, -0.78), (-0.05, -0.78), (-0.05, -0.02)],
                          G.bezier((-0.14, 0.12), (-0.2, 0.4), (0, 0.78))))
    guard = G.rect(0.36, 0.06, 0, -0.06)
    mark = G.union(blade, guard) - G.line([(0, 0.6), (0, 0.06)], 0.025)
    return dress(year, frame, mark, m.colour, field_colour='#7d1418' if era_of(year) == 'classic' else None)


def _kingfisher():
    body = G.poly(G.path(G.bezier((0.62, 0.72), (0.3, 0.6), (0.0, 0.2)), G.bezier((0.0, 0.2), (-0.2, -0.1), (-0.55, -0.62)),
                         [(-0.42, -0.32)], G.bezier((-0.42, -0.32), (-0.1, 0.0), (0.22, 0.32)),
                         G.bezier((0.22, 0.32), (0.5, 0.6), (0.74, 0.62))))
    wing = G.poly(G.path(G.bezier((0.18, 0.3), (0.5, 0.3), (0.92, 0.12)), G.bezier((0.92, 0.12), (0.5, 0.48), (0.2, 0.42))))
    wing2 = G.poly(G.path(G.bezier((0.1, 0.36), (0.0, 0.7), (-0.2, 0.92)), G.bezier((-0.2, 0.92), (0.2, 0.68), (0.3, 0.4))))
    eye = G.circle(0.03, 0.5, 0.58)
    return G.union(body, wing, wing2) - eye


@make('halcyon', 'Halcyon', 'England', 1948, 'Fast boats first, cars since 1988', '#6f8fb0', 'Marcellus',
      families=('Grace', 'Turbine', 'Seraph'))
def halcyon(m, year):
    # A kingfisher diving into two waves: the make built racing boats first.
    frame = G.ellipse(1.0, 0.7)
    bird = G.fit(_kingfisher(), h=0.96, x=0.04, y=0.1)
    waves = G.union(G.line(G.path(*[G.bezier((x, -0.4), (x + 0.12, -0.3), (x + 0.24, -0.4)) for x in (-0.6, -0.36, -0.12, 0.12, 0.36)]), 0.045),
                    G.line(G.path(*[G.bezier((x, -0.53), (x + 0.12, -0.43), (x + 0.24, -0.53)) for x in (-0.48, -0.24, 0.0, 0.24)]), 0.045))
    mark = G.union(bird, waves) & frame.buffer(-0.1)
    return dress(year, frame, mark, m.colour, field_colour='#1d2c3f')


def _wren():
    body = G.ellipse(0.42, 0.3, 0.0, 0.0)
    head = G.circle(0.2, 0.32, 0.18)
    beak = G.poly([(0.48, 0.22), (0.68, 0.16), (0.48, 0.12)])
    tail = G.poly([(-0.3, 0.1), (-0.62, 0.6), (-0.5, 0.66), (-0.2, 0.22)])
    legs = G.union(G.line([(0.04, -0.24), (0.0, -0.5)], 0.035), G.line([(0.16, -0.24), (0.18, -0.5)], 0.035))
    perch = G.line([(-0.5, -0.52), (0.6, -0.52)], 0.06)
    eye = G.circle(0.04, 0.38, 0.22)
    wing = G.line(G.bezier((-0.22, 0.06), (0.0, -0.04), (0.2, 0.04)), 0.03)
    return G.union(body, head, beak, tail, legs, perch) - eye - wing


@make('pembrey', 'Pembrey', 'Wales', 1947, 'Tiny cars, clever packaging', '#1d5a3c', 'Marcellus', families=('Wren',))
def pembrey(m, year):
    # A wren on a twig: small, quick and cocky, like the make's cars.
    frame = G.circle(1.0)
    mark = G.fit(_wren(), w=1.3, y=0.0)
    return dress(year, frame, mark, m.colour, field_colour='#f3efe2' if era_of(year) in ('classic', 'chrome') else None)


@make('kazehara', 'Kazehara', 'Japan', 1936, 'Tuned sixes and turbo coupes', '#c8102e', 'Michroma',
      families=('Ronin', 'Kitsune', 'Suzaku', 'Raijin', 'Arashi'))
def kazehara(m, year):
    # Three gusts of wind ("kaze") sweeping across a disc, each curling at its tail.
    frame = G.circle(1.0)
    gusts = []
    for y, x0, x1 in ((0.34, -0.66, 0.6), (0.0, -0.8, 0.72), (-0.34, -0.6, 0.5)):
        gusts.append(G.line(G.path([(x0, y)], G.bezier((x0, y), (x1 * 0.6, y + 0.02), (x1, y + 0.02)),
                                   G.arc_pts(0.1, 270, 450 + 90, x1, y + 0.12)), 0.08, cap='flat'))
    mark = G.union(gusts) & frame.buffer(-0.12)
    return dress(year, frame, mark, m.colour, field_colour='#121212' if era_of(year) in ('jewel', 'flat') else None)


@make('minato', 'Minato', 'Japan', 1951, 'Light cars, rotaries, mid engines', '#127a86', 'Audiowide',
      families=('Pixel', 'Zephyr', 'Hayate'))
def minato(m, year):
    # A harbour wave curling into an M, and under it the make's small smile.
    frame = G.ellipse(1.0, 0.72)
    wave = G.line(G.path(G.bezier((-0.62, -0.06), (-0.5, 0.52), (-0.18, 0.44), (0.0, 0.04)),
                         G.bezier((0.0, 0.04), (0.18, 0.44), (0.5, 0.52), (0.62, -0.06))), 0.1, cap='round')
    smile = G.arc(0.5, 215, 325, 0.08, 0, 0.0)
    mark = G.union(wave, smile)
    return dress(year, frame, mark, m.colour)


@make('redfield', 'Redfield', 'USA', 1908, 'V8s for everyone, trucks', '#b5121b', 'BebasNeue',
      script='Lobster', families=('Coyle', 'Mustero', 'Stormhawk', 'Dustwolf', 'Interstate'))
def redfield(m, year):
    # A wide plate with stepped ends (furrows in a red field), three bars across it like the
    # make's grilles, and the name stamped through the middle bar.
    frame = G.union(G.rect(1.9, 0.6), G.rect(1.7, 0.78), G.rect(1.5, 0.94))
    bars = G.union(G.rect(1.6, 0.1, 0, 0.27), G.rect(1.6, 0.1, 0, -0.27))
    name = G.text('REDFIELD', m.font, 0.3, tracking=0.12)
    mark = G.union(bars, name)
    return dress(year, frame, mark, m.colour, frame_inner=0.06)


@make('harlan', 'Harlan', 'USA', 1919, 'Brute force, vans, army trucks', '#f2a900', 'BlackOpsOne',
      families=('Hexen', 'Nomad', 'Drudge', 'Bandera', 'Cayuse'))
def harlan(m, year):
    # An anvil (brute force) in a six-sided plate standing on a point.
    frame = G.ngon(6, 1.0, rot=90)
    anvil = G.poly([(-0.7, 0.3), (0.5, 0.3), (0.56, 0.18), (0.3, 0.08), (0.2, -0.1), (0.36, -0.3), (0.36, -0.42),
                    (-0.36, -0.42), (-0.36, -0.3), (-0.2, -0.1), (-0.26, 0.08), (-0.46, 0.12), (-0.7, 0.18)])
    horn = G.poly([(-0.7, 0.3), (-0.7, 0.18), (-0.88, 0.26)])
    spark = G.union(G.star(4, 0.16, 0.04, 0.28, 0.54), G.star(4, 0.09, 0.025, 0.02, 0.6))
    mark = G.union(anvil, horn, spark)
    return dress(year, frame, mark, m.colour)


def _flywheel(r=0.52):
    rim = G.ring(r, 0.1)
    hub = G.circle(0.12)
    spokes = G.union([G.rotate(G.line(G.bezier((0.0, 0.08), (0.14, 0.2), (0.12, r - 0.06)), 0.05), a) for a in range(0, 360, 60)])
    return G.union(rim, hub, spokes) - G.circle(0.045)


@make('corliss', 'Corliss', 'USA', 1911, 'Chrome, comfort, lowriders', '#7a0f2a', 'PlayfairDisplay', script='Pacifico',
      metal='gold', families=('La Reina', 'Grand Eight', 'Imperatrice', 'Rampart', 'Argent'))
def corliss(m, year):
    # The founder's steam-engine flywheel in a tall scalloped cameo, a C sweeping round it.
    cameo = G.ellipse(0.8, 1.0)
    scallops = G.union([G.circle(0.14, 0.8 * math.cos(math.radians(a)), 1.0 * math.sin(math.radians(a))) for a in range(0, 360, 20)])
    frame = G.union(cameo.buffer(-0.08), scallops) & G.ellipse(0.9, 1.1)
    c = G.arc(0.68, 50, 310, 0.1, 0, 0)
    mark = G.union(_flywheel(0.46), c)
    return dress(year, frame, mark, m.colour, metal=m.metal, frame_inner=0.12)


@make('ironwake', 'Ironwake', 'USA', 1919, 'Big V-twin cruisers', '#0d5e63', 'RussoOne', families=('Drifter', 'Highwayman', 'Nightfall'))
def ironwake(m, year):
    # Two finned cylinders in a V over three lines of wake.
    frame = G.union(G.circle(0.8), G.rect(2.0, 0.36, 0, -0.1, r=0.08))

    def cyl(a):
        c = G.union(G.rect(0.26, 0.6, 0, 0.32), *[G.rect(0.38, 0.05, 0, 0.1 + 0.09 * i) for i in range(6)])
        return G.rotate(c, a, origin=(0, 0))

    v = G.union(cyl(26), cyl(-26), G.circle(0.16, 0, 0.0))
    wake = G.union([G.line([(-0.9 + 0.12 * i, -0.08 - 0.1 * i), (0.9 - 0.12 * i, -0.08 - 0.1 * i)], 0.045) for i in range(3)])
    mark = G.union(G.move(v, 0, 0.02) - G.rect(2, 0.4, 0, -0.2), wake) & frame.buffer(-0.07)
    return dress(year, frame, mark, m.colour)


@make('stelvar', 'Stelvar', 'Austria', 1953, 'Off-road bikes', '#ffcc00', 'RacingSansOne', families=('MX', 'SM'))
def stelvar(m, year):
    # A switchback mountain road climbing a slanted plate.
    frame = G.poly([(-0.86, -0.6), (0.6, -0.6), (0.96, 0.6), (-0.5, 0.6)])
    road = G.line([(-0.6, -0.42), (0.4, -0.3), (-0.3, -0.06), (0.52, 0.08), (-0.1, 0.3), (0.62, 0.42)], 0.1, join='mitre')
    mark = road & frame.buffer(-0.08)
    return dress(year, frame, mark, m.colour)


@make('tarrock', 'Tarrock', 'USA', 1954, 'ATVs and side-by-sides', '#5b6b2f', 'BlackOpsOne', families=('Bandit', 'Packhorse', 'Sidewinder'))
def tarrock(m, year):
    # A tor (stacked rock slabs on a hill) inside a rough, many-sided boulder.
    frame = G.poly([(-0.92, -0.2), (-0.7, 0.5), (-0.2, 0.82), (0.46, 0.74), (0.9, 0.3), (0.86, -0.4), (0.4, -0.78),
                    (-0.36, -0.8), (-0.8, -0.56)])
    slabs = G.union(G.rect(0.7, 0.16, -0.06, 0.32, r=0.05), G.rect(0.5, 0.16, 0.06, 0.14, r=0.05),
                    G.rect(0.82, 0.18, -0.02, -0.06, r=0.05))
    hill = G.poly(G.path(G.bezier((-0.86, -0.56), (-0.3, -0.12), (0.3, -0.12), (0.86, -0.56))))
    mark = G.union(slabs, hill - G.rect(2, 0.1, 0, -0.16)) & frame.buffer(-0.1)
    return dress(year, frame, mark, m.colour, field_colour='#1a1c12')


# ============================================================================================
# The makes already in the game (docs/wiki vehicle family tree)

@make('hoshida', 'Hoshida', 'Japan', 1937, 'Sensible cars that last forever', '#1f3c88', 'Saira', families=('Serene',))
def hoshida(m, year):
    # A star ("hoshi") of two crossed squares round a ring, in a rounded square: plain and lasting.
    frame = G.rect(1.7, 1.5, r=0.5)
    st = G.union(G.rect(0.74, 0.74), G.rotate(G.rect(0.74, 0.74), 45)) - G.circle(0.3)
    mark = G.union(st, G.circle(0.16)) - G.ring(0.3, 0.05)
    bar = G.rect(1.5, 0.06, 0, 0) - G.circle(0.56)
    return dress(year, frame, G.union(mark, bar), m.colour)


@make('sorano', 'Sorano', 'Japan', 1948, 'Engines first, small and revvy', '#d7191c', 'RussoOne', families=('Pace',))
def sorano(m, year):
    # An S drawn as two sweeps of sky over a horizon, in a forward-leaning plate.
    frame = G.skew(G.rect(1.7, 1.2, r=0.18), -14)
    top = G.line(G.path(G.bezier((0.5, 0.34), (0.1, 0.5), (-0.5, 0.36), (-0.36, 0.08)), G.bezier((-0.36, 0.08), (-0.2, -0.06), (0.2, 0.06), (0.36, -0.08)),
                        G.bezier((0.36, -0.08), (0.5, -0.36), (-0.1, -0.5), (-0.5, -0.34))), 0.13)
    mark = G.skew(top, -14) & frame.buffer(-0.1)
    return dress(year, frame, mark, m.colour)


@make('halden', 'Halden', 'USA', 1925, 'Big V8s, police cars', '#b80f0a', 'Oswald', script='Lobster', families=('Brawler', 'Eight'))
def halden(m, year):
    # A keep with three merlons and a gate, on a pointed shield: the fortress in the name.
    frame = G.shield(1.5, 1.9, 'french', y=-0.05)
    keep = G.union(G.rect(0.8, 0.7, 0, -0.04), *[G.rect(0.18, 0.2, x, 0.38) for x in (-0.31, 0.0, 0.31)])
    gate = G.union(G.rect(0.24, 0.24, 0, -0.27), G.circle(0.12, 0, -0.15))
    slots = G.union(G.rect(0.06, 0.16, -0.22, 0.08), G.rect(0.06, 0.16, 0.22, 0.08))
    mark = keep - gate - slots
    band = G.rect(2, 0.12, 0, -0.52) & frame.buffer(-0.1)
    return dress(year, frame, G.union(mark, band), m.colour, field_colour='#151515',
                 accent=(G.rect(2, 0.36, 0, 0.66) & frame.buffer(-0.07), ('enamel', m.colour)))


@make('garland', 'Garland', 'USA', 1903, 'Trucks, vans and the family SUV', '#c0262d', 'AlfaSlabOne', script='Lobster',
      families=('G-series', 'Heavy G', 'Trailmaster', 'Haulmate', 'Model S', 'Model C'))
def garland(m, year):
    # A red hexagon (as the collection's Stockyard Bull wears it) with a garland of leaves round a G.
    frame = G.ngon(6, 1.0, rot=0)
    g = G.text('G', 'AlfaSlabOne', 0.62)
    leaves = []
    for side in (1, -1):
        for i, a in enumerate(range(-60, 70, 26)):
            ang = math.radians(a)
            x, y = side * 0.62 * math.cos(ang), 0.62 * math.sin(ang)
            leaf = G.rotate(G.ellipse(0.1, 0.045), (a + 90 if side > 0 else 90 - a) + 30 * side, origin=(0, 0))
            leaves.append(G.move(leaf, x, y))
        leaves.append(G.arc(0.58, -70, 75, 0.03) if side > 0 else G.arc(0.58, 105, 250, 0.03))
    mark = G.union(g, leaves)
    return dress(year, frame, mark, m.colour)


@make('albrecht', 'Albrecht', 'Germany', 1948, 'Rear engines and racing', '#2a2a2a', 'Saira', families=('920',))
def albrecht(m, year):
    # An A made of two tapering blades under one curve: the 920's roof falling to its tail.
    frame = G.circle(1.0)
    left = G.poly([(-0.06, 0.5), (0.04, 0.5), (-0.36, -0.5), (-0.5, -0.5)])
    right = G.poly([(0.0, 0.5), (0.1, 0.5), (0.5, -0.5), (0.36, -0.5)])
    roof = G.line(G.bezier((-0.72, -0.04), (-0.3, 0.62), (0.4, 0.5), (0.74, -0.26)), 0.06)
    mark = G.union(left, right, roof, G.rect(0.5, 0.06, 0.0, -0.16)) & frame.buffer(-0.12)
    return dress(year, frame, mark, m.colour, accent=(G.rect(2, 0.12, 0, -0.66) & G.circle(0.9), ('enamel', '#c41e24')))


@make('rhenwald', 'Rhenwald', 'Germany', 1916, 'Fast saloons', '#204a2f', 'Oswald', families=('R',))
def rhenwald(m, year):
    # A pine over the river: the forest half green, the water half blue, split by a wave.
    frame = G.circle(1.0)
    pine = G.union(G.poly([(0, 0.66), (0.26, 0.3), (0.12, 0.3), (0.34, 0.0), (0.16, 0.0), (0.4, -0.3), (-0.4, -0.3), (-0.16, 0.0),
                           (-0.34, 0.0), (-0.12, 0.3), (-0.26, 0.3)]), G.rect(0.1, 0.16, 0, -0.36))
    waves = G.union(G.line(G.path(*[G.bezier((x, -0.5), (x + 0.15, -0.42), (x + 0.3, -0.5)) for x in (-0.75, -0.45, -0.15, 0.15, 0.45)]), 0.05),
                    G.line(G.path(*[G.bezier((x, -0.64), (x + 0.15, -0.56), (x + 0.3, -0.64)) for x in (-0.6, -0.3, 0.0, 0.3)]), 0.05))
    mark = G.union(pine, waves) & frame.buffer(-0.1)
    water = G.circle(0.93) & G.rect(2, 1, 0, -0.95)
    return dress(year, frame, mark, m.colour, accent=(water, ('enamel', '#2c5fa0')))


@make('voltaic', 'Voltaic', 'USA', 1955, 'Electric only, then and now', '#0b6fbf', 'Orbitron', ev=True, glow='#8fe1ff',
      families=('Arc',))
def voltaic(m, year):
    # A V drawn as a bolt of current in a capsule; lit on today's cars.
    frame = G.rect(1.9, 0.9, r=0.4)
    bolt = G.poly([(-0.5, 0.3), (-0.32, 0.3), (-0.08, -0.06), (0.02, 0.1), (0.32, 0.3), (0.5, 0.3), (0.06, -0.34), (-0.04, -0.18)])
    return dress(year, frame, bolt, m.colour, glow=m.glow if era_of(year) == 'flat' else None)


@make('varenna', 'Varenna', 'Italy', 1962, 'Mid-engine V12s', '#c4161c', 'Michroma', families=('Fulmine',))
def varenna(m, year):
    # A Y of lightning ("fulmine") in a diamond: the Y-shaped lamp graphic of its cars.
    frame = G.circle(1.3, -0.62, 0) & G.circle(1.3, 0.62, 0)
    stem = G.poly([(-0.06, -0.62), (0.06, -0.62), (0.08, 0.0), (-0.08, 0.0)])
    arms = G.union(G.poly([(-0.08, 0.0), (0.06, 0.04), (-0.32, 0.5), (-0.4, 0.44)]),
                   G.poly([(0.08, 0.0), (-0.06, 0.04), (0.32, 0.5), (0.4, 0.44)]))
    mark = G.union(stem, arms, G.circle(0.08, 0, 0.02))
    return dress(year, frame, mark, m.colour, field_colour='#f4d23c' if era_of(year) in ('classic', 'chrome') else None)


@make('aeon', 'Aeon', 'USA', 1985, 'One car, hidden: the time car', '#2a1a4a', 'Orbitron', families=('Hourglass',), glow='#b48cff')
def aeon(m, year):
    # An hourglass inside an orbit.
    frame = G.circle(1.0)
    glass = G.union(G.poly([(-0.32, 0.5), (0.32, 0.5), (0.04, 0.0), (0.32, -0.5), (-0.32, -0.5), (-0.04, 0.0)]),
                    G.rect(0.8, 0.07, 0, 0.56), G.rect(0.8, 0.07, 0, -0.56))
    orbit = G.rotate(G.oval_ring(0.8, 0.28, 0.05), 24)
    return dress(year, frame, G.union(glass, orbit) & G.circle(0.88), m.colour)


# The collection's makes ("Custom Blender car models")

@make('calloway', 'Calloway', 'USA', 1922, 'Luxury', '#16233f', 'PlayfairDisplay', script='GreatVibes', metal='gold',
      families=('Ward Boss', 'Gilt Coast'))
def calloway(m, year):
    # A calla lily on a heater shield.
    frame = G.shield(1.5, 1.9, 'heater')
    flower = G.poly(G.path(G.bezier((0.0, -0.18), (-0.38, 0.1), (-0.32, 0.56), (-0.06, 0.72)),
                           G.bezier((-0.06, 0.72), (0.1, 0.58), (0.34, 0.62), (0.44, 0.7)),
                           G.bezier((0.44, 0.7), (0.34, 0.3), (0.2, 0.0), (0.0, -0.18))))
    spadix = G.line([(0.02, 0.0), (0.06, 0.48)], 0.07)
    stem = G.line(G.bezier((0.0, -0.16), (0.04, -0.4), (-0.04, -0.6)), 0.06)
    leaf = G.poly(G.path(G.bezier((0.0, -0.4), (0.3, -0.3), (0.44, -0.08)), G.bezier((0.44, -0.08), (0.2, -0.2), (0.0, -0.4))))
    mark = G.union(flower - spadix.buffer(0.03), spadix, stem, leaf)
    return dress(year, frame, G.fit(mark, h=1.2, y=0.05), m.colour, metal=m.metal)


@make('kessick', 'Kessick', 'USA', 1946, 'Leisure: wagons, campers, fun', '#1aa3a3', 'Bungee', script='Pacifico',
      families=('Lakefront', 'Riverboat'))
def kessick(m, year):
    # A jet pod (the make's tail lamps) with a K riding on it and three speed lines.
    frame = G.poly(G.path(G.bezier((-1.0, 0.0), (-0.9, 0.42), (0.2, 0.5), (1.0, 0.1)), [(1.0, -0.1)],
                          G.bezier((1.0, -0.1), (0.2, -0.5), (-0.9, -0.42), (-1.0, 0.0))))
    k = G.text('K', 'Bungee', 0.5, x=-0.3)
    lines = G.union([G.rect(0.6 - 0.12 * i, 0.06, 0.25 + 0.06 * i, 0.14 - 0.14 * i, r=0.03) for i in range(3)])
    return dress(year, frame, G.union(k, lines), m.colour, frame_inner=0.06)


@make('holloway', 'Holloway Coachworks', 'England', 1946, 'Grand tourers', '#3b2a1a', 'Cinzel', families=('Widowmaker', 'Marcade Flyer'))
def holloway(m, year):
    # An H and C monogram in a coach-lamp outline (the make started building coaches).
    frame = G.union(G.rect(1.2, 1.5, 0, -0.1, r=0.22), G.rect(0.7, 0.24, 0, 0.72, r=0.08))
    h = G.text('H', m.font, 0.7, x=0.0)
    c = G.arc(0.48, 40, 320, 0.1, 0, -0.04, cap='flat')
    mark = G.union(h, c - G.rect(0.36, 0.8, 0, -0.04))
    return dress(year, frame, mark, m.colour)


@make('packwood', 'Packwood', 'USA', 1899, 'Coachbuilt cars', '#2e4a26', 'PlayfairDisplay', metal='brass',
      families=('Imperial', 'Magnificent'))
def packwood(m, year):
    # An oak tree in a lozenge: the coachbuilder's wood.
    frame = G.poly([(0, 1.0), (0.8, 0.0), (0, -1.0), (-0.8, 0.0)]).buffer(0.06)
    crown = G.union(G.circle(0.26, 0, 0.3), G.circle(0.2, -0.24, 0.18), G.circle(0.2, 0.24, 0.18), G.circle(0.18, -0.14, 0.42),
                    G.circle(0.18, 0.14, 0.42))
    trunk = G.poly([(-0.06, 0.12), (0.06, 0.12), (0.1, -0.4), (0.2, -0.48), (-0.2, -0.48), (-0.1, -0.4)])
    mark = G.union(crown, trunk) - G.union(G.circle(0.04, -0.1, 0.26), G.circle(0.04, 0.12, 0.34), G.circle(0.04, 0.2, 0.16))
    return dress(year, frame, mark, m.colour, metal=m.metal)


@make('lincolnshire', 'Lincolnshire', 'England', 1924, 'Formal cars (the Ghost)', '#1b1b3a', 'Cinzel')
def lincolnshire(m, year):
    # A wheat sheaf on a pointed shield.
    frame = G.shield(1.4, 1.8, 'heater')
    stalks = G.union([G.line([(0, -0.5), (0.24 * s, 0.4)], 0.035) for s in (-1, -0.5, 0, 0.5, 1)])
    ears = G.union([G.move(G.ellipse(0.06, 0.16), 0.24 * s, 0.48) for s in (-1, -0.5, 0, 0.5, 1)])
    tie = G.rect(0.4, 0.08, 0, -0.12)
    return dress(year, frame, G.union(stalks, ears, tie), m.colour)


@make('checkered', 'Checkered Motors', 'USA', 1922, 'Taxi cabs', '#f5c400', 'BebasNeue')
def checkered(m, year):
    # A round badge with a checker band across it and the make's C.
    frame = G.circle(1.0)
    band = G.union([G.rect(0.18, 0.18, -0.81 + 0.18 * i, 0.09 if i % 2 else -0.09) for i in range(10)]) & G.circle(0.9)
    c = G.arc(0.5, 40, 320, 0.12, cap='flat')
    return dress(year, frame, G.union(c - G.rect(2, 0.4, 0, 0), band), m.colour, field_colour='#151515')


@make('pullmine', 'Pullmine Car Co.', 'USA', 1880, 'Parlor cars, rail and road', '#5a2d0c', 'AlfaSlabOne', metal='brass')
def pullmine(m, year):
    # A riveted plate with a P over a rail.
    frame = G.rect(1.8, 1.1, r=0.1)
    p = G.text('P', m.font, 0.56, y=0.08)
    rail = G.union(G.rect(1.3, 0.06, 0, -0.34), *[G.rect(0.06, 0.12, x, -0.38) for x in (-0.5, -0.25, 0, 0.25, 0.5)])
    rivets = G.union([G.circle(0.04, x, y) for x in (-0.76, 0.76) for y in (-0.42, 0.42)])
    return dress(year, frame, G.union(p, rail, rivets), m.colour, metal=m.metal)


@make('pemberton', 'Pemberton Motor Company', 'USA', 2019, 'Sterling Pemberton\'s bespoke cars', '#0d0d0d', 'Marcellus', metal='gold')
def pemberton(m, year):
    # A P that is also a tower, on a tall black plaque.
    frame = G.rect(0.9, 1.9, r=0.06)
    tower = G.union(G.rect(0.16, 1.3, -0.12, -0.1), G.rect(0.04, 0.3, -0.12, 0.7))
    bowl = G.arc(0.22, -90, 90, 0.1, -0.04, 0.3, cap='flat')
    bars = G.union([G.rect(0.04, 0.04, -0.12, y) for y in (-0.5, -0.3, -0.1)])
    return dress(year, frame, G.union(tower - bars, bowl, G.rect(0.18, 0.1, 0.0, 0.08), G.rect(0.18, 0.1, 0.0, 0.52)),
                 m.colour, metal=m.metal)


# ============================================================================================
# Work, city and army makes (one kind of vehicle each; badges are plainer and tougher)

def _work(slug, name, country, founded, known, colour, font, frame, mark, field=None, metal='chrome', group='work', modern='colour'):
    @make(slug, name, country, founded, known, colour, font, metal=metal, group=group, modern=modern)
    def fn(m, year, frame=frame, mark=mark):
        return dress(year, frame(), G.fit(mark(), w=1.25, h=1.15) & frame().buffer(-0.1), m.colour, field_colour=field,
                     metal=m.metal)
    return fn


def _halberd():
    shaft = G.rect(0.08, 1.6, 0.06, -0.1)
    blade = G.poly(G.path([(0.1, 0.42)], G.bezier((0.1, 0.42), (0.5, 0.5), (0.62, 0.18)), G.bezier((0.62, 0.18), (0.6, -0.02), (0.5, -0.12)),
                          [(0.1, -0.02)]))
    spike = G.poly([(0.02, 0.6), (0.1, 0.6), (0.06, 0.95)])
    hook = G.poly([(0.02, 0.36), (0.02, 0.1), (-0.3, 0.3)])
    return G.union(shaft, blade, spike, hook)


def _hopper():
    return G.union(G.poly([(-0.6, -0.4), (0.6, -0.4), (0.6, 0.1), (0.1, 0.5), (-0.6, 0.5)]) - G.union(
        [G.rect(0.05, 0.6, x, 0.0) for x in (-0.4, -0.2, 0.0)]), G.text('H', 'BlackOpsOne', 0.3, 0.32, -0.12))


def _broom():
    fan = G.union([G.line([(0, 0.0), (0.7 * math.cos(math.radians(a)), -0.7 * math.sin(math.radians(a)))], 0.05)
                   for a in range(20, 170, 12)])
    return G.union(fan, G.circle(0.18), G.ring(0.72, 0.06) & G.rect(2, 1, 0, -0.5))


def _north():
    return G.union(G.poly([(0, 0.8), (0.3, 0.1), (0.1, 0.18), (0.1, -0.3), (-0.1, -0.3), (-0.1, 0.18), (-0.3, 0.1)]),
                   G.rect(1.4, 0.1, 0, -0.5), G.rect(1.4, 0.05, 0, -0.66))


def _ingot():
    return G.union(G.poly([(-0.5, 0.3), (0.5, 0.3), (0.7, -0.3), (-0.7, -0.3)]), G.rect(1.4, 0.1, 0, -0.45)) - G.text('I', 'BlackOpsOne', 0.36)


def _bridge():
    deck = G.rect(1.6, 0.1, 0, 0.16)
    arch = G.ring(0.6, 0.1, 0, -0.42) & G.rect(2, 1, 0, 0.08)
    piers = G.union([G.rect(0.05, 0.4, x, -0.06) for x in (-0.36, -0.18, 0, 0.18, 0.36)]) & G.circle(0.6, 0, -0.42).buffer(0.1)
    stones = G.union([G.rect(0.36, 0.1, x, -0.5) for x in (-0.6, 0.6)])
    return G.union(deck, arch, piers, stones)


def _hook():
    return G.union(G.rect(0.08, 0.5, 0, 0.5), G.ring(0.12, 0.05, 0, 0.82), G.arc(0.3, 180, 380, 0.12, 0, -0.1, cap='flat'),
                   G.poly([(0.26, -0.02), (0.38, 0.12), (0.32, -0.12)]))


def _step():
    # A G standing on the step of a step van.
    g = G.text('G', 'RussoOne', 0.62, 0.0, 0.16)
    step = G.poly([(-0.6, -0.36), (0.2, -0.36), (0.2, -0.52), (0.6, -0.52), (0.6, -0.62), (0.1, -0.62), (0.1, -0.46), (-0.6, -0.46)])
    return G.union(g, step)


def _horn():
    return G.union(G.ring(0.28, 0.08, -0.12, 0.08), G.poly([(0.1, 0.12), (0.7, 0.36), (0.7, -0.2), (0.1, 0.04)]),
                   G.rect(0.6, 0.06, -0.4, -0.3))


def _grass():
    blades = []
    for i, x in enumerate((-0.48, -0.24, 0, 0.24, 0.48)):
        h = 0.6 + 0.18 * (i % 2)
        blades.append(G.poly(G.path(G.bezier((x - 0.06, -0.4), (x - 0.02, 0.1), (x + 0.12 * (1 if i % 2 else -1), h)),
                                    G.bezier((x + 0.12 * (1 if i % 2 else -1), h), (x + 0.04, 0.1), (x + 0.06, -0.4)))))
    return G.union(blades, G.rect(1.2, 0.08, 0, -0.44))


def _prairie():
    # A low sun over a flat prairie horizon, a road running to it.
    sun = G.circle(0.34, 0, 0.0) & G.rect(2, 1, 0, 0.5)
    rays = G.union([G.rotate(G.rect(0.05, 0.18, 0, 0.5), a, origin=(0, 0)) for a in range(-70, 80, 20)])
    horizon = G.rect(1.8, 0.07, 0, -0.04)
    road = G.poly([(-0.5, -0.7), (0.5, -0.7), (0.04, -0.08), (-0.04, -0.08)]) - G.union(
        [G.rect(0.04, 0.1, 0, y) for y in (-0.6, -0.4, -0.24)])
    return G.union(sun, rays, horizon, road)


def _flame_chevron():
    flame = G.poly(G.path(G.bezier((0, 0.8), (0.4, 0.4), (0.3, 0.0), (0.0, -0.1)), G.bezier((0.0, -0.1), (-0.3, 0.0), (-0.36, 0.3), (-0.1, 0.5)),
                          G.bezier((-0.1, 0.5), (0.0, 0.4), (0.06, 0.6), (0, 0.8))))
    chev = G.poly([(-0.6, -0.2), (0, -0.5), (0.6, -0.2), (0.6, -0.36), (0, -0.66), (-0.6, -0.36)])
    return G.union(flame, chev)


def _star_fort():
    return G.star(5, 0.82, 0.5) - G.star(5, 0.56, 0.32) | G.circle(0.14)


def _road():
    left = G.poly([(-0.7, -0.6), (-0.5, -0.6), (-0.04, 0.4), (-0.08, 0.4)])
    right = G.scale(left, -1, 1)
    dashes = G.union([G.poly([(-0.03 * (1 - t), y), (0.03 * (1 - t), y), (0.02 * (1 - t), y + 0.14 * (1 - t)), (-0.02 * (1 - t), y + 0.14 * (1 - t))])
                      for t, y in ((0.0, -0.56), (0.4, -0.22), (0.7, 0.06), (0.88, 0.26))])
    sun = G.arc(0.3, 0, 180, 0.06, 0, 0.46, cap='flat')
    return G.union(left, right, dashes, sun)


def _cone():
    cone = G.poly([(-0.24, 0.0), (0.24, 0.0), (0.0, -0.8)]) - G.union(G.line([(-0.2, -0.1), (0.1, -0.5)], 0.03), G.line([(0.2, -0.1), (-0.1, -0.5)], 0.03))
    scoop = G.union(G.circle(0.24, 0, 0.18), G.circle(0.16, -0.18, 0.04), G.circle(0.16, 0.18, 0.04), G.circle(0.12, 0, 0.44))
    return G.union(cone, scoop, G.circle(0.06, 0.04, 0.6))


def _wcircle():
    return G.circle(1.0)


def _whex():
    return G.ngon(6, 1.0, rot=0)


def _wshield():
    return G.shield(1.5, 1.9, 'french')


def _wrect():
    return G.rect(1.9, 1.3, r=0.16)


def _woct():
    return G.ngon(8, 1.0, rot=22.5)


def _f_axe():
    return G.poly(G.path([(-0.7, 0.9), (0.7, 0.9)], G.bezier((0.7, 0.9), (0.9, 0.2), (0.6, -0.5), (0.0, -1.0)),
                         G.bezier((0.0, -1.0), (-0.6, -0.5), (-0.9, 0.2), (-0.7, 0.9))))


def _f_trap():
    return G.poly([(-1.0, -0.6), (1.0, -0.6), (0.7, 0.6), (-0.7, 0.6)]).buffer(0.06)


def _f_flatcircle():
    return G.circle(1.0) & G.rect(2.2, 1.8, 0, 0.1)


def _f_squircle():
    return G.rect(1.7, 1.7, r=0.3)


def _f_arch():
    return G.union(G.rect(1.6, 1.0, 0, -0.4), G.ellipse(0.8, 0.7, 0, 0.1))


def _f_tri():
    return G.poly([(0, 1.0), (1.0, -0.72), (-1.0, -0.72)]).buffer(0.1)


def _f_tilt():
    return G.rotate(G.rect(1.5, 1.5, r=0.22), 10)


def _f_envelope():
    return G.rect(2.0, 1.2, r=0.06)


def _f_wideoval():
    return G.ellipse(1.0, 0.6)


def _f_chevron():
    return G.poly([(-0.85, 0.9), (0.85, 0.9), (0.85, -0.3), (0, -1.0), (-0.85, -0.3)])


def _f_pentagon_sign():
    return G.poly([(-0.85, -0.9), (0.85, -0.9), (0.85, 0.35), (0, 1.0), (-0.85, 0.35)]).buffer(0.05)


def _f_scallop():
    return G.union(G.circle(0.85), *[G.circle(0.16, 0.86 * math.cos(math.radians(a)), 0.86 * math.sin(math.radians(a))) for a in range(0, 360, 30)])


def _f_tab():
    return G.poly([(-0.9, 0.7), (0.9, 0.7), (0.9, -0.4), (0.5, -0.8), (-0.9, -0.8)])


def _f_winged_circle():
    return G.union(G.circle(0.62), G.poly([(-1.0, 0.18), (1.0, 0.18), (0.8, -0.06), (-0.8, -0.06)]))


def _f_barn():
    return G.poly([(-0.8, -0.9), (0.8, -0.9), (0.8, 0.2), (0.5, 0.62), (0, 0.9), (-0.5, 0.62), (-0.8, 0.2)])


def _f_drop():
    return G.poly(G.path(G.bezier((0, 1.0), (0.4, 0.5), (0.8, 0.0), (0.8, -0.3)), G.arc_pts(0.8, 0, -180, 0, -0.3)[1:],
                         G.bezier((-0.8, -0.3), (-0.8, 0.0), (-0.4, 0.5), (0, 1.0))))


def _f_pill():
    return G.rect(2.0, 1.0, r=0.48)


def _f_tall():
    return G.rect(1.2, 1.9, r=0.14)


def _f_rtri():
    return G.poly([(-0.9, 0.7), (0.9, 0.7), (0.0, -0.9)]).buffer(0.12)


def _f_notched():
    return G.circle(1.0) - G.rect(0.3, 0.3, 0, 1.0)


def _f_diamondsq():
    return G.rotate(G.rect(1.4, 1.4, r=0.16), 45)


def _f_cloud():
    return G.union(G.ellipse(1.0, 0.5, 0, -0.1), G.circle(0.45, -0.3, 0.2), G.circle(0.5, 0.25, 0.25))


_work('halberd', 'Halberd', 'USA', 1902, 'Fire engines (Vanguard)', '#b0121b', 'Oswald', _f_axe, _halberd)
_work('hollis', 'Hollis', 'USA', 1938, 'Rear-loader garbage trucks', '#2f6d3a', 'BlackOpsOne', _f_trap, _hopper)
_work('kessel', 'Kessel', 'Germany', 1950, 'Street sweepers', '#e56b1f', 'Oswald', _f_flatcircle, _broom)
_work('northline', 'Northline', 'USA', 1946, 'Plows and patchers', '#f0a500', 'Oswald', _whex, _north, field='#1a1a1a')
_work('ironhead', 'Ironhead', 'USA', 1931, 'Dump trucks', '#5d6066', 'BlackOpsOne', _f_squircle, _ingot)
_work('stonebridge', 'Stonebridge', 'USA', 1928, 'Cement mixers', '#8a7350', 'Cinzel', _f_arch, _bridge)
_work('liftway', 'Liftway', 'USA', 1955, 'Boom trucks', '#e0b100', 'Oswald', _f_tri, _hook, field='#1d1d1d')
_work('garrity', 'Garrity', 'USA', 1936, 'Step vans and live trucks', '#2b5ca8', 'RussoOne', _f_tilt, _step)
_work('postline', 'Postline', 'USA', 1959, 'Mail trucks', '#1f4e9c', 'Oswald', _f_envelope, _horn)
_work('prairie_coach', 'Prairie Coach', 'USA', 1926, 'School buses (Scholar), city buses', '#e2a400', 'Oswald', _f_wideoval, _prairie)
_work('ardent', 'Ardent Defense', 'USA', 1941, 'Troop carriers', '#4b5320', 'BlackOpsOne', _f_chevron, _flame_chevron)
_work('bastion', 'Bastion', 'USA', 1972, 'Armoured cars (Rampart)', '#2b2f36', 'BlackOpsOne', _woct, _star_fort)
_work('overland', 'Overland', 'USA', 1932, 'Long-haul tractors (590)', '#0f3b6e', 'BebasNeue', _f_pentagon_sign, _road)
_work('mister_melty', 'Mister Melty', 'USA', 1958, 'Ice-cream trucks', '#f48fb1', 'Pacifico', _f_scallop, _cone, field='#5a301c')


# ============================================================================================
# The guide's other makers: boats, aircraft, rail, machines (group 'other')

def _crow_vane():
    arrow = G.union(G.rect(1.4, 0.05, 0, -0.1), G.poly([(0.7, -0.1), (0.5, 0.02), (0.5, -0.22)]),
                    G.poly([(-0.7, -0.1), (-0.56, 0.06), (-0.5, 0.06), (-0.62, -0.1), (-0.5, -0.26), (-0.56, -0.26)]))
    crow = G.poly([(-0.3, 0.0), (-0.1, 0.18), (0.1, 0.2), (0.22, 0.34), (0.34, 0.36), (0.42, 0.3), (0.32, 0.26), (0.28, 0.14),
                   (0.12, 0.02), (-0.06, -0.02)])
    return G.union(arrow, crow, G.rect(0.05, 0.5, 0, -0.38))


def _globe_rail():
    return G.union(G.ring(0.6, 0.07), G.oval_ring(0.28, 0.6, 0.05), G.rect(1.2, 0.05, 0, 0), G.rect(1.04, 0.05, 0, 0.3) & G.circle(0.6),
                   G.rect(1.04, 0.05, 0, -0.3) & G.circle(0.6), G.rect(1.8, 0.08, 0, -0.74))


def _claws():
    return G.union([G.rotate(G.poly(G.path(G.bezier((-0.06, -0.6), (-0.1, 0.0), (0.0, 0.6)), G.bezier((0.0, 0.6), (0.08, 0.0), (0.1, -0.6)))), 18,
                             origin=(0, 0)) for _ in [0]] +
                   [G.move(G.rotate(G.poly(G.path(G.bezier((-0.06, -0.6), (-0.1, 0.0), (0.0, 0.6)), G.bezier((0.0, 0.6), (0.08, 0.0), (0.1, -0.6)))), 18,
                                    origin=(0, 0)), dx, 0) for dx in (-0.34, 0.34)])


def _heart_furrows():
    heart = G.union(G.circle(0.34, -0.24, 0.12), G.circle(0.34, 0.24, 0.12), G.poly([(-0.56, 0.0), (0.56, 0.0), (0, -0.66)]))
    return heart - G.union([G.rect(1.4, 0.05, 0, y) for y in (-0.3, -0.14, 0.02, 0.18)])


def _watchtower():
    tower = G.poly([(-0.24, -0.7), (0.24, -0.7), (0.14, 0.1), (-0.14, 0.1)]) - G.rect(0.1, 0.2, 0, -0.56)
    cab = G.union(G.rect(0.44, 0.08, 0, 0.14), G.poly([(-0.26, 0.5), (0.26, 0.5), (0, 0.72)]))
    flame = G.poly(G.path(G.bezier((0, 0.44), (0.16, 0.34), (0.1, 0.18)), G.bezier((-0.1, 0.18), (-0.16, 0.34), (0, 0.44))))
    return G.union(tower, cab, flame, G.line([(-0.18, 0.18), (-0.18, 0.5)], 0.04), G.line([(0.18, 0.18), (0.18, 0.5)], 0.04))


def _watch_flame():
    outer = G.poly(G.path(G.bezier((0, 0.86), (0.5, 0.4), (0.52, -0.1), (0.3, -0.46)), G.bezier((0.3, -0.46), (0.1, -0.66), (-0.1, -0.66), (-0.3, -0.46)),
                          G.bezier((-0.3, -0.46), (-0.52, -0.1), (-0.3, 0.3), (-0.12, 0.4)), G.bezier((-0.12, 0.4), (-0.1, 0.2), (0.06, 0.5), (0, 0.86))))
    inner = G.poly(G.path(G.bezier((0.02, 0.2), (0.26, -0.06), (0.24, -0.3), (0.0, -0.46)), G.bezier((0.0, -0.46), (-0.24, -0.3), (-0.18, -0.1), (0.02, 0.2))))
    return G.union(outer - inner.buffer(0.05), inner)


def _alder():
    leaf = G.ellipse(0.32, 0.48, 0, 0.18) - G.line([(0, -0.3), (0, 0.6)], 0.03)
    road = G.union(G.poly([(-0.7, -0.7), (-0.5, -0.7), (-0.1, -0.3), (-0.18, -0.3)]), G.poly([(0.7, -0.7), (0.5, -0.7), (0.1, -0.3), (0.18, -0.3)]))
    return G.union(leaf, road, G.line([(0, -0.3), (0, -0.7)], 0.04))


def _snow_wind():
    arms = G.union([G.rotate(G.union(G.rect(0.06, 0.6, 0, 0.3), G.line([(0, 0.4), (0.12, 0.52)], 0.05), G.line([(0, 0.4), (-0.12, 0.52)], 0.05)), a)
                    for a in range(0, 360, 60)])
    return arms


def _wheel_flag():
    rim = G.ring(0.6, 0.12)
    spokes = G.union([G.rotate(G.rect(0.08, 0.5, 0, -0.25), a) for a in (0, 120, 240)])
    return G.union(rim, spokes, G.circle(0.12))


def _pip():
    # The Pip from the front: a bubble body, two big round lamps, a small grin.
    body = G.union(G.ellipse(0.62, 0.42, 0, -0.06), G.ellipse(0.4, 0.34, 0, 0.26))
    screen = G.ellipse(0.3, 0.16, 0, 0.3)
    lamps = G.union(G.circle(0.13, -0.36, -0.08), G.circle(0.13, 0.36, -0.08))
    grin = G.arc(0.2, 215, 325, 0.05, 0, 0.02)
    wheels = G.union(G.rect(0.16, 0.14, -0.42, -0.52, r=0.04), G.rect(0.16, 0.14, 0.42, -0.52, r=0.04))
    return G.union(body - screen - lamps.buffer(0.03) - grin, lamps, wheels)


def _crescent():
    return G.circle(0.62) - G.circle(0.54, 0.26, 0.1)


def _sun_sea():
    sun = G.circle(0.3, 0, 0.2) & G.rect(2, 1, 0, 0.6)
    rays = G.union([G.rotate(G.rect(0.04, 0.2, 0, 0.5), a, origin=(0, 0.1)) for a in range(-75, 90, 25)]) - G.circle(0.4, 0, 0.1)
    sea = G.union([G.line(G.path(*[G.bezier((x, y), (x + 0.12, y + 0.08), (x + 0.24, y)) for x in (-0.6, -0.36, -0.12, 0.12, 0.36)]), 0.05)
                   for y in (-0.06, -0.24, -0.42)])
    return G.union(sun, rays, sea)


def _lighthouse():
    body = G.poly([(-0.2, -0.6), (0.2, -0.6), (0.12, 0.3), (-0.12, 0.3)]) - G.union(G.rect(0.6, 0.1, 0, -0.2), G.rect(0.6, 0.1, 0, 0.1))
    lamp = G.union(G.rect(0.3, 0.16, 0, 0.42), G.poly([(-0.18, 0.5), (0.18, 0.5), (0, 0.66)]))
    beams = G.union(G.poly([(0.16, 0.42), (0.8, 0.56), (0.8, 0.3)]), G.poly([(-0.16, 0.42), (-0.8, 0.56), (-0.8, 0.3)]))
    return G.union(body, lamp, beams, G.rect(1.4, 0.06, 0, -0.66))


def _heron():
    # A heron standing on one leg among reeds.
    body = G.poly(G.path(G.bezier((-0.3, 0.0), (-0.1, 0.24), (0.2, 0.2)), G.bezier((0.2, 0.2), (0.3, 0.1), (0.16, -0.06)),
                         G.bezier((0.16, -0.06), (-0.1, -0.16), (-0.44, -0.18))))
    neck = G.line(G.bezier((0.14, 0.14), (0.34, 0.3), (0.18, 0.46), (0.3, 0.62)), 0.07)
    head = G.union(G.circle(0.07, 0.3, 0.62), G.poly([(0.34, 0.66), (0.66, 0.58), (0.34, 0.58)]))
    leg = G.line([(0.02, -0.08), (0.04, -0.66)], 0.035)
    reeds = G.union([G.line(G.bezier((x, -0.7), (x + 0.02, -0.2), (x + d, h)), 0.04) for x, d, h in
                     ((-0.5, -0.08, 0.1), (-0.4, 0.06, -0.1), (0.42, 0.08, 0.0), (0.52, -0.04, -0.2))])
    water = G.rect(1.4, 0.05, 0, -0.6)
    return G.union(body, neck, head, leg, reeds, water) - G.circle(0.02, 0.31, 0.64)


def _nautilus():
    pts = [(0.06 * math.exp(0.32 * t) * math.cos(t), 0.06 * math.exp(0.32 * t) * math.sin(t)) for t in [i * 0.1 for i in range(0, 95)]]
    return G.union(G.line(pts, 0.07), *[G.line([(0, 0), pts[i]], 0.03) for i in range(30, 95, 12)])


def _petrel():
    return G.poly(G.path(G.bezier((-0.9, 0.2), (-0.4, 0.3), (-0.1, 0.06)), [(0.0, 0.1), (0.1, 0.06)], G.bezier((0.1, 0.06), (0.4, 0.3), (0.9, 0.2)),
                         G.bezier((0.9, 0.2), (0.4, 0.06), (0.12, -0.12)), [(0.06, -0.4), (0.0, -0.3), (-0.06, -0.4)],
                         G.bezier((-0.12, -0.12), (-0.4, 0.06), (-0.9, 0.2))))


def _delta():
    return G.union(G.poly([(0, 0.7), (0.6, -0.4), (0.0, -0.22), (-0.6, -0.4)]) - G.poly([(0, 0.3), (0.2, -0.16), (0, -0.08), (-0.2, -0.16)]),
                   G.rect(0.04, 0.6, -0.46, -0.66), G.rect(0.04, 0.6, 0.46, -0.66))


def _rotor():
    blades = G.union([G.rotate(G.rect(0.12, 0.84, 0, 0.42, r=0.05), a) for a in (45, 135, 225, 315)])
    return G.union(blades, G.circle(0.18)) - G.circle(0.07)


_work('corvane', 'Corvane Defense', 'USA', 1941, 'Armour, tanks and military boats', '#3c4430', 'BlackOpsOne', _f_tab, _crow_vane, group='other')
_work('meridian', 'Meridian Locomotive', 'USA', 1898, 'Steam, diesel, bullet trains, trams', '#7a1c1c', 'Cinzel', _f_winged_circle, _globe_rail, group='other')
_work('grizzard', 'Grizzard', 'USA', 1925, 'Construction machines', '#f2b705', 'BlackOpsOne', _whex, _claws, field='#1a1a1a', group='other')
_work('hartland', 'Hartland', 'USA', 1921, 'Tractors and combines', '#2e7d32', 'AlfaSlabOne', _f_barn, _heart_furrows, group='other')
_work('watchfire', 'Watchfire', 'USA', 1910, 'Fire engines, crash tenders, ambulances', '#c62828', 'Oswald', _f_drop, _watch_flame, group='other')
_work('alder_road', 'Alder Road', 'England', 1924, 'Buses', '#215732', 'Marcellus', _f_envelope, _alder, group='other')
_work('grassland_coach', 'Grassland Coach', 'USA', 1937, 'School buses and coaches', '#d99a00', 'Oswald', _f_pill, _grass, field='#1d1d1d', group='other')
_work('boreas', 'Boreas', 'Canada', 1946, 'Snow groomers, snowmobiles, snow coaches', '#1565c0', 'Oswald', _woct, _snow_wind, group='other')
_work('volante_corse', 'Volante Corse', 'Italy', 1948, 'Grand prix cars', '#b71c1c', 'RacingSansOne', _f_diamondsq, _wheel_flag, group='other')
_work('pip', 'Pip', 'Germany', 1955, 'The Pip microcar', '#ef6c00', 'Bungee', _wcircle, _pip, group='other')
_work('selene', 'Selene', 'USA', 1969, 'Moon rovers', '#263238', 'Orbitron', _f_cloud, _crescent, group='other')
_work('marisol', 'Cantiere Marisol', 'Italy', 1950, 'Runabouts and yachts', '#0277bd', 'Cinzel', _f_wideoval, _sun_sea, metal='gold', group='other')
_work('skagen', 'Skagen Works', 'Denmark', 1919, 'Tugs, RIBs, hovercraft', '#00695c', 'Oswald', _f_tall, _lighthouse, group='other')
_work('bayou', 'Bayou Craft', 'USA', 1961, 'Airboats', '#556b2f', 'AlfaSlabOne', _f_rtri, _heron, group='other')
_work('abyssal', 'Abyssal', 'USA', 1984, 'Submarines', '#0d1b2a', 'Michroma', _wcircle, _nautilus, group='other')
_work('vvslov_aircraft', 'Vvslov Aircraft', 'USA', 1928, 'Propeller and naval aircraft', '#1a3a6b', 'Oswald', _wcircle, _petrel, group='other')
_work('kestren', 'Kestren Aerospace', 'USA', 1947, 'Jets and large aircraft', '#37474f', 'Michroma', _whex, _delta, group='other')
_work('orlo', 'Orlo Rotorcraft', 'USA', 1952, 'Helicopters', '#e65100', 'RussoOne', _f_notched, _rotor, group='other')


# Today's look per make: which keep their colour, which went black, which became a bare chrome
# line. A mix on purpose, as on a real street.
for _slug, _style in dict(
        valdoro='black', serafino='outline', montresca='colour', sovrano='black', falke='colour', hartwin='outline',
        lindau='outline', nordlund='colour', ashcombe='outline', regent='black', lancet='colour', halcyon='outline',
        pembrey='colour', kazehara='colour', minato='outline', redfield='colour', harlan='black', corliss='outline',
        ironwake='black', stelvar='colour', tarrock='black', hoshida='outline', sorano='colour', halden='black',
        garland='colour', albrecht='outline', rhenwald='colour', voltaic='glow', varenna='colour', aeon='glow',
        calloway='black', kessick='colour', holloway='outline', packwood='black', lincolnshire='outline',
        checkered='colour', pullmine='black', pemberton='black', ardent='black', bastion='black', corvane='black').items():
    MAKES[_slug].modern = _style
