"""Builds the valuables kit (GemProject G1) in Blender, headless:

    python -c "import bpy, sys; sys.argv = ['x', '--', 'assets/models/valuables']; exec(open('tools/blender/make_valuables_kit.py').read())"
    (or blender -b -P tools/blender/make_valuables_kit.py -- assets/models/valuables)

Writes valuables_kit.gltf + .bin beside the atlases that make_valuables_art.py paints
(paper.png, paper_arm.png, metal_white.png, metal_normal.png, metal_arm.png; atlas.txt
says where every slot is). Every model is one node named as valuables.txt's `node`, at
the size that file gives, centred on the origin, lying as it lies on a table (game +y up).
Parts that need their own shading are extra nodes named `<node>.<tag>`, which the game's
Catalogue merges back in and shades by tag:

    .gold .gold24 .rose .white .silver .platinum .steel   bare metal, coloured
    .gem   a colourless diamond (Material::Gem, n = 2.417)
    .pearl a pearl (Material::Gem, pearl optics)

The whole kit uses two texture sets (`paper` and `metal`) and a few flat colours, so it
costs the texture library two layers. Everything is modelled here from primitives at
real sizes (millimetres in the comments); nothing is copied from a real product.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "assets/models/valuables"
MM = 0.001
PAPER_A, METAL_A = 2048.0, 1024.0

SLOTS = {}
with open(os.path.join(OUT, "atlas.txt")) as f:
    for line in f:
        if line.startswith("#") or not line.strip():
            continue
        name, atl, x, y, w, h = line.split()
        SLOTS[name] = (atl, float(x), float(y), float(w), float(h))

bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene

MATS = {}


def mat(name, colour=(1, 1, 1), rough=0.5, metal=0.0):
    """A material by name. `paper` and `metal` get their textures patched into the glTF
    after export; the rest are flat colours (no texture layer)."""
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    MATS[name] = m
    return m


PAPER = "paper"
METAL = "metal"


def slot_uv(slot, a, b, a0, a1, b0, b1, flip_a=False, flip_b=False):
    """(a, b) on a face, its extent a0..a1 / b0..b1, to the slot's atlas uv. a runs to the
    image's right, b to the image's top."""
    atl, sx, sy, sw, sh = SLOTS[slot]
    A = PAPER_A if atl == "paper" else METAL_A
    ta = (a - a0) / max(a1 - a0, 1e-9)
    tb = (b - b0) / max(b1 - b0, 1e-9)
    if flip_a:
        ta = 1 - ta
    if flip_b:
        tb = 1 - tb
    ta = min(max(ta, 0.0), 1.0)
    tb = min(max(tb, 0.0), 1.0)
    px = sx + 0.5 + ta * (sw - 1)
    py = sy + 0.5 + (1 - tb) * (sh - 1)
    return (px / A, 1 - py / A)


class Part:
    """A bmesh being built, with a list of materials, turned into an object at the end."""

    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.mats = []

    def mi(self, m):
        if m not in self.mats:
            self.mats.append(m)
        return self.mats.index(m)

    def add(self, other_bm, material, mapper=None, matrix=None):
        """Merges a bmesh in, with every face on `material`, and maps uvs with
        mapper(face, loop) -> (u, v)."""
        if matrix is not None:
            bmesh.ops.transform(other_bm, matrix=matrix, verts=other_bm.verts)
        idx = self.mi(material)
        vmap = {}
        for v in other_bm.verts:
            vmap[v] = self.bm.verts.new(v.co)
        for f in other_bm.faces:
            try:
                nf = self.bm.faces.new([vmap[v] for v in f.verts])
            except ValueError:
                continue
            nf.material_index = idx
            nf.smooth = f.smooth
            nf.normal_update()
            for l in nf.loops:
                l[self.uv].uv = mapper(nf, l) if mapper else (0.0, 0.0)
        other_bm.free()

    def finish(self):
        me = bpy.data.meshes.new(self.name)
        self.bm.normal_update()
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            me.materials.append(m)
        o = bpy.data.objects.new(self.name, me)
        SC.collection.objects.link(o)
        for p in me.polygons:
            pass
        return o


# ---------------------------------------------------------------- primitive builders (bmesh, metres)


def bm_box(sx, sy, sz, cz=0.0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    bmesh.ops.translate(bm, vec=(0, 0, cz), verts=bm.verts)
    return bm


def bm_frustum(bx, by, tx, ty, h, bevel=0.0, segs=3):
    """A cast bar: bottom bx x by, top tx x ty, height h (z up, centred), edges rounded."""
    bm = bmesh.new()
    vs = [bm.verts.new((sx * bx / 2, sy * by / 2, -h / 2)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    vt = [bm.verts.new((sx * tx / 2, sy * ty / 2, h / 2)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    bm.faces.new(list(reversed(vs)))
    bm.faces.new(vt)
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new([vs[i], vs[j], vt[j], vt[i]])
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=segs, profile=0.5, affect='EDGES')
    return bm


def bm_cylinder(r, h, n=64, cz=0.0, r_top=None):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=n, radius1=r, radius2=r if r_top is None else r_top,
                          depth=h)
    bmesh.ops.translate(bm, vec=(0, 0, cz), verts=bm.verts)
    return bm


def bm_torus(R, r, nu=48, nv=16, sx=1.0, sy=1.0, sz=1.0):
    """A ring round z: major radius R, tube radius r; scaled after."""
    bm = bmesh.new()
    rings = []
    for i in range(nu):
        a = i / nu * 2 * math.pi
        ring = []
        for j in range(nv):
            b = j / nv * 2 * math.pi
            rr = R + r * math.cos(b)
            ring.append(bm.verts.new((rr * math.cos(a) * sx, rr * math.sin(a) * sy, r * math.sin(b) * sz)))
        rings.append(ring)
    for i in range(nu):
        for j in range(nv):
            a, b = rings[i][j], rings[(i + 1) % nu][j]
            c, d = rings[(i + 1) % nu][(j + 1) % nv], rings[i][(j + 1) % nv]
            f = bm.faces.new([a, b, c, d])
            f.smooth = True
    return bm


def bm_sphere(r, nu=32, nv=16, scale=(1, 1, 1)):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=nu, v_segments=nv, radius=r)
    bmesh.ops.scale(bm, vec=scale, verts=bm.verts)
    for f in bm.faces:
        f.smooth = True
    return bm


def bm_brilliant(d, cz=0.0):
    """A round brilliant, girdle diameter d, table up: 8 star/bezel crown and 8+16 pavilion
    facets (enough for the gem shader's fire). Crown 16 % of d, pavilion 43 %."""
    bm = bmesh.new()
    r = d / 2
    n = 16
    girdle_t = [bm.verts.new((r * math.cos(i / n * 2 * math.pi), r * math.sin(i / n * 2 * math.pi), 0.015 * d)) for i in range(n)]
    girdle_b = [bm.verts.new((v.co.x, v.co.y, -0.015 * d)) for v in girdle_t]
    table = [bm.verts.new((0.57 * r * math.cos((i + 0.5) / 8 * 2 * math.pi), 0.57 * r * math.sin((i + 0.5) / 8 * 2 * math.pi), 0.16 * d)) for i in range(8)]
    culet = bm.verts.new((0, 0, -0.43 * d))
    bm.faces.new(table)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([girdle_b[i], girdle_b[j], girdle_t[j], girdle_t[i]])
        t = table[(i // 2) % 8] if i % 2 == 0 else table[(i // 2) % 8]
        bm.faces.new([girdle_t[i], girdle_t[j], t])
        bm.faces.new([girdle_b[j], girdle_b[i], culet])
    for i in range(8):  # the bezels between the table's corners and the girdle
        a = table[i]
        b = table[(i + 1) % 8]
        g = girdle_t[(2 * i + 2) % n]
        bm.faces.new([b, a, g])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.translate(bm, vec=(0, 0, cz), verts=bm.verts)
    return bm


def plain_uv(slot):
    """Every corner of the face at the slot's middle-ish (a solid metal or blank paper)."""
    def m(face, loop):
        c = loop.vert.co
        return slot_uv(slot, (c.x * 37.0) % 1.0, (c.y * 37.0 + c.z * 23.0) % 1.0, 0, 1, 0, 1)
    return m


def top_bottom_uv(top, bottom, side, x0, x1, y0, y1, along_x=True):
    """Faces looking up get `top` projected over x0..x1, y0..y1; faces looking down get
    `bottom` (mirrored so it reads right from below); the rest `side`."""
    def m(face, loop):
        c = loop.vert.co
        n = face.normal
        if n.z > 0.6 and top:
            return slot_uv(top, c.x, c.y, x0, x1, y0, y1) if along_x else slot_uv(top, -c.y, c.x, -y1, -y0, x0, x1)
        if n.z < -0.6 and bottom:
            return slot_uv(bottom, c.x, c.y, x0, x1, y0, y1, flip_a=True) if along_x else slot_uv(bottom, -c.y, c.x, -y1, -y0, x0, x1, flip_a=True)
        return plain_uv(side)(face, loop)
    return m


# ---------------------------------------------------------------- the items
# Size in valuables.txt is (x across, y up, z along); in Blender that is (x, z, y).


def gold_bar(name, bottom, top, h, slot, tag, bev=0.0012):
    p = Part(name)
    bm = bm_frustum(bottom[0], bottom[1], top[0], top[1], h, bev)
    long_x = top[0] >= top[1]
    p.add(bm, mat(METAL), top_bottom_uv(slot, None, "metal_plain", -top[0] / 2, top[0] / 2, -top[1] / 2, top[1] / 2, along_x=long_x))
    p.finish()
    tag_part(name, tag)


TAGS = {}


def tag_part(name, tag):
    """The whole of node `name` is metal of this colour: rename to name.tag."""
    o = bpy.data.objects[name]
    o.name = name + "." + tag
    o.data.name = o.name


def kilobar():
    # cast 1 kg bar: 116 x 53 at the base, 106 x 45 on top, 10 mm
    gold_bar("gold_kilobar", (0.116, 0.053), (0.106, 0.045), 0.010, "bar_kilo", "gold24")


def bar400():
    # Good Delivery bar, cast upside down: 255 x 80 on top, 230 x 60 underneath, 40 mm
    gold_bar("gold_400oz", (0.232, 0.058), (0.255, 0.080), 0.040, "bar_400", "gold24", bev=0.003)


def ingot100():
    # a minted 100 g ingot: 31 x 55 x 3 mm, sharp corners rounded 2 mm
    p = Part("gold_ingot_100g")
    bm = bm_frustum(0.031, 0.055, 0.031, 0.055, 0.003, 0.0006, 2)
    p.add(bm, mat(METAL), top_bottom_uv("ingot_100g", "ingot_100g", "metal_plain", -0.0155, 0.0155, -0.0275, 0.0275))
    p.finish()
    tag_part("gold_ingot_100g", "gold24")


def silver_bar():
    # 100 oz cast silver loaf: 62 x 155 at the base, 33 mm tall, the top domed a little
    p = Part("silver_bar_100oz")
    bm = bm_frustum(0.062, 0.155, 0.054, 0.146, 0.033, 0.003)
    for v in bm.verts:  # a cast loaf's swollen top
        if v.co.z > 0.0:
            v.co.z += 0.0015 * (1 - (v.co.x / 0.031) ** 2) * (1 - (v.co.y / 0.078) ** 2)
    p.add(bm, mat(METAL), top_bottom_uv("bar_silver", None, "metal_plain", -0.027, 0.027, -0.073, 0.073, along_x=False))
    p.finish()
    tag_part("silver_bar_100oz", "silver")


def platinum_bar():
    p = Part("platinum_bar")
    bm = bm_frustum(0.040, 0.080, 0.036, 0.075, 0.015, 0.0012)
    p.add(bm, mat(METAL), top_bottom_uv("bar_platinum", None, "metal_plain", -0.018, 0.018, -0.0375, 0.0375, along_x=False))
    p.finish()
    tag_part("platinum_bar", "platinum")


def nugget():
    # an alluvial nugget: a lumpy, water-worn blob 28 x 22 x 12 mm
    import random
    rnd = random.Random(4)
    bm = bm_sphere(0.5, 40, 20)
    lumps = [(Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))).normalized(), rnd.uniform(0.08, 0.2)) for _ in range(14)]
    for v in bm.verts:
        d = v.co.normalized()
        k = 1.0
        for c, a in lumps:
            k += a * max(0.0, d.dot(c)) ** 6 - a * 0.3 * max(0.0, d.dot(c)) ** 2
        k += 0.03 * math.sin(d.x * 23) * math.sin(d.y * 19) * math.sin(d.z * 17)
        v.co = d * 0.5 * k
    bmesh.ops.scale(bm, vec=(0.028, 0.022, 0.012), verts=bm.verts)
    p = Part("gold_nugget")
    p.add(bm, mat(METAL), plain_uv("metal_plain"))
    p.finish()
    tag_part("gold_nugget", "gold24")


