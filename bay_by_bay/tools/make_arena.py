"""The testing arena of Bay by Bay, modelled in Blender.

    python make_arena.py <game assets folder> <out folder> [--blend]

Everything on the arena map is made here, in Blender (bpy), with the CC0 Poly Haven textures the game already
carries; the game itself builds nothing. Writes <out>/arena.pack (meshes), <out>/arena.txt (what stands where, what
moves, what it weighs) and, with --blend, <out>/arena.blend to open and look at.

Everything below is written in the game's own frame: +x and +z along the ground, +y up, metres.
"""
import math
import os
import random
import struct
import sys

import bpy
import bmesh  # noqa: E402 (bpy brings it)
import numpy as np
from mathutils import Matrix, Vector, noise

ASSETS, OUT = map(os.path.abspath, sys.argv[1:3])
random.seed(4)
R = random.uniform
PI = math.pi

# name: (texture, metres a repeat, the engine's material number, colour, how the ground grips)
PLAIN, ASPHALT, CONCRETE, FOLIAGE, EMISSIVE, PAINT, METAL, GLASS, LAMP = 0, 2, 3, 4, 6, 11, 12, 13, 14
MATS = {
    "track": ("asphalt_02", 4, ASPHALT, (.62, .62, .64)), "asphalt": ("asphalt_02", 4, ASPHALT, (.86, .86, .86)),
    "concrete": ("brushed_concrete", 2.5, CONCRETE, (.95, .95, .93)), "slab": ("concrete_pavement", 3, CONCRETE, (.9, .9, .88)),
    "wet": ("brushed_concrete", 6, METAL, (.42, .52, .62)), "grass": ("leafy_grass", 2.5, PLAIN, (.52, .57, .44)),
    "dirt": ("brown_mud_dry", 4, PLAIN, (.95, .88, .80)), "mud": ("brown_mud_03", 3, PLAIN, (.62, .52, .44)),
    "sand": ("coast_sand_01", 3, PLAIN, (1, .96, .86)), "gravel": ("tarred_gravel", 2.5, PLAIN, (1, .97, .92)),
    "rock": ("aerial_rocks_02", 5, PLAIN, (.95, .92, .88)), "planks": ("weathered_planks", 2, PLAIN, (1, 1, 1)),
    "plate": ("weathered_planks", 2, PLAIN, (1, .90, .76)), "ribs": ("painted_metal_shutter", 2, PLAIN, (1, 1, 1)),
    "bark": ("pine_bark", 1.2, PLAIN, (1, .95, .9)), "brick": ("red_brick_03", 2, PLAIN, (1, 1, 1)),
    "white": (None, 1, PLAIN, (.88, .88, .86)), "red": (None, 1, PLAIN, (.78, .07, .06)), "blue": (None, 1, PLAIN, (.07, .22, .62)),
    "yellow": (None, 1, PLAIN, (.95, .68, .05)), "orange": (None, 1, PLAIN, (.95, .34, .04)), "black": (None, 1, PLAIN, (.045, .045, .05)),
    "green": (None, 1, PLAIN, (.10, .42, .18)), "teal": (None, 1, PLAIN, (.05, .45, .46)), "rubber": (None, 1, PLAIN, (.07, .07, .075)),
    "steel": (None, 1, METAL, (.62, .64, .67)), "dark": (None, 1, PLAIN, (.16, .17, .19)), "glass": (None, 1, GLASS, (.1, .12, .14)),
    "needles": (None, 1, FOLIAGE, (.14, .26, .12)), "lamp": (None, 1, EMISSIVE, (1, .95, .82)), "flame": (None, 1, EMISSIVE, (1, .46, .08)),
    "flamecore": (None, 1, EMISSIVE, (.55, .8, 1)), "wood": ("weathered_planks", 1.5, PLAIN, (1, .84, .62)),
}
TEXTURES = sorted({(m[0], m[1]) for m in MATS.values() if m[0]})

scene = bpy.context.scene
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o)
FONT = bpy.data.fonts.load(os.path.join(ASSETS, "fonts", "archivoblack", "ArchivoBlack-Regular.ttf"))
blender_mats = {}


def material(name):
    if name in blender_mats:
        return blender_mats[name]
    tex, tile, kind, col = MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*[c ** 2.2 for c in col], 1)
    b.inputs["Roughness"].default_value = .35 if kind in (METAL, GLASS) else .8
    b.inputs["Metallic"].default_value = 1.0 if kind == METAL else 0.0
    if tex:
        n = m.node_tree.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(ASSETS, "textures", tex, tex + "_diff.jpg"), check_existing=True)
        m.node_tree.links.new(n.outputs["Color"], b.inputs["Base Color"])
    blender_mats[name] = m
    return m


def bl(p):
    return Vector((p[0], -p[2], p[1]))


