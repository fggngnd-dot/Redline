"""Builds Redline's guns in Blender (headless) and bakes contact shading into them.

    python tools/blender/make_guns.py -- assets/models/guns [name ...]
    (or: blender -b -P tools/blender/make_guns.py -- assets/models/guns)

Gunplay G4. Each gun is a parody of a real type (see the gunplay plan doc's
roster and reference board): real proportions, its own name and details.
Modelled from primitives with bevels and boolean cuts (ejection ports,
lightening cuts, serrations, flutes) so edges catch the light. Cycles bakes
ambient occlusion into the vertex colours, so every model needs no texture
at all (no texture layers used: the engine caps them at 256).

Every gun is exported as <out>/<name>.glb with two mesh nodes the game loads
with different shading: "<name>_metal" (steel, aluminium, brass) and
"<name>_plain" (polymer, wood, rubber, glass). Colours are material factors,
multiplied in the game by the baked occlusion (COLOR_0).

Space: authored in game space (metres): origin at the grip where the palm
closes, +Z out of the muzzle, +Y up, +X the holder's left. The helper G()
turns that into Blender's Z-up (glTF export turns it back).
Muzzle and ejection points are printed for game/src/combat/WeaponMeshes.cpp.
"""
import math
import os
import sys

import bpy

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "guns"
ONLY = set(argv[1:])


def G(x, y, z):
    """Game space (x left, y up, z forward) -> Blender (x, -z, y)... with forward = -Y."""
    return (x, -z, y)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 48
    sc.view_settings.view_transform = "Standard"


# --- Materials: (colour sRGB, roughness, metal) and which node they go to ---
MATS = {
    "polymer": ((0.045, 0.045, 0.048), 0.62, 0.0),
    "polymer_tan": ((0.42, 0.36, 0.26), 0.66, 0.0),
    "rubber": ((0.03, 0.03, 0.03), 0.85, 0.0),
    "blued": ((0.07, 0.075, 0.085), 0.34, 1.0),
    "parkerized": ((0.11, 0.11, 0.1), 0.55, 1.0),
    "nitride": ((0.05, 0.05, 0.055), 0.4, 1.0),
    "steel": ((0.48, 0.48, 0.5), 0.3, 1.0),
    "bore": ((0.02, 0.02, 0.02), 0.5, 1.0),
    "brass": ((0.78, 0.6, 0.3), 0.3, 1.0),
    "alu_black": ((0.06, 0.06, 0.065), 0.45, 1.0),
    "walnut": ((0.3, 0.15, 0.07), 0.45, 0.0),
    "birch": ((0.52, 0.3, 0.14), 0.5, 0.0),
    "glass": ((0.08, 0.12, 0.1), 0.05, 0.0),
    "sight_white": ((0.9, 0.9, 0.86), 0.5, 0.0),
    "sight_orange": ((0.95, 0.45, 0.05), 0.5, 0.0),
    "red_bakelite": ((0.32, 0.08, 0.05), 0.45, 0.0),
    "stainless": ((0.62, 0.62, 0.6), 0.26, 1.0),
    "satin_nickel": ((0.55, 0.54, 0.5), 0.38, 1.0),
    "stun_yellow": ((0.92, 0.74, 0.04), 0.55, 0.0),
    "grip_rubber": ((0.06, 0.06, 0.06), 0.9, 0.0),
    "od_green": ((0.24, 0.26, 0.17), 0.7, 0.0),
    "fde": ((0.55, 0.45, 0.32), 0.65, 0.0),
}
METAL_GROUP = {"blued", "parkerized", "nitride", "steel", "bore", "brass", "alu_black", "stainless", "satin_nickel"}


def part(op, mname, bevel=0.0, segs=2, **kw):
    op(**kw)
    o = bpy.context.active_object
    o["mat"] = mname
    if bevel > 0:
        m = o.modifiers.new("bevel", "BEVEL")
        m.width = bevel
        m.segments = segs
        m.limit_method = "ANGLE"
        m.angle_limit = math.radians(35)
    return o


def box(mname, c, size, bevel=0.0015, rot=(0, 0, 0), segs=2):
    """A box centred at game point c with game size (x, y, z), rotated (rx, ry, rz) in game axes (radians)."""
    o = part(bpy.ops.mesh.primitive_cube_add, mname, bevel, segs, size=1.0, location=G(*c))
    o.scale = (size[0], size[2], size[1])
    o.rotation_euler = (rot[0], -rot[2], rot[1])  # game x / y / z -> Blender x, z(up), -y
    o.rotation_mode = "XZY"
    bpy.ops.object.transform_apply(scale=True, rotation=True, location=False)
    return o


def cyl_z(mname, c, r, length, verts=24, bevel=0.0, r2=None):
    """A cylinder (or cone, r2) along game +Z centred at c."""
    if r2 is None:
        o = part(bpy.ops.mesh.primitive_cylinder_add, mname, bevel, vertices=verts, radius=r, depth=length,
                 location=G(*c), rotation=(math.pi / 2, 0, 0))
    else:
        o = part(bpy.ops.mesh.primitive_cone_add, mname, bevel, vertices=verts, radius1=r2, radius2=r, depth=length,
                 location=G(*c), rotation=(math.pi / 2, 0, 0))
    bpy.ops.object.transform_apply(rotation=True, location=False)
    return o


def cyl_x(mname, c, r, length, verts=16, bevel=0.0):
    """A cylinder across the gun (pins, screws, cross bolts)."""
    o = part(bpy.ops.mesh.primitive_cylinder_add, mname, bevel, vertices=verts, radius=r, depth=length,
             location=G(*c), rotation=(0, math.pi / 2, 0))
    bpy.ops.object.transform_apply(rotation=True, location=False)
    return o


def cyl_y(mname, c, r, length, verts=16, bevel=0.0):
    o = part(bpy.ops.mesh.primitive_cylinder_add, mname, bevel, vertices=verts, radius=r, depth=length, location=G(*c))
    return o


def sphere(mname, c, r, segs=16, scale=(1, 1, 1)):
    o = part(bpy.ops.mesh.primitive_uv_sphere_add, mname, 0.0, segments=segs, ring_count=max(8, segs // 2), radius=r,
             location=G(*c))
    o.scale = (scale[0], scale[2], scale[1])
    bpy.ops.object.transform_apply(scale=True, location=False)
    return o


def torus_x(mname, c, major, minor, rot_x=0.0, segs=32):
    """A ring standing in the gun's plane (trigger guards, loops)."""
    o = part(bpy.ops.mesh.primitive_torus_add, mname, 0.0, major_segments=segs, minor_segments=10, major_radius=major,
             minor_radius=minor, location=G(*c), rotation=(0, math.pi / 2, 0))
    o.rotation_euler.rotate_axis("Z", 0)
    bpy.ops.object.transform_apply(rotation=True, location=False)
    if rot_x:
        o.rotation_euler = (rot_x, 0, 0)
        bpy.ops.object.transform_apply(rotation=True, location=False)
    return o


def profile(mname, pts, width, c_x=0.0, bevel=0.0012):
    """Extrudes a side profile (game (z, y) points, in order) across the gun, `width` wide.
    Stocks, grips, receivers and magazines are drawn this way, like a gunsmith's side view."""
    mesh = bpy.data.meshes.new("profile")
    verts = []
    n = len(pts)
    for side in (-0.5, 0.5):
        for z, y in pts:
            verts.append(G(c_x + side * width, y, z))
    faces = [list(range(n - 1, -1, -1)), list(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append([i, j, n + j, n + i])
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    o = bpy.data.objects.new("profile", mesh)
    bpy.context.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    o["mat"] = mname
    # Normals out, then bevelled edges.
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    if bevel > 0:
        m = o.modifiers.new("bevel", "BEVEL")
        m.width = bevel
        m.segments = 2
        m.limit_method = "ANGLE"
        m.angle_limit = math.radians(30)
    return o


def cut(target, cutter):
    """Boolean difference; the cutter is removed."""
    m = target.modifiers.new("cut", "BOOLEAN")
    m.operation = "DIFFERENCE"
    m.object = cutter
    m.solver = "EXACT"
    bpy.context.view_layer.objects.active = target
    for mod in list(target.modifiers):
        bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)
    return target


def cutter_box(c, size, rot=(0, 0, 0)):
    o = box("cut", c, size, bevel=0.0, rot=rot)
    return o


def apply_mods(o):
    bpy.context.view_layer.objects.active = o
    for mod in list(o.modifiers):
        bpy.ops.object.modifier_apply(modifier=mod.name)


def serrations(mname, target, z0, z1, count, y, h, depth, width, slant=0.0):
    """Cuts slide serrations (grip grooves) into both flanks of `target`."""
    for i in range(count):
        z = z0 + (z1 - z0) * i / max(1, count - 1)
        for side in (-1, 1):
            c = cutter_box((side * width * 0.5, y, z), (depth * 2, h, 0.0012), rot=(slant, 0, 0))
            cut(target, c)


# --- Finishing: join by shading group, bake AO into vertex colours, export ---

def finish(name, muzzle, ejection):
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in objs:
        apply_mods(o)
    groups = {"metal": [], "plain": []}
    for o in objs:
        groups["metal" if o["mat"] in METAL_GROUP else "plain"].append(o)
    # Materials.
    mats = {}
    for key, (col, rough, metal) in MATS.items():
        m = bpy.data.materials.new(key)
        m.use_nodes = True
        bsdf = m.node_tree.nodes["Principled BSDF"]
        lin = [c ** 2.2 for c in col]
        bsdf.inputs["Base Color"].default_value = (*lin, 1.0)
        bsdf.inputs["Roughness"].default_value = rough
        bsdf.inputs["Metallic"].default_value = metal
        mats[key] = m
    for o in objs:
        o.data.materials.clear()
        o.data.materials.append(mats[o["mat"]])
    joined = []
    for g, lst in groups.items():
        if not lst:
            continue
        bpy.ops.object.select_all(action="DESELECT")
        for o in lst:
            o.select_set(True)
        bpy.context.view_layer.objects.active = lst[0]
        if len(lst) > 1:
            bpy.ops.object.join()
        j = bpy.context.active_object
        j.name = name + "_" + g
        j.data.name = name + "_" + g
        # Smooth where it's curved, crisp where it's cut.
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(40), keep_sharp_edges=True)
        joined.append(j)
    # Ambient occlusion into the vertex colours (both parts see each other).
    sc = bpy.context.scene
    sc.cycles.samples = 64
    sc.render.bake.target = "VERTEX_COLORS"
    for j in joined:
        if not j.data.color_attributes:
            j.data.color_attributes.new("AO", "BYTE_COLOR", "POINT")
        j.data.color_attributes.active_color = j.data.color_attributes[0]
    for j in joined:
        bpy.ops.object.select_all(action="DESELECT")
        j.select_set(True)
        bpy.context.view_layer.objects.active = j
        sc.world = sc.world or bpy.data.worlds.new("w")
        bpy.ops.object.bake(type="AO")
        # Lift it: the game's own lighting adds its shading on top.
        ca = j.data.color_attributes[0]
        for d in ca.data:
            v = d.color[0]
            v = 0.35 + 0.65 * v
            d.color = (v, v, v, 1.0)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.object.select_all(action="SELECT")
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
              export_normals=True, export_texcoords=False, export_materials="EXPORT")
    try:
        bpy.ops.export_scene.gltf(export_vertex_color="ACTIVE", **kw)
    except TypeError:
        bpy.ops.export_scene.gltf(export_colors=True, **kw)
    tris = sum(len(p.vertices) - 2 for j in joined for p in j.data.polygons)
    print(f"{name}: {tris} triangles  muzzle {muzzle}  ejection {ejection}")


# --- The guns ------------------------------------------------------------

