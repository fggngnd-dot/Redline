"""Bakes Redline's weathering masks with Blender (headless).

    blender -b -P tools/blender/bake_grime.py -- assets/textures/grime/grime_masks.png [size]
    (or: python -c "import bpy" with the bpy wheel, then run this file with python)

One tileable RGB image of masks, read by the lit shaders' grime layer
(look step 10). Every channel is procedural noise in Blender's node system,
wrapped onto a 4D torus so the image tiles with no seams:
  R  rain streaks: long vertical runs of dirt washed down a wall
  G  blotches: large soft stains and soot patches
  B  grit: fine speckle, chips and pitting
Nothing here comes from a photo or another game: the output is ours to commit.
"""
import math
import sys

import bpy

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
out_path = argv[0] if argv else "grime_masks.png"
size = int(argv[1]) if len(argv) > 1 else 1024

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 1
scene.view_settings.view_transform = "Standard"

bpy.ops.mesh.primitive_plane_add(size=2.0)
plane = bpy.context.active_object
mat = bpy.data.materials.new("grime")
mat.use_nodes = True
plane.data.materials.append(mat)
nt = mat.node_tree
nodes, links = nt.nodes, nt.links
nodes.clear()


def node(kind, **props):
    n = nodes.new(kind)
    for k, v in props.items():
        setattr(n, k, v)
    return n


def math_node(op, a, b=None):
    n = node("ShaderNodeMath", operation=op)
    for i, x in enumerate((a, b)):
        if x is None:
            continue
        if isinstance(x, (int, float)):
            n.inputs[i].default_value = x
        else:
            links.new(x, n.inputs[i])
    return n.outputs[0]


uv = node("ShaderNodeTexCoord").outputs["UV"]
sep = node("ShaderNodeSeparateXYZ")
links.new(uv, sep.inputs[0])
u_ang = math_node("MULTIPLY", sep.outputs[0], 2.0 * math.pi)
v_ang = math_node("MULTIPLY", sep.outputs[1], 2.0 * math.pi)
cu, su = math_node("COSINE", u_ang), math_node("SINE", u_ang)
cv, sv = math_node("COSINE", v_ang), math_node("SINE", v_ang)


def torus_noise(ru, rv, scale, detail, roughness, distortion=0.0, offset=0.0):
    """Seamless 4D noise: u wraps on one circle (radius ru), v on another (rv)."""
    comb = node("ShaderNodeCombineXYZ")
    links.new(math_node("ADD", math_node("MULTIPLY", cu, ru), offset), comb.inputs[0])
    links.new(math_node("MULTIPLY", su, ru), comb.inputs[1])
    links.new(math_node("MULTIPLY", cv, rv), comb.inputs[2])
    tex = node("ShaderNodeTexNoise", noise_dimensions="4D")
    links.new(comb.outputs[0], tex.inputs["Vector"])
    links.new(math_node("MULTIPLY", sv, rv), tex.inputs["W"])
    tex.inputs["Scale"].default_value = scale
    tex.inputs["Detail"].default_value = detail
    tex.inputs["Roughness"].default_value = roughness
    tex.inputs["Distortion"].default_value = distortion
    return tex.outputs["Fac"]


def ramp(x, lo, hi):
    n = node("ShaderNodeMapRange", clamp=True)
    links.new(x, n.inputs["Value"])
    n.inputs["From Min"].default_value = lo
    n.inputs["From Max"].default_value = hi
    return n.outputs["Result"]


# R: streaks. Fast across (u), slow down the wall (v), so the noise runs in
# vertical strands; a second slow noise cuts them into runs of different length.
strands = torus_noise(7.0, 0.12, 1.6, 4.0, 0.55, distortion=0.05)
runs = torus_noise(1.4, 0.45, 1.5, 2.0, 0.5, offset=7.0)
fine = torus_noise(16.0, 0.2, 1.3, 2.0, 0.6, offset=3.0)
streaks = math_node("MULTIPLY", ramp(strands, 0.48, 0.66), ramp(runs, 0.38, 0.62))
streaks = math_node("MAXIMUM", streaks, math_node("MULTIPLY", ramp(fine, 0.55, 0.7), 0.45))

# G: blotches, soft fractal stains plus darker soot clouds.
blot = torus_noise(1.0, 1.0, 1.4, 8.0, 0.62, distortion=0.4, offset=11.0)
soot = torus_noise(0.6, 0.6, 1.2, 3.0, 0.5, offset=19.0)
blotches = math_node("MAXIMUM", ramp(blot, 0.42, 0.72), math_node("MULTIPLY", ramp(soot, 0.5, 0.75), 0.8))

# B: grit, speckle from high-frequency noise plus pits from Voronoi cells.
speck = torus_noise(4.0, 4.0, 6.0, 2.0, 0.7, offset=23.0)
vor_c = node("ShaderNodeCombineXYZ")
links.new(math_node("MULTIPLY", cu, 3.0), vor_c.inputs[0])
links.new(math_node("MULTIPLY", su, 3.0), vor_c.inputs[1])
links.new(math_node("MULTIPLY", cv, 3.0), vor_c.inputs[2])
vor = node("ShaderNodeTexVoronoi", voronoi_dimensions="4D", feature="F1")
links.new(vor_c.outputs[0], vor.inputs["Vector"])
links.new(math_node("MULTIPLY", sv, 3.0), vor.inputs["W"])
vor.inputs["Scale"].default_value = 6.0
pits = ramp(vor.outputs["Distance"], 0.12, 0.0)
grit = math_node("MAXIMUM", ramp(speck, 0.6, 0.78), pits)

comb = node("ShaderNodeCombineColor")
links.new(streaks, comb.inputs[0])
links.new(blotches, comb.inputs[1])
links.new(grit, comb.inputs[2])
emit = node("ShaderNodeEmission")
links.new(comb.outputs[0], emit.inputs["Color"])
out = node("ShaderNodeOutputMaterial")
links.new(emit.outputs[0], out.inputs["Surface"])

img = bpy.data.images.new("grime_masks", size, size, alpha=False, float_buffer=False)
img.colorspace_settings.name = "Non-Color"
tex_node = node("ShaderNodeTexImage")
tex_node.image = img
nodes.active = tex_node
plane.select_set(True)
bpy.context.view_layer.objects.active = plane
scene.render.bake.margin = 0
bpy.ops.object.bake(type="EMIT")
img.filepath_raw = out_path
img.file_format = "PNG"
img.save()
print("baked", out_path, size)