class Part:
    """One Blender object: made of pieces, every piece with its material."""

    def __init__(self, name):
        self.bm = bmesh.new()
        self.name, self.slots = name, []

    def slot(self, mat):
        if mat not in self.slots:
            self.slots.append(mat)
        return self.slots.index(mat)

    def poly(self, verts, faces, mat):
        s = self.slot(mat)
        v = [self.bm.verts.new(bl(p)) for p in verts]
        for f in faces:
            try:
                self.bm.faces.new([v[i] for i in f]).material_index = s
            except ValueError:
                pass
        return v

    def _from(self, make, mat, m):
        t = bmesh.new()
        make(t)
        t.transform(m)
        s = self.slot(mat)
        t.faces.index_update()
        t.verts.index_update()
        nv = [self.bm.verts.new(v.co) for v in t.verts]
        for f in t.faces:
            self.bm.faces.new([nv[v.index] for v in f.verts]).material_index = s
        t.free()

    @staticmethod
    def at(p, yaw=0., pitch=0., roll=0.):
        """+z ahead, +x left, turned by yaw about up, pitched nose up, rolled."""
        return Matrix.Translation(bl(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(-pitch, 4, "X") @ Matrix.Rotation(roll, 4, "Y")

    def box(self, p, size, mat, yaw=0., pitch=0., roll=0., bevel=.02):
        """p: its middle. size: x, y, z."""
        def make(t):
            bmesh.ops.create_cube(t, size=1)
            bmesh.ops.scale(t, vec=(size[0], size[2], size[1]), verts=t.verts)
            if bevel and min(size) > bevel * 3:
                bmesh.ops.bevel(t, geom=t.edges[:], offset=bevel, segments=2, affect="EDGES", profile=.5)
        self._from(make, mat, self.at(p, yaw, pitch, roll))

    def rod(self, a, b, r, mat, seg=12, r2=None):
        a, b = bl(a), bl(b)
        d = b - a

        def make(t):
            bmesh.ops.create_cone(t, cap_ends=True, segments=seg, radius1=r, radius2=r if r2 is None else r2, depth=d.length)
        q = Vector((0, 0, 1)).rotation_difference(d.normalized())
        self._from(make, mat, Matrix.Translation((a + b) / 2) @ q.to_matrix().to_4x4())

    def lathe(self, p, profile, mat, seg=24):
        """profile: (radius, height) from the bottom up, closed at both ends."""
        V, F = [], []
        for r, y in profile:
            for k in range(seg):
                a = 2 * PI * k / seg
                V.append((p[0] + r * math.cos(a), p[1] + y, p[2] + r * math.sin(a)))
        n = len(profile)
        for i in range(n - 1):
            for k in range(seg):
                j = (k + 1) % seg
                F.append((i * seg + k, (i + 1) * seg + k, (i + 1) * seg + j, i * seg + j))
        F.append(tuple(range(seg)))
        F.append(tuple((n - 1) * seg + k for k in reversed(range(seg))))
        self.poly(V, F, mat)

    def ball(self, p, r, mat, seg=24, squash=(1, 1, 1)):
        def make(t):
            bmesh.ops.create_uvsphere(t, u_segments=seg, v_segments=seg // 2, radius=r)
            bmesh.ops.scale(t, vec=(squash[0], squash[2], squash[1]), verts=t.verts)
        self._from(make, mat, self.at(p))

    def torus(self, p, R0, r, mat, seg=28, ring=12, yaw=0., pitch=0.):
        V, F = [], []
        m = self.at((0, 0, 0), yaw, pitch).to_3x3()
        for i in range(seg):
            a = 2 * PI * i / seg
            for k in range(ring):
                b = 2 * PI * k / ring
                c = bl(((R0 + r * math.cos(b)) * math.cos(a), r * math.sin(b), (R0 + r * math.cos(b)) * math.sin(a)))
                c = m @ c
                V.append((c.x + p[0], c.z + p[1], -c.y + p[2]))
        for i in range(seg):
            for k in range(ring):
                i2, k2 = (i + 1) % seg, (k + 1) % ring
                F.append((i * ring + k, i * ring + k2, i2 * ring + k2, i2 * ring + k))
        self.poly(V, F, mat)

    def words(self, text, p, size, mat, yaw=0., pitch=0., depth=.04):
        """Letters standing up, read from the side the yaw faces."""
        c = bpy.data.curves.new("t", "FONT")
        c.body, c.font, c.size, c.extrude, c.align_x, c.align_y, c.resolution_u = text, FONT, size, depth, "CENTER", "CENTER", 3
        o = bpy.data.objects.new("t", c)
        scene.collection.objects.link(o)
        bpy.context.view_layer.update()
        me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        t = bmesh.new()
        t.from_mesh(me)
        # Text lies in Blender's xy, read from +z. Stand it up, read from game +z (Blender -y), then turn.
        m = self.at(p, yaw, pitch) @ Matrix.Rotation(PI / 2, 4, "X")
        self._from(lambda b: b.from_mesh(me), mat, m)
        t.free()
        bpy.data.objects.remove(o)

    @staticmethod
    def rise(rows):
        """How much a sheet's own winding faces up, -1 .. 1."""
        up = area = 0.
        for a, b in zip(rows, rows[1:]):
            for k in range(len(a) - 1):
                u, v = Vector(a[k + 1]) - Vector(a[k]), Vector(b[k]) - Vector(a[k])
                c = u.cross(v)
                up += c.y
                area += c.length
        return up / max(area, 1e-9)

    def sheet(self, rows, mat, flip=False):
        """A grid surface through rows of points."""
        n = len(rows[0])
        V = [p for r in rows for p in r]
        F = []
        if abs(self.rise(rows)) > .1:  # (anything that lies, faces up, whichever way it was written)
            flip = self.rise(rows) < 0
        for i in range(len(rows) - 1):
            for k in range(n - 1):
                f = (i * n + k, i * n + k + 1, (i + 1) * n + k + 1, (i + 1) * n + k)
                F.append(f[::-1] if flip else f)
        self.poly(V, F, mat)

    def solid_sheet(self, rows, mat, side="concrete", down=0.):
        """A driving surface with walls down to y = down all round it (a ramp). Rows run ahead, points across to +x."""
        self.sheet(rows, mat)
        rim = list(rows[0]) + [r[-1] for r in rows[1:]] + list(reversed(rows[-1][:-1])) + [r[0] for r in reversed(rows[1:-1])]
        rim.append(rim[0])
        self.sheet([rim, [(p[0], down, p[2]) for p in rim]], side, self.rise(rows) > 0)

    def done(self, smooth=35.):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.dissolve_degenerate(self.bm, dist=1e-5, edges=self.bm.edges[:])
        self.bm.to_mesh(me)
        self.bm.free()
        for s in self.slots:
            me.materials.append(material(s))
        me.shade_smooth()
        me.set_sharp_from_angle(angle=math.radians(smooth))
        o = bpy.data.objects.new(self.name, me)
        scene.collection.objects.link(o)
        return o


def arrays(o):
    """An object as the engine's vertices (52 bytes: position, normal, colour, material, uv, layer) and triangles."""
    me = o.data
    me.calc_loop_triangles()
    n = len(me.loop_triangles)
    lo = np.empty(n * 3, np.int32)
    me.loop_triangles.foreach_get("loops", lo)
    mi = np.empty(n, np.int32)
    me.loop_triangles.foreach_get("material_index", mi)
    vi = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", vi)
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    nr = np.empty(len(me.loops) * 3, np.float32)
    me.corner_normals.foreach_get("vector", nr)
    fn = np.empty(n * 3, np.float32)
    me.loop_triangles.foreach_get("normal", fn)
    turn = lambda a: np.c_[a[:, 0], a[:, 2], -a[:, 1]]
    P, N, Fn = turn(co.reshape(-1, 3))[vi[lo]], turn(nr.reshape(-1, 3))[lo], turn(fn.reshape(-1, 3))
    axis = np.repeat(np.argmax(np.abs(Fn) * [1, 1.15, 1], axis=1), 3)
    uv = np.where((axis == 1)[:, None], P[:, [0, 2]], np.where((axis == 0)[:, None], P[:, [2, 1]], P[:, [0, 1]]))
    names = [s.name for s in me.materials]
    tex = {t: i for i, (t, _) in enumerate(TEXTURES)}
    look = np.array([[*MATS[m][3], MATS[m][2], tex.get(MATS[m][0], -1)] for m in names], np.float32)[mi].repeat(3, axis=0)
    flat = look[:, 4] < 0
    metal = look[:, 3] == METAL
    uv[flat] = 0
    uv[flat & metal, 0] = .35
    V = np.c_[P, N, look[:, :3], look[:, 3], uv, look[:, 4]].astype(np.float32)
    V, idx = np.unique(np.round(V, 4), axis=0, return_inverse=True)
    return V.astype(np.float32), idx.reshape(-1).astype(np.uint32)


pack, lines = [], ["# The testing arena, from bay_by_bay/tools/make_arena.py: textures, ground, things, movers, places."]
for t, m in TEXTURES:
    lines.append("texture %s %g" % (t, m))


def ship(name, o):
    V, I = arrays(o)
    pack.append((name, V, I))
    return V, I


def ground(part, surface, smooth=35.):
    """Stands still and is driven on or into: surface names how tyres grip it."""
    o = part.done(smooth)
    V, I = ship("s:%s:%s" % (surface, part.name), o)
    return o


def deco(part, smooth=35.):
    ship("d:" + part.name, part.done(smooth))


def thing(part, kind, mass=0., smooth=35., friction=.6):
    """A model used many times. kind: prop (moves when hit), fixed (solid), look (no body), mover."""
    V, I = ship("p:" + part.name, part.done(smooth))
    lines.append("thing %s %s %g %g" % (part.name, kind, mass, friction))
    return part.name


def put(name, x, y, z, yaw=0., pitch=0., roll=0., scale=1.):
    lines.append("put %s %.3f %.3f %.3f %.4f %.4f %.4f %.3f" % (name, x, y, z, yaw, pitch, roll, scale))


def smoothstep(a, b, x):
    t = min(1, max(0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


# --- The circuit -------------------------------------------------------------------------------------------------
W = 6.5  # half its width
# x, z, height, bank in degrees (+ leans in toward the middle of the arena)
COURSE = [(-250, -236, 0, 0), (-90, -236, 0, 0), (90, -236, 0, 0), (250, -236, 0, 0), (322, -216, 0, 3), (352, -165, 0, 4), (332, -108, 0, 2), (303, -62, 0, 0),
          (330, -15, 0, 0), (346, 30, 0, 0), (318, 78, 0, 0), (330, 128, 0, 0), (350, 178, 0, 2), (318, 228, 0, 4), (255, 240, 1, 2), (185, 222, 5.5, 0), (115, 236, 7, 0), (45, 240, 2.2, 0),
          (-30, 222, 0, 0), (-110, 236, 0, 0), (-210, 240, 0, 2), (-296, 236, .6, 10), (-350, 190, 1.4, 17), (-364, 120, 1.4, 17), (-340, 55, .5, 9), (-306, 8, 0, 0),
          (-318, -50, 0, 0), (-352, -95, 0, 0), (-352, -155, 0, 2), (-322, -212, 0, 3)]


def course():
    n, out = len(COURSE), []
    P = np.array(COURSE, float)
    for i in range(n):
        p = [P[(i + k - 1) % n] for k in range(4)]
        t = [0.]
        for k in range(3):
            t.append(t[-1] + np.linalg.norm(p[k + 1][:2] - p[k][:2]) ** .5)
        L = np.linalg.norm(p[2][:2] - p[1][:2])
        for s in np.linspace(t[1], t[2], max(2, int(L / 1.0)), endpoint=False):
            a = [(t[k + 1] - s) / (t[k + 1] - t[k]) * p[k] + (s - t[k]) / (t[k + 1] - t[k]) * p[k + 1] for k in range(3)]
            b = [(t[k + 2] - s) / (t[k + 2] - t[k]) * a[k] + (s - t[k]) / (t[k + 2] - t[k]) * a[k + 1] for k in range(2)]
            out.append((t[2] - s) / (t[2] - t[1]) * b[0] + (s - t[1]) / (t[2] - t[1]) * b[1])
    Q = np.array(out)
    d = np.linalg.norm(np.roll(Q, -1, 0)[:, :2] - Q[:, :2], axis=1)  # even steps of 3 m
    s = np.r_[0, np.cumsum(d)]
    m = int(s[-1] / 3)
    return np.array([np.interp(np.linspace(0, s[-1], m, endpoint=False), s, np.r_[Q[:, k], Q[0, k]]) for k in range(4)]).T, s[-1]


C, LENGTH = course()
NC = len(C)
T = np.roll(C, -1, 0)[:, :2] - np.roll(C, 1, 0)[:, :2]
T /= np.linalg.norm(T, axis=1)[:, None]
OUTW = np.c_[T[:, 1], -T[:, 0]]  # to the outside (the course runs round the middle one way)
if (OUTW * C[:, :2]).sum() < 0:
    OUTW = -OUTW
heading = np.unwrap(np.arctan2(T[:, 0], T[:, 1]))
BEND = np.convolve(np.r_[heading[-6:], heading, heading[:6]], [1, 0, 0, 0, -1], "same")[6:-6] / 12
BEND[[0, 1, -1, -2]] = 0
print("course %.0f m, tightest radius %.0f m" % (LENGTH, 1 / np.abs(BEND).max()))


def across(i, off, up=0.):
    """A point beside the course: off metres to the outside, with the bank (held flat past the edges)."""
    i %= NC
    b = math.tan(math.radians(C[i, 3]))
    edge = max(-W - 1.3, min(W + 1.3, off))
    return (C[i, 0] + OUTW[i, 0] * off, C[i, 2] + b * (edge + W) + up + .02, C[i, 1] + OUTW[i, 1] * off)


def track():
    step = 42
    for a in range(0, NC, step):
        idx = list(range(a, min(a + step, NC) + 1))
        p = Part("track%02d" % (a // step))
        p.sheet([[across(i, o) for o in np.linspace(-W, W, 7)] for i in idx], "track")
        for s in (-1, 1):  # painted edge lines
            p.sheet([[across(i, s * (W - .35) + o, .012) for o in (-.09, .09)] for i in idx], "white")
        ground(p, "asphalt", 60)
        k = Part("verge%02d" % (a // step))
        e = Part("kerb%02d" % (a // step))
        kerbs = False
        for s in (-1, 1):
            for i, j in zip(idx, idx[1:]):
                turning = abs(BEND[i % NC]) > 1 / 130
                if turning:
                    kerbs = True
                    m = "red" if (i // 1) % 2 else "white"
                    q = [[across(t, s * o, h) for o, h in ((W, 0), (W + .55, .045), (W + 1.1, .06), (W + 1.3, -.03))] for t in (i, j)]
                    e.sheet(q, m, flip=s < 0)
                # down to the grass
                w0 = W + 1.3 if turning else W
                h = max(across(i, s * w0)[1], across(j, s * w0)[1])
                far = w0 + .5 + h * 2.2
                q = [[across(t, s * w0, -.03 if turning else 0.), (lambda g: (g[0], -.12, g[2]))(across(t, s * far))] for t in (i, j)]
                k.sheet(q, "grass" if h > .3 else "gravel", flip=s < 0)
        if kerbs:
            ground(e, "asphalt", 20)
        else:
            e.bm.free()
        ground(k, "grass", 60)


track()


def near_course(x, z):
    return np.sqrt(((C[:, :2] - [x, z]) ** 2).sum(1)).min()


# Start line, grid boxes, arrows.
p = Part("startline")
i0 = int(np.argmin(np.abs(C[:, 0] - 0) + np.abs(C[:, 1] + 236)))
for r in range(3):
    for c in range(13):
        x0, z0 = C[i0, 0] + r * .8, -236 - 6.5 + c
        p.poly([(x0, .04, z0), (x0, .04, z0 + 1), (x0 + .8, .04, z0 + 1), (x0 + .8, .04, z0)], [(0, 1, 2, 3)], "white" if (r + c) % 2 else "black")
for g in range(10):
    x0, z0 = -9 - g * 8, -236 + (3 if g % 2 else -3)
    for a, b in (((x0, z0 - 1.5), (x0 + .15, z0 + 1.5)), ((x0 - 2, z0 - 1.5), (x0, z0 - 1.35)), ((x0 - 2, z0 + 1.35), (x0, z0 + 1.5))):
        p.poly([(a[0], .04, a[1]), (a[0], .04, b[1]), (b[0], .04, b[1]), (b[0], .04, a[1])], [(0, 1, 2, 3)], "white")
deco(p)
DIR = 1 if T[i0, 0] > 0 else -1

# Steel barrier round the outside, tyre walls where you would meet it.
for a in range(0, NC, 42):
    p = Part("rail%02d" % (a // 42))
    idx = list(range(a, min(a + 42, NC) + 1))
    off = lambda i: 11.5 + (3.5 if abs(BEND[i % NC]) > 1 / 90 else 0)
    prof = [(0, .38), (.05, .44), (.0, .5), (.0, .56), (.05, .62), (0, .68), (-.05, .68), (-.05, .38)]
    sm = lambda i: np.mean([off(i + k) for k in range(-6, 7)])
    base = lambda i: 0.
    p.sheet([[(lambda g: (g[0], y, g[2]))(across(i, sm(i) - d)) for d, y in prof] for i in idx], "steel")
    for i in idx[:-1]:
        g = across(i, sm(i) + .1)
        p.box((g[0], .33, g[2]), (.1, .74, .1), "dark", bevel=0)
    ground(p, "rail", 60)
tyre = Part("tyre")
tyre.torus((0, .13, 0), .25, .125, "rubber", 20, 10)
tyre.lathe((0, .03, 0), [(.2, 0), (.215, .1), (.2, .2)], "black", 20)
TYRE = thing(tyre, "prop", 11, 50, .9)
stack = Part("tyrestack")
for k in range(4):
    stack.torus((R(-.02, .02), .12 + k * .235, R(-.02, .02)), .26, .125, "rubber" if k != 2 else "white", 18, 8)
STACK = thing(stack, "prop", 45, 50, .9)
for i in range(0, NC):
    if abs(BEND[i]) > 1 / 75 and (OUTW[i] @ np.array([math.cos(heading[i]), -math.sin(heading[i])])) * BEND[i] > 0 or (abs(BEND[i]) > 1 / 60 and i % 2 == 0):
        g = across(i, 13.4)
        for k in range(3):
            put(STACK, g[0] + T[i, 0] * k, -.02, g[2] + T[i, 1] * k)

# --- The land ------------------------------------------------------------------------------------------------------
GX, GZ = 400, 290


def land(x, z):
    ox, oz = max(0, abs(x) - GX), max(0, abs(z) - GZ)
    d = math.hypot(ox, oz)
    return -.1 + smoothstep(0, 230, d) * (26 + 22 * noise.noise((x * .006, z * .006, 3))) + smoothstep(0, 60, d) * 2.5 * noise.noise((x * .02, z * .02, 1))


for ix in range(-4, 4):
    for iz in range(-3, 3):
        p = Part("land_%d_%d" % (ix + 4, iz + 3))
        x0, z0 = ix * 200, iz * 200
        n = 20 if abs(x0 + 100) > GX or abs(z0 + 100) > GZ - 90 else 4
        p.sheet([[(x0 + 200 * k / n, land(x0 + 200 * k / n, z0 + 200 * r / n), z0 + 200 * r / n) for k in range(n + 1)] for r in range(n + 1)], "grass", flip=True)
        ground(p, "grass", 80)


def pad(name, x0, z0, x1, z1, mat, surface, y=0., cell=60):
    """Flat ground with a soft edge."""
    k = 0
    for x in np.arange(x0, x1, cell):
        for z in np.arange(z0, z1, cell):
            p = Part("%s%02d" % (name, k))
            k += 1
            a, b = min(x + cell, x1), min(z + cell, z1)
            p.sheet([[(x, y, z), (a, y, z)], [(x, y, b), (a, y, b)]], mat, flip=True)
            for c, d in (((x0, z0), (x1, z0)), ((x1, z0), (x1, z1)), ((x1, z1), (x0, z1)), ((x0, z1), (x0, z0))):
                pass
            ground(p, surface)
    p = Part(name + "_edge")
    e = .8
    p.sheet([[(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), (x0, y, z0)], [(x0 - e, -.13, z0 - e), (x1 + e, -.13, z0 - e), (x1 + e, -.13, z1 + e), (x0 - e, -.13, z1 + e), (x0 - e, -.13, z0 - e)]], mat, flip=True)
    ground(p, surface)


# Roads between everything, and the hub in the middle of them.
pad("hub", -48, -196, 48, -112, "asphalt", "asphalt", .01)
pad("pitroad", -12, -231, 12, -196, "asphalt", "asphalt", .0)
pad("roadw", -58, -196, -48, 196, "asphalt", "asphalt", .0)
pad("roade", 48, -196, 58, 196, "asphalt", "asphalt", .0)
pad("roadm", -276, 8, 284, 20, "asphalt", "asphalt", .005)
pad("roadh", -48, -112, 48, -102, "asphalt", "asphalt", .0)
pad("stunt", 58, -192, 274, 2, "asphalt", "asphalt", .012)
pad("course", 58, 28, 274, 192, "slab", "asphalt", .012)
pad("offroad", -46, 22, 46, 192, "dirt", "dirt", .012)
pad("offroad2", -46, -98, 46, 6, "dirt", "dirt", .012)
pad("works", -276, 28, -60, 192, "gravel", "gravel", .012)
pad("semis", -276, -192, -60, 0, "concrete", "asphalt", .012)

# --- Things that stand about ------------------------------------------------------------------------------------------
cone = Part("cone")
cone.box((0, .02, 0), (.38, .04, .38), "black", bevel=.01)
cone.lathe((0, .04, 0), [(.14, 0), (.11, .18)], "orange", 16)
cone.lathe((0, .22, 0), [(.11, 0), (.08, .16)], "white", 16)
cone.lathe((0, .38, 0), [(.08, 0), (.035, .30), (.02, .31)], "orange", 16)
CONE = thing(cone, "prop", 3.5)
barrel = Part("barrel")
barrel.lathe((0, 0, 0), [(.28, 0), (.29, .02), (.29, .28), (.305, .30), (.29, .32), (.29, .58), (.305, .60), (.29, .62), (.29, .87), (.28, .89)], "blue", 24)
barrel.lathe((.14, .885, .06), [(.03, 0), (.03, .02)], "steel", 10)
BARREL = thing(barrel, "prop", 24)
drum = Part("drum")
for k, m in enumerate(("orange", "white", "orange", "white", "orange")):
    drum.lathe((0, .05 + k * .18, 0), [(.28 - k * .012, 0), (.28 - (k + 1) * .012, .18)], m, 20)
drum.lathe((0, 0, 0), [(.36, 0), (.36, .05), (.3, .06)], "rubber", 20)
DRUM = thing(drum, "prop", 14)
crate = Part("crate")
crate.box((0, .6, 0), (1.1, 1.1, 1.1), "wood", bevel=.01)
for a in (-1, 1):
    for b in (-1, 1):
        crate.box((a * .54, .6, b * .54), (.12, 1.2, .12), "planks", bevel=.01)
        crate.box((0, .6 + a * .54, b * .54), (1.0, .12, .13), "planks", bevel=.01)
        crate.box((a * .54, .6 + b * .54, 0), (.13, .12, 1.0), "planks", bevel=.01)
CRATE = thing(crate, "prop", 40)
pallet = Part("pallet")
for k in range(7):
    pallet.box((0, .135, -.54 + k * .18), (1.2, .022, .12), "wood", bevel=.004)
for a in (-.54, 0, .54):
    pallet.box((a, .075, 0), (.1, .1, 1.18), "wood", bevel=.004)
    pallet.box((a, .012, 0), (.1, .022, 1.18), "wood", bevel=.004)
PALLET = thing(pallet, "prop", 22)
for b in ["0 .135 0 .6 .012 .6", "0 .012 0 .6 .012 .6"] + ["%g .075 0 .05 .05 .59" % a for a in (-.54, 0, .54)]:
    lines.append("shape pallet " + b)  # (its real gaps, for forks)
bale = Part("bale")
bale.box((0, .25, 0), (1.1, .5, .55), "sand", bevel=.05)
for a in (-.28, .28):
    bale.box((a, .25, 0), (.02, .52, .57), "dark", bevel=0)
BALE = thing(bale, "prop", 22, friction=.9)
jersey = Part("jersey")
pr = [(.3, 0), (.3, .08), (.17, .3), (.1, .85), (-.1, .85), (-.17, .3), (-.3, .08), (-.3, 0), (.3, 0)]
jersey.sheet([[(x, y, z) for x, y in pr] for z in (-1.48, 1.48)], "concrete")
for s in (-1, 1):
    v = [(x, y, s * 1.48) for x, y in pr[:-1]]
    jersey.poly(v, [tuple(range(8)) if s > 0 else tuple(reversed(range(8)))], "concrete")
JERSEY = thing(jersey, "prop", 1800, 30)
block = Part("block")
block.box((0, .4, 0), (1.6, .78, .8), "concrete", bevel=.04)
for a in (-.4, .4):
    block.lathe((a, .78, 0), [(.12, 0), (.1, .07)], "concrete", 14)
BLOCK = thing(block, "prop", 900, friction=.8)
pin = Part("pin")
pin.lathe((0, 0, 0), [(.27, 0), (.32, .05), (.45, .5), (.5, .9), (.45, 1.3), (.28, 1.8), (.2, 2.15)], "white", 24)
pin.lathe((0, 2.15, 0), [(.2, 0), (.195, .12)], "red", 24)
pin.lathe((0, 2.27, 0), [(.195, 0), (.2, .08), (.26, .3), (.28, .48), (.22, .66), (.1, .76)], "white", 24)
PIN = thing(pin, "prop", 60, 50)
bowl = Part("bigball")
bowl.ball((0, 0, 0), 1.9, "blue", 40)
for a, b in ((0, 1.15), (.35, .9), (-.35, .9)):
    d = Vector((a, b, 1.2)).normalized() * 1.885
    bowl.rod(d * 1.0, d * 1.012, .2, "black", 20)
BALL = thing(bowl, "prop", 700, 60)
foot = Part("football")
t = bmesh.new()
bmesh.ops.create_icosphere(t, subdivisions=1, radius=1.5)
ico = [v.co.copy() for v in t.verts if len(v.link_edges) == 5]
t.free()
foot.ball((0, 0, 0), 1.5, "white", 40)
for c in ico:  # the twelve black patches
    u = c.orthogonal().normalized()
    w = c.normalized().cross(u)
    ring = [(c.normalized() * 1.5 + (u * math.cos(2 * PI * k / 5) + w * math.sin(2 * PI * k / 5)) * .5).normalized() * 1.508 for k in range(5)]
    mid = c.normalized() * 1.512
    mids = [((ring[k] + ring[(k + 1) % 5]) / 2).normalized() * 1.508 for k in range(5)]
    rim = [q for k in range(5) for q in (ring[k], mids[k])]
    V = [tuple(mid)] + [tuple(q) for q in rim]
    F = [(0, 1 + k, 1 + (k + 1) % 10) for k in range(10)]
    foot.poly(V, F, "black")
FOOT = thing(foot, "prop", 90, 60, .7)
pipe = Part("pipe")
PR = [(.5, 0), (.5, 5), (.42, 5), (.42, 0), (.5, 0)]
V, F = [], []
for r, y in PR[:4]:
    for k in range(24):
        a = 2 * PI * k / 24
        V.append((r * math.cos(a), r * math.sin(a), y - 2.5))
for i in range(4):
    for k in range(24):
        F.append((i * 24 + k, i * 24 + (k + 1) % 24, ((i + 1) % 4) * 24 + (k + 1) % 24, ((i + 1) % 4) * 24 + k))
pipe.poly(V, F, "concrete")
PIPE = thing(pipe, "prop", 1500)
ball = Part("hitchball")  # a ball mount: fitted to whatever is going to pull something on a ball
ball.ball((0, 0, 0), .032, "steel", 20)
ball.rod((0, -.075, 0), (0, -.02, 0), .014, "steel", 12)
ball.lathe((0, -.085, 0), [(.03, 0), (.03, .02)], "steel", 16)
ball.box((0, -.1, .1), (.064, .03, .3), "dark", bevel=.006)
ball.box((0, -.1, .3), (.064, .064, .25), "dark", bevel=.006)
thing(ball, "look")
beam = Part("beam")
beam.box((0, .01, 0), (.3, .02, 7), "red", bevel=0)
beam.box((0, .29, 0), (.3, .02, 7), "red", bevel=0)
beam.box((0, .15, 0), (.014, .27, 7), "red", bevel=0)
BEAM = thing(beam, "prop", 420)
log = Part("log")
log.rod((0, .28, -3.2), (0, .28, 3.2), .28, "bark", 18, .25)
for s, r in ((-1, .28), (1, .25)):
    log.rod((0, .28, s * 3.2), (0, .28, s * 3.215), r * .93, "sand", 18)
LOG = thing(log, "prop", 520, friction=.9)


def rock(name, r, seed, kind, mass, squash=(1, .8, 1), mat="rock"):
    p = Part(name)
    t = bmesh.new()
    bmesh.ops.create_icosphere(t, subdivisions=3 if r < .6 else 4, radius=1)
    for v in t.verts:
        d = v.co.normalized()
        k = 1 + .28 * noise.noise(d * 1.3 + Vector((seed * 7.1, 0, 0))) + .12 * noise.noise(d * 3.1 + Vector((0, seed * 3.3, 0)))
        # flat faces, as broken stone has
        for c in range(9):
            q = Vector((math.sin(c * 2.4 + seed), math.cos(c * 1.7 + seed * 2), math.sin(c * 3.9 + seed * 3))).normalized()
            k = min(k, .86 / max(.2, d.dot(q)))
        v.co = d * k * r
        v.co.x *= squash[0]
        v.co.z *= squash[1]
        v.co.y *= squash[2]
    p._from(lambda b: b.from_mesh(_mesh(t)), mat, Matrix.Identity(4))
    t.free()
    return thing(p, kind, mass, 28, .85)


def _mesh(t):
    me = bpy.data.meshes.new("x")
    t.to_mesh(me)
    return me


ROCKS = [rock("rock%d" % k, r, k, "prop", 2100 * 2.6 * r ** 3) for k, r in enumerate((.16, .2, .26, .34, .5, .8))]
CRAG = [rock("crag%d" % k, 1.0, 20 + k, "fixed", 0, (1.3, .75, 1.1)) for k in range(4)]


def container(name, mat, kind="prop", mass=3800):
    p = Part(name)
    L, H, B = 6.06, 2.59, 2.44
    p.box((0, H / 2 + .02, 0), (B - .1, H - .16, L - .1), mat, bevel=0)
    n = 21
    for s in (-1, 1):  # corrugated sides
        for k in range(n):
            p.box((s * (B / 2 - .03), H / 2 + .02, -L / 2 + .3 + k * (L - .6) / (n - 1)), (.05, H - .3, .14), mat, bevel=.015)
    for k in range(8):
        p.box((-B / 2 + .3 + k * (B - .6) / 7, H / 2 + .02, -L / 2 + .03), (.13, H - .3, .05), mat, bevel=.015)
    for x in (-1, 1):
        for z in (-1, 1):
            p.box((x * (B / 2 - .08), H / 2, z * (L / 2 - .08)), (.16, H, .16), mat, bevel=.02)
            for y in (.06, H - .06):
                p.box((x * (B / 2 - .085), y, z * (L / 2 - .085)), (.18, .12, .18), "dark", bevel=.01)
        for y in (.08, H - .08):
            p.box((x * (B / 2 - .06), y, 0), (.12, .16, L - .3), mat, bevel=.02)
    for x in (-.85, -.35, .35, .85):  # the doors' locking bars
        p.rod((x, .15, L / 2 - .01), (x, H - .15, L / 2 - .01), .022, "steel", 8)
        p.box((x, 1.1, L / 2), (.05, .05, .32 if False else .05), "steel", bevel=0)
    p.box((0, H / 2, L / 2 - .05), (.03, H - .2, .03), "dark", bevel=0)
    return thing(p, kind, mass, 30)


BOXES = [container("container_%s" % m, m) for m in ("blue", "red", "teal", "orange")]
SOLIDBOX = [container("stack_%s" % m, m, "fixed") for m in ("green", "blue", "red")]

# A pine: a trunk and whorls of drooping boughs, each bough a fan of needles.
for v in range(3):
    random.seed(70 + v)
    p = Part("pine%d" % v)
    H = 11 + 2.5 * v
    p.rod((0, -.3, 0), (0, H, 0), .2 + .03 * v, "bark", 9, .03)
    y = 1.6
    while y < H - .3:
        k = 1 - y / H
        reach = .5 + 3.1 * k ** .8
        n = int(6 + 5 * k)
        off = R(0, 6)
        for b in range(n):
            a = off + 2 * PI * b / n + R(-.2, .2)
            r = reach * R(.8, 1.12)
            c, s = math.cos(a), math.sin(a)
            V, F = [], []
            m = 3
            for q in range(m + 1):
                t = q / m
                out, dr = r * t, -.32 * r * t * t + .10 * r * t
                w = (.34 * r * (1 - t) ** .7 + .03) * (1.15 if q % 2 else .72) * min(1, t * 4 + .25)
                for side, dy in ((-1, -.16 * w), (0, .06), (1, -.16 * w)):
                    V.append((c * out - s * side * w, y + dr + dy, s * out + c * side * w))
            for q in range(m):
                for e in range(2):
                    f = (q * 3 + e, q * 3 + e + 1, q * 3 + e + 4, q * 3 + e + 3)
                    F += [f, f[::-1]] if False else [f]
            base = len(V)
            p.poly(V, F, "needles")
            p.poly([(x_, y_ - .03, z_) for x_, y_, z_ in V], [f[::-1] for f in F], "needles")
        y += .42 + .35 * k
    p.lathe((0, H - .6, 0), [(.22, 0), (.02, .9)], "needles", 7)
    thing(p, "look", 0, 80)
random.seed(9)
trees = 0
while trees < 420:
    x, z = R(-640, 640), R(-520, 520)
    d = math.hypot(max(0, abs(x) - 392), max(0, abs(z) - 300))
    if d < 6 or (abs(x) < 130 and -330 < z < -240) or noise.noise((x * .012, z * .012, 8)) < -.05:
        continue
    put("pine%d" % random.randrange(3), x, land(x, z) - .05, z, R(0, 6), 0, 0, R(.75, 1.35))
    trees += 1

# --- Round the circuit: gantry, stands, pits, lights, signs --------------------------------------------------------------
p = Part("gantry")
for z in (-236 - 9.5, -236 + 9.5):
    for dx in (-.5, .5):
        p.box((dx, 3.6, z), (.16, 7.2, .16), "steel", bevel=.01)
    for k in range(7):
        p.rod((-.5, k, z), (.5, k + 1, z), .035, "steel", 6)
p.box((0, 7.0, -236), (1.3, 1.9, 20), "black", bevel=.05)
p.words("BAY BY BAY", (-DIR * .68, 7.25, -236), 1.05, "white", -DIR * PI / 2)
p.words("TESTING ARENA", (-DIR * .68, 6.45, -236), .5, "yellow", -DIR * PI / 2)
p.words("START / FINISH", (DIR * .68, 7.0, -236), 1.0, "white", DIR * PI / 2)
for k in range(5):
    p.lathe((-DIR * .72, 5.65, -236 - 2 + k), [(.2, 0), (.2, .25)], "red", 16)
ground(p, "rail")

for s in range(3):  # the stands
    x0 = -62 + s * 62 - 0
    p = Part("stand%d" % s)
    rows = 12
    for r in range(rows):
        y, z = 1.2 + r * .42, -256.5 - r * .85
        p.box((x0, y - .1, z), (54, .2, .87), "concrete", bevel=.02)
        p.box((x0, y - .3, z - .42), (54, .42, .06), "concrete", bevel=0)
        for k in range(36):
            x = x0 - 26.2 + k * 1.5
            if abs(k - 17.5) < 1:
                continue
            m = ("blue", "white", "red")[s] if (k // 3 + r // 2) % 3 else "white"
            for d in (-.33, .33):
                p.box((x + d, y + .22, z + .05), (.44, .05, .4), m, bevel=0)
                p.box((x + d, y + .46, z - .17), (.44, .44, .05), m, bevel=0, pitch=-.12)
    top, zb = 1.2 + rows * .42, -256.5 - rows * .85
    p.box((x0, top / 2, zb + .2), (54, top + .1, .25), "ribs", bevel=0)
    for s2 in (-1, 1):
        p.poly([(x0 + s2 * 27, 0, -256), (x0 + s2 * 27, 1.1, -256), (x0 + s2 * 27, top, zb), (x0 + s2 * 27, 0, zb)], [(0, 1, 2, 3), (3, 2, 1, 0)], "ribs")
    p.box((x0, .55, -256), (54, 1.1, .16), "concrete", bevel=.02)
    for k in range(7):  # the roof, hung from masts behind
        x = x0 - 27 + k * 9
        p.rod((x, 0, zb - .6), (x, 12.2, zb - .6), .16, "white", 10)
        p.rod((x, 10.3, zb - .6), (x, 9.2, -254.5), .11, "white", 8)
        p.rod((x, 12.2, zb - .6), (x, 9.35, -256), .04, "steel", 6)
    p.box((x0, 9.95, (zb - 255) / 2), (56, .14, abs(zb + 254)), "white", pitch=-.1 * 1, bevel=.02)
    ground(p, "rail")

p = Part("pits")  # garages on the inside of the straight
for s in (-1, 1):
    for k in range(5):
        x = s * (22 + k * 9)
        z0 = -214
        p.box((x, 3.9, z0), (9, .4, 9), "concrete", bevel=.03)
        p.box((x - 4.5, 1.9, z0), (.3, 3.8, 9), "concrete", bevel=.02)
        p.box((x, 1.9, z0 + 4.4), (9, 3.8, .2), "concrete", bevel=0)
        p.box((x, 3.35, z0 - 4.2), (8.7, .9, .12), "ribs", bevel=0)
        p.words(str(k + 1 + (5 if s > 0 else 0)), (x, 3.35, z0 - 4.3), .8, "yellow", PI)
        p.box((x, 5.5, z0 + 1), (9, 2.8, 6), "white", bevel=.04)
        p.box((x, 5.6, z0 - 2.02), (8.4, 1.6, .08), "glass", bevel=0)
        p.box((x, 3.72, z0 - 3.6), (1.4, .08, .25), "lamp", bevel=0)
    p.box((s * (22 + 4 * 9 + 4.5), 1.9, -214), (.3, 3.8, 9), "concrete", bevel=.02)
    p.box((s * 40, 7.05, -213), (46, .3, 7.5), "dark", bevel=.04)
    p.words("PIT LANE", (s * 40, 7.95, -216), 1.2, "red", PI, depth=.1)
ground(p, "rail")
pad("pitapron", -66, -229.4, 66, -209.5, "slab", "asphalt", .008)

mast = Part("lightmast")
mast.lathe((0, 0, 0), [(.5, 0), (.5, .5), (.3, .55)], "concrete", 16)
mast.rod((0, .5, 0), (0, 22, 0), .24, "steel", 14, .12)
mast.box((0, 22, 0), (4.4, .12, .5), "dark", bevel=.02)
mast.box((0, 23, 0), (4.4, .12, .5), "dark", bevel=.02)
for y in (22.3, 23.3):
    for k in range(6):
        mast.box((-1.85 + k * .74, y, .1), (.6, .5, .26), "dark", pitch=-.5, bevel=.03)
        mast.box((-1.85 + k * .74, y - .07, .235), (.5, .4, .02), "lamp", pitch=-.5, bevel=0)
MAST = thing(mast, "fixed")
for x, z, yaw in ((-290, -262, .8), (-150, -262, 0), (150, -262, 0), (290, -262, -.8), (-56, -106, .8), (62, -106, -.8), (-56, 26, 2.4), (62, 26, -2.4), (275, 15, -1.57), (-280, 5, 1.57),
                  (-150, 200, 3.14), (150, 200, 3.14), (0, 200, 3.14)):
    put(MAST, x, 0, z, yaw)
    lines.append("light %.1f 21.5 %.1f" % (x + 1 * math.sin(yaw), z + math.cos(yaw)))


def sign(name, text, sub, mat, w=9.):
    p = Part("sign_" + name)
    for s in (-1, 1):
        p.rod((s * w * .4, 0, 0), (s * w * .4, 6.2, 0), .1, "steel", 10)
    p.box((0, 5.2, 0), (w, 2.3, .18), mat, bevel=.03)
    for s, yaw in ((1, 0), (-1, PI)):
        p.box((0, 5.2, s * .1), (w - .3, 2.0, .02), mat, bevel=0)
        for y in (4.15, 6.25):
            p.box((0, y, s * .11), (w - .24, .06, .03), "white", bevel=0)
        p.words(text, (0, 5.5, s * .13), min(1.0, w * 1.35 / len(text)), "white", yaw, depth=.02)
        p.words(sub, (0, 4.62, s * .13), min(.42, w * 1.45 / len(sub)), "white", yaw, depth=.02)
    return thing(p, "fixed")


put(sign("stunt", "STUNT PARK", "RAMPS  LOOP  HALF PIPE", "red"), 62, 0, -100, -PI / 2)
put(sign("obst", "OBSTACLES", "SLALOM  HAMMERS  STAIRS", "blue"), 62, 0, 36, -PI / 2)
put(sign("works", "WORK YARD", "DIG  LOAD  HAUL  LIFT", "orange"), -62, 0, 36, PI / 2)
put(sign("semi", "TRUCK YARD", "DOCKS  ALLEY  SCALE", "green"), -62, 0, -100, PI / 2)
put(sign("off", "OFF ROAD", "MUD  ROCKS  HILLS", "teal"), 16, 0, 25)
put(sign("track", "RACETRACK", "%.1f KM" % (LENGTH / 1000), "dark", 8), 17, 0, -199, PI)

# --- Stunt park: x 58..274, z -192..2 -------------------------------------------------------------------------------


def ramp(name, x, z, L, H, w, yaw, mat="plate", curve=1.6, tilt=0., side="dark", surface="steel"):
    """Starts at x, z and climbs along yaw. curve > 1 steepens toward the lip."""
    p = Part(name)
    s, c = math.sin(yaw), math.cos(yaw)
    rows = []
    n = 14
    for k in range(n + 1):
        t = k / n
        h = H * t ** curve
        rows.append([(x + s * L * t + c * o, max(.0, h + tilt * t * o) + .012, z + c * L * t - s * o) for o in np.linspace(-w / 2, w / 2, 5)])
    p.solid_sheet(rows, mat, side)
    e = Vector((s, 0, c))
    for o in (-1, 1):  # painted edges and a frame
        a = [(r[0 if o < 0 else -1][0] - c * o * .12, r[0 if o < 0 else -1][1] + .012, r[0 if o < 0 else -1][2] + s * o * .12) for r in rows]
        p.sheet([[(q[0] - c * .1, q[1], q[2] + s * .1), (q[0] + c * .1, q[1], q[2] - s * .1)] for q in a], "yellow")
    return p


def both(name, x, z, yaw, up, gap, down, H, w, **k):
    """A ramp, a gap and a landing."""
    ground(ramp(name + "_up", x, z, up, H, w, yaw, **k), "steel", 50)
    s, c = math.sin(yaw), math.cos(yaw)
    far = up + gap + down
    ground(ramp(name + "_down", x + s * far, z + c * far, down, H * .93, w + 3, yaw + PI, curve=1.25), "steel", 50)


X = PI / 2  # along +x
both("leap", 112, -176, X, 24, 26, 30, 5.2, 8)
for k in range(5):
    put(SOLIDBOX[k % 3], 140.5 + k * 4.9, 0, -176, 0)
both("hop", 100, -158, X, 9, 9, 12, 1.5, 6)
both("mid", 150, -158, X, 14, 15, 18, 2.8, 7)
ground(ramp("kick_l", 226, -158, 9, 2.6, 5, X, curve=2), "steel", 50)
ground(ramp("twist", 84, -142, 13, 1.5, 5, X, curve=1.5, tilt=.42), "steel", 50)
# The loop: in on one side, out on the other.
p = Part("loop")
CX, CZ, WL = 166., -128., 7.
# Gentle where it starts to climb (16 m round), tight at the top (8 m): driven at 100 km/h without the nose digging in.
# Sideways it goes by the same amount every metre, and the way in points along that: straight on stays on it.
rows, N, TURN, ALONG, ASIDE = [], 120, [(0., 0.)], [0.], .117
far = 0.
for k in range(N):
    x, y = TURN[-1]
    for j in range(8):
        a = 2 * PI * (k + (j + .5) / 8) / N
        ds = (12 + 4 * math.cos(a)) * 2 * PI / N / 8
        x, y = x + math.cos(a) * ds, y + math.sin(a) * ds
        far += ds
    TURN.append((x, y))
    ALONG.append(far)
ADV = TURN[-1][0]
TOP = max(y for x, y in TURN)
for k in range(-10, N + 11):
    if k < 0:
        x, y, nx, ny, t = CX - ADV / 2 + k * 1.6, 0., 0., 1., 0.
    elif k > N:
        x, y, nx, ny, t = CX + ADV / 2 + (k - N) * 1.6, 0., 0., 1., 1.
    else:
        a = 2 * PI * k / N
        t = k / N
        x, y, nx, ny = CX - ADV / 2 + TURN[k][0], max(0., TURN[k][1]), -math.sin(a), math.cos(a)
    d = k * 1.6 if k < 0 else far + (k - N) * 1.6 if k > N else ALONG[k]
    z = CZ - (d - far / 2) * ASIDE
    rows.append([(x, y + .03, z - o) for o in np.linspace(-WL / 2, WL / 2, 5)] + [(nx, ny)])
inner = [[q for q in r[:5]] for r in rows]
outer = [[(q[0] - r[5][0] * .16, q[1] - r[5][1] * .16, q[2]) for q in r[:5]] for r in rows]
p.sheet(inner, "plate")
p.sheet(outer, "red", flip=True)
for e in (0, 4):
    p.sheet([[i[e], o[e]] for i, o in zip(inner, outer)], "yellow", flip=e == 0)
for k in range(14, N - 4, 6):  # ribs
    i, o = outer[k + 10], outer[k + 10]
    p.rod((i[0][0], i[0][1], i[0][2] + .1), (i[4][0], i[4][1], i[4][2] - .1), .09, "steel", 8)
ground(p, "steel", 30)
p = Part("loopframe")
for z in (CZ - 10.5, CZ + 10.5):
    for s in (-1, 1):
        p.rod((CX + s * 13.5, 0, z), (CX + s * 4, TOP + 1, z), .24, "steel", 10)
    for y in (6, 12, 18, TOP + 1):
        w = 13.5 - 9.5 * y / (TOP + 1)
        p.rod((CX - w, y, z), (CX + w, y, z), .12, "steel", 8)
for x in (-3, 3):
    p.rod((CX + x, TOP + 1, CZ - 10.5), (CX + x, TOP + 1, CZ + 10.5), .16, "steel", 8)
ground(p, "rail")
# The half pipe, along x.
p = Part("halfpipe")
r0, x0, x1, zc = 6.5, 84, 176, -80
prof = [(-r0 - 3.6 - 3.0, r0 * .93), (-r0 - 3.6 * .9, r0 * .93)]
for a in np.linspace(1.35, 0, 12):
    prof.append((-3.2 - r0 * math.sin(a), r0 - r0 * math.cos(a)))
prof = [(-3.2 - r0 * math.sin(1.5) - 3.0, r0 * (1 - math.cos(1.5)))] + [(-3.2 - r0 * math.sin(a), r0 * (1 - math.cos(a))) for a in np.linspace(1.5, 0, 16)]
prof = prof + [(-a, b) for a, b in reversed(prof)]
p.solid_sheet([[(x, y + .03, zc - z) for z, y in prof] for x in np.linspace(x0, x1, 20)], "plate", "dark")
for s in (0, -1):
    lip = prof[1 if s == 0 else -2]
    p.rod((x0, lip[1] + .05, zc - lip[0]), (x1, lip[1] + .05, zc - lip[0]), .06, "yellow", 8)
ground(p, "steel", 30)
# Quarter pipes at the far end, a wall ride and a table top.
for k, (z, h) in enumerate(((-176, 4.5), (-112, 6), (-52, 7.5))):
    p = Part("quarter%d" % k)
    rows = []
    for a in np.linspace(0, 1.42, 16):
        rows.append([(258 + h * math.sin(a), h * (1 - math.cos(a)) + .012, z - o) for o in np.linspace(-9, 9, 5)])
    rows.append([(q[0] + 2.5, q[1], q[2]) for q in rows[-1]])
    p.solid_sheet(rows, "plate", "dark")
    ground(p, "steel", 30)
p = Part("wallride")
rows = []
for k in range(41):
    t = k / 40
    a = -PI / 2 + PI * t
    lean = smoothstep(0, .22, t) * smoothstep(1, .78, t)
    row = []
    for q in np.linspace(0, 1, 9):
        ang = lean * 1.05 * q ** .8
        out = 20 + 8 * q * math.cos(ang)
        row.append((222 + out * math.cos(a) * 1., .02 + 8 * q * math.sin(ang), -26 + out * math.sin(a) * .9))
    rows.append(row)
p.sheet(rows, "concrete", flip=True)
back = [[(r[-1][0], r[-1][1], r[-1][2]), (222 + (r[-1][0] - 222) * 1.03, 0, -26 + (r[-1][2] + 26) * 1.03)] for r in rows]
p.sheet(back, "dark", flip=True)
ground(p, "asphalt", 50)
p = Part("tabletop")
prof = [(0, 0), (4, .5), (8, 1.5), (12, 3.0), (14, 3.4), (30, 3.4), (33, 2.9), (40, .9), (46, 0)]
p.solid_sheet([[(70 + x, y + .012, -30 - o) for o in np.linspace(-5, 5, 5)] for x, y in prof], "dirt", "dirt")
ground(p, "dirt", 60)
for r in range(4):
    for k in range(r + 1):
        put(PIN, 128 + r * 1.9, .02, -8 + (k - r / 2) * 2.1)
put(BALL, 104, 1.95, -8)
put(FOOT, 92, 1.55, -48)
put(FOOT, 196, 1.55, -100)
for lvl in range(5):
    for k in range(6 - lvl):
        put(CRATE, 200, .02 + lvl * 1.21, -12 + (k - (5 - lvl) / 2) * 1.25)
for k in range(8):
    for l in range(3):
        put(BARREL, 224 + .62 * l, .02, -140 + k * .64)

# --- Obstacles: x 58..274, z 28..192 -----------------------------------------------------------------------------------
for k in range(13):
    put(CONE, 76 + k * 11, .02, 40, 0)
for k in range(9):
    for s in (-3, 3):
        put(DRUM, 78 + k * 15, .02, 52 + s + 4 * math.sin(k * 1.1))


def strip(name, x0, x1, z, w, f, mat, surface, n):
    """A lane along x with a height of its own."""
    p = Part(name)
    p.solid_sheet([[(x, max(0, f(x, o)) + .013, z - o) for o in np.linspace(-w / 2, w / 2, 7)] for x in np.linspace(x0, x1, n)], mat, mat)
    ground(p, surface, 50)


strip("bumps", 76, 136, 68, 7, lambda x, o: .09 * max(0, math.sin((x - 76) * 2 * PI / 5)) ** 3 * smoothstep(76, 78, x) * smoothstep(136, 134, x), "slab", "asphalt", 241)
strip("waves", 144, 204, 68, 7, lambda x, o: (.16 * (1 - math.cos((x - 144) * 2 * PI / 3 + (PI if o > 0 else 0))) if abs(o) > .3 else .16) * smoothstep(144, 147, x) * smoothstep(204, 201, x), "slab", "asphalt", 241)
strip("cobbles", 212, 268, 68, 7, lambda x, o: (.035 * abs(math.sin(x * 9)) + .03 * noise.noise((x * 2.1, o * 2.1, 0)) + .04) * smoothstep(212, 213, x) * smoothstep(268, 267, x), "slab", "asphalt", 400)
# Up the stairs, over the top, down a ramp.
p = Part("stairs")
for k in range(10):
    p.box((78 + k * .9 + 6, (k + 1) * .17 / 2, 84), (12 + .9 * 0 - 0 * k, (k + 1) * .17, 7), "concrete", bevel=.02)
p.box((98.5, .85, 84), (12, 1.7, 7), "concrete", bevel=.02)
p.solid_sheet([[(104.4 + 12 * t, 1.7 * (1 - t) + .01, 84 - o) for o in (-3.5, 3.5)] for t in np.linspace(0, 1, 9)], "concrete", "concrete")
ground(p, "asphalt")
# Two planks, as far apart as wheels.
p = Part("planks")
for s, x in ((1, 128), (-1, 156)):
    p.solid_sheet([[(x + s * 8 * t, 1.5 * t + .01, 84 - o) for o in (-2.4, 2.4)] for t in np.linspace(0, 1, 7)] if s > 0 else
                  [[(x - 8 + 8 * t + 0, 1.5 * (1 - t) + .01, 84 - o) for o in (-2.4, 2.4)] for t in np.linspace(0, 1, 7)], "plate", "dark")
for o in (-.95, .95):
    p.box((142, 1.44, 84 + o), (12.6, .14, .85), "planks", bevel=.01)
for x in (138.5, 142, 145.5):
    p.box((x, .7, 84), (.3, 1.38, 3), "dark", bevel=.02)
ground(p, "steel")
# One side up.
p = Part("sidetilt")
p.solid_sheet([[(168 + 30 * t, (.1 + .62 * (2.6 - o)) * smoothstep(0, .25, t) * smoothstep(1, .75, t) * .55 + .012, 84 - o) for o in np.linspace(-2.6, 2.6, 5)] for t in np.linspace(0, 1, 25)], "concrete", "concrete")
ground(p, "asphalt", 50)
# A seesaw.
p = Part("seesaw")
p.box((0, 0, 0), (3.6, .16, 13), "planks", bevel=.02)
for s in (-1, 1):
    p.box((s * 1.7, -.02, 0), (.16, .3, 13), "red", bevel=.02)
    p.box((0, -.02, s * 6.5), (3.6, .1, .2), "yellow", bevel=.02)
SEE = thing(p, "mover", 900)
p = Part("seesawfoot")
for s in (-1, 1):
    p.poly([(s * 2.05, 0, -.8), (s * 2.05, 0, .8), (s * 2.05, 1.25, .12), (s * 2.05, 1.25, -.12)], [(0, 1, 2, 3), (3, 2, 1, 0)], "dark")
p.rod((-2.2, 1.05, 0), (2.2, 1.05, 0), .1, "steel", 12)
thing(p, "fixed")
put("seesawfoot", 222, 0, 84, X)
lines.append("seesaw %s 222 1.05 84 %.4f 0.16" % (SEE, X))
# Swinging hammers.
p = Part("hammer")
p.rod((0, 0, 0), (0, -5.2, 0), .11, "steel", 10)
p.rod((-1.1, -5.6, 0), (1.1, -5.6, 0), .75, "red", 24)
for s in (-1, 1):
    p.rod((s * 1.1, -5.6, 0), (s * 1.25, -5.6, 0), .6, "yellow", 24)
HAM = thing(p, "mover", 0)
p = Part("hammerframe")
for k in range(4):
    x = 84 + k * 14
    for z in (100, 118):
        p.box((x, 3.6, z), (.35, 7.2, .35), "dark", bevel=.03)
        p.box((x, .15, z), (1.2, .3, 1.2), "concrete", bevel=.03)
    p.box((x, 7.2, 109), (.4, .4, 18.4), "dark", bevel=.03)
    lines.append("swing %s %.2f 7.0 109 0 1.05 %.2f %.2f" % (HAM, x, 3.6, k * .9))
ground(p, "rail")
# Sweeper arms and sliding blocks.
p = Part("sweeper")
p.lathe((0, 0, 0), [(.5, 0), (.5, .9), (.3, 1.0)], "yellow", 20)
for a in (0, PI):
    p.box((5.0 * math.cos(a), .55, 5.0 * math.sin(a)), (9.4, .32, .32), "red", bevel=.03)
    for k in range(4):
        p.box((math.cos(a) * (2.2 + k * 2.2), .55, 0), (.8, .34, .34), "white", bevel=.03)
SWEEP = thing(p, "mover", 0)
lines.append("spin %s 160 0.05 109 0.75" % SWEEP)
lines.append("spin %s 184 0.05 109 -1.0" % SWEEP)
p = Part("piston")
p.box((0, 1.1, 0), (3.2, 2.2, 3.2), "orange", bevel=.06)
for k in range(5):
    p.box((-1.3 + k * .65, 1.1, 1.62), (.3, 2.0, .03), "black", bevel=0, roll=.0)
    p.box((-1.3 + k * .65, 1.1, -1.62), (.3, 2.0, .03), "black", bevel=0)
PIS = thing(p, "mover", 0)
for k in range(5):
    lines.append("slide %s %.1f 0.05 109 0 0 5.5 %.2f %.2f" % (PIS, 208 + k * 11, 4.2 + .4 * k, k * 1.3))
# A crash wall with a run up to it, and things to hit.
p = Part("crashwall")
p.box((266, 2.2, 140), (4, 4.4, 20), "concrete", bevel=.08)
for k in range(10):
    p.box((263.95, 2.2, 131 + k * 2), (.06, 4.2, 1.0), "yellow" if k % 2 else "black", bevel=0)
p.words("CRASH WALL", (263.9, 5.2, 140), 1.3, "red", -X, depth=.15)
for d in (25, 50, 75, 100, 150):
    p.box((264 - d, .03, 140), (.3, .01, 16), "white", bevel=0)
    p.words(str(d), (264 - d - .2, .9, 150.5), .9, "red", -X)
    p.box((264 - d, .5, 150.5), (.1, 1.5, 1.9), "white", bevel=.02)
ground(p, "rail")
for k in range(16):
    for l in range(2):
        put(BALE, 84 + l * 1.15, .02 + .51 * (k // 8), 156 + (k % 8) * .62, X)
for k in range(5):
    for l in range(4):
        put(BLOCK, 120, .02 + l * .8, 158 + k * 1.64 + (.8 if l % 2 else 0), X)
for k in range(30):
    put(TYRE, 150 + R(-4, 4), .05 + .0 * k, 166 + R(-5, 5), R(0, 6))
for k in range(9):
    put(STACK, 170 + (k % 3) * .8, .02, 160 + (k // 3) * .8)
# A tight box to turn round in, and an alley.
for a in range(0, 360, 20):
    if 60 < a < 120:
        continue
    put(DRUM, 220 + 11 * math.cos(math.radians(a)), .02, 172 + 11 * math.sin(math.radians(a)))

# --- Off road: x -46..46, z -98..192 (the cross road between) ---------------------------------------------------------------


def field(name, x0, z0, x1, z1, f, mat, surface, step=1.0):
    """Ground with shape to it, sunk to nothing at its edges."""
    p = Part(name)
    nx, nz = int((x1 - x0) / step), int((z1 - z0) / step)
    rows = []
    for r in range(nz + 1):
        z = z0 + (z1 - z0) * r / nz
        row = []
        for k in range(nx + 1):
            x = x0 + (x1 - x0) * k / nx
            e = min(x - x0, x1 - x, z - z0, z1 - z)
            row.append((x, max(-.05, f(x, z) * smoothstep(0, 2.5, e)) + (.02 if e > .01 else -.04), z))
        rows.append(row)
    p.sheet(rows, mat, flip=True)
    ground(p, surface, 70)


field("moguls", -42, -94, -4, -50, lambda x, z: .55 + .55 * math.sin(x * .95) * math.sin(z * .95), "dirt", "dirt", .8)
field("whoops", 4, -94, 14, -6, lambda x, z: .45 * (1 - math.cos(z * 2 * PI / 5.5)), "dirt", "dirt", .7)
field("mudpit", -42, -44, -4, 0, lambda x, z: .25 + .38 * noise.noise((x * .28, z * .28, 2)) + .9 * smoothstep(13, 17, max(abs(x + 23) - 1, abs(z + 22) - 4)) * .55, "mud", "mud", .9)
field("sandpit", 18, -94, 44, -50, lambda x, z: .9 + 1.1 * noise.noise((x * .11, z * .11, 5)) + .15 * math.sin(x * 1.3 + z * .6), "sand", "sand", .9)
# Logs and rocks to climb over.
p = Part("logs")
for k in range(7):
    z = -44 + k * 5.5
    r = .16 + .035 * k
    p.rod((19, r - .05, z), (29, r - .05, z), r, "bark", 14, r * .93)
ground(p, "dirt", 50)
random.seed(21)
for k in range(46):
    put(CRAG[k % 4], R(33, 43), R(-.42, -.15), -44 + k * .84, R(0, 6), 0, 0, R(.6, 1.0))
# The hill: three ways up (a quarter, a third and a half), a flat top, a long way down with a side slope.


def hill(x, z):
    top = 11.
    u = z - 46  # the climbs start here
    if x < -14:
        g = .30
    elif x < 14:
        g = .30 + (.48 - .30) * smoothstep(-15, -11, x)
    else:
        g = .48 + (.72 - .48) * smoothstep(13, 17, x)
    up = u * g
    down = (186 - z) * .17
    side = min(44 - abs(x), 9e9) * 1.1
    h = min(up, down, side, top)
    k = .6
    return max(0, h) + .12 * noise.noise((x * .3, z * .3, 0)) * (h > .5)


field("hill", -45, 44, 45, 190, hill, "dirt", "dirt", 1.5)
p = Part("hillsigns")
for x, t in ((-18.5, "30%"), (10.5, "48%"), (39.5, "72%")):
    p.box((x, 1.0, 42), (2.6, 1.1, .1), "yellow", bevel=.02)
    p.words(t, (x, 1.0, 41.93), .8, "black", PI)
    for s in (-1, 1):
        p.rod((x + s, 0, 42), (x + s, .5, 42), .05, "steel", 8)
ground(p, "rail")

# --- Work yard: x -276..-60, z 28..192 ----------------------------------------------------------------------------------------


def quarry(x, z):
    # A terrace reached by a haul road along its front, with an edge to tip over.
    h = 0
    if x < -190 and z > 130:
        d = min(x + 274, -190 - x + 0, z - 130, 190 - z)
        h = min(8.0, d * 1.6)
    if 118 < z <= 190 and -190 <= x < -110:  # the way up
        t = (-110 - x) / 80
        d = min(z - 150, 172 - z)
        h = min(8.0 * t, max(0, d + 4) * 1.6) if d > -4 else 0
    return h


field("terrace", -275, 126, -106, 191, quarry, "gravel", "gravel", 1.3)
p = Part("tipwall")
for k in range(6):
    p.box((-268 + k * 3.1 + 30, 8.25, 134.4), (2.9, .5, .5), "concrete", bevel=.06)
ground(p, "rail")
random.seed(33)


def heap(x, z, n, spread, kinds):
    for k in range(n):
        r = spread * math.sqrt(R(0, 1))
        a = R(0, 2 * PI)
        put(ROCKS[random.choice(kinds)], x + r * math.cos(a), .25 + (spread - r) * .75 * R(.4, 1), z + r * math.sin(a), R(0, 6), R(0, 6))


# Three-sided bins of loose stone to dig out of.
p = Part("bins")
for k in range(4):
    x = -262 + k * 13
    for s in range(3):
        p.box((x - 6.2, .55 + s * 1.1, 104), (.9, 1.08, 11), "concrete", bevel=.04)
    for s in range(3):
        p.box((x, .55 + s * 1.1, 109.8), (12.4, 1.08, .9), "concrete", bevel=.04)
p.box((-262 + 52 - 6.2, 1.65, 104), (.9, 3.3, 11), "concrete", bevel=.04)
ground(p, "rail")
heap(-262, 105, 90, 3.6, (0, 1, 1, 2))
heap(-249, 105, 70, 3.6, (1, 2, 2, 3))
heap(-236, 105, 26, 3.4, (3, 4))
heap(-223, 105, 9, 3.2, (4, 5))
for k in range(12):
    put(ROCKS[5], -200 + R(-8, 8), .8, 96 + R(-8, 8), R(0, 6))
# Somewhere to put it: a hopper over a belt frame, and painted tipping bays.
p = Part("hopper")
for a in range(4):
    c, s = math.cos(a * X), math.sin(a * X)
    q = [(-3.5, 4.6, 3.5), (3.5, 4.6, 3.5), (1.1, 2.4, 1.1), (-1.1, 2.4, 1.1)]
    V = [(-160 + c * u + s * w, y, 104 - s * u + c * w) for u, y, w in q]
    p.poly(V, [(0, 1, 2, 3), (3, 2, 1, 0)], "orange")
    p.box((-160 + 3.3 * (c + s), 2.3, 104 + 3.3 * (c - s)), (.35, 4.6, .35), "dark", bevel=.03)
p.words("DROP HERE", (-160, 5.3, 100.3), .9, "white", PI, depth=.08)
p.box((-160, 5.3, 100.4), (7, 1.2, .1), "orange", bevel=.02)
ground(p, "rail")
# Long things and stacks for cranes, forks and the straddle carrier.
for l, n in enumerate((4, 3, 2)):
    for k in range(n):
        put(PIPE, -92 + (k - (n - 1) / 2) * 1.02, .52 + l * .88, 104)
for k in range(5):
    put(BEAM, -80 + k * .42, .02, 104)
    put(LOG, -72 + k * .62, .02, 104)
for k in range(12):
    put(PALLET, -100 + (k % 4) * 2.2, .02, 60 + (k // 4) * 2.4)
    if k % 2:
        put(CRATE, -100 + (k % 4) * 2.2, .18, 60 + (k // 4) * 2.4)
for k in range(4):
    put(BOXES[k], -76 + 0 * k, .03, 46 + k * 9.0)
for k in range(3):
    put(BOXES[k], -86, .03, 46 + k * 9.0)
put(BOXES[3], -86, 2.65, 46)
p = Part("yardmarks")
for k in range(4):
    for a, b, w, l in ((-76, 46 + k * 9, 3.0, 6.8),):
        for s in (-1, 1):
            p.box((a + s * w / 2, .026, b), (.12, .01, l), "yellow", bevel=0)
            p.box((a, .026, b + s * l / 2), (w, .01, .12), "yellow", bevel=0)
deco(p)
# A wall to knock down, and a grading strip.
for l in range(5):
    for k in range(9 - l % 2):
        put(BLOCK, -150 + (k - 4 + (l % 2) * .5) * 1.64, .02 + l * .8, 60)
field("grade", -262, 34, -176, 50, lambda x, z: .22 + .2 * noise.noise((x * .5, z * .5, 0)), "dirt", "dirt", 1.0)
cabin = Part("cabin")
cabin.box((0, 1.5, 0), (2.5, 2.6, 6.1), "yellow", bevel=.04)
cabin.box((0, 2.86, 0), (2.6, .12, 6.2), "dark", bevel=.02)
for z in (-1.8, 1.6):
    cabin.box((1.26, 1.8, z), (.04, .95, 1.3), "glass", bevel=0)
    cabin.box((1.27, 1.8, z), (.03, 1.1, .07), "white", bevel=0)
cabin.box((1.27, 1.25, 0), (.04, 2.0, .9), "white", bevel=0)
for z in (-2.6, 2.6):
    cabin.box((0, .1, z), (2.4, .2, .3), "concrete", bevel=.02)
CABIN = thing(cabin, "fixed")
put(CABIN, -66, 0, 180, PI)
put(CABIN, -66, 0, 172, PI)
for k in range(8):
    put(DRUM, -262 + k * 11, .02, 54)

# --- Truck yard: x -276..-60, z -192..0 ----------------------------------------------------------------------------------------
p = Part("warehouse")
WX, WZ = -268, -130
p.box((WX, 4.2, WZ), (14, 8.4, 96), "ribs", bevel=.05)
p.box((WX, 8.55, WZ), (14.6, .35, 96.6), "dark", bevel=.05)
p.box((WX + 7.5, .62, WZ), (1.2, 1.24, 92), "concrete", bevel=.03)
for k in range(10):
    z = WZ - 41 + k * 9.1
    p.box((WX + 7.05, 2.75, z), (.1, 2.9, 2.7), "white", bevel=0)
    for j in range(5):
        p.box((WX + 7.11, 1.55 + j * .58, z), (.02, .02, 2.6), "dark", bevel=0)
    for s in (-1, 1):  # dock seals and bumpers
        p.box((WX + 7.3, 2.85, z + s * 1.6), (.6, 3.4, .45), "black", bevel=.05)
        p.box((WX + 8.2, 1.0, z + s * .9), (.22, .4, .3), "rubber", bevel=.03)
    p.box((WX + 7.3, 4.55, z), (.6, .5, 3.6), "black", bevel=.05)
    p.words(str(k + 1), (WX + 7.1, 5.6, z), 1.0, "yellow", X)
    p.box((WX + 7.3, 6.4, z), (.5, .15, .4), "lamp", bevel=0)
p.words("BAY BY BAY FREIGHT", (WX + 7.12, 7.4, WZ), 1.5, "white", X)
ground(p, "rail")
p = Part("docklines")
for k in range(11):
    p.box((WX + 18.5, .026, WZ - 45.5 + k * 9.1), (21, .01, .15), "yellow", bevel=0)
for a, b in ((-226, -182), (-226, -78)):
    pass
# The alley dock box, a serpentine and a roundabout of barriers.
for s in (-1, 1):
    p.box((-90 + s * 2.1, .026, -18), (.15, .01, 24), "yellow", bevel=0)
p.box((-90, .026, -6), (4.2, .01, .15), "yellow", bevel=0)
deco(p)
for s in (-1, 1):
    for k in range(4):
        put(JERSEY, -90 + s * 2.9, .02, -9 - k * 6.0)
for k in range(6):
    put(JERSEY, -200 + k * 21, .02, -30 + (5 if k % 2 else -5), 0)
    put(JERSEY, -200 + k * 21, .02, -30 + (8 if k % 2 else -8), 0)
# The scale: a deck to creep over, and a hump to start on.
p = Part("scale")
p.solid_sheet([[(-120 + x, y + .012, -52 - o) for o in (-1.9, 0, 1.9)] for x, y in ((-16, 0), (-12, .3), (12, .3), (16, 0))], "plate", "concrete")
for s in (-1, 1):
    p.box((-120, .5, -52 + s * 2.05), (24, .12, .12), "yellow", bevel=.02)
    for k in range(7):
        p.box((-132 + k * 4, .25, -52 + s * 2.05), (.1, .5, .1), "yellow", bevel=.01)
p.box((-120, 1.5, -57.5), (3, 2.6, 2.6), "white", bevel=.04)
p.box((-120, 1.9, -56.18), (2.2, 1.0, .05), "glass", bevel=0)
p.words("SCALE", (-120, 3.2, -56.3), .7, "red", 0, depth=.08)
ground(p, "asphalt")
strip("hump", -226, -146, -66, 9, lambda x, o: 4.2 * smoothstep(-226, -194, x) * smoothstep(-146, -178, x), "asphalt", "asphalt", 60)
# The low bridge.
p = Part("lowbridge")
for s in (-1, 1):
    p.box((-76, 2.25, -66 + s * 5.2), (3, 4.5, 1.4), "brick", bevel=.03)
p.box((-76, 5.1, -66), (3.2, 1.2, 11.8), "steel", bevel=.04)
for s, yaw in ((1, X), (-1, -X)):
    p.box((-76 + s * 1.62, 5.1, -66), (.05, .8, 4.6), "yellow", bevel=0)
    p.words("4.5 m", (-76 + s * 1.66, 5.1, -66), .7, "black", yaw)
ground(p, "rail")
# The wet circle.
p = Part("wetpad")
V = [(-110, .03, -136)] + [(-110 + 30 * math.cos(2 * PI * k / 64), .022, -136 + 30 * math.sin(2 * PI * k / 64)) for k in range(64)]
p.poly(V, [(0, 1 + (k + 1) % 64, 1 + k) for k in range(64)], "wet")
ground(p, "wet", 80)
p = Part("wetrings")
for r in (10, 20, 30):
    n = 72
    p.sheet([[((-110 + q * math.cos(2 * PI * k / n)), .04, -136 + q * math.sin(2 * PI * k / n)) for q in (r - .1, r + .1)] for k in range(n + 1)], "blue", flip=False)
deco(p)
put(CONE, -110, .03, -136)

# --- The boost's flame: modelled, and only stretched and shaken by the game ---------------------------------------------------
p = Part("flame")
p.lathe((0, 0, 0), [(.05, 0), (.11, .12), (.13, .3), (.1, .6), (.055, .95), (.012, 1.3)], "flame", 14)
p.lathe((0, .01, 0), [(.03, 0), (.135, .1), (.05, .2)], "flamecore", 14)
thing(p, "look", 0, 80)
p = Part("arrow")  # points the way round the course
p.poly([(-1.2, 0, -1), (0, 0, .6), (1.2, 0, -1), (1.2, 0, -.1), (0, 0, 1.5), (-1.2, 0, -.1)], [(0, 1, 4, 5), (1, 2, 3, 4)], "yellow")
ARROW = thing(p, "look")
for k in range(0, NC, 24):
    if abs(k - i0) > 8:
        g = across(k, 0)
        put(ARROW, g[0], g[1] + .025, g[2], float(heading[k]))

# --- Places ----------------------------------------------------------------------------------------------------------------
h0 = float(heading[(i0 - 12) % NC])
for n, x, z, yaw, y in (("Hub", 0, -150, 0, 0), ("Racetrack", C[(i0 - 12) % NC, 0], C[(i0 - 12) % NC, 1], h0, 0), ("Stunt park", 66, -176, X, 0), ("The loop", 84, CZ + (far / 2 + CX - ADV / 2 - 84) * ASIDE, X + math.atan(ASIDE), 0),
                     ("Half pipe", 70, -80, X, 0), ("Obstacles", 66, 40, X, 0), ("Hammers", 68, 109, X, 0), ("Crash wall", 84, 140, X, 0), ("Off road", -23, -102, 0, 0), ("Hill climbs", 0, 27, 0, 0),
                     ("Work yard", -242, 80, 0, 0), ("Container stacks", -81, 32, 0, 0), ("Truck docks", -214, -130, X, 0), ("Truck alley", -90, -60, 0, 0), ("Wet circle", -110, -96, PI, 0)):
    lines.append("place %.2f %.2f %.2f %.4f %s" % (x, y, z, yaw, n))
# Trailers waiting to be hitched: noses to the open yard.
for k, t in enumerate(("great-drain-everlast-53-dry-van", "tollgate-coldbox-53", "tollgate-boxframe-40", "tollgate-lowline-55", "tollgate-autorack-8", "tollgate-sidecast-23", "hartwin-planwagen-136")):
    lines.append("trailer %s %.1f %.1f 0" % (t, -222 + k * 7.5, -178))
for k, t in enumerate(("halloran-summit-ridge-40", "larkmoor-skylight-26", "halloran-payload-28", "tollgate-yardbird-5x10", "tollgate-strongbox-7x16", "tollgate-slipway-24")):
    lines.append("trailer %s %.1f %.1f %.4f" % (t, (-42 + k * 5.5) if k < 3 else (24 + (k - 3) * 6), -124, PI))
for k in range(0, NC, 4):
    lines.append("course %.2f %.2f %.2f" % (C[(i0 + k) % NC, 0], C[(i0 + k) % NC, 2], C[(i0 + k) % NC, 1]))
lines.append("length %.0f" % LENGTH)

os.makedirs(OUT, exist_ok=True)
with open(os.path.join(OUT, "arena.pack"), "wb") as f:
    f.write(b"BAYPACK1" + struct.pack("<I", len(pack)))
    for name, V, I in pack:
        b = name.encode()
        f.write(struct.pack("<I", len(b)) + b + struct.pack("<II", len(V), len(I)))
        f.write(V.tobytes() + I.tobytes())
open(os.path.join(OUT, "arena.txt"), "w", encoding="utf8", newline="\n").write("\n".join(lines) + "\n")
if "--blend" in sys.argv:
    # In the .blend every thing used many times also stands where it is put.
    for l in lines:
        w = l.split()
        if w[0] == "put" and w[1] in bpy.data.objects:
            src = bpy.data.objects[w[1]]
            x, y, z, yaw, pitch, roll, s = map(float, w[2:])
            o = bpy.data.objects.new(w[1], src.data)
            o.matrix_world = Part.at((x, y, z), yaw, pitch, roll) @ Matrix.Scale(s, 4)
            scene.collection.objects.link(o)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "arena.blend"), compress=True)
print("%d meshes, %d triangles, %d put, %.1f MB" % (len(pack), sum(len(i) // 3 for _, _, i in pack), sum(l.startswith("put ") for l in lines), os.path.getsize(os.path.join(OUT, "arena.pack")) / 1e6))
