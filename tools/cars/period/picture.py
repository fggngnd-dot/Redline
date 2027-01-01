"""A studio picture of a period car, to check it by eye before it goes in the game."""

import math
import os
import sys

import numpy as np

import bpy
from shapes import Mesh, turned, look, CHROME, METAL, PLAIN, BODY

VIEWS = {  # eye, target, lens
    "front": ((3.5, 1.45, 5.2), (0.05, 0.62, 0.25), 50),
    "rear": ((3.6, 1.5, -5.2), (0.0, 0.62, -0.25), 50),
    "side": ((8.6, 1.05, 0.0), (0, 0.70, 0.0), 58),
    "nose": ((1.1, 0.95, 4.3), (0.15, 0.62, 2.2), 45),
    "tail": ((1.5, 1.0, -4.3), (0.15, 0.62, -2.1), 45),
    "top": ((2.2, 5.6, 3.2), (0, 0.5, 0.0), 45),
    "cabin": ((0.42, 1.22, -0.75), (0.12, 0.86, 1.0), 19),
}


def wheels(car, mesh):
    """Stand-in wheels (the game draws its own): tyre, whitewall, painted rim, hubcap."""
    sp = car.spec
    R, w, rr = sp["wheel_radius"], sp.get("tyre_width", 0.17), sp.get("rim_radius", 0.195)
    for z, tr in ((float(car.z(car.front_axle)), sp["track_front"]), (float(car.z(car.rear_axle)), sp["track_rear"])):
        for sx in (1, -1):
            c, ax = np.array([sx * tr / 2, R, z]), (sx, 0, 0)
            rub, white = look(PLAIN, (0.03, 0.03, 0.03)), look(PLAIN, (0.8, 0.8, 0.76))
            turned(mesh, c, ax, [(rr, -w / 2), (R - 0.03, -w / 2 - 0.01), (R, -w / 2 + 0.03), (R, w / 2 - 0.03), (R - 0.03, w / 2 - 0.002), (rr + 0.085, w / 2 + 0.008)], rub, 48)
            turned(mesh, c, ax, [(rr + 0.085, w / 2 + 0.008), (rr + 0.04, w / 2 + 0.008), (rr + 0.012, w / 2)], white if sp.get("whitewalls", True) else rub, 48)
            turned(mesh, c, ax, [(rr + 0.012, w / 2), (rr, w / 2 - 0.01), (rr - 0.03, w / 2 - 0.02), (0.13, w / 2 - 0.03)], BODY, 48)
            turned(mesh, c, ax, [(0.135, w / 2 - 0.03), (0.132, w / 2 - 0.012), (0.11, w / 2 + 0.004), (0.06, w / 2 + 0.016), (0, w / 2 + 0.02)], CHROME, 40)


def take(spec, built, path, view, paint):
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "aeon"))
    import render as R
    car, body, glass = built
    R.PAINT_COL = paint
    views = view.split(",")
    R.fresh()
    R.studio()
    whole = Mesh()
    whole.extend(body)
    wheels(car, whole)

    class Shim:
        def __init__(self, m, name):
            self.m, self.name = m, name

        def arrays(self):
            P, N, C, M, U, T = self.m.arrays()
            return P, N, C, M, U, T

    # The second paint colour is its own; the renderer's paint multiplies by the car's.
    P, N, C, M, U, T = whole.arrays()
    own = (M == 11) & (U[:, 0] > 1.5)
    C = C.copy()
    C[own] = np.clip(C[own] / np.maximum(np.array(paint), 0.02), 0, 8)
    whole.chunks = [(P, N, C, M, U, T)]
    R.srgb_lin = lambda c: np.where(np.asarray(c) <= .04045, np.asarray(c) / 12.92, ((np.maximum(c, 0) + .055) / 1.055) ** 2.4)
    R.to_object(Shim(whole, "body"))
    if glass.chunks:
        R.to_object(Shim(glass, "glass"))
    if "cabin" in views:
        l = bpy.data.lights.new("in", "POINT")
        l.energy = 12
        o = bpy.data.objects.new("in", l)
        o.location = (0, 0.0, 1.3)
        bpy.context.scene.collection.objects.link(o)
    for v in views:
        eye, tgt, lens = VIEWS[v]
        R.shot(path if len(views) == 1 else path.replace(".jpg", "-%s.jpg" % v), eye, tgt, lens, (1100, 620), 16)
