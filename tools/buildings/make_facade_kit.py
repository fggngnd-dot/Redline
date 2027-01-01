"""Shy Town's facade kit (milestone B4), built headless with Blender's bpy.

Every piece here is architecture you'd see walking a Chicago-style street,
modelled at real size from the trades' own numbers, then written into one
small binary file the game lays onto its procedural buildings near the
camera (game/src/buildings/FacadeKit.cpp):

  pressed-metal bracketed cornices (the walk-up's crown: frieze, dentils,
  modillions, crown moulding, end consoles), a limestone cornice, parapet
  coping with its wash and drip, a belt course, lug sills, segmental
  rowlock brick arches, stone lintels with keystones, eared stone window
  caps, and a real steel fire escape (bar-grating landings, railings with
  balusters, open-riser stairs, a drop ladder).

No textures: the game paints each piece with the building's own brick,
stone or iron photo textures (planar, in metres), so the kit always
matches its wall. What the kit carries per vertex is shape and light:
normals, a part id (stone trim, brick, iron) and an ambient-occlusion
term ray-traced here, so every moulding's crease and every dentil's gap
is shaded like the real thing.

Coordinates are the game's, written straight into Blender: x along the
wall (to the right, seen from the street), y up, z out of the wall. The
wall face is z = 0.

Run: python tools/buildings/make_facade_kit.py -- assets/buildings/facade_kit.rfk
Needs the bpy wheel (pip install bpy). Output is committed.

File (little endian): "RFK2", u32 piece count, then per piece:
  u8 name length, name bytes,
  f32 designWidth, f32 capWidth, f32 centreHalf, f32 designHeight, f32 capY, f32 designDepth
      (stretching: see FacadeKit.h)
  u32 vertex count, u32 index count,
  vertices: f32 px py pz nx ny nz u v ex0 ex1, u8 part, u8 shade (0..255 -> 0..1.25)
      (glass: uv 0..1 over its pane, ex = the pane's size / 4 m, for the room shader)
  indices: u32
Pieces named glyph_<hex> are channel letters (round 2); the game loads the rest by name.
Run with --font <Oswald-SemiBold.ttf> to say where the sign font is (default: the configured build's copy).
"""
import math
import os
import random
import struct
import sys

import bpy  # first: it brings bmesh and mathutils with it
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

TRIM, BRICK, IRON, FRAME, DARK, GALV, WOOD, GLASS = 0, 1, 2, 3, 4, 5, 6, 7
# Round 2: awning canvas (two colours, for stripes), the shop's signboard, sign letters (lit after dark), safety paint.
CANVAS, SIGNBOARD, LETTER, CANVAS2, SAFETY = 8, 9, 10, 11, 12
OCCLUDER = 99  # only shades the rest (AO), never written

# ---------------------------------------------------------------- building blocks


