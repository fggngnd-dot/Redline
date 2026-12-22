"""Badges in 3D: each layer extruded with a rounded-in top edge, written as badge packs.

A make's pack (assets/cars/badges/<make>.badges) holds all its meshes: "badge-<era>",
"cap-<era>" and "word-<year>-<model text>". Layout: "RLBADGE2", u32 mesh count, then each mesh
exactly as in the cars' RLCARPK2 packs (game/src/MeshPack.h: name, counts, a zlib block of
positions f32x3, normals snorm16x3, sRGB colours unorm16x3, materials u16, uvs f32x2 with the
metal roughness in u, triangles u32x3).

Each mesh is centred on x and y, x to the right, y up, z out of the surface it sits on (z = 0 is
the back), and 1 unit wide. Materials: 0 Plain (enamel, plastic), 6 Emissive (lit), 11 Paint,
12 Metal.
"""
import math
import struct

import mapbox_earcut as earcut
import numpy as np

import geom as G
from badge import METALS, hexrgb

PLAIN, EMIT, PAINT, METAL = 0, 6, 11, 12


def finish_look(f):
    """(material, rgb, roughness) for a finish."""
    if isinstance(f, tuple) and f[0] == 'glow':
        return EMIT, hexrgb(f[1]), 0.5
    if isinstance(f, tuple):
        return PLAIN, hexrgb(f[1]), 0.25
    if f in METALS:
        rgb, r = METALS[f]
        return METAL, rgb, r
    if f == 'paint':
        return PAINT, (1.0, 1.0, 1.0), 0.3
    return PLAIN, {'black': (0.02, 0.02, 0.022), 'white': (0.92, 0.92, 0.9)}[f], 0.2


class Mesh:
    def __init__(self):
        self.P, self.N, self.C, self.M, self.R, self.T = [], [], [], [], [], []

    def v(self, p, n, look):
        self.P.append(p)
        self.N.append(n)
        self.M.append(look[0])
        self.C.append(look[1])
        self.R.append(look[2])
        return len(self.P) - 1

    def tri(self, a, b, c):
        self.T.append((a, b, c))


def _ring_offsets(pts, d):
    """Moves each point of a closed ring (counter-clockwise for outsides) inward by d, along the
    mitre of its two edges (clamped so sharp points don't shoot off)."""
    n = len(pts)
    out = []
    for i in range(n):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        e0 = (p1 - p0) / (np.linalg.norm(p1 - p0) + 1e-12)
        e1 = (p2 - p1) / (np.linalg.norm(p2 - p1) + 1e-12)
        n0 = np.array([-e0[1], e0[0]])  # left normal = inward for a CCW ring
        n1 = np.array([-e1[1], e1[0]])
        m = n0 + n1
        ml = np.linalg.norm(m)
        if ml < 1e-6:
            m = n0
        else:
            m = m / ml
        k = 1.0 / max(0.5, float(np.dot(m, n0)))
        out.append(p1 + m * d * min(k, 2.0))
    return np.array(out)


def _edge_normals(pts):
    """Outward 2D normal at each vertex of a CCW ring: averaged across soft corners, None at a
    sharp one (so it gets one normal per side)."""
    n = len(pts)
    en = []
    for i in range(n):
        e = pts[(i + 1) % n] - pts[i]
        e = e / (np.linalg.norm(e) + 1e-12)
        en.append(np.array([e[1], -e[0]]))
    vn = []
    for i in range(n):
        a, b = en[i - 1], en[i]
        if np.dot(a, b) > math.cos(math.radians(35)):
            m = a + b
            vn.append(m / (np.linalg.norm(m) + 1e-12))
        else:
            vn.append(None)
    return en, vn


def _wall(mesh, ring, z0, z1, bevel, look, steps=2):
    """Side wall of one ring from z0 up to z1 - bevel, then the bevel rolling in to z1.
    ring: CCW points for an outside, CW for a hole (its outward normal then points into the hole)."""
    pts = np.array(ring)
    n = len(pts)
    en, vn = _edge_normals(pts)
    zb = z1 - bevel
    steps = steps if bevel > 0 else 0
    # Profile: (inset, z, normal tilt toward +z)
    prof = [(0.0, z0, 0.0), (0.0, zb, 0.0)]
    for s in range(1, steps + 1):
        a = (math.pi / 2) * s / steps
        prof.append((bevel * (1 - math.cos(a)), zb + bevel * math.sin(a), a))
    insets = {}
    for d, _, _ in prof:
        if d not in insets:
            insets[d] = pts if d == 0 else _ring_offsets(pts, d)
    # One row of vertices per profile step, shared by neighbouring quads; a sharp corner gets two
    # (one facing each side) so it stays crisp.
    rows = []
    for d, z, t in prof:
        start, end = [], []
        for i in range(n):
            p = insets[d][i]
            if vn[i] is not None:
                nrm = (vn[i][0] * math.cos(t), vn[i][1] * math.cos(t), math.sin(t))
                k = mesh.v((p[0], p[1], z), nrm, look)
                start.append(k)
                end.append(k)
            else:
                a, b = en[i - 1], en[i]
                end.append(mesh.v((p[0], p[1], z), (a[0] * math.cos(t), a[1] * math.cos(t), math.sin(t)), look))
                start.append(mesh.v((p[0], p[1], z), (b[0] * math.cos(t), b[1] * math.cos(t), math.sin(t)), look))
        rows.append((start, end))
    for k in range(len(prof) - 1):
        (s0, e0), (s1, e1) = rows[k], rows[k + 1]
        for i in range(n):
            j = (i + 1) % n
            a, b, c, d_ = s0[i], e0[j], e1[j], s1[i]
            mesh.tri(a, b, c)
            mesh.tri(a, c, d_)
    return insets[prof[-1][0]]


