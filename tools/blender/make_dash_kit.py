"""Builds the odometers that go on a car's speedometer dial, in Blender, headless, as one glTF kit.

    python tools/blender/make_dash_kit.py -- assets/models/dash          (the bpy wheel)
    blender -b -P tools/blender/make_dash_kit.py -- assets/models/dash   (or Blender itself)
    ... -- <out dir> --preview <png>   also renders both odometers, lit

Two kinds, Redline's own design at their real size:
  - Rolling drums (a car built before about 2004): a black bezel with a slot, five black number drums with white
    figures and a white tenths drum with black ones, each drum a real cylinder with its figures printed round it.
  - A lit display (newer cars): a black glass panel, seven-segment figures (each segment its own bar, a lit one
    and an unlit ghost of it), "ODO" and "mi" beside them.
The game (game/src/vehicles/Odometer.cpp) places a kit on the dial under the needle's pivot, sized to the dial, turns
each drum to its figure and lights the segments a figure needs. It builds nothing itself.

No image textures: each part's colour, roughness and metalness are its glTF material (GearProps::loadKit reads the
kit; the names say what each part is made of), and Cycles bakes ambient occlusion into a vertex colour (COLOR_0).

Conventions (glTF / game): metres. The odometer faces +Z (toward the driver; Blender -Y), up is +Y (Blender +Z),
+X to the right. The origin is the middle of the window. A drum turns about +X: turned by k x 36 degrees it shows k.

Committed output: assets/models/dash/dash_kit.gltf + dash_kit.bin, so fresh clones build without Blender.
"""
import math
import os
import sys

import bpy  # (first: the bpy wheel provides bmesh and mathutils)
import bmesh
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "dash_out"
PREVIEW = argv[argv.index("--preview") + 1] if "--preview" in argv else None
BAKE = "--nobake" not in argv

MM = 0.001
DRUM_R = 5.0 * MM        # drum radius
DRUM_W = 3.6 * MM        # drum width
DRUM_GAP = 0.45 * MM     # between drums (the bezel's dividers show there)
DRUMS = 6                # five whole miles and the tenths
FIG_H = 3.1 * MM         # figure height on a drum
LCD_CELL = 2.35 * MM     # one figure's width on the display
LCD_H = 3.6 * MM         # its height
LCD_DIGITS = 6
SLANT = math.radians(7.0)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 48
    sc.view_settings.view_transform = "Standard"


def mat(name, color, rough=0.5, metal=0.0, emit=0.0):
    if name in bpy.data.materials:
        return name
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    lin = tuple(((c + 0.055) / 1.055) ** 2.4 if c > 0.04045 else c / 12.92 for c in color) + (1.0,)
    bsdf.inputs["Base Color"].default_value = lin
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if emit > 0:
        bsdf.inputs["Emission Color"].default_value = lin
        bsdf.inputs["Emission Strength"].default_value = emit
    return name


def palette():
    return {
        "bezel": mat("plastic_bezel_black", (0.03, 0.03, 0.035), 0.68),
        "drum": mat("plastic_drum_black", (0.025, 0.025, 0.028), 0.75),
        "figure": mat("paint_figure_white", (0.95, 0.94, 0.9), 0.45),
        "tenthdrum": mat("plastic_drum_white", (0.88, 0.87, 0.82), 0.5),
        "tenthfig": mat("paint_figure_black", (0.03, 0.03, 0.03), 0.55),
        "lip": mat("metal_lip_chrome", (0.8, 0.8, 0.82), 0.2, 1.0),
        "back": mat("plastic_back", (0.015, 0.015, 0.017), 0.8),
        "lcdglass": mat("plastic_lcd_glass", (0.012, 0.014, 0.016), 0.08),
        "lcdframe": mat("plastic_lcd_frame", (0.02, 0.02, 0.022), 0.35),
        "seg": mat("led_segment", (0.86, 0.93, 1.0), 0.2, 0.0, 6.0),
        "ghost": mat("plastic_segment_ghost", (0.022, 0.025, 0.028), 0.6),
        "label": mat("led_label", (0.86, 0.93, 1.0), 0.2, 0.0, 6.0),
    }


