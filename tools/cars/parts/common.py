"""Shared helpers for the parts library (Blender, Z up: X across the car, Y back to front, Z up)."""
import bpy, bmesh, math
from mathutils import Vector, Matrix
def mat(name, rgb, metal=0.0, rough=.5):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb, 1); m.metallic = metal; m.roughness = rough
    return m
def box(bm, c, s):
    r = bmesh.ops.create_cube(bm, size=1)['verts']
    for v in r: v.co = Vector((c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2]))
def rbox(bm, c, s, r=.01, seg=3):
    """A box with rounded edges (moulded plastic, cast metal): radius r, seg segments."""
    res = bmesh.ops.create_cube(bm, size=1)
    vs = res['verts']
    for v in vs: v.co = Vector((c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2]))
    es = list({e for v in vs for e in v.link_edges})
    bmesh.ops.bevel(bm, geom=es, offset=min(r, min(s) * .45), segments=seg, affect='EDGES', profile=.5)
def cyl(bm, a, b, r, seg=16):
    a, b = Vector(a), Vector(b); d = b - a
    res = bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=d.length)
    rot = d.normalized().to_track_quat('Z', 'Y').to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation((a + b) / 2) @ rot, verts=res['verts'])
def sphere(bm, c, r):
    res = bmesh.ops.create_uvsphere(bm, u_segments=12, v_segments=8, radius=r)
    bmesh.ops.translate(bm, vec=Vector(c), verts=res['verts'])
def sweep(bm, pts, profile, side, closed=False):
    """A profile (list of (across, out) points) swept along pts; `side` is the fixed across direction (belts,
    straps) so the strip never twists."""
    pts = [Vector(p) for p in pts]; side = Vector(side).normalized(); rings = []
    n = len(pts)
    for i, p in enumerate(pts):
        a = pts[(i - 1) % n] if (closed or i > 0) else p; b = pts[(i + 1) % n] if (closed or i < n - 1) else p
        t = (b - a).normalized(); out = t.cross(side).normalized()
        rings.append([bm.verts.new(p + side * q[0] + out * q[1]) for q in profile])
    m = len(profile)
    for i in range(n if closed else n - 1):
        r0, r1 = rings[i], rings[(i + 1) % n]
        for k in range(m):
            try: bm.faces.new((r0[k], r0[(k + 1) % m], r1[(k + 1) % m], r1[k]))
            except ValueError: pass
def belt_path(pulleys, axis, step=.006):
    """The path of a belt wrapped outside round pulleys [(centre, radius)] given in travel order (all in one plane
    square to axis): tangent runs and the arcs round each pulley."""
    d = Vector(axis).normalized(); u = d.orthogonal().normalized(); v = d.cross(u)
    C = [(Vector(c), r) for c, r in pulleys]; o = sum((c for c, _ in C), Vector()) / len(C)
    to2 = lambda q: ((q - o).dot(u), (q - o).dot(v))
    P = [(to2(c), r) for c, r in C]
    area = sum(P[i][0][0] * P[(i + 1) % len(P)][0][1] - P[(i + 1) % len(P)][0][0] * P[i][0][1] for i in range(len(P)))
    sgn = 1 if area > 0 else -1
    tang = []
    for i in range(len(P)):
        (x0, y0), r0 = P[i]; (x1, y1), r1 = P[(i + 1) % len(P)]
        th = math.atan2(y1 - y0, x1 - x0); L = math.hypot(x1 - x0, y1 - y0)
        a = th - sgn * math.acos(max(-1, min(1, (r0 - r1) / L)))
        tang.append((a, (x0 + r0 * math.cos(a), y0 + r0 * math.sin(a)), (x1 + r1 * math.cos(a), y1 + r1 * math.sin(a))))
    out = []
    for i in range(len(P)):
        a_in = tang[i - 1][0]; a_out = tang[i][0]; (cx, cy), r = P[i]
        da = (a_out - a_in) % (2 * math.pi) if sgn > 0 else -((a_in - a_out) % (2 * math.pi))
        k = max(2, int(abs(da) * r / step))
        for j in range(k + 1):
            a = a_in + da * j / k; out.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        (ax, ay), (bx, by) = tang[i][1], tang[i][2]
        L = math.hypot(bx - ax, by - ay); k = max(1, int(L / .03))
        for j in range(1, k): out.append((ax + (bx - ax) * j / k, ay + (by - ay) * j / k))
    return [o + u * x + v * y for x, y in out]
def part(name, build, m):
    bm = bmesh.new(); build(bm)
    for f in bm.faces: f.smooth = True
    for e in bm.edges:                                   # hard edges stay hard (cylinder caps, box corners), curves smooth
        if not e.is_manifold or e.calc_face_angle(0) > math.radians(35): e.smooth = False
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); ob.data.materials.append(m); bpy.context.scene.collection.objects.link(ob); return ob

def shoot(path, at=(0, 0, 0), eye=(.55, -.85, .30), size=(900, 600)):
    sc = bpy.context.scene; sc.render.engine = 'BLENDER_WORKBENCH'; sh = sc.display.shading
    sh.light = 'STUDIO'; sh.color_type = 'MATERIAL'; sh.show_cavity = True; sh.show_specular_highlight = True
    sc.render.resolution_x, sc.render.resolution_y = size
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); sc.collection.objects.link(cam); sc.camera = cam
    aim = bpy.data.objects.new('aim', None); aim.location = at; sc.collection.objects.link(aim)
    cam.location = [a + e for a, e in zip(at, eye)]
    t = cam.constraints.new('TRACK_TO'); t.target = aim; t.track_axis = 'TRACK_NEGATIVE_Z'; t.up_axis = 'UP_Y'
    sc.render.filepath = path; bpy.ops.render.render(write_still=True)
def clear():
    for ob in list(bpy.data.objects): bpy.data.objects.remove(ob)