def _cap(mesh, outer, holes, z, look):
    """The flat top of a layer (outer ring CCW, holes CW), triangulated with earcut."""
    rings = [np.asarray(outer)] + [np.asarray(h) for h in holes]
    verts = np.concatenate(rings).astype(np.float64)
    ends = np.cumsum([len(r) for r in rings]).astype(np.uint32)
    idx = earcut.triangulate_float64(verts, ends).reshape(-1, 3)
    base = len(mesh.P)
    for p in verts:
        mesh.v((p[0], p[1], z), (0.0, 0.0, 1.0), look)
    for a, b, c in idx:
        # earcut keeps the input winding; make sure tops face +z
        pa, pb, pc = verts[a], verts[b], verts[c]
        cross = (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0])
        if cross >= 0:
            mesh.tri(base + a, base + b, base + c)
        else:
            mesh.tri(base + a, base + c, base + b)


def _ccw(coords, want_ccw):
    pts = np.array(coords[:-1], dtype=np.float64)
    area = 0.5 * np.sum(pts[:, 0] * np.roll(pts[:, 1], -1) - np.roll(pts[:, 0], -1) * pts[:, 1])
    if (area > 0) != want_ccw:
        pts = pts[::-1]
    return pts


def build(badge, tolerance=0.003, steps=2):
    """A Mesh of the badge, centred and scaled to 1 unit wide."""
    x0, y0, x1, y1 = badge.bounds()
    cx, cy, w = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0)
    mesh = Mesh()
    for layer in badge.layers:
        look = finish_look(layer.finish)
        shape = G.scale(G.move(layer.shape, -cx, -cy), 1.0 / w, origin=(0, 0)).simplify(tolerance / 1.0, preserve_topology=True)
        z0, z1 = layer.z0 / w, layer.z1 / w
        bevel = min(layer.bevel / w, 0.45 * (z1 - z0))
        for poly in G.polys(shape.buffer(0)):
            if poly.area < 1e-6:
                continue
            # A bevel can't be wider than a third of the thinnest part of the shape.
            bv = bevel
            while bv > 0 and poly.buffer(-bv * 1.6).is_empty:
                bv *= 0.5
                if bv < 0.0004:
                    bv = 0.0
            outer = _ccw(list(poly.exterior.coords), True)
            holes = [_ccw(list(h.coords), False) for h in poly.interiors]
            top_outer = _wall(mesh, outer, z0, z1, bv, look, steps)
            top_holes = [_wall(mesh, h, z0, z1, bv, look, steps) for h in holes]
            _cap(mesh, top_outer, top_holes, z1, look)
    return mesh, (1.0, (y1 - y0) / w, max(l.z1 for l in badge.layers) / w)


def write_pack(path, meshes):
    """meshes: list of (name, Mesh)."""
    import zlib
    with open(path, 'wb') as f:
        f.write(b'RLBADGE2')
        f.write(struct.pack('<I', len(meshes)))
        for name, me in meshes:
            P = np.asarray(me.P, dtype=np.float64).reshape(-1, 3)
            N = np.asarray(me.N, dtype=np.float64).reshape(-1, 3)
            N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
            C = np.asarray(me.C, dtype=np.float64).reshape(-1, 3)
            M = np.asarray(me.M, dtype=np.uint16)
            UV = np.zeros((len(P), 2))
            UV[:, 0] = me.R
            T = np.asarray(me.T, dtype=np.uint32).reshape(-1, 3)
            raw = b''.join([P.astype('<f4').tobytes(), np.round(np.clip(N, -1, 1) * 32767).astype('<i2').tobytes(),
                            np.round(np.clip(C, 0, 1) * 65535).astype('<u2').tobytes(), M.astype('<u2').tobytes(),
                            UV.astype('<f4').tobytes(), T.astype('<u4').tobytes()])
            packed = zlib.compress(raw, 9)
            nb = name.encode()
            assert len(nb) <= 64, name
            f.write(struct.pack('<I', len(nb)))
            f.write(nb)
            f.write(struct.pack('<III', len(P), T.size, len(packed)))
            f.write(packed)
