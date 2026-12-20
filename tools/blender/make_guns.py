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
}
METAL_GROUP = {"blued", "parkerized", "nitride", "steel", "bore", "brass", "alu_black"}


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


def mossbird():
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
    finish("mossbird_500", (0, bore, 0.702), (-0.02, bore + 0.01, 0.09))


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


GUNS = {
    "glockenspiel_g19": glockenspiel,
    "uzi_does_it": uzi,
    "kalashnicough_ak": kalashnicough,
    "mossbird_500": mossbird,
    "wimpchester_70": wimpchester,
}

for name, build in GUNS.items():
    if ONLY and name not in ONLY:
        continue
    reset()
    build()