def coin(name, d, t, ob, rev, tag, reeds=0):
    """A coin: faces mapped to the struck reliefs, a raised rim, the edge reeded."""
    p = Part(name)
    r = d / 2
    n = max(96, reeds * 2)
    bm = bmesh.new()
    top = []
    bot = []
    for i in range(n):
        a = i / n * 2 * math.pi
        rr = r * (0.992 if (reeds and i % 2) else 1.0)
        top.append(bm.verts.new((rr * math.cos(a), rr * math.sin(a), t / 2)))
        bot.append(bm.verts.new((rr * math.cos(a), rr * math.sin(a), -t / 2)))
    for i in range(n):
        j = (i + 1) % n
        f = bm.faces.new([bot[i], bot[j], top[j], top[i]])
        f.smooth = not reeds
    bm.faces.new(top)
    bm.faces.new(list(reversed(bot)))

    def m(face, loop):
        c = loop.vert.co
        if face.normal.z > 0.6:
            return slot_uv(ob, c.x, c.y, -r, r, -r, r)
        if face.normal.z < -0.6:
            return slot_uv(rev, c.x, c.y, -r, r, -r, r, flip_a=True)
        return slot_uv("metal_plain", 0.5, 0.5 + c.z / t * 0.1, 0, 1, 0, 1)
    p.add(bm, mat(METAL), m)
    p.finish()
    tag_part(name, tag)


