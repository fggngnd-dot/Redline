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

File (little endian): "RFK1", u32 piece count, then per piece:
  u8 name length, name bytes,
  f32 designWidth, f32 capWidth, f32 centreHalf   (stretching: see FacadeKit.h)
  u32 vertex count, u32 index count,
  vertices: f32 px py pz nx ny nz, u8 part, u8 shade (0..255 -> 0..1.25)
  indices: u32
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
                cache[ck] = 1.0 - 0.85 * hit / len(dirs)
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
    """A belt (string) course, 1.0 m: chamfered top so rain runs off, a roll under it."""
    p = Piece("belt", 1.0)
    prof = [(-0.15, 0.0), (-0.15, 0.11)]
    prof += arc(-0.15, 0.11, -0.11, 0.135, 3, 1)[1:]
    prof += [(0.17, 0.135), (0.22, 0.07), (0.22, 0.0)]
    p.profile(prof, -0.5, 0.5, TRIM, segs=1)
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
REVEAL = 0.24  # a 9-inch brick wall's opening depth to the frame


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
    p.absorb(inner, 0, sill, 0)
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
        p.absorb(a)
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


# ---- storefronts: laid as piers, display bays and an entry bay, 4.2 m tall ---------------------------------------

SB0, SB1 = 3.0, 3.55   # the sign band
TR0 = 2.55             # transom bar


def storefront_upper(p, x0, x1, pier=False):
    """What every storefront module carries above the glass: transom, sign band, its cornice, wall up to 4.2."""
    # Sign band: a board framed by mouldings.
    p.box(x0, x1, SB0, SB1, 0.0, 0.07, FRAME, 1.0, skip=("back", "left", "right"))
    p.box(x0, x1, SB0 - 0.05, SB0, 0.0, 0.1, FRAME, 0.9, skip=("back", "left", "right"))
    # Storefront cornice with a cyma crown.
    prof = [(SB1, 0.0), (SB1, 0.09)] + cyma_recta(SB1, 0.09, SB1 + 0.16, 0.26, 4)[1:] + [(SB1 + 0.2, 0.27),
                                                                                      (SB1 + 0.2, 0.0)]
    p.profile(prof, x0, x1, FRAME)
    p.face([(x0, SB1 + 0.2, 0), (x1, SB1 + 0.2, 0), (x1, GROUND, 0), (x0, GROUND, 0)], BRICK, out=(0, 0, 1))


