"""Printed artwork for the Fathom Club kit: felt layouts, dials, labels, reel
symbols. Drawn here from outlines and letters, then rendered flat to a picture.

Letters come from openly licensed typefaces (see fonts/, licence beside each).
"""
import math
import os

import bpy
import numpy as np
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

from fk_geo import PI, TAU, arc, rad, rrect

FONTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts")
FILES = {"deco": "Limelight-Regular.ttf", "script": "Yellowtail-Regular.ttf", "sans": "BebasNeue-Regular.ttf", "fat": "AbrilFatface-Regular.ttf",
         "jp": "ZenKakuGothicNew-Bold-fathom-subset.ttf", "jpfat": "DelaGothicOne-Regular-subset.ttf", "brush": "YujiBoku-Regular-subset.ttf"}  # the Japanese ones hold only the characters the kits use: subset_fonts.py
ART = {}  # name -> (picture, foil picture or None, (x0, y0, x1, y1))
_fonts, _glyphs = {}, {}


def lin(c):
    """sRGB 0..1 (or '#rrggbb') to linear."""
    if isinstance(c, str):
        c = tuple(int(c[i:i + 2], 16) / 255.0 for i in (1, 3, 5))
    return tuple(((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92 for v in c[:3])


def setup_cycles(sc, samples):
    sc.render.engine = "CYCLES"
    sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = False
    pr = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA", "HIP", "METAL", "ONEAPI"):
        try:
            pr.compute_device_type = kind
            pr.get_devices()
            if any(d.type == kind for d in pr.devices):
                for d in pr.devices:
                    d.use = d.type == kind
                sc.cycles.device = "GPU"
                return
        except Exception:
            continue
    sc.cycles.device = "CPU"


def _raw(s, fname, spacing):
    if fname not in _fonts:
        _fonts[fname] = bpy.data.fonts.load(os.path.join(FONTS, FILES[fname]))
    cu = bpy.data.curves.new("t", "FONT")
    cu.body = s
    cu.font = _fonts[fname]
    cu.resolution_u = 8
    cu.space_character = spacing
    o = bpy.data.objects.new("t", cu)
    bpy.context.scene.collection.objects.link(o)
    dg = bpy.context.evaluated_depsgraph_get()
    ev = o.evaluated_get(dg)
    me = ev.to_mesh()
    me.calc_loop_triangles()
    v = np.array([p.co[:2] for p in me.vertices], float).reshape(-1, 2)
    t = np.array([l.vertices[:] for l in me.loop_triangles], int).reshape(-1, 3)
    ev.to_mesh_clear()
    bpy.data.objects.remove(o)
    bpy.data.curves.remove(cu)
    return v, t


def text_mesh(s, fname, spacing=1.0):
    """Filled letters as 2D triangles, capital height 1, starting at x = 0."""
    key = (s, fname, spacing)
    if key not in _glyphs:
        if ("H", fname) not in _glyphs:
            cap, _ = _raw("H", fname, 1.0)
            _glyphs[("H", fname)] = cap[:, 1].max() - cap[:, 1].min()
        v, t = _raw(s, fname, spacing)
        v = v / _glyphs[("H", fname)]
        if len(v):
            v[:, 0] -= v[:, 0].min()
        _glyphs[key] = (v, t)
    return _glyphs[key]


class Art:
    """A sheet drawn in metres (y up, origin where you like). Later shapes print over
    earlier ones. `foil` 0..1 marks metallic ink."""

    def __init__(self, name, x0, y0, x1, y1, px=2048):
        self.name, self.box, self.px = name, (x0, y0, x1, y1), px
        self.v, self.t, self.c, self.m = [], [], [], []
        self.n = self.z = 0

    def tris(self, v, t, color, foil=0.0):
        if len(v) == 0:
            return
        self.z += 1
        v = np.asarray(v, float)
        self.v.append(np.column_stack([v, np.full(len(v), self.z * 2e-5)]))
        self.t.append(np.asarray(t, int) + self.n)
        self.c.append(np.tile(lin(color), (len(v), 1)))
        self.m.append(np.full(len(v), foil))
        self.n += len(v)

    def poly(self, pts, color, holes=(), foil=0.0):
        ls = [[tuple(p) for p in q] for q in [pts, *holes]]
        t = tessellate_polygon([[Vector((p[0], p[1], 0)) for p in q] for q in ls])
        self.tris(np.array([p for q in ls for p in q]), t, color, foil)

    def rect(self, x0, y0, x1, y1, color, r=0.0, foil=0.0):
        self.poly(rrect(x1 - x0, y1 - y0, r, 6, (x0 + x1) / 2, (y0 + y1) / 2) if r else [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], color, foil=foil)

    def frame(self, x0, y0, x1, y1, lw, color, r=0.0, foil=0.0):
        q = lw / 2
        if r:
            c = ((x0 + x1) / 2, (y0 + y1) / 2)
            a, b = rrect(x1 - x0 + lw, y1 - y0 + lw, r + q, 6, *c), rrect(x1 - x0 - lw, y1 - y0 - lw, max(r - q, 1e-4), 6, *c)
        else:
            a = [(x0 - q, y0 - q), (x1 + q, y0 - q), (x1 + q, y1 + q), (x0 - q, y1 + q)]
            b = [(x0 + q, y0 + q), (x1 - q, y0 + q), (x1 - q, y1 - q), (x0 + q, y1 - q)]
        self.band(a, b, color, foil)

    def band(self, a, b, color, foil=0.0, closed=True):
        n = len(a)
        t = []
        for i in range(n if closed else n - 1):
            j = (i + 1) % n
            t += [(i, j, n + j), (i, n + j, n + i)]
        self.tris(np.array([tuple(p) for p in a] + [tuple(p) for p in b]), t, color, foil)

    def line(self, pts, w, color, closed=False, foil=0.0, taper=None):
        p = np.array(pts, float)
        n = len(p)
        a, b = [], []
        for i in range(n):
            d0 = p[i] - p[i - 1] if (i > 0 or closed) else p[1] - p[0]
            d1 = p[(i + 1) % n] - p[i] if (i < n - 1 or closed) else p[-1] - p[-2]
            d0, d1 = d0 / max(np.linalg.norm(d0), 1e-9), d1 / max(np.linalg.norm(d1), 1e-9)
            t = d0 + d1
            t /= max(np.linalg.norm(t), 1e-9)
            k = 1 / max(0.4, math.sqrt(max(0.0, (1 + float(d0 @ d1)) / 2)))
            nn = np.array([-t[1], t[0]]) * w * (taper(i / max(1, n - 1)) if taper else 1.0) / 2 * k
            a.append(p[i] + nn)
            b.append(p[i] - nn)
        self.band(a, b, color, foil, closed)

    def disc(self, x, y, r, color, foil=0.0, ry=None, n=64, rot=0.0):
        ry = r if ry is None else ry
        c, s = math.cos(rad(rot)), math.sin(rad(rot))
        q = [(r * math.cos(TAU * i / n), ry * math.sin(TAU * i / n)) for i in range(n)]
        self.poly([(x + a * c - b * s, y + a * s + b * c) for a, b in q], color, foil=foil)

    def ring(self, x, y, r, w, color, a0=0, a1=360, foil=0.0, n=None):
        n = n or max(12, int(abs(a1 - a0) / 2.5))
        full = abs(a1 - a0) >= 359.9
        A, B = arc(x, y, r + w / 2, a0, a1, n), arc(x, y, r - w / 2, a0, a1, n)
        self.band(A[:-1] if full else A, B[:-1] if full else B, color, foil, full)

    def star(self, x, y, r, color, points=5, inner=0.42, rot=90.0, foil=0.0):
        self.poly([(x + (r if i % 2 == 0 else r * inner) * math.cos(rad(rot + 180 * i / points)),
                    y + (r if i % 2 == 0 else r * inner) * math.sin(rad(rot + 180 * i / points))) for i in range(points * 2)], color, foil=foil)

    def diamond(self, x, y, w, h, color, foil=0.0):
        self.poly([(x + w / 2, y), (x, y + h / 2), (x - w / 2, y), (x, y - h / 2)], color, foil=foil)

    def wave(self, x0, x1, y, amp, length, w, color, phase=0.0, foil=0.0):
        n = max(8, int((x1 - x0) / length * 20))
        self.line([(x0 + (x1 - x0) * i / n, y + amp * math.sin(TAU * ((x1 - x0) * i / n / length + phase))) for i in range(n + 1)], w, color, foil=foil)

    def rays(self, x, y, r0, r1, n, color, a0=0, a1=360, fill=0.5, foil=0.0):
        for i in range(n):
            a = a0 + (a1 - a0) * (i + 0.5) / n
            h = (a1 - a0) / n * fill / 2
            self.poly([(x + q * math.cos(rad(b)), y + q * math.sin(rad(b))) for q, b in ((r0, a - h), (r1, a - h), (r1, a + h), (r0, a + h))], color, foil=foil)

    def text(self, s, x, y, h, color, f="deco", align="c", valign="m", rot=0.0, sx=1.0, bend=None, spacing=1.0, foil=0.0, fit=None):
        """Letters of capital height h. bend=R curves the line round a circle of radius R
        whose centre lies R below the text (negative: above it). fit: greatest width."""
        v, t = text_mesh(s, f, spacing)
        if len(v) == 0:
            return 0.0
        v = v * [h * sx, h]
        w = v[:, 0].max()
        if fit and w > fit:
            v[:, 0] *= fit / w
            w = fit
        v[:, 0] -= {"l": 0, "c": w / 2, "r": w}[align]
        v[:, 1] -= {"b": 0, "m": h / 2, "t": h}[valign]
        if bend:
            a = v[:, 0] / bend
            v = np.column_stack([(bend + v[:, 1]) * np.sin(a), (bend + v[:, 1]) * np.cos(a) - bend])
        c, k = math.cos(rad(rot)), math.sin(rad(rot))
        self.tris(v @ np.array([[c, k], [-k, c]]) + [x, y], t, color, foil)
        return w

    def render(self, folder):
        x0, y0, x1, y1 = self.box
        W, H = x1 - x0, y1 - y0
        path = os.path.join(folder, self.name + ".png")
        sc = bpy.data.scenes.new("art")
        me = bpy.data.meshes.new("art")
        k = 1.0 / max(W, H)  # draw it one unit wide, whatever its size
        v = (np.vstack(self.v) - [(x0 + x1) / 2, (y0 + y1) / 2, 0]) * [k, k, 1.0]
        me.from_pydata(v.tolist(), [], np.vstack(self.t).tolist())
        m = np.concatenate(self.m)
        one = np.ones(len(v))
        for nm, col in (("ink", np.vstack(self.c)), ("foil", np.column_stack([m, m, m]))):
            at = me.attributes.new(nm, "FLOAT_COLOR", "POINT")
            at.data.foreach_set("color", np.column_stack([col, one]).ravel().astype(np.float32))
        mat = bpy.data.materials.new("art")
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()
        at = nt.nodes.new("ShaderNodeAttribute")
        em = nt.nodes.new("ShaderNodeEmission")
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(at.outputs["Color"], em.inputs["Color"])
        nt.links.new(em.outputs[0], out.inputs[0])
        me.materials.append(mat)
        sc.collection.objects.link(bpy.data.objects.new("art", me))
        cam = bpy.data.cameras.new("art")
        cam.type = "ORTHO"
        cam.ortho_scale = 1.0
        cam.clip_end = 20
        co = bpy.data.objects.new("art_cam", cam)
        co.location = (0, 0, 5)
        sc.collection.objects.link(co)
        sc.camera = co
        setup_cycles(sc, 32)
        sc.cycles.use_denoising = False
        sc.cycles.max_bounces = 0
        sc.cycles.filter_width = 1.0
        sc.render.film_transparent = True
        sc.view_settings.look = "None"
        sc.render.resolution_percentage = 100
        sc.render.resolution_x, sc.render.resolution_y = max(4, round(W * k * self.px)), max(4, round(H * k * self.px))
        sc.render.image_settings.file_format = "PNG"
        sc.render.image_settings.color_mode = "RGBA"
        has_foil = m.max() > 0
        for attr, p in (("ink", path), ("foil", path[:-4] + "_foil.png")):
            if attr == "foil" and not has_foil:
                break
            at.attribute_name = attr
            sc.view_settings.view_transform = "Standard" if attr == "ink" else "Raw"
            sc.render.filepath = p
            bpy.ops.render.render(write_still=True, scene=sc.name)
        bpy.data.scenes.remove(sc)
        ART[self.name] = (path, path[:-4] + "_foil.png" if has_foil else None, self.box)
        return path