def coins():
    coin("gold_coin", 0.0327, 0.00287, "coin_gold_ob", "coin_gold_rev", "gold", reeds=150)
    coin("silver_coin", 0.0406, 0.00298, "coin_silver_ob", "coin_silver_rev", "silver", reeds=180)
    coin("old_coin", 0.0340, 0.0020, "coin_old_ob", "coin_old_rev", "gold", reeds=0)


def band(R_in, width, thick, nu=96, nv=20):
    """A comfort-fit band round z (finger along z): inside radius R_in, width (z), wall thick."""
    bm = bmesh.new()
    rings = []
    for i in range(nu):
        a = i / nu * 2 * math.pi
        ring = []
        for j in range(nv):
            b = j / nv * 2 * math.pi
            # a D profile: flat-ish inside, domed outside
            cx = R_in + thick * 0.5
            px = thick * 0.5 * math.cos(b) * (1.0 if math.cos(b) > 0 else 0.55)
            pz = width * 0.5 * math.sin(b)
            ring.append(bm.verts.new(((cx + px) * math.cos(a), (cx + px) * math.sin(a), pz)))
        rings.append(ring)
    for i in range(nu):
        for j in range(nv):
            f = bm.faces.new([rings[i][j], rings[(i + 1) % nu][j], rings[(i + 1) % nu][(j + 1) % nv], rings[i][(j + 1) % nv]])
            f.smooth = True
    return bm


def solitaire():
    # US size 7 (17.3 mm inside), 2.2 mm band, a 6.5 mm round brilliant (1 ct) in four prongs.
    # It stands up as modelled (finger hole along the game's z); physics lays it down.
    ring = Part("solitaire_ring")
    bm = band(0.00865, 0.0022, 0.0016)
    bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'X'))
    ring.add(bm, mat(METAL), plain_uv("metal_plain"))
    # the head: a basket and four prongs rising to the stone
    top = 0.00865 + 0.0016
    for k in range(4):
        a = (k + 0.5) / 4 * 2 * math.pi
        pb = bmesh.new()
        bmesh.ops.create_cone(pb, cap_ends=True, segments=10, radius1=0.00045, radius2=0.00035, depth=0.0042)
        bmesh.ops.rotate(pb, verts=pb.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(-0.25, 3, Vector((-math.sin(a), math.cos(a), 0))))
        bmesh.ops.translate(pb, vec=(math.cos(a) * 0.0027, math.sin(a) * 0.0027, top + 0.0021), verts=pb.verts)
        for f in pb.faces:
            f.smooth = True
        ring.add(pb, mat(METAL), plain_uv("metal_plain"))
    cup = bm_torus(0.0024, 0.00035, 32, 8)
    bmesh.ops.translate(cup, vec=(0, 0, top + 0.0012), verts=cup.verts)
    ring.add(cup, mat(METAL), plain_uv("metal_plain"))
    ring.finish()
    tag_part("solitaire_ring", "white")
    stone = Part("solitaire_ring.gem")
    stone.add(bm_brilliant(0.0065, top + 0.0039), mat("gem", (1, 1, 1), 0.0))
    stone.finish()


def gold_band():
    # lies flat: 21 mm across, 5 mm wide, 1.8 mm wall (size 9-ish)
    p = Part("gold_band")
    p.add(band(0.0087, 0.005, 0.0018), mat(METAL), plain_uv("metal_plain"))
    p.finish()
    tag_part("gold_band", "gold")


def cuban_link():
    # one link of a 12 mm Miami Cuban: a thick oval, twisted and ground flat top and
    # bottom; links overlap their neighbours (pitch 12 mm, link 17 mm long).
    bm = bm_torus(0.0042, 0.0019, 40, 14, sx=1.0, sy=1.45, sz=0.62)
    for v in bm.verts:  # the twist that lets curb links lie flat, and the diamond-cut flats
        t = v.co.y / 0.009
        v.co.z += 0.0011 * t * (1 if v.co.x > 0 else -1)
        v.co.z = max(min(v.co.z, 0.0021), -0.0021)
    bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'Z'))
    # game z = Blender -y: the link's long axis along the chain
    bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'Z'))
    p = Part("cuban_link")
    p.add(bm, mat(METAL), plain_uv("metal_plain"))
    p.finish()
    tag_part("cuban_link", "gold")


def pearl():
    p = Part("pearl.pearl")
    p.add(bm_sphere(0.00375, 24, 12), mat("pearl", (0.95, 0.93, 0.88), 0.2))
    p.finish()


def tennis_link():
    # a 4 mm box setting in white gold with a 3 mm brilliant, hinged to the next
    p = Part("tennis_link")
    bm = bm_frustum(0.0040, 0.0040, 0.0038, 0.0038, 0.0022, 0.0003, 2)
    bmesh.ops.translate(bm, vec=(0, 0, -0.0004), verts=bm.verts)
    p.add(bm, mat(METAL), plain_uv("metal_plain"))
    p.finish()
    tag_part("tennis_link", "white")
    s = Part("tennis_link.gem")
    s.add(bm_brilliant(0.0031, 0.0011), mat("gem", (1, 1, 1), 0.0))
    s.finish()


def dial_uv(slot, r):
    def m(face, loop):
        c = loop.vert.co
        return slot_uv(slot, c.x, -c.y if False else c.y, -r, r, -r, r)
    return m


def hands(p, cz, r, colour_mat, angles=(-0.5, 1.9), widths=(0.0012, 0.0008)):
    """Hour and minute hands as thin flat blades over the dial."""
    for k, (ang, w) in enumerate(zip(angles, widths)):
        L = r * (0.55 if k == 0 else 0.82)
        bm = bm_box(w, L, 0.0003, cz + 0.0002 + k * 0.0003)
        bmesh.ops.translate(bm, vec=(0, L / 2, 0), verts=bm.verts)
        bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(-ang, 3, 'Z'))
        p.add(bm, colour_mat)
    pin = bm_cylinder(0.0008, 0.0008, 16, cz + 0.0008)
    p.add(pin, colour_mat)