def glockenspiel():
    """Glockenspiel G19: a compact polymer striker pistol (9 mm, 15+1, 18.5 cm)."""
    bore = 0.066
    # Slide: 17.4 cm, flat sides, top edges bevelled, a chamfered nose.
    slide = box("nitride", (0, bore + 0.002, 0.045), (0.0255, 0.029, 0.174), bevel=0.0022)
    cut(slide, cutter_box((0, bore + 0.02, 0.132), (0.04, 0.02, 0.02), rot=(-0.6, 0, 0)))  # nose chamfer
    cut(slide, cutter_box((-0.006, bore + 0.0165, 0.056), (0.016, 0.006, 0.034)))       # ejection port
    serrations("nitride", slide, -0.037, -0.013, 7, bore + 0.002, 0.022, 0.0012, 0.0255)
    # Barrel hood and chamber showing in the port, the muzzle crown.
    box("steel", (0, bore + 0.009, 0.056), (0.0112, 0.006, 0.033), bevel=0.001)
    cyl_z("steel", (0, bore + 0.002, 0.131), 0.0068, 0.008)
    cyl_z("bore", (0, bore + 0.002, 0.134), 0.0045, 0.004)
    # Extractor, striker plate, sights (white-dot front, U-notch rear).
    box("steel", (-0.0128, bore + 0.009, 0.06), (0.0012, 0.004, 0.016))
    box("polymer", (0, bore + 0.002, -0.0418), (0.02, 0.022, 0.002), bevel=0.0008)
    box("steel", (0, bore + 0.0185, 0.122), (0.0026, 0.0045, 0.006), bevel=0.0006)
    cyl_z("sight_white", (0, bore + 0.0205, 0.1252), 0.0009, 0.0008, verts=10)
    rear = box("steel", (0, bore + 0.0182, -0.032), (0.012, 0.0042, 0.006), bevel=0.0006)
    cut(rear, cutter_box((0, bore + 0.021, -0.032), (0.0034, 0.004, 0.01)))
    # Frame: dust cover with a three-slot rail, trigger guard, the grip raked 22 degrees.
    frame = profile("polymer", [(-0.042, bore - 0.012), (0.132, bore - 0.012), (0.132, bore - 0.026), (0.075, bore - 0.03),
                                (0.06, bore - 0.034), (0.02, bore - 0.034), (0.006, bore - 0.03), (-0.03, bore - 0.03),
                                (-0.046, bore - 0.02)], 0.023, bevel=0.0018)
    for i in range(3):
        cut(frame, cutter_box((0, bore - 0.028, 0.09 + i * 0.012), (0.03, 0.004, 0.004)))
    # Grip: 22 degrees of rake, 4.9 cm front to back, finger grooves, a backstrap hump.
    grip = profile("polymer", [(-0.046, bore - 0.024), (0.006, bore - 0.03), (0.004, bore - 0.04), (-0.006, 0.004),
                               (-0.016, -0.026), (-0.023, -0.04), (-0.07, -0.04), (-0.064, -0.012), (-0.056, 0.024),
                               (-0.058, bore - 0.026), (-0.064, bore - 0.014)], 0.0285, bevel=0.0035)
    for i in range(3):
        cut(grip, cyl_x("cut", (0, 0.016 - i * 0.017, 0.002 - i * 0.0068), 0.0042, 0.05))
    # A slightly sunk texture panel on each side.
    for side in (-1, 1):
        cut(grip, cutter_box((side * 0.0145, -0.005, -0.036), (0.0012, 0.05, 0.03), rot=(0.38, 0, 0)))
    # Magazine base plate, flush with the bottom of the grip.
    box("polymer", (0, -0.0425, -0.046), (0.0262, 0.005, 0.047), bevel=0.0015)
    # Trigger guard (squared, undercut) and the safe-action trigger with its blade.
    guard = profile("polymer", [(0.002, bore - 0.03), (0.06, bore - 0.034), (0.058, bore - 0.052), (0.05, bore - 0.06),
                                (0.004, bore - 0.06), (-0.002, bore - 0.05)], 0.0105, bevel=0.0015)
    cut(guard, profile("cut", [(0.004, bore - 0.034), (0.052, bore - 0.036), (0.052, bore - 0.05), (0.046, bore - 0.055),
                               (0.008, bore - 0.055), (0.004, bore - 0.05)], 0.03))
    box("polymer", (0, bore - 0.044, 0.024), (0.006, 0.018, 0.005), bevel=0.0015, rot=(0.25, 0, 0))
    box("steel", (0, bore - 0.042, 0.027), (0.0016, 0.01, 0.0025))
    # Takedown lever, slide stop, magazine catch, pins.
    box("steel", (0.0122, bore - 0.017, 0.075), (0.0016, 0.004, 0.012), bevel=0.0005)
    box("steel", (0.0128, bore - 0.021, 0.035), (0.0018, 0.0035, 0.018), bevel=0.0006)
    box("polymer", (0.0125, bore - 0.034, 0.008), (0.0028, 0.008, 0.007), bevel=0.001)
    for z, y in ((0.02, bore - 0.022), (-0.016, bore - 0.024), (0.06, bore - 0.028)):
        cyl_x("steel", (0, y, z), 0.0016, 0.0242)
    finish("glockenspiel_g19", (0, bore + 0.002, 0.14), (-0.01, bore + 0.016, 0.05))


def uzi():
    """Uzi Does It: a compact open-bolt SMG with the magazine in the grip (9 mm, 32)."""
    bore = 0.07
    # Stamped receiver: a long box with ribbed sides, the cocking knob on top.
    rec = box("parkerized", (0, bore + 0.004, 0.06), (0.042, 0.052, 0.3), bevel=0.003)
    for i in range(6):
        cut(rec, cutter_box((0, bore + 0.004, -0.04 + i * 0.04), (0.05, 0.004, 0.022)))
    cut(rec, cutter_box((-0.02, bore + 0.012, 0.06), (0.008, 0.014, 0.05)))  # ejection port, right side
    box("parkerized", (0, bore + 0.034, 0.03), (0.028, 0.01, 0.07), bevel=0.0015)  # top cover
    cyl_y("steel", (0, bore + 0.044, 0.05), 0.0055, 0.012)                         # cocking knob
    cyl_y("steel", (0, bore + 0.051, 0.05), 0.0068, 0.004)
    # Barrel nut and barrel.
    cyl_z("parkerized", (0, bore, 0.218), 0.017, 0.016, bevel=0.0015)
    for i in range(16):
        a = i / 16 * 2 * math.pi
        box("parkerized", (math.cos(a) * 0.017, bore + math.sin(a) * 0.017, 0.218), (0.003, 0.003, 0.012))
    cyl_z("steel", (0, bore, 0.236), 0.0095, 0.03)
    cyl_z("bore", (0, bore, 0.251), 0.0045, 0.003)
    # Sights: protected front post, rear flip aperture.
    front = box("parkerized", (0, bore + 0.038, 0.19), (0.026, 0.022, 0.012), bevel=0.001)
    cut(front, cutter_box((0, bore + 0.042, 0.19), (0.018, 0.016, 0.02)))
    box("steel", (0, bore + 0.038, 0.19), (0.002, 0.012, 0.003))
    rear = box("parkerized", (0, bore + 0.038, -0.07), (0.026, 0.02, 0.012), bevel=0.001)
    cut(rear, cyl_z("cut", (0, bore + 0.042, -0.07), 0.002, 0.03, verts=10))
    # Pistol grip with the magazine through it, grip safety at the back.
    grip = profile("polymer", [(-0.01, bore - 0.02), (0.045, bore - 0.02), (0.04, -0.09), (-0.012, -0.095),
                               (-0.024, -0.05), (-0.022, bore - 0.03)], 0.034, bevel=0.0035)
    for i in range(7):
        for side in (-1, 1):
            cut(grip, cutter_box((side * 0.017, -0.06 + i * 0.012, 0.016), (0.003, 0.003, 0.034)))
    box("parkerized", (0, -0.04, -0.022), (0.022, 0.06, 0.008), bevel=0.0015, rot=(-0.08, 0, 0))  # grip safety
    box("parkerized", (0, -0.17, 0.02), (0.026, 0.15, 0.034), bevel=0.0015)                    # magazine
    box("parkerized", (0, -0.248, 0.02), (0.03, 0.008, 0.038), bevel=0.0015)
    # Trigger guard, trigger, selector.
    guard = profile("parkerized", [(0.045, bore - 0.02), (0.1, bore - 0.02), (0.1, bore - 0.06), (0.085, bore - 0.072),
                                   (0.045, bore - 0.072)], 0.012, bevel=0.0012)
    cut(guard, profile("cut", [(0.05, bore - 0.026), (0.094, bore - 0.026), (0.094, bore - 0.06), (0.082, bore - 0.066),
                               (0.05, bore - 0.066)], 0.03))
    box("steel", (0, bore - 0.044, 0.062), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.25, 0, 0))
    cyl_x("steel", (0.018, bore - 0.01, 0.03), 0.006, 0.005)
    # Folding stock (folded under the receiver), its hinge and butt plate.
    cyl_x("steel", (0, bore - 0.02, -0.09), 0.008, 0.044)
    for side in (-1, 1):
        box("steel", (side * 0.019, bore - 0.03, 0.02), (0.004, 0.006, 0.22), bevel=0.001)
    box("steel", (0, bore - 0.03, 0.13), (0.042, 0.012, 0.006), bevel=0.001)
    finish("uzi_does_it", (0, bore, 0.252), (-0.022, bore + 0.012, 0.06))