P = {}


def link(o):
    bpy.context.scene.collection.objects.link(o)
    return o


def finish(o, m, smooth=False):
    o.data.materials.clear()
    o.data.materials.append(bpy.data.materials[m])
    for poly in o.data.polygons:
        poly.use_smooth = smooth
    return o


def from_bmesh(name, bm, m, smooth=False):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return finish(link(bpy.data.objects.new(name, me)), m, smooth)


def game(x, y, z):
    """Game frame (x right, y up, z toward the driver) to Blender (x right, -y toward the driver, z up)."""
    return Vector((x, -z, y))


def box(bm, lo, hi, bevel=0.0):
    """An axis box in game coordinates (lo, hi corners), into bm; bevelled edges when asked."""
    geom = bmesh.ops.create_cube(bm, size=1.0)["verts"]
    c = [(a + b) / 2 for a, b in zip(lo, hi)]
    s = [abs(b - a) for a, b in zip(lo, hi)]
    for v in geom:
        v.co = game(c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2])
    if bevel > 0:
        edges = list({e for v in geom for e in v.link_edges})
        bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=2, affect="EDGES", profile=0.5)


def frame(bm, w, h, t, depth, z, bevel):
    """A rectangular frame (outer w x h, bars t wide) at depth z .. z + depth."""
    box(bm, (-w / 2, h / 2 - t, z), (w / 2, h / 2, z + depth), bevel)
    box(bm, (-w / 2, -h / 2, z), (w / 2, -h / 2 + t, z + depth), bevel)
    box(bm, (-w / 2, -h / 2 + t, z), (-w / 2 + t, h / 2 - t, z + depth), bevel)
    box(bm, (w / 2 - t, -h / 2 + t, z), (w / 2, h / 2 - t, z + depth), bevel)