def pocket_watch():
    # a 50 mm hunter-less open-face pocket watch, 14 mm thick, bow and crown at twelve
    p = Part("pocket_watch")
    R = 0.025
    case = bm_cylinder(R, 0.0110, 96)
    bmesh.ops.bevel(case, geom=[e for e in case.edges if abs(e.verts[0].co.z) > 0.004], offset=0.0025, segments=4, affect='EDGES')
    bmesh.ops.translate(case, vec=(0, -0.006, -0.0010), verts=case.verts)
    for f in case.faces:
        f.smooth = abs(f.normal.z) < 0.99
    p.add(case, mat(METAL), plain_uv("metal_plain"))
    bezel = bm_torus(R - 0.0016, 0.0013, 96, 12)
    bmesh.ops.translate(bezel, vec=(0, -0.006, 0.0046), verts=bezel.verts)
    p.add(bezel, mat(METAL), plain_uv("metal_plain"))
    dial = bm_cylinder(R - 0.0028, 0.0004, 96, 0.0044)
    bmesh.ops.translate(dial, vec=(0, -0.006, 0), verts=dial.verts)
    p.add(dial, mat(PAPER), lambda f, l: slot_uv("dial_pocket", l.vert.co.x, l.vert.co.y + 0.006, -(R - 0.0028), R - 0.0028, -(R - 0.0028), R - 0.0028))
    hb = bmesh.new()
    hands_part = Part("_tmp")
    hands_part.bm.free()
    p_h = p
    for k, (ang, w) in enumerate(zip((-0.9, 2.2), (0.0014, 0.0009))):
        L = (R - 0.003) * (0.55 if k == 0 else 0.85)
        bm = bm_box(w, L, 0.0003, 0.0048 + k * 0.0003)
        bmesh.ops.translate(bm, vec=(0, L / 2, 0), verts=bm.verts)
        bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(-ang, 3, 'Z'))
        bmesh.ops.translate(bm, vec=(0, -0.006, 0), verts=bm.verts)
        p_h.add(bm, mat("blued", (0.05, 0.07, 0.16), 0.2, 1.0))
    # pendant, crown and bow at twelve (+y)
    pend = bm_cylinder(0.0028, 0.005, 24)
    bmesh.ops.rotate(pend, verts=pend.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'X'))
    bmesh.ops.translate(pend, vec=(0, R - 0.006 + 0.002, 0), verts=pend.verts)
    p.add(pend, mat(METAL), plain_uv("metal_plain"))
    crown = bm_cylinder(0.0034, 0.0035, 36)
    for v in crown.verts:  # knurled
        a = math.atan2(v.co.y, v.co.x)
        k = 1.0 + 0.06 * (1 if int(a / (2 * math.pi) * 36) % 2 else -1)
        v.co.x *= k
        v.co.y *= k
    bmesh.ops.rotate(crown, verts=crown.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'X'))
    bmesh.ops.translate(crown, vec=(0, R - 0.006 + 0.0055, 0), verts=crown.verts)
    p.add(crown, mat(METAL), plain_uv("metal_plain"))
    bow = bm_torus(0.0075, 0.0011, 48, 10, sy=1.15)
    bmesh.ops.rotate(bow, verts=bow.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(0.15, 3, 'X'))
    bmesh.ops.translate(bow, vec=(0, R - 0.006 + 0.0135, 0), verts=bow.verts)
    p.add(bow, mat(METAL), plain_uv("metal_plain"))
    p.finish()
    tag_part("pocket_watch", "gold")


def wristwatch():
    # the Kronwell Meridian: a 40 mm steel diver, 12 mm thick, lugs and a short run of
    # bracelet each side (48 mm end to end as it lies)
    p = Part("wristwatch")
    R = 0.0195
    case = bm_cylinder(R, 0.0085, 96, -0.0012)
    for f in case.faces:
        f.smooth = abs(f.normal.z) < 0.99
    p.add(case, mat(METAL), plain_uv("metal_plain"))
    # the turning bezel: a ring (inside it, the dial), its coin edge knurled
    bezel = bm_torus(0.0179, 0.0026, 120, 10, sz=0.6)
    for v in bezel.verts:
        a = math.atan2(v.co.y, v.co.x)
        rr = math.hypot(v.co.x, v.co.y)
        if rr > 0.0195:
            k = 1.0 + (0.01 if int(a / (2 * math.pi) * 120) % 2 else 0.0)
            v.co.x *= k
            v.co.y *= k
    bmesh.ops.translate(bezel, vec=(0, 0, 0.0046), verts=bezel.verts)
    p.add(bezel, mat("bezel", (0.03, 0.06, 0.16), 0.25, 0.0))
    dial = bm_cylinder(0.0155, 0.0003, 96, 0.0047)
    p.add(dial, mat(PAPER), dial_uv("dial_wrist", 0.0155))
    for k, (ang, w) in enumerate(zip((-0.9, 2.2), (0.0016, 0.0011))):
        L = 0.0155 * (0.6 if k == 0 else 0.88)
        bm = bm_box(w, L, 0.0003, 0.0051 + k * 0.0003)
        bmesh.ops.translate(bm, vec=(0, L / 2, 0), verts=bm.verts)
        bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(-ang, 3, 'Z'))
        p.add(bm, mat(METAL), plain_uv("metal_plain"))
    crown = bm_cylinder(0.0032, 0.0035, 30)
    bmesh.ops.rotate(crown, verts=crown.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'Y'))
    bmesh.ops.translate(crown, vec=(R + 0.0016, 0, 0.0), verts=crown.verts)
    p.add(crown, mat(METAL), plain_uv("metal_plain"))
    for side in (-1, 1):  # lugs and three bracelet links each way
        for sx in (-1, 1):
            lug = bm_frustum(0.0028, 0.006, 0.0024, 0.006, 0.0045, 0.0005, 2)
            bmesh.ops.translate(lug, vec=(sx * 0.0095, side * (R + 0.0015), -0.0005), verts=lug.verts)
            p.add(lug, mat(METAL), plain_uv("metal_plain"))
        for k in range(3):
            link = bm_frustum(0.0200 - k * 0.0005, 0.0019, 0.0195 - k * 0.0005, 0.0017, 0.0036, 0.0004, 2)
            bmesh.ops.translate(link, vec=(0, side * (R + 0.0048 + k * 0.0021), -0.0012 - k * 0.0006), verts=link.verts)
            p.add(link, mat(METAL), plain_uv("metal_plain"))
    p.finish()
    tag_part("wristwatch", "steel")


