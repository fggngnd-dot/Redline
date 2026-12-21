"""Redline's rooftop kit (prop kit PK2), built in Blender (headless) and baked.

    python tools/blender/make_roof_kit.py -- assets/models/redline_kits/roof [names...]

Modelled from real-world reference: packaged rooftop units (the 3-5 ton and
7-12 ton commercial sizes in makers' submittal sheets: about 1.9 x 1.2 x 1.0 m
and 2.7 x 1.6 x 1.2 m on a roof curb), residential split condensers (about
0.75 m cubes with a top fan), upblast kitchen exhaust fans on curbs, mushroom
and wind-turbine vents, plumbing vent stacks, roof hatches, domed skylights,
a satellite dish and an old TV aerial. Our own shapes and our own maker plates
(KOOLAIRE, BREEZWAY, FROSTLINE); nothing taken from any game.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import propkit as pk  # noqa: E402
from propkit import box, cyl, mat, tube  # noqa: E402

R = math.radians


def grille(mname, center, r, z, rings=4, spokes=8, wire=0.006):
    """A round wire fan guard lying flat, seen from above."""
    for i in range(1, rings + 1):
        rr = r * i / rings
        pts = [(center[0] + rr * math.cos(a * 2 * math.pi / 24), center[1] + rr * math.sin(a * 2 * math.pi / 24), z)
               for a in range(25)]
        tube(mname, pts, wire, 6)
    for k in range(spokes):
        a = k * 2 * math.pi / spokes
        tube(mname, [(center[0], center[1], z), (center[0] + r * math.cos(a), center[1] + r * math.sin(a), z)], wire, 6)


def fan_blades(mname, center, r, z, blades=4):
    for k in range(blades):
        a = k * 2 * math.pi / blades
        box(mname, (center[0] + 0.5 * r * math.cos(a), center[1] + 0.5 * r * math.sin(a), z),
            (r * 0.8, r * 0.28, 0.008), 0.0, rot=(R(18), 0, a))
    cyl(mname, (center[0], center[1], z), r * 0.14, 0.06, 12)


def louvres(mname, x0, x1, y, z0, z1, pitch=0.035, depth=0.02, axis="x"):
    """Coil guard slats across a face (axis = which way the face runs)."""
    n = max(2, int((z1 - z0) / pitch))
    for i in range(n):
        z = z0 + (i + 0.5) * (z1 - z0) / n
        if axis == "x":
            box(mname, ((x0 + x1) / 2, y, z), (x1 - x0, depth, 0.008), 0.0, rot=(R(35), 0, 0))
        else:
            box(mname, (y, (x0 + x1) / 2, z), (depth, x1 - x0, 0.008), 0.0, rot=(0, R(35), 0))


def plate(mname, center, size, rot=(0, 0, 0)):
    return box(mname, center, size, 0.0, rot=rot)


def rtu(length, width, height, fans, seed_tint):
    """A packaged rooftop unit on its curb: cabinet, condenser coil end with
    louvres, fans on top, service doors with handles, a rain hood on the
    outdoor air intake, a disconnect box and conduit."""
    body = mat("rtu_paint_%d" % seed_tint, [(0.56, 0.55, 0.5), (0.5, 0.52, 0.53), (0.62, 0.6, 0.55)][seed_tint], 0.55, 0.15, 0.7)
    curb = mat("curb", (0.32, 0.32, 0.31), 0.7, 0.4, 0.9)
    dark = mat("coil_dark", (0.04, 0.045, 0.045), 0.6, 0.5, 0.5)
    guard = mat("guard_black", (0.02, 0.02, 0.02), 0.5, 0.6, 0.4)
    steel = mat("galv", (0.42, 0.43, 0.43), 0.4, 0.9, 0.6)
    label = mat("label", (0.75, 0.74, 0.7), 0.6, 0.0, 0.3)
    red = mat("label_red", (0.5, 0.05, 0.04), 0.5, 0.0, 0.3)
    L, W, H = length, width, height
    cz = 0.35  # the curb
    box(curb, (0, 0, cz / 2), (L * 0.92, W * 0.9, cz), 0.01)
    box(steel, (0, 0, cz + 0.02), (L * 0.96, W * 0.96, 0.04), 0.005)  # base rail
    z0 = cz + 0.04
    # Cabinet: the air-handling half, then the condenser half (open coil sides).
    split = -L * 0.5 + L * 0.55
    box(body, ((-L / 2 + split) / 2, 0, z0 + H / 2), (split + L / 2, W, H), 0.012)
    box(dark, ((split + L / 2) / 2, 0, z0 + H * 0.47), (L / 2 - split, W * 0.94, H * 0.9), 0.0)
    for y in (-W / 2, W / 2):
        louvres(guard, split + 0.03, L / 2 - 0.03, y + (0.012 if y < 0 else -0.012) * -1, z0 + 0.06, z0 + H * 0.9)
    louvres(guard, -W / 2 + 0.03, W / 2 - 0.03, L / 2 + 0.01, z0 + 0.06, z0 + H * 0.9, axis="y")
    # Corner posts and top on the condenser half.
    for x in (split, L / 2 - 0.03):
        for y in (-W / 2 + 0.03, W / 2 - 0.03):
            box(body, (x, y, z0 + H / 2), (0.06, 0.06, H), 0.004)
    box(body, ((split + L / 2) / 2, 0, z0 + H - 0.02), (L / 2 - split, W, 0.04), 0.006)
    # Fans on the condenser top.
    fr = min(W * 0.36, (L / 2 - split) / (2 * fans) * 0.9)
    for i in range(fans):
        fx = split + (L / 2 - split) * (i + 0.5) / fans
        cyl(body, (fx, 0, z0 + H + 0.04), fr * 1.08, 0.08, 28)
        cyl(dark, (fx, 0, z0 + H + 0.06), fr, 0.06, 28)
        fan_blades(steel, (fx, 0), fr * 0.9, z0 + H + 0.02, 4)
        grille(guard, (fx, 0), fr, z0 + H + 0.085, 4, 8)
    # Service doors along the air-handling side: seams, hinges, quarter-turn latches.
    n_doors = max(2, int((split + L / 2) / 0.55))
    dw = (split + L / 2) / n_doors
    for i in range(n_doors):
        x = -L / 2 + dw * (i + 0.5)
        plate(guard, (x - dw / 2, -W / 2 - 0.002, z0 + H / 2), (0.006, 0.004, H * 0.92))
        for zz in (z0 + H * 0.3, z0 + H * 0.7):
            cyl(steel, (x + dw * 0.32, -W / 2 - 0.008, zz), 0.018, 0.02, 10, rot=(R(90), 0, 0))
    # Outdoor-air hood on the end: a sloped rain hood with a bird screen.
    box(body, (-L / 2 - 0.12, 0, z0 + H * 0.62), (0.26, W * 0.6, 0.03), 0.005, rot=(0, R(-28), 0))
    for y in (-W * 0.3, W * 0.3):
        box(body, (-L / 2 - 0.12, y, z0 + H * 0.5), (0.24, 0.015, H * 0.28), 0.0)
    louvres(guard, -W * 0.28, W * 0.28, -L / 2 - 0.2, z0 + H * 0.38, z0 + H * 0.6, pitch=0.03, axis="y")
    # Maker plate, warning label, disconnect box with conduit down to the curb.
    plate(label, (-L * 0.2, -W / 2 - 0.004, z0 + H * 0.82), (0.3, 0.004, 0.1))
    plate(red, (-L * 0.2, -W / 2 - 0.005, z0 + H * 0.82), (0.08, 0.004, 0.04))
    plate(label, (-L * 0.38, -W / 2 - 0.004, z0 + H * 0.2), (0.12, 0.004, 0.16))
    box(steel, (-L / 2 + 0.25, -W / 2 - 0.1, z0 + 0.45), (0.22, 0.12, 0.3), 0.01)
    tube(steel, [(-L / 2 + 0.25, -W / 2 - 0.1, z0 + 0.3), (-L / 2 + 0.25, -W / 2 - 0.1, 0.06),
                 (-L / 2 + 0.25, -W / 2 - 0.6, 0.06)], 0.012, 8)
    # Gas line on its sleeper blocks (kitchens and heat: most units burn gas).
    gas = mat("gas_yellow", (0.62, 0.48, 0.05), 0.5, 0.2, 0.7)
    tube(gas, [(-L / 2 + 0.5, W / 2 + 0.03, z0 + 0.25), (-L / 2 + 0.5, W / 2 + 0.25, z0 + 0.25),
               (-L / 2 + 0.5, W / 2 + 0.25, 0.12), (-L / 2 - 0.6, W / 2 + 0.25, 0.12)], 0.016, 8)
    box(curb, (-L / 2 - 0.3, W / 2 + 0.25, 0.04), (0.2, 0.15, 0.08), 0.01)


def rtu_small():
    rtu(1.9, 1.2, 0.95, 1, 0)


def rtu_medium():
    rtu(2.7, 1.6, 1.2, 2, 1)


def rtu_large():
    rtu(4.2, 2.1, 1.45, 3, 2)


def condenser():
    """A split-system condenser on a pad: coil guard on four sides, top fan."""
    body = mat("cond_paint", (0.5, 0.5, 0.47), 0.5, 0.2, 0.7)
    dark = mat("coil_dark", (0.04, 0.045, 0.045), 0.6, 0.5, 0.5)
    guard = mat("guard_black", (0.02, 0.02, 0.02), 0.5, 0.6, 0.4)
    steel = mat("galv", (0.42, 0.43, 0.43), 0.4, 0.9, 0.6)
    pad = mat("pad", (0.36, 0.35, 0.33), 0.85, 0.0, 0.9)
    copper = mat("copper", (0.45, 0.22, 0.1), 0.35, 1.0, 0.6)
    insul = mat("insulation", (0.03, 0.03, 0.03), 0.8, 0.0, 0.5)
    S, H = 0.76, 0.8
    box(pad, (0, 0, 0.05), (0.95, 0.95, 0.1), 0.01)
    z0 = 0.1
    box(body, (0, 0, z0 + 0.04), (S, S, 0.08), 0.008)
    box(dark, (0, 0, z0 + H / 2), (S - 0.04, S - 0.04, H - 0.1), 0.0)
    for y in (-S / 2, S / 2):
        louvres(guard, -S / 2 + 0.05, S / 2 - 0.05, y, z0 + 0.1, z0 + H - 0.08, pitch=0.03)
    for x in (-S / 2, S / 2):
        louvres(guard, -S / 2 + 0.05, S / 2 - 0.05, x, z0 + 0.1, z0 + H - 0.08, pitch=0.03, axis="y")
    for x in (-S / 2 + 0.02, S / 2 - 0.02):
        for y in (-S / 2 + 0.02, S / 2 - 0.02):
            box(body, (x, y, z0 + H / 2), (0.05, 0.05, H), 0.004)
    box(body, (0, 0, z0 + H), (S, S, 0.04), 0.008)
    cyl(dark, (0, 0, z0 + H + 0.01), 0.27, 0.04, 28)
    fan_blades(steel, (0, 0), 0.25, z0 + H - 0.03, 3)
    grille(guard, (0, 0), 0.28, z0 + H + 0.035, 5, 10)
    # Service panel corner, line set into the wall side, the disconnect.
    box(body, (S / 2 - 0.12, -S / 2 - 0.005, z0 + H * 0.6), (0.22, 0.012, H * 0.6), 0.004)
    tube(insul, [(S / 2 - 0.08, -S / 2 - 0.03, z0 + 0.3), (S / 2 + 0.2, -S / 2 - 0.03, z0 + 0.3),
                 (S / 2 + 0.2, -S / 2 - 0.03, z0 + 0.05)], 0.02, 8)
    tube(copper, [(S / 2 - 0.08, -S / 2 - 0.06, z0 + 0.22), (S / 2 + 0.26, -S / 2 - 0.06, z0 + 0.22),
                  (S / 2 + 0.26, -S / 2 - 0.06, z0 + 0.05)], 0.008, 8)
    box(steel, (-S / 2 - 0.08, 0.1, z0 + 0.55), (0.1, 0.22, 0.3), 0.008)


def exhaust_fan():
    """An upblast kitchen exhaust fan on a tall curb, with the grease trap."""
    al = mat("alu", (0.6, 0.6, 0.6), 0.35, 0.9, 0.6)
    curb = mat("curb", (0.32, 0.32, 0.31), 0.7, 0.4, 0.9)
    guard = mat("guard_black", (0.02, 0.02, 0.02), 0.5, 0.6, 0.4)
    grease = mat("grease", (0.12, 0.08, 0.03), 0.25, 0.0, 1.0)
    box(curb, (0, 0, 0.25), (0.75, 0.75, 0.5), 0.01)
    box(al, (0, 0, 0.53), (0.86, 0.86, 0.06), 0.008)
    # Venturi body and wind band (spun aluminium shells).
    cyl(al, (0, 0, 0.75), 0.36, 0.38, 32)
    cyl(al, (0, 0, 0.98), 0.42, 0.1, 32)
    cyl(guard, (0, 0, 1.03), 0.34, 0.01, 32)
    grille(guard, (0, 0), 0.34, 1.04, 3, 6)
    cyl(al, (0, 0, 0.6), 0.4, 0.06, 32)
    # Motor cover hinge and breather tube, grease box and the stain under it.
    box(al, (0.38, 0, 0.85), (0.06, 0.12, 0.08), 0.005)
    tube(al, [(0.0, 0.36, 0.7), (0.0, 0.5, 0.7), (0.0, 0.5, 0.56)], 0.015, 8)
    box(al, (-0.47, 0, 0.6), (0.12, 0.25, 0.14), 0.006)
    box(grease, (-0.6, 0.0, 0.003), (0.6, 0.7, 0.006), 0.0)


def mushroom_vent():
    al = mat("alu", (0.58, 0.58, 0.57), 0.4, 0.9, 0.7)
    curb = mat("curb", (0.32, 0.32, 0.31), 0.7, 0.4, 0.9)
    guard = mat("screen", (0.05, 0.05, 0.05), 0.6, 0.6, 0.4)
    box(curb, (0, 0, 0.18), (0.6, 0.6, 0.36), 0.01)
    cyl(al, (0, 0, 0.42), 0.24, 0.12, 24)
    cyl(guard, (0, 0, 0.55), 0.23, 0.14, 24)
    # The cap: a shallow dome.
    import bpy
    bpy.ops.mesh.primitive_uv_sphere_add(segments=28, ring_count=8, radius=0.36, location=(0, 0, 0.6))
    o = bpy.context.active_object
    o.scale = (1, 1, 0.42)
    bpy.ops.object.transform_apply(scale=True)
    o["mat"] = al
    bpy.ops.object.shade_smooth()


def turbine_vent():
    """A whirlybird: curved vanes on a spinning ball over a round throat."""
    al = mat("alu", (0.62, 0.62, 0.6), 0.35, 0.9, 0.8)
    flash = mat("flashing", (0.34, 0.34, 0.33), 0.6, 0.6, 0.9)
    box(flash, (0, 0, 0.01), (0.55, 0.55, 0.02), 0.0)
    cyl(al, (0, 0, 0.15), 0.15, 0.28, 20)
    cyl(al, (0, 0, 0.3), 0.18, 0.03, 20)
    n = 22
    for k in range(n):
        a = k * 2 * math.pi / n
        pts = []
        for t in range(9):
            u = t / 8
            rr = 0.13 + 0.12 * math.sin(math.pi * u)
            aa = a + 0.5 * u
            pts.append((rr * math.cos(aa), rr * math.sin(aa), 0.32 + 0.32 * u))
        tube(al, pts, 0.012, 4)
    cyl(al, (0, 0, 0.66), 0.08, 0.03, 16)


def vent_stacks():
    """Plumbing vents: a cluster of pipes through lead boots, one with a gooseneck."""
    pipe = mat("pvc_black", (0.03, 0.03, 0.03), 0.45, 0.0, 0.6)
    cast = mat("cast_iron", (0.12, 0.1, 0.09), 0.7, 0.6, 0.9)
    lead = mat("lead", (0.3, 0.31, 0.32), 0.6, 0.5, 0.8)
    for (x, y, h, m) in [(0, 0, 0.55, pipe), (0.35, 0.12, 0.42, cast), (-0.28, 0.2, 0.36, pipe)]:
        box(lead, (x, y, 0.01), (0.3, 0.3, 0.02), 0.0)
        cyl(lead, (x, y, 0.06), 0.07, 0.1, 14)
        cyl(m, (x, y, h / 2), 0.05, h, 14)
    # Gooseneck (a bathroom fan outlet).
    tube(lead, [(-0.1, -0.4, 0.0), (-0.1, -0.4, 0.45), (-0.1, -0.25, 0.6), (-0.1, -0.1, 0.5), (-0.1, -0.1, 0.38)], 0.07, 12)
    box(lead, (-0.1, -0.4, 0.01), (0.35, 0.35, 0.02), 0.0)


def roof_hatch():
    steel = mat("hatch_grey", (0.38, 0.39, 0.38), 0.5, 0.6, 0.8)
    curb = mat("curb", (0.32, 0.32, 0.31), 0.7, 0.4, 0.9)
    yellow = mat("safety_yellow", (0.75, 0.55, 0.04), 0.5, 0.2, 0.8)
    box(curb, (0, 0, 0.15), (0.98, 1.1, 0.3), 0.01)
    box(steel, (0, 0, 0.33), (1.02, 1.14, 0.06), 0.012)
    box(steel, (0, 0, 0.37), (0.9, 1.0, 0.02), 0.004)
    for x in (-0.3, 0.3):
        box(steel, (x, 0.58, 0.3), (0.1, 0.03, 0.08), 0.004)
    box(steel, (0, -0.59, 0.28), (0.16, 0.04, 0.05), 0.004)
    # The safety post (a telescoping grab rail) and a hand rail stub.
    tube(yellow, [(0.38, -0.52, 0.3), (0.38, -0.52, 1.1)], 0.02, 8)


def skylight():
    curb = mat("curb", (0.32, 0.32, 0.31), 0.7, 0.4, 0.9)
    frame = mat("frame_alu", (0.55, 0.56, 0.56), 0.35, 0.9, 0.6)
    dome = mat("dome_white", (0.78, 0.8, 0.8), 0.2, 0.0, 0.8)
    box(curb, (0, 0, 0.12), (1.3, 1.3, 0.24), 0.01)
    box(frame, (0, 0, 0.26), (1.36, 1.36, 0.05), 0.008)
    import bpy
    bpy.ops.mesh.primitive_uv_sphere_add(segments=4, ring_count=6, radius=0.92, location=(0, 0, 0.27))
    o = bpy.context.active_object
    o.rotation_euler = (0, 0, R(45))
    o.scale = (1, 1, 0.3)
    bpy.ops.object.transform_apply(scale=True, rotation=True)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -0.01], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()
    o["mat"] = dome


def satellite_dish():
    """A small dish on a non-penetrating mount weighed down with blocks."""
    white = mat("dish_white", (0.7, 0.7, 0.68), 0.45, 0.0, 0.7)
    steel = mat("galv", (0.42, 0.43, 0.43), 0.4, 0.9, 0.6)
    block = mat("block", (0.42, 0.41, 0.38), 0.9, 0.0, 0.9)
    black = mat("lnb_black", (0.03, 0.03, 0.03), 0.5, 0.0, 0.4)
    for (x, y) in [(-0.35, -0.35), (0.35, -0.35), (-0.35, 0.35), (0.35, 0.35)]:
        box(block, (x, y, 0.05), (0.4, 0.2, 0.1), 0.01)
    box(steel, (0, 0, 0.11), (0.9, 0.06, 0.03), 0.004)
    box(steel, (0, 0, 0.11), (0.06, 0.9, 0.03), 0.004)
    cyl(steel, (0, 0, 0.55), 0.03, 0.9, 12)
    for a in (0, 120, 240):
        tube(steel, [(0, 0, 0.6), (0.38 * math.cos(R(a)), 0.38 * math.sin(R(a)), 0.13)], 0.012, 6)
    import bpy
    bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=12, radius=0.45, location=(0, 0, 0))
    o = bpy.context.active_object
    o.scale = (1, 1, 0.3)
    bpy.ops.object.transform_apply(scale=True)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z > 0.005], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()
    m = o.modifiers.new("thick", "SOLIDIFY")
    m.thickness = 0.012
    o["mat"] = white
    # Face it up and south-ish (toward the satellites), on top of the mast.
    o.rotation_euler = (R(-62), 0, 0)
    o.location = (0, -0.05, 1.05)
    bpy.ops.object.shade_smooth()
    tube(steel, [(0, -0.06, 1.0), (0, -0.48, 1.25)], 0.01, 6)
    box(black, (0, -0.5, 1.27), (0.07, 0.1, 0.07), 0.01, rot=(R(-30), 0, 0))


def aerial():
    """An old TV aerial: a mast in a tripod, a long Yagi and a rabbit-ear UHF bowtie."""
    steel = mat("alu_dull", (0.48, 0.48, 0.47), 0.5, 0.8, 0.8)
    rust = mat("rust", (0.25, 0.12, 0.06), 0.85, 0.3, 0.9)
    cyl(steel, (0, 0, 1.6), 0.02, 3.2, 10)
    for a in (0, 120, 240):
        tube(rust, [(0, 0, 0.9), (0.6 * math.cos(R(a)), 0.6 * math.sin(R(a)), 0.0)], 0.01, 6)
    # Guy wires down to the roof corners (thin).
    for a in (60, 180, 300):
        tube(steel, [(0, 0, 2.6), (2.2 * math.cos(R(a)), 2.2 * math.sin(R(a)), 0.0)], 0.0025, 4)
    box(steel, (0, 0, 3.1), (0.02, 2.4, 0.02), 0.0)  # boom
    for i in range(12):
        y = -1.1 + i * 0.2
        w = 1.4 - i * 0.07
        box(steel, (0, y, 3.1), (w, 0.012, 0.012), 0.0)
    box(steel, (0, 0, 2.5), (0.02, 0.9, 0.02), 0.0)
    for i in range(5):
        y = -0.35 + i * 0.17
        box(steel, (0, y, 2.5), (0.5, 0.01, 0.01), 0.0, rot=(0, R(25), 0))
        box(steel, (0, y, 2.5), (0.5, 0.01, 0.01), 0.0, rot=(0, R(-25), 0))


def pipe_run():
    """A run of pipes and conduit on sleeper blocks (gas, condensate, power)."""
    gas = mat("gas_yellow", (0.62, 0.48, 0.05), 0.5, 0.2, 0.7)
    galv = mat("galv", (0.42, 0.43, 0.43), 0.4, 0.9, 0.6)
    rubber = mat("sleeper", (0.05, 0.05, 0.05), 0.9, 0.0, 0.6)
    for x in (-2.4, -0.8, 0.8, 2.4):
        box(rubber, (x, 0, 0.05), (0.2, 0.4, 0.1), 0.01)
        box(galv, (x, 0, 0.11), (0.06, 0.42, 0.02), 0.0)
    tube(gas, [(-3, -0.1, 0.15), (3, -0.1, 0.15)], 0.03, 10)
    tube(galv, [(-3, 0.05, 0.14), (3, 0.05, 0.14)], 0.015, 8)
    tube(galv, [(-3, 0.14, 0.14), (3, 0.14, 0.14)], 0.012, 8)


PROPS = {
    "rtu_small": rtu_small,
    "rtu_medium": rtu_medium,
    "rtu_large": rtu_large,
    "condenser": condenser,
    "exhaust_fan": exhaust_fan,
    "mushroom_vent": (mushroom_vent, 256),
    "turbine_vent": (turbine_vent, 256),
    "vent_stacks": (vent_stacks, 256),
    "roof_hatch": (roof_hatch, 256),
    "skylight": (skylight, 256),
    "satellite_dish": (satellite_dish, 256),
    "aerial": (aerial, 256),
    "pipe_run": (pipe_run, 256),
}

if __name__ == "__main__":
    pk.run(PROPS)