def glyph(text, size, bold=True):
    """A figure as a flat mesh (x right, y up, centred), from Blender's own font."""
    cu = bpy.data.curves.new("t", "FONT")
    cu.body = text
    cu.size = size
    cu.align_x = "CENTER"
    cu.align_y = "CENTER"
    cu.resolution_u = 6
    cu.offset_y = 0.0
    if bold:
        cu.offset = 0.012 * size  # (a little heavier: dial figures are bold)
    o = link(bpy.data.objects.new("t", cu))
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
    bpy.data.objects.remove(o)
    bm = bmesh.new()
    bm.from_mesh(me)
    bpy.data.meshes.remove(me)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    # Blender's font sits on its baseline: centre it on its own box, scaled to `size` tall.
    xs = [v.co.x for v in bm.verts]
    ys = [v.co.y for v in bm.verts]
    cx, cy, hh = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, max(ys) - min(ys)
    k = size / max(hh, 1e-9)
    # Fine enough to lie round a drum: no edge longer than a tenth of the figure (a "1" is one long quad).
    for _ in range(6):
        long_edges = [e for e in bm.edges if e.calc_length() * k > size * 0.1]
        if not long_edges:
            break
        bmesh.ops.subdivide_edges(bm, edges=long_edges, cuts=1, use_grid_fill=False)
        bmesh.ops.triangulate(bm, faces=bm.faces[:])
    pts = [((v.co.x - cx) * k, (v.co.y - cy) * k) for v in bm.verts]
    tris = [[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    return pts, tris


# --- The rolling drums ------------------------------------------------------------


def drum(name, body, figure):
    """One number drum: a cylinder about +X with 0..9 printed round it (figure k at k x 36 degrees)."""
    bm = bmesh.new()
    seg = 60
    ring = []
    for side in (-1, 1):
        row = []
        for i in range(seg):
            a = math.tau * i / seg
            row.append(bm.verts.new(game(side * DRUM_W / 2, DRUM_R * math.sin(a), DRUM_R * math.cos(a))))
        ring.append(row)
    for i in range(seg):
        j = (i + 1) % seg
        bm.faces.new((ring[0][i], ring[0][j], ring[1][j], ring[1][i]))
    for row, flip in ((ring[0], True), (ring[1], False)):
        bm.faces.new(list(reversed(row)) if flip else row)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    # A small chamfer round each rim, as a moulded drum has.
    rims = [e for e in bm.edges if len(e.link_faces) == 2 and abs(e.verts[0].co.x - e.verts[1].co.x) < 1e-9 and abs(abs(e.verts[0].co.x) - DRUM_W / 2) < 1e-9]
    bmesh.ops.bevel(bm, geom=rims, offset=0.18 * MM, segments=2, affect="EDGES")
    d = from_bmesh(name, bm, body, smooth=True)
    # The figures, laid round the drum a hair proud of it.
    fb = bmesh.new()
    for k in range(10):
        pts, tris = glyph(str(k), FIG_H)
        alpha = math.radians(36.0 * k)
        r = DRUM_R + 0.02 * MM
        vs = []
        for x, y in pts:
            a = alpha + y / DRUM_R
            vs.append(fb.verts.new(game(x * 0.92, r * math.sin(a), r * math.cos(a))))
        for t in tris:
            try:
                fb.faces.new([vs[i] for i in t])
            except ValueError:
                pass
    for f in fb.faces:
        mid = f.calc_center_median()
        if f.normal.dot(Vector((0.0, mid.y, mid.z))) < 0:
            f.normal_flip()
    f = from_bmesh(name + "_fig", fb, figure)
    return join([d, f], name)


def join(objs, name):
    for s in bpy.context.selected_objects:
        s.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    objs[0].name = name
    objs[0].data.name = name
    return objs[0]


def drum_bezel():
    """The slot the drums show through: a black moulded bezel, a chrome lip round the slot, dividers, a dark back."""
    win_w = DRUMS * DRUM_W + (DRUMS - 1) * DRUM_GAP
    win_h = 3.9 * MM
    bm = bmesh.new()
    # A plate that hides the drums but for the slot: bars above and below as deep as the drums are tall.
    out_w, out_h, side, z0, depth = win_w + 4.2 * MM, 2 * DRUM_R + 2.4 * MM, 2.1 * MM, DRUM_R - 0.1 * MM, 1.3 * MM
    tb = (out_h - win_h) / 2
    box(bm, (-out_w / 2, win_h / 2, z0), (out_w / 2, out_h / 2, z0 + depth), 0.35 * MM)
    box(bm, (-out_w / 2, -out_h / 2, z0), (out_w / 2, -win_h / 2, z0 + depth), 0.35 * MM)
    box(bm, (-out_w / 2, -win_h / 2 - 0.01 * MM, z0), (-win_w / 2, win_h / 2 + 0.01 * MM, z0 + depth), 0.2 * MM)
    box(bm, (win_w / 2, -win_h / 2 - 0.01 * MM, z0), (out_w / 2, win_h / 2 + 0.01 * MM, z0 + depth), 0.2 * MM)
    del tb, side
    for i in range(1, DRUMS):  # dividers between the drums, behind the bezel face
        x = -win_w / 2 + i * (DRUM_W + DRUM_GAP) - DRUM_GAP / 2
        box(bm, (x - DRUM_GAP / 2, -win_h / 2 - 0.3 * MM, DRUM_R - 1.6 * MM), (x + DRUM_GAP / 2, win_h / 2 + 0.3 * MM, DRUM_R + 0.1 * MM))
    bez = from_bmesh("odo_drums_bezel", bm, P["bezel"], smooth=False)
    lip = bmesh.new()
    frame(lip, win_w + 0.9 * MM, win_h + 0.9 * MM, 0.45 * MM, 0.25 * MM, DRUM_R + 1.15 * MM, 0.08 * MM)
    lipo = from_bmesh("odo_drums_lip", lip, P["lip"])
    back = bmesh.new()  # (the housing behind the drums: nothing shows through the gaps)
    box(back, (-win_w / 2 - 1.2 * MM, -DRUM_R - 0.6 * MM, -DRUM_R - 1.2 * MM), (win_w / 2 + 1.2 * MM, DRUM_R + 0.6 * MM, -DRUM_R - 0.6 * MM))
    box(back, (-win_w / 2 - 1.2 * MM, -DRUM_R - 0.6 * MM, -DRUM_R - 1.2 * MM), (win_w / 2 + 1.2 * MM, -DRUM_R - 0.2 * MM, DRUM_R - 0.1 * MM))
    box(back, (-win_w / 2 - 1.2 * MM, DRUM_R + 0.2 * MM, -DRUM_R - 1.2 * MM), (win_w / 2 + 1.2 * MM, DRUM_R + 0.6 * MM, DRUM_R - 0.1 * MM))
    backo = from_bmesh("odo_drums_back", back, P["back"])
    return [join([bez], "odo_drums_bezel"), join([lipo], "odo_drums_lip"), join([backo], "odo_drums_back")]


# --- The lit display ----------------------------------------------------------------


def segment(name, horizontal, m):
    """One seven-segment bar: a long hexagon, pointed at both ends, slanted like the figures."""
    L, T = (LCD_CELL * 0.62, 0.34 * MM) if horizontal else (LCD_H * 0.42, 0.34 * MM)
    bm = bmesh.new()
    outline = [(-L / 2, 0), (-L / 2 + T / 2, T / 2), (L / 2 - T / 2, T / 2), (L / 2, 0), (L / 2 - T / 2, -T / 2), (-L / 2 + T / 2, -T / 2)]
    if not horizontal:
        outline = [(y, x) for x, y in outline]
    vs = [bm.verts.new(game(x + y * math.tan(SLANT), y, 0.0)) for x, y in outline]
    bm.faces.new(vs)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    for f in bm.faces:
        if f.normal.dot(Vector((0, -1, 0))) < 0:
            f.normal_flip()
    return from_bmesh(name, bm, m)


def lcd_panel():
    w = LCD_DIGITS * LCD_CELL + 7.2 * MM
    h = LCD_H + 2.0 * MM
    bm = bmesh.new()
    frame(bm, w + 1.6 * MM, h + 1.6 * MM, 0.8 * MM, 0.9 * MM, -0.35 * MM, 0.25 * MM)
    fr = from_bmesh("odo_lcd_frame", bm, P["lcdframe"])
    g = bmesh.new()
    box(g, (-w / 2, -h / 2, -0.35 * MM), (w / 2, h / 2, -0.15 * MM))
    gl = from_bmesh("odo_lcd_glass", g, P["lcdglass"])
    # "ODO" before the figures, "mi" after them, printed in the display's own light.
    lb = bmesh.new()
    for text, x, size in (("ODO", -w / 2 + 2.1 * MM, 1.05 * MM), ("mi", w / 2 - 1.5 * MM, 1.35 * MM)):
        pts, tris = glyph(text, size, bold=False)
        vs = [lb.verts.new(game(x + px, py - (LCD_H / 2 - size / 2) * (1 if text == "mi" else 0) + (0.9 * MM if text == "ODO" else 0), 0.02 * MM)) for px, py in pts]
        for t in tris:
            try:
                lb.faces.new([vs[i] for i in t])
            except ValueError:
                pass
    for f in lb.faces:
        if f.normal.dot(Vector((0, -1, 0))) < 0:
            f.normal_flip()
    lab = from_bmesh("odo_lcd_label", lb, P["label"])
    return [join([fr, gl], "odo_lcd_panel"), join([lab], "odo_lcd_label")]


def bake_ao(objs):
    sc = bpy.context.scene
    sc.cycles.bake_type = "AO"
    sc.render.bake.target = "VERTEX_COLORS"
    sc.render.bake.margin = 0
    sc.world = bpy.data.worlds.new("w") if sc.world is None else sc.world
    for o in objs:
        for s in bpy.context.selected_objects:
            s.select_set(False)
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        if not o.data.color_attributes:
            o.data.color_attributes.new("ao", "BYTE_COLOR", "CORNER")
        o.data.color_attributes.active_color = o.data.color_attributes[0]
        try:
            bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
        except RuntimeError as e:
            print("bake failed for", o.name, e)


def main():
    global P
    reset()
    P = palette()
    built = []
    built.append(drum("odo_drum", P["drum"], P["figure"]))
    built.append(drum("odo_drum_tenths", P["tenthdrum"], P["tenthfig"]))
    built += drum_bezel()
    built.append(segment("odo_seg_h", True, P["seg"]))
    built.append(segment("odo_seg_v", False, P["seg"]))
    built.append(segment("odo_ghost_h", True, P["ghost"]))
    built.append(segment("odo_ghost_v", False, P["ghost"]))
    built += lcd_panel()
    if BAKE:
        bake_ao([o for o in built if not o.name.startswith(("odo_seg", "odo_lcd_label"))])
    os.makedirs(OUT, exist_ok=True)
    for s in bpy.context.selected_objects:
        s.select_set(False)
    for o in built:
        o.select_set(True)
    path = os.path.join(OUT, "dash_kit.gltf")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", use_selection=True, export_apply=True,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False,
                              export_materials="EXPORT", export_image_format="NONE", export_texcoords=False,
                              export_normals=True, export_yup=True)
    print("wrote", path)
    if PREVIEW:
        render_preview(built)


def render_preview(built):
    """Both odometers as the game shows them: drums at 12345.6, the display at 123456, under a soft light."""
    sc = bpy.context.scene
    src = {o.name: o for o in built}

    def place(name, x, y=0.0, turn=0.0):
        o = src[name].copy()
        o.data = src[name].data
        link(o)
        o.hide_render = False
        o.matrix_world = Matrix.Translation(game(x, y, 0.0)) @ Matrix.Rotation(turn, 4, "X")
        return o

    for o in built:
        o.hide_render = True
    top = 5.0 * MM
    pitch = DRUM_W + DRUM_GAP
    for i, k in enumerate((1, 2, 3, 4, 5, 6)):
        place("odo_drum_tenths" if i == 5 else "odo_drum", -(DRUMS - 1) * pitch / 2 + i * pitch, top, math.radians(36.0 * k + (9.0 if i == 5 else 0.0)))
    for n in ("odo_drums_bezel", "odo_drums_lip", "odo_drums_back"):
        place(n, 0.0, top)
    low = -6.0 * MM
    place("odo_lcd_panel", 0.0, low)
    place("odo_lcd_label", 0.0, low)
    on = {1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc", 5: "afgcd", 6: "afgedc"}
    spots = {"a": ("h", 0, 1), "g": ("h", 0, 0), "d": ("h", 0, -1), "f": ("v", -1, 0.5), "b": ("v", 1, 0.5), "e": ("v", -1, -0.5), "c": ("v", 1, -0.5)}
    x0 = -(LCD_DIGITS - 1) * LCD_CELL / 2 + 0.4 * MM
    for i, fig in enumerate((1, 2, 3, 4, 5, 6)):
        for s, (kind, sx, sy) in spots.items():
            x = x0 + i * LCD_CELL + sx * LCD_CELL * 0.33 + sy * LCD_H * 0.45 * math.tan(SLANT)
            y = low + sy * LCD_H * 0.45
            place(("odo_seg_" if s in on[fig] else "odo_ghost_") + kind, x, y)
    cam = link(bpy.data.objects.new("cam", bpy.data.cameras.new("cam")))
    sc.camera = cam
    cam.data.lens = 100
    cam.location = game(0.0, -0.5 * MM, 0.16)
    cam.rotation_euler = (math.radians(90), 0, 0)
    key = link(bpy.data.objects.new("key", bpy.data.lights.new("key", "AREA")))
    key.data.energy = 0.8
    key.data.size = 0.05
    key.location = game(-0.09, 0.07, 0.06)
    key.rotation_euler = (math.radians(55), 0, math.radians(-20))
    if sc.world is None:
        sc.world = bpy.data.worlds.new("studio")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.02, 0.02, 0.022, 1)
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0.4
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.cycles.samples = 96
    sc.render.filepath = PREVIEW
    bpy.ops.render.render(write_still=True)
    print("preview", PREVIEW)


main()