def studs():
    # a pair of 5 mm diamond studs (half a carat each) in four-prong platinum baskets,
    # posts and butterfly backs, lying side by side
    p = Part("stud_earrings")
    s = Part("stud_earrings.gem")
    for x in (-0.003, 0.003):
        for k in range(4):
            a = (k + 0.5) / 4 * 2 * math.pi
            pb = bm_cylinder(0.0003, 0.0034, 8)
            bmesh.ops.translate(pb, vec=(x + math.cos(a) * 0.0022, math.sin(a) * 0.0022, 0.0006), verts=pb.verts)
            p.add(pb, mat(METAL), plain_uv("metal_plain"))
        ring = bm_torus(0.0019, 0.0003, 24, 6)
        bmesh.ops.translate(ring, vec=(x, 0, -0.0006), verts=ring.verts)
        p.add(ring, mat(METAL), plain_uv("metal_plain"))
        post = bm_cylinder(0.0004, 0.0024, 10, -0.0018)
        bmesh.ops.translate(post, vec=(x, 0, 0), verts=post.verts)
        p.add(post, mat(METAL), plain_uv("metal_plain"))
        back = bm_frustum(0.0048, 0.0042, 0.0042, 0.0036, 0.0009, 0.0003, 2)
        bmesh.ops.translate(back, vec=(x, 0, -0.0031), verts=back.verts)
        p.add(back, mat(METAL), plain_uv("metal_plain"))
        s.add(bm_brilliant(0.005, 0.0013), mat("gem", (1, 1, 1), 0.0), matrix=Matrix.Translation((x, 0, 0)))
    p.finish()
    tag_part("stud_earrings", "platinum")
    s.finish()


def sheet(name, w, l, t, front, back, edge="blank"):
    """A flat sheet: w across (x), l along (game z = Blender y), t thick; front up."""
    p = Part(name)
    bm = bm_box(w, l, t)
    p.add(bm, mat(PAPER), top_bottom_uv(front, back, edge, -w / 2, w / 2, -l / 2, l / 2))
    p.finish()


def notes():
    sheet("note_100", 0.156, 0.0663, 0.0001, "note_100_front", "note_100_back")
    sheet("note_20", 0.156, 0.0663, 0.0001, "note_20_front", "note_20_back")


def strap(name, front, back, band_slot):
    # a strap of 100 notes: 11 mm, a paper band 30 mm wide round its middle
    p = Part(name)
    w, l, t = 0.156, 0.0663, 0.0109

    def stack_uv(face, loop):
        c = loop.vert.co
        n = face.normal
        if n.z > 0.6:
            return slot_uv(front, c.x, c.y, -w / 2, w / 2, -l / 2, l / 2)
        if n.z < -0.6:
            return slot_uv(back, c.x, c.y, -w / 2, w / 2, -l / 2, l / 2, flip_a=True)
        # the edges of a hundred sheets
        a = c.x if abs(n.y) > 0.5 else c.y
        return slot_uv("note_edge", a, c.z, -w / 2, w / 2, -t / 2, t / 2)
    p.add(bm_box(w, l, t), mat(PAPER), stack_uv)
    # the band: 30 mm wide, wrapped round the short way, standing 0.15 mm proud
    bw, e = 0.030, 0.00015
    bm = bm_box(bw, l + 2 * e, t + 2 * e)
    perim = 2 * (l + t)

    def band_uv(face, loop):
        c = loop.vert.co
        n = face.normal
        # unroll round the stack: top, +y side, bottom, -y side
        if n.z > 0.6:
            s = (c.y + l / 2)
        elif n.y > 0.6:
            s = l + (t / 2 - c.z)
        elif n.z < -0.6:
            s = l + t + (l / 2 - c.y)
        elif n.y < -0.6:
            s = 2 * l + t + (c.z + t / 2)
        else:
            return slot_uv(band_slot, 0.5, 0.5, 0, 1, 0, 1)
        return slot_uv(band_slot, s, c.x, 0, perim, -bw / 2, bw / 2)
    p.add(bm, mat(PAPER), band_uv)
    p.finish()


def straps():
    strap("strap_100", "note_100_front", "note_100_back", "strap_100")
    strap("strap_20", "note_20_front", "note_20_back", "strap_20")


def cash_brick():
    # $100,000: ten straps of hundreds, stacked, shrink-wrapped with a printed label
    p = Part("cash_brick")
    w, l, t = 0.156, 0.0663, 0.0109
    for k in range(10):
        z = -0.0545 + t / 2 + k * (t + 0.0001)
        off = ((k * 7) % 3 - 1) * 0.0006

        def stack_uv(face, loop, z=z):
            c = loop.vert.co
            n = face.normal
            if n.z > 0.6:
                return slot_uv("note_100_front", c.x, c.y, -w / 2, w / 2, -l / 2, l / 2)
            if n.z < -0.6:
                return slot_uv("note_100_back", c.x, c.y, -w / 2, w / 2, -l / 2, l / 2, flip_a=True)
            a = c.x if abs(n.y) > 0.5 else c.y
            return slot_uv("note_edge", a, c.z - z, -w / 2, w / 2, -t / 2, t / 2)
        p.add(bm_box(w, l, t, z), mat(PAPER), stack_uv, matrix=Matrix.Translation((off, 0, 0)))
        bw, e = 0.030, 0.00015
        bm = bm_box(bw, l + 2 * e, t + 2 * e, z)
        bmesh.ops.translate(bm, vec=(off, 0, 0), verts=bm.verts)
        p.add(bm, mat(PAPER), lambda f, lp: slot_uv("strap_100", (lp.vert.co.y + lp.vert.co.z * 3) % 1.0, 0.5, 0, 1, 0, 1))
    # the wrap: a slightly larger rounded box of clear film, drawn as its label only
    lab = bm_box(0.064, 0.050, 0.0002, 0.0557)
    p.add(lab, mat(PAPER), top_bottom_uv("brick_label", None, "blank", -0.032, 0.032, -0.025, 0.025))
    p.finish()


def deposit_bag():
    # a night-deposit bag: 280 x 380, stuffed 60 mm, heavy canvas, zip along one end with a lock
    p = Part("deposit_bag")
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=8, use_grid_fill=True)
    for v in bm.verts:  # a pillow: soft edges, swollen middle
        x, y, z = v.co
        ex = 1 - (2 * x) ** 8
        ey = 1 - (2 * y) ** 8
        v.co.z = z * (0.25 + 0.75 * max(ex * ey, 0.0) ** 0.5)
        v.co.x *= 0.28
        v.co.y *= 0.38
        v.co.z *= 0.06
    for f in bm.faces:
        f.smooth = True
    p.add(bm, mat(PAPER), top_bottom_uv("canvas", "canvas", "canvas", -0.14, 0.14, -0.19, 0.19))
    zip_ = bm_box(0.24, 0.006, 0.003, 0.0)
    bmesh.ops.translate(zip_, vec=(0, 0.17, 0.0), verts=zip_.verts)
    p.add(zip_, mat("zip", (0.05, 0.05, 0.05), 0.5))
    lock = bm_box(0.03, 0.024, 0.008, 0.0)
    bmesh.ops.translate(lock, vec=(0.1, 0.18, 0.004), verts=lock.verts)
    p.add(lock, mat(METAL), plain_uv("metal_plain"))
    p.finish()