def kalashnicough():
    """Kalashni-Cough AK: AK-pattern rifle (7.62x39, 30), laminated wood, stamped receiver."""
    bore = 0.072
    # Receiver with its dust cover (ribbed), the rivets, the safety lever.
    rec = box("blued", (0, bore - 0.01, 0.07), (0.038, 0.05, 0.25), bevel=0.0025)
    cut(rec, cutter_box((-0.02, bore + 0.006, 0.105), (0.01, 0.022, 0.08)))  # ejection port
    cover = box("blued", (0, bore + 0.022, 0.05), (0.034, 0.016, 0.24), bevel=0.006, segs=3)
    for i in range(6):
        box("blued", (0, bore + 0.031, -0.02 + i * 0.012), (0.03, 0.002, 0.004))
    for z in (-0.02, 0.0, 0.09, 0.16):
        for side in (-1, 1):
            cyl_x("steel", (side * 0.0195, bore - 0.025, z), 0.0025, 0.002, verts=10)
    box("blued", (0.0195, bore - 0.0, 0.08), (0.003, 0.01, 0.13), bevel=0.001, rot=(0.12, 0, 0))  # safety lever
    box("steel", (-0.02, bore + 0.005, 0.14), (0.01, 0.008, 0.02), bevel=0.002)                   # charging handle
    # Barrel, front trunnion, gas block and tube, front sight, slant brake.
    cyl_z("blued", (0, bore, 0.43), 0.0085, 0.42)
    box("blued", (0, bore + 0.018, 0.32), (0.022, 0.022, 0.05), bevel=0.002)  # rear sight block
    cyl_z("blued", (0, bore + 0.028, 0.395), 0.011, 0.25, bevel=0.0008)       # gas tube
    box("blued", (0, bore + 0.018, 0.52), (0.024, 0.04, 0.04), bevel=0.003)    # gas block
    fs = box("blued", (0, bore + 0.03, 0.6), (0.02, 0.05, 0.03), bevel=0.0015)
    cut(fs, cutter_box((0, bore + 0.045, 0.6), (0.014, 0.025, 0.04)))
    box("steel", (0, bore + 0.04, 0.6), (0.002, 0.016, 0.002))
    brake = cyl_z("blued", (0, bore, 0.64), 0.0105, 0.04, bevel=0.001)
    cut(brake, cutter_box((0.008, bore + 0.006, 0.655), (0.02, 0.02, 0.02), rot=(0.6, 0, 0)))
    cyl_z("bore", (0, bore, 0.661), 0.004, 0.003)
    # Wooden handguard (lower), upper handguard over the gas tube, with the retainer.
    hg = profile("birch", [(0.2, bore - 0.012), (0.43, bore - 0.012), (0.43, bore - 0.03), (0.415, bore - 0.04),
                           (0.22, bore - 0.04), (0.2, bore - 0.03)], 0.045, bevel=0.004)
    for i in range(4):
        cut(hg, cutter_box((0, bore - 0.035, 0.24 + i * 0.05), (0.05, 0.006, 0.03)))
    cyl_z("birch", (0, bore + 0.028, 0.37), 0.016, 0.16, bevel=0.002)
    box("blued", (0, bore - 0.01, 0.198), (0.048, 0.04, 0.008), bevel=0.001)
    # Pistol grip (bakelite red-brown), trigger guard, trigger, magazine (steel, curved).
    profile("red_bakelite", [(0.02, bore - 0.035), (0.05, bore - 0.035), (0.03, -0.09), (0.0, -0.1), (-0.02, -0.07),
                             (-0.01, bore - 0.04)], 0.03, bevel=0.004)
    guard = profile("blued", [(0.05, bore - 0.035), (0.11, bore - 0.035), (0.11, bore - 0.07), (0.05, bore - 0.07)],
                    0.01, bevel=0.0012)
    cut(guard, profile("cut", [(0.055, bore - 0.036), (0.105, bore - 0.036), (0.105, bore - 0.066), (0.055, bore - 0.066)],
                       0.03))
    box("steel", (0, bore - 0.05, 0.075), (0.005, 0.022, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    # The curved 30-round magazine (a banana: the cartridges' taper bends it forward), its ribs.
    front, back = [], []
    for k in range(13):
        t = k / 12
        zc, yc = 0.152 + 0.085 * t * t, bore - 0.032 - 0.2 * t
        ang = math.atan2(0.17 * t, 0.2)  # the slope of the centre line
        hw = 0.034 - 0.004 * t
        front.append((zc + hw * math.cos(ang), yc + hw * math.sin(ang)))
        back.append((zc - hw * math.cos(ang), yc - hw * math.sin(ang)))
    mag = profile("blued", front + back[::-1], 0.026, bevel=0.002)
    for k in (3, 6, 9):
        t = k / 12
        box("blued", (0, bore - 0.032 - 0.2 * t, 0.152 + 0.085 * t * t), (0.028, 0.004, 0.06), bevel=0.001,
            rot=(-math.atan2(0.17 * t, 0.2), 0, 0))
    # Stock: laminated wood, butt plate.
    profile("birch", [(-0.055, bore + 0.01), (-0.055, bore - 0.04), (-0.12, bore - 0.05), (-0.31, bore - 0.11),
                      (-0.34, bore - 0.11), (-0.34, bore + 0.0), (-0.3, bore + 0.01)], 0.04, bevel=0.005)
    box("blued", (0, bore - 0.055, -0.343), (0.042, 0.13, 0.006), bevel=0.002, rot=(0.0, 0, 0))
    finish("kalashnicough_ak", (0, bore, 0.662), (-0.022, bore + 0.01, 0.1))


def mossbird(name="mossbird_500"):
    """Mossbird 500: a pump 12-gauge (5+1), black synthetic, tang safety, bead sight."""
    bore = 0.075
    rec = box("alu_black", (0, bore - 0.012, 0.05), (0.036, 0.06, 0.2), bevel=0.004)
    cut(rec, cutter_box((-0.02, bore - 0.004, 0.06), (0.01, 0.024, 0.07)))  # ejection port
    cut(rec, cutter_box((0, bore - 0.045, 0.06), (0.024, 0.02, 0.08)))      # loading port underneath
    box("steel", (0, bore + 0.019, -0.028), (0.012, 0.004, 0.018), bevel=0.001)  # tang safety
    cyl_z("blued", (0, bore, 0.42), 0.0115, 0.56)                                # barrel
    box("blued", (0, bore + 0.012, 0.42), (0.006, 0.004, 0.55), bevel=0.0008)    # vent rib
    sphere("brass", (0, bore + 0.017, 0.69), 0.0025)                              # bead
    cyl_z("bore", (0, bore, 0.701), 0.0093, 0.003)
    cyl_z("blued", (0, bore - 0.025, 0.36), 0.011, 0.42)                         # magazine tube
    cyl_z("blued", (0, bore - 0.025, 0.575), 0.012, 0.02, bevel=0.002)          # tube cap
    # The pump: a ribbed fore-end on its action bars.
    pump = cyl_z("polymer", (0, bore - 0.02, 0.28), 0.024, 0.2, verts=24, bevel=0.003)
    for i in range(9):
        cut(pump, cyl_z("cut", (0, bore - 0.02, 0.2 + i * 0.02), 0.03, 0.006, r2=0.03))
    for side in (-1, 1):
        box("steel", (side * 0.012, bore - 0.03, 0.15), (0.003, 0.006, 0.18))
    # Grip and stock (one synthetic piece), recoil pad, trigger group.
    profile("polymer", [(-0.045, bore + 0.01), (-0.045, bore - 0.042), (-0.005, bore - 0.05), (-0.02, bore - 0.075),
                        (-0.07, bore - 0.09), (-0.36, bore - 0.17), (-0.36, bore - 0.02), (-0.2, bore - 0.005),
                        (-0.08, bore + 0.012)], 0.042, bevel=0.005)
    box("rubber", (0, bore - 0.095, -0.37), (0.044, 0.155, 0.022), bevel=0.004)
    guard = profile("alu_black", [(0.0, bore - 0.042), (0.06, bore - 0.042), (0.06, bore - 0.075), (0.0, bore - 0.075)],
                    0.01, bevel=0.0012)
    cut(guard, profile("cut", [(0.005, bore - 0.043), (0.055, bore - 0.043), (0.055, bore - 0.07), (0.005, bore - 0.07)],
                       0.03))
    box("steel", (0, bore - 0.055, 0.022), (0.005, 0.022, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    box("steel", (0, bore - 0.045, 0.06), (0.006, 0.004, 0.01))  # action release
    finish(name, (0, bore, 0.702), (-0.02, bore + 0.01, 0.09))


def wimpchester():
    """Wimpchester Model 70: bolt-action .30-06 sporter, walnut stock, 4x scope."""
    bore = 0.058
    cyl_z("blued", (0, bore, 0.08), 0.0165, 0.22, bevel=0.0015)                       # receiver
    cut(bpy.context.active_object, cutter_box((-0.012, bore + 0.01, 0.06), (0.02, 0.016, 0.08)))
    cyl_z("steel", (0, bore + 0.002, -0.03), 0.0095, 0.06)                            # bolt body
    cyl_x("steel", (-0.03, bore + 0.002, -0.04), 0.004, 0.05)                         # bolt handle
    sphere("steel", (-0.056, bore - 0.004, -0.04), 0.009)                              # bolt knob
    box("steel", (0.0, bore + 0.017, -0.055), (0.008, 0.008, 0.016), bevel=0.002)    # 3-position safety
    cyl_z("blued", (0, bore, 0.47), 0.0105, 0.58, r2=0.0145)                          # tapered barrel
    cyl_z("bore", (0, bore, 0.761), 0.0042, 0.003)
    # Scope: tube, objective and ocular bells, turrets, rings and bases.
    so = bore + 0.045
    cyl_z("blued", (0, so, 0.1), 0.0127, 0.2, bevel=0.0005)
    cyl_z("blued", (0, so, 0.235), 0.0127, 0.07, r2=0.022)
    cyl_z("blued", (0, so, 0.29), 0.022, 0.04, bevel=0.002)
    cyl_z("glass", (0, so, 0.311), 0.019, 0.002)
    cyl_z("blued", (0, so, -0.025), 0.0127, 0.05, r2=0.019)
    cyl_z("rubber", (0, so, -0.065), 0.019, 0.03, bevel=0.002)
    cyl_z("glass", (0, so, -0.081), 0.016, 0.002)
    cyl_y("blued", (0, so + 0.018, 0.1), 0.0085, 0.018, bevel=0.001)
    cyl_x("blued", (-0.018, so, 0.1), 0.0085, 0.018, bevel=0.001)
    for z in (0.02, 0.15):
        cyl_z("blued", (0, so, z), 0.0155, 0.012, bevel=0.0008)
        box("blued", (0, bore + 0.024, z), (0.014, 0.018, 0.012), bevel=0.001)
    # Walnut sporter stock with a Monte Carlo comb, checkering panels, cap and recoil pad.
    stock = profile("walnut", [(0.62, bore - 0.01), (0.62, bore - 0.026), (0.2, bore - 0.045), (0.08, bore - 0.05),
                               (0.04, bore - 0.04), (0.02, -0.05), (-0.02, -0.06), (-0.06, -0.035), (-0.42, bore - 0.13),
                               (-0.43, bore - 0.135), (-0.43, bore + 0.02), (-0.2, bore + 0.01), (-0.07, bore + 0.0),
                               (-0.05, bore - 0.01)], 0.045, bevel=0.006)
    for row in range(5):
        for col in range(9):
            for side in (-1, 1):
                cut(stock, cutter_box((side * 0.0225, bore - 0.03 - row * 0.004, 0.24 + col * 0.009),
                                      (0.002, 0.0028, 0.0028), rot=(0.785, 0, 0)))
    box("rubber", (0, bore - 0.055, -0.44), (0.044, 0.17, 0.02), bevel=0.004)
    box("steel", (0, -0.05, -0.003), (0.03, 0.006, 0.026), bevel=0.002)  # grip cap
    guard = profile("blued", [(0.0, bore - 0.046), (0.075, bore - 0.05), (0.075, bore - 0.08), (0.0, bore - 0.08)], 0.01,
                    bevel=0.0012)
    cut(guard, profile("cut", [(0.005, bore - 0.047), (0.07, bore - 0.05), (0.07, bore - 0.075), (0.005, bore - 0.075)],
                       0.03))
    box("steel", (0, bore - 0.06, 0.03), (0.005, 0.022, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    box("blued", (0, bore - 0.05, 0.08), (0.03, 0.006, 0.09), bevel=0.0015)  # floor plate
    for z in (0.5, -0.36):
        cyl_x("steel", (0, bore - 0.04 if z > 0 else bore - 0.1, z), 0.006, 0.05)  # sling swivel studs
    finish("wimpchester_70", (0, bore, 0.772), (-0.02, bore + 0.01, 0.06))


# --- Handguns (gunplay G4c) ----------------------------------------------

def pistol_frame(mat, bore, front, back, grip_pts, width, grip_width, guard_front, rail=0):
    """A polymer or steel pistol frame: the dust cover, the trigger guard and the grip."""
    frame = profile(mat, [(back, bore - 0.012), (front, bore - 0.012), (front, bore - 0.026), (guard_front + 0.015, bore - 0.03),
                          (guard_front, bore - 0.034), (0.02, bore - 0.034), (0.006, bore - 0.03), (back + 0.012, bore - 0.03),
                          (back, bore - 0.02)], width, bevel=0.0016)
    for i in range(rail):
        cut(frame, cutter_box((0, bore - 0.028, front - 0.04 + i * 0.012), (width + 0.01, 0.004, 0.004)))
    grip = profile(mat, grip_pts, grip_width, bevel=0.0035)
    guard = profile(mat, [(0.002, bore - 0.03), (guard_front, bore - 0.034), (guard_front - 0.002, bore - 0.052),
                          (guard_front - 0.01, bore - 0.06), (0.004, bore - 0.06), (-0.002, bore - 0.05)], 0.0105, bevel=0.0014)
    cut(guard, profile("cut", [(0.004, bore - 0.034), (guard_front - 0.008, bore - 0.036), (guard_front - 0.008, bore - 0.05),
                               (guard_front - 0.014, bore - 0.055), (0.008, bore - 0.055), (0.004, bore - 0.05)], 0.03))
    return frame, grip


def three_dot(bore_top, front_z, rear_z, mat="steel", dots="sight_white"):
    """A blade front sight and a notched rear, white dots."""
    box(mat, (0, bore_top + 0.0025, front_z), (0.0028, 0.005, 0.006), bevel=0.0006)
    cyl_z(dots, (0, bore_top + 0.0035, front_z + 0.0032), 0.0009, 0.0008, verts=10)
    rear = box(mat, (0, bore_top + 0.0025, rear_z), (0.013, 0.0055, 0.007), bevel=0.0007)
    cut(rear, cutter_box((0, bore_top + 0.005, rear_z), (0.0034, 0.005, 0.012)))
    for side in (-1, 1):
        cyl_z(dots, (side * 0.0042, bore_top + 0.0035, rear_z - 0.0036), 0.0008, 0.0008, verts=10)


def mutual_peace():
    """Smitten & Wesson Mutual Peace 9: full-size police striker pistol (9 mm, 17+1, 19 cm)."""
    bore = 0.066
    slide = box("nitride", (0, bore + 0.002, 0.052), (0.0254, 0.03, 0.188), bevel=0.0028)
    cut(slide, cutter_box((0, bore + 0.021, 0.144), (0.04, 0.02, 0.022), rot=(-0.55, 0, 0)))
    cut(slide, cutter_box((-0.006, bore + 0.0165, 0.064), (0.016, 0.006, 0.036)))
    # Scalloped serrations: short angled cuts, front and back.
    serrations("nitride", slide, -0.038, -0.012, 6, bore + 0.0, 0.016, 0.0013, 0.0254, slant=0.28)
    serrations("nitride", slide, 0.112, 0.132, 5, bore + 0.0, 0.016, 0.0013, 0.0254, slant=-0.28)
    box("steel", (0, bore + 0.009, 0.064), (0.0112, 0.006, 0.035), bevel=0.001)
    cyl_z("steel", (0, bore + 0.002, 0.146), 0.0068, 0.008)
    cyl_z("bore", (0, bore + 0.002, 0.15), 0.0045, 0.003)
    three_dot(bore + 0.017, 0.132, -0.03)
    _, grip = pistol_frame("polymer", bore, 0.146, -0.044,
                 [(-0.046, bore - 0.024), (0.006, bore - 0.03), (0.004, bore - 0.04), (-0.004, 0.0), (-0.016, -0.036),
                  (-0.022, -0.05), (-0.074, -0.05), (-0.068, -0.016), (-0.064, 0.018), (-0.066, bore - 0.028),
                  (-0.07, bore - 0.014)], 0.023, 0.0295, 0.064, rail=3)
    # A stippled panel each side, the extended mag base.
    for side in (-1, 1):
        for i in range(6):
            for j in range(4):
                cut(grip, cutter_box((side * 0.0152, -0.035 + i * 0.008, -0.05 + j * 0.008 + i * 0.003), (0.001, 0.003, 0.003)))
    box("polymer", (0, -0.053, -0.052), (0.0262, 0.006, 0.05), bevel=0.0015)
    box("polymer", (0, bore - 0.044, 0.026), (0.006, 0.018, 0.005), bevel=0.0015, rot=(0.25, 0, 0))
    box("steel", (0.0125, bore - 0.021, 0.04), (0.0018, 0.0035, 0.02), bevel=0.0006)   # slide stop
    box("steel", (0.0125, bore - 0.016, 0.085), (0.0016, 0.006, 0.006), bevel=0.0005)  # takedown lever
    box("polymer", (0.0128, bore - 0.034, 0.008), (0.0028, 0.008, 0.007), bevel=0.001)
    finish("mutual_peace_9", (0, bore + 0.002, 0.151), (-0.01, bore + 0.016, 0.06))


def cold_m1911():
    """Cold M1911 Gov't: the 1911 single-action .45 (7+1, 21.6 cm), blued steel, walnut double-diamond grips."""
    bore = 0.07
    slide = box("blued", (0, bore + 0.003, 0.063), (0.0234, 0.028, 0.214), bevel=0.0024)
    cut(slide, cutter_box((-0.007, bore + 0.016, 0.075), (0.014, 0.007, 0.032)))
    serrations("blued", slide, -0.041, -0.017, 9, bore + 0.003, 0.02, 0.0011, 0.0234)
    # Barrel bushing, recoil spring plug, muzzle.
    cyl_z("blued", (0, bore + 0.002, 0.168), 0.0105, 0.006, bevel=0.0008)
    cyl_z("blued", (0, bore - 0.016, 0.169), 0.0062, 0.004, bevel=0.0008)
    cyl_z("bore", (0, bore + 0.002, 0.171), 0.0057, 0.003)
    box("steel", (0, bore + 0.01, 0.075), (0.0112, 0.006, 0.03), bevel=0.001)
    # GI sights: a small blade, a notched rear.
    box("blued", (0, bore + 0.019, 0.155), (0.0024, 0.0045, 0.008), bevel=0.0004)
    rear = box("blued", (0, bore + 0.0185, -0.035), (0.01, 0.004, 0.006), bevel=0.0005)
    cut(rear, cutter_box((0, bore + 0.021, -0.035), (0.0026, 0.004, 0.01)))
    # Frame: steel, the dust cover is short, a round trigger guard.
    frame = profile("blued", [(-0.042, bore - 0.011), (0.162, bore - 0.011), (0.162, bore - 0.026), (0.07, bore - 0.03),
                              (0.06, bore - 0.034), (0.018, bore - 0.034), (-0.03, bore - 0.03), (-0.046, bore - 0.02)],
                    0.021, bevel=0.0014)
    guard_loop("blued", bore, 0.0, 0.066, bore - 0.03, bore - 0.064, width=0.009)
    # Grip frame: straight-ish (18 degrees), arched mainspring housing, beavertail grip safety.
    profile("blued", [(-0.044, bore - 0.026), (0.004, bore - 0.03), (0.0, -0.05), (-0.06, -0.05), (-0.052, -0.01),
                      (-0.05, bore - 0.026)], 0.0215, bevel=0.002)
    box("blued", (0, -0.03, -0.055), (0.019, 0.045, 0.008), bevel=0.002, rot=(0.3, 0, 0))      # mainspring housing
    box("blued", (0, bore - 0.03, -0.054), (0.02, 0.024, 0.012), bevel=0.004, rot=(-0.4, 0, 0))  # grip safety
    # Walnut grip panels with the double diamond checkering and screws.
    for side in (-1, 1):
        panel = box("walnut", (side * 0.0125, -0.006, -0.026), (0.0045, 0.08, 0.032), bevel=0.0018, rot=(0.3, 0, 0))
        for i in range(6):
            for j in range(3):
                cut(panel, cutter_box((side * 0.015, -0.03 + i * 0.008, -0.036 + j * 0.008 + i * 0.0026),
                                      (0.0012, 0.0024, 0.0024), rot=(0.785, 0, 0)))
        for y, z in ((0.022, -0.016), (-0.032, -0.032)):
            cyl_x("steel", (side * 0.015, y, z), 0.0028, 0.0012, verts=12)
    # Hammer (spur), thumb safety, slide stop, mag release, trigger (long, steel).
    box("blued", (0, bore + 0.002, -0.05), (0.008, 0.02, 0.006), bevel=0.001, rot=(-0.5, 0, 0))
    box("blued", (0.012, bore - 0.014, -0.032), (0.002, 0.006, 0.016), bevel=0.0006)
    box("blued", (0.012, bore - 0.018, 0.038), (0.002, 0.008, 0.022), bevel=0.0006)
    cyl_x("blued", (0.011, bore - 0.034, 0.008), 0.004, 0.004)
    box("steel", (0, bore - 0.04, 0.03), (0.006, 0.014, 0.008), bevel=0.001)
    box("blued", (0, -0.052, -0.03), (0.022, 0.004, 0.035), bevel=0.001)  # magazine base
    finish("cold_m1911", (0, bore + 0.002, 0.172), (-0.01, bore + 0.016, 0.075))


def pocket_rocket():
    """Kel-Teck Pocket Rocket: a 300 g pocket .380 (6+1, 13 cm), black polymer, nubs for sights."""
    bore = 0.05
    slide = box("blued", (0, bore + 0.002, 0.04), (0.019, 0.022, 0.128), bevel=0.0028)
    cut(slide, cutter_box((-0.005, bore + 0.012, 0.05), (0.012, 0.005, 0.024)))
    serrations("blued", slide, -0.018, 0.0, 5, bore + 0.002, 0.014, 0.0011, 0.019)
    cyl_z("bore", (0, bore + 0.002, 0.104), 0.0045, 0.003)
    box("blued", (0, bore + 0.0135, 0.095), (0.006, 0.002, 0.008), bevel=0.0006)  # the sight is a groove and a nub
    frame = profile("polymer", [(-0.022, bore - 0.009), (0.104, bore - 0.009), (0.104, bore - 0.02), (0.05, bore - 0.025),
                                (0.04, bore - 0.03), (0.01, bore - 0.03), (-0.024, bore - 0.02)], 0.018, bevel=0.0016)
    grip = profile("polymer", [(-0.024, bore - 0.02), (0.006, bore - 0.026), (0.0, -0.016), (-0.008, -0.03), (-0.044, -0.03),
                               (-0.04, -0.005), (-0.038, bore - 0.02)], 0.021, bevel=0.003)
    for i in range(5):
        for side in (-1, 1):
            cut(grip, cutter_box((side * 0.0105, -0.02 + i * 0.008, -0.022), (0.0012, 0.003, 0.025)))
    guard = profile("polymer", [(0.002, bore - 0.026), (0.046, bore - 0.03), (0.044, bore - 0.046), (0.0, bore - 0.05)],
                    0.009, bevel=0.0012)
    cut(guard, profile("cut", [(0.006, bore - 0.03), (0.04, bore - 0.032), (0.038, bore - 0.043), (0.006, bore - 0.045)], 0.03))
    box("polymer", (0, bore - 0.036, 0.02), (0.005, 0.014, 0.005), bevel=0.0012, rot=(0.25, 0, 0))
    box("polymer", (0, -0.032, -0.022), (0.02, 0.004, 0.026), bevel=0.0012)
    cyl_x("steel", (0, bore - 0.014, 0.05), 0.0018, 0.019)
    finish("pocket_rocket", (0, bore + 0.002, 0.105), (-0.008, bore + 0.012, 0.05))


def six_pack():
    """Rugged Six-Pack .357: a stainless double-action revolver, 4-inch full-lug barrel, rubber grip with wood inserts."""
    bore = 0.072
    # Frame: the window for the cylinder, the topstrap, the frame nose.
    frame = profile("stainless", [(-0.048, bore + 0.006), (-0.02, bore + 0.016), (0.052, bore + 0.016), (0.056, bore - 0.012),
                                  (0.056, bore - 0.03), (0.03, bore - 0.034), (-0.006, bore - 0.034), (-0.034, bore - 0.028),
                                  (-0.05, bore - 0.01)], 0.026, bevel=0.002)
    cut(frame, profile("cut", [(-0.012, bore + 0.009), (0.05, bore + 0.009), (0.05, bore - 0.028), (-0.012, bore - 0.028)], 0.05))
    # Cylinder: six chambers, flutes, the crane.
    cyl = cyl_z("stainless", (0, bore - 0.009, 0.019), 0.0195, 0.04, verts=36, bevel=0.0018)
    for i in range(6):
        a = i / 6 * 2 * math.pi + math.pi / 6
        cut(cyl, cyl_z("cut", (math.cos(a) * 0.0205, bore - 0.009 + math.sin(a) * 0.0205, 0.019), 0.0035, 0.03, verts=12))
    for i in range(6):
        a = i / 6 * 2 * math.pi
        cyl_z("brass", (math.cos(a) * 0.0118, bore - 0.009 + math.sin(a) * 0.0118, 0.0), 0.0048, 0.003, verts=14)
    cyl_z("stainless", (0, bore - 0.009, 0.045), 0.005, 0.014)  # ejector rod shroud stub
    # Barrel with full underlug, the ramp front sight with an orange insert, the adjustable rear.
    box("stainless", (0, bore, 0.105), (0.0175, 0.022, 0.104), bevel=0.003)
    box("stainless", (0, bore - 0.019, 0.105), (0.016, 0.02, 0.104), bevel=0.003)
    cyl_z("bore", (0, bore, 0.158), 0.0046, 0.003)
    box("stainless", (0, bore + 0.015, 0.142), (0.0032, 0.01, 0.018), bevel=0.0006, rot=(0.2, 0, 0))
    box("sight_orange", (0, bore + 0.018, 0.146), (0.0034, 0.0035, 0.004))
    rear = box("blued", (0, bore + 0.019, -0.022), (0.011, 0.005, 0.02), bevel=0.0006)
    cut(rear, cutter_box((0, bore + 0.021, -0.022), (0.0028, 0.005, 0.03)))
    # Hammer (spur), trigger, guard, cylinder release.
    box("stainless", (0, bore + 0.012, -0.054), (0.008, 0.022, 0.008), bevel=0.001, rot=(-0.6, 0, 0))
    box("stainless", (0, bore - 0.045, 0.012), (0.007, 0.02, 0.006), bevel=0.0015, rot=(0.25, 0, 0))
    guard = profile("stainless", [(-0.006, bore - 0.034), (0.032, bore - 0.034), (0.03, bore - 0.06), (0.012, bore - 0.068),
                                  (-0.006, bore - 0.06)], 0.009, bevel=0.0012)
    cut(guard, profile("cut", [(-0.002, bore - 0.036), (0.026, bore - 0.036), (0.024, bore - 0.056), (0.012, bore - 0.062),
                               (-0.002, bore - 0.056)], 0.03))
    box("stainless", (-0.014, bore - 0.004, -0.008), (0.002, 0.006, 0.01), bevel=0.0006)
    # Grip: wraparound rubber with finger grooves, wood insert panels.
    grip = profile("grip_rubber", [(-0.038, bore - 0.03), (-0.006, bore - 0.04), (-0.01, 0.006), (-0.022, -0.028),
                                   (-0.03, -0.058), (-0.075, -0.058), (-0.07, -0.02), (-0.058, 0.02), (-0.054, bore - 0.012)],
                   0.032, bevel=0.005)
    for i in range(3):
        cut(grip, cyl_x("cut", (0, 0.022 - i * 0.022, -0.004 - i * 0.008), 0.005, 0.05))
    for side in (-1, 1):
        box("walnut", (side * 0.0158, -0.002, -0.046), (0.0018, 0.05, 0.02), bevel=0.0012, rot=(0.25, 0, 0))
    finish("six_pack_357", (0, bore, 0.159), (0.0, bore - 0.009, 0.0))


def dessert_eagle():
    """Dessert Eagle .50: the 2 kg gas-operated magnum pistol (.50 AE, 7+1, 27 cm), the triangular barrel."""
    bore = 0.082
    # Barrel: one long piece with a triangular profile and the rail on top, ported nose.
    tri = profile("satin_nickel", [(0.02, bore + 0.026), (0.188, bore + 0.026), (0.19, bore - 0.006), (0.18, bore - 0.03),
                                   (0.02, bore - 0.03)], 0.03, bevel=0.0025)
    # The flanks lean in toward the top: the triangle.
    for side in (-1, 1):
        cut(tri, cutter_box((side * 0.021, bore + 0.022, 0.1), (0.012, 0.05, 0.2), rot=(0, 0, -side * 0.3)))
    rail = box("satin_nickel", (0, bore + 0.03, 0.1), (0.012, 0.008, 0.17), bevel=0.001)  # top rail
    for i in range(10):
        cut(rail, cutter_box((0, bore + 0.034, 0.03 + i * 0.016), (0.02, 0.004, 0.005)))
    cyl_z("bore", (0, bore, 0.191), 0.0064, 0.003)
    # The slide behind it: wide, flat, angled serrations.
    slide = box("satin_nickel", (0, bore + 0.006, -0.02), (0.032, 0.036, 0.09), bevel=0.003)
    serrations("satin_nickel", slide, -0.06, -0.035, 8, bore + 0.006, 0.026, 0.0012, 0.032)
    cut(slide, cutter_box((-0.009, bore + 0.018, 0.0), (0.016, 0.008, 0.034)))
    three_dot(bore + 0.03, 0.17, -0.055)
    # Frame, guard, grip (rubber wrap), big slide release and safety.
    frame = profile("satin_nickel", [(-0.064, bore - 0.014), (0.18, bore - 0.014), (0.18, bore - 0.03), (0.08, bore - 0.036),
                                     (0.07, bore - 0.04), (0.02, bore - 0.04), (-0.04, bore - 0.034), (-0.066, bore - 0.02)],
                    0.03, bevel=0.002)
    guard = profile("satin_nickel", [(0.006, bore - 0.036), (0.072, bore - 0.04), (0.07, bore - 0.062), (0.058, bore - 0.072),
                                     (0.008, bore - 0.072), (0.0, bore - 0.058)], 0.012, bevel=0.0015)
    cut(guard, profile("cut", [(0.01, bore - 0.04), (0.064, bore - 0.042), (0.064, bore - 0.06), (0.054, bore - 0.066),
                               (0.012, bore - 0.066), (0.008, bore - 0.058)], 0.03))
    grip = profile("grip_rubber", [(-0.06, bore - 0.03), (0.004, bore - 0.038), (0.0, -0.01), (-0.014, -0.05), (-0.024, -0.064),
                                   (-0.084, -0.064), (-0.078, -0.02), (-0.072, bore - 0.03)], 0.036, bevel=0.005)
    for i in range(8):
        for side in (-1, 1):
            cut(grip, cutter_box((side * 0.018, -0.05 + i * 0.012, -0.038), (0.003, 0.004, 0.045), rot=(0.3, 0, 0)))
    box("satin_nickel", (0, -0.066, -0.054), (0.032, 0.006, 0.05), bevel=0.0015)
    box("steel", (0, bore - 0.05, 0.032), (0.007, 0.02, 0.006), bevel=0.0012, rot=(0.25, 0, 0))
    box("satin_nickel", (0.017, bore - 0.02, 0.04), (0.003, 0.006, 0.026), bevel=0.0008)
    box("satin_nickel", (0.017, bore + 0.006, -0.05), (0.004, 0.01, 0.01), bevel=0.0008)
    box("satin_nickel", (0, bore + 0.004, -0.07), (0.01, 0.014, 0.006), bevel=0.001, rot=(-0.3, 0, 0))  # hammer
    finish("dessert_eagle", (0, bore, 0.192), (-0.012, bore + 0.018, 0.0))


def plinker():
    """Rugged Mark IV Plinker: a .22 target pistol, round receiver tube, 5.5-inch bull barrel, Luger-like grip angle."""
    bore = 0.06
    tube = cyl_z("blued", (0, bore, 0.015), 0.0135, 0.13, verts=32, bevel=0.0012)  # receiver tube
    cyl_z("blued", (0, bore, 0.15), 0.0115, 0.14, verts=32)                         # bull barrel
    cyl_z("bore", (0, bore, 0.221), 0.0029, 0.003)
    cut(tube, cutter_box((-0.008, bore + 0.006, 0.03), (0.014, 0.009, 0.022)))
    # Bolt ears out the back, the adjustable rear sight, the ramp front.
    for side in (-1, 1):
        box("steel", (side * 0.011, bore + 0.002, -0.058), (0.006, 0.01, 0.012), bevel=0.0012)
    rear = box("blued", (0, bore + 0.017, -0.035), (0.016, 0.007, 0.016), bevel=0.0006)
    cut(rear, cutter_box((0, bore + 0.02, -0.035), (0.003, 0.005, 0.03)))
    box("blued", (0, bore + 0.015, 0.205), (0.003, 0.009, 0.014), bevel=0.0005, rot=(0.25, 0, 0))
    # Frame: a stamped steel grip frame raked hard back; checkered grips.
    profile("blued", [(-0.05, bore - 0.012), (0.08, bore - 0.012), (0.08, bore - 0.022), (0.046, bore - 0.026),
                      (0.036, bore - 0.03), (0.004, bore - 0.03), (-0.05, bore - 0.02)], 0.022, bevel=0.0014)
    grip = profile("grip_rubber", [(-0.048, bore - 0.02), (0.004, bore - 0.03), (-0.012, -0.01), (-0.032, -0.05),
                                   (-0.08, -0.05), (-0.064, -0.01), (-0.058, bore - 0.02)], 0.03, bevel=0.004)
    for i in range(7):
        for side in (-1, 1):
            cut(grip, cutter_box((side * 0.015, -0.04 + i * 0.012, -0.035 + i * 0.004), (0.003, 0.003, 0.03), rot=(0.785, 0, 0)))
    guard = profile("blued", [(0.002, bore - 0.03), (0.046, bore - 0.03), (0.044, bore - 0.05), (0.034, bore - 0.058),
                              (0.004, bore - 0.058)], 0.009, bevel=0.0012)
    cut(guard, profile("cut", [(0.006, bore - 0.033), (0.04, bore - 0.033), (0.038, bore - 0.05), (0.03, bore - 0.054),
                               (0.008, bore - 0.054)], 0.03))
    box("steel", (0, bore - 0.042, 0.022), (0.005, 0.016, 0.005), bevel=0.001, rot=(0.25, 0, 0))
    box("blued", (0.012, bore - 0.016, -0.02), (0.002, 0.006, 0.012), bevel=0.0006)
    box("blued", (0, -0.051, -0.056), (0.022, 0.004, 0.03), bevel=0.001)
    finish("plinker_mk4", (0, bore, 0.222), (-0.009, bore + 0.008, 0.03))


def tazzer():
    """Tazzer Ten: a stun gun, yellow so nobody mistakes it, the probe cartridge in the nose."""
    bore = 0.05
    body = profile("stun_yellow", [(-0.05, bore + 0.018), (0.06, bore + 0.02), (0.07, bore + 0.01), (0.07, bore - 0.03),
                                   (0.03, bore - 0.034), (-0.004, bore - 0.034), (-0.05, bore - 0.02)], 0.034, bevel=0.005)
    cut(body, cutter_box((0, bore + 0.022, -0.02), (0.008, 0.006, 0.05)))  # sight channel
    # The cartridge: black, a smooth blast door with two probe ports.
    cart = box("polymer", (0, bore - 0.006, 0.09), (0.034, 0.048, 0.04), bevel=0.004)
    for y in (bore + 0.008, bore - 0.02):
        cut(cart, cyl_z("cut", (0, y, 0.11), 0.0035, 0.01, verts=12))
    box("sight_white", (0, bore - 0.006, 0.111), (0.02, 0.006, 0.001))
    # Grip (black, textured), trigger, safety switch, LED, the battery pack under.
    grip = profile("polymer", [(-0.048, bore - 0.02), (0.002, bore - 0.034), (-0.004, -0.004), (-0.016, -0.04),
                               (-0.07, -0.04), (-0.06, -0.004), (-0.056, bore - 0.02)], 0.032, bevel=0.004)
    for i in range(6):
        for side in (-1, 1):
            cut(grip, cutter_box((side * 0.016, -0.03 + i * 0.01, -0.036), (0.003, 0.004, 0.035), rot=(0.3, 0, 0)))
    guard = profile("stun_yellow", [(0.0, bore - 0.034), (0.05, bore - 0.034), (0.048, bore - 0.058), (0.0, bore - 0.058)],
                    0.01, bevel=0.0012)
    cut(guard, profile("cut", [(0.004, bore - 0.037), (0.044, bore - 0.037), (0.044, bore - 0.054), (0.004, bore - 0.054)], 0.03))
    box("polymer", (0, bore - 0.045, 0.02), (0.006, 0.016, 0.006), bevel=0.0012, rot=(0.25, 0, 0))
    box("polymer", (0.0172, bore + 0.004, -0.03), (0.002, 0.008, 0.014), bevel=0.0008)
    sphere("sight_orange", (0, bore + 0.021, -0.046), 0.0022)
    box("polymer", (0, -0.044, -0.042), (0.03, 0.01, 0.05), bevel=0.003)
    finish("tazzer_ten", (0, bore - 0.006, 0.111), (0.0, bore - 0.006, 0.09))


# --- Sub-machine guns (gunplay G4c) --------------------------------------

def mag_box(mat, top_z, top_y, length, width, depth, rake=0.0, ribs=0):
    """A straight box magazine hanging from (top_z, top_y), `rake` radians forward at the bottom."""
    m = box(mat, (0, top_y - length * 0.5, top_z + math.sin(rake) * length * 0.5), (width, length, depth), bevel=0.0015,
            rot=(rake, 0, 0))
    box(mat, (0, top_y - length - 0.004, top_z + math.sin(rake) * length), (width + 0.004, 0.008, depth + 0.006),
        bevel=0.0015, rot=(rake, 0, 0))
    for i in range(ribs):
        box(mat, (0, top_y - length * (0.25 + 0.5 * i / max(1, ribs - 1)), top_z + math.sin(rake) * length * 0.5),
            (width + 0.002, 0.003, depth * 0.6), rot=(rake, 0, 0))
    return m


def guard_loop(mat, bore, z0, z1, top, bottom, width=0.01):
    g = profile(mat, [(z0, top), (z1, top), (z1, bottom + 0.008), (z1 - 0.012, bottom), (z0, bottom)], width, bevel=0.0012)
    cut(g, profile("cut", [(z0 + 0.005, top - 0.002), (z1 - 0.005, top - 0.002), (z1 - 0.005, bottom + 0.01),
                           (z1 - 0.014, bottom + 0.005), (z0 + 0.005, bottom + 0.005)], 0.03))
    return g


def pistol_grip(mat, bore, z_top, rake=0.3, length=0.1, width=0.03, depth=0.045, grooves=0):
    """A rifle-style pistol grip under the receiver at z_top, raked back."""
    zf, zb = z_top + depth * 0.5, z_top - depth * 0.5
    dz = -math.tan(rake) * length
    g = profile(mat, [(zb, bore - 0.03), (zf, bore - 0.03), (zf + dz, bore - 0.03 - length), (zb + dz - 0.004, bore - 0.03 - length),
                      (zb + dz * 0.5 - 0.006, bore - 0.03 - length * 0.5)], width, bevel=0.004)
    for i in range(grooves):
        t = (i + 1) / (grooves + 1)
        cut(g, cyl_x("cut", (0, bore - 0.03 - length * t, zf + dz * t + 0.006), 0.0045, width + 0.02))
    return g


def mp_five():
    """Heckle & Coach MP-Five: the roller-delayed 9 mm SMG (30), drum-sight, slim fore-end, curved mag, fixed stock."""
    bore = 0.07
    rec = cyl_z("blued", (0, bore + 0.006, 0.07), 0.021, 0.3, verts=28, bevel=0.0015)
    box("blued", (0, bore - 0.012, 0.07), (0.036, 0.028, 0.3), bevel=0.002)
    cut(rec, cutter_box((-0.02, bore + 0.006, 0.07), (0.012, 0.016, 0.045)))
    # Cocking tube over the barrel, the charging handle sticking up-left at the front.
    cyl_z("blued", (0, bore + 0.018, 0.27), 0.012, 0.16, bevel=0.001)
    box("blued", (0.02, bore + 0.026, 0.33), (0.02, 0.008, 0.01), bevel=0.0015, rot=(0, 0.6, 0))
    # Front sight hood (ring), rear drum sight.
    torus = torus_x("blued", (0, bore + 0.045, 0.335), 0.011, 0.0025, segs=24)
    box("blued", (0, bore + 0.03, 0.335), (0.008, 0.02, 0.012), bevel=0.001)
    box("steel", (0, bore + 0.044, 0.335), (0.0018, 0.012, 0.002))
    cyl_x("blued", (0, bore + 0.045, -0.06), 0.014, 0.02, verts=24, bevel=0.001)
    box("blued", (0, bore + 0.03, -0.06), (0.024, 0.02, 0.026), bevel=0.002)
    # Barrel and the three-lug nub.
    cyl_z("blued", (0, bore, 0.355), 0.0085, 0.05)
    for i in range(3):
        a = i / 3 * 2 * math.pi + math.pi / 2
        box("blued", (math.cos(a) * 0.009, bore + math.sin(a) * 0.009, 0.37), (0.004, 0.004, 0.01))
    cyl_z("bore", (0, bore, 0.381), 0.0045, 0.003)
    # Slim fore-end, the polymer trigger pack and grip, guard.
    hg = profile("polymer", [(0.17, bore - 0.004), (0.32, bore - 0.004), (0.33, bore - 0.02), (0.32, bore - 0.045),
                             (0.18, bore - 0.045), (0.17, bore - 0.03)], 0.042, bevel=0.005)
    for i in range(5):
        cut(hg, cutter_box((0, bore - 0.045, 0.2 + i * 0.024), (0.05, 0.006, 0.01)))
    profile("polymer", [(-0.05, bore - 0.026), (0.07, bore - 0.026), (0.07, bore - 0.04), (-0.05, bore - 0.04)], 0.036, bevel=0.003)
    pistol_grip("polymer", bore, -0.005, rake=0.28, length=0.1, width=0.032, grooves=3)
    guard_loop("polymer", bore, 0.012, 0.075, bore - 0.04, bore - 0.075)
    box("steel", (0, bore - 0.055, 0.035), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    cyl_x("steel", (0.019, bore - 0.03, -0.01), 0.008, 0.004)  # selector
    # The curved 30-round magazine.
    front, back = [], []
    for k in range(10):
        t = k / 9
        zc, yc = 0.115 + 0.05 * t * t, bore - 0.02 - 0.19 * t
        hw = 0.016
        front.append((zc + hw, yc))
        back.append((zc - hw, yc))
    profile("blued", front + back[::-1], 0.024, bevel=0.0016)
    # Fixed polymer stock.
    profile("polymer", [(-0.08, bore + 0.018), (-0.08, bore - 0.03), (-0.13, bore - 0.04), (-0.32, bore - 0.085),
                        (-0.34, bore - 0.085), (-0.34, bore + 0.03), (-0.3, bore + 0.032)], 0.04, bevel=0.005)
    box("rubber", (0, bore - 0.028, -0.345), (0.042, 0.12, 0.012), bevel=0.003)
    finish("mp_five", (0, bore, 0.382), (-0.021, bore + 0.006, 0.07))


def mac_n_cheese():
    """Mac-N-Cheese 10: a stamped-steel .45 machine pistol (30), the magazine in the grip, a strap at the front."""
    bore = 0.068
    rec = box("parkerized", (0, bore - 0.004, 0.06), (0.05, 0.06, 0.27), bevel=0.002)
    cut(rec, cutter_box((0, bore + 0.028, 0.06), (0.012, 0.01, 0.16)))   # cocking slot on top
    cut(rec, cutter_box((-0.026, bore + 0.006, 0.08), (0.01, 0.018, 0.04)))
    cyl_y("steel", (0, bore + 0.034, 0.12), 0.006, 0.012)  # cocking knob (notched)
    for i in range(5):
        cut(rec, cutter_box((0.026, bore - 0.008, 0.0 + i * 0.03), (0.004, 0.03, 0.006)))  # stamped ribs
    cyl_z("steel", (0, bore + 0.004, 0.215), 0.0105, 0.04)
    for i in range(8):
        cut(bpy.context.view_layer.objects.active, cutter_box((0, bore + 0.004, 0.2 + i * 0.005), (0.03, 0.002, 0.0015)))
    cyl_z("bore", (0, bore + 0.004, 0.236), 0.0058, 0.003)
    # Sights: welded posts.
    box("parkerized", (0, bore + 0.034, 0.18), (0.006, 0.012, 0.004), bevel=0.0005)
    rear = box("parkerized", (0, bore + 0.034, -0.065), (0.02, 0.012, 0.004), bevel=0.0005)
    cut(rear, cyl_z("cut", (0, bore + 0.036, -0.065), 0.002, 0.02, verts=10))
    # Grip with the magazine in it, the guard, the strap loop at the front.
    grip = profile("parkerized", [(-0.02, bore - 0.034), (0.03, bore - 0.034), (0.026, -0.09), (-0.024, -0.09)], 0.034, bevel=0.003)
    box("parkerized", (0, -0.12, 0.003), (0.03, 0.05, 0.04), bevel=0.0015)  # the long mag sticks out
    box("parkerized", (0, -0.148, 0.003), (0.034, 0.008, 0.044), bevel=0.0015)
    guard_loop("parkerized", bore, 0.03, 0.09, bore - 0.034, bore - 0.072)
    box("steel", (0, bore - 0.05, 0.05), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    box("rubber", (0, bore - 0.037, 0.15), (0.03, 0.006, 0.07), bevel=0.002)  # front strap
    # Folded wire stock along the sides.
    for side in (-1, 1):
        cyl_z("steel", (side * 0.028, bore - 0.02, -0.02), 0.003, 0.22)
    box("steel", (0, bore - 0.02, -0.13), (0.06, 0.03, 0.005), bevel=0.001)
    finish("mac_n_cheese_10", (0, bore + 0.004, 0.237), (-0.026, bore + 0.006, 0.08))


def typewriter():
    """Shy Town Typewriter: the drum-fed .45 SMG (50) of old Shy Town, finned barrel, walnut grips and stock."""
    bore = 0.07
    rec = cyl_z("blued", (0, bore, 0.06), 0.022, 0.25, verts=28, bevel=0.0015)
    box("blued", (0, bore - 0.015, 0.06), (0.036, 0.03, 0.25), bevel=0.002)
    cut(rec, cutter_box((0, bore + 0.02, 0.06), (0.01, 0.012, 0.1)))
    cyl_y("steel", (0, bore + 0.024, 0.12), 0.0055, 0.012)
    # Finned barrel, the compensator.
    cyl_z("blued", (0, bore, 0.3), 0.009, 0.25)
    for i in range(14):
        cyl_z("blued", (0, bore, 0.2 + i * 0.012), 0.017, 0.004)
    comp = box("blued", (0, bore + 0.003, 0.445), (0.024, 0.028, 0.045), bevel=0.003)
    for i in range(3):
        cut(comp, cutter_box((0, bore + 0.018, 0.432 + i * 0.012), (0.012, 0.02, 0.004)))
    cyl_z("bore", (0, bore, 0.468), 0.0058, 0.003)
    box("blued", (0, bore + 0.025, 0.44), (0.003, 0.012, 0.004))
    rear = box("blued", (0, bore + 0.028, -0.03), (0.02, 0.012, 0.01), bevel=0.0008)
    cut(rear, cyl_z("cut", (0, bore + 0.03, -0.03), 0.002, 0.02, verts=10))
    # Vertical foregrip (walnut), pistol grip (walnut), guard.
    fg = profile("walnut", [(0.16, bore - 0.03), (0.2, bore - 0.03), (0.195, bore - 0.125), (0.165, bore - 0.125),
                            (0.158, bore - 0.08)], 0.034, bevel=0.005)
    for i in range(3):
        cut(fg, cyl_x("cut", (0, bore - 0.055 - i * 0.022, 0.2), 0.006, 0.05))
    pistol_grip("walnut", bore, 0.0, rake=0.25, length=0.1, width=0.032, depth=0.042)
    guard_loop("blued", bore, 0.022, 0.085, bore - 0.03, bore - 0.068)
    box("steel", (0, bore - 0.05, 0.05), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    # The 50-round drum.
    drum = cyl_x("blued", (0, bore - 0.09, 0.11), 0.068, 0.034, verts=40, bevel=0.003)
    cyl_x("blued", (0, bore - 0.09, 0.11), 0.018, 0.04, verts=20, bevel=0.002)
    box("steel", (0.021, bore - 0.09, 0.11), (0.003, 0.004, 0.05))   # winding key
    box("blued", (0, bore - 0.025, 0.11), (0.03, 0.02, 0.03), bevel=0.0015)
    # Walnut buttstock.
    profile("walnut", [(-0.065, bore + 0.014), (-0.065, bore - 0.034), (-0.12, bore - 0.04), (-0.36, bore - 0.11),
                       (-0.37, bore - 0.11), (-0.37, bore + 0.01), (-0.3, bore + 0.016)], 0.04, bevel=0.006)
    box("blued", (0, bore - 0.05, -0.373), (0.042, 0.125, 0.006), bevel=0.002)
    finish("shy_town_typewriter", (0, bore, 0.469), (0.0, bore + 0.02, 0.06))


# --- Rifles ---------------------------------------------------------------

def ar_upper(mat, bore, front, rail_len, handguard="quad"):
    """The AR-pattern upper: receiver, picatinny rail, forward assist, ejection port + dust cover, charging handle."""
    up = box(mat, (0, bore + 0.006, 0.07), (0.032, 0.036, 0.19), bevel=0.0025)
    cut(up, cutter_box((-0.017, bore + 0.004, 0.08), (0.008, 0.016, 0.05)))
    rail = box(mat, (0, bore + 0.029, 0.07 + (rail_len - 0.19) * 0.5), (0.021, 0.01, rail_len), bevel=0.0008)
    for i in range(int(rail_len / 0.01)):
        cut(rail, cutter_box((0, bore + 0.034, -0.025 + i * 0.01), (0.03, 0.004, 0.005)))
    cyl_z(mat, (0.018, bore + 0.012, 0.01), 0.006, 0.03)  # forward assist
    box(mat, (0, bore + 0.018, -0.045), (0.022, 0.012, 0.025), bevel=0.0015)  # charging handle
    box(mat, (-0.0175, bore + 0.004, 0.08), (0.0015, 0.016, 0.05))            # dust cover
    return up


def ar_lower(mat, bore):
    low = profile(mat, [(-0.03, bore - 0.012), (0.17, bore - 0.012), (0.17, bore - 0.03), (0.15, bore - 0.04),
                        (0.08, bore - 0.04), (-0.03, bore - 0.032)], 0.03, bevel=0.002)
    box(mat, (0, bore - 0.03, 0.13), (0.034, 0.04, 0.046), bevel=0.002)  # magwell
    guard_loop(mat, bore, 0.02, 0.085, bore - 0.04, bore - 0.072, width=0.012)
    box("steel", (0, bore - 0.055, 0.04), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    cyl_x("steel", (0.017, bore - 0.025, 0.0), 0.006, 0.003)                     # safety selector
    cyl_x("steel", (-0.017, bore - 0.03, 0.105), 0.005, 0.003)                   # mag release
    box(mat, (0.017, bore - 0.02, 0.085), (0.003, 0.014, 0.02), bevel=0.0008)    # bolt catch
    return low


def m4_ever():
    """Arm-a-Lite M4-Ever: a 5.56 carbine, 14.5-inch barrel, free-float rail, six-position stock, flip-up sights."""
    bore = 0.07
    ar_upper("alu_black", bore, 0.42, 0.44)
    ar_lower("alu_black", bore)
    pistol_grip("polymer", bore, 0.0, rake=0.33, length=0.1, width=0.03, depth=0.04, grooves=1)
    mag_box("polymer", 0.13, bore - 0.05, 0.17, 0.024, 0.06, rake=0.25, ribs=3)
    # Free-float handguard: a long octagon tube with M-LOK slots.
    hg = cyl_z("alu_black", (0, bore + 0.003, 0.32), 0.024, 0.3, verts=8, bevel=0.002)
    for i in range(6):
        for a in (-1, 1):
            cut(hg, cutter_box((a * 0.024, bore + 0.003, 0.2 + i * 0.045), (0.01, 0.007, 0.03)))
        cut(hg, cutter_box((0, bore - 0.021, 0.2 + i * 0.045), (0.007, 0.01, 0.03)))
    cyl_z("nitride", (0, bore, 0.53), 0.0075, 0.2)                          # barrel past the rail
    brake = cyl_z("nitride", (0, bore, 0.645), 0.011, 0.055, verts=6, bevel=0.0015)  # A2 bird-cage
    for i in range(4):
        cut(brake, cutter_box((0, bore + 0.01, 0.63 + i * 0.008), (0.003, 0.01, 0.004)))
    cyl_z("bore", (0, bore, 0.673), 0.0029, 0.003)
    # Flip-up sights.
    box("alu_black", (0, bore + 0.04, 0.45), (0.014, 0.022, 0.016), bevel=0.0012)
    box("alu_black", (0, bore + 0.04, -0.01), (0.018, 0.022, 0.014), bevel=0.0012)
    cut(bpy.context.view_layer.objects.active, cyl_z("cut", (0, bore + 0.046, -0.01), 0.0016, 0.03, verts=10))
    # Buffer tube and the six-position stock.
    cyl_z("alu_black", (0, bore + 0.002, -0.14), 0.0145, 0.2)
    stock = profile("polymer", [(-0.17, bore + 0.03), (-0.31, bore + 0.03), (-0.31, bore - 0.1), (-0.29, bore - 0.1),
                                (-0.2, bore - 0.03), (-0.17, bore - 0.02)], 0.04, bevel=0.004)
    box("rubber", (0, bore - 0.034, -0.314), (0.04, 0.13, 0.008), bevel=0.002)
    finish("m4_ever", (0, bore, 0.674), (-0.018, bore + 0.004, 0.08))


def scarred_h():
    """FN Scarred-H: a 7.62 NATO battle rifle (20), tan, monolithic upper, folding side stock, short-stroke piston."""
    bore = 0.072
    up = box("fde", (0, bore + 0.008, 0.2), (0.046, 0.05, 0.5), bevel=0.003)
    cut(up, cutter_box((-0.024, bore + 0.002, 0.07), (0.008, 0.016, 0.055)))
    rail = box("alu_black", (0, bore + 0.038, 0.2), (0.021, 0.01, 0.48), bevel=0.0008)
    for i in range(47):
        cut(rail, cutter_box((0, bore + 0.043, -0.035 + i * 0.01), (0.03, 0.004, 0.005)))
    for side in (-1, 1):
        box("alu_black", (side * 0.026, bore + 0.002, 0.36), (0.008, 0.01, 0.12), bevel=0.0008)  # side rails
    box("alu_black", (-0.026, bore + 0.018, 0.17), (0.02, 0.008, 0.012), bevel=0.0015)          # charging handle
    # Lower: polymer, the grip, the magazine (steel, 20 of 7.62).
    profile("polymer", [(-0.06, bore - 0.017), (0.18, bore - 0.017), (0.18, bore - 0.035), (0.06, bore - 0.045),
                        (-0.06, bore - 0.04)], 0.04, bevel=0.003)
    guard_loop("polymer", bore, 0.015, 0.085, bore - 0.045, bore - 0.078, width=0.014)
    box("steel", (0, bore - 0.06, 0.04), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    pistol_grip("polymer", bore - 0.01, 0.0, rake=0.3, length=0.1, width=0.032, depth=0.042, grooves=1)
    mag_box("steel", 0.135, bore - 0.04, 0.13, 0.027, 0.075, rake=0.18, ribs=2)
    # Barrel, gas block, flash hider; folding sights.
    cyl_z("nitride", (0, bore, 0.53), 0.0095, 0.17)
    cyl_z("nitride", (0, bore + 0.006, 0.48), 0.014, 0.03)
    hider = cyl_z("nitride", (0, bore, 0.635), 0.011, 0.05, bevel=0.001)
    for i in range(4):
        a = i / 4 * math.pi
        cut(hider, cutter_box((0, bore, 0.65), (0.03, 0.0025, 0.03), rot=(0, 0, a)))
    cyl_z("bore", (0, bore, 0.661), 0.0039, 0.003)
    box("alu_black", (0, bore + 0.052, 0.42), (0.012, 0.02, 0.014), bevel=0.001)
    box("alu_black", (0, bore + 0.052, -0.02), (0.016, 0.02, 0.016), bevel=0.001)
    # Stock: the side-folding hinge, the adjustable comb and pad.
    box("polymer", (0, bore + 0.0, -0.07), (0.044, 0.06, 0.03), bevel=0.003)
    profile("polymer", [(-0.085, bore + 0.03), (-0.31, bore + 0.03), (-0.33, bore + 0.02), (-0.33, bore - 0.09),
                        (-0.3, bore - 0.09), (-0.22, bore - 0.03), (-0.085, bore - 0.03)], 0.036, bevel=0.004)
    box("polymer", (0, bore + 0.04, -0.2), (0.03, 0.012, 0.1), bevel=0.003)
    box("rubber", (0, bore - 0.03, -0.333), (0.038, 0.13, 0.008), bevel=0.002)
    finish("scarred_h", (0, bore, 0.662), (-0.024, bore + 0.004, 0.07))


def ranch_hand():
    """Rugged Ranch-Hand: a 5.56 ranch rifle (20), walnut stock, the op-rod down the right side, peep sight."""
    bore = 0.06
    rec = box("stainless", (0, bore, 0.05), (0.03, 0.032, 0.2), bevel=0.003)
    cut(rec, cutter_box((0, bore + 0.016, 0.06), (0.018, 0.01, 0.07)))
    box("stainless", (-0.018, bore + 0.002, 0.11), (0.005, 0.008, 0.32), bevel=0.001)   # op-rod
    box("stainless", (-0.024, bore + 0.006, 0.0), (0.012, 0.01, 0.014), bevel=0.0015)   # its handle
    cyl_z("stainless", (0, bore, 0.38), 0.0085, 0.45, r2=0.0095)
    cyl_z("stainless", (0, bore - 0.004, 0.43), 0.014, 0.03, bevel=0.0015)            # gas block
    box("stainless", (0, bore + 0.018, 0.585), (0.003, 0.018, 0.008))                  # front sight
    for side in (-1, 1):
        box("stainless", (side * 0.008, bore + 0.016, 0.585), (0.002, 0.022, 0.01))
    cyl_z("bore", (0, bore, 0.605), 0.0029, 0.003)
    rear = box("stainless", (0, bore + 0.025, -0.04), (0.018, 0.02, 0.008), bevel=0.001)
    cut(rear, cyl_z("cut", (0, bore + 0.028, -0.04), 0.0016, 0.02, verts=10))
    # Walnut stock: wrist, fore-end with the steel cap, butt.
    profile("walnut", [(0.45, bore - 0.008), (0.45, bore - 0.026), (0.2, bore - 0.04), (0.06, bore - 0.045), (0.03, bore - 0.04),
                       (0.01, -0.035), (-0.03, -0.045), (-0.065, -0.03), (-0.4, bore - 0.12), (-0.41, bore - 0.12),
                       (-0.41, bore + 0.015), (-0.2, bore + 0.008), (-0.07, bore - 0.005), (-0.05, bore - 0.015)], 0.042,
            bevel=0.006)
    box("stainless", (0, bore - 0.016, 0.455), (0.03, 0.022, 0.012), bevel=0.002)
    box("rubber", (0, bore - 0.05, -0.415), (0.042, 0.14, 0.012), bevel=0.003)
    guard_loop("stainless", bore, 0.0, 0.07, bore - 0.04, bore - 0.072)
    box("steel", (0, bore - 0.055, 0.03), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    mag_box("stainless", 0.12, bore - 0.04, 0.1, 0.024, 0.06, rake=0.1, ribs=2)
    finish("ranch_hand", (0, bore, 0.606), (0.0, bore + 0.016, 0.06))


def ten_twenty_two():
    """Rugged 10/Twenty-Two: the .22 small-game carbine, the flush 10-round rotary magazine, a birch stock."""
    bore = 0.055
    box("alu_black", (0, bore + 0.002, 0.05), (0.03, 0.036, 0.16), bevel=0.004)
    cut(bpy.context.view_layer.objects.active, cutter_box((-0.016, bore + 0.006, 0.07), (0.008, 0.012, 0.035)))
    box("steel", (-0.018, bore + 0.002, 0.04), (0.008, 0.006, 0.012), bevel=0.0015)  # bolt handle
    cyl_z("blued", (0, bore, 0.33), 0.0085, 0.47)
    box("blued", (0, bore - 0.01, 0.38), (0.018, 0.006, 0.012), bevel=0.0015)        # barrel band
    cyl_z("bore", (0, bore, 0.566), 0.0029, 0.003)
    box("blued", (0, bore + 0.012, 0.545), (0.004, 0.01, 0.012), bevel=0.0006, rot=(0.25, 0, 0))
    sphere("brass", (0, bore + 0.017, 0.548), 0.0015)
    rear = box("blued", (0, bore + 0.012, 0.2), (0.014, 0.008, 0.016), bevel=0.0006)
    cut(rear, cutter_box((0, bore + 0.016, 0.2), (0.003, 0.006, 0.03)))
    profile("birch", [(0.42, bore - 0.006), (0.42, bore - 0.022), (0.2, bore - 0.034), (0.08, bore - 0.04), (0.02, bore - 0.036),
                      (0.005, -0.03), (-0.03, -0.04), (-0.06, -0.025), (-0.36, bore - 0.105), (-0.37, bore - 0.105),
                      (-0.37, bore + 0.012), (-0.2, bore + 0.006), (-0.06, bore - 0.008)], 0.04, bevel=0.006)
    box("polymer", (0, bore - 0.045, -0.373), (0.04, 0.12, 0.008), bevel=0.002)
    box("polymer", (0, bore - 0.032, 0.08), (0.03, 0.016, 0.036), bevel=0.004)  # the rotary mag's base
    guard_loop("alu_black", bore, 0.0, 0.065, bore - 0.034, bore - 0.064)
    box("steel", (0, bore - 0.048, 0.03), (0.005, 0.018, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    finish("ten_twenty_two", (0, bore, 0.567), (-0.016, bore + 0.006, 0.07))


def saw_tooth():
    """Saw-Tooth Belt-Fed: the 5.56 squad machine gun, carry handle, feed cover, bipod, the 200-round box."""
    bore = 0.08
    rec = box("parkerized", (0, bore + 0.004, 0.08), (0.06, 0.07, 0.3), bevel=0.003)
    cut(rec, cutter_box((-0.031, bore - 0.01, 0.1), (0.008, 0.02, 0.05)))
    cover = box("parkerized", (0, bore + 0.046, 0.07), (0.055, 0.016, 0.16), bevel=0.003)
    rail = box("alu_black", (0, bore + 0.058, 0.07), (0.021, 0.008, 0.14), bevel=0.0008)
    for i in range(14):
        cut(rail, cutter_box((0, bore + 0.062, 0.003 + i * 0.01), (0.03, 0.004, 0.005)))
    box("parkerized", (0.032, bore + 0.01, 0.06), (0.006, 0.03, 0.03), bevel=0.0015)  # feed tray, left
    # Barrel with its heat shield, the carry handle, gas tube, flash hider, bipod.
    cyl_z("parkerized", (0, bore, 0.44), 0.011, 0.44)
    shield = box("parkerized", (0, bore + 0.018, 0.34), (0.03, 0.012, 0.2), bevel=0.002)
    for i in range(8):
        cut(shield, cutter_box((0, bore + 0.024, 0.255 + i * 0.024), (0.02, 0.01, 0.012)))
    cyl_z("parkerized", (0, bore - 0.022, 0.36), 0.009, 0.3)
    box("parkerized", (0, bore + 0.05, 0.25), (0.01, 0.05, 0.012), bevel=0.0015)
    box("parkerized", (0, bore + 0.074, 0.2), (0.012, 0.01, 0.1), bevel=0.002)
    hider = cyl_z("parkerized", (0, bore, 0.685), 0.012, 0.05, verts=6)
    for i in range(3):
        cut(hider, cutter_box((0, bore + 0.01, 0.672 + i * 0.01), (0.004, 0.01, 0.004)))
    cyl_z("bore", (0, bore, 0.711), 0.0029, 0.003)
    box("parkerized", (0, bore + 0.02, 0.62), (0.004, 0.026, 0.006))
    for side in (-1, 1):
        box("parkerized", (side * 0.012, bore - 0.03, 0.5), (0.008, 0.008, 0.2), bevel=0.0015, rot=(-0.2, 0, side * 0.05))
        box("rubber", (side * 0.012, bore - 0.05, 0.4), (0.014, 0.008, 0.02), bevel=0.002)
    # Grip, guard, polymer handguard over the gas system.
    pistol_grip("polymer", bore - 0.004, 0.0, rake=0.3, length=0.1, width=0.034, depth=0.044, grooves=2)
    guard_loop("parkerized", bore - 0.004, 0.02, 0.095, bore - 0.036, bore - 0.08, width=0.014)
    box("steel", (0, bore - 0.056, 0.045), (0.006, 0.022, 0.006), bevel=0.001, rot=(0.2, 0, 0))
    hg = box("polymer", (0, bore - 0.034, 0.24), (0.05, 0.04, 0.14), bevel=0.005)
    for i in range(5):
        cut(hg, cutter_box((0, bore - 0.05, 0.19 + i * 0.024), (0.06, 0.006, 0.012)))
    # The 200-round box under the gun, the belt going in.
    ammo_box = box("polymer", (0.0, bore - 0.11, 0.1), (0.07, 0.11, 0.12), bevel=0.006)
    box("polymer", (0.0, bore - 0.05, 0.1), (0.06, 0.012, 0.13), bevel=0.003)
    for i in range(6):
        box("brass", (0.034, bore - 0.032 + i * 0.006, 0.1), (0.008, 0.0045, 0.05))
    # Stock: a skeletal fixed stock with the buffer.
    profile("polymer", [(-0.07, bore + 0.03), (-0.37, bore + 0.03), (-0.39, bore + 0.02), (-0.39, bore - 0.1),
                        (-0.36, bore - 0.1), (-0.22, bore - 0.04), (-0.07, bore - 0.04)], 0.044, bevel=0.005)
    box("rubber", (0, bore - 0.035, -0.393), (0.044, 0.13, 0.008), bevel=0.002)
    finish("saw_tooth", (0, bore, 0.712), (-0.031, bore - 0.01, 0.1))


# --- Precision and hunting rifles -----------------------------------------

def marlin_brando():
    """Marlin' Brando 336: lever-action .30-30 (6 in the tube), walnut, the big loop lever, side ejection."""
    bore = 0.06
    rec = box("blued", (0, bore - 0.008, 0.06), (0.032, 0.05, 0.17), bevel=0.004)
    cut(rec, cutter_box((-0.017, bore + 0.004, 0.06), (0.006, 0.016, 0.05)))   # side ejection port
    cut(rec, cutter_box((0.017, bore - 0.02, 0.09), (0.006, 0.014, 0.04)))     # loading gate
    box("steel", (0.0175, bore - 0.02, 0.09), (0.002, 0.012, 0.036), bevel=0.0006)
    box("steel", (0, bore + 0.006, -0.02), (0.008, 0.016, 0.02), bevel=0.001, rot=(-0.5, 0, 0))  # hammer
    cyl_z("blued", (0, bore, 0.4), 0.0095, 0.5)
    cyl_z("blued", (0, bore - 0.022, 0.37), 0.008, 0.42)        # magazine tube
    for z in (0.35, 0.56):
        box("blued", (0, bore - 0.012, z), (0.022, 0.04, 0.01), bevel=0.002)  # barrel bands
    box("blued", (0, bore + 0.014, 0.62), (0.004, 0.012, 0.014), bevel=0.0006)
    sphere("brass", (0, bore + 0.02, 0.62), 0.0016)
    rear = box("blued", (0, bore + 0.012, 0.28), (0.016, 0.01, 0.008), bevel=0.0006)
    cut(rear, cutter_box((0, bore + 0.016, 0.28), (0.004, 0.008, 0.02)))
    cyl_z("bore", (0, bore, 0.651), 0.0039, 0.003)
    # Walnut fore-end and a straight-grip butt with a pistol grip cap.
    profile("walnut", [(0.14, bore - 0.01), (0.33, bore - 0.01), (0.34, bore - 0.03), (0.33, bore - 0.04), (0.14, bore - 0.04)],
            0.04, bevel=0.005)
    profile("walnut", [(-0.025, bore + 0.01), (-0.025, bore - 0.032), (-0.05, -0.02), (-0.08, -0.04), (-0.39, bore - 0.12),
                       (-0.4, bore - 0.12), (-0.4, bore + 0.01), (-0.2, bore + 0.002), (-0.06, bore + 0.006)], 0.04, bevel=0.006)
    box("rubber", (0, bore - 0.06, -0.403), (0.04, 0.13, 0.008), bevel=0.002)
    # The lever: a loop behind the trigger.
    lever = profile("blued", [(0.0, bore - 0.033), (0.11, bore - 0.033), (0.11, bore - 0.045), (0.04, bore - 0.05),
                              (0.0, bore - 0.09), (-0.05, bore - 0.09), (-0.05, bore - 0.078), (-0.01, bore - 0.074)], 0.01,
                    bevel=0.0015)
    cut(lever, profile("cut", [(-0.04, bore - 0.08), (-0.004, bore - 0.08), (0.01, bore - 0.05), (-0.004, bore - 0.045),
                               (-0.04, bore - 0.072)], 0.03))
    box("steel", (0, bore - 0.045, 0.015), (0.005, 0.02, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    finish("marlin_brando_336", (0, bore, 0.652), (-0.017, bore + 0.004, 0.06))


def bolt_action(name, bore, stock_mat, length, scope_len, heavy=False):
    cyl_z("blued", (0, bore, 0.08), 0.0165, 0.22, bevel=0.0015)
    cut(bpy.context.view_layer.objects.active, cutter_box((-0.012, bore + 0.01, 0.06), (0.02, 0.016, 0.08)))
    cyl_z("steel", (0, bore + 0.002, -0.03), 0.0095, 0.06)
    cyl_x("steel", (-0.03, bore + 0.002, -0.04), 0.004, 0.05)
    sphere("polymer" if heavy else "steel", (-0.056, bore - 0.004, -0.04), 0.011 if heavy else 0.009)
    cyl_z("nitride", (0, bore, 0.08 + length * 0.5 + 0.11), 0.012 if heavy else 0.0105, length, r2=0.015 if heavy else 0.0145)
    so = bore + 0.05
    cyl_z("blued", (0, so, 0.1), 0.015, scope_len, bevel=0.0005)
    cyl_z("blued", (0, so, 0.1 + scope_len * 0.5 + 0.035), 0.015, 0.07, r2=0.026)
    cyl_z("blued", (0, so, 0.1 + scope_len * 0.5 + 0.09), 0.026, 0.04, bevel=0.002)
    cyl_z("glass", (0, so, 0.1 + scope_len * 0.5 + 0.111), 0.023, 0.002)
    cyl_z("blued", (0, so, 0.1 - scope_len * 0.5 - 0.025), 0.015, 0.05, r2=0.02)
    cyl_z("rubber", (0, so, 0.1 - scope_len * 0.5 - 0.065), 0.02, 0.03, bevel=0.002)
    cyl_y("blued", (0, so + 0.022, 0.1), 0.011, 0.022, bevel=0.001)
    cyl_x("blued", (-0.022, so, 0.1), 0.011, 0.022, bevel=0.001)
    for z in (0.03, 0.17):
        cyl_z("blued", (0, so, z), 0.018, 0.014, bevel=0.0008)
        box("blued", (0, bore + 0.026, z), (0.016, 0.022, 0.014), bevel=0.001)
    return so


def seven_hundred_tac():
    """Remmington Seven-Hundred Tac: a police marksman's .308 (5), heavy barrel, OD tactical stock, 10x scope, bipod."""
    bore = 0.06
    bolt_action("seven_hundred_tac", bore, "od_green", 0.6, 0.24, heavy=True)
    cyl_z("bore", (0, bore, 0.80), 0.0039, 0.003)
    profile("od_green", [(0.6, bore - 0.004), (0.6, bore - 0.036), (0.2, bore - 0.05), (0.08, bore - 0.055), (0.04, bore - 0.045),
                         (0.02, -0.055), (-0.02, -0.065), (-0.06, -0.04), (-0.12, bore - 0.06), (-0.42, bore - 0.13),
                         (-0.44, bore - 0.135), (-0.44, bore + 0.03), (-0.2, bore + 0.03), (-0.07, bore + 0.004),
                         (-0.05, bore - 0.01)], 0.05, bevel=0.006)
    box("rubber", (0, bore - 0.05, -0.45), (0.046, 0.17, 0.02), bevel=0.004)
    guard_loop("blued", bore, 0.0, 0.075, bore - 0.05, bore - 0.082)
    box("steel", (0, bore - 0.064, 0.03), (0.005, 0.022, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    mag_box("blued", 0.08, bore - 0.05, 0.03, 0.03, 0.08)
    for side in (-1, 1):
        box("alu_black", (side * 0.014, bore - 0.07, 0.58), (0.008, 0.008, 0.18), bevel=0.0015, rot=(-1.3, 0, side * 0.1))
    box("alu_black", (0, bore - 0.045, 0.55), (0.04, 0.012, 0.03), bevel=0.002)
    finish("seven_hundred_tac", (0, bore, 0.802), (-0.02, bore + 0.01, 0.06))


def hair_clip():
    """Barrette Hair-Clip .50: the 14 kg .50 BMG anti-materiel rifle (10), the big arrow brake, bipod, monopod."""
    bore = 0.075
    up = box("parkerized", (0, bore + 0.01, 0.1), (0.06, 0.07, 0.5), bevel=0.004)
    cut(up, cutter_box((-0.031, bore + 0.006, 0.12), (0.008, 0.03, 0.09)))
    rail = box("alu_black", (0, bore + 0.05, 0.1), (0.021, 0.01, 0.46), bevel=0.0008)
    for i in range(45):
        cut(rail, cutter_box((0, bore + 0.055, -0.12 + i * 0.01), (0.03, 0.004, 0.005)))
    box("parkerized", (0.034, bore + 0.006, 0.18), (0.012, 0.02, 0.03), bevel=0.002)  # charging handle
    low = box("parkerized", (0, bore - 0.04, 0.05), (0.056, 0.04, 0.4), bevel=0.003)
    # The fluted barrel, the double-chamber arrowhead brake.
    cyl_z("nitride", (0, bore, 0.6), 0.018, 0.55, verts=24)
    for i in range(6):
        a = i / 6 * 2 * math.pi
        box("nitride", (math.cos(a) * 0.018, bore + math.sin(a) * 0.018, 0.55), (0.004, 0.004, 0.4))
    brake = box("nitride", (0, bore, 0.91), (0.07, 0.04, 0.09), bevel=0.004)
    for z in (0.885, 0.93):
        cut(brake, cutter_box((0, bore, z), (0.1, 0.03, 0.022)))
    cyl_z("bore", (0, bore, 0.956), 0.0065, 0.003)
    # Scope (big objective), carry handle, magazine, grip, guard.
    so = bore + 0.085
    cyl_z("blued", (0, so, 0.12), 0.017, 0.26)
    cyl_z("blued", (0, so, 0.29), 0.017, 0.08, r2=0.03)
    cyl_z("blued", (0, so, 0.35), 0.03, 0.04, bevel=0.002)
    cyl_z("glass", (0, so, 0.371), 0.027, 0.002)
    cyl_z("rubber", (0, so, -0.04), 0.022, 0.05, r2=0.024)
    for z in (0.04, 0.2):
        cyl_z("blued", (0, so, z), 0.02, 0.016, bevel=0.001)
        box("blued", (0, bore + 0.064, z), (0.02, 0.04, 0.016), bevel=0.001)
    cyl_y("blued", (0, so + 0.024, 0.12), 0.012, 0.024)
    mag_box("parkerized", 0.12, bore - 0.06, 0.1, 0.04, 0.15, ribs=2)
    pistol_grip("polymer", bore - 0.03, -0.02, rake=0.3, length=0.11, width=0.034, depth=0.046, grooves=2)
    guard_loop("parkerized", bore - 0.03, 0.0, 0.08, bore - 0.06, bore - 0.1, width=0.014)
    box("steel", (0, bore - 0.08, 0.03), (0.006, 0.022, 0.006), bevel=0.001, rot=(0.2, 0, 0))
    # Bipod (folded forward), stock with the monopod.
    for side in (-1, 1):
        box("alu_black", (side * 0.02, bore - 0.04, 0.55), (0.012, 0.012, 0.3), bevel=0.002)
        box("rubber", (side * 0.02, bore - 0.04, 0.71), (0.02, 0.02, 0.03), bevel=0.003)
    box("parkerized", (0, bore - 0.03, 0.4), (0.06, 0.02, 0.03), bevel=0.002)
    profile("parkerized", [(-0.15, bore + 0.04), (-0.48, bore + 0.04), (-0.5, bore + 0.02), (-0.5, bore - 0.12),
                           (-0.46, bore - 0.12), (-0.3, bore - 0.06), (-0.15, bore - 0.06)], 0.05, bevel=0.005)
    box("rubber", (0, bore - 0.04, -0.51), (0.05, 0.17, 0.025), bevel=0.005)
    cyl_y("alu_black", (0, bore - 0.12, -0.42), 0.009, 0.06)
    finish("hair_clip_50", (0, bore, 0.957), (-0.031, bore + 0.006, 0.12))


# --- Shotguns ---------------------------------------------------------------

def belly_nelli():
    """Belly-Nelli Super 90: the inertia-driven semi-auto 12 (7), pistol-grip stock, ghost-ring sights, the big bolt handle."""
    bore = 0.075
    rec = box("alu_black", (0, bore - 0.01, 0.05), (0.036, 0.058, 0.22), bevel=0.004)
    cut(rec, cutter_box((-0.02, bore - 0.004, 0.06), (0.01, 0.024, 0.07)))
    cut(rec, cutter_box((0, bore - 0.042, 0.07), (0.024, 0.02, 0.08)))
    box("steel", (-0.024, bore - 0.004, 0.08), (0.02, 0.012, 0.012), bevel=0.003)  # oversized bolt handle
    rail = box("alu_black", (0, bore + 0.024, 0.05), (0.021, 0.008, 0.16), bevel=0.0008)
    for i in range(15):
        cut(rail, cutter_box((0, bore + 0.028, -0.02 + i * 0.01), (0.03, 0.004, 0.005)))
    cyl_z("blued", (0, bore, 0.38), 0.0115, 0.48)
    cyl_z("bore", (0, bore, 0.621), 0.0093, 0.003)
    cyl_z("blued", (0, bore - 0.025, 0.33), 0.011, 0.35)
    cyl_z("blued", (0, bore - 0.025, 0.505), 0.012, 0.02, bevel=0.002)
    box("blued", (0, bore - 0.012, 0.5), (0.026, 0.046, 0.012), bevel=0.002)
    # Ghost-ring rear, protected post front.
    box("alu_black", (0, bore + 0.034, 0.0), (0.026, 0.014, 0.012), bevel=0.0012)
    torus_x("steel", (0, bore + 0.048, 0.0), 0.006, 0.0018, segs=20)
    fs = box("blued", (0, bore + 0.018, 0.6), (0.02, 0.02, 0.012), bevel=0.001)
    cut(fs, cutter_box((0, bore + 0.024, 0.6), (0.014, 0.014, 0.02)))
    box("sight_white", (0, bore + 0.022, 0.6), (0.002, 0.012, 0.002))
    fe = cyl_z("polymer", (0, bore - 0.018, 0.27), 0.025, 0.2, bevel=0.003)
    for i in range(6):
        cut(fe, cutter_box((0, bore - 0.045, 0.19 + i * 0.03), (0.06, 0.008, 0.012)))
    profile("polymer", [(-0.06, bore + 0.01), (-0.06, bore - 0.042), (-0.04, bore - 0.045), (-0.36, bore - 0.12),
                        (-0.36, bore + 0.006), (-0.2, bore + 0.012)], 0.042, bevel=0.005)
    pistol_grip("polymer", bore - 0.014, -0.04, rake=0.3, length=0.1, width=0.034, depth=0.044, grooves=2)
    box("rubber", (0, bore - 0.055, -0.37), (0.044, 0.135, 0.022), bevel=0.004)
    guard_loop("alu_black", bore, 0.0, 0.06, bore - 0.042, bore - 0.075)
    box("steel", (0, bore - 0.055, 0.022), (0.005, 0.022, 0.005), bevel=0.001, rot=(0.2, 0, 0))
    finish("belly_nelli_90", (0, bore, 0.622), (-0.02, bore - 0.004, 0.06))


def coach_gun():
    """Grandpa's Coach Gun: a side-by-side 12, sawn short, double triggers, outside hammers, walnut."""
    bore = 0.07
    gap = 0.0105
    rec = box("blued", (0, bore - 0.01, 0.03), (0.046, 0.05, 0.1), bevel=0.006)
    for side in (-1, 1):
        cyl_z("blued", (side * gap, bore, 0.27), 0.0118, 0.38)
        cyl_z("bore", (side * gap, bore, 0.461), 0.0093, 0.003)
        box("blued", (side * 0.016, bore + 0.014, -0.02), (0.006, 0.024, 0.008), bevel=0.0012, rot=(-0.6, 0, 0))  # hammers
    box("blued", (0, bore + 0.01, 0.27), (0.008, 0.006, 0.37), bevel=0.001)   # rib
    box("blued", (0, bore - 0.012, 0.27), (0.01, 0.008, 0.37), bevel=0.001)
    sphere("brass", (0, bore + 0.015, 0.45), 0.0022)
    box("steel", (0, bore + 0.018, -0.03), (0.01, 0.006, 0.03), bevel=0.0015)  # top lever
    # Splinter fore-end, the double triggers, the walnut stock (sawn to a pistol grip).
    profile("walnut", [(0.1, bore - 0.012), (0.24, bore - 0.012), (0.25, bore - 0.026), (0.1, bore - 0.03)], 0.04, bevel=0.004)
    guard_loop("blued", bore, -0.01, 0.06, bore - 0.035, bore - 0.068)
    for z in (0.018, 0.036):
        box("steel", (0, bore - 0.05, z), (0.004, 0.02, 0.004), bevel=0.001, rot=(0.2, 0, 0))
    profile("walnut", [(-0.02, bore + 0.006), (-0.02, bore - 0.035), (-0.04, -0.02), (-0.07, -0.04), (-0.11, -0.04),
                       (-0.1, -0.01), (-0.16, bore - 0.04), (-0.26, bore - 0.06), (-0.27, bore - 0.04), (-0.27, bore + 0.004),
                       (-0.1, bore + 0.006)], 0.04, bevel=0.006)
    finish("coach_gun", (0, bore, 0.462), (0.0, bore, -0.02))


# --- Attachments (gunplay G4d): each built at its mount point (the origin) ---
# Muzzle parts run forward (+Z) from the muzzle; top-rail parts stand up (+Y) from
# the rail; under-rail parts hang down (-Y); side parts stand out to the left (+X).

def att_suppressor():
    """A 4 cm by 17 cm can: knurled end caps, a thread collar, flat black."""
    cyl_z("nitride", (0, 0, 0.012), 0.009, 0.024, bevel=0.001)             # thread collar
    can = cyl_z("nitride", (0, 0, 0.1), 0.02, 0.17, verts=32, bevel=0.002)
    for z in (0.024, 0.176):
        cap = cyl_z("nitride", (0, 0, z), 0.0205, 0.012, verts=32, bevel=0.0015)
        for i in range(24):
            a = i / 24 * 2 * math.pi
            cut(cap, cutter_box((math.cos(a) * 0.021, math.sin(a) * 0.021, z), (0.0018, 0.0018, 0.014), rot=(0, 0, a)))
    cyl_z("bore", (0, 0, 0.1855), 0.006, 0.002)
    finish("att_suppressor", (0, 0, 0.186), (0, 0, 0))


def att_compensator():
    """A three-port compensator: the gas leaves upward."""
    comp = cyl_z("nitride", (0, 0, 0.022), 0.012, 0.044, verts=24, bevel=0.0015)
    for i in range(3):
        cut(comp, cutter_box((0, 0.01, 0.012 + i * 0.011), (0.008, 0.012, 0.005)))
    cyl_z("bore", (0, 0, 0.0445), 0.0052, 0.002)
    finish("att_compensator", (0, 0, 0.045), (0, 0, 0))


def att_reddot():
    """A tube red dot on a picatinny mount: the lens hood, the windage and elevation caps."""
    box("alu_black", (0, 0.006, 0.0), (0.024, 0.012, 0.03), bevel=0.0015)      # mount
    cyl_z("alu_black", (0, 0.032, 0.0), 0.015, 0.06, verts=28, bevel=0.001)
    cyl_z("glass", (0, 0.032, 0.031), 0.0125, 0.002)
    cyl_z("glass", (0, 0.032, -0.031), 0.0125, 0.002)
    cyl_y("alu_black", (0, 0.05, 0.0), 0.006, 0.008, bevel=0.0008)
    cyl_x("alu_black", (-0.017, 0.032, 0.0), 0.006, 0.008, bevel=0.0008)
    finish("att_reddot", (0, 0.032, 0.03), (0, 0, 0))


def att_scope():
    """A 4x combat scope: 30 mm tube, objective bell, turrets, two rings."""
    so = 0.04
    cyl_z("blued", (0, so, 0.0), 0.015, 0.14, bevel=0.0005)
    cyl_z("blued", (0, so, 0.1), 0.015, 0.06, r2=0.022)
    cyl_z("blued", (0, so, 0.14), 0.022, 0.03, bevel=0.002)
    cyl_z("glass", (0, so, 0.156), 0.019, 0.002)
    cyl_z("blued", (0, so, -0.09), 0.015, 0.04, r2=0.019)
    cyl_z("rubber", (0, so, -0.125), 0.019, 0.03, bevel=0.002)
    cyl_z("glass", (0, so, -0.141), 0.016, 0.002)
    cyl_y("blued", (0, so + 0.022, 0.0), 0.01, 0.02, bevel=0.001)
    cyl_x("blued", (-0.022, so, 0.0), 0.01, 0.02, bevel=0.001)
    for z in (-0.045, 0.045):
        cyl_z("alu_black", (0, so, z), 0.018, 0.014, bevel=0.0008)
        box("alu_black", (0, 0.012, z), (0.024, 0.024, 0.014), bevel=0.001)
    finish("att_scope", (0, so, 0.157), (0, 0, 0))


def att_light():
    """A 1,000-lumen weapon light: rail clamp, the body, the bezel and lens, a tail switch."""
    box("alu_black", (0, -0.006, 0.0), (0.024, 0.012, 0.03), bevel=0.0015)
    cyl_z("alu_black", (0, -0.026, 0.0), 0.0125, 0.085, verts=28, bevel=0.001)
    bezel = cyl_z("alu_black", (0, -0.026, 0.05), 0.016, 0.02, verts=28, bevel=0.0015)
    for i in range(12):
        a = i / 12 * 2 * math.pi
        cut(bezel, cutter_box((math.cos(a) * 0.017, -0.026 + math.sin(a) * 0.017, 0.05), (0.003, 0.003, 0.022), rot=(0, 0, a)))
    cyl_z("sight_white", (0, -0.026, 0.0605), 0.013, 0.001)
    cyl_z("rubber", (0, -0.026, -0.046), 0.009, 0.008, bevel=0.0015)
    finish("att_light", (0, -0.026, 0.061), (0, 0, 0))


def att_laser():
    """A side-rail laser module: a small box with the emitter and the adjustment screws."""
    box("alu_black", (0.006, 0, 0.0), (0.012, 0.022, 0.03), bevel=0.0015)
    box("alu_black", (0.016, 0, 0.004), (0.012, 0.018, 0.05), bevel=0.002)
    cyl_z("red_bakelite", (0.016, 0.003, 0.03), 0.003, 0.002)
    cyl_x("steel", (0.023, -0.004, -0.01), 0.002, 0.002)
    cyl_y("steel", (0.016, 0.0095, -0.01), 0.002, 0.002)
    finish("att_laser", (0.016, 0.003, 0.031), (0, 0, 0))


def att_foregrip():
    """A vertical fore grip: rail clamp, a ribbed polymer post, an end cap."""
    box("polymer", (0, -0.006, 0.0), (0.024, 0.012, 0.035), bevel=0.0015)
    grip = cyl_y("polymer", (0, -0.055, 0.0), 0.014, 0.09, verts=24, bevel=0.002)
    for i in range(5):
        cut(grip, cyl_y("cut", (0, -0.035 - i * 0.012, 0.0), 0.02, 0.003))
    cyl_y("polymer", (0, -0.102, 0.0), 0.016, 0.006, bevel=0.002)
    finish("att_foregrip", (0, -0.1, 0), (0, 0, 0))


def bean_bag():
    """Bean-Bag Mossbird: the Mossbird 500 with orange furniture, so nobody loads it with buckshot by mistake."""
    orange = MATS["sight_orange"]
    MATS["polymer_orange"] = ((0.95, 0.4, 0.05), 0.6, 0.0)
    old = MATS["polymer"]
    MATS["polymer"] = MATS["polymer_orange"]
    try:
        mossbird(name="bean_bag_mossbird")
    finally:
        MATS["polymer"] = old


GUNS = {
    "glockenspiel_g19": glockenspiel,
    "uzi_does_it": uzi,
    "kalashnicough_ak": kalashnicough,
    "mossbird_500": mossbird,
    "wimpchester_70": wimpchester,
    "mutual_peace_9": mutual_peace,
    "cold_m1911": cold_m1911,
    "pocket_rocket": pocket_rocket,
    "six_pack_357": six_pack,
    "dessert_eagle": dessert_eagle,
    "plinker_mk4": plinker,
    "tazzer_ten": tazzer,
    "mp_five": mp_five,
    "mac_n_cheese_10": mac_n_cheese,
    "shy_town_typewriter": typewriter,
    "m4_ever": m4_ever,
    "scarred_h": scarred_h,
    "ranch_hand": ranch_hand,
    "ten_twenty_two": ten_twenty_two,
    "saw_tooth": saw_tooth,
    "marlin_brando_336": marlin_brando,
    "seven_hundred_tac": seven_hundred_tac,
    "hair_clip_50": hair_clip,
    "belly_nelli_90": belly_nelli,
    "coach_gun": coach_gun,
    "bean_bag_mossbird": bean_bag,
    "att_suppressor": att_suppressor,
    "att_compensator": att_compensator,
    "att_reddot": att_reddot,
    "att_scope": att_scope,
    "att_light": att_light,
    "att_laser": att_laser,
    "att_foregrip": att_foregrip,
}

for name, build in GUNS.items():
    if ONLY and name not in ONLY:
        continue
    reset()
    build()