def sf_display(W=2.4):
    """A display bay: panelled bulkhead, plate glass, transom bar, prism-glass transom lights, sign band above."""
    p = Piece("sf_display", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    gz = -0.1
    # Bulkhead: rails and stiles round a raised panel, a sill on top that the glass stands on.
    p.box(x0, x1, 0.0, 0.08, gz, 0.0, DARK, 0.8, skip=("back", "left", "right"))  # base (kick)
    frame_box(p, x0, x1, 0.08, 0.16, gz, 0.0)
    frame_box(p, x0, x1, 0.46, 0.55, gz, 0.0)
    p.face([(x0, 0.16, gz + 0.06), (x1, 0.16, gz + 0.06), (x1, 0.46, gz + 0.06), (x0, 0.46, gz + 0.06)], FRAME, 0.9,
           out=(0, 0, 1))
    p.box(x0 + 0.12, x1 - 0.12, 0.2, 0.42, gz + 0.06, gz + 0.085, FRAME, 1.04, skip=("back",))
    p.box(x0, x1, 0.55, 0.6, gz - 0.02, 0.03, FRAME, 1.05, skip=("back", "left", "right"))  # glass stop / sill
    # Plate glass, mullion halves at the ends (the next module has the other half), transom bar, transom lights.
    p.pane(x0 + 0.03, x1 - 0.03, 0.6, TR0, gz)
    for x in (x0, x1 - 0.03):
        frame_box(p, x, x + 0.03, 0.6, SB0, gz, gz + 0.06, DARK)
    frame_box(p, x0, x1, TR0, TR0 + 0.09, gz - 0.02, gz + 0.06, DARK)
    p.pane(x0 + 0.03, x1 - 0.03, TR0 + 0.09, SB0 - 0.05, gz - 0.02, shade=0.9)
    # Prism glass tiles: a fine grid of bars (10 cm squares read as the real 4-inch tiles).
    n = int(round((W - 0.06) / 0.1))
    for k in range(1, n):
        x = x0 + 0.03 + (W - 0.06) * k / n
        frame_box(p, x - 0.004, x + 0.004, TR0 + 0.09, SB0 - 0.05, gz - 0.02, gz - 0.008, DARK, 0.8)
    for y in (TR0 + 0.19, TR0 + 0.29):
        frame_box(p, x0 + 0.03, x1 - 0.03, y - 0.004, y + 0.004, gz - 0.02, gz - 0.008, DARK, 0.8)
    frame_box(p, x0, x1, SB0 - 0.05, SB0, gz, 0.0, DARK)
    storefront_upper(p, x0, x1)
    return p


def sf_pier(W=0.5):
    """A cast-iron pilaster between shop fronts: base block, fluted shaft, capital, then brick above the sign."""
    p = Piece("sf_pier", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    p.box(x0, x1, 0.0, 0.45, 0.0, 0.1, FRAME, 0.95, skip=("back",))
    p.box(x0 + 0.02, x1 - 0.02, 0.45, 0.52, 0.0, 0.085, FRAME, 1.0, skip=("back",))
    p.box(x0 + 0.04, x1 - 0.04, 0.52, SB0 - 0.2, 0.0, 0.06, FRAME, 1.0, skip=("back",))
    for k in range(4):  # flutes: shallow dark grooves
        x = x0 + 0.08 + k * (W - 0.16) / 3
        p.box(x - 0.012, x + 0.012, 0.6, SB0 - 0.3, 0.06, 0.062, FRAME, 0.62, skip=("back",))
    prof = [(SB0 - 0.2, 0.06), (SB0 - 0.16, 0.06)] + arc(SB0 - 0.16, 0.06, SB0 - 0.05, 0.11, 3, 1)[1:] + \
        [(SB0, 0.12), (SB0, 0.0)]
    cap = Piece("tmp")
    cap.profile([(SB0 - 0.2, 0.0)] + prof, x0, x1, FRAME, caps=True)
    p.absorb(cap)
    p.face([(x0, 0, 0), (x1, 0, 0), (x1, SB0, 0), (x0, SB0, 0)], OCCLUDER, out=(0, 0, 1))
    storefront_upper(p, x0, x1, pier=True)
    return p


def sf_entry(W=1.8, depth=1.1):
    """The recessed entry: tiled floor, glass side returns over low bulkheads, a wood-and-glass door with a transom,
    kick plate and push bar; the transom, sign band and cornice continue over it."""
    p = Piece("sf_entry", W, design_height=GROUND)
    x0, x1 = -W / 2, W / 2
    gz = -0.1
    d = -depth
    # Floor: mosaic tile at the step (TRIM), a brass threshold.
    p.face([(x0, 0.01, 0.0), (x1, 0.01, 0.0), (x1, 0.01, d), (x0, 0.01, d)], TRIM, 0.95, out=(0, 1, 0))
    p.box(x0 + 0.35, x1 - 0.35, 0.01, 0.02, d, d + 0.08, GALV, 1.1, skip=("bottom",))
    # Side returns: bulkhead + glass, both sides.
    for sx, nx in ((x0, 1), (x1, -1)):
        zs = [gz, d]
        p.face([(sx, 0.0, gz), (sx, 0.55, gz), (sx, 0.55, d), (sx, 0.0, d)], FRAME, 0.85, out=(nx, 0, 0))
        uvs = [(0, 1), (1, 1), (1, 0), (0, 0)]
        p.face([(sx, 0.6, gz), (sx, 0.6, d), (sx, TR0, d), (sx, TR0, gz)], GLASS, 1.0, out=(nx, 0, 0), uvs=uvs,
               extra=(depth / 4.0, (TR0 - 0.6) / 4.0))
        p.box(sx - 0.02, sx + 0.02, 0.55, 0.6, d, gz, FRAME, 1.0)
        p.box(sx - 0.02, sx + 0.02, TR0, TR0 + 0.09, d, gz, DARK, 0.9)
        p.box(sx - 0.025, sx + 0.025, 0.6, SB0, d - 0.03, d + 0.03, DARK, 0.85)  # corner post at the door line
    # Ceiling of the recess (pressed tin, dark), front fascia over the opening.
    p.face([(x0, SB0 - 0.05, gz), (x0, SB0 - 0.05, d), (x1, SB0 - 0.05, d), (x1, SB0 - 0.05, gz)], FRAME, 0.55,
           out=(0, -1, 0))
    frame_box(p, x0, x1, TR0, TR0 + 0.09, gz - 0.02, gz + 0.06, DARK)
    p.pane(x0 + 0.03, x1 - 0.03, TR0 + 0.09, SB0 - 0.05, gz - 0.02, shade=0.9)
    frame_box(p, x0, x1, SB0 - 0.05, SB0, gz, 0.0, DARK)
    # The door, at the back of the recess: frame, leaf, glass, kick plate, push bar, hinges, a transom light over it.
    dw, dh = 0.95, 2.2
    a, b = -dw / 2, dw / 2
    frame_box(p, x0, a - 0.02, 0.0, TR0, d - 0.06, d, FRAME, 0.9)
    frame_box(p, b + 0.02, x1, 0.0, TR0, d - 0.06, d, FRAME, 0.9)
    frame_box(p, a - 0.06, a - 0.02, 0.0, dh + 0.05, d - 0.02, d + 0.02, FRAME)
    frame_box(p, b + 0.02, b + 0.06, 0.0, dh + 0.05, d - 0.02, d + 0.02, FRAME)
    frame_box(p, a - 0.06, b + 0.06, dh + 0.05, dh + 0.12, d - 0.02, d + 0.02, FRAME)
    p.pane(a - 0.02, b + 0.02, dh + 0.12, TR0, d - 0.03)
    sash(p, a, b, 0.0, dh, d - 0.01, 0.045, 0.12, 0.32, 0.12)
    p.box(a + 0.02, b - 0.02, 0.04, 0.28, d - 0.01, d + 0.002, GALV, 1.15, skip=("back",))  # kick plate
    p.bar((a + 0.15, 1.02, d + 0.06), (b - 0.15, 1.02, d + 0.06), 0.03, 0.03, GALV)      # push bar
    for x in (a + 0.18, b - 0.18):
        p.bar((x, 1.02, d + 0.06), (x, 1.02, d), 0.02, 0.02, GALV)
    for y in (0.25, 1.1, 1.95):
        p.box(a - 0.02, a + 0.0, y, y + 0.1, d - 0.005, d + 0.015, GALV, 1.0)
    # Side walls of the recess above the glass up to the ceiling.
    for sx, nx in ((x0, 1), (x1, -1)):
        p.face([(sx, TR0 + 0.09, gz), (sx, SB0 - 0.05, gz), (sx, SB0 - 0.05, d), (sx, TR0 + 0.09, d)], FRAME, 0.7,
               out=(nx, 0, 0))
    storefront_upper(p, x0, x1)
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
    bpy.ops.wm.read_factory_settings(use_empty=True)
    write_kit([make() for make in PIECES] + V2_PIECES, out)


if __name__ == "__main__":
    main()