class Piece:
    def __init__(self, name, design_width=0.0, cap=0.0, centre_half=0.0, design_height=0.0, cap_y=0.0,
                 design_depth=0.0):
        self.name = name
        self.bm = bmesh.new()
        self.parts = self.bm.faces.layers.int.new("part")
        self.shade = self.bm.faces.layers.float.new("shade")
        self.ex0 = self.bm.faces.layers.float.new("ex0")
        self.ex1 = self.bm.faces.layers.float.new("ex1")
        self.uvl = self.bm.loops.layers.uv.new("uv")
        self.design_height = design_height
        self.cap_y = cap_y
        self.design_depth = design_depth
        self.design_width = design_width
        self.cap = cap
        self.centre_half = centre_half

    def face(self, verts, part, shade=1.0, centre=None, out=None, uvs=None, extra=(0.0, 0.0)):
        """centre: a point inside the solid (the face is turned to point away from it); out: the direction it
        should face. Neither: the corners' order decides (counter-clockwise seen from outside)."""
        if centre is not None or out is not None:
            a, b, c = Vector(verts[0]), Vector(verts[1]), Vector(verts[2])
            n = (b - a).cross(c - a)
            if n.length < 1e-12 and len(verts) > 3:
                n = (c - a).cross(Vector(verts[3]) - a)
            want = Vector(out) if out is not None else (sum((Vector(v) for v in verts), Vector()) / len(verts) - Vector(centre))
            if n.dot(want) < 0:
                verts = verts[::-1]
                if uvs is not None:
                    uvs = uvs[::-1]
        uniq, uu = [], []
        for i, v in enumerate(verts):
            if not uniq or (Vector(v) - Vector(uniq[-1])).length > 1e-7:
                uniq.append(v)
                uu.append(uvs[i] if uvs is not None else (0.0, 0.0))
        if len(uniq) > 1 and (Vector(uniq[0]) - Vector(uniq[-1])).length < 1e-7:
            uniq.pop()
            uu.pop()
        if len(uniq) < 3:
            return None
        vs = [self.bm.verts.new(v) for v in uniq]
        f = self.bm.faces.new(vs)
        f[self.parts] = part
        f[self.shade] = shade
        f[self.ex0], f[self.ex1] = extra
        for loop, uv in zip(f.loops, uu):
            loop[self.uvl].uv = uv
        return f

    def pane(self, x0, x1, y0, y1, z, shade=1.0):
        """A glass pane facing out (+z), uv 0..1 across it (v = 0 at the top), its size (/4 m) for the room shader."""
        self.face([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], GLASS, shade, out=(0, 0, 1),
                  uvs=[(0, 1), (1, 1), (1, 0), (0, 0)], extra=((x1 - x0) / 4.0, (y1 - y0) / 4.0))

    def absorb(self, src, dx=0.0, dy=0.0, dz=0.0):
        """Copies another piece's faces into this one, moved by (dx, dy, dz)."""
        for f in src.bm.faces:
            vs = [tuple(l.vert.co + Vector((dx, dy, dz))) for l in f.loops]
            uvs = [tuple(l[src.uvl].uv) for l in f.loops]
            self.face(vs, f[src.parts], f[src.shade], uvs=uvs, extra=(f[src.ex0], f[src.ex1]))

    def box(self, x0, x1, y0, y1, z0, z1, part, shade=1.0, skip=()):
        """An axis-aligned box. skip: faces never seen ('back' = against the wall, 'bottom', 'top', 'left', 'right')."""
        x0, x1 = min(x0, x1), max(x0, x1)
        y0, y1 = min(y0, y1), max(y0, y1)
        z0, z1 = min(z0, z1), max(z0, z1)
        quads = {
            "front": [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
            "back": [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
            "left": [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
            "right": [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
            "top": [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
            "bottom": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
        }
        for k, q in quads.items():
            if k not in skip:
                self.face(q, part, shade)

    def profile(self, pts, x0, x1, part, caps=False, segs=1, shade=1.0):
        """Extrudes a moulding profile, (y, z) points from the wall at the bottom round to the wall at the top,
        along x from x0 to x1 (segs pieces, so the AO can vary along it). Faces point out of the profile."""
        xs = [x0 + (x1 - x0) * i / segs for i in range(segs + 1)]
        for a, b in zip(xs, xs[1:]):
            for (y0, z0), (y1, z1) in zip(pts, pts[1:]):
                if abs(y0 - y1) < 1e-6 and abs(z0 - z1) < 1e-6:
                    continue
                # Going up/out the profile; the outside is to the right of (dy, dz) turned.
                self.face([(a, y0, z0), (b, y0, z0), (b, y1, z1), (a, y1, z1)], part, shade)
        if caps:
            self.cap_profile(pts, x0, -1, part, shade)
            self.cap_profile(pts, x1, 1, part, shade)

    def cap_profile(self, pts, x, side, part, shade=1.0):
        poly = [(x, y, z) for (y, z) in pts]
        # Close along the wall.
        if side < 0:
            poly = poly[::-1]
        # Triangulate as a fan over the profile polygon (profiles here are star-shaped from the wall's mid-point).
        ys = [p[1] for p in poly]
        mid = (x, (min(ys) + max(ys)) * 0.5, 0.0)
        for p, q in zip(poly, poly[1:] + poly[:1]):
            if p == q or p == mid or q == mid:
                continue
            self.face([mid, p, q], part, shade, out=(side, 0, 0))

    def cylinder(self, a, b, r, part, n=8, caps=True, shade=1.0):
        a, b = Vector(a), Vector(b)
        d = (b - a).normalized()
        up = Vector((0, 1, 0)) if abs(d.y) < 0.9 else Vector((1, 0, 0))
        u = d.cross(up).normalized()
        v = d.cross(u).normalized()
        ring = lambda c: [c + (u * math.cos(2 * math.pi * i / n) + v * math.sin(2 * math.pi * i / n)) * r for i in range(n)]
        ra, rb = ring(a), ring(b)
        for i in range(n):
            j = (i + 1) % n
            self.face([tuple(ra[i]), tuple(ra[j]), tuple(rb[j]), tuple(rb[i])], part, shade, centre=tuple((a + b) * 0.5))
        if caps:
            self.face([tuple(p) for p in ra], part, shade, out=tuple(-d))
            self.face([tuple(p) for p in rb], part, shade, out=tuple(d))

    def bar(self, a, b, w, h, part, shade=1.0):
        """A rectangular bar (flat bar, angle leg) from a to b, w wide across, h deep (vertical-ish)."""
        a, b = Vector(a), Vector(b)
        d = (b - a).normalized()
        up = Vector((0, 1, 0)) if abs(d.y) < 0.95 else Vector((0, 0, 1))
        u = d.cross(up).normalized() * (w * 0.5)
        v = u.cross(d).normalized() * (h * 0.5)
        c = [a - u - v, a + u - v, a + u + v, a - u + v]
        e = [p + (b - a) for p in c]
        for i in range(4):
            j = (i + 1) % 4
            self.face([tuple(c[i]), tuple(c[j]), tuple(e[j]), tuple(e[i])], part, shade, centre=tuple((a + b) * 0.5))
        self.face([tuple(p) for p in c], part, shade, out=tuple(-d))
        self.face([tuple(p) for p in e], part, shade, out=tuple(d))


def write_kit(pieces, path):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    out = bytearray(b"RFK2")
    out += struct.pack("<I", len(pieces))
    total = 0
    for p in pieces:
        verts, idx = finish(p)
        total += len(idx) // 3
        nm = p.name.encode()
        out += struct.pack("<B", len(nm)) + nm
        out += struct.pack("<ffffff", p.design_width, p.cap, p.centre_half, p.design_height, p.cap_y, p.design_depth)
        out += struct.pack("<II", len(verts), len(idx))
        for (pos, n, uv, ex, part, shade) in verts:
            out += struct.pack("<ffffffffffBB", *pos, *n, *uv, *ex, part, max(0, min(255, int(round(shade / 1.25 * 255)))))
        out += struct.pack("<%dI" % len(idx), *idx)
        print(f"  {p.name:22s} {len(idx) // 3:6d} triangles")
    with open(path, "wb") as f:
        f.write(out)
    print(f"{len(pieces)} pieces, {total} triangles, {len(out) / 1024:.0f} KB -> {path}")


def finish(p):
    """Fixes winding so faces point away from the solid, smooths curved mouldings, ray-traces AO per corner."""
    bm = p.bm
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    tree = BVHTree.FromBMesh(bm)
    rnd = random.Random(7)
    # Hemisphere directions (cosine weighted) for the AO rays.
    dirs = []
    for i in range(48):
        u1, u2 = (i + 0.5) / 48, rnd.random()
        r, phi = math.sqrt(u1), 2 * math.pi * u2
        dirs.append((r * math.cos(phi), r * math.sin(phi), math.sqrt(max(0.0, 1 - u1))))
    wall = lambda o, d: d.z < 0 and o.z > 0 and (o.z / -d.z) < 0.5  # the wall the piece sits on occludes too
    cache = {}
    verts, idx, keys = [], [], {}
    for f in bm.faces:
        part = f[p.parts]
        if part == OCCLUDER:
            continue
        for loop in f.loops:
            v = loop.vert
            # Smooth across gentle bends (curved mouldings), hard across corners.
            n = Vector((0, 0, 0))
            for g in v.link_faces:
                if g[p.parts] == part and g.normal.dot(f.normal) > math.cos(math.radians(32)):
                    n += g.normal * g.calc_area()
            n = n.normalized() if n.length > 0 else f.normal.copy()
            uv = tuple(loop[p.uvl].uv)
            ex = (f[p.ex0], f[p.ex1])
            key = (tuple(round(c, 5) for c in v.co), tuple(round(c, 3) for c in n), part, tuple(round(c, 4) for c in uv), ex)
            if key in keys:
                idx.append(keys[key])
                continue
            ck = (tuple(round(c, 4) for c in v.co), tuple(round(c, 2) for c in n))
            if ck not in cache:
                t = n.orthogonal().normalized()
                b = n.cross(t)
                o = v.co + n * 0.004
                hit = 0
                for (dx, dy, dz) in dirs:
                    d = t * dx + b * dy + n * dz
                    loc, _, _, dist = tree.ray_cast(o, d, 0.45)
                    if loc is not None or wall(o, d):
                        hit += 1
                cache[ck] = 1.0 - 0.62 * hit / len(dirs)  # (round 2: 0.85 -> 0.62: deep fronts went black under their cornices)
            keys[key] = len(verts)
            idx.append(len(verts))
            verts.append((tuple(v.co), tuple(n), uv, ex, part, cache[ck] * f[p.shade]))
    return verts, idx


# ---------------------------------------------------------------- the pieces


def arc(y0, z0, y1, z1, n, bulge):
    """Points along a quarter-ish curve from (y0,z0) to (y1,z1); bulge > 0 = convex (ovolo), < 0 = concave (cavetto)."""
    pts = []
    for i in range(n + 1):
        t = i / n
        s = math.sin(t * math.pi * 0.5)
        c = 1 - math.cos(t * math.pi * 0.5)
        if bulge > 0:
            pts.append((y0 + (y1 - y0) * c, z0 + (z1 - z0) * s))
        else:
            pts.append((y0 + (y1 - y0) * s, z0 + (z1 - z0) * c))
    return pts


def cyma_recta(y0, z0, y1, z1, n=8):
    """The S-curve crown moulding: concave below, convex above."""
    ym, zm = (y0 + y1) * 0.5, (z0 + z1) * 0.5
    return arc(y0, z0, ym, zm, n // 2, -1) + arc(ym, zm, y1, z1, n // 2, 1)[1:]


def cornice_metal():
    """A walk-up's pressed sheet-metal cornice, one 1.0 m repeat: plain frieze, bed moulding, dentil course, a
    modillion bracket under a deep soffit, fascia and a big cyma crown. y = 0 is the roof line; it sits from
    0.95 m below it to 0.24 m above. Kept light (it runs round every walk-up in sight): the curves get a few
    facets each, the dentils only the faces you see from the street."""
    p = Piece("cornice_metal", 1.0)
    x0, x1 = -0.5, 0.5
    prof = [(-0.95, 0.0), (-0.95, 0.07), (-0.92, 0.09), (-0.48, 0.09)]
    prof += arc(-0.48, 0.09, -0.42, 0.15, 2, 1)[1:]
    prof += [(-0.30, 0.15), (-0.30, 0.56)]
    prof += [(-0.27, 0.58), (-0.12, 0.58)]
    prof += cyma_recta(-0.12, 0.58, 0.17, 0.74, 4)[1:]
    prof += [(0.24, 0.76), (0.24, 0.0)]
    p.profile(prof, x0, x1, TRIM, segs=1)
    # Dentils: 0.055 wide every 0.1 m (front and underside only: their sides are 8 cm of shadow).
    for k in range(10):
        c = x0 + 0.05 + k * 0.1
        p.box(c - 0.0275, c + 0.0275, -0.41, -0.31, 0.15, 0.23, TRIM, skip=("back", "top", "left", "right", "bottom"))
    # Modillion bracket: a scroll under the soffit, at the middle of the repeat.
    scroll = [(-0.30, 0.15), (-0.30, 0.54)]
    scroll += arc(-0.30, 0.54, -0.46, 0.30, 3, -1)[1:]
    scroll += arc(-0.46, 0.30, -0.64, 0.17, 2, 1)[1:]
    scroll += [(-0.68, 0.15)]
    scroll = scroll[::-1]
    p.profile(scroll, -0.06, 0.06, TRIM, caps=True)
    return p


def cornice_metal_end():
    """The big console at each end of a metal cornice, 0.36 m wide, down to 1.35 m below the roof line."""
    p = Piece("cornice_metal_end", 0.36)
    con = [(-1.35, 0.15), (-1.35, 0.22)]
    con += arc(-1.35, 0.22, -1.18, 0.26, 3, 1)[1:]
    con += arc(-1.18, 0.26, -0.70, 0.30, 4, -1)[1:]
    con += arc(-0.70, 0.30, -0.46, 0.56, 5, 1)[1:]
    con += [(-0.30, 0.58), (-0.30, 0.15)]
    p.profile(con, -0.15, 0.15, TRIM, caps=True)
    # Back plate and a rosette on the scroll's side.
    p.box(-0.18, 0.18, -1.4, -0.28, 0.09, 0.15, TRIM, skip=("back",))
    for sx in (-0.155, 0.155):
        p.cylinder((sx, -1.2, 0.22), (sx * 1.15, -1.2, 0.22), 0.06, TRIM, n=10)
    return p


def cornice_stone():
    """A limestone cornice, one 1.0 m repeat: three-band architrave, plain frieze, egg-and-dart bed moulding as
    blocks, dentils, a deep corona with a drip and a cyma recta crown."""
    p = Piece("cornice_stone", 1.0)
    prof = [(-1.05, 0.0), (-1.05, 0.05), (-0.95, 0.05), (-0.95, 0.075), (-0.85, 0.075), (-0.85, 0.1), (-0.76, 0.1)]
    prof += [(-0.72, 0.09), (-0.46, 0.09)]
    prof += arc(-0.46, 0.09, -0.38, 0.15, 2, 1)[1:]
    prof += [(-0.38, 0.15), (-0.27, 0.15), (-0.27, 0.46), (-0.29, 0.47), (-0.29, 0.49)]
    prof += [(-0.26, 0.5), (-0.08, 0.5)]
    prof += cyma_recta(-0.08, 0.5, 0.17, 0.64, 4)[1:]
    prof += [(0.24, 0.66), (0.24, 0.0)]
    p.profile(prof, -0.5, 0.5, TRIM, segs=1)
    for k in range(6):
        c = -0.5 + 0.0833 + k * 0.1667
        p.box(c - 0.045, c + 0.045, -0.37, -0.28, 0.15, 0.24, TRIM, skip=("back", "top", "left", "right"))
    return p


def coping():
    """Parapet coping stone, 1.0 m: sloped wash, drips both sides, a joint at the end."""
    p = Piece("coping", 1.0)
    prof = [(-0.02, -0.38), (0.105, -0.38), (0.125, -0.16), (0.105, 0.07), (-0.02, 0.07)]
    # Closed section (not against the wall): extrude as a loop.
    loop = prof + [prof[0]]
    for (y0, z0), (y1, z1) in zip(loop, loop[1:]):
        p.face([(-0.495, y0, z0), (0.495, y0, z0), (0.495, y1, z1), (-0.495, y1, z1)], TRIM, centre=(0.0, 0.03, -0.16))
    # Mortar joint faces.
    for x, s in ((-0.495, -1), (0.495, 1)):
        p.face([(x, y, z) for (y, z) in prof], TRIM, shade=0.7, out=(s, 0, 0))
    return p


def belt():
    """A belt (string) course, 1.0 m, round 2: 0.32 m of stone standing 14 cm proud: a weathered top so rain
    runs off, a fillet and a big roll, a drip groove under it, and a bed moulding back to the wall."""
    p = Piece("belt", 1.0)
    prof = [(-0.2, 0.0), (-0.2, 0.03)]
    prof += arc(-0.2, 0.03, -0.14, 0.08, 3, -1)[1:]         # the bed moulding (cavetto)
    prof += [(-0.14, 0.1), (-0.125, 0.1), (-0.125, 0.115)]   # drip: a little groove under the nose
    prof += arc(-0.125, 0.115, -0.03, 0.145, 3, 1)[1:]       # the roll
    prof += [(0.05, 0.145), (0.06, 0.14), (0.12, 0.05), (0.12, 0.0)]
    p.profile(prof, -0.5, 0.5, TRIM, segs=1)
    # Joints between the 1 m stones: a thin dark line down the face.
    p.box(-0.5, -0.494, -0.195, 0.115, 0.0, 0.142, TRIM, 0.55, skip=("back",))
    return p


def sill():
    """A lug sill for a 1.3 m opening: 0.1 m ears into the brick each side, sloped wash, drip groove."""
    w = 1.3
    p = Piece("sill", w + 0.2, cap=0.12)
    x0, x1 = -w / 2 - 0.1, w / 2 + 0.1
    prof = [(-0.13, 0.0), (-0.13, 0.075), (-0.11, 0.09), (0.0, 0.09), (0.03, 0.0)]
    p.profile(prof, x0, x1, TRIM, caps=True, segs=1)
    p.box(x0 + 0.02, x1 - 0.02, -0.135, -0.13, 0.03, 0.045, TRIM, shade=0.55, skip=("top", "back"))  # drip
    # The part inside the opening (it runs under the window frame): the sill's top back to the frame.
    p.face([(-w / 2, 0.0, -0.15), (w / 2, 0.0, -0.15), (w / 2, 0.0, 0.0), (-w / 2, 0.0, 0.0)], TRIM, out=(0, 1, 0))
    return p


def arch_brick(rings=2, w=1.3):
    """A segmental rowlock arch over a 1.3 m opening (rise 1/8 of the span), `rings` courses of bricks on edge,
    each brick its own block standing 12 mm proud of the wall, mortar between. y = 0 is the window head."""
    p = Piece("arch%d_%d" % (rings, round(w * 10)), w + 0.5, cap=0.0)
    span = w + 0.06
    rise = span / 8.0
    R = (span * span / 4 + rise * rise) / (2 * rise)
    cy = rise - R  # centre below the springing
    half = math.asin((span / 2) / R)
    rnd = random.Random(31 + rings * 10 + int(w * 10))
    depth = 0.105  # a brick on edge, header out: one ring = 0.105 m with its joint
    for ring in range(rings):
        r0, r1 = R + ring * depth + 0.004, R + (ring + 1) * depth - 0.004
        n = int(round(2 * half * (r0 + r1) / 2 / 0.075))
        for k in range(n):
            a0 = -half + 2 * half * k / n + 0.004 / r0
            a1 = -half + 2 * half * (k + 1) / n - 0.004 / r0
            shade = rnd.uniform(0.82, 1.12)
            pts = []
            for a, r in ((a0, r0), (a1, r0), (a1, r1), (a0, r1)):
                pts.append((r * math.sin(a), cy + r * math.cos(a)))
            # Front face, intrados/extrados and sides, 12 mm proud of the wall.
            front = [(x, y, 0.012) for (x, y) in pts]
            back = [(x, y, -0.02) for (x, y) in pts]
            mid = (sum(x for x, _ in pts) / 4, sum(y for _, y in pts) / 4, -0.004)
            p.face(front, BRICK, shade, out=(0, 0, 1))
            # The end bricks' outer faces show; the joints between bricks are 8 mm of shadow.
            for i in ([3] if k == 0 else []) + ([1] if k == n - 1 else []):
                j = (i + 1) % 4
                p.face([back[i], back[j], front[j], front[i]], BRICK, shade, centre=mid)
    # The soffit under the inner ring and the top of the outer one: one strip each, 6 facets.
    for ring_r, sign in ((R + 0.004, -1.0), (R + rings * depth - 0.004, 1.0)):
        m = 6
        for k in range(m):
            a0, a1 = -half + 2 * half * k / m, -half + 2 * half * (k + 1) / m
            pa = (ring_r * math.sin(a0), cy + ring_r * math.cos(a0))
            pb = (ring_r * math.sin(a1), cy + ring_r * math.cos(a1))
            am = (a0 + a1) / 2
            quad = [(pa[0], pa[1], -0.02), (pb[0], pb[1], -0.02), (pb[0], pb[1], 0.012), (pa[0], pa[1], 0.012)]
            p.face(quad, BRICK, 0.8, out=(sign * math.sin(am), sign * math.cos(am), 0.0))
    # Skewbacks (the angled stones/bricks the arch springs from) are the wall itself; a mortar line under the arch.
    return p


def lintel_keystone():
    """A flat stone lintel over a 1.3 m opening with 0.15 m ears, a projecting keystone in the middle."""
    w = 1.3
    p = Piece("lintel_keystone", w + 0.3, cap=0.15, centre_half=0.12)
    x0, x1 = -w / 2 - 0.15, w / 2 + 0.15
    prof = [(0.0, 0.0), (0.0, 0.035), (0.24, 0.035)]
    prof += arc(0.24, 0.035, 0.29, 0.06, 2, 1)[1:]
    prof += [(0.32, 0.06), (0.32, 0.0)]
    p.profile(prof, x0, x1, TRIM, caps=True, segs=2)
    # Keystone: wider at the top, standing proud.
    kb, kt = 0.09, 0.12
    front = [(-kb, -0.03, 0.08), (kb, -0.03, 0.08), (kt, 0.36, 0.08), (-kt, 0.36, 0.08)]
    back = [(x, y, 0.0) for (x, y, _) in front]
    p.face(front, TRIM, 1.02, out=(0, 0, 1))
    for i in range(4):
        j = (i + 1) % 4
        p.face([back[i], back[j], front[j], front[i]], TRIM, centre=(0.0, 0.17, 0.04))
    # Joint lines either side of the keystone, and the voussoir joints of a jack arch.
    for s in (-1, 1):
        for k, x in enumerate((0.2, 0.36, 0.52)):
            p.box(s * x - 0.004, s * x + 0.004, 0.0, 0.32, 0.035, 0.037, TRIM, shade=0.55, skip=("back",))
    return p


def window_cap():
    """An eared limestone window cap for a 1.3 m opening: frieze, a small cornice on top, consoles at the ends."""
    w = 1.3
    p = Piece("window_cap", w + 0.44, cap=0.22)
    x0, x1 = -w / 2 - 0.22, w / 2 + 0.22
    prof = [(0.0, 0.0), (0.0, 0.04), (0.2, 0.04)]
    prof += arc(0.2, 0.04, 0.26, 0.1, 3, 1)[1:]
    prof += [(0.27, 0.15), (0.33, 0.15)]
    prof += cyma_recta(0.33, 0.15, 0.42, 0.2, 6)[1:]
    prof += [(0.43, 0.2), (0.43, 0.0)]
    p.profile(prof, x0, x1, TRIM, caps=True, segs=2)
    # Little consoles at each end, under the cap.
    con = [(-0.22, 0.04), (-0.22, 0.07)]
    con += arc(-0.22, 0.07, -0.05, 0.1, 3, -1)[1:]
    con += arc(-0.05, 0.1, 0.0, 0.14, 2, 1)[1:]
    con += [(0.0, 0.04)]
    for s in (-1, 1):
        c = s * (w / 2 + 0.11)
        p.profile(con, c - 0.05, c + 0.05, TRIM, caps=True)
    return p


# ---- the fire escape: steel, painted black ---------------------------------------

FE_W, FE_D, FLOOR_H = 4.6, 1.2, 3.4


def fe_landing():
    """One landing, 4.6 m x 1.2 m, x from 0 to 4.6 (left end at 0), y = 0 its walking surface."""
    p = Piece("fe_landing", FE_W)
    # Frame: angle irons round the edge.
    for (a, b) in (((0, -0.03, 0.02), (FE_W, -0.03, 0.02)), ((0, -0.03, FE_D), (FE_W, -0.03, FE_D)),
                   ((0, -0.03, 0.02), (0, -0.03, FE_D)), ((FE_W, -0.03, 0.02), (FE_W, -0.03, FE_D))):
        p.bar(a, b, 0.05, 0.06, IRON)
    # Bar grating: flat bars on edge every 4 cm across, cross rods every 10 cm.
    z = 0.06
    while z < FE_D - 0.03:
        p.bar((0.02, -0.015, z), (FE_W - 0.02, -0.015, z), 0.006, 0.03, IRON)
        z += 0.06
    x = 0.1
    while x < FE_W:
        p.bar((x, -0.002, 0.03), (x, -0.002, FE_D - 0.02), 0.006, 0.006, IRON)
        x += 0.2
    # Railing: posts at the corners and every 1.15 m, top rail, mid rail, balusters every 11.5 cm.
    rail_y = 1.0
    for xx in [0.0, FE_W] + [FE_W * k / 4 for k in (1, 2, 3)]:
        p.bar((xx, 0.0, FE_D), (xx, rail_y, FE_D), 0.04, 0.04, IRON)
    for (xa, za, xb, zb) in ((0, FE_D, FE_W, FE_D), (0, 0.02, 0, FE_D), (FE_W, 0.02, FE_W, FE_D)):
        p.bar((xa, rail_y, za), (xb, rail_y, zb), 0.045, 0.012, IRON)  # flat top rail
        p.bar((xa, 0.45, za), (xb, 0.45, zb), 0.03, 0.008, IRON)
        p.bar((xa, 0.06, za), (xb, 0.06, zb), 0.03, 0.008, IRON)  # toe bar
    x = 0.115
    while x < FE_W - 0.05:
        p.bar((x, 0.06, FE_D), (x, rail_y, FE_D), 0.014, 0.014, IRON)
        x += 0.115
    for xx in (0.0, FE_W):
        zz = 0.13
        while zz < FE_D - 0.05:
            p.bar((xx, 0.06, zz), (xx, rail_y, zz), 0.014, 0.014, IRON)
            zz += 0.115
    # Knee braces back to the wall, with the anchor plates.
    for xx in (0.35, FE_W - 0.35):
        p.bar((xx, -0.06, FE_D - 0.15), (xx, -0.75, 0.0), 0.05, 0.012, IRON)
        p.box(xx - 0.08, xx + 0.08, -0.85, -0.6, 0.0, 0.015, IRON, skip=("back",))
        p.box(xx - 0.08, xx + 0.08, -0.1, 0.0, 0.0, 0.015, IRON, skip=("back",))
    return p


def fe_stair(right=True):
    """One flight up a floor (3.4 m): from the landing at y = 0 to the one above, climbing toward +x (right) or -x.
    Open stringers of channel, perforated treads, a handrail on the open side. Sits 0.25..0.85 m out from the wall."""
    p = Piece("fe_stair_r" if right else "fe_stair_l", FE_W)
    xa, xb = (0.5, FE_W - 1.3) if right else (FE_W - 0.5, 1.3)
    steps = 14
    for zs in (0.22, 0.86):
        p.bar((xa, -0.02, zs), (xb, FLOOR_H - 0.02, zs), 0.02, 0.16, IRON)  # stringer (channel web)
    for k in range(steps):
        t = (k + 0.5) / steps
        x = xa + (xb - xa) * t
        y = FLOOR_H * t
        d = (xb - xa) / steps
        p.box(x - abs(d) * 0.45, x + abs(d) * 0.45, y - 0.025, y, 0.23, 0.85, IRON, skip=())
        # Nosing angle on each tread.
        nx = x - abs(d) * 0.45 if right else x + abs(d) * 0.45
        p.bar((nx, y - 0.04, 0.23), (nx, y - 0.04, 0.85), 0.012, 0.05, IRON)
    # Handrail on the outer side, and its two posts.
    p.bar((xa, 0.95, 0.88), (xb, FLOOR_H + 0.95, 0.88), 0.04, 0.012, IRON)
    for t in (0.08, 0.5, 0.92):
        x, y = xa + (xb - xa) * t, FLOOR_H * t
        p.bar((x, y, 0.88), (x, y + 0.95, 0.88), 0.03, 0.03, IRON)
    return p


def fe_ladder():
    """The drop ladder under the lowest landing (counterweighted, hung 1.9 m), at x = 3.9 on the landing."""
    p = Piece("fe_ladder", 0.5)
    for s in (-0.22, 0.2):
        p.bar((s, -2.0, 0.92), (s, 0.0, 0.92), 0.05, 0.012, IRON)
    y = -1.85
    while y < 0.0:
        p.cylinder((-0.22, y, 0.92), (0.2, y, 0.92), 0.011, IRON, n=6, caps=False)
        y += 0.3
    # Guide hooks up to the railing, and the counterweight.
    p.bar((-0.24, 0.0, 0.92), (-0.24, 0.9, 1.2), 0.03, 0.03, IRON)
    p.box(0.18, 0.32, 0.25, 0.55, 1.05, 1.15, IRON)
    return p


# ================================================================ round 1 of the buildings rebuild (2027-01-01)
#
# Everything a walk-up's face is made of, modelled here so the game builds no wall, window or roof part itself
# (vvslov's rule: no assets made in game code). The game only picks, places and stretches these.
#
# Wall modules: x centred on the module (-W/2 .. W/2), y = 0 at the floor line, z = 0 the wall face, +z out.
# Stretching (FacadeKit.h): the opening and its trim (|x| <= centre_half) keep their size, the piers stretch.
# Glass is part GLASS: drawn with the room shader (uv 0..1 over each pane, its size in the extra values).

FLOOR, GROUND = 3.4, 4.2
REVEAL = 0.36  # round 2: a 13-inch walk-up wall's opening depth (the window sits 12 cm further back)
SET_BACK = 0.12


def wall_with_hole(p, W, H, hx0, hx1, hy0, hy1, part=BRICK, reveal=REVEAL, skip_bottom_reveal=False):
    """The wall face of a module with a rectangular hole, and the hole's reveals back to the frame."""
    x0, x1 = -W / 2, W / 2
    q = lambda a, b, c, d: p.face([a, b, c, d], part, out=(0, 0, 1))
    q((x0, 0, 0), (hx0, 0, 0), (hx0, H, 0), (x0, H, 0))
    q((hx1, 0, 0), (x1, 0, 0), (x1, H, 0), (hx1, H, 0))
    if hy0 > 1e-4:
        q((hx0, 0, 0), (hx1, 0, 0), (hx1, hy0, 0), (hx0, hy0, 0))
    if hy1 < H - 1e-4:
        q((hx0, hy1, 0), (hx1, hy1, 0), (hx1, H, 0), (hx0, H, 0))
    d = -reveal
    p.face([(hx0, hy0, 0), (hx0, hy1, 0), (hx0, hy1, d), (hx0, hy0, d)], part, 0.82, out=(1, 0, 0))
    p.face([(hx1, hy0, 0), (hx1, hy0, d), (hx1, hy1, d), (hx1, hy1, 0)], part, 0.82, out=(-1, 0, 0))
    p.face([(hx0, hy1, 0), (hx1, hy1, 0), (hx1, hy1, d), (hx0, hy1, d)], part, 0.7, out=(0, -1, 0))
    if not skip_bottom_reveal:
        p.face([(hx0, hy0, 0), (hx1, hy0, 0), (hx1, hy0, d), (hx0, hy0, d)], part, 0.9, out=(0, 1, 0))
    # The room side of the wall (AO only): what the glass is seen against.
    p.face([(hx0 - 0.3, hy0 - 0.3, d - 0.02), (hx1 + 0.3, hy0 - 0.3, d - 0.02), (hx1 + 0.3, hy1 + 0.3, d - 0.02),
            (hx0 - 0.3, hy1 + 0.3, d - 0.02)], OCCLUDER, out=(0, 0, 1))


def frame_box(p, x0, x1, y0, y1, z0, z1, part=FRAME, shade=1.0):
    """A frame member: front, the two long edges you see; back and ends hidden."""
    p.box(x0, x1, y0, y1, z0, z1, part, shade, skip=("back",))


def sash(p, x0, x1, y0, y1, zf, depth, top_rail, bottom_rail, stile, lites=(1, 1), bar=0.022, meet=None):
    """A wooden sash: stiles, rails, muntins (lites = columns, rows), its glass set 12 mm behind the face."""
    zb = zf - depth
    frame_box(p, x0, x0 + stile, y0, y1, zb, zf)
    frame_box(p, x1 - stile, x1, y0, y1, zb, zf)
    frame_box(p, x0 + stile, x1 - stile, y1 - top_rail, y1, zb, zf)
    frame_box(p, x0 + stile, x1 - stile, y0, y0 + bottom_rail, zb, zf)
    gx0, gx1, gy0, gy1 = x0 + stile, x1 - stile, y0 + bottom_rail, y1 - top_rail
    cols, rows = lites
    for c in range(1, cols):
        x = gx0 + (gx1 - gx0) * c / cols
        frame_box(p, x - bar / 2, x + bar / 2, gy0, gy1, zf - depth * 0.7, zf - 0.004)
    for r in range(1, rows):
        y = gy0 + (gy1 - gy0) * r / rows
        frame_box(p, gx0, gx1, y - bar / 2, y + bar / 2, zf - depth * 0.7, zf - 0.004)
    p.pane(gx0, gx1, gy0, gy1, zf - 0.025)
    return gx0, gx1, gy0, gy1


def double_hung(p, ow, oh, lites=(1, 1), horns=False):
    """A double-hung window filling a ow x oh opening whose sill is y = 0: brick mould, blind stop, jambs, the
    upper sash outside the lower one, meeting rails, sash lock and lifts, a parting bead."""
    hx0, hx1 = -ow / 2, ow / 2
    # Outside casing (brick mould) standing in the reveal, and the jamb linings behind.
    fz = -0.09
    frame_box(p, hx0, hx0 + 0.045, 0, oh, fz - 0.03, fz)
    frame_box(p, hx1 - 0.045, hx1, 0, oh, fz - 0.03, fz)
    frame_box(p, hx0, hx1, oh - 0.055, oh, fz - 0.03, fz)
    # Subsill (the frame's own sloped sill) in front of the lower sash.
    p.face([(hx0, 0.0, fz + 0.01), (hx1, 0.0, fz + 0.01), (hx1, 0.03, fz - 0.07), (hx0, 0.03, fz - 0.07)], FRAME, 0.95,
           out=(0, 1, 0.3))
    ix0, ix1 = hx0 + 0.045, hx1 - 0.045
    mid = oh * 0.515
    # Upper sash (outer track), lower sash (inner track, overlapping at the meeting rail).
    sash(p, ix0, ix1, mid - 0.02, oh - 0.055, -0.125, 0.04, 0.055, 0.035, 0.05, lites)
    sash(p, ix0, ix1, 0.03, mid + 0.02, -0.168, 0.04, 0.04, 0.085, 0.05, lites)
    if horns:  # the little horns under the upper sash's stiles (older windows)
        for x in (ix0 + 0.025, ix1 - 0.025):
            frame_box(p, x - 0.025, x + 0.025, mid - 0.09, mid - 0.02, -0.165, -0.125, shade=0.95)
    # Parting bead between the tracks, blind stop strips.
    for x in (ix0, ix1 - 0.012):
        frame_box(p, x, x + 0.012, 0.03, oh - 0.055, -0.128 - 0.015, -0.128, shade=0.9)
    # Sash lock on the meeting rails, two lifts on the lower sash's bottom rail.
    p.box(-0.035, 0.035, mid, mid + 0.018, -0.168, -0.15, GALV, 1.05, skip=("back",))
    for x in (ix0 + (ix1 - ix0) * 0.22, ix1 - (ix1 - ix0) * 0.22):
        p.box(x - 0.03, x + 0.03, 0.07, 0.09, -0.168, -0.152, GALV, 1.05, skip=("back",))


def chicago(p, ow, oh):
    """The Chicago window: a wide fixed light between two narrow double-hung sashes, in one frame with mullions."""
    side = 0.62
    hx0, hx1 = -ow / 2, ow / 2
    fz = -0.09
    frame_box(p, hx0, hx0 + 0.05, 0, oh, fz - 0.03, fz)
    frame_box(p, hx1 - 0.05, hx1, 0, oh, fz - 0.03, fz)
    frame_box(p, hx0, hx1, oh - 0.06, oh, fz - 0.03, fz)
    p.face([(hx0, 0.0, fz + 0.01), (hx1, 0.0, fz + 0.01), (hx1, 0.03, fz - 0.07), (hx0, 0.03, fz - 0.07)], FRAME, 0.95,
           out=(0, 1, 0.3))
    m0, m1 = hx0 + 0.05 + side, hx1 - 0.05 - side
    for m in (m0, m1):  # the mullions
        frame_box(p, m - 0.06, m + 0.06, 0.0, oh - 0.06, fz - 0.05, fz + 0.005)
    # Centre light: a fixed sash with a deep bottom rail.
    sash(p, m0 + 0.06, m1 - 0.06, 0.03, oh - 0.06, -0.15, 0.05, 0.06, 0.1, 0.06)
    for (a, b) in ((hx0 + 0.05, m0 - 0.06), (m1 + 0.06, hx1 - 0.05)):
        mid = oh * 0.515
        sash(p, a, b, mid - 0.02, oh - 0.06, -0.125, 0.04, 0.05, 0.035, 0.045)
        sash(p, a, b, 0.03, mid + 0.02, -0.168, 0.04, 0.04, 0.08, 0.045)
        p.box((a + b) / 2 - 0.03, (a + b) / 2 + 0.03, mid, mid + 0.018, -0.168, -0.15, GALV, 1.05, skip=("back",))


def steel_sash(p, ow, oh, cols=6, rows=6):
    """An industrial steel window: T-bar grid, a hopper vent in the middle tipped out, putty lines."""
    hx0, hx1 = -ow / 2, ow / 2
    fz = -0.11
    frame_box(p, hx0, hx1, 0, 0.05, fz - 0.03, fz, IRON)
    frame_box(p, hx0, hx1, oh - 0.05, oh, fz - 0.03, fz, IRON)
    frame_box(p, hx0, hx0 + 0.05, 0, oh, fz - 0.03, fz, IRON)
    frame_box(p, hx1 - 0.05, hx1, 0, oh, fz - 0.03, fz, IRON)
    gx0, gx1, gy0, gy1 = hx0 + 0.05, hx1 - 0.05, 0.05, oh - 0.05
    vc0, vc1 = cols // 2 - 1, cols // 2 + 1  # the vent: middle two columns
    vr0, vr1 = rows // 2 - 1, rows // 2 + 1
    cw, rh = (gx1 - gx0) / cols, (gy1 - gy0) / rows
    for c in range(1, cols):
        x = gx0 + cw * c
        frame_box(p, x - 0.012, x + 0.012, gy0, gy1, fz - 0.035, fz - 0.002, IRON)
    for r in range(1, rows):
        y = gy0 + rh * r
        frame_box(p, gx0, gx1, y - 0.012, y + 0.012, fz - 0.035, fz - 0.002, IRON)
    # Glass in four panes round the vent (as one each side), the vent's own glass tipped out at its bottom.
    vx0, vx1, vy0, vy1 = gx0 + cw * vc0, gx0 + cw * vc1, gy0 + rh * vr0, gy0 + rh * vr1
    zg = fz - 0.03
    p.pane(gx0, gx1, vy1, gy1, zg)
    p.pane(gx0, gx1, gy0, vy0, zg)
    p.pane(gx0, vx0, vy0, vy1, zg)
    p.pane(vx1, gx1, vy0, vy1, zg)
    tilt = 0.16  # the vent's bottom swung 16 cm into the room: a hopper opens inward
    p.face([(vx0, vy0, zg - tilt), (vx1, vy0, zg - tilt), (vx1, vy1, zg), (vx0, vy1, zg)], GLASS, out=(0, 0.3, 1),
           uvs=[(0, 1), (1, 1), (1, 0), (0, 0)], extra=((vx1 - vx0) / 4.0, (vy1 - vy0) / 4.0))
    p.bar((vx0, vy0, zg - tilt), (vx1, vy0, zg - tilt), 0.03, 0.03, IRON)
    for x in (vx0, vx1):
        p.bar((x, vy0, zg - tilt), (x, vy1, zg), 0.025, 0.025, IRON)
        p.face([(x, vy0, zg), (x, vy1, zg), (x, vy0, zg - tilt)], DARK, 0.6, out=((1 if x == vx0 else -1), 0, 0))


def window_ac(p, cx, y, zf):
    """A window air conditioner in the lower sash: cabinet, front grille with louvres, side vents, a bracket."""
    w, h = 0.62, 0.38
    x0, x1 = cx - w / 2, cx + w / 2
    out = 0.3
    p.box(x0, x1, y, y + h, zf - 0.3, zf + out, GALV, 0.98, skip=("back",))
    for k in range(9):  # front louvres
        yy = y + 0.05 + k * 0.034
        p.box(x0 + 0.03, x1 - 0.2, yy, yy + 0.012, zf + out, zf + out + 0.012, GALV, 0.9, skip=("back", "left", "right"))
    p.box(x1 - 0.18, x1 - 0.03, y + 0.24, y + 0.34, zf + out, zf + out + 0.006, DARK, 0.7, skip=("back",))  # controls
    for k in range(6):  # side slots
        zz = zf + 0.02 + k * 0.045
        for xx, s in ((x0 - 0.002, -1), (x1 + 0.002, 1)):
            p.face([(xx, y + 0.08, zz), (xx, y + 0.08, zz + 0.02), (xx, y + 0.3, zz + 0.02), (xx, y + 0.3, zz)], DARK, 0.5,
                   out=(s, 0, 0))
    # Accordion side curtains filling the sash either side, and the bracket under it back to the wall.
    p.bar((cx, y - 0.02, zf + out - 0.04), (cx, y - 0.45, 0.0), 0.03, 0.015, IRON)


def bay(name, W, H, ow, oh, sill, head, kind="dh", lites=(1, 1), ac=False, horns=False):
    """One bay of wall, one window: the wall with its opening, reveals, window, sill and head trim."""
    centre = ow / 2 + (0.36 if head.startswith("arch") else 0.24)
    p = Piece(name, W, centre_half=centre, design_height=H)
    hx0, hx1 = -ow / 2, ow / 2
    wall_with_hole(p, W, H, hx0, hx1, sill, sill + oh, skip_bottom_reveal=True)
    inner = Piece("tmp")
    if kind == "dh":
        double_hung(inner, ow, oh, lites, horns)
    elif kind == "chicago":
        chicago(inner, ow, oh)
    else:
        steel_sash(inner, ow, oh)
    p.absorb(inner, 0, sill, -SET_BACK)
    # Sill: the stone lug sill sized to the opening (its ears run into the brick).
    sl = Piece("tmp")
    prof = [(-0.13, 0.0), (-0.13, 0.075), (-0.11, 0.09), (0.0, 0.09), (0.03, 0.0)]
    sl.profile(prof, hx0 - 0.1, hx1 + 0.1, TRIM, caps=True)
    sl.box(hx0 - 0.08, hx1 + 0.08, -0.135, -0.13, 0.03, 0.045, TRIM, shade=0.55, skip=("top", "back"))
    sl.face([(hx0, 0.0, -REVEAL), (hx1, 0.0, -REVEAL), (hx1, 0.0, 0.0), (hx0, 0.0, 0.0)], TRIM, 0.85, out=(0, 1, 0))
    if kind != "steel":
        p.absorb(sl, 0, sill, 0)
    else:  # factories: a sloped brick sill, rowlock course
        rl = Piece("tmp")
        for k in range(int(ow / 0.1) + 2):
            x = hx0 - 0.05 + k * 0.1
            rl.box(x + 0.004, min(x + 0.096, hx1 + 0.05), -0.11, 0.0, 0.0, 0.05, BRICK, random.Random(k).uniform(0.85, 1.1),
                   skip=("back", "bottom"))
        p.absorb(rl, 0, sill, 0)
    top = sill + oh
    if head.startswith("arch"):
        rings = 3 if head == "arch3" else 2
        p.absorb(arch_brick(rings, ow), 0, top, 0)
    elif head == "lintel":
        p.absorb(lintel_keystone_w(ow), 0, top, 0)
    elif head == "cap":
        p.absorb(window_cap_w(ow), 0, top, 0)
    elif head == "soldier":  # a soldier course of bricks on end over a steel lintel
        sc = Piece("tmp")
        n = int(round((ow + 0.2) / 0.095))
        for k in range(n):
            x = -(ow + 0.2) / 2 + k * (ow + 0.2) / n
            sc.box(x + 0.004, x + (ow + 0.2) / n - 0.004, 0.0, 0.215, 0.0, 0.01, BRICK,
                   random.Random(100 + k).uniform(0.85, 1.12), skip=("back",))
        sc.box(hx0 - 0.02, hx1 + 0.02, -0.012, 0.0, -REVEAL, 0.0, IRON, 0.6, skip=("top",))
        p.absorb(sc, 0, top, 0)
    if ac:
        a = Piece("tmp")
        window_ac(a, -ow * 0.18, sill + 0.09, -0.168)
        p.absorb(a, 0, 0, -SET_BACK)
    return p


def lintel_keystone_w(w):
    p = lintel_keystone()
    # lintel_keystone() is for 1.3 m: move its ends out for this opening (the keystone stays).
    d = (w - 1.3) / 2
    for v in p.bm.verts:
        if v.co.x > 0.13:
            v.co.x += d
        elif v.co.x < -0.13:
            v.co.x -= d
    return p


def window_cap_w(w):
    p = window_cap()
    d = (w - 1.3) / 2
    for v in p.bm.verts:
        if v.co.x > 0.01:
            v.co.x += d
        elif v.co.x < -0.01:
            v.co.x -= d
    return p


def plain_wall(name, W, H, corbel=False):
    p = Piece(name, W, design_height=H)
    p.face([(-W / 2, 0, 0), (W / 2, 0, 0), (W / 2, H, 0), (-W / 2, H, 0)], BRICK, out=(0, 0, 1))
    if corbel:  # a corbel table under the cornice: stepped brick courses, dentil bricks
        for k, out in enumerate((0.03, 0.06, 0.09)):
            y = H - 0.08 * (k + 1)
            p.box(-W / 2, W / 2, y, y + 0.075, 0.0, out, BRICK, 0.95 - 0.04 * k, skip=("back", "left", "right"))
        for k in range(int(W / 0.2)):
            x = -W / 2 + 0.1 + k * 0.2
            p.box(x - 0.05, x + 0.05, H - 0.42, H - 0.33, 0.0, 0.06, BRICK, random.Random(7 * k).uniform(0.85, 1.1),
                  skip=("back",))
    return p


def parapet(W=3.0, H=0.9):
    """A parapet run: the outside face, the roof side, and the back of the cornice's sheet metal hidden."""
    p = Piece("parapet", W, design_height=H)
    p.face([(-W / 2, 0, 0), (W / 2, 0, 0), (W / 2, H, 0), (-W / 2, H, 0)], BRICK, out=(0, 0, 1))
    p.face([(W / 2, 0, -0.33), (-W / 2, 0, -0.33), (-W / 2, H, -0.33), (W / 2, H, -0.33)], BRICK, 0.9, out=(0, 0, -1))
    # Counterflashing on the roof side, the membrane turned up the parapet.
    p.face([(W / 2, 0, -0.335), (-W / 2, 0, -0.335), (-W / 2, 0.3, -0.335), (W / 2, 0.3, -0.335)], DARK, 0.9, out=(0, 0, -1))
    p.box(-W / 2, W / 2, 0.29, 0.33, -0.36, -0.33, GALV, 0.9, skip=("left", "right"))
    return p


# ---- storefronts (round 2): laid as piers, display bays and an entry bay, 4.2 m tall ---------------------------
#
# A Chicago commercial front of the 1890s-1920s, as the trade built it: a stone plinth, a panelled timber stall
# riser (bulkhead) with a bronze kick plate, a weathered stall board the glass stands on, plate glass 22 cm back
# in moulded frames, a transom bar with a drip, transom lights divided by glazing bars, then the fascia (the
# signboard, in the shop's own colour, between mouldings), the shopfront cornice and its lead top. Piers are
# panelled pilasters with a console bracket closing each end of the fascia.

GZ = -0.22             # the plate glass, behind the wall face
STALL = 0.7            # top of the stall board
TR0, TR1 = 2.62, 2.78  # transom bar
HEAD = 3.08            # head of the frame
FA0, FA1 = 3.14, 3.7   # the fascia (signboard)
CO1 = 3.94             # top of the shopfront cornice
SB0, SB1 = FA0, FA1    # (the sign's band, for the game)


def vprofile(p, pts, y0, y1, part, shade=1.0):
    """Extrudes a profile of (x, z) points up from y0 to y1 (a mullion, a jamb). Faces point out of the profile
    (the points go round it clockwise seen from above, +z out)."""
    for (xa, za), (xb, zb) in zip(pts, pts[1:]):
        if abs(xa - xb) < 1e-6 and abs(za - zb) < 1e-6:
            continue
        p.face([(xa, y0, za), (xb, y0, zb), (xb, y1, zb), (xa, y1, za)], part, shade,
               out=(-(zb - za), 0, xb - xa))


def mullion_half(p, x, side, y0, y1, part=FRAME):
    """Half a moulded mullion at x (the next module has the other half): a 6 cm face proud of the wall line,
    an ovolo stop bead down to the glass. side = +1: the half to the right of x."""
    s = side
    pts = [(x, 0.03), (x + s * 0.03, 0.03)] + [(x + s * (0.03 + 0.02 * (1 - math.cos(t * math.pi / 2))), 0.03 - 0.03 * math.sin(t * math.pi / 2))
                                                for t in (0.33, 0.66, 1.0)]
    pts += [(x + s * 0.05, -0.12), (x + s * 0.065, -0.14), (x + s * 0.065, GZ + 0.01), (x + s * 0.08, GZ + 0.01), (x + s * 0.08, GZ)]
    if s < 0:
        pts = pts[::-1]
    vprofile(p, pts, y0, y1, part)


def bulkhead(p, x0, x1, top=STALL - 0.08, kick=True):
    """Plinth, panelled stall riser with a kick plate, between x0 and x1."""
    p.box(x0, x1, 0.0, 0.14, -0.02, 0.07, TRIM, 0.9, skip=("back", "left", "right"))           # stone plinth
    p.face([(x0, 0.14, 0.07), (x1, 0.14, 0.07), (x1, 0.16, 0.04), (x0, 0.16, 0.04)], TRIM, 0.95, out=(0, 1, 0.6))
    z = 0.03
    p.face([(x0, 0.16, 0.04), (x1, 0.16, 0.04), (x1, 0.16, z), (x0, 0.16, z)], TRIM, 0.9, out=(0, 1, 0))
    # Frame: bottom rail, top rail, stiles; recessed panel; raised field with bevelled edges.
    rail, stile = 0.09, 0.09
    frame_box(p, x0, x1, 0.16, 0.16 + rail, z - 0.03, z)
    frame_box(p, x0, x1, top - rail, top, z - 0.03, z)
    frame_box(p, x0, x0 + stile, 0.16 + rail, top - rail, z - 0.03, z)
    frame_box(p, x1 - stile, x1, 0.16 + rail, top - rail, z - 0.03, z)
    px0, px1, py0, py1 = x0 + stile, x1 - stile, 0.16 + rail, top - rail
    zr = z - 0.025
    p.face([(px0, py0, zr), (px1, py0, zr), (px1, py1, zr), (px0, py1, zr)], FRAME, 0.8, out=(0, 0, 1))
    b = 0.035  # the field's bevel
    zf = zr + 0.016
    fx0, fx1, fy0, fy1 = px0 + 0.02, px1 - 0.02, py0 + 0.02, py1 - 0.02
    p.face([(fx0 + b, fy0 + b, zf), (fx1 - b, fy0 + b, zf), (fx1 - b, fy1 - b, zf), (fx0 + b, fy1 - b, zf)], FRAME, 1.05,
           out=(0, 0, 1))
    for q in (((fx0, fy0), (fx1, fy0), (fx1 - b, fy0 + b), (fx0 + b, fy0 + b)),
              ((fx1, fy0), (fx1, fy1), (fx1 - b, fy1 - b), (fx1 - b, fy0 + b)),
              ((fx1, fy1), (fx0, fy1), (fx0 + b, fy1 - b), (fx1 - b, fy1 - b)),
              ((fx0, fy1), (fx0, fy0), (fx0 + b, fy0 + b), (fx0 + b, fy1 - b))):
        (ax, ay), (bx, by), (cx, cy), (dx, dy) = q
        p.face([(ax, ay, zr), (bx, by, zr), (cx, cy, zf), (dx, dy, zf)], FRAME, 0.95, out=(0, 0, 1))
    if kick:  # a brass kick plate over the bottom rail, with its screws
        p.box(x0 + 0.01, x1 - 0.01, 0.17, 0.33, z, z + 0.004, GALV, 1.15, skip=("back",))
    # The stall board: weathered top (the glass stands on it), a drip under its nose.
    p.face([(x0, top, z), (x1, top, z), (x1, top + 0.02, 0.09), (x0, top + 0.02, 0.09)], FRAME, 0.9, out=(0, -1, 0))
    p.face([(x0, top + 0.02, 0.09), (x1, top + 0.02, 0.09), (x1, top + 0.08, 0.09), (x0, top + 0.08, 0.09)], FRAME, 1.0,
           out=(0, 0, 1))
    p.face([(x0, top + 0.08, 0.09), (x1, top + 0.08, 0.09), (x1, top + 0.1, GZ), (x0, top + 0.1, GZ)], FRAME, 1.02,
           out=(0, 1, 0.2))


def transom(p, x0, x1, lights):
    """The transom bar with its drip, the transom lights divided by glazing bars, the frame's head."""
    prof = [(TR0, GZ), (TR0, 0.0), (TR0 + 0.02, 0.05), (TR0 + 0.05, 0.06), (TR0 + 0.1, 0.04), (TR1, 0.0), (TR1, GZ)]
    p.profile(prof, x0, x1, FRAME)
    p.pane(x0, x1, TR1, HEAD, GZ + 0.005, shade=0.92)
    n = max(2, lights)
    for k in range(1, n):
        x = x0 + (x1 - x0) * k / n
        p.box(x - 0.016, x + 0.016, TR1, HEAD, GZ + 0.005, GZ + 0.06, FRAME, 1.0, skip=("back",))
    p.box(x0, x1, TR1 + (HEAD - TR1) * 0.62 - 0.014, TR1 + (HEAD - TR1) * 0.62 + 0.014, GZ + 0.005, GZ + 0.05, FRAME, 1.0,
          skip=("back",))
    # The head of the frame: a moulded member back to the wall under the fascia.
    p.profile([(HEAD, GZ), (HEAD, 0.0), (HEAD + 0.02, 0.04), (FA0, 0.04), (FA0, 0.0)], x0, x1, FRAME)


def fascia(p, x0, x1):
    """The signboard between its mouldings, the shopfront cornice, a lead top, brick to the floor line."""
    # Bed moulding under the board, the board (the shop's colour), a bolection moulding round its top.
    p.profile([(FA0, 0.04), (FA0, 0.09), (FA0 + 0.03, 0.12), (FA0 + 0.06, 0.12), (FA0 + 0.06, 0.1)], x0, x1, FRAME)
    p.face([(x0, FA0 + 0.06, 0.1), (x1, FA0 + 0.06, 0.1), (x1, FA1 - 0.06, 0.1), (x0, FA1 - 0.06, 0.1)], SIGNBOARD, 1.0,
           out=(0, 0, 1))
    p.profile([(FA1 - 0.06, 0.1), (FA1 - 0.06, 0.13), (FA1 - 0.03, 0.15), (FA1, 0.15)], x0, x1, FRAME)
    # Cornice: fillet, cavetto, corona with a drip, cyma crown, the lead flashing on top falling back to the wall.
    prof = [(FA1, 0.15), (FA1 + 0.02, 0.15)] + arc(FA1 + 0.02, 0.15, FA1 + 0.08, 0.24, 3, -1)[1:]
    prof += [(FA1 + 0.1, 0.24), (FA1 + 0.1, 0.33), (FA1 + 0.12, 0.33)] + cyma_recta(FA1 + 0.12, 0.33, CO1 - 0.02, 0.4, 4)[1:]
    prof += [(CO1, 0.4)]
    p.profile(prof, x0, x1, FRAME)
    p.face([(x0, CO1, 0.4), (x1, CO1, 0.4), (x1, CO1 + 0.03, 0.0), (x0, CO1 + 0.03, 0.0)], DARK, 0.85, out=(0, 1, 0.1))
    p.face([(x0, CO1 + 0.03, 0), (x1, CO1 + 0.03, 0), (x1, GROUND, 0), (x0, GROUND, 0)], BRICK, out=(0, 0, 1))


def sf_display(W=2.4):
    """A display bay: plinth, panelled stall riser with a kick plate, stall board, plate glass between moulded
    mullion halves, a transom bar with a drip, glazing-barred transom lights, the fascia and cornice."""
    p = Piece("sf_display", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    bulkhead(p, x0, x1)
    p.pane(x0 + 0.08, x1 - 0.08, STALL + 0.02, TR0, GZ)
    mullion_half(p, x0, 1, STALL + 0.02, TR0)
    mullion_half(p, x1, -1, STALL + 0.02, TR0)
    transom(p, x0, x1, max(2, int(round(W / 0.6))))
    # A brass rail for the display inside, and a shallow glass shelf (AO only: the room shader draws the room).
    p.face([(x0 + 0.1, 0.0, GZ - 0.9), (x1 - 0.1, 0.0, GZ - 0.9), (x1 - 0.1, TR0, GZ - 0.9), (x0 + 0.1, TR0, GZ - 0.9)],
           OCCLUDER, out=(0, 0, 1))
    fascia(p, x0, x1)
    return p


def sf_pier(W=0.5):
    """A panelled pilaster between shop fronts: plinth block, a sunk panel in the shaft, a moulded capital, then a
    scrolled console bracket closing the fascia, the cornice running over it."""
    p = Piece("sf_pier", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    pz = 0.16
    p.box(x0 - 0.02, x1 + 0.02, 0.0, 0.55, 0.0, pz + 0.04, TRIM, 0.95, skip=("back",))          # plinth block
    p.face([(x0 - 0.02, 0.55, pz + 0.04), (x1 + 0.02, 0.55, pz + 0.04), (x1, 0.6, pz), (x0, 0.6, pz)], TRIM, 1.0,
           out=(0, 1, 0.5))
    p.box(x0, x1, 0.6, HEAD - 0.12, 0.0, pz, FRAME, 1.0, skip=("back", "top", "bottom"))          # shaft
    # The sunk panel with a bead round it.
    a, b, c, d = x0 + 0.08, x1 - 0.08, 0.8, HEAD - 0.35
    p.box(a, b, c, d, pz - 0.02, pz + 0.0005, FRAME, 0.78, skip=("back",))
    for (u0, u1, v0, v1) in ((a - 0.015, b + 0.015, c - 0.015, c), (a - 0.015, b + 0.015, d, d + 0.015),
                             (a - 0.015, a, c, d), (b, b + 0.015, c, d)):
        p.box(u0, u1, v0, v1, pz, pz + 0.012, FRAME, 1.05, skip=("back",))
    # Capital: astragal, neck, abacus.
    cap = [(HEAD - 0.12, pz), (HEAD - 0.12, pz + 0.015)] + arc(HEAD - 0.12, pz + 0.015, HEAD - 0.09, pz + 0.025, 2, 1)[1:]
    cap += [(HEAD - 0.06, pz + 0.025), (HEAD - 0.06, pz + 0.05), (FA0, pz + 0.06), (FA0, 0.0)]
    cp = Piece("tmp")
    cp.profile([(HEAD - 0.12, 0.0)] + cap, x0 - 0.01, x1 + 0.01, FRAME, caps=True)
    p.absorb(cp)
    # Console bracket: a scroll in profile, 0.32 wide, growing out to carry the cornice.
    cw = min(0.34, W - 0.08)
    prof = [(FA0, 0.0), (FA0, 0.1)]
    for k in range(1, 7):
        t = k / 6
        prof.append((FA0 + (FA1 - FA0) * t, 0.1 + 0.2 * (t ** 1.6) + 0.025 * math.sin(t * math.pi * 2)))
    prof += [(FA1 + 0.1, 0.34), (FA1 + 0.1, 0.0)]
    br = Piece("tmp")
    br.profile(prof, -cw / 2, cw / 2, FRAME, caps=True)
    p.absorb(br)
    # The cornice runs on over the pier (and the fascia's board line behind the console).
    fascia(p, x0, x1)
    return p


def sf_entry(W=1.8, depth=1.25):
    """The recessed entry: a mosaic floor with a border and the shop's number, glass side returns over panelled
    risers, a door with glazing bars, kick plate and push bar at the back, the transom and fascia running over."""
    p = Piece("sf_entry", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    d = -depth
    # Floor: a border of dark tile round a pale field of mosaic (squares, so it reads), a marble step at the front.
    p.box(x0, x1, 0.0, 0.03, -0.02, 0.07, TRIM, 1.0, skip=("back", "bottom"))
    p.face([(x0, 0.012, -0.02), (x1, 0.012, -0.02), (x1, 0.012, d), (x0, 0.012, d)], TRIM, 0.62, out=(0, 1, 0))
    for i in range(int(W / 0.2)):
        for j in range(int(depth / 0.2)):
            xa, za = x0 + 0.12 + i * 0.2, -0.1 - j * 0.2
            if xa + 0.16 > x1 - 0.1 or za - 0.16 < d + 0.08:
                continue
            p.box(xa, xa + 0.18, 0.012, 0.014, za - 0.18, za, TRIM, 1.0 + 0.1 * ((i + j) % 2), skip=("bottom",))
    # Side returns: riser and glass, both sides, with corner posts at the front and at the door line.
    for sx, nx in ((x0, 1), (x1, -1)):
        p.face([(sx, 0.0, GZ), (sx, STALL, GZ), (sx, STALL, d), (sx, 0.0, d)], FRAME, 0.9, out=(nx, 0, 0))
        p.box(sx - 0.02 * nx, sx + 0.03 * nx, 0.16, 0.33, d + 0.02, GZ - 0.02, GALV, 1.1)   # kick plate on the riser
        p.box(sx, sx + 0.04 * nx, STALL - 0.04, STALL + 0.02, d, GZ, FRAME, 1.0)          # its board
        p.face([(sx, STALL + 0.02, GZ), (sx, STALL + 0.02, d), (sx, TR0, d), (sx, TR0, GZ)], GLASS, 1.0, out=(nx, 0, 0),
               uvs=[(0, 1), (1, 1), (1, 0), (0, 0)], extra=(depth / 4.0, (TR0 - STALL) / 4.0))
        for zz in (GZ, d + 0.03):
            p.box(sx - 0.035, sx + 0.035, 0.0, HEAD, zz - 0.035, zz + 0.035, FRAME, 0.95)
        p.box(sx - 0.02, sx + 0.02, TR0, TR0 + 0.1, d, GZ, FRAME, 0.9)
        p.face([(sx, TR0 + 0.1, GZ), (sx, HEAD, GZ), (sx, HEAD, d), (sx, TR0 + 0.1, d)], FRAME, 0.7, out=(nx, 0, 0))
    # Front: the plinth returns, the transom over the recess, the ceiling (beaded boards).
    p.face([(x0, HEAD, GZ), (x0, HEAD, d), (x1, HEAD, d), (x1, HEAD, GZ)], FRAME, 0.6, out=(0, -1, 0))
    for k in range(1, int(depth / 0.1)):
        z = GZ - k * 0.1
        if z > d:
            p.box(x0, x1, HEAD - 0.006, HEAD, z - 0.006, z, FRAME, 0.5, skip=("top",))
    transom(p, x0, x1, 3)
    # The door: frame, leaf (rails, stiles, two glazing bars), a transom light over, kick plate, push bar, hinges.
    dw, dh = 0.92, 2.2
    a, b = -dw / 2, dw / 2
    frame_box(p, x0, a - 0.04, 0.0, TR0, d - 0.05, d, FRAME, 0.92)
    frame_box(p, b + 0.04, x1, 0.0, TR0, d - 0.05, d, FRAME, 0.92)
    frame_box(p, a - 0.07, a - 0.02, 0.0, dh + 0.06, d - 0.02, d + 0.03, FRAME)
    frame_box(p, b + 0.02, b + 0.07, 0.0, dh + 0.06, d - 0.02, d + 0.03, FRAME)
    frame_box(p, a - 0.07, b + 0.07, dh + 0.06, dh + 0.14, d - 0.02, d + 0.03, FRAME)
    p.pane(a - 0.02, b + 0.02, dh + 0.14, TR0, d - 0.03)
    gx0, gx1, gy0, gy1 = sash(p, a, b, 0.0, dh, d - 0.005, 0.05, 0.13, 0.36, 0.12, lites=(1, 3), bar=0.03)
    p.box(a + 0.02, b - 0.02, 0.03, 0.3, d - 0.005, d + 0.001, GALV, 1.15, skip=("back",))   # kick plate
    p.bar((a + 0.16, 1.05, d + 0.07), (b - 0.16, 1.05, d + 0.07), 0.028, 0.028, GALV)
    for x in (a + 0.19, b - 0.19):
        p.bar((x, 1.05, d + 0.07), (x, 1.05, d - 0.005), 0.02, 0.02, GALV)
    for y in (0.25, 1.1, 1.95):
        p.box(a - 0.025, a - 0.005, y, y + 0.1, d - 0.005, d + 0.02, GALV, 1.0)
    p.box(b - 0.09, b - 0.05, 1.25, 1.33, d - 0.005, d + 0.02, GALV, 1.1)  # the lock
    # Plinth across the front at the sides of the opening's posts; fascia over all.
    fascia(p, x0, x1)
    return p


def sf_shutter(W=2.4):
    """Closed for the day: a roll-down steel shutter of curled slats between guide channels, a bottom bar with
    two lift handles and a padlock hasp, its coil box under the fascia."""
    p = Piece("sf_shutter", W, cap=0.08, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    bulkhead_h = 0.0
    top = HEAD - 0.26
    # Slats: each 76 mm, a curl you can see (a shallow S in profile), one profile up the whole curtain.
    prof = [(bulkhead_h + 0.12, -0.05)]
    y = bulkhead_h + 0.12
    while y < top - 0.001:
        y1 = min(y + 0.076, top)
        prof += [(y + 0.012, -0.055), (y + 0.03, -0.035), (y + 0.05, -0.03), (y + 0.066, -0.042), (y1, -0.05)]
        y = y1
    p.profile(prof, x0 + 0.07, x1 - 0.07, GALV, segs=2)
    # Bottom bar (angle) with rubber astragal, two handles, a padlock on its hasp at the middle.
    p.box(x0 + 0.07, x1 - 0.07, 0.02, 0.12, -0.065, -0.03, GALV, 0.85)
    p.box(x0 + 0.07, x1 - 0.07, 0.0, 0.02, -0.06, -0.035, DARK, 0.6)
    for x in (x0 + W * 0.25, x1 - W * 0.25):
        p.bar((x - 0.07, 0.1, -0.02), (x + 0.07, 0.1, -0.02), 0.02, 0.02, GALV)
        for xx in (x - 0.07, x + 0.07):
            p.bar((xx, 0.1, -0.02), (xx, 0.1, -0.04), 0.02, 0.02, GALV)
    p.box(-0.04, 0.04, 0.02, 0.1, -0.03, 0.0, IRON, 1.05)
    p.box(-0.03, 0.03, -0.06, 0.03, -0.02, 0.01, GALV, 1.1)
    # Guide channels at both ends, in the reveal.
    for x, s in ((x0, 1), (x1, -1)):
        xa, xb = (x, x + 0.08) if s > 0 else (x - 0.08, x)
        p.box(xa, xb, 0.0, top, -0.09, 0.0, IRON, 0.9, skip=("back",))
        p.box(xa, xb, 0.0, top, -0.065, -0.02, DARK, 0.5, skip=("back", "front"))
        p.face([(xa, 0.0, -0.09), (xb, 0.0, -0.09), (xb, top, -0.09), (xa, top, -0.09)], OCCLUDER, out=(0, 0, 1))
    # The coil box: a galvanised hood over the roll, end plates and bolts.
    p.box(x0, x1, top, HEAD + 0.06, -0.09, 0.2, GALV, 0.95, skip=("back",))
    p.profile([(top, 0.2), (top + 0.04, 0.23), (HEAD + 0.02, 0.23), (HEAD + 0.06, 0.2)], x0, x1, GALV)
    for x in (x0 + 0.03, x1 - 0.03):
        p.box(x - 0.02, x + 0.02, top + 0.12, top + 0.16, 0.2, 0.235, IRON, 1.0)
    p.box(x0, x1, HEAD + 0.06, FA0, 0.0, 0.04, FRAME, 0.9, skip=("back",))
    # The wall behind the curtain, in shadow.
    p.face([(x0, 0.0, -0.1), (x1, 0.0, -0.1), (x1, top, -0.1), (x0, top, -0.1)], OCCLUDER, out=(0, 0, 1))
    fascia(p, x0, x1)
    return p


def sf_awning(W=2.4):
    """A shop's canvas awning, fixed out on its iron frame from under the fascia: a sloped cover in striped
    canvas (two colours, 25 cm stripes), a scalloped valance, triangular side cheeks, the iron arms."""
    p = Piece("sf_awning", W, cap=0.06)
    x0, x1 = -W / 2, W / 2
    y_top, y_low, reach = HEAD + 0.02, HEAD - 0.62, 1.35
    n = max(2, int(round(W / 0.25)))
    for k in range(n):
        xa, xb = x0 + W * k / n, x0 + W * (k + 1) / n
        part = CANVAS if k % 2 == 0 else CANVAS2
        # The cover sags a touch between the arms (two faces, a shallow crease).
        mz, my = reach * 0.55, y_top - (y_top - y_low) * 0.55 - 0.02
        p.face([(xa, y_top, 0.05), (xb, y_top, 0.05), (xb, my, mz), (xa, my, mz)], part, 1.0, out=(0, 1, 0.6))
        p.face([(xa, my, mz), (xb, my, mz), (xb, y_low, reach), (xa, y_low, reach)], part, 1.0, out=(0, 1, 0.5))
        # Its underside (lit through: paler).
        p.face([(xa, y_top - 0.004, 0.05), (xa, my - 0.004, mz), (xb, my - 0.004, mz), (xb, y_top - 0.004, 0.05)], part,
               0.75, out=(0, -1, -0.6))
        p.face([(xa, my - 0.004, mz), (xa, y_low - 0.004, reach), (xb, y_low - 0.004, reach), (xb, my - 0.004, mz)], part,
               0.7, out=(0, -1, -0.5))
        # Valance: one scallop per stripe.
        vb = y_low - 0.24
        p.face([(xa, y_low, reach), (xb, y_low, reach), (xb, vb + 0.06, reach), ((xa + xb) / 2, vb, reach),
                (xa, vb + 0.06, reach)], part, 0.95, out=(0, 0, 1))
        p.face([(xa, y_low, reach - 0.003), (xa, vb + 0.06, reach - 0.003), ((xa + xb) / 2, vb, reach - 0.003),
                (xb, vb + 0.06, reach - 0.003), (xb, y_low, reach - 0.003)], part, 0.7, out=(0, 0, -1))
    # Side cheeks.
    for x, s in ((x0, -1), (x1, 1)):
        p.face([(x, y_top, 0.05), (x, y_low, reach), (x, y_low - 0.18, reach), (x, y_low - 0.18, 0.05)], CANVAS, 0.9,
               out=(s, 0, 0))
    # Iron frame: a rail along the front, arms from the wall to it, the wall plate.
    p.bar((x0 + 0.02, y_low - 0.01, reach - 0.02), (x1 - 0.02, y_low - 0.01, reach - 0.02), 0.025, 0.025, IRON)
    for x in (x0 + 0.03, 0.0, x1 - 0.03):
        p.bar((x, y_low - 0.35, 0.02), (x, y_low - 0.01, reach - 0.03), 0.02, 0.02, IRON)
    p.box(x0, x1, y_top - 0.03, y_top + 0.06, 0.0, 0.06, IRON, 0.9, skip=("back",))
    return p


# ---- walls (round 2): the base course, quoins, rusticated ground floors -----------------------------------------


def plinth():
    """The base course (water table) where the wall meets the sidewalk: 1 m stones, 0.5 m tall, standing 7 cm
    proud with a weathered, chamfered top and a fine joint at each end."""
    p = Piece("plinth", 1.0)
    prof = [(0.0, 0.0), (0.0, 0.07), (0.42, 0.07), (0.47, 0.045), (0.5, 0.0)]
    p.profile(prof, -0.497, 0.497, TRIM)
    for x, s in ((-0.497, -1), (0.497, 1)):
        p.face([(x, y, z) for (y, z) in prof[::-1 if s > 0 else 1]], TRIM, 0.55, out=(s, 0, 0))
    p.face([(-0.497, 0.0, 0.002), (0.497, 0.0, 0.002), (0.497, 0.5, 0.002), (-0.497, 0.5, 0.002)], OCCLUDER, out=(0, 0, 1))
    return p


def quoin():
    """Quoins up one floor (3.4 m) of a building's corner: dressed stones alternately long and short on each
    face, 35 mm proud, chamfered, a mortar joint between. Placed at the right-hand end of a wall (x = 0), the
    corner turning back into -z there (the next wall's face is the plane x = 0, facing +x)."""
    p = Piece("quoin", 0.0, design_height=FLOOR)
    n = 8
    h = FLOOR / n
    e, c = 0.035, 0.012  # proud, chamfer
    for k in range(n):
        y0, y1 = k * h + 0.006, (k + 1) * h - 0.006
        la, lb = (0.62, 0.34) if k % 2 == 0 else (0.34, 0.62)
        # Face A (z = 0 wall): x from -la to the corner; face B (x = 0 wall): z from -lb to the corner.
        sh = random.Random(k).uniform(0.92, 1.08)
        # Front of A, chamfers round it.
        p.face([(-la + c, y0 + c, e), (e - c, y0 + c, e), (e - c, y1 - c, e), (-la + c, y1 - c, e)], TRIM, sh, out=(0, 0, 1))
        p.face([(-la, y0, 0), (-la + c, y0 + c, e), (-la + c, y1 - c, e), (-la, y1, 0)], TRIM, sh * 0.9, out=(-1, 0, 0.5))
        p.face([(-la, y0, 0), (e, y0, 0), (e - c, y0 + c, e), (-la + c, y0 + c, e)], TRIM, sh * 0.8, out=(0, -1, 0.5))
        p.face([(-la + c, y1 - c, e), (e - c, y1 - c, e), (e, y1, 0), (-la, y1, 0)], TRIM, sh, out=(0, 1, 0.5))
        # Front of B, chamfers.
        p.face([(e, y0 + c, e - c), (e, y0 + c, -lb + c), (e, y1 - c, -lb + c), (e, y1 - c, e - c)], TRIM, sh, out=(1, 0, 0))
        p.face([(0, y0, -lb), (e, y0 + c, -lb + c), (e, y1 - c, -lb + c), (0, y1, -lb)], TRIM, sh * 0.9, out=(0.5, 0, -1))
        p.face([(0, y0, -lb), (0, y0, e), (e, y0 + c, e - c), (e, y0 + c, -lb + c)], TRIM, sh * 0.8, out=(0.5, -1, 0))
        p.face([(e, y1 - c, -lb + c), (e, y1 - c, e - c), (0, y1, e), (0, y1, -lb)], TRIM, sh, out=(0.5, 1, 0))
        # The arris (the corner chamfer between the two fronts).
        p.face([(e - c, y0 + c, e), (e, y0 + c, e - c), (e, y1 - c, e - c), (e - c, y1 - c, e)], TRIM, sh * 1.05, out=(1, 0, 1))
    return p


def wall_ground_rustic(W=3.0):
    """A ground floor in banded rustication (stone or stucco): 0.42 m courses, each with a chamfered V joint top
    and bottom, standing 4 cm proud. Painted with the wall's own texture."""
    p = Piece("wall_ground_rustic", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    n = int(round(GROUND / 0.42))
    h = GROUND / n
    for k in range(n):
        y0, y1 = k * h, (k + 1) * h
        e, c = 0.04, 0.03
        prof = [(y0, 0.0), (y0 + c, e), (y1 - c, e), (y1, 0.0)]
        p.profile(prof, x0, x1, BRICK, shade=random.Random(k + 40).uniform(0.94, 1.04))
    return p


# ---- garage and loading doors (round 2) -------------------------------------------------------------------------


def slats(p, x0, x1, y0, y1, z, rib=0.076, depth=0.02, part=GALV):
    """A roll-up door's curtain: curled slats (a shallow S every `rib`), one profile from y0 to y1 at z."""
    prof = [(y0, z)]
    y = y0
    while y < y1 - 0.001:
        ya = min(y + rib, y1)
        prof += [(y + rib * 0.16, z - depth * 0.2), (y + rib * 0.4, z + depth * 0.5), (y + rib * 0.66, z + depth * 0.6),
                 (y + rib * 0.87, z + depth * 0.1), (ya, z)]
        y = ya
    p.profile(prof, x0, x1, part, segs=2)


def gf_garage(W=4.4):
    """A garage door in a ground-floor wall: the opening (3.2 x 2.9 m) through a 35 cm wall, a steel lintel, a
    sectional door of four ribbed panels with a row of lights, handle and lock, steel jamb guards, two bollards."""
    ow, oh, rv = 3.2, 2.9, 0.35
    p = Piece("gf_garage", W, centre_half=ow / 2 + 0.55, design_height=GROUND)
    hx0, hx1 = -ow / 2, ow / 2
    wall_with_hole(p, W, GROUND, hx0, hx1, 0.0, oh, reveal=rv, skip_bottom_reveal=True)
    dz = -rv + 0.04
    rows = 4
    ph = oh / rows
    for r in range(rows):
        y0, y1 = r * ph, (r + 1) * ph
        # Panel face, a meeting joint between panels, two stiffening ribs pressed in.
        p.face([(hx0, y0 + 0.01, dz), (hx1, y0 + 0.01, dz), (hx1, y1 - 0.01, dz), (hx0, y1 - 0.01, dz)], GALV, 1.0,
               out=(0, 0, 1))
        p.box(hx0, hx1, y0, y0 + 0.01, dz - 0.03, dz - 0.002, DARK, 0.4, skip=("back",))
        if r == rows - 2:  # the row of lights
            n = 6
            for k in range(n):
                a = hx0 + 0.15 + k * (ow - 0.3) / n
                b = a + (ow - 0.3) / n - 0.1
                p.box(a - 0.02, b + 0.02, y0 + 0.2, y1 - 0.2, dz, dz + 0.012, FRAME, 0.95, skip=("back",))
                p.pane(a, b, y0 + 0.22, y1 - 0.22, dz + 0.004)
            continue
        for yy in (y0 + ph * 0.33, y0 + ph * 0.66):
            p.box(hx0 + 0.05, hx1 - 0.05, yy - 0.02, yy + 0.02, dz, dz + 0.012, GALV, 0.95, skip=("back",))
    p.box(-0.12, 0.12, 0.08, 0.14, dz, dz + 0.05, GALV, 1.1)   # lift handle
    p.box(-0.03, 0.03, 0.9, 1.0, dz, dz + 0.02, IRON, 1.0)      # lock
    # Tracks just inside the jambs, the lintel (a steel angle), jamb guards (angles), two bollards.
    for x, s in ((hx0, 1), (hx1, -1)):
        p.box(x, x + s * 0.06, 0.0, oh, dz - 0.1, dz, IRON, 0.6)
        p.box(x - s * 0.005, x + s * 0.005, 0.0, 1.2, -rv, 0.0, SAFETY, 1.0)
        p.box(x - s * 0.08, x, 0.0, 1.2, -0.005, 0.005, SAFETY, 1.0)
        bx = x - s * 0.42
        p.cylinder((bx, 0.0, 0.25), (bx, 0.95, 0.25), 0.1, SAFETY, n=12)
        p.cylinder((bx, 0.95, 0.25), (bx, 1.0, 0.25), 0.075, SAFETY, n=12)
    p.box(hx0 - 0.2, hx1 + 0.2, oh, oh + 0.2, -0.01, 0.012, IRON, 0.9, skip=("back",))
    p.face([(hx0, oh, -rv), (hx1, oh, -rv), (hx1, oh, 0.0), (hx0, oh, 0.0)], IRON, 0.5, out=(0, -1, 0))
    return p


def gf_loading(W=5.6):
    """A loading bay: a 4.2 x 3.7 m roll-up door, black dock seal pads round it, rubber bumpers, a steel canopy
    on two hangers, a dock light on its swing arm, yellow jamb guards and bollards."""
    ow, oh, rv = 4.2, 3.7, 0.35
    p = Piece("gf_loading", W, centre_half=ow / 2 + 0.6, design_height=GROUND)
    hx0, hx1 = -ow / 2, ow / 2
    wall_with_hole(p, W, GROUND, hx0, hx1, 0.0, oh, reveal=rv, skip_bottom_reveal=True)
    slats(p, hx0, hx1, 0.0, oh - 0.3, -rv + 0.06, rib=0.11, depth=0.03)
    p.box(hx0, hx1, 0.0, 0.08, -rv + 0.03, -rv + 0.1, GALV, 0.8)
    p.box(hx0, hx1, oh - 0.32, oh, -rv + 0.02, -rv + 0.3, GALV, 0.9, skip=("back",))  # the coil hood inside the head
    # Seal pads (black foam in vinyl) up both jambs and across the head; bumpers at the foot.
    for x, s in ((hx0, -1), (hx1, 1)):
        xa, xb = (x - 0.3, x) if s < 0 else (x, x + 0.3)
        p.box(xa, xb, 0.9, oh + 0.3, 0.0, 0.25, DARK, 0.75, skip=("back",))
        for yy in (1.2, 2.2, 3.2):
            p.box(xa, xb, yy, yy + 0.02, 0.25, 0.252, SAFETY, 1.0, skip=("back",))  # yellow guide stripes
        bx = x + s * 0.2
        p.box(bx - 0.13, bx + 0.13, 0.35, 0.9, 0.0, 0.11, DARK, 0.6, skip=("back",))  # bumper
        p.box(x - s * 0.005, x + s * 0.005, 0.0, 1.2, -rv, 0.0, SAFETY, 1.0)
        cx = x + s * 0.75
        p.cylinder((cx, 0.0, 0.35), (cx, 1.1, 0.35), 0.11, SAFETY, n=12)
        p.cylinder((cx, 1.1, 0.35), (cx, 1.16, 0.35), 0.08, SAFETY, n=12)
    p.box(hx0 - 0.3, hx1 + 0.3, oh + 0.3, oh + 0.55, 0.0, 0.25, DARK, 0.75, skip=("back",))
    # Canopy: a galvanised sheet on a channel, two tie rods back to the wall.
    cy = oh + 0.62
    p.face([(hx0 - 0.5, cy, 0.0), (hx1 + 0.5, cy, 0.0), (hx1 + 0.5, cy - 0.15, 1.5), (hx0 - 0.5, cy - 0.15, 1.5)], GALV, 1.0,
           out=(0, 1, 0.1))
    p.face([(hx0 - 0.5, cy - 0.01, 0.0), (hx0 - 0.5, cy - 0.16, 1.5), (hx1 + 0.5, cy - 0.16, 1.5), (hx1 + 0.5, cy - 0.01, 0.0)],
           GALV, 0.6, out=(0, -1, -0.1))
    p.box(hx0 - 0.5, hx1 + 0.5, cy - 0.32, cy - 0.15, 1.45, 1.52, IRON, 0.9)
    for x in (hx0 - 0.3, hx1 + 0.3):
        p.bar((x, cy - 0.2, 1.48), (x, cy + 0.9, 0.0), 0.02, 0.02, IRON)
    # Dock light: a wall bracket, a swing arm, a lamp head.
    lx = hx1 + 0.55
    p.box(lx - 0.06, lx + 0.06, 2.4, 2.6, 0.0, 0.04, IRON, 0.9)
    p.bar((lx, 2.5, 0.04), (lx - 0.4, 2.5, 0.75), 0.03, 0.03, IRON)
    p.cylinder((lx - 0.4, 2.5, 0.75), (lx - 0.42, 2.42, 0.9), 0.1, GALV, n=10)
    return p


def gf_entry(W=3.0):
    """A walk-up's street door: stone steps, a panelled door with a transom, a stone surround with a pediment."""
    p = Piece("gf_entry", W, centre_half=0.85, design_height=GROUND)
    ow, oh = 1.1, 2.9
    hx0, hx1 = -ow / 2, ow / 2
    y0 = 0.45  # raised over two steps
    wall_with_hole(p, W, GROUND, hx0, hx1, y0, y0 + oh, reveal=0.32)
    for k, (yy, zz) in enumerate(((0.0, 0.5), (0.225, 0.22))):
        p.box(hx0 - 0.25, hx1 + 0.25, yy, yy + 0.225, -0.32, zz, TRIM, 1.0 - 0.05 * k, skip=("back",))
    p.face([(hx0, y0, -0.32), (hx1, y0, -0.32), (hx1, y0, 0), (hx0, y0, 0)], TRIM, 0.9, out=(0, 1, 0))
    dz = -0.3
    dh = 2.25
    sash(p, hx0 + 0.04, hx1 - 0.04, y0, y0 + dh, dz, 0.05, 0.13, 0.25, 0.13, lites=(1, 1))
    # The lower panels in place of glass: a raised panel over the bottom rail.
    p.box(hx0 + 0.2, hx1 - 0.2, y0 + 0.3, y0 + 0.95, dz, dz + 0.02, FRAME, 1.04, skip=("back",))
    frame_box(p, hx0, hx1, y0 + dh, y0 + dh + 0.08, dz - 0.04, dz + 0.02)
    p.pane(hx0 + 0.04, hx1 - 0.04, y0 + dh + 0.08, y0 + oh - 0.04, dz - 0.02)
    frame_box(p, hx0, hx1, y0 + oh - 0.04, y0 + oh, dz - 0.04, dz + 0.02)
    p.box(hx0 + 0.86, hx0 + 0.9, y0 + 1.0, y0 + 1.12, dz + 0.02, dz + 0.06, GALV, 1.1)  # knob
    p.box(-0.09, 0.09, y0 + dh + 0.2, y0 + dh + 0.34, dz - 0.015, dz + 0.005, GALV, 1.1)  # house number plate
    # Surround: pilasters and a pediment cap.
    for s in (-1, 1):
        x = s * (ow / 2 + 0.11)
        p.box(x - 0.11, x + 0.11, y0, y0 + oh, 0.0, 0.08, TRIM, 1.0, skip=("back",))
    cap = window_cap_w(ow + 0.2)
    p.absorb(cap, 0, y0 + oh, 0.0)
    # Letter box + doorbell panel on the jamb.
    p.box(hx1 + 0.24, hx1 + 0.36, y0 + 1.15, y0 + 1.45, 0.0, 0.03, GALV, 1.0, skip=("back",))
    return p


# ---- roof -----------------------------------------------------------------------------------------------------


def roof_deck():
    """A flat roof: white membrane in 3 m sheets with welded seams, walkway pads, two drains. 10 x 10 m, stretched."""
    p = Piece("roof_deck", 10.0, design_depth=10.0)
    p.face([(-5, 0, -5), (-5, 0, 5), (5, 0, 5), (5, 0, -5)], GALV, 1.0, out=(0, 1, 0))
    for k in range(1, 4):
        x = -5 + k * 2.5
        p.box(x - 0.03, x + 0.03, 0.0, 0.006, -5, 5, GALV, 0.86, skip=("bottom",))
    for x in (-2.5, 2.5):
        p.cylinder((x, 0.0, 0.0), (x, 0.06, 0.0), 0.16, DARK, n=10)
        p.cylinder((x, 0.06, 0.0), (x, 0.12, 0.0), 0.1, IRON, n=10)
    return p


def rtu():
    """A packaged rooftop unit on its curb: cabinet with panel seams, coil fins, two fan grilles on top, an
    economiser hood, a flue cap and a service disconnect. 2.6 x 1.4 x 1.25 m over a 0.35 m curb."""
    p = Piece("rtu")
    L, D, Hc, H = 2.6, 1.4, 0.35, 1.25
    p.box(-L / 2 - 0.08, L / 2 + 0.08, 0.0, Hc, -D / 2 - 0.08, D / 2 + 0.08, GALV, 0.75, skip=("bottom",))
    y0 = Hc
    p.box(-L / 2, L / 2, y0, y0 + H, -D / 2, D / 2, GALV, 1.0, skip=("bottom",))
    # Panel seams and screws on the long sides.
    for z, s in ((D / 2, 1), (-D / 2, -1)):
        for k in range(1, 4):
            x = -L / 2 + k * L / 4
            p.box(x - 0.006, x + 0.006, y0 + 0.02, y0 + H - 0.02, z - 0.001 * s, z + 0.006 * s, DARK, 0.6)
    # Coil: the condenser end, fins as thin dark bars behind a guard.
    x = L / 2
    for k in range(22):
        z = -D / 2 + 0.08 + k * (D - 0.16) / 21
        p.box(x, x + 0.01, y0 + 0.1, y0 + H - 0.15, z - 0.006, z + 0.006, DARK, 0.5)
    p.face([(x + 0.001, y0 + 0.1, -D / 2 + 0.06), (x + 0.001, y0 + 0.1, D / 2 - 0.06),
            (x + 0.001, y0 + H - 0.15, D / 2 - 0.06), (x + 0.001, y0 + H - 0.15, -D / 2 + 0.06)], DARK, 0.3, out=(1, 0, 0))
    # Fan grilles on the top: a ring, spokes and the blades under them.
    for fx in (L / 2 - 0.45, L / 2 - 1.15):
        top = y0 + H
        p.cylinder((fx, top, 0), (fx, top + 0.08, 0), 0.32, GALV, n=20, caps=False)
        p.cylinder((fx, top - 0.001, 0), (fx, top + 0.001, 0), 0.3, DARK, n=20)
        for k in range(8):
            a = k * math.pi / 8
            p.bar((fx + math.cos(a) * 0.31, top + 0.08, math.sin(a) * 0.31),
                  (fx - math.cos(a) * 0.31, top + 0.08, -math.sin(a) * 0.31), 0.008, 0.008, GALV)
        for r in (0.12, 0.22):
            for k in range(16):
                a0, a1 = 2 * math.pi * k / 16, 2 * math.pi * (k + 1) / 16
                p.bar((fx + math.cos(a0) * r, top + 0.082, math.sin(a0) * r),
                      (fx + math.cos(a1) * r, top + 0.082, math.sin(a1) * r), 0.006, 0.006, GALV)
        for k in range(3):
            a = k * 2 * math.pi / 3
            p.face([(fx, top + 0.02, 0), (fx + math.cos(a) * 0.27, top + 0.03, math.sin(a) * 0.27),
                    (fx + math.cos(a + 0.6) * 0.27, top + 0.01, math.sin(a + 0.6) * 0.27)], DARK, 0.7, out=(0, 1, 0))
    # Economiser hood on the far end: a sloped box with a mesh face.
    x = -L / 2
    p.face([(x, y0 + 0.35, -D / 2 + 0.1), (x, y0 + 0.35, D / 2 - 0.1), (x - 0.35, y0 + 0.5, D / 2 - 0.1),
            (x - 0.35, y0 + 0.5, -D / 2 + 0.1)], DARK, 0.45, out=(-1, -1, 0))
    p.face([(x, y0 + 1.05, -D / 2 + 0.1), (x - 0.35, y0 + 0.5, -D / 2 + 0.1), (x - 0.35, y0 + 0.5, D / 2 - 0.1),
            (x, y0 + 1.05, D / 2 - 0.1)], GALV, 0.95, out=(-1, 1, 0))
    for zz in (-D / 2 + 0.1, D / 2 - 0.1):
        s = 1 if zz > 0 else -1
        p.face([(x, y0 + 0.35, zz), (x - 0.35, y0 + 0.5, zz), (x, y0 + 1.05, zz)], GALV, 0.9, out=(0, 0, s))
    # Flue cap, disconnect box and conduit.
    p.cylinder((-0.6, y0 + H, -0.3), (-0.6, y0 + H + 0.35, -0.3), 0.07, GALV, n=10)
    p.cylinder((-0.6, y0 + H + 0.35, -0.3), (-0.6, y0 + H + 0.42, -0.3), 0.13, GALV, n=10)
    p.box(0.2, 0.55, y0 + 0.4, y0 + 0.85, D / 2, D / 2 + 0.16, GALV, 0.92)
    p.box(0.5, 0.54, y0 + 0.85, y0 + 0.9, D / 2 + 0.05, D / 2 + 0.1, DARK, 0.8)
    p.bar((0.37, y0 + 0.4, D / 2 + 0.08), (0.37, 0.05, D / 2 + 0.3), 0.025, 0.025, GALV)
    return p


def condenser():
    """A split-system condenser on two rails: coil on three sides behind a wire guard, fan on top."""
    p = Piece("condenser")
    s, h = 0.42, 0.85
    for z in (-0.3, 0.3):
        p.box(-0.55, 0.55, 0.0, 0.1, z - 0.04, z + 0.04, DARK, 0.7, skip=("bottom",))
    y0 = 0.1
    p.box(-s, s, y0, y0 + 0.08, -s, s, GALV, 0.9, skip=("bottom",))
    p.box(-s, s, y0 + h - 0.1, y0 + h, -s, s, GALV, 1.0, skip=("bottom",))
    for cx, cz in ((-s, -s), (s, -s), (s, s), (-s, s)):
        p.box(cx - 0.03, cx + 0.03, y0, y0 + h, cz - 0.03, cz + 0.03, GALV, 0.95)
    for out, quad in (((0, 0, 1), [(-s, y0 + 0.08, s), (s, y0 + 0.08, s), (s, y0 + h - 0.1, s), (-s, y0 + h - 0.1, s)]),
                      ((0, 0, -1), [(s, y0 + 0.08, -s), (-s, y0 + 0.08, -s), (-s, y0 + h - 0.1, -s), (s, y0 + h - 0.1, -s)]),
                      ((-1, 0, 0), [(-s, y0 + 0.08, -s), (-s, y0 + 0.08, s), (-s, y0 + h - 0.1, s), (-s, y0 + h - 0.1, -s)])):
        p.face(quad, DARK, 0.4, out=out)
    p.face([(s, y0 + 0.08, s), (s, y0 + 0.08, -s), (s, y0 + h - 0.1, -s), (s, y0 + h - 0.1, s)], GALV, 0.95, out=(1, 0, 0))
    for k in range(7):  # guard wires across the coil faces
        y = y0 + 0.14 + k * (h - 0.28) / 6
        for (a, b) in (((-s, y, s + 0.012), (s, y, s + 0.012)), ((-s, y, -s - 0.012), (s, y, -s - 0.012)),
                       ((-s - 0.012, y, -s), (-s - 0.012, y, s))):
            p.bar(a, b, 0.005, 0.005, GALV)
    top = y0 + h
    p.cylinder((0, top - 0.002, 0), (0, top + 0.002, 0), 0.32, DARK, n=16)
    for k in range(6):
        a = k * math.pi / 6
        p.bar((math.cos(a) * 0.33, top + 0.02, math.sin(a) * 0.33), (-math.cos(a) * 0.33, top + 0.02, -math.sin(a) * 0.33),
              0.007, 0.007, GALV)
    # Refrigerant line set + its insulation down to the roof.
    p.bar((s, y0 + 0.25, 0.2), (s + 0.3, 0.02, 0.2), 0.04, 0.04, DARK)
    return p


def exhaust_fan():
    """An upblast/mushroom exhaust fan on a curb."""
    p = Piece("exhaust_fan")
    p.box(-0.35, 0.35, 0.0, 0.32, -0.35, 0.35, GALV, 0.8, skip=("bottom",))
    p.box(-0.3, 0.3, 0.32, 0.36, -0.3, 0.3, GALV, 0.9, skip=("bottom",))
    p.cylinder((0, 0.36, 0), (0, 0.55, 0), 0.24, GALV, n=16)
    ring = [(0.55, 0.24), (0.58, 0.42), (0.66, 0.44), (0.72, 0.3), (0.78, 0.0)]
    for (y0, r0), (y1, r1) in zip(ring, ring[1:]):
        for k in range(16):
            a0, a1 = 2 * math.pi * k / 16, 2 * math.pi * (k + 1) / 16
            p.face([(math.cos(a0) * r0, y0, math.sin(a0) * r0), (math.cos(a1) * r0, y0, math.sin(a1) * r0),
                    (math.cos(a1) * r1, y1, math.sin(a1) * r1), (math.cos(a0) * r1, y1, math.sin(a0) * r1)],
                   GALV, 1.0, centre=(0, 0.5, 0))
    p.cylinder((0, 0.5, 0), (0, 0.551, 0), 0.43, DARK, n=16, caps=False)
    return p


def vent_stack():
    """A plumbing vent through the roof: lead boot, pipe, open top."""
    p = Piece("vent_stack")
    p.cylinder((0, 0.0, 0), (0, 0.02, 0), 0.2, DARK, n=10)
    p.cylinder((0, 0.02, 0), (0, 0.18, 0), 0.07, DARK, n=10)
    p.cylinder((0, 0.0, 0), (0, 0.55, 0), 0.05, GALV, n=10, caps=False)
    p.cylinder((0, 0.548, 0), (0, 0.55, 0), 0.045, DARK, n=10)
    return p


def gooseneck():
    """A gooseneck vent (turned-down hood) for a kitchen or dryer."""
    p = Piece("gooseneck")
    p.box(-0.22, 0.22, 0.0, 0.25, -0.22, 0.22, GALV, 0.85, skip=("bottom",))
    p.cylinder((0, 0.25, 0), (0, 0.7, 0), 0.12, GALV, n=12, caps=False)
    for k in range(5):
        a0, a1 = math.pi * k / 5, math.pi * (k + 1) / 5
        c0 = (0, 0.7 + 0.18 * math.sin(a0), 0.18 - 0.18 * math.cos(a0))
        c1 = (0, 0.7 + 0.18 * math.sin(a1), 0.18 - 0.18 * math.cos(a1))
        p.cylinder(c0, c1, 0.12, GALV, n=12, caps=False)
    p.cylinder((0, 0.7, 0.36), (0, 0.58, 0.36), 0.125, DARK, n=12, caps=False)
    return p


def roof_hatch():
    """A roof hatch: curb, lid with its hinges and lift handle, a safety post beside it."""
    p = Piece("roof_hatch")
    p.box(-0.5, 0.5, 0.0, 0.35, -0.65, 0.65, GALV, 0.9, skip=("bottom",))
    p.box(-0.55, 0.55, 0.35, 0.42, -0.7, 0.7, GALV, 1.0, skip=("bottom",))
    p.box(-0.08, 0.08, 0.42, 0.45, 0.45, 0.55, DARK, 0.8)
    for z in (-0.45, 0.45):
        p.box(-0.58, -0.55, 0.3, 0.42, z - 0.06, z + 0.06, IRON, 0.8)
    p.cylinder((0.75, 0.0, 0.0), (0.75, 1.05, 0.0), 0.025, IRON, n=8)
    p.cylinder((0.75, 1.05, 0.0), (0.75, 1.07, 0.0), 0.04, IRON, n=8)
    return p


def chimney():
    """A brick chimney: corbelled cap, stone cap, two clay flue liners standing out, soot round their mouths."""
    p = Piece("chimney")
    w, d, h = 0.9, 0.55, 1.6
    p.box(-w / 2, w / 2, 0.0, h, -d / 2, d / 2, BRICK, 1.0, skip=("bottom",))
    p.box(-w / 2 - 0.05, w / 2 + 0.05, h, h + 0.08, -d / 2 - 0.05, d / 2 + 0.05, BRICK, 0.95, skip=("bottom",))
    p.box(-w / 2 - 0.08, w / 2 + 0.08, h + 0.08, h + 0.16, -d / 2 - 0.08, d / 2 + 0.08, TRIM, 0.9)
    for x in (-0.2, 0.2):
        p.box(x - 0.11, x + 0.11, h + 0.16, h + 0.42, -0.11, 0.11, BRICK, 0.7, skip=("bottom",))
        p.box(x - 0.08, x + 0.08, h + 0.41, h + 0.42, -0.08, 0.08, DARK, 0.2, skip=("bottom",))
    p.box(-w / 2 - 0.01, w / 2 + 0.01, 0.0, 0.2, -d / 2 - 0.01, d / 2 + 0.01, DARK, 0.9, skip=("bottom", "top"))  # flashing
    return p


def sat_dish():
    """A 0.8 m satellite dish on a wall or pipe mount, arm and LNB."""
    p = Piece("sat_dish")
    p.cylinder((0, 0.0, 0), (0, 1.0, 0), 0.03, GALV, n=8)
    p.box(-0.2, 0.2, 0.0, 0.02, -0.2, 0.2, GALV, 0.8)
    c = Vector((0.0, 1.15, 0.12))
    axis = Vector((0.0, 0.35, 1.0)).normalized()
    u = axis.cross(Vector((1, 0, 0))).normalized()
    v = axis.cross(u)
    rings = [(0.0, 0.0), (0.2, 0.025), (0.4, 0.06)]
    n = 16
    for (r0, d0), (r1, d1) in zip(rings, rings[1:]):
        for k in range(n):
            a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
            P = lambda r, dd, a: tuple(c + (u * math.cos(a) + v * math.sin(a) * 1.15) * r + axis * dd)
            p.face([P(r0, d0, a0), P(r0, d0, a1), P(r1, d1, a1), P(r1, d1, a0)], GALV, 1.05, out=tuple(axis))
            p.face([P(r0, d0, a1), P(r0, d0, a0), P(r1, d1, a0), P(r1, d1, a1)], GALV, 0.8, out=tuple(-axis))
    lnb = c + axis * 0.5 - v * 0.05
    p.bar(tuple(c - v * 0.42 + axis * 0.06), tuple(lnb), 0.02, 0.02, GALV)
    p.box(lnb.x - 0.04, lnb.x + 0.04, lnb.y - 0.04, lnb.y + 0.04, lnb.z - 0.06, lnb.z + 0.04, DARK, 0.9)
    p.bar((0, 1.0, 0), tuple(c), 0.04, 0.04, GALV)
    return p


def skylight():
    """A curb-mounted hipped skylight: aluminium frame, glazing bars, dark glass."""
    p = Piece("skylight")
    L, D = 1.8, 1.2
    p.box(-L / 2, L / 2, 0.0, 0.3, -D / 2, D / 2, GALV, 0.85, skip=("bottom", "top"))
    top = 0.3
    ridge = 0.32
    a, b = (-L / 2 + D / 2 * 0.8, top + ridge, 0), (L / 2 - D / 2 * 0.8, top + ridge, 0)
    c = [(-L / 2, top, -D / 2), (L / 2, top, -D / 2), (L / 2, top, D / 2), (-L / 2, top, D / 2)]
    for quad, out in (([c[0], c[1], b, a], (0, 1, -1)), ([c[2], c[3], a, b], (0, 1, 1))):
        p.face(quad, DARK, 0.5, out=out)
    p.face([c[1], c[2], b], DARK, 0.5, out=(1, 1, 0))
    p.face([c[3], c[0], a], DARK, 0.5, out=(-1, 1, 0))
    p.bar(a, b, 0.04, 0.04, GALV)
    for k in range(4):
        t = (k + 1) / 5
        x = -L / 2 + L * t
        xr = a[0] + (b[0] - a[0]) * t
        for s in (-1, 1):
            p.bar((x, top, s * D / 2), (xr, top + ridge, 0), 0.025, 0.02, GALV)
    return p


def stair_bulkhead():
    """The stair housing on the roof: brick walls, a steel door with its frame, a lamp, coping, a tar roof."""
    p = Piece("stair_bulkhead")
    W, D, H = 3.6, 3.2, 3.0
    p.box(-W / 2, W / 2, 0.0, H, -D / 2, D / 2, BRICK, 1.0, skip=("bottom", "top"))
    p.face([(-W / 2, H, -D / 2), (-W / 2, H, D / 2), (W / 2, H, D / 2), (W / 2, H, -D / 2)], DARK, 0.9, out=(0, 1, 0))
    p.box(-W / 2 - 0.04, W / 2 + 0.04, H, H + 0.1, -D / 2 - 0.04, D / 2 + 0.04, TRIM, 0.95, skip=("bottom",))
    z = D / 2
    p.box(-0.55, 0.55, 0.0, 2.2, z, z + 0.05, IRON, 0.8)
    p.box(-0.48, 0.48, 0.03, 2.13, z + 0.05, z + 0.07, GALV, 0.75)
    p.box(0.3, 0.42, 1.0, 1.06, z + 0.07, z + 0.12, GALV, 1.1)
    p.box(-0.15, 0.15, 2.35, 2.5, z, z + 0.18, DARK, 0.8)
    p.box(-0.12, 0.12, 2.36, 2.4, z + 0.02, z + 0.16, GALV, 1.3)
    p.box(-0.6, 0.6, 0.0, 0.12, z, z + 0.5, TRIM, 0.9, skip=("bottom",))  # the step out
    return p


def water_tank():
    """A timber water tank on a braced steel stand: 4.2 m staves in cedar with steel hoops, a conical roof with a
    finial and hatch, a ladder up the stand and the tank, the outlet pipe down to the roof."""
    p = Piece("water_tank")
    R, Hs, Ht = 2.0, 3.2, 4.2
    legs = [(-1.4, -1.4), (1.4, -1.4), (1.4, 1.4), (-1.4, 1.4)]
    for (x, z) in legs:
        p.box(x - 0.1, x + 0.1, 0.0, Hs, z - 0.1, z + 0.1, IRON, 0.9)
        p.box(x - 0.25, x + 0.25, 0.0, 0.05, z - 0.25, z + 0.25, IRON, 0.8)
    for (a, b) in zip(legs, legs[1:] + legs[:1]):  # girts and X bracing
        p.bar((a[0], Hs - 0.1, a[1]), (b[0], Hs - 0.1, b[1]), 0.12, 0.2, IRON)
        p.bar((a[0], 1.4, a[1]), (b[0], 1.4, b[1]), 0.06, 0.08, IRON)
        p.bar((a[0], 0.2, a[1]), (b[0], 1.4, b[1]), 0.03, 0.03, IRON)
        p.bar((b[0], 0.2, b[1]), (a[0], 1.4, a[1]), 0.03, 0.03, IRON)
        p.bar((a[0], 1.4, a[1]), (b[0], Hs - 0.2, b[1]), 0.03, 0.03, IRON)
        p.bar((b[0], 1.4, b[1]), (a[0], Hs - 0.2, a[1]), 0.03, 0.03, IRON)
    for x in (-0.7, 0.0, 0.7):  # joists under the tank
        p.box(x - 0.08, x + 0.08, Hs, Hs + 0.25, -2.0, 2.0, WOOD, 0.75)
    y0 = Hs + 0.25
    n = 28
    rnd = random.Random(44)
    for k in range(n):  # staves, each its own shade
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        r0, r1 = R, R * 0.96  # a slight taper, as built
        sh = rnd.uniform(0.82, 1.1)
        p.face([(math.cos(a0) * r0, y0, math.sin(a0) * r0), (math.cos(a1) * r0, y0, math.sin(a1) * r0),
                (math.cos(a1) * r1, y0 + Ht, math.sin(a1) * r1), (math.cos(a0) * r1, y0 + Ht, math.sin(a0) * r1)],
               WOOD, sh, centre=(0, y0 + Ht / 2, 0))
    for k in range(7):  # hoops
        t = (k + 0.6) / 7.4
        r = R + (R * 0.96 - R) * t + 0.012
        p.cylinder((0, y0 + Ht * t - 0.02, 0), (0, y0 + Ht * t + 0.02, 0), r, IRON, n=n, caps=False)
    top = y0 + Ht
    p.cylinder((0, top, 0), (0, top + 0.04, 0), R * 0.96 + 0.08, DARK, n=n)  # eave
    cone = []
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        rr = R * 0.96 + 0.08
        p.face([(math.cos(a0) * rr, top + 0.04, math.sin(a0) * rr), (math.cos(a1) * rr, top + 0.04, math.sin(a1) * rr),
                (0, top + 1.15, 0)], DARK, 0.9, centre=(0, top, 0))
    p.cylinder((0, top + 1.1, 0), (0, top + 1.45, 0), 0.04, IRON, n=8)
    p.cylinder((0, top + 1.42, 0), (0, top + 1.5, 0), 0.09, IRON, n=8)
    # Hatch on the roof, ladder up the side (rails + rungs) from the roof deck to the hatch.
    hx = R * 0.6
    p.box(hx - 0.3, hx + 0.3, top + 0.35, top + 0.45, -0.3, 0.3, DARK, 0.7)
    lz = R + 0.15
    for x in (-0.22, 0.22):
        p.bar((x, 0.0, lz), (x, top + 0.6, lz), 0.05, 0.015, IRON)
    y = 0.3
    while y < top + 0.4:
        p.cylinder((-0.22, y, lz), (0.22, y, lz), 0.012, IRON, n=6, caps=False)
        y += 0.3
    p.cylinder((0.6, y0, 0.6), (0.6, 0.0, 0.6), 0.1, IRON, n=10, caps=False)   # outlet
    p.cylinder((0.6, 1.0, 0.6), (0.6, 1.2, 0.6), 0.14, IRON, n=10)            # valve collar
    return p


def downspout():
    """A downspout: leader head under the parapet scupper, a 10 cm square pipe in 3 m lengths with straps, a shoe."""
    p = Piece("downspout", 0.0, design_height=10.0, cap_y=0.7)
    H = 10.0
    p.box(-0.18, 0.18, H - 0.55, H - 0.2, 0.0, 0.26, GALV, 0.95, skip=("back",))          # leader head
    p.face([(-0.18, H - 0.55, 0.26), (0.18, H - 0.55, 0.26), (0.06, H - 0.75, 0.15), (-0.06, H - 0.75, 0.15)], GALV, 0.9,
           out=(0, -1, 1))
    p.box(-0.06, 0.06, 0.25, H - 0.6, 0.06, 0.16, GALV, 1.0, skip=("back",))
    for y in (1.2, 4.2, 7.2):
        p.box(-0.08, 0.08, y, y + 0.04, 0.0, 0.18, GALV, 0.85, skip=("back",))
    p.face([(-0.06, 0.25, 0.16), (0.06, 0.25, 0.16), (0.06, 0.02, 0.4), (-0.06, 0.02, 0.4)], GALV, 0.95, out=(0, 0.3, 1))
    p.box(-0.18, 0.18, H - 0.2, H - 0.12, -0.1, 0.0, GALV, 0.8)  # the scupper's lip through the parapet
    return p


# ---- channel letters (round 2): the shop names over the fascias, in 3D ---------------------------------------------
#
# Every letter the signs use, cut from the sign font (Oswald SemiBold, SIL Open Font License, the one font all of
# Kaskaw's signs are lettered in: game/src/SignFont.h) as Blender text, converted to a mesh and extruded into a
# channel letter: a face (lit from inside after dark), 5 cm returns, a slim bevel. Cap height 1 m; the game scales
# them to the fascia and sets them along it. Names are glyph_<hex code>.

GLYPHS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789&'.,-!?:/+$#%@\"()"


def glyph_pieces(font_path):
    if not font_path or not os.path.exists(font_path):
        print(f"  (no sign font at {font_path}: no channel letters)")
        return []
    font = bpy.data.fonts.load(font_path)
    coll = bpy.context.scene.collection

    def text_mesh(ch):
        cu = bpy.data.curves.new("glyph", "FONT")
        cu.body = ch
        cu.font = font
        cu.size = 1.0
        cu.extrude = 0.025
        cu.bevel_depth = 0.0
        cu.resolution_u = 2
        cu.fill_mode = "BOTH"
        ob = bpy.data.objects.new("glyph", cu)
        coll.objects.link(ob)
        dg = bpy.context.evaluated_depsgraph_get()
        ev = ob.evaluated_get(dg)
        me = ev.to_mesh()
        tris = []
        for poly in me.polygons:
            tris.append(([tuple(me.vertices[i].co) for i in poly.vertices], tuple(poly.normal)))
        ev.to_mesh_clear()
        coll.objects.unlink(ob)
        bpy.data.objects.remove(ob)
        bpy.data.curves.remove(cu)
        return tris

    cap = max(v[1] for f, _ in text_mesh("H") for v in f)
    scale = 1.0 / cap
    out = []
    for ch in GLYPHS:
        faces = text_mesh(ch)
        if not faces:
            continue
        xs = [v[0] for f, _ in faces for v in f]
        x0, x1 = min(xs), max(xs)
        depth = 0.05
        p = Piece("glyph_%02x" % ord(ch), (x1 - x0) * scale, design_height=1.0, design_depth=depth)
        for verts, n in faces:
            pts = [((x - x0) * scale - (x1 - x0) * scale / 2, y * scale, (z + 0.025) / 0.05 * depth) for (x, y, z) in verts]
            part = LETTER if n[2] > 0.7 else DARK
            p.face(pts, part, 1.0 if part == LETTER else 0.8, out=n)
        out.append(p)
    print(f"  {len(out)} channel letters from {os.path.basename(font_path)}")
    return out


def _v2():
    out = []
    # Upper-floor bays (3.4 m floor, 3.0 m bay; windows 1.3 x 1.9 on a 0.85 m sill unless said).
    out.append(bay("bay_dh_arch", 3.0, FLOOR, 1.3, 1.95, 0.8, "arch", lites=(1, 1)))
    out.append(bay("bay_dh_arch3_22", 3.0, FLOOR, 1.3, 1.95, 0.8, "arch3", lites=(2, 2), horns=True))
    out.append(bay("bay_dh_lintel", 3.0, FLOOR, 1.3, 1.9, 0.85, "lintel", lites=(1, 1)))
    out.append(bay("bay_dh_cap", 3.0, FLOOR, 1.25, 2.1, 0.75, "cap", lites=(1, 1), horns=True))
    out.append(bay("bay_dh_soldier", 3.0, FLOOR, 1.3, 1.85, 0.85, "soldier", lites=(1, 1)))
    out.append(bay("bay_dh_arch_ac", 3.0, FLOOR, 1.3, 1.95, 0.8, "arch", lites=(1, 1), ac=True))
    out.append(bay("bay_dh_soldier_ac", 3.0, FLOOR, 1.3, 1.85, 0.85, "soldier", lites=(1, 1), ac=True))
    out.append(bay("bay_chicago", 4.2, FLOOR, 3.1, 2.0, 0.8, "soldier", kind="chicago"))
    out.append(bay("bay_steel", 3.4, FLOOR, 2.5, 2.2, 0.7, "soldier", kind="steel"))
    # Ground floor.
    out.append(bay("gf_dh_lintel", 3.0, GROUND, 1.3, 2.2, 1.2, "lintel", lites=(1, 1)))
    out.append(gf_entry())
    out.append(sf_display())
    out.append(sf_pier())
    out.append(sf_entry())
    # Round 2: shutters, awnings, the base course, quoins, rustication, garage and loading doors.
    out.append(sf_shutter())
    out.append(sf_awning())
    out.append(plinth())
    out.append(quoin())
    out.append(wall_ground_rustic())
    out.append(gf_garage())
    out.append(gf_loading())
    # Wall bands.
    out.append(plain_wall("wall_floor", 3.0, FLOOR))
    out.append(plain_wall("wall_ground", 3.0, GROUND))
    out.append(plain_wall("frieze", 3.0, 0.6, corbel=True))
    out.append(plain_wall("frieze_plain", 3.0, 0.6))
    out.append(parapet())
    # Roof and walls.
    for make in (roof_deck, rtu, condenser, exhaust_fan, vent_stack, gooseneck, roof_hatch, chimney, sat_dish, skylight,
                 stair_bulkhead, water_tank, downspout):
        out.append(make())
    return out


V2_PIECES = _v2()


PIECES = [cornice_metal, cornice_metal_end, cornice_stone, coping, belt, sill,
          lambda: arch_brick(2, 1.0), lambda: arch_brick(2, 1.3), lambda: arch_brick(2, 1.8), lambda: arch_brick(2, 2.4),
          lambda: arch_brick(3, 1.8), lambda: arch_brick(3, 2.4),
          lintel_keystone, window_cap, fe_landing, lambda: fe_stair(True), lambda: fe_stair(False), fe_ladder]


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = argv[0] if argv else "assets/buildings/facade_kit.rfk"
    font = argv[argv.index("--font") + 1] if "--font" in argv else \
        "out/build/unix-release/bin/assets/fonts/oswald/Oswald-SemiBold.ttf"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    write_kit([make() for make in PIECES] + V2_PIECES + glyph_pieces(font), out)


if __name__ == "__main__":
    main()