def papers():
    sheet("bearer_bond", 0.216, 0.279, 0.0002, "bearer_bond", "blank")
    sheet("property_deed", 0.216, 0.279, 0.0003, "property_deed", "blank")
    sheet("stock_certificate", 0.279, 0.216, 0.0002, "stock_certificate", "blank")
    sheet("rare_stamp", 0.025, 0.030, 0.0002, "rare_stamp", "blank")
    # the envelope: a 241 x 105 (#10) envelope, a little puffed by what's inside, wax seal on the back
    p = Part("sealed_envelope")
    bm = bm_box(0.241, 0.105, 0.003)
    p.add(bm, mat(PAPER), top_bottom_uv("sealed_envelope", "blank", "blank", -0.1205, 0.1205, -0.0525, 0.0525))
    flap = bmesh.new()
    a = flap.verts.new((-0.1205, 0.0525, -0.0016))
    b = flap.verts.new((0.1205, 0.0525, -0.0016))
    c = flap.verts.new((0.0, -0.01, -0.0016))
    flap.faces.new([c, b, a])
    p.add(flap, mat(PAPER), plain_uv("blank"))
    seal = bm_cylinder(0.009, 0.0015, 32, -0.0022)
    bmesh.ops.translate(seal, vec=(0, -0.008, 0), verts=seal.verts)
    for f in seal.faces:
        f.smooth = abs(f.normal.z) < 0.9
    p.add(seal, mat("wax", (0.42, 0.04, 0.05), 0.35))
    p.finish()


def gadgets():
    # a hardware wallet: 58 x 18 x 8 mm, a steel swivel cover over a black body, a small screen
    p = Part("cold_wallet")
    body = bm_frustum(0.018, 0.058, 0.018, 0.058, 0.0064, 0.0015, 3)
    p.add(body, mat("plastic", (0.04, 0.04, 0.045), 0.45))
    screen = bm_box(0.010, 0.022, 0.0002, 0.0033)
    bmesh.ops.translate(screen, vec=(0, 0.004, 0), verts=screen.verts)
    p.add(screen, mat("screen", (0.01, 0.015, 0.02), 0.08))
    for y in (-0.016, -0.022):
        btn = bm_cylinder(0.0022, 0.0008, 20, 0.0034)
        bmesh.ops.translate(btn, vec=(0, y, 0), verts=btn.verts)
        p.add(btn, mat("plastic", (0.04, 0.04, 0.045), 0.45))
    p.finish()
    cover = Part("cold_wallet.steel")
    c = bm_box(0.0196, 0.050, 0.0004, 0.0038)
    bmesh.ops.translate(c, vec=(0, -0.002, 0), verts=c.verts)
    for sx in (-1, 1):
        side = bm_box(0.0004, 0.050, 0.0072, 0.0002)
        bmesh.ops.translate(side, vec=(sx * 0.0098, -0.002, 0), verts=side.verts)
        cover.add(side, mat(METAL), plain_uv("metal_plain"))
    cover.add(c, mat(METAL), plain_uv("metal_plain"))
    pivot = bm_cylinder(0.0028, 0.0201, 24)
    bmesh.ops.rotate(pivot, verts=pivot.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'Y'))
    bmesh.ops.translate(pivot, vec=(0, -0.024, 0), verts=pivot.verts)
    cover.add(pivot, mat(METAL), plain_uv("metal_plain"))
    cover.finish()
    # a USB stick: 60 x 19 x 9, the plug's steel shell at one end, a label on top
    q = Part("flash_drive")
    body = bm_frustum(0.019, 0.046, 0.019, 0.046, 0.009, 0.0025, 3)
    bmesh.ops.translate(body, vec=(0, -0.007, 0), verts=body.verts)
    q.add(body, mat("plastic_red", (0.45, 0.04, 0.04), 0.4))
    lab = bm_box(0.014, 0.026, 0.0002, 0.0046)
    bmesh.ops.translate(lab, vec=(0, -0.008, 0), verts=lab.verts)
    q.add(lab, mat(PAPER), top_bottom_uv("drive_label", None, "blank", -0.007, 0.007, -0.021, 0.005, along_x=False))
    q.finish()
    plug = Part("flash_drive.steel")
    sh = bm_box(0.012, 0.014, 0.0045)
    bmesh.ops.translate(sh, vec=(0, 0.023, 0), verts=sh.verts)
    plug.add(sh, mat(METAL), plain_uv("metal_plain"))
    plug.finish()


