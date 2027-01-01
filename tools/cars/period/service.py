"""What turns a period car into a police car or an ambulance: beacon, siren, spotlight, whip aerial and painted lettering.

A rotating red beacon on the roof and a chrome siren on the front fender were the usual fit of the
late 1940s and 50s. The game draws the beacon's flash over the red dome (services/ServiceView.cpp);
its place is `roof` in models.py and `beacon` in game/src/CarModels.cpp.
"""

import glob
import os

import numpy as np

import details as D
from shapes import CHROME, METAL, PLAIN, look, lamp, tone, tube, turned, unit

WHITE = tone((0.86, 0.86, 0.83))
DOME = tone((0.36, 0.012, 0.010))  # unlit red glass; the game draws the light in it
SIGN_BLACK = look(PLAIN, (0.02, 0.02, 0.022))
REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))


def font_file(font):
    """The game's own typefaces (OFL): the build fetches them, so they are beside the built game."""
    found = sorted(glob.glob(os.path.join(REPO, "out", "build", "*", "bin", font)) + glob.glob(os.path.join(REPO, "out", "build", "*", "bin", "*", font)))
    if not found:
        raise SystemExit("Build the game once first: the lettering uses its " + font)
    return found[0]


def glyphs(text, font, height):
    """The words as flat triangles, middle at (0, 0), capitals `height` tall: (points, triangles)."""
    import bpy
    c = bpy.data.curves.new("words", "FONT")
    c.body = text
    c.font = bpy.data.fonts.load(font_file(font), check_existing=True)
    c.fill_mode = "FRONT"
    c.resolution_u = 4
    o = bpy.data.objects.new("words", c)
    bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.update()
    m = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    m.calc_loop_triangles()
    P = np.array([v.co[:2] for v in m.vertices], float)
    T = np.array([t.vertices[:] for t in m.loop_triangles], int)
    bpy.data.objects.remove(o)
    P -= 0.5 * (P.min(0) + P.max(0))
    return P * (height / np.ptp(P[:, 1])), T


def on_the_side(mesh, skin, car, text, font, s, y, height, lk=SIGN_BLACK):
    """Painted words on both sides, each reading left to right from the pavement."""
    P, T = glyphs(text, font, height)
    for side in (1, -1):
        # Looking at the car's left (+X) its nose is to your left; on the other side it is to your right.
        z = float(car.z(s)) - side * P[:, 0]
        Q, N = [], []
        for zz, yy in zip(z, y + P[:, 1]):
            p, n = skin.hit((side * 3.0, yy, zz), (-side, 0, 0))
            if p is None:
                p, n = np.array([side * 0.9, yy, zz]), np.array([side, 0.0, 0.0])
            Q.append(p + np.array([side * 0.0022, 0, 0]))
            N.append(n)
        mesh.add(np.array(Q), np.array(N), T, lk)


def beacon(mesh, s_z, y, level):
    """A chrome pan with a red glass dome, on the middle of the roof."""
    n = (40, 20, 10)[level]
    at = (0.0, y, s_z)
    up = (0, 1, 0)
    turned(mesh, at, up, [(0.104, -0.03), (0.104, 0.0), (0.108, 0.006), (0.108, 0.034), (0.100, 0.042), (0.088, 0.044)], CHROME, n)
    dome = [(0.086, 0.040), (0.088, 0.060), (0.087, 0.105), (0.080, 0.140), (0.062, 0.166), (0.034, 0.180), (0.0, 0.184)]
    turned(mesh, at, up, dome, DOME, n)
    if level == 0:
        for h in (0.062, 0.074, 0.086):  # the band that holds the dome, and its moulded rings
            turned(mesh, at, up, [(0.0885, h - 0.002), (0.0905, h), (0.0885, h + 0.002)], DOME, n)


def siren(mesh, skin, car, s, x, level):
    """A chrome bullet siren on its foot, on the left front fender."""
    p, _ = skin.hit((x, 3.0, float(car.z(s))), (0, -1, 0))
    if p is None:
        return
    n = (32, 16, 8)[level]
    turned(mesh, p, (0, 1, 0), [(0.052, -0.02), (0.050, 0.006), (0.024, 0.018), (0.020, 0.050)], CHROME, n)
    c = p + np.array([0.0, 0.112, 0.0])
    fwd = (0, 0, 1)
    turned(mesh, c, fwd, [(0.0, -0.175), (0.026, -0.168), (0.052, -0.135), (0.068, -0.075), (0.074, 0.0), (0.076, 0.050), (0.080, 0.058), (0.080, 0.072), (0.070, 0.074), (0.064, 0.060)],
           CHROME, n, closed_back=True)
    turned(mesh, c, fwd, [(0.066, 0.056), (0.0, 0.058)], look(PLAIN, (0.02, 0.02, 0.02)), n)
    if level < 2:  # the rotor's slots behind the bars, and the bell in the middle
        for a in np.linspace(0, 2 * np.pi, 13)[:-1]:
            d = np.array([np.cos(a), np.sin(a), 0.0])
            tube(mesh, [c + d * 0.020 + [0, 0, 0.064], c + d * 0.069 + [0, 0, 0.066]], 0.0032, CHROME, 6)
        turned(mesh, c, fwd, [(0.024, 0.055), (0.023, 0.070), (0.012, 0.079), (0.0, 0.081)], CHROME, n // 2)


def spotlight(mesh, at, level):
    """The driver's spotlight on its arm through the windscreen pillar."""
    n = (28, 14, 8)[level]
    at = np.asarray(at, float)
    aim = unit([0.10, -0.03, 1.0])
    tube(mesh, [at + [-0.075, -0.055, -0.10], at + [-0.02, -0.03, -0.05], at], 0.009, CHROME, 8)
    turned(mesh, at, aim, [(0.0, -0.095), (0.030, -0.088), (0.056, -0.055), (0.066, -0.010), (0.068, 0.012), (0.062, 0.016)], CHROME, n, closed_back=True)
    turned(mesh, at, aim, [(0.062, 0.012), (0.035, 0.020), (0.0, 0.023)], lamp(2), n)


def fitted(parts=(), roof=None, siren_at=None, spot=None, whip=None, words=()):
    """An `extras` for a model: roof=(s, y) beacon, siren_at=(s, x), spot=(s, x, y), whip=(s, x), words=[(text, font, s, y, height)]."""
    def add(mesh, car, skin, level):
        for p in parts:
            p(mesh, car, skin, level)
        if roof:
            beacon(mesh, float(car.z(roof[0])), roof[1], level)
        if siren_at:
            siren(mesh, skin, car, *siren_at, level)
        if spot and level < 2:
            spotlight(mesh, (spot[1], spot[2], float(car.z(spot[0]))), level)
        if whip and level < 2:
            D.aerial(mesh, skin, car, *whip, height=1.55)
        if level < 2:
            for w in words:
                on_the_side(mesh, skin, car, w[0], w[1], *w[2:])
    return add