def duffel():
    # a 65 cm duffel: a soft barrel 30 x 30, flat-ish bottom, end panels, two webbing
    # handles over the top, a zip down the length. Black nylon.
    p = Part("duffel_bag")
    L, R = 0.65, 0.15
    bm = bmesh.new()
    n, m = 40, 24
    rings = []
    for i in range(m + 1):
        y = -L / 2 + L * i / m
        end = min(i, m - i) / 3.0
        pinch = min(1.0, 0.82 + 0.18 * end)  # the ends draw in at the piping
        ring = []
        for j in range(n):
            a = j / n * 2 * math.pi
            x = math.cos(a) * R * pinch
            z = math.sin(a) * R * pinch
            z = max(z, -R * 0.86)  # it sits on a flattened bottom
            sag = 0.012 * math.cos(a) ** 2 * (1 - (2 * y / L) ** 2)
            ring.append(bm.verts.new((x * (1 + 0.04 * (1 - (2 * y / L) ** 2)), y, z - sag * (1 if z > 0 else 0))))
        rings.append(ring)
    for i in range(m):
        for j in range(n):
            f = bm.faces.new([rings[i][j], rings[i][(j + 1) % n], rings[i + 1][(j + 1) % n], rings[i + 1][j]])
            f.smooth = True
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[m])
    zmin = min(v.co.z for v in bm.verts)
    zmax = max(v.co.z for v in bm.verts)
    bmesh.ops.translate(bm, vec=(0, 0, -(zmin + zmax) / 2), verts=bm.verts)
    p.add(bm, mat("nylon", (0.035, 0.035, 0.04), 0.65))
    top = (zmax - zmin) / 2
    zip_ = bm_box(0.008, L * 0.8, 0.004, top - 0.001)
    p.add(zip_, mat("zip", (0.05, 0.05, 0.05), 0.5))
    for sy in (-0.12, 0.12):  # webbing handles: a strip round the barrel, a loop over the top
        web = bm_torus(R * 1.0, 0.0018, 40, 6, sx=1.03, sy=1.03, sz=1.0)
        bmesh.ops.rotate(web, verts=web.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'X'))
        bmesh.ops.scale(web, vec=(1.0, 8.0, 1.0), verts=web.verts)
        for v in web.verts:
            v.co.z = max(v.co.z, -R * 0.88)
        bmesh.ops.translate(web, vec=(0, sy, 0), verts=web.verts)
        p.add(web, mat("webbing", (0.06, 0.06, 0.07), 0.8))
    for y in (-L / 2 + 0.004, L / 2 - 0.004):  # piping round each end panel
        pipe = bm_torus(R * 0.82, 0.004, 48, 8)
        bmesh.ops.rotate(pipe, verts=pipe.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'X'))
        for v in pipe.verts:
            v.co.z = max(v.co.z, -R * 0.86)
        bmesh.ops.translate(pipe, vec=(0, y, -(zmin + zmax) / 2), verts=pipe.verts)
        p.add(pipe, mat("webbing", (0.06, 0.06, 0.07), 0.8))
    pull = bm_box(0.008, 0.022, 0.003, top + 0.002)  # the zip's pull tab
    bmesh.ops.translate(pull, vec=(0.0, 0.2, 0), verts=pull.verts)
    p.add(pull, mat(METAL), plain_uv("metal_plain"))
    for y in (-L / 2 + 0.03, L / 2 - 0.03):  # D-rings for the shoulder strap
        d = bm_torus(0.012, 0.0018, 24, 6, sx=0.8)
        bmesh.ops.rotate(d, verts=d.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'Y'))
        bmesh.ops.translate(d, vec=(R * 0.9, y, top * 0.35), verts=d.verts)
        p.add(d, mat(METAL), plain_uv("metal_plain"))
    # the shoulder strap, slack, lying over the side from ring to ring
    sb = bmesh.new()
    prev = None
    for i in range(25):
        t = i / 24
        y = (-L / 2 + 0.03) + t * (L - 0.06)
        x = R * 0.99 + 0.006 * math.sin(t * math.pi)
        z = top * 0.35 - 0.11 * math.sin(t * math.pi)
        a = sb.verts.new((x, y, z + 0.0))
        b = sb.verts.new((x + 0.0, y, z - 0.038))
        if prev:
            f = sb.faces.new([prev[0], prev[1], b, a])
            f.smooth = True
        prev = (a, b)
    bmesh.ops.solidify(sb, geom=sb.faces, thickness=0.002)
    p.add(sb, mat("webbing", (0.06, 0.06, 0.07), 0.8))
    handle = bm_torus(0.12, 0.007, 32, 8, sx=0.6, sy=1.0, sz=1.0)
    bmesh.ops.rotate(handle, verts=handle.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'X'))
    bmesh.ops.rotate(handle, verts=handle.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.pi / 2, 3, 'Z'))
    keep = [v for v in handle.verts if v.co.z < -0.01]
    bmesh.ops.delete(handle, geom=keep, context='VERTS')
    bmesh.ops.scale(handle, vec=(1, 1, 0.5), verts=handle.verts)
    bmesh.ops.translate(handle, vec=(0, 0, top - 0.025), verts=handle.verts)
    p.add(handle, mat("webbing", (0.06, 0.06, 0.07), 0.8))
    p.finish()


def pillow(sx, sy, sz, cuts=8, sharp=8, swell=0.75):
    """A stuffed bag lying flat: soft edges, swollen middle (sx across, sy along, sz thick)."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=cuts, use_grid_fill=True)
    for v in bm.verts:
        x, y, z = v.co
        ex = 1 - (2 * x) ** sharp
        ey = 1 - (2 * y) ** sharp
        v.co.z = z * ((1 - swell) + swell * max(ex * ey, 0.0) ** 0.5)
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    for f in bm.faces:
        f.smooth = True
    return bm


def atm_cassette():
    # A cash machine's currency cassette (G2: what an armored truck carries to the ATMs): a
    # grey polycarbonate box 335 x 125, 200 tall, holding 2,000 twenties on a sprung pusher,
    # a steel shutter along the top where the notes are picked out, a fold-down carry handle,
    # a keyed lock and a label window on the end, ribs moulded down the sides.
    p = Part("atm_cassette")
    L, W, H = 0.335, 0.125, 0.200
    p.add(bm_box(W, L, H), mat("cassette_grey", (0.30, 0.31, 0.33), 0.55))
    for k in range(-5, 6):  # moulded ribs along both sides
        for sx in (-1, 1):
            rib = bm_box(0.004, 0.006, H * 0.82)
            bmesh.ops.translate(rib, vec=(sx * (W / 2 + 0.002), k * 0.026, 0), verts=rib.verts)
            p.add(rib, mat("cassette_grey", (0.30, 0.31, 0.33), 0.55))
    shutter = bm_box(W * 0.78, L * 0.86, 0.003)
    bmesh.ops.translate(shutter, vec=(0, 0, H / 2 + 0.0015), verts=shutter.verts)
    p.add(shutter, mat(METAL), plain_uv("metal_plain"))
    for k in range(-6, 7):  # the shutter's slats
        sl = bm_box(W * 0.78, 0.002, 0.0012)
        bmesh.ops.translate(sl, vec=(0, k * 0.021, H / 2 + 0.0035), verts=sl.verts)
        p.add(sl, mat("cassette_dark", (0.05, 0.05, 0.055), 0.5))
    # the carry handle, folded flat at one end of the top
    for sx in (-1, 1):
        post = bm_box(0.008, 0.012, 0.012)
        bmesh.ops.translate(post, vec=(sx * 0.035, L / 2 - 0.02, H / 2 + 0.006), verts=post.verts)
        p.add(post, mat("cassette_dark", (0.05, 0.05, 0.055), 0.5))
    grip = bm_box(0.078, 0.014, 0.008)
    bmesh.ops.translate(grip, vec=(0, L / 2 - 0.02, H / 2 + 0.012), verts=grip.verts)
    p.add(grip, mat("cassette_dark", (0.05, 0.05, 0.055), 0.5))
    # the end: label window (a white card with the denomination) and the lock
    lab = bm_box(0.07, 0.002, 0.045)
    bmesh.ops.translate(lab, vec=(0, -L / 2 - 0.001, 0.03), verts=lab.verts)
    p.add(lab, mat("label_white", (0.85, 0.85, 0.82), 0.6))
    band = bm_box(0.07, 0.0022, 0.010)
    bmesh.ops.translate(band, vec=(0, -L / 2 - 0.0012, 0.045), verts=band.verts)
    p.add(band, mat("label_blue", (0.08, 0.18, 0.45), 0.6))
    lock = bm_cylinder(0.009, 0.006, 24)
    bmesh.ops.rotate(lock, cent=(0, 0, 0), matrix=Matrix.Rotation(math.radians(90), 3, "X"), verts=lock.verts)
    bmesh.ops.translate(lock, vec=(0, -L / 2 - 0.003, -0.04), verts=lock.verts)
    p.add(lock, mat(METAL), plain_uv("metal_plain"))
    p.finish()


def coin_bag():
    # A canvas coin bag as the mint and the Fed fill them: $500 in quarters (2,000 coins,
    # 11.3 kg), the neck gathered and wired shut with a lead seal, lying on its side.
    p = Part("coin_bag")
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=32, v_segments=20, radius=0.5)
    for v in bm.verts:
        x, y, z = v.co
        # a sack: flattened under its own weight, fat at the bottom (-y), narrowing to the neck (+y)
        t = (y + 0.5)  # 0 bottom .. 1 top
        neck = 1.0 - 0.72 * max(0.0, t - 0.62) / 0.38
        v.co.x = x * 0.20 * neck * (1.0 + 0.08 * (1 - t))
        v.co.z = z * 0.13 * neck
        v.co.z -= 0.012 * (1 - abs(2 * x)) if z < 0 else 0.0  # sags flat on the floor
        v.co.y = y * 0.30
        v.co.z = max(v.co.z, -0.058)
    for f in bm.faces:
        f.smooth = True
    p.add(bm, mat(PAPER), top_bottom_uv("canvas", "canvas", "canvas", -0.10, 0.10, -0.15, 0.15))
    # the gathered neck and its wire tie, the lead seal hanging off it
    neck = bm_cylinder(0.022, 0.05, 20)
    bmesh.ops.rotate(neck, cent=(0, 0, 0), matrix=Matrix.Rotation(math.radians(90), 3, "X"), verts=neck.verts)
    bmesh.ops.translate(neck, vec=(0, 0.165, 0), verts=neck.verts)
    p.add(neck, mat(PAPER), top_bottom_uv("canvas", "canvas", "canvas", -0.02, 0.02, -0.02, 0.02))
    tie = bm_torus(0.021, 0.0016, 24, 6)
    bmesh.ops.rotate(tie, cent=(0, 0, 0), matrix=Matrix.Rotation(math.radians(90), 3, "X"), verts=tie.verts)
    bmesh.ops.translate(tie, vec=(0, 0.16, 0), verts=tie.verts)
    p.add(tie, mat(METAL), plain_uv("metal_plain"))
    seal = bm_cylinder(0.007, 0.004, 16)
    bmesh.ops.translate(seal, vec=(0.0, 0.175, -0.03), verts=seal.verts)
    p.add(seal, mat("lead", (0.36, 0.37, 0.38), 0.45, 1.0))
    p.finish()


def currency_bag():
    # A tamper-evident cash bag (the kind a branch seals its pickup in): heavy white polyethylene,
    # 360 x 480, stuffed 90 mm with banded twenties, a red adhesive closure strip across the
    # top that tears to show VOID, a printed serial panel and a bar code.
    p = Part("currency_bag")
    p.add(pillow(0.36, 0.48, 0.09, cuts=10, sharp=6, swell=0.8), mat("poly_white", (0.86, 0.86, 0.84), 0.45))
    strip = bm_box(0.34, 0.03, 0.002)
    bmesh.ops.translate(strip, vec=(0, 0.205, 0.01), verts=strip.verts)
    p.add(strip, mat("tamper_red", (0.62, 0.05, 0.04), 0.5))
    panel = bm_box(0.15, 0.06, 0.001)
    bmesh.ops.translate(panel, vec=(-0.07, 0.12, 0.046), verts=panel.verts)
    p.add(panel, mat("label_white", (0.85, 0.85, 0.82), 0.6))
    for k in range(18):  # a bar code
        bar = bm_box(0.0015 + 0.0015 * ((k * 5) % 3), 0.03, 0.0005)
        bmesh.ops.translate(bar, vec=(-0.13 + k * 0.007, 0.12, 0.047), verts=bar.verts)
        p.add(bar, mat("cassette_dark", (0.05, 0.05, 0.055), 0.5))
    p.finish()


for build in (kilobar, bar400, ingot100, silver_bar, platinum_bar, nugget, coins, solitaire, gold_band, cuban_link, pearl,
              tennis_link, pocket_watch, wristwatch, studs, notes, straps, cash_brick, deposit_bag, papers, gadgets, duffel,
              atm_cassette, coin_bag, currency_bag):
    build()

# drop helper objects
for o in list(bpy.data.objects):
    if o.name.startswith("_tmp"):
        bpy.data.objects.remove(o)

# report sizes against valuables.txt (Blender x, z, y = game x, y, z)
for o in SC.objects:
    me = o.data
    xs = [v.co.x for v in me.vertices]
    ys = [v.co.y for v in me.vertices]
    zs = [v.co.z for v in me.vertices]
    print("%-28s %6.1f x %5.1f x %6.1f mm  %6d tris" % (o.name, (max(xs) - min(xs)) * 1000, (max(zs) - min(zs)) * 1000,
                                                     (max(ys) - min(ys)) * 1000, sum(len(p.vertices) - 2 for p in me.polygons)))

path = os.path.join(OUT, "valuables_kit.gltf")
bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", export_yup=True, export_apply=True,
                          export_texcoords=True, export_normals=True, export_materials="EXPORT", export_image_format="NONE")

# the two texture sets: point the paper and metal materials at the atlases
with open(path) as f:
    g = json.load(f)
g.setdefault("images", [])
g.setdefault("textures", [])
g["samplers"] = [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}]


def tex(uri):
    g["images"].append({"uri": uri})
    g["textures"].append({"sampler": 0, "source": len(g["images"]) - 1})
    return {"index": len(g["textures"]) - 1}


for m in g.get("materials", []):
    if m.get("name") == PAPER:
        m["pbrMetallicRoughness"] = {"baseColorTexture": tex("paper.png"), "metallicRoughnessTexture": tex("paper_arm.png"),
                                     "metallicFactor": 1.0, "roughnessFactor": 1.0}
    elif m.get("name") == METAL:
        m["pbrMetallicRoughness"] = {"baseColorTexture": tex("metal_white.png"), "metallicRoughnessTexture": tex("metal_arm.png"),
                                     "metallicFactor": 1.0, "roughnessFactor": 1.0}
        m["normalTexture"] = tex("metal_normal.png")
with open(path, "w") as f:
    json.dump(g, f, indent=1)
print("wrote", path, len(g["nodes"]), "nodes")
